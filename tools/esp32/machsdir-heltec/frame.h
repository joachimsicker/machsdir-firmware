// machsdir-Funkformat für LoRa und LoRaWAN – ohne Arduino-Abhängigkeit (auch auf dem PC testbar).
//
// Nutzdaten (Klartext, so kommen sie auch über TTN beim Server an):
//   'M' 0x01 flags [name: len + text] [akku: uint16 mV, big endian] [gesehen: uint8 ble, uint8 wlan]
//   Einträge: 0x01 mac[6] rssi:int8 len adv[len]        BLE (adv = Werbedaten mit Messwerten, len 0 = nur Anwesenheit)
//             0x02 bssid[6] rssi:int8 kanal len ssid     WLAN
//   flags: 1 Name, 2 Akku, 4 Zählwerte, 8 WLAN gesucht, 16 BLE gesucht
//
// LoRa-Rahmen zwischen Knoten und Gateway (nur dort, LoRaWAN verschlüsselt selbst):
//   0xA7 knoten[4] zähler[4] chiffrat[n] prüfwert[4]
//   AES-128-CTR (Zählerblock = knoten|zähler|0…), Prüfwert = HMAC-SHA256 über alles davor, gekürzt.
//   Schlüssel = SHA-256("machsdir-lora:" + LORA_KEY): Bytes 0–15 AES, 16–31 HMAC.
#pragma once
#include <stdint.h>
#include <string.h>
#include <mbedtls/aes.h>
#include <mbedtls/md.h>

namespace frame {

struct Ble {
  uint8_t mac[6];
  int8_t rssi;
  uint8_t len;      // Länge der Werbedaten
  uint8_t adv[31];
  bool data;        // enthält Dienst- oder Herstellerdaten (Messwerte)
};

struct Wifi {
  uint8_t bssid[6];
  int8_t rssi;
  uint8_t ch;
  char ssid[33];
};

static const uint8_t F_NAME = 1, F_BAT = 2, F_SEEN = 4, F_WIFI = 8, F_BLE = 16;
static const uint8_t MAGIC = 0xA7;
static const size_t OVERHEAD = 13;  // Kopf 9 + Prüfwert 4

// Werbedaten enthalten Messwerte? (AD-Typ 0x16 Dienstdaten oder 0xFF Herstellerdaten)
inline bool hasData(const uint8_t* p, size_t n) {
  for (size_t i = 0; i < n;) {
    uint8_t l = p[i];
    if (l == 0 || i + 1 + l > n) break;
    if (p[i + 1] == 0x16 || p[i + 1] == 0xFF) return true;
    i += 1 + l;
  }
  return false;
}

// Nur gültige AD-Strukturen (Rest abschneiden)
inline uint8_t adLength(const uint8_t* p, size_t n) {
  size_t i = 0;
  while (i < n) {
    uint8_t l = p[i];
    if (l == 0 || i + 1 + l > n) break;
    i += 1 + l;
  }
  return (uint8_t)(i > 31 ? 31 : i);
}

// Nutzdaten bauen. Die Listen sollten vorsortiert sein (wichtigste zuerst): Was nicht passt, fällt weg.
// Gibt die Länge zurück (0 = max zu klein).
inline size_t build(uint8_t* out, size_t max, const char* name, int mv, int seenBle, int seenWifi,
                    bool scannedBle, bool scannedWifi, const Ble* ble, int nb, const Wifi* wifi, int nw) {
  size_t nl = name ? strlen(name) : 0;
  if (nl > 24) nl = 24;
  uint8_t flags = (nl ? F_NAME : 0) | (mv > 0 ? F_BAT : 0) | (seenBle >= 0 ? F_SEEN : 0) | (scannedWifi ? F_WIFI : 0) | (scannedBle ? F_BLE : 0);
  size_t need = 3 + (nl ? 1 + nl : 0) + (mv > 0 ? 2 : 0) + (seenBle >= 0 ? 2 : 0);
  if (need > max) return 0;
  size_t i = 0;
  out[i++] = 'M';
  out[i++] = 1;
  out[i++] = flags;
  if (nl) {
    out[i++] = (uint8_t)nl;
    memcpy(out + i, name, nl);
    i += nl;
  }
  if (mv > 0) {
    out[i++] = (uint8_t)(mv >> 8);
    out[i++] = (uint8_t)mv;
  }
  if (seenBle >= 0) {
    out[i++] = (uint8_t)(seenBle > 255 ? 255 : seenBle);
    out[i++] = (uint8_t)(seenWifi > 255 ? 255 : (seenWifi < 0 ? 0 : seenWifi));
  }
  // 1. BLE mit Messwerten, 2. WLAN, 3. übrige BLE nur als Anwesenheit
  for (int pass = 0; pass < 3; pass++) {
    if (pass == 1) {
      for (int k = 0; k < nw; k++) {
        size_t sl = strlen(wifi[k].ssid);
        if (sl > 16) sl = 16;
        if (i + 10 + sl > max) sl = 0;
        if (i + 10 + sl > max) break;
        out[i++] = 2;
        memcpy(out + i, wifi[k].bssid, 6);
        i += 6;
        out[i++] = (uint8_t)wifi[k].rssi;
        out[i++] = wifi[k].ch;
        out[i++] = (uint8_t)sl;
        memcpy(out + i, wifi[k].ssid, sl);
        i += sl;
      }
      continue;
    }
    for (int k = 0; k < nb; k++) {
      if (ble[k].data != (pass == 0)) continue;
      uint8_t l = pass == 0 ? ble[k].len : 0;
      if (i + 9 + l > max) continue;  // passt nicht – vielleicht ein kleinerer
      out[i++] = 1;
      memcpy(out + i, ble[k].mac, 6);
      i += 6;
      out[i++] = (uint8_t)ble[k].rssi;
      out[i++] = l;
      memcpy(out + i, ble[k].adv, l);
      i += l;
    }
  }
  return i;
}

// ---------- Verschlüsselung ----------
struct Keys {
  uint8_t aes[16];
  uint8_t mac[16];
};

inline void derive(const char* secret, Keys& k) {
  uint8_t h[32];
  const char* pre = "machsdir-lora:";
  size_t pl = strlen(pre), sl = strlen(secret);
  uint8_t tmp[160];
  if (sl > sizeof(tmp) - pl) sl = sizeof(tmp) - pl;
  memcpy(tmp, pre, pl);
  memcpy(tmp + pl, secret, sl);
  mbedtls_md(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), tmp, pl + sl, h);
  memcpy(k.aes, h, 16);
  memcpy(k.mac, h + 16, 16);
}

