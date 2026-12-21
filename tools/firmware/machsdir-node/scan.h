// Copyright (c) 2026 Joachim Sicker – machsdir.io · MIT-Lizenz (siehe LICENSE) · Hinweis auf machsdir.io bei Weitergabe bitte erhalten
// Funk-Scanner als Betriebsart von „machsdir.io Sensor“ (ESP32-Familie mit Bluetooth: ESP32, S3, C3, C6, Heltec).
// Meldet an dieselbe Schnittstelle wie die Sensoren – machsdir.io erkennt die Scanner-Meldung am Feld "scanner":
//   - Bluetooth-LE-Werbepakete (machsdir.io entschlüsselt BTHome/Shelly BLU, RuuviTag, Xiaomi ATC/pvvx, iBeacon)
//   - WLAN-Netze in Reichweite (optional)
//   - Anzahl suchender Handys (optional; Adressen nur gesalzen gehasht im RAM, nie gesendet)
//   - Befehle der Gerätebrücke (BLE lesen/schreiben bei Geräten mit eingetragener MAC)
// Der Suchlauf läuft im Hintergrund – die Weboberfläche bleibt erreichbar.
// Gemeinsame Datei: tools/firmware/common → tools/dev/sync-firmware.sh kopiert sie in die Sketches.
#pragma once
#include "ble.h"  // ab 1.17: NimBLE (MD_BLE) – sonst der Bluetooth-Teil des Cores (Bluedroid)

#if defined(ARDUINO_ARCH_ESP32)
#include "soc/soc_caps.h"
#endif
#if defined(ARDUINO_ARCH_ESP32) && defined(SOC_BLE_SUPPORTED) && SOC_BLE_SUPPORTED
#define MD_SCAN 1
#else
#define MD_SCAN 0
#endif

