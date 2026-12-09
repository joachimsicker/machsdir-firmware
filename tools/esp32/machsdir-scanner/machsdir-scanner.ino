/*
  machsdir Funk-Scanner für ESP32
  ---------------------------------
  Meldet alle 30 Sekunden an eine machsdir-Schnittstelle „Funk-Scanner“:
    - Bluetooth-LE-Werbepakete (machsdir entschlüsselt BTHome/Shelly BLU, RuuviTag, Xiaomi ATC/pvvx, iBeacon)
    - WLAN-Netze in Reichweite (optional)
    - Anzahl suchender Handys (optional, nur Anzahl – Adressen werden nur gehasht im RAM gehalten und nie gesendet)
  und führt BLE-Befehle der machsdir-Gerätebrücke aus (Geräte mit eingetragener MAC-Adresse).

  Installieren:
    a) Im Browser: machsdir → Funk-Scanner → Einrichtung → ESP32 → „Im Browser installieren“ (Chrome/Edge),
       danach WLAN, Adresse und Namen auf derselben Seite über USB einstellen – kein Kompilieren nötig.
    b) Arduino IDE:
       1. Boardverwalter: „esp32“ von Espressif (Core 2.x oder 3.x)
       2. Bibliothek: „ArduinoJson“ von Benoit Blanchon (Version 7)
       3. Board: „ESP32 Dev Module“ (oder ESP32-S3 / -C3)
          Partition Scheme: „Huge APP (3MB No OTA/1MB SPIFFS)“ – WLAN + Bluetooth brauchen Platz
       4. Unten WLAN, Adresse und Namen eintragen, hochladen, seriellen Monitor (115200) öffnen.
       Die Werte unten sind Vorgaben; was im Browser eingestellt wurde, hat Vorrang.

  Lizenz: MIT – machsdir.io
*/

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <BLEDevice.h>
#include <BLEScan.h>
#include <BLEAdvertisedDevice.h>
#include <esp_wifi.h>
#include <map>
#include <vector>
#include <algorithm>
#include "mdcfg.h"

// ============ Vorgaben (im Browser änderbar, siehe mdcfg.h) ============
static String cSsid      = "DEIN-WLAN";
static String cPass      = "DEIN-PASSWORT";
static String cUrl       = "https://api.machsdir.io/v1/in/DEIN-SCHLUESSEL";  // Eingangsadresse aus machsdir
static String cSecret    = "";             // nur falls in der Schnittstelle ein Geheimnis eingetragen ist
static String cName      = "esp32-flur";   // Name dieses Scanners in machsdir
static bool   cScanWifi  = true;           // WLAN-Netze in Reichweite melden
static bool   cProbes    = true;           // suchende Handys zählen (anonym)
static bool   cCommands  = true;           // BLE-Befehle der Gerätebrücke ausführen
static int    cBleSeconds = 6;             // Dauer eines BLE-Suchlaufs
static int    cMaxBle    = 120;            // höchstens so viele BLE-Geräte je Bericht (stärkstes Signal zuerst)
// ======================================================================

static mdcfg::Field FIELDS[] = {
    {"name", mdcfg::STR, &cName, false},   {"ssid", mdcfg::STR, &cSsid, false},         {"pass", mdcfg::STR, &cPass, true},
    {"url", mdcfg::STR, &cUrl, false},     {"secret", mdcfg::STR, &cSecret, true},      {"scan_wifi", mdcfg::BOOL, &cScanWifi, false},
    {"probes", mdcfg::BOOL, &cProbes, false}, {"commands", mdcfg::BOOL, &cCommands, false}, {"ble_seconds", mdcfg::INT, &cBleSeconds, false},
    {"max_ble", mdcfg::INT, &cMaxBle, false},
};
static bool configured = false;

#define FW "machsdir-esp32/1.1"

struct Seen {
  int rssi;
  String adv;   // Werbedaten mit Messwerten
  String rsp;   // Scan-Antwort (meist der Name)
};

