// Copyright (c) 2026 Joachim Sicker – machsdir.io · MIT-Lizenz (siehe LICENSE) · Hinweis auf machsdir.io bei Weitergabe bitte erhalten
/*
  machsdir.io BLE – Bluetooth-Sensor im BTHome-Format für ESP32-H2 und Seeed XIAO nRF52840
  ----------------------------------------------------------------------------------------
  Diese Boards haben kein WLAN. Sie messen mit denselben Modulen wie die anderen machsdir.io-Firmwares (sensors.h)
  und senden die Werte als Bluetooth-Werbung im offenen Format BTHome v2. Jeder Funk-Scanner von machsdir.io in der
  Nähe (ESP32, Heltec, Raspberry Pi, Android, Shelly, Browser) nimmt sie auf – das Gerät erscheint dort automatisch.

  Strom sparen:
    ESP32-H2:      misst, sendet etwa 2 Sekunden lang und schläft dann bis zur nächsten Messung (Tiefschlaf).
    XIAO nRF52840: wirbt dauerhaft alle 2 Sekunden mit den letzten Werten – der Chip schläft dazwischen von selbst.
  Nach dem Einstecken bzw. RESET bleibt das Gerät 2 Minuten wach: Zeit für die Einrichtung über USB
  (machsdir.io → Schnittstelle → „Über USB einrichten“, MDCFG-Protokoll, 115200 Baud).
  Einstellungen: name, interval (Sekunden), mods (Module und Pins), awake (1 = nie schlafen, Bewegung sofort melden).

  Arduino IDE: ESP32-H2 – Boardverwalter „esp32“ (Espressif), Board „ESP32H2 Dev Module“.
               XIAO nRF52840 – Boardverwalter „Seeed nRF52 Boards“, Board „Seeed XIAO nRF52840“.
  Bibliotheken ArduinoJson (7.x), OneWire, DallasTemperature, VL53L0X/VL53L1X (Pololu).
  Vorher tools/dev/sync-firmware.sh (kopiert die gemeinsamen Dateien).

  Lizenz: MIT – machsdir.io
*/

#include <ArduinoJson.h>
#include "compat.h"
#include "boards.h"
#include "mdcfg.h"
#include "sensors.h"

#if defined(ARDUINO_ARCH_NRF52)
#include <bluefruit.h>
#define RTC_KEEP
#else
#include <BLEDevice.h>
#include <BLEAdvertising.h>
#include <esp_sleep.h>
#define RTC_KEEP RTC_DATA_ATTR
#endif

static const char* FW = "machsdir-ble/1.0";

// ---------------- Einstellungen ----------------
String cName = "";
int cInterval = 60;
String cMods = "";
int cAwake = 0;
String cKey = "";  // wird nicht gebraucht – die Werte gehen über den Funk-Scanner; nur damit die USB-Einrichtung passt

mdcfg::Field FIELDS[] = {
    {"name", mdcfg::STR, &cName, false},
    {"interval", mdcfg::INT, &cInterval, false},
    {"mods", mdcfg::STR, &cMods, false},
    {"awake", mdcfg::INT, &cAwake, false},
};

RTC_KEEP static uint8_t packetId = 0;
String nodeId;
String liveJson = "{}";
uint32_t lastSend = 0, lastEvent = 0, awakeUntil = 0;

// ---------------- BTHome v2 ----------------
// Objekte müssen nach ID aufsteigend sortiert sein. Werte aus sensors.h → [ID, Bytes, Faktor, mit Vorzeichen]
struct Obj {
  uint8_t id;
  uint8_t len;
  float mul;
  bool sig;
  float v;
};
static int objCmp(const void* a, const void* b) { return (int)((const Obj*)a)->id - (int)((const Obj*)b)->id; }

static bool toObj(const char* field, float v, Obj& o) {
  struct M { const char* f; uint8_t id, len; float mul; bool sig; };
  static const M T[] = {
      {"temperature", 0x02, 2, 100, true}, {"humidity", 0x03, 2, 100, false}, {"pressure", 0x04, 3, 100, false},
      {"illuminance", 0x05, 3, 100, false}, {"power", 0x0B, 3, 100, false},   {"voltage", 0x0C, 2, 1000, false},
      {"pm25", 0x0D, 2, 1, false},          {"pm10", 0x0E, 2, 1, false},      {"open", 0x11, 1, 1, false},
      {"co2", 0x12, 2, 1, false},           {"tvoc", 0x13, 2, 1, false},      {"moisture", 0x14, 2, 100, false},
      {"water", 0x20, 1, 1, false},         {"motion", 0x21, 1, 1, false},    {"pulses", 0x3E, 4, 1, false},
      {"current", 0x43, 2, 1000, false},
  };
  for (const M& m : T) {
    if (strcmp(m.f, field) == 0) {
      o = {m.id, m.len, m.mul, m.sig, v};
      return true;
    }
  }
  if (strcmp(field, "distance") == 0) {  // sensors.h: cm → BTHome: mm
    o = {0x40, 2, 10, false, v};
    return true;
  }
  if (strcmp(field, "weight") == 0) {  // sensors.h: g → BTHome: kg × 100
    o = {0x06, 2, 0.1f, false, v};
    return true;
  }
  return false;
}