namespace scan {

// Betriebsart: 0 = Sensor, 1 = Funk-Scanner, 2 = beides
static int cMode = 0;
static bool cWifi = false;     // WLAN-Netze melden
static void (*blockHook)(bool begin) = nullptr;  // vor/nach langen Wartezeiten (WLAN-Suche) – machsdir-node gibt damit seine Sperre frei
static bool cProbes = false;   // suchende Handys zählen
static bool cCommands = true;  // BLE-Befehle der Gerätebrücke
static int cBleSeconds = 6;

static bool safe = false;  // Scanner nach wiederholten Abstürzen für diesen Start ausgeschaltet
static bool sensors() { return cMode != 1 || safe; }
static bool active() { return MD_SCAN && cMode != 0 && !safe; }
static uint32_t intervalMs = 30000;
static uint32_t lastReport = 0;
static int lastCode = 0, lastBle = 0;
static String lastMsg = "";

// Absturzschutz: Startet das Gerät zweimal hintereinander nach einem Absturz neu, bleibt der Scanner
// bei diesem Start aus – das Gerät ist dann als Sensor und über die Weboberfläche weiter erreichbar.
// Läuft es 2 Minuten stabil, zählt der Schutz wieder von vorn.
#if defined(ARDUINO_ARCH_ESP32)
}  // namespace scan
#include <esp_system.h>
#include <esp_attr.h>
namespace scan {
RTC_NOINIT_ATTR static uint32_t crashMagic;
RTC_NOINIT_ATTR static uint32_t crashCount;
static void guard() {
  esp_reset_reason_t r = esp_reset_reason();
  bool crash = r == ESP_RST_PANIC || r == ESP_RST_INT_WDT || r == ESP_RST_TASK_WDT || r == ESP_RST_WDT || r == ESP_RST_BROWNOUT;
  if (crashMagic != 0x4D445343 || !crash) crashCount = 0;
  else crashCount++;
  crashMagic = 0x4D445343;
  safe = cMode != 0 && crashCount >= 2;
}
static void stable() {
  if (crashCount && millis() > 120000) crashCount = 0;
}
#else
static void guard() {}
static void stable() {}
#endif

#if MD_SCAN
}  // namespace scan
#if MD_BLE
// NimBLE: Adressarten wie im Host-Stack
#define MD_ADDR_PUBLIC BLE_ADDR_PUBLIC
#define MD_ADDR_RANDOM BLE_ADDR_RANDOM
#define MD_ADDR_T uint8_t
#else
#include <BLEDevice.h>
#include <BLEScan.h>
#include <BLEAdvertisedDevice.h>
// Adressart: Bluedroid (ESP32, S3, C3, C6 im Core 3.2) kennt BLE_ADDR_TYPE_*, NimBLE (z. B. ESP32-C5 im Core 3.3) BLE_ADDR_*
#if defined(CONFIG_BT_BLUEDROID_ENABLED) || defined(CONFIG_BLUEDROID_ENABLED)
#define MD_ADDR_PUBLIC BLE_ADDR_TYPE_PUBLIC
#define MD_ADDR_RANDOM BLE_ADDR_TYPE_RANDOM
#define MD_ADDR_T esp_ble_addr_type_t
#else
#define MD_ADDR_PUBLIC BLE_ADDR_PUBLIC
#define MD_ADDR_RANDOM BLE_ADDR_RANDOM
#define MD_ADDR_T uint8_t
#endif
#endif  // MD_BLE
#include <WiFi.h>
#include <esp_wifi.h>
#include <map>
#include <vector>
#include <algorithm>
namespace scan {

struct Seen {
  int rssi;
  String adv;  // Werbedaten mit Messwerten
  String rsp;  // Scan-Antwort (meist der Name)
};
static std::map<String, Seen> seen;
static std::map<String, uint8_t> addrType;
static SemaphoreHandle_t lock = nullptr;
#if MD_BLE
static NimBLEScan* scanner = nullptr;
static NimBLEClient* client = nullptr;
#else
static BLEScan* scanner = nullptr;
static BLEClient* client = nullptr;
#endif
static volatile bool scanning = false;
static JsonDocument results;  // Ergebnisse von Befehlen für den nächsten Bericht
static bool started = false;

static const int PROBE_MAX = 512;
static volatile uint32_t probeHash[PROBE_MAX];
static volatile int probeCount = 0;
static uint32_t probeSalt = 0;
static portMUX_TYPE probeMux = portMUX_INITIALIZER_UNLOCKED;
static bool sniffing = false;

static String toHex(const uint8_t* p, size_t n) {
  static const char* h = "0123456789abcdef";
  String s;
  s.reserve(n * 2);
  for (size_t i = 0; i < n; i++) {
    s += h[p[i] >> 4];
    s += h[p[i] & 15];
  }
  return s;
}
static size_t fromHex(const String& s, uint8_t* out, size_t max) {
  size_t n = 0;
  for (size_t i = 0; i + 1 < s.length() && n < max; i += 2) {
    char b[3] = {s[i], s[i + 1], 0};
    out[n++] = (uint8_t)strtol(b, nullptr, 16);
  }
  return n;
}
static bool hasData(const uint8_t* p, size_t n) {
  for (size_t i = 0; i < n;) {
    uint8_t l = p[i];
    if (l == 0 || i + 1 + l > n) break;
    if (p[i + 1] == 0x16 || p[i + 1] == 0xFF) return true;
    i += 1 + l;
  }
  return false;
}

// Ein gesehenes Werbepaket merken (aus dem Bluetooth-Task)
static void note(const String& macIn, const uint8_t* p, size_t n, int rssi, uint8_t type) {
  String mac = macIn;
  mac.toUpperCase();
  if (n > 62) n = 62;  // Werbung + Scan-Antwort
  String hex = toHex(p, n);
  bool data = hasData(p, n);
  if (xSemaphoreTake(lock, pdMS_TO_TICKS(20)) != pdTRUE) return;
  if (addrType.size() > 400) addrType.clear();
  addrType[mac] = type;
  auto it = seen.find(mac);
  if (it == seen.end()) {
    if (seen.size() < 300) seen[mac] = Seen{rssi, data ? hex : String(), data ? String() : hex};
  } else {
    if (rssi > it->second.rssi) it->second.rssi = rssi;
    if (data) it->second.adv = hex;
    else it->second.rsp = hex;
  }
  xSemaphoreGive(lock);
}
#if MD_BLE
class Callback : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice* d) override {
    const std::vector<uint8_t>& p = d->getPayload();
    note(String(d->getAddress().toString().c_str()), p.data(), p.size(), d->getRSSI(), d->getAddressType());
  }
  void onScanEnd(const NimBLEScanResults&, int) override { scanning = false; }
};
static Callback scanCb;
#else
class Callback : public BLEAdvertisedDeviceCallbacks {
  void onResult(BLEAdvertisedDevice d) override {
    note(String(d.getAddress().toString().c_str()), d.getPayload(), d.getPayloadLength(), d.getRSSI(), (uint8_t)d.getAddressType());
  }
};
static void onDone(BLEScanResults) { scanning = false; }
#endif