static std::map<String, Seen> seen;
static std::map<String, uint8_t> addrType;  // Adresstyp (öffentlich/zufällig) für Verbindungen
static SemaphoreHandle_t lock;
static uint32_t intervalMs = 30000;
static uint32_t lastReport = 0;
static JsonDocument results;  // Ergebnisse von Befehlen für den nächsten Bericht
static BLEScan* scanner;
static BLEClient* client;

// --- anonymes Zählen von Probe-Requests (nur Hashes, nur im RAM) ---
static const int PROBE_MAX = 512;
static volatile uint32_t probeHash[PROBE_MAX];
static volatile int probeCount = 0;
static uint32_t probeSalt = 0;
static portMUX_TYPE probeMux = portMUX_INITIALIZER_UNLOCKED;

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

// Enthält die Werbung Messwerte (Dienst- oder Herstellerdaten)?
static bool hasData(const uint8_t* p, size_t n) {
  for (size_t i = 0; i < n;) {
    uint8_t l = p[i];
    if (l == 0 || i + 1 + l > n) break;
    if (p[i + 1] == 0x16 || p[i + 1] == 0xFF) return true;
    i += 1 + l;
  }
  return false;
}

class ScanCallback : public BLEAdvertisedDeviceCallbacks {
  void onResult(BLEAdvertisedDevice d) override {
    String mac = String(d.getAddress().toString().c_str());
    mac.toUpperCase();
    uint8_t* p = d.getPayload();
    size_t n = d.getPayloadLength();
    if (n > 31) n = 31;
    String hex = toHex(p, n);
    bool data = hasData(p, n);
    if (xSemaphoreTake(lock, pdMS_TO_TICKS(20)) != pdTRUE) return;
    if (addrType.size() > 400) addrType.clear();
    addrType[mac] = (uint8_t)d.getAddressType();
    auto it = seen.find(mac);
    if (it == seen.end()) {
      if (seen.size() < 300) seen[mac] = Seen{d.getRSSI(), data ? hex : String(), data ? String() : hex};
    } else {
      if (d.getRSSI() > it->second.rssi) it->second.rssi = d.getRSSI();
      if (data) it->second.adv = hex; else it->second.rsp = hex;
    }
    xSemaphoreGive(lock);
  }
};

static void onSniff(void* buf, wifi_promiscuous_pkt_type_t type) {
  if (type != WIFI_PKT_MGMT) return;
  const wifi_promiscuous_pkt_t* pkt = (const wifi_promiscuous_pkt_t*)buf;
  const uint8_t* f = pkt->payload;
  if (f[0] != 0x40) return;  // nur Probe Request
  const uint8_t* a = f + 10; // Absender
  uint32_t h = probeSalt;
  for (int i = 0; i < 6; i++) h = (h ^ a[i]) * 16777619u;  // FNV-1a mit Zufallssalz
  portENTER_CRITICAL(&probeMux);
  bool found = false;
  for (int i = 0; i < probeCount; i++) if (probeHash[i] == h) { found = true; break; }
  if (!found && probeCount < PROBE_MAX) probeHash[probeCount++] = h;
  portEXIT_CRITICAL(&probeMux);
}

static void sniff(bool on) {
  if (!cProbes) return;
  if (on) {
    wifi_promiscuous_filter_t flt = {.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT};
    esp_wifi_set_promiscuous_filter(&flt);
    esp_wifi_set_promiscuous_rx_cb(&onSniff);
  }
  esp_wifi_set_promiscuous(on);
}

static void ensureWifi() {
  if (WiFi.status() == WL_CONNECTED) return;
  mdcfg::out.printf("WLAN „%s“ …", cSsid.c_str());
  WiFi.mode(WIFI_STA);
  WiFi.begin(cSsid.c_str(), cPass.c_str());
  for (int i = 0; i < 40 && WiFi.status() != WL_CONNECTED; i++) {
    mdcfg::wait(500);
    mdcfg::out.print(".");
  }
  mdcfg::out.println(WiFi.status() == WL_CONNECTED ? " verbunden: " + WiFi.localIP().toString() : String(" fehlgeschlagen"));
  if (WiFi.status() == WL_CONNECTED) sniff(true);
}

