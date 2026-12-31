// Copyright (c) 2026 Joachim Sicker – machsdir.io · MIT-Lizenz (siehe LICENSE) · Hinweis auf machsdir.io bei Weitergabe bitte erhalten
// Einstellungen im Flash (ESP32: NVS, Pico: LittleFS, STM32: EEPROM-Nachbildung) statt im Sketch – damit fertige Firmware aus dem Browser installiert
// und danach über die serielle Schnittstelle eingerichtet werden kann (machsdir.io → „Im Browser installieren“).
//
// Protokoll (115200 Baud, eine Zeile je Befehl):
//   MDCFG?            → MDCFG {"fw":…,"board":…,"cfg":{…},"set":{geheim:true|false}}
//   MDCFG {json}      → speichert die angegebenen Schlüssel, antwortet MDCFG OK und startet neu
//   MDCFG {"reset":true} löscht alle gespeicherten Einstellungen (dann gelten die Werte im Sketch)
// Gemeinsame Datei: tools/firmware/common → mit tools/dev/sync-firmware.sh in die Sketches kopieren.
// Passwörter/Schlüssel werden nie ausgegeben, nur ob sie gesetzt sind.
#pragma once
#include <Arduino.h>
#include <stdarg.h>
#include <ArduinoJson.h>
#include "compat.h"  // Preferences (ESP32: echt, sonst nachgebildet)

namespace mdcfg {

enum Type { STR, INT, BOOL };
struct Field {
  const char* key;
  Type type;
  void* ptr;
  bool secret;
};

static Field* fields = nullptr;
static size_t count = 0;
static const char* fwName = "";
static const char* boardName = "";
// Optional: weitere Angaben für die Einrichtung im Browser (Pins, Module, Messwerte)
static void (*extra)(JsonObject) = nullptr;
// Optional: jedes empfangene Byte zusätzlich weitergeben (Improv Serial für „Im Browser installieren“)
static void (*onByte)(uint8_t) = nullptr;

// UART0 zusätzlich zu USB-CDC. 1.19.1: nicht auf dem Nesso N1 – dort liegen UART0-TX/RX (GPIO 16/17) auf den
// Display-Leitungen DC/CS. Ab Core 3.3 holte Serial0.begin() die Pins zurück: Display blieb schwarz.
#if defined(ARDUINO_ARCH_ESP32) && ARDUINO_USB_CDC_ON_BOOT && !defined(MD_NESSO)
#define MD_UART0 1
#else
#define MD_UART0 0
#endif
// Ausgabe auf allen seriellen Wegen (USB-CDC und UART, je nach Board)
class Dual : public Print {
 public:
  size_t write(uint8_t c) override {
    Serial.write(c);
#if MD_UART0
    Serial0.write(c);
#endif
    return 1;
  }
  size_t write(const uint8_t* b, size_t n) override {
    Serial.write(b, n);
#if MD_UART0
    Serial0.write(b, n);
#endif
    return n;
  }
  // flush auf allen Kernen (Adafruit-nRF52-Print hat keins) – daher ohne „override“
  void flush() { Serial.flush(); }
  // printf auf allen Kernen (ArduinoCore-API, z. B. UNO R4, hat kein Print::printf)
  size_t printf(const char* f, ...) __attribute__((format(printf, 2, 3))) {
    char b[256];
    va_list a;
    va_start(a, f);
    int n = vsnprintf(b, sizeof(b), f, a);
    va_end(a);
    if (n < 0) return 0;
    return write((const uint8_t*)b, (size_t)n < sizeof(b) ? (size_t)n : sizeof(b) - 1);
  }
};
static Dual out;

static void begin(Field* f, size_t n, const char* fw, const char* board) {
  fields = f;
  count = n;
  fwName = fw;
  boardName = board;
#if defined(ARDUINO_ARCH_ESP32)
  Serial.setRxBufferSize(4096);
#endif
  Serial.begin(115200);
#if MD_UART0
  Serial0.setRxBufferSize(4096);
  Serial0.begin(115200);
#endif
  Preferences p;
  if (!p.begin("mdcfg", true)) return;  // noch nie gespeichert
  for (size_t i = 0; i < count; i++) {
    const Field& x = fields[i];
    if (!p.isKey(x.key)) continue;
    if (x.type == STR) *(String*)x.ptr = p.getString(x.key);
    else if (x.type == INT) *(int*)x.ptr = p.getInt(x.key);
    else *(bool*)x.ptr = p.getBool(x.key);
  }
  p.end();
}

static void dump() {
  JsonDocument d;
  d["fw"] = fwName;
  d["board"] = boardName;
  JsonObject c = d["cfg"].to<JsonObject>();
  JsonObject s = d["set"].to<JsonObject>();
  for (size_t i = 0; i < count; i++) {
    const Field& x = fields[i];
    if (x.secret) s[x.key] = ((String*)x.ptr)->length() > 0;
    else if (x.type == STR) c[x.key] = *(String*)x.ptr;
    else if (x.type == INT) c[x.key] = *(int*)x.ptr;
    else c[x.key] = *(bool*)x.ptr;
  }
  if (extra) extra(d.as<JsonObject>());
  out.print("MDCFG ");
  serializeJson(d, out);
  out.println();
}

static void apply(const char* json) {
  JsonDocument d;
  if (deserializeJson(d, json) || !d.is<JsonObject>()) {
    out.println("MDCFG ERR json");
    return;
  }
  Preferences p;
  p.begin("mdcfg", false);
  if (d["reset"] | false) p.clear();
  int n = 0;
  for (size_t i = 0; i < count; i++) {
    const Field& x = fields[i];
    JsonVariant v = d[x.key];
    if (v.isNull()) continue;
    if (x.type == STR) p.putString(x.key, v.as<String>().substring(0, 2500));
    else if (x.type == INT) p.putInt(x.key, v.as<int>());
    else p.putBool(x.key, v.as<bool>());
    n++;
  }
  p.end();
  out.printf("MDCFG OK %d\n", n);
  out.flush();
  delay(300);
  md_restart();
}

static void line(String& s) {
  s.trim();
  if (s.startsWith("MDCFG?")) dump();
  else if (s.startsWith("MDCFG {")) apply(s.c_str() + 6);
  s = "";
}

static void read(Stream& in, String& buf) {
  while (in.available()) {
    char c = (char)in.read();
    if (onByte) onByte((uint8_t)c);
    if (c == '\n') line(buf);
    else if (c != '\r' && buf.length() < 5000) buf += c;
  }
}

// Regelmäßig aufrufen (auch in Warteschleifen)
static void poll() {
  static String a;
  read(Serial, a);
#if MD_UART0
  static String b;
  read(Serial0, b);
#endif
}

// Wartet ms Millisekunden und hört dabei auf Einstellungen
static void wait(uint32_t ms) {
  uint32_t t = millis();
  while (millis() - t < ms) {
    poll();
    delay(10);
  }
}

}  // namespace mdcfg