static void onSniff(void* buf, wifi_promiscuous_pkt_type_t type) {
  if (type != WIFI_PKT_MGMT) return;
  const wifi_promiscuous_pkt_t* pkt = (const wifi_promiscuous_pkt_t*)buf;
  const uint8_t* f = pkt->payload;
  if (f[0] != 0x40) return;  // nur Probe Request
  const uint8_t* a = f + 10;
  uint32_t h = probeSalt;
  for (int i = 0; i < 6; i++) h = (h ^ a[i]) * 16777619u;  // FNV-1a mit Zufallssalz
  portENTER_CRITICAL(&probeMux);
  bool found = false;
  for (int i = 0; i < probeCount; i++)
    if (probeHash[i] == h) {
      found = true;
      break;
    }
  if (!found && probeCount < PROBE_MAX) probeHash[probeCount++] = h;
  portEXIT_CRITICAL(&probeMux);
}
// Mitlauschen nur im Heim-WLAN ohne Einrichtungs-WLAN (stört sonst den Zugangspunkt)
static void sniff(bool on) {
  on = on && cProbes;
  if (on == sniffing) return;
  if (on) {
    wifi_promiscuous_filter_t flt = {.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT};
    esp_wifi_set_promiscuous_filter(&flt);
    esp_wifi_set_promiscuous_rx_cb(&onSniff);
  }
  esp_wifi_set_promiscuous(on);
  sniffing = on;
}

static void begin(const String& name) {
  if (!active() || started) return;
  // Modem-Sleep (Pflicht neben Bluetooth) ist schon in setup() vor WiFi.mode() gesetzt – hier nicht erneut umschalten
  lock = xSemaphoreCreateMutex();
#if MD_BLE
  if (!ble::started) {  // ble::begin() hat NimBLE meist schon gestartet
    NimBLEDevice::init(name.c_str());
    ble::started = true;
  }
  scanner = NimBLEDevice::getScan();
  scanner->setScanCallbacks(&scanCb, true);
  scanner->setMaxResults(0);     // 1.18.25: Funde nicht speichern – sie gehen direkt an den Rückruf (spart je Gerät Speicher)
  scanner->setActiveScan(true);  // Scan-Antworten liefern die Namen
  scanner->setInterval(100);     // ms
  scanner->setWindow(50);        // halbe Zeit für WLAN und Weboberfläche
  client = NimBLEDevice::createClient();
#else
  BLEDevice::init(name.c_str());
  scanner = BLEDevice::getScan();
  scanner->setAdvertisedDeviceCallbacks(new Callback(), true);
  scanner->setActiveScan(true);  // Scan-Antworten liefern die Namen
  scanner->setInterval(160);
  scanner->setWindow(80);  // halbe Zeit für WLAN und Weboberfläche
  client = BLEDevice::createClient();
#endif
  probeSalt = esp_random();
  cBleSeconds = constrain(cBleSeconds, 2, 30);
  started = true;
}

// BLE-Befehl der Gerätebrücke ausführen (blockiert kurz)
static void runJob(JsonObject job) {
  JsonObject r = results["results"].add<JsonObject>();
  r["id"] = job["id"];
  String mac = job["mac"] | "";
  String op = job["op"] | "read";
  String svc = job["service"] | "";
  String chr = job["char"] | "";
  String hex = job["hex"] | "";
  uint8_t type = MD_ADDR_PUBLIC;
  xSemaphoreTake(lock, portMAX_DELAY);
  auto it = addrType.find(mac);
  if (it != addrType.end()) type = it->second;
  xSemaphoreGive(lock);
#if MD_BLE
  bool ok = client->connect(NimBLEAddress(std::string(mac.c_str()), type));
  if (!ok && type == MD_ADDR_PUBLIC) ok = client->connect(NimBLEAddress(std::string(mac.c_str()), (uint8_t)MD_ADDR_RANDOM));
#else
  bool ok = client->connect(BLEAddress(mac.c_str()), (MD_ADDR_T)type);
  if (!ok && type == MD_ADDR_PUBLIC) ok = client->connect(BLEAddress(mac.c_str()), (MD_ADDR_T)MD_ADDR_RANDOM);
#endif
  if (!ok) {
    r["ok"] = false;
    r["error"] = "Verbindung fehlgeschlagen";
    return;
  }
#if MD_BLE
  NimBLERemoteService* s = client->getService(NimBLEUUID(svc.c_str()));
  NimBLERemoteCharacteristic* c = s ? s->getCharacteristic(NimBLEUUID(chr.c_str())) : nullptr;
#else
  BLERemoteService* s = client->getService(BLEUUID(svc.c_str()));
  BLERemoteCharacteristic* c = s ? s->getCharacteristic(BLEUUID(chr.c_str())) : nullptr;
#endif
  if (!c) {
    r["ok"] = false;
    r["error"] = s ? "Merkmal nicht gefunden" : "Dienst nicht gefunden";
  } else if (op == "write") {
    uint8_t buf[256];
    size_t n = fromHex(hex, buf, sizeof(buf));
    c->writeValue(buf, n, c->canWrite());
    r["ok"] = true;
  } else if (c->canRead()) {
    auto v = c->readValue();
    r["ok"] = true;
#if MD_BLE
    r["hex"] = toHex(v.data(), v.size());
#else
    r["hex"] = toHex((const uint8_t*)v.c_str(), v.length());
#endif
  } else {
    r["ok"] = false;
    r["error"] = "Merkmal nicht lesbar";
  }
  client->disconnect();
}