static Obj objs[24];
static int nObj = 0;

static void collect() {
  JsonDocument d;
  deserializeJson(d, liveJson);
  nObj = 0;
  for (JsonPair s : d.as<JsonObject>()) {
    if (!s.value().is<JsonObject>()) continue;
    for (JsonPair f : s.value().as<JsonObject>()) {
      if (nObj >= 24) break;
      JsonVariant v = f.value();
      if (!v.is<float>() && !v.is<int>() && !v.is<bool>()) continue;
      Obj o;
      if (toObj(f.key().c_str(), v.is<bool>() ? (v.as<bool>() ? 1.0f : 0.0f) : v.as<float>(), o)) objs[nObj++] = o;
    }
  }
#if defined(PIN_VBAT)
  // XIAO nRF52840: Akkuspannung über den Teiler an P0.31 (1 MΩ / 510 kΩ)
  pinMode(VBAT_ENABLE, OUTPUT);
  digitalWrite(VBAT_ENABLE, LOW);
  delay(2);
  float mv = analogRead(PIN_VBAT) * 3600.0f / 4095.0f * 1510.0f / 510.0f;
  digitalWrite(VBAT_ENABLE, HIGH);
  if (mv > 2500 && mv < 4500 && nObj < 23) {
    objs[nObj++] = {0x01, 1, 1, false, constrain((mv - 3300) / 9.0f, 0.0f, 100.0f)};  // grob 3,3–4,2 V → 0–100 %
    objs[nObj++] = {0x0C, 2, 1, false, mv};
  }
#endif
  qsort(objs, nObj, sizeof(Obj), objCmp);
}

// Dienstdaten (UUID 0xFCD2) für eine Werbung: höchstens 31 Byte gesamt → bis zu 20 Byte Objekte.
// Passt nicht alles hinein, wechselt sich der Inhalt von Werbung zu Werbung ab (Teil „part“).
static const int OBJ_BYTES = 20;
static bool partRange(int part, int& from, int& to) {
  int i = 0, p = 0;
  while (i < nObj) {
    int s = i, used = 0;
    while (i < nObj && used + 1 + objs[i].len <= OBJ_BYTES) used += 1 + objs[i++].len;
    if (p == part) {
      from = s;
      to = i;
      return true;
    }
    p++;
  }
  from = to = 0;
  return part == 0;
}
static int parts() {
  int p = 0, from, to;
  while (partRange(p, from, to) && to > from) p++;
  return p ? p : 1;
}
static int serviceData(uint8_t* out, int part) {
  int n = 0;
  out[n++] = 0xD2;  // UUID 0xFCD2 (little endian)
  out[n++] = 0xFC;
  out[n++] = 0x44;  // BTHome v2, unverschlüsselt, „trigger based“ (unregelmäßig gesendet)
  out[n++] = 0x00;  // Paketnummer (gegen Doppelte)
  out[n++] = packetId;
  int from, to;
  partRange(part, from, to);
  for (int i = from; i < to; i++) {
    const Obj& o = objs[i];
    long raw = lroundf(o.v * o.mul);
    if (!o.sig && raw < 0) raw = 0;
    out[n++] = o.id;
    for (int b = 0; b < o.len; b++) out[n++] = (uint8_t)(raw >> (8 * b));  // little endian
  }
  return n;
}

// ---------------- Funk ----------------
static String devName() { return cName.length() ? cName.substring(0, 20) : nodeId; }

#if defined(ARDUINO_ARCH_NRF52)
static void radioBegin() {
  Bluefruit.begin();
  Bluefruit.setTxPower(0);
  Bluefruit.setName(devName().c_str());
  Bluefruit.Advertising.restartOnDisconnect(false);
  Bluefruit.Advertising.setInterval(3200, 3200);  // 2 s (Einheiten zu 0,625 ms)
}
static void advertise(int part) {
  uint8_t sd[31];
  int n = serviceData(sd, part);
  Bluefruit.Advertising.stop();
  Bluefruit.Advertising.clearData();
  Bluefruit.Advertising.addFlags(BLE_GAP_ADV_FLAGS_LE_ONLY_GENERAL_DISC_MODE);
  Bluefruit.Advertising.addData(BLE_GAP_AD_TYPE_SERVICE_DATA, sd, n);
  Bluefruit.ScanResponse.clearData();
  Bluefruit.ScanResponse.addName();
  Bluefruit.Advertising.start(0);
}
#else
static BLEAdvertising* adv = nullptr;
static void radioBegin() {
  BLEDevice::init(devName().c_str());
  adv = BLEDevice::getAdvertising();
}
static void advertise(int part) {
  uint8_t sd[31];
  int n = serviceData(sd, part);
  String raw;
  const char flags[3] = {2, 0x01, 0x06};
  raw.concat(flags, 3);
  char hdr[2] = {(char)(n + 1), 0x16};  // Länge, Typ „Service Data – 16-Bit UUID“
  raw.concat(hdr, 2);
  raw.concat((const char*)sd, n);
  BLEAdvertisementData a;
  a.addData(raw);
  BLEAdvertisementData r;
  r.setName(devName());
  adv->stop();
  adv->setAdvertisementData(a);
  adv->setScanResponseData(r);
  adv->setMinInterval(160);  // 100 ms, solange das Gerät wach ist
  adv->setMaxInterval(320);
  adv->start();
}
#endif