// CTR mit einzelnen AES-Blöcken (ECB ist in jeder mbedTLS-Konfiguration enthalten)
inline void ctr(const Keys& k, const uint8_t* head8, const uint8_t* in, uint8_t* out, size_t n) {
  mbedtls_aes_context ctx;
  mbedtls_aes_init(&ctx);
  mbedtls_aes_setkey_enc(&ctx, k.aes, 128);
  uint8_t block[16], stream[16];
  for (size_t off = 0; off < n; off += 16) {
    memset(block, 0, 16);
    memcpy(block, head8, 8);
    uint32_t c = (uint32_t)(off / 16);
    block[12] = c >> 24; block[13] = c >> 16; block[14] = c >> 8; block[15] = c;
    mbedtls_aes_crypt_ecb(&ctx, MBEDTLS_AES_ENCRYPT, block, stream);
    for (size_t j = 0; j < 16 && off + j < n; j++) out[off + j] = in[off + j] ^ stream[j];
  }
  mbedtls_aes_free(&ctx);
}

inline void tag(const Keys& k, const uint8_t* p, size_t n, uint8_t* t4) {
  uint8_t h[32];
  mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), k.mac, 16, p, n, h);
  memcpy(t4, h, 4);
}

// Rahmen bauen: gibt Länge zurück (0 = zu groß)
inline size_t seal(const Keys& k, uint32_t node, uint32_t seq, const uint8_t* plain, size_t n, uint8_t* out, size_t max) {
  if (n + OVERHEAD > max) return 0;
  out[0] = MAGIC;
  out[1] = node >> 24; out[2] = node >> 16; out[3] = node >> 8; out[4] = node;
  out[5] = seq >> 24;  out[6] = seq >> 16;  out[7] = seq >> 8;  out[8] = seq;
  ctr(k, out + 1, plain, out + 9, n);
  tag(k, out, 9 + n, out + 9 + n);
  return n + OVERHEAD;
}

// Rahmen prüfen und entschlüsseln: gibt Klartextlänge zurück, -1 bei falschem Schlüssel/Format
inline int open(const Keys& k, const uint8_t* in, size_t n, uint8_t* plain, uint32_t& node, uint32_t& seq) {
  if (n < OVERHEAD + 3 || in[0] != MAGIC) return -1;
  uint8_t t[4];
  tag(k, in, n - 4, t);
  uint8_t diff = 0;
  for (int i = 0; i < 4; i++) diff |= t[i] ^ in[n - 4 + i];
  if (diff) return -1;
  node = (uint32_t)in[1] << 24 | (uint32_t)in[2] << 16 | (uint32_t)in[3] << 8 | in[4];
  seq = (uint32_t)in[5] << 24 | (uint32_t)in[6] << 16 | (uint32_t)in[7] << 8 | in[8];
  ctr(k, in + 1, in + 9, plain, n - OVERHEAD);
  return (int)(n - OVERHEAD);
}

}  // namespace frame