// ---------- BLE-Befehl ausführen ----------
static void runJob(JsonObject job) {
  JsonObject r = results["results"].add<JsonObject>();
  r["id"] = job["id"];
  String mac = job["mac"] | "";
  String op = job["op"] | "read";
  String svc = job["service"] | "";
  String chr = job["char"] | "";
  String hex = job["hex"] | "";
  uint8_t type = BLE_ADDR_TYPE_PUBLIC;
  xSemaphoreTake(lock, portMAX_DELAY);
  auto it = addrType.find(mac);
  if (it != addrType.end()) type = it->second;
  xSemaphoreGive(lock);

  mdcfg::out.printf("Befehl #%d: %s %s @ %s\n", (int)job["id"], op.c_str(), chr.c_str(), mac.c_str());
  bool ok = client->connect(BLEAddress(mac.c_str()), (esp_ble_addr_type_t)type);
  if (!ok && type == BLE_ADDR_TYPE_PUBLIC) ok = client->connect(BLEAddress(mac.c_str()), BLE_ADDR_TYPE_RANDOM);
  if (!ok) {
    r["ok"] = false;
    r["error"] = "Verbindung fehlgeschlagen";
    return;
  }
  BLERemoteService* s = client->getService(BLEUUID(svc.c_str()));
  BLERemoteCharacteristic* c = s ? s->getCharacteristic(BLEUUID(chr.c_str())) : nullptr;
  if (!c) {
    r["ok"] = false;
    r["error"] = s ? "Merkmal nicht gefunden" : "Dienst nicht gefunden";
  } else if (op == "write") {
    uint8_t buf[256];
    size_t n = fromHex(hex, buf, sizeof(buf));
    bool resp = c->canWrite();
    c->writeValue(buf, n, resp);
    r["ok"] = true;
  } else if (c->canRead()) {
    auto v = c->readValue();
    r["ok"] = true;
    r["hex"] = toHex((const uint8_t*)v.c_str(), v.length());
  } else {
    r["ok"] = false;
    r["error"] = "Merkmal nicht lesbar";
  }
  client->disconnect();
}

