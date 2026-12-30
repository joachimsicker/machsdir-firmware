// Copyright (c) 2026 Joachim Sicker – machsdir.io · MIT-Lizenz (siehe LICENSE) · Hinweis auf machsdir.io bei Weitergabe bitte erhalten
// machsdir.io-Datenformat für LoRaWAN (MDP, Version 1) – kompakt, nach Sensoren gegliedert, ohne Informationsverlust.
// Gegenstücke mit derselben Tabelle: app/Integrations/Mdp.php (machsdir.io entschlüsselt selbst) und
// public/downloads/fw/lorawan-formatter.js (TTN/ChirpStack, wer die Firmware ohne machsdir.io nutzt).
// Gemeinsame Datei: tools/firmware/common → mit tools/dev/sync-firmware.sh in die Sketches kopieren.
//
// Ports:  11 = Messwerte · 12 = Gerätestatus (Firmware, Board, Intervall, Strom-Modus) · 13 = Befehle an das Gerät (Downlink)
// Port 11: [0x01 Version] dann Sensoren: [Typ][Instanz-CRC8][Anzahl] und je Wert [Feld][Kennbyte][Bytes]
//   Typ/Feld 0xFF = nicht in der Tabelle: danach [Länge][Name in ASCII]
//   Kennbyte: obere 4 Bit Art (1 = int8, 2 = int16, 3 = int24, 4 = int32, 5 = Ja/Nein, 6 = float32), untere 4 Bit
//             Nachkommastellen (bei Ja/Nein der Wert). Ganzzahlen mit Vorzeichen, höchstes Byte zuerst. Wert = Zahl / 10^Stellen.
//   Instanz-CRC8 (Polynom 0x07, Start 0) über den Teil hinter „:“ im Sensorschlüssel – „bme280:0“ → CRC8("0") = 0x90.
// Port 12: [0x01][Länge][Firmware][Länge][Board][Intervall s, 2 Byte][Akku mV, 2 Byte]
// Port 13 (Befehle, hintereinander): 0x01 Intervall [2 Byte s] · 0x02 Neustart · 0x03 Status senden · 0x04 Ausgang [Nr][Wert 0–100]
//   · 0x05 Messwerte senden · 0x06 Ausgang über Schlüssel [Länge][Schlüssel][Wert 0–100]
// Ausgänge (ab 1.18.32): auf Port 11 direkt nach „sys“ als Sensor „act“ (Typ 0xFF, Name „act“), je Ausgang ein Feld mit
//   seinem Namen (0xFF + Name) und dem Zustand (Ja/Nein bzw. 0–100). Ältere Decoder zeigen ihn als unbekannten Sensor.
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include <math.h>