static void measure() {
  JsonDocument d;
  sens::read(d.to<JsonObject>());
  liveJson = "";
  serializeJson(d, liveJson);
  collect();
}

// Messen und senden – alle Teile nacheinander, je ~1 s
static void sendNow() {
  measure();
  packetId++;
  int p = parts();
  for (int i = 0; i < p; i++) {
    advertise(i);
    if (p > 1) delay(1100);
  }
  lastSend = millis();
  mdcfg::out.print("MDREP ");  // auch über USB – praktisch beim Einrichten
  JsonDocument r;
  r["node"] = nodeId;
  r["name"] = devName();
  r["fw"] = FW;
  r["board"] = MD_BOARD;
  r["sensors"] = serialized(liveJson);
  serializeJson(r, mdcfg::out);
  mdcfg::out.println();
}

static void cfgExtra(JsonObject o) {
  // Pins als [Nummer, Name] – XIAO: „D4“, ESP32-H2: „GPIO 4“
  auto add = [](JsonArray a, int p) {
    JsonArray x = a.add<JsonArray>();
    x.add(p);
#if defined(MD_ARDUINO_NAMES)
    x.add(String("D") + p);
#else
    x.add(String("GPIO ") + p);
#endif
  };
  JsonObject pins = o["pins"].to<JsonObject>();
  JsonArray dig = pins["dig"].to<JsonArray>(), in = pins["in"].to<JsonArray>(), adc = pins["adc"].to<JsonArray>();
  for (size_t i = 0; i < MD_COUNT(MD_DIG); i++) {
    add(dig, MD_DIG[i]);
    add(in, MD_DIG[i]);
  }
  for (size_t i = 0; i < MD_COUNT(MD_ADC); i++) add(adc, MD_ADC[i]);
  sens::toJson(o["mods"].to<JsonObject>());
  JsonDocument live;
  deserializeJson(live, liveJson);
  o["values"] = live.as<JsonObject>();
  o["node"] = nodeId;
  o["net"] = "ble";
  o["wifi"] = 0;
}

static void sleepUntilNext() {
#if !defined(ARDUINO_ARCH_NRF52)
  // ESP32-H2: Tiefschlaf bis zur nächsten Messung (Paketnummer bleibt im RTC-Speicher)
  if (!cAwake && millis() > awakeUntil) {
    adv->stop();
    uint32_t s = (uint32_t)(cInterval < 10 ? 10 : cInterval);
    esp_sleep_enable_timer_wakeup((uint64_t)s * 1000000ULL);
    mdcfg::out.flush();
    esp_deep_sleep_start();
  }
#endif
}

void setup() {
  md_board_init();
  mdcfg::extra = cfgExtra;
  mdcfg::begin(FIELDS, sizeof(FIELDS) / sizeof(FIELDS[0]), FW, MD_BOARD);
  uint64_t id = md_chip_id();
  char b[16];
  snprintf(b, sizeof(b), "%02x%02x%02x", (uint8_t)(id >> 16), (uint8_t)(id >> 8), (uint8_t)id);
  nodeId = String("machsdir-") + b;
  sens::defaults();
  sens::fromJson(cMods);
  sens::begin();
  radioBegin();
#if !defined(ARDUINO_ARCH_NRF52)
  bool woke = esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER;
#else
  bool woke = false;
#endif
  if (!woke) {
    awakeUntil = millis() + 120000;  // Zeit für die Einrichtung über USB
    mdcfg::out.printf("%s %s (%s) bereit – 2 Minuten wach für die Einrichtung\n", FW, nodeId.c_str(), MD_BOARD);
  }
  sendNow();
  if (woke) {
    delay(2000);  // Werbung laufen lassen, dann wieder schlafen
    sleepUntilNext();
  }
}

void loop() {
  mdcfg::poll();
  // Bewegung, Tür/Fenster: sofort, solange das Gerät wach ist
  if (sens::changed() && millis() - lastEvent > 3000) {
    lastEvent = millis();
    sendNow();
  }
  if (millis() - lastSend > (uint32_t)(cInterval < 10 ? 10 : cInterval) * 1000) sendNow();
#if !defined(ARDUINO_ARCH_NRF52)
  if (!cAwake && millis() > awakeUntil && millis() - lastSend > 2000) sleepUntilNext();
#endif
  delay(20);
}