// ---------- Bericht ----------
static void report() {
  JsonDocument doc;
  doc["scanner"] = cName.c_str();
  doc["fw"] = FW;
  if (cCommands) doc["caps"].add("gatt");

  // BLE: stärkste zuerst
  std::vector<std::pair<String, Seen>> list;
  xSemaphoreTake(lock, portMAX_DELAY);
  for (auto& kv : seen) list.push_back(kv);
  seen.clear();
  xSemaphoreGive(lock);
  std::sort(list.begin(), list.end(), [](const auto& a, const auto& b) { return a.second.rssi > b.second.rssi; });
  JsonArray ble = doc["ble"].to<JsonArray>();
  int nb = 0;
  for (auto& kv : list) {
    if (nb >= cMaxBle) break;
    nb++;
    JsonObject o = ble.add<JsonObject>();
    o["mac"] = kv.first;
    o["rssi"] = kv.second.rssi;
    o["adv"] = kv.second.adv + kv.second.rsp;
  }

  if (cScanWifi) {
    sniff(false);
    int n = WiFi.scanNetworks(false, true);
    JsonArray w = doc["wifi"].to<JsonArray>();
    for (int i = 0; i < n && i < 60; i++) {
      JsonObject o = w.add<JsonObject>();
      o["bssid"] = WiFi.BSSIDstr(i);
      o["ssid"] = WiFi.SSID(i);
      o["rssi"] = WiFi.RSSI(i);
      o["ch"] = WiFi.channel(i);
    }
    WiFi.scanDelete();
    sniff(true);
  }
  if (cProbes) {
    portENTER_CRITICAL(&probeMux);
    doc["probes"] = probeCount;
    probeCount = 0;
    portEXIT_CRITICAL(&probeMux);
    probeSalt = esp_random();  // neue Hashes je Intervall – nichts lässt sich über Berichte hinweg verfolgen
  }
  if (results["results"].size() > 0) doc["results"] = results["results"];

  String body;
  serializeJson(doc, body);
  HTTPClient http;
  WiFiClientSecure tls;
  WiFiClient plain;
  String url = cUrl;
  if (url.startsWith("https")) {
    tls.setInsecure();  // einfach: ohne Zertifikatsprüfung. Für mehr Sicherheit tls.setCACert(…) verwenden.
    http.begin(tls, url);
  } else {
    http.begin(plain, url);
  }
  http.addHeader("Content-Type", "application/json");
  if (cSecret.length()) http.addHeader("X-Machsdir-Secret", cSecret.c_str());
  http.setTimeout(15000);
  int code = http.POST(body);
  String resp = http.getString();
  http.end();
  if (code != 200) {
    mdcfg::out.printf("Bericht: HTTP %d %s\n", code, resp.substring(0, 200).c_str());
    return;  // Ergebnisse bleiben für den nächsten Versuch erhalten
  }
  results.clear();
  JsonDocument in;
  if (deserializeJson(in, resp)) return;
  mdcfg::out.printf("Bericht: %d BLE, %d Sensoren, %d Werte weitergegeben\n", nb, (int)(in["data"]["sensors"] | 0), (int)(in["data"]["applied"] | 0));
  long iv = in["interval"] | 30;
  if (iv < 10) iv = 10;
  if (iv > 600) iv = 600;
  intervalMs = (uint32_t)iv * 1000;
  if (cCommands) {
    JsonArray jobs = in["jobs"];
    if (jobs.size()) {
      scanner->stop();
      for (JsonObject j : jobs) runJob(j);
    }
  }
}

void setup() {
  mdcfg::begin(FIELDS, sizeof(FIELDS) / sizeof(FIELDS[0]), FW, "esp32");  // gespeicherte Einstellungen laden
  cBleSeconds = constrain(cBleSeconds, 2, 30);
  cMaxBle = constrain(cMaxBle, 10, 300);
  mdcfg::wait(2500);  // kurz auf Einstellungen aus dem Browser hören
  mdcfg::out.println("\nmachsdir Funk-Scanner " FW);
  configured = cSsid.length() && cSsid != "DEIN-WLAN" && cUrl.indexOf("/in/") > 0 && cUrl.indexOf("DEIN-") < 0;
  if (!configured) {
    mdcfg::out.println("Nicht eingerichtet – machsdir → Funk-Scanner → Einrichtung → ESP32 → Im Browser einrichten");
    return;
  }
  lock = xSemaphoreCreateMutex();
  ensureWifi();
  BLEDevice::init(cName.c_str());
  scanner = BLEDevice::getScan();
  scanner->setAdvertisedDeviceCallbacks(new ScanCallback(), true);
  scanner->setActiveScan(true);  // Scan-Antworten liefern die Namen
  scanner->setInterval(160);
  scanner->setWindow(80);        // halbe Zeit für WLAN
  client = BLEDevice::createClient();
  probeSalt = esp_random();
}

void loop() {
  mdcfg::poll();
  if (!configured) {
    static uint32_t last = 0;
    if (millis() - last > 30000) {
      last = millis();
      mdcfg::out.println("Nicht eingerichtet – warte auf Einstellungen (MDCFG)");
    }
    delay(20);
    return;
  }
  ensureWifi();
  scanner->start(cBleSeconds, false);
  scanner->clearResults();
  if (millis() - lastReport >= intervalMs && WiFi.status() == WL_CONNECTED) {
    lastReport = millis();
    report();
  }
}
