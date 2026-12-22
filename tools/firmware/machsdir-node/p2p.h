// Copyright (c) 2026 Joachim Sicker – machsdir.io · MIT-Lizenz (siehe LICENSE) · Hinweis auf machsdir.io bei Weitergabe bitte erhalten
// machsdir.io-Funkstrecke: LoRa von Gerät zu Gerät (ohne LoRaWAN-Netz) – Rahmen, Verschlüsselung, Kopplung, Regionen, Sendezeit.
// Ohne Arduino-Abhängigkeit: auf dem Gerät mit mbedTLS, im Test auf dem PC mit OpenSSL (-DP2P_HOST_TEST, tests/firmware/p2p_test.cpp).
// Gemeinsame Datei: tools/firmware/common → mit tools/dev/sync-firmware.sh in die Sketches kopieren.
//
// Rahmen (höchstens 255 Byte):
//   0xB5 | ver<<4|typ | netz[2] | von[4] | an[4] | zähler[4] | sprünge | chiffrat[n] | prüfwert[8]
//   AES-128-CTR (Zählerblock = von|zähler|typ|0…), Prüfwert = HMAC-SHA256 über Kopf (Sprünge = 0) und Chiffrat, gekürzt.
//   Schlüssel aus dem 16-Byte-Netzschlüssel abgeleitet (HMAC „machsdir-p2p-enc“ bzw. „-mac“).
//   Sprünge zählt der Repeater hoch – sie sind absichtlich nicht im Prüfwert (er muss nichts entschlüsseln).
//
// Kopplung (X25519 + Vergleichscode):
//   Neues Gerät:   PAIR_REQ  an alle, Klartext: öffentlicher Schlüssel[32] | Namenslänge | Name
//   Netz-Inhaber:  PAIR_RESP an das Gerät: Rahmen (verschlüsselt mit Schlüsseln aus dem gemeinsamen Geheimnis):
//                  Netzschlüssel[16] | Netz[2] | Namenslänge | Name – dahinter sein öffentlicher Schlüssel[32] (außerhalb des Prüfwerts,
//                  ein falscher Schlüssel lässt den Prüfwert scheitern).
//   Beide zeigen denselben vierstelligen Code – stimmt er überein, hat niemand dazwischen gefunkt.
#pragma once
#include <stdint.h>
#include <string.h>
#include <stddef.h>

#ifdef P2P_HOST_TEST
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>
#include <openssl/sha.h>
#else
#include <mbedtls/aes.h>
#include <mbedtls/bignum.h>
#include <mbedtls/ecdh.h>
#include <mbedtls/ecp.h>
#include <mbedtls/md.h>
#include <esp_random.h>
#endif