// Bericht zusammenstellen. WLAN-Suche läuft hier kurz (2–3 s) – dafür ist die Bluetooth-Suche gerade pausiert.
static void build(JsonDocument& doc, const String& name, const char* fw) {
  doc["scanner"] = name;
  doc["fw"] = fw;
  if (cCommands) doc["caps"].add("gatt");
  std::vector<std::pair<String, Seen>> list;
  xSemaphoreTake(lock, portMAX_DELAY);
  for (auto& kv : seen) list.push_back(kv);
  seen.clear();
  xSemaphoreGive(lock);
  std::sort(list.begin(), list.end(), [](const std::pair<String, Seen>& a, const std::pair<String, Seen>& b) { return a.second.rssi > b.second.rssi; });
  JsonArray ble = doc["ble"].to<JsonArray>();
  int nb = 0;
  for (auto& kv : list) {
    if (nb >= 120) break;
    nb++;
    JsonObject o = ble.add<JsonObject>();
    o["mac"] = kv.first;
    o["rssi"] = kv.second.rssi;
    o["adv"] = kv.second.adv + kv.second.rsp;
  }
  lastBle = nb;
  if (cWifi) {
    bool was = sniffing;
    sniff(false);
    if (blockHook) blockHook(true);  // dauert Sekunden: andere Aufgaben (MQTT) dürfen solange arbeiten
    int n = WiFi.scanNetworks(false, true);
    if (blockHook) blockHook(false);
    JsonArray w = doc["wifi"].to<JsonArray>();
    for (int i = 0; i < n && i < 60; i++) {
      JsonObject o = w.add<JsonObject>();
      o["bssid"] = WiFi.BSSIDstr(i);
      o["ssid"] = WiFi.SSID(i);
      o["rssi"] = WiFi.RSSI(i);
      o["ch"] = WiFi.channel(i);
    }
    WiFi.scanDelete();
    sniff(was);
  }
  if (cProbes) {
    portENTER_CRITICAL(&probeMux);
    doc["probes"] = probeCount;
    probeCount = 0;
    portEXIT_CRITICAL(&probeMux);
    probeSalt = esp_random();  // neue Hashes je Intervall – nichts lässt sich über Berichte hinweg verfolgen
  }
  if (results["results"].size() > 0) doc["results"] = results["results"];
}

// Antwort von machsdir.io: Intervall und Befehle
static void answer(int code, const String& resp) {
  lastCode = code;
  if (code != 200) return;  // Ergebnisse bleiben für den nächsten Versuch
  results.clear();
  JsonDocument in;
  if (deserializeJson(in, resp)) return;
  long iv = in["interval"] | 30;
  intervalMs = (uint32_t)constrain(iv, 10L, 600L) * 1000;
  if (cCommands) {
    JsonArray jobs = in["jobs"].as<JsonArray>();
    if (jobs.size()) {
      scanner->stop();
      scanning = false;
      for (JsonObject j : jobs) runJob(j);
    }
  }
}

// In loop(): Suchlauf im Hintergrund weiterlaufen lassen; true = Bericht fällig
static bool loop(bool online, bool apOn) {
  stable();
  if (!started) return false;
  sniff(online && !apOn);
  bool due = online && millis() - lastReport >= intervalMs;
  if (!scanning && !due) {
    scanner->clearResults();
#if MD_BLE
    scanning = scanner->start(cBleSeconds * 1000, false, true);  // ms; Ende meldet onScanEnd
#else
    scanning = scanner->start(cBleSeconds, onDone, false);
#endif
  }
  return due && !scanning;  // erst berichten, wenn der Suchlauf fertig ist
}
#else
static void begin(const String&) {}
static void build(JsonDocument&, const String&, const char*) {}
static void answer(int, const String&) {}
static bool loop(bool, bool) { return false; }
#endif

static void state(JsonObject o) {
  o["mode"] = cMode;
  o["safe"] = safe;
  o["available"] = (bool)MD_SCAN;
  o["wifi"] = cWifi;
  o["probes"] = cProbes;
  o["commands"] = cCommands;
  o["ble"] = lastBle;
  o["code"] = lastCode;
  o["ago"] = lastReport ? (millis() - lastReport) / 1000 : -1;
}

}  // namespace scan
