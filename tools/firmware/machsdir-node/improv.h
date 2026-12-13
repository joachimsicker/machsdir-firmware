// Copyright (c) 2026 Joachim Sicker – machsdir.io · MIT-Lizenz (siehe LICENSE) · Hinweis auf machsdir.io bei Weitergabe bitte erhalten
// Improv Serial (https://www.improv-wifi.com/serial/) – damit „Im Browser installieren“ (ESP Web Tools) das Gerät erkennt:
// Meldet die Firmware denselben Namen wie das Manifest, zeigt das Installationsfenster „Update“ (Einstellungen bleiben),
// „Mit WLAN verbinden“ und „Protokoll“ statt einer Neuinstallation.
// Ohne Arduino-Abhängigkeit (Test auf dem PC: tests/firmware/improv_test.cpp); Senden und WLAN übernimmt die .ino über Rückrufe.
//
// Paket: "IMPROV" | Version 1 | Art | Länge | Daten … | Prüfsumme (Summe aller vorherigen Bytes)
//   Art 0x01 Zustand, 0x02 Fehler, 0x03 RPC-Befehl (vom Browser), 0x04 RPC-Ergebnis
//   RPC: Befehl | Länge | Daten; Ergebnis: Befehl | Länge | (Textlänge | Text)…
// Gemeinsame Datei: tools/firmware/common → mit tools/dev/sync-firmware.sh in die Sketches kopieren.
#pragma once
#include <cstdint>
#include <cstring>

namespace improv {

enum Type : uint8_t { STATE = 1, ERROR = 2, RPC = 3, RESULT = 4 };
enum State : uint8_t { READY = 2, PROVISIONING = 3, PROVISIONED = 4 };
enum Cmd : uint8_t { WIFI = 1, GET_STATE = 2, GET_INFO = 3, SCAN = 4 };
enum Err : uint8_t { NONE = 0, BAD_RPC = 1, UNKNOWN_RPC = 2, NO_CONNECT = 3, UNKNOWN = 0xFF };

static const char HDR[] = "IMPROV";
static const size_t MAXP = 128;

// ---------- Rückrufe (setzt die .ino) ----------
static void (*send)(const uint8_t* b, size_t n) = nullptr;
// Gerätedaten: Firmware-Name (= Manifest-Name), Version, Chip, Gerätename
static void (*info)(const char** fw, const char** ver, const char** chip, const char** name) = nullptr;
static bool (*provisioned)() = nullptr;                     // WLAN verbunden?
static void (*wifi)(const char* ssid, const char* pass) = nullptr;  // WLAN speichern und verbinden
static void (*scan)() = nullptr;                            // Netze suchen, je Netz result3() und am Ende done(SCAN)
static const char* (*url)() = nullptr;                      // Weboberfläche nach der Verbindung (http://…)

// ---------- Senden ----------
static size_t build(uint8_t type, const uint8_t* data, size_t n, uint8_t* out) {
  size_t i = 0;
  for (int k = 0; k < 6; k++) out[i++] = (uint8_t)HDR[k];
  out[i++] = 1;
  out[i++] = type;
  out[i++] = (uint8_t)n;
  memcpy(out + i, data, n);
  i += n;
  uint8_t sum = 0;
  for (size_t k = 0; k < i; k++) sum += out[k];
  out[i++] = sum;
  out[i++] = '\n';
  return i;
}
static void packet(uint8_t type, const uint8_t* data, size_t n) {
  uint8_t out[MAXP + 16];
  if (n > MAXP || !send) return;
  send(out, build(type, data, n, out));
}
static void state(uint8_t s) { packet(STATE, &s, 1); }
static void error(uint8_t e) { packet(ERROR, &e, 1); }

// RPC-Ergebnis mit bis zu 4 Texten (nullptr = Ende)
static void result(uint8_t cmd, const char* a = nullptr, const char* b = nullptr, const char* c = nullptr, const char* d = nullptr) {
  uint8_t data[MAXP];
  size_t n = 2;
  for (const char* s : {a, b, c, d}) {
    if (!s) break;
    size_t l = strlen(s);
    if (l > 60) l = 60;
    if (n + 1 + l > MAXP) break;
    data[n++] = (uint8_t)l;
    memcpy(data + n, s, l);
    n += l;
  }
  data[0] = cmd;
  data[1] = (uint8_t)(n - 2);
  packet(RESULT, data, n);
}
static void done(uint8_t cmd) { result(cmd); }

// ---------- Empfangen ----------
static uint8_t buf[MAXP + 16];
static size_t len = 0;
static bool waiting = false;      // WLAN-Daten bekommen, warte auf Verbindung
static uint32_t waitSince = 0;

static void handle(const uint8_t* d, size_t n, uint32_t now) {
  if (n < 2 || d[1] + 2u > n) { error(BAD_RPC); return; }
  uint8_t cmd = d[0];
  const uint8_t* p = d + 2;
  size_t pl = d[1];
  error(NONE);
  switch (cmd) {
    case GET_STATE:
      if (provisioned && provisioned()) {
        state(PROVISIONED);
        if (url) result(GET_STATE, url());
      } else {
        state(READY);
      }
      break;
    case GET_INFO: {
      const char *fw = "", *ver = "", *chip = "", *name = "";
      if (info) info(&fw, &ver, &chip, &name);
      result(GET_INFO, fw, ver, chip, name);
      break;
    }
    case WIFI: {
      if (pl < 1 || p[0] + 1u > pl || p[0] > 32) { error(BAD_RPC); return; }
      char ssid[33], pass[65];
      size_t sl = p[0];
      memcpy(ssid, p + 1, sl);
      ssid[sl] = 0;
      size_t pi = 1 + sl;
      size_t ps = pi < pl ? p[pi] : 0;
      if (ps > 64 || pi + 1 + ps > pl) ps = 0;
      if (ps) memcpy(pass, p + pi + 1, ps);
      pass[ps] = 0;
      state(PROVISIONING);
      waiting = true;
      waitSince = now;
      if (wifi) wifi(ssid, pass);
      break;
    }
    case SCAN:
      if (scan) scan();
      else done(SCAN);
      break;
    default:
      error(UNKNOWN_RPC);
  }
}

/** Ein empfangenes Byte (aus derselben seriellen Leitung wie MDCFG). */
static void feed(uint8_t c, uint32_t now) {
  if (len < 6) {
    if (c == (uint8_t)HDR[len]) buf[len++] = c;
    else len = c == (uint8_t)HDR[0] ? (buf[0] = c, 1) : 0;
    return;
  }
  buf[len++] = c;
  if (len >= 9) {
    size_t total = 9 + buf[8] + 1;
    if (buf[6] != 1 || total > sizeof buf) { len = 0; return; }
    if (len == total) {
      uint8_t sum = 0;
      for (size_t k = 0; k + 1 < total; k++) sum += buf[k];
      if (sum == buf[total - 1] && buf[7] == RPC) handle(buf + 9, buf[8], now);
      else if (buf[7] == RPC) error(BAD_RPC);
      len = 0;
    }
  }
}

/** Regelmäßig aufrufen: nach WLAN-Daten Verbindung melden (oder nach 30 s Fehler). */
static void loop(uint32_t now) {
  if (!waiting) return;
  if (provisioned && provisioned()) {
    waiting = false;
    state(PROVISIONED);
    if (url) result(WIFI, url());
    else done(WIFI);
  } else if (now - waitSince > 30000) {
    waiting = false;
    error(NO_CONNECT);
    state(READY);
  }
}

}  // namespace improv