namespace p2p {

static const uint8_t MAGIC = 0xB5, VER = 1;
enum Type : uint8_t { DATA = 1, MSG = 2, ACK = 3, HELLO = 4, REQ = 5, PAIR_REQ = 6, PAIR_RESP = 7, CFG = 8, ACT = 9 };  // CFG: Einstellungen aus machsdir.io (über den Empfänger), ACT: Schaltbefehle (1.18.29)
static const uint32_t ALL = 0xFFFFFFFFu;
static const size_t HDR = 18, TAG = 8, OVERHEAD = HDR + TAG, MAXFRAME = 255, MAXPLAIN = MAXFRAME - OVERHEAD;
static const uint8_t MAX_HOPS = 3;

struct Keys {
  uint8_t enc[16];
  uint8_t mac[32];
  uint16_t net = 0;
  bool ok = false;
};

struct Head {
  uint8_t type = 0;
  uint16_t net = 0;
  uint32_t src = 0, dst = ALL, seq = 0;
  uint8_t hops = 0;
};

// ---------- Grundbausteine ----------
#ifdef P2P_HOST_TEST
inline void sha256(const uint8_t* p, size_t n, uint8_t out[32]) { SHA256(p, n, out); }
inline void hmac(const uint8_t* k, size_t kl, const uint8_t* p, size_t n, uint8_t out[32]) {
  unsigned int l = 32;
  HMAC(EVP_sha256(), k, (int)kl, p, n, out, &l);
}
inline void aesBlock(const uint8_t key[16], const uint8_t in[16], uint8_t out[16]) {
  EVP_CIPHER_CTX* c = EVP_CIPHER_CTX_new();
  int l = 0;
  EVP_EncryptInit_ex(c, EVP_aes_128_ecb(), nullptr, key, nullptr);
  EVP_CIPHER_CTX_set_padding(c, 0);
  EVP_EncryptUpdate(c, out, &l, in, 16);
  EVP_CIPHER_CTX_free(c);
}
inline void randomBytes(uint8_t* p, size_t n) { RAND_bytes(p, (int)n); }
// X25519 (RFC 7748): privater Schlüssel[32] → öffentlicher Schlüssel[32]
inline bool x25519Keypair(uint8_t priv[32], uint8_t pub[32]) {
  randomBytes(priv, 32);
  EVP_PKEY* k = EVP_PKEY_new_raw_private_key(EVP_PKEY_X25519, nullptr, priv, 32);
  size_t l = 32;
  bool ok = k && EVP_PKEY_get_raw_public_key(k, pub, &l) == 1;
  EVP_PKEY_free(k);
  return ok;
}
inline bool x25519Shared(const uint8_t priv[32], const uint8_t peer[32], uint8_t out[32]) {
  EVP_PKEY* a = EVP_PKEY_new_raw_private_key(EVP_PKEY_X25519, nullptr, priv, 32);
  EVP_PKEY* b = EVP_PKEY_new_raw_public_key(EVP_PKEY_X25519, nullptr, peer, 32);
  EVP_PKEY_CTX* c = EVP_PKEY_CTX_new(a, nullptr);
  size_t l = 32;
  bool ok = c && EVP_PKEY_derive_init(c) == 1 && EVP_PKEY_derive_set_peer(c, b) == 1 && EVP_PKEY_derive(c, out, &l) == 1;
  EVP_PKEY_CTX_free(c);
  EVP_PKEY_free(a);
  EVP_PKEY_free(b);
  return ok;
}
#else
inline void sha256(const uint8_t* p, size_t n, uint8_t out[32]) { mbedtls_md(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), p, n, out); }
inline void hmac(const uint8_t* k, size_t kl, const uint8_t* p, size_t n, uint8_t out[32]) {
  mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), k, kl, p, n, out);
}
inline void aesBlock(const uint8_t key[16], const uint8_t in[16], uint8_t out[16]) {
  mbedtls_aes_context ctx;
  mbedtls_aes_init(&ctx);
  mbedtls_aes_setkey_enc(&ctx, key, 128);
  mbedtls_aes_crypt_ecb(&ctx, MBEDTLS_AES_ENCRYPT, in, out);
  mbedtls_aes_free(&ctx);
}
inline void randomBytes(uint8_t* p, size_t n) { esp_fill_random(p, n); }
inline int rng(void*, unsigned char* p, size_t n) {
  esp_fill_random(p, n);
  return 0;
}
// mbedTLS: Punkte auf Curve25519 werden wie in RFC 7748 als 32 Byte (little endian) geschrieben.
inline bool x25519Keypair(uint8_t priv[32], uint8_t pub[32]) {
  mbedtls_ecp_group g;
  mbedtls_mpi d;
  mbedtls_ecp_point q;
  mbedtls_ecp_group_init(&g);
  mbedtls_mpi_init(&d);
  mbedtls_ecp_point_init(&q);
  size_t ol = 0;
  bool ok = mbedtls_ecp_group_load(&g, MBEDTLS_ECP_DP_CURVE25519) == 0 && mbedtls_ecdh_gen_public(&g, &d, &q, rng, nullptr) == 0 &&
            mbedtls_mpi_write_binary(&d, priv, 32) == 0 && mbedtls_ecp_point_write_binary(&g, &q, MBEDTLS_ECP_PF_UNCOMPRESSED, &ol, pub, 32) == 0 && ol == 32;
  mbedtls_ecp_point_free(&q);
  mbedtls_mpi_free(&d);
  mbedtls_ecp_group_free(&g);
  return ok;
}
inline bool x25519Shared(const uint8_t priv[32], const uint8_t peer[32], uint8_t out[32]) {
  mbedtls_ecp_group g;
  mbedtls_mpi d, z;
  mbedtls_ecp_point q;
  mbedtls_ecp_group_init(&g);
  mbedtls_mpi_init(&d);
  mbedtls_mpi_init(&z);
  mbedtls_ecp_point_init(&q);
  bool ok = mbedtls_ecp_group_load(&g, MBEDTLS_ECP_DP_CURVE25519) == 0 && mbedtls_mpi_read_binary(&d, priv, 32) == 0 &&
            mbedtls_ecp_point_read_binary(&g, &q, peer, 32) == 0 && mbedtls_ecdh_compute_shared(&g, &z, &q, &d, rng, nullptr) == 0 &&
            mbedtls_mpi_write_binary_le(&z, out, 32) == 0;
  mbedtls_ecp_point_free(&q);
  mbedtls_mpi_free(&z);
  mbedtls_mpi_free(&d);
  mbedtls_ecp_group_free(&g);
  return ok;
}
#endif