namespace mdp {

static const uint8_t PORT_DATA = 11, PORT_STATUS = 12, PORT_CMD = 13;
static const uint8_t VERSION = 1;

// Reihenfolge = Kennung ab 1 (0 bleibt frei). Nur am Ende ergänzen – nie umsortieren!
static const char* const TYPES[] = {"sys", "bme280", "bmp280", "bme680", "scd4x", "sgp30", "sgp40", "sds011", "pms5003", "ina219", "ina226",
                                    "acs712", "pulse", "gps", "soil", "mq", "mpu6050", "hx711", "max31865", "max6675", "mhz19", "ds18b20",
                                    "dht22", "dht11", "aht20", "sht3x", "sht4x", "bh1750", "tsl2561", "apds9960", "apds9930", "veml7700",
                                    "tsl2591", "vl53l0x", "vl53l1x", "hcsr04", "pir", "contact", "leak", "ldr"};
static const char* const FIELDS[] = {"temperature", "humidity", "pressure", "illuminance", "co2", "eco2", "tvoc", "voc_raw", "gas",
                                     "gas_resistance", "pm1", "pm25", "pm10", "voltage", "current", "power", "energy", "pulses",
                                     "per_min", "flow", "volume", "rain", "rain_rate", "lat", "lon", "alt", "speed", "sats", "hdop",
                                     "moisture", "raw", "raw_mv", "pitch", "roll", "vibration", "weight", "resistance", "distance",
                                     "motion", "open", "water", "light", "battery"};
static const int NTYPES = sizeof(TYPES) / sizeof(TYPES[0]);
static const int NFIELDS = sizeof(FIELDS) / sizeof(FIELDS[0]);

static uint8_t crc8(const char* s, size_t n) {
  uint8_t c = 0;
  for (size_t i = 0; i < n; i++) {
    c ^= (uint8_t)s[i];
    for (int b = 0; b < 8; b++) c = (c & 0x80) ? (uint8_t)((c << 1) ^ 0x07) : (uint8_t)(c << 1);
  }
  return c;
}
static int find(const char* const* tab, int n, const char* s, size_t len) {
  for (int i = 0; i < n; i++)
    if (strlen(tab[i]) == len && strncmp(tab[i], s, len) == 0) return i + 1;
  return 0;
}

struct Buf {
  uint8_t b[222];  // größte LoRaWAN-Nutzlast; die Firmware schneidet auf das Mögliche der Datenrate zu
  size_t n = 0;
  bool room(size_t k, size_t max) const { return n + k <= max; }
  void u8(uint8_t v) { b[n++] = v; }
  void be(int64_t v, int bytes) {
    for (int i = bytes - 1; i >= 0; i--) b[n++] = (uint8_t)((v >> (8 * i)) & 0xFF);
  }
};

// Länge eines Werts (Kennbyte + Daten) – und Kodierung
static size_t valSize(JsonVariantConst v, uint8_t& tag, int64_t& iv, float& fv, const char* field) {
  if (v.is<bool>()) {
    tag = (uint8_t)(0x50 | (v.as<bool>() ? 1 : 0));
    return 1;
  }
  if (!v.is<float>() && !v.is<long>() && !v.is<int>()) return 0;  // Texte u. Ä. passen nicht in das Format
  double d = v.as<double>();
  if (!isfinite(d)) return 0;
  int dec = (!strcmp(field, "lat") || !strcmp(field, "lon")) ? 6 : 2;
  int64_t x = (int64_t)llround(d * pow(10, dec));
  while (dec > 0 && x % 10 == 0) {  // überflüssige Nullen weglassen
    x /= 10;
    dec--;
  }
  int bytes = (x >= -128 && x <= 127) ? 1 : (x >= -32768 && x <= 32767) ? 2 : (x >= -8388608 && x <= 8388607) ? 3 : (x >= INT32_MIN && x <= INT32_MAX) ? 4 : 0;
  if (!bytes) {  // zu groß: als float32
    tag = 0x60;
    fv = (float)d;
    return 5;
  }
  tag = (uint8_t)((bytes << 4) | dec);
  iv = x;
  return 1 + bytes;
}

// Sensoren ab Position *from kodieren (Rotation: was nicht passt, kommt beim nächsten Mal).
// sys: Akku in % (−1 = keiner) und Spannung in mV (0 = keine). Rückgabe: Anzahl kodierter Sensoren.
static void encodeSensor(const char* type, size_t tl, const char* inst, JsonObjectConst so, Buf& out);
static size_t sensorSize(size_t tl, int tid, JsonObjectConst so, uint8_t& cnt);
static int encode(JsonObjectConst live, int battery, int mv, Buf& out, size_t max, int& from, JsonObjectConst acts = JsonObjectConst()) {
  out.n = 0;
  out.u8(VERSION);
  int done = 0, idx = 0, total = 0;
  for (JsonPairConst p : live) {
    (void)p;
    total++;
  }
  // Gerätedaten (Akku) zuerst – immer, wenn vorhanden
  if (battery >= 0 || mv > 0) {
    out.u8(1);  // sys
    out.u8(crc8("0", 1));
    uint8_t cnt = (battery >= 0) + (mv > 0);
    out.u8(cnt);
    if (battery >= 0) {
      out.u8((uint8_t)find(FIELDS, NFIELDS, "battery", 7));
      out.u8(0x10);
      out.u8((uint8_t)battery);
    }
    if (mv > 0) {
      out.u8((uint8_t)find(FIELDS, NFIELDS, "voltage", 7));
      out.u8(0x23);  // int16, 3 Stellen: Volt
      out.be(mv, 2);
    }
  }
  // Ausgänge (1.18.32) immer mit – vor der Rotation der Sensoren, damit eine Schaltbestätigung nie herausfällt
  if (!acts.isNull() && acts.size()) {
    uint8_t cnt = 0;
    size_t need = sensorSize(3, 0, acts, cnt);
    if (cnt && out.room(need, max)) encodeSensor("act", 3, "0", acts, out);
  }
  if (total == 0) return 0;
  if (from >= total) from = 0;
  for (int k = 0; k < total; k++) {
    int i = (from + k) % total;
    idx = 0;
    // JsonPairConst hat keinen Standard-Konstruktor (ArduinoJson 7): Schlüssel und Objekt einzeln merken
    const char* key = nullptr;
    JsonObjectConst so;
    for (JsonPairConst p : live) {
      if (idx++ == i) {
        key = p.key().c_str();
        if (p.value().is<JsonObjectConst>()) so = p.value().as<JsonObjectConst>();
        break;
      }
    }
    if (!key || so.isNull()) continue;
    const char* col = strchr(key, ':');
    size_t tl = col ? (size_t)(col - key) : strlen(key);
    const char* inst = col ? col + 1 : "0";
    int tid = find(TYPES, NTYPES, key, tl);
    size_t head = 3 + (tid ? 0 : 1 + tl);
    // Größe des Sensors vorab berechnen
    size_t need = head;
    uint8_t cnt = 0;
    for (JsonPairConst f : so) {
      uint8_t tag;
      int64_t iv;
      float fv;
      const char* fn = f.key().c_str();
      size_t vs = valSize(f.value(), tag, iv, fv, fn);
      if (!vs || cnt == 255) continue;
      int fid = find(FIELDS, NFIELDS, fn, strlen(fn));
      need += 1 + (fid ? 0 : 1 + strlen(fn)) + vs;
      cnt++;
    }
    if (!cnt) continue;
    if (!out.room(need, max)) {
      if (done == 0 && need > max) continue;  // passt nie (riesiger Sensor): überspringen
      from = i;                                // Rest beim nächsten Mal
      return done;
    }
    if (tid) {
      out.u8((uint8_t)tid);
    } else {
      out.u8(0xFF);
      out.u8((uint8_t)tl);
      for (size_t c = 0; c < tl; c++) out.u8((uint8_t)key[c]);
    }
    out.u8(crc8(inst, strlen(inst)));
    out.u8(cnt);
    for (JsonPairConst f : so) {
      uint8_t tag;
      int64_t iv = 0;
      float fv = 0;
      const char* fn = f.key().c_str();
      size_t vs = valSize(f.value(), tag, iv, fv, fn);
      if (!vs) continue;
      int fid = find(FIELDS, NFIELDS, fn, strlen(fn));
      if (fid) {
        out.u8((uint8_t)fid);
      } else {
        out.u8(0xFF);
        out.u8((uint8_t)strlen(fn));
        for (size_t c = 0; c < strlen(fn); c++) out.u8((uint8_t)fn[c]);
      }
      out.u8(tag);
      int kind = tag >> 4;
      if (kind >= 1 && kind <= 4) {
        out.be(iv, kind);
      } else if (kind == 6) {
        uint32_t u;
        memcpy(&u, &fv, 4);
        out.be(u, 4);
      }
    }
    done++;
  }
  from = 0;  // alles drin
  return done;
}

// Größe eines Sensors (Kopf + Werte) und Zahl seiner kodierbaren Werte
static size_t sensorSize(size_t tl, int tid, JsonObjectConst so, uint8_t& cnt) {
  size_t need = 3 + (tid ? 0 : 1 + tl);
  cnt = 0;
  for (JsonPairConst f : so) {
    uint8_t tag;
    int64_t iv;
    float fv;
    const char* fn = f.key().c_str();
    size_t vs = valSize(f.value(), tag, iv, fv, fn);
    if (!vs || cnt == 255) continue;
    int fid = find(FIELDS, NFIELDS, fn, strlen(fn));
    need += 1 + (fid ? 0 : 1 + strlen(fn)) + vs;
    cnt++;
  }
  return need;
}
// Einen Sensor schreiben (Platz vorher mit sensorSize prüfen)
static void encodeSensor(const char* type, size_t tl, const char* inst, JsonObjectConst so, Buf& out) {
  int tid = find(TYPES, NTYPES, type, tl);
  uint8_t cnt = 0;
  sensorSize(tl, tid, so, cnt);
  if (tid) {
    out.u8((uint8_t)tid);
  } else {
    out.u8(0xFF);
    out.u8((uint8_t)tl);
    for (size_t c = 0; c < tl; c++) out.u8((uint8_t)type[c]);
  }
  out.u8(crc8(inst, strlen(inst)));
  out.u8(cnt);
  for (JsonPairConst f : so) {
    uint8_t tag;
    int64_t iv = 0;
    float fv = 0;
    const char* fn = f.key().c_str();
    size_t vs = valSize(f.value(), tag, iv, fv, fn);
    if (!vs) continue;
    int fid = find(FIELDS, NFIELDS, fn, strlen(fn));
    if (fid) {
      out.u8((uint8_t)fid);
    } else {
      out.u8(0xFF);
      out.u8((uint8_t)strlen(fn));
      for (size_t c = 0; c < strlen(fn); c++) out.u8((uint8_t)fn[c]);
    }
    out.u8(tag);
    int kind = tag >> 4;
    if (kind >= 1 && kind <= 4) {
      out.be(iv, kind);
    } else if (kind == 6) {
      uint32_t u;
      memcpy(&u, &fv, 4);
      out.be(u, 4);
    }
  }
}

// Status (Port 12)
static size_t status(Buf& out, const char* fw, const char* board, uint32_t intervalS, int mv, int reset = -1, int pwr = -1) {
  out.n = 0;
  out.u8(VERSION);
  size_t a = strlen(fw) > 40 ? 40 : strlen(fw), b = strlen(board) > 30 ? 30 : strlen(board);
  out.u8((uint8_t)a);
  for (size_t i = 0; i < a; i++) out.u8((uint8_t)fw[i]);
  out.u8((uint8_t)b);
  for (size_t i = 0; i < b; i++) out.u8((uint8_t)board[i]);
  out.be(intervalS > 65535 ? 65535 : intervalS, 2);
  out.be(mv < 0 ? 0 : mv, 2);
  if (reset >= 0) out.u8((uint8_t)reset);  // 1.18.21: Grund des letzten Neustarts (esp_reset_reason) – ältere Decoder ignorieren das
  if (reset >= 0 && pwr >= 0) out.u8((uint8_t)pwr);  // 1.18.37: Strom-Modus (0 automatisch, 1 voll, 2 Akkubetrieb, 3 nur Bluetooth)
  return out.n;
}

}  // namespace mdp