inline void put32(uint8_t* p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
inline uint32_t get32(const uint8_t* p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

// ---------- Schlüssel ----------
inline void derive(const uint8_t netKey[16], uint16_t net, Keys& k) {
  uint8_t h[32];
  hmac(netKey, 16, (const uint8_t*)"machsdir-p2p-enc", 16, h);
  memcpy(k.enc, h, 16);
  hmac(netKey, 16, (const uint8_t*)"machsdir-p2p-mac", 16, k.mac);
  k.net = net;
  k.ok = true;
}

// Schlüssel für die Kopplung aus dem gemeinsamen X25519-Geheimnis; code = Vergleichszahl 0000–9999
inline void pairKeys(const uint8_t shared[32], const uint8_t pubJoin[32], const uint8_t pubOwner[32], Keys& k, uint16_t& code) {
  uint8_t in[13 + 96], h[32];
  memcpy(in, "machsdir-pair", 13);
  memcpy(in + 13, shared, 32);
  memcpy(in + 45, pubJoin, 32);
  memcpy(in + 77, pubOwner, 32);
  sha256(in, sizeof in, h);
  derive(h, 0, k);
  uint8_t c[32];
  hmac(h, 32, (const uint8_t*)"code", 4, c);
  code = (uint16_t)(get32(c) % 10000u);
}

// ---------- Rahmen ----------
inline void ctr(const Keys& k, const uint8_t* src, const uint8_t* seq, uint8_t type, const uint8_t* in, uint8_t* out, size_t n) {
  uint8_t block[16], stream[16];
  for (size_t off = 0; off < n; off += 16) {
    memset(block, 0, 16);
    memcpy(block, src, 4);
    memcpy(block + 4, seq, 4);
    block[8] = type;
    block[15] = (uint8_t)(off / 16);
    aesBlock(k.enc, block, stream);
    for (size_t j = 0; j < 16 && off + j < n; j++) out[off + j] = in[off + j] ^ stream[j];
  }
}

inline void tag(const Keys& k, const uint8_t* f, size_t n, uint8_t* t) {
  uint8_t tmp[MAXFRAME], h[32];
  memcpy(tmp, f, n);
  tmp[HDR - 1] = 0;  // Sprünge nicht prüfen
  hmac(k.mac, 32, tmp, n, h);
  memcpy(t, h, TAG);
}

inline void writeHead(const Head& h, uint8_t* out) {
  out[0] = MAGIC;
  out[1] = (uint8_t)(VER << 4 | (h.type & 0x0F));
  out[2] = h.net >> 8;
  out[3] = (uint8_t)h.net;
  put32(out + 4, h.src);
  put32(out + 8, h.dst);
  put32(out + 12, h.seq);
  out[16] = 0;  // frei
  out[17] = h.hops;
}

// Kopf lesen ohne Schlüssel (Repeater, Kopplung). false = kein machsdir.io-Rahmen.
inline bool peek(const uint8_t* in, size_t n, Head& h) {
  if (n < HDR || in[0] != MAGIC || (in[1] >> 4) != VER) return false;
  h.type = in[1] & 0x0F;
  h.net = (uint16_t)(in[2] << 8 | in[3]);
  h.src = get32(in + 4);
  h.dst = get32(in + 8);
  h.seq = get32(in + 12);
  h.hops = in[17];
  return true;
}

// Rahmen bauen: Länge oder 0 (zu groß / kein Schlüssel)
inline size_t seal(const Keys& k, const Head& h, const uint8_t* plain, size_t n, uint8_t* out, size_t max) {
  if (!k.ok || n > MAXPLAIN || n + OVERHEAD > max) return 0;
  writeHead(h, out);
  ctr(k, out + 4, out + 12, h.type, plain, out + HDR, n);
  tag(k, out, HDR + n, out + HDR + n);
  return HDR + n + TAG;
}

// Rahmen prüfen und entschlüsseln: Klartextlänge oder -1
inline int open(const Keys& k, const uint8_t* in, size_t n, Head& h, uint8_t* plain) {
  if (!k.ok || n < OVERHEAD || n > MAXFRAME || !peek(in, n, h) || h.net != k.net) return -1;
  uint8_t t[TAG], diff = 0;
  tag(k, in, n - TAG, t);
  for (size_t i = 0; i < TAG; i++) diff |= t[i] ^ in[n - TAG + i];
  if (diff) return -1;
  ctr(k, in + 4, in + 12, h.type, in + HDR, plain, n - OVERHEAD);
  return (int)(n - OVERHEAD);
}

// Kopplungsanfrage (Klartext): Länge
inline size_t pairRequest(uint32_t src, const uint8_t pub[32], const char* name, uint8_t* out) {
  Head h;
  h.type = PAIR_REQ;
  h.src = src;
  writeHead(h, out);
  memcpy(out + HDR, pub, 32);
  size_t nl = name ? strlen(name) : 0;
  if (nl > 24) nl = 24;
  out[HDR + 32] = (uint8_t)nl;
  memcpy(out + HDR + 33, name, nl);
  return HDR + 33 + nl;
}

// Kopplungsanfrage lesen: false = ungültig
inline bool readPairRequest(const uint8_t* in, size_t n, Head& h, uint8_t pub[32], char name[25]) {
  if (!peek(in, n, h) || h.type != PAIR_REQ || n < HDR + 33) return false;
  memcpy(pub, in + HDR, 32);
  size_t nl = in[HDR + 32];
  if (nl > 24 || HDR + 33 + nl > n) return false;
  memcpy(name, in + HDR + 33, nl);
  name[nl] = 0;
  return true;
}

// Antwort des Netz-Inhabers: Länge oder 0
// sf (ab Firmware 1.18.1): Spreizfaktor des Netzes als 1 Byte hinter dem Namen – ältere Geräte lesen es nicht und ignorieren es
inline size_t pairResponse(const Keys& pk, uint32_t src, uint32_t dst, const uint8_t netKey[16], uint16_t net, const char* name,
                           const uint8_t pubOwner[32], uint8_t* out, uint8_t sf = 0) {
  uint8_t plain[16 + 2 + 1 + 24 + 1];
  memcpy(plain, netKey, 16);
  plain[16] = net >> 8;
  plain[17] = (uint8_t)net;
  size_t nl = name ? strlen(name) : 0;
  if (nl > 24) nl = 24;
  plain[18] = (uint8_t)nl;
  memcpy(plain + 19, name, nl);
  Head h;
  h.type = PAIR_RESP;
  h.src = src;
  h.dst = dst;
  size_t pl = 19 + nl;
  if (sf >= 7 && sf <= 12) plain[pl++] = sf;
  size_t l = seal(pk, h, plain, pl, out, MAXFRAME - 32);
  if (!l) return 0;
  memcpy(out + l, pubOwner, 32);
  return l + 32;
}

// Antwort lesen (neues Gerät): true = Netzschlüssel übernommen
inline bool readPairResponse(const uint8_t* in, size_t n, const uint8_t myPriv[32], const uint8_t myPub[32], uint8_t netKey[16], uint16_t& net,
                             char name[25], uint16_t& code, uint8_t* sf = nullptr) {
  if (n < OVERHEAD + 32 + 19) return false;
  const uint8_t* pubOwner = in + n - 32;
  uint8_t shared[32];
  if (!x25519Shared(myPriv, pubOwner, shared)) return false;
  Keys pk;
  pairKeys(shared, myPub, pubOwner, pk, code);
  uint8_t plain[MAXPLAIN];
  Head h;
  int pl = open(pk, in, n - 32, h, plain);
  if (pl < 19 || h.type != PAIR_RESP) return false;
  size_t nl = plain[18];
  if (nl > 24 || 19 + nl > (size_t)pl) return false;
  memcpy(netKey, plain, 16);
  net = (uint16_t)(plain[16] << 8 | plain[17]);
  memcpy(name, plain + 19, nl);
  name[nl] = 0;
  if (sf) *sf = (size_t)pl > 19 + nl ? plain[19 + nl] : 0;  // 0 = Netz von älterer Firmware (ohne Angabe)
  return true;
}

// ---------- Regionen: was dort erlaubt ist ----------
// dbm-Grenzen in Zehntel-dBm. erp: Grenze gilt als ERP (= EIRP − 2,15 dB). duty: Promille Sendezeit je Stunde
// (bei Regionen ohne gesetzliche Grenze 10 % aus Rücksicht auf andere).
struct Region {
  const char* id;
  uint32_t khz;
  float bw;
  int16_t maxCond;  // höchste Leistung am Antennenausgang (0,1 dBm), 0 = nur Strahlungsgrenze
  int16_t maxRad;   // höchste abgestrahlte Leistung (0,1 dBm)
  bool erp;
  uint16_t duty;
  const char* wifi;  // Ländercode für das WLAN
  const char* rule;
};

static const Region REGIONS[] = {
    {"EU868", 869525, 125.0f, 0, 270, true, 100, "EU", "ETSI EN 300 220 / ERC REC 70-03: 869,40-869,65 MHz, 500 mW ERP, 10 %"},
    {"UK868", 869525, 125.0f, 0, 270, true, 100, "GB", "UK IR 2030: 869,40-869,65 MHz, 500 mW ERP, 10 %"},
    {"US915", 915000, 500.0f, 300, 360, false, 100, "US", "FCC 15.247 (DTS, 500 kHz): 1 W, max. 6 dBi"},
    {"CA915", 915000, 500.0f, 300, 360, false, 100, "CA", "ISED RSS-247 (DTS, 500 kHz): 1 W, max. 6 dBi"},
    {"AU915", 920000, 500.0f, 300, 300, false, 100, "AU", "ACMA LIPD 915-928 MHz: 1 W EIRP"},
    {"IN865", 866000, 125.0f, 0, 300, true, 100, "IN", "GSR 1048(E) 865-867 MHz: 1 W ERP"},
};

inline const Region* region(const char* id) {
  if (!id) return nullptr;
  for (const Region& r : REGIONS)
    if (strcmp(r.id, id) == 0) return &r;
  return nullptr;
}

// Erlaubte Leistung am Antennenausgang (dBm) für gewünschte Leistung, Antennengewinn (dBi) und Board-Grenze
inline int allowedDbm(const Region& r, int want, int gainDbi, int boardMax) {
  int rad10 = r.maxRad - gainDbi * 10 + (r.erp ? 21 : 0);  // ERP-Grenze → EIRP (+2,15 dB, abgerundet)
  int lim10 = r.maxCond ? (r.maxCond < rad10 ? r.maxCond : rad10) : rad10;
  int lim = lim10 >= 0 ? lim10 / 10 : -((-lim10 + 9) / 10);
  if (lim > boardMax) lim = boardMax;
  return want < lim ? want : lim;
}

// Sendezeit der letzten Stunde (60 Minuten-Fächer)
struct Duty {
  uint32_t ms[60] = {0};
  uint32_t minute[60] = {0};
  uint32_t used(uint32_t nowMin) const {
    uint32_t s = 0;
    for (int i = 0; i < 60; i++)
      if (nowMin - minute[i] < 60) s += ms[i];
    return s;
  }
  bool allowed(uint32_t nowMin, uint32_t airMs, uint16_t permille) const { return used(nowMin) + airMs <= 3600000u / 1000u * permille; }
  void add(uint32_t nowMin, uint32_t airMs) {
    int i = nowMin % 60;
    if (minute[i] != nowMin) {
      minute[i] = nowMin;
      ms[i] = 0;
    }
    ms[i] += airMs;
  }
};

}  // namespace p2p
