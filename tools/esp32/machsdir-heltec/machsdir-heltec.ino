/*
  machsdir Funk-Scanner für Heltec WiFi LoRa 32 V3 / V4
  -----------------------------------------------------
  Sucht Bluetooth-LE-Geräte (BTHome/Shelly BLU, RuuviTag, Xiaomi ATC/pvvx, iBeacon) und WLAN-Netze
  und meldet sie an eine machsdir-Schnittstelle „Funk-Scanner“. Vier Betriebsarten:

    MODE_WIFI           wie der ESP32-Scanner: Bericht per WLAN direkt an machsdir
    MODE_WIFI + Gateway zusätzlich LoRa-Pakete von Knoten empfangen und weiterleiten
    MODE_LORA           LoRa-Knoten ohne WLAN (Garten, Scheune, Keller): funkt verschlüsselt an ein Gateway
    MODE_TTN            LoRaWAN über The Things Network – TTN leitet per Webhook an dieselbe Adresse weiter

  Das OLED zeigt den Zustand; die PRG-Taste schaltet es wieder ein. Mit cSleep schläft der
  Heltec zwischen zwei Berichten (Akku/Solar) – dann ohne Gerätebrücke-Befehle und ohne Gateway.

  Installieren:
    a) Im Browser: machsdir → Funk-Scanner → Einrichtung → Heltec → „Im Browser installieren“ (Chrome/Edge).
       Danach stellt dieselbe Seite WLAN, Adresse, Betriebsart usw. über USB ein – kein Kompilieren nötig.
    b) Arduino IDE: Boardverwalter „esp32“ von Espressif (Core 3.x), Board „Heltec WiFi LoRa 32(V3)“
       (passt auch für die V4). Bibliotheken „ArduinoJson“ (7.x) und „RadioLib“ (7.x, NICHT 8).
       Die Werte unten sind Vorgaben; was im Browser eingestellt wurde, hat Vorrang.
  Nicht für die „V4-R8“ (ESP32-S3R8): andere Belegung.

  Lizenz: MIT – machsdir.io
*/

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <BLEDevice.h>
#include <BLEScan.h>
#include <BLEAdvertisedDevice.h>
#include <Preferences.h>
#include <RadioLib.h>
#include <esp_sleep.h>
#include <map>
#include <vector>
#include <algorithm>
#include "board.h"
#include "oled.h"
#include "frame.h"
#include "mdcfg.h"

#if RADIOLIB_VERSION_MAJOR >= 8
#error "Bitte RadioLib 7.x installieren (Bibliotheksverwalter → RadioLib → Version 7.7.1). Version 8 hat eine neue Schnittstelle."
#endif

// ============ Vorgaben (im Browser änderbar, siehe mdcfg.h) ============
// Betriebsart: 1 = WLAN, 2 = LoRa-Knoten ohne WLAN, 3 = LoRaWAN/TTN
static int    cMode       = 1;
static bool   cGateway    = false;              // nur WLAN: Pakete von LoRa-Knoten empfangen und weiterleiten
static int    cBoard      = 0;                  // 3 = V3, 4 = V4, 0 = automatisch (V4 hat 16 MB Flash, V3 8 MB)
static String cName       = "heltec-garten";    // Name dieses Scanners in machsdir (LoRa: max. 24 Zeichen)
// --- WLAN ---
static String cSsid       = "DEIN-WLAN";
static String cPass       = "DEIN-PASSWORT";
static String cUrl        = "https://api.machsdir.io/v1/in/DEIN-SCHLUESSEL";  // Eingangsadresse aus machsdir
static String cSecret     = "";                 // nur falls in der Schnittstelle ein Geheimnis eingetragen ist
static bool   cCommands   = true;               // BLE-Befehle der Gerätebrücke ausführen (nicht im Tiefschlaf)
// --- LoRa-Funkstrecke (Knoten und Gateway gleich einstellen) ---
static String cLoraKey    = "bitte-aendern";    // gemeinsames Passwort, verschlüsselt die Funkstrecke
static int    cLoraKhz    = 869525;             // kHz. EU: 869525 (10 % Sendezeit erlaubt). USA: 915000
static int    cLoraSf     = 9;                  // 7 = schnell, 12 = weit
static int    cLoraDbm    = 14;                 // Sendeleistung an der Antenne (EU: max. 14)
static int    cLoraEvery  = 60;                 // Sekunden zwischen Paketen (ohne Tiefschlaf)
// --- LoRaWAN / TTN (Werte aus der TTN-Konsole, als Hex) ---
static String cJoinEui    = "0000000000000000";
static String cDevEui     = "0000000000000000";
static String cAppKey     = "00000000000000000000000000000000";
static int    cTtnEvery   = 900;                // Sekunden – TTN erlaubt ca. 30 s Sendezeit pro Tag
// --- Allgemein ---
static bool   cScanWifi   = true;               // WLAN-Netze in Reichweite melden
static int    cBleSeconds = 6;                  // Dauer eines BLE-Suchlaufs
static bool   cBattery    = true;               // Akkuspannung melden
static int    cBatCtrl    = -1;                 // Akku-Messung: -1 automatisch, 1 = ADC_Ctrl HIGH, 0 = LOW
static int    cSleep      = 0;                  // 0 = immer wach, sonst Tiefschlaf zwischen Berichten (Sekunden)
static int    cDisplay    = 60;                 // OLED nach Start/Tastendruck so lange an, 0 = immer an
// ======================================================================

static mdcfg::Field FIELDS[] = {
    {"mode", mdcfg::INT, &cMode, false},       {"gateway", mdcfg::BOOL, &cGateway, false},   {"board", mdcfg::INT, &cBoard, false},
    {"name", mdcfg::STR, &cName, false},       {"ssid", mdcfg::STR, &cSsid, false},          {"pass", mdcfg::STR, &cPass, true},
    {"url", mdcfg::STR, &cUrl, false},         {"secret", mdcfg::STR, &cSecret, true},       {"commands", mdcfg::BOOL, &cCommands, false},
    {"lora_key", mdcfg::STR, &cLoraKey, true}, {"lora_khz", mdcfg::INT, &cLoraKhz, false},   {"lora_sf", mdcfg::INT, &cLoraSf, false},
    {"lora_dbm", mdcfg::INT, &cLoraDbm, false}, {"lora_every", mdcfg::INT, &cLoraEvery, false},
    {"join_eui", mdcfg::STR, &cJoinEui, false}, {"dev_eui", mdcfg::STR, &cDevEui, false},    {"app_key", mdcfg::STR, &cAppKey, true},
    {"ttn_every", mdcfg::INT, &cTtnEvery, false}, {"scan_wifi", mdcfg::BOOL, &cScanWifi, false}, {"ble_seconds", mdcfg::INT, &cBleSeconds, false},
    {"battery", mdcfg::BOOL, &cBattery, false}, {"bat_ctrl", mdcfg::INT, &cBatCtrl, false},  {"sleep", mdcfg::INT, &cSleep, false},
    {"display", mdcfg::INT, &cDisplay, false},
};

enum { MODE_WIFI = 1, MODE_LORA = 2, MODE_TTN = 3 };
static int mode = MODE_WIFI;
static bool gateway = false;
static bool configured = false;
static uint64_t joinEui = 0, devEui = 0;
static uint8_t appKey[16];

#define FW "machsdir-heltec/1.1"

// ---------- Zustand ----------
struct Seen {
  int rssi;
  uint8_t adv[31], advLen;  // Werbedaten mit Messwerten
  uint8_t rsp[31], rspLen;  // Scan-Antwort (meist der Name)
  uint8_t type;             // Adresstyp für Verbindungen
};
static std::map<uint64_t, Seen> seen;
static SemaphoreHandle_t lock;
static BLEScan* scanner;
static BLEClient* client;
static Oled oled;
static Preferences prefs;
static frame::Keys keys;
static uint32_t nodeId = 0;
static uint32_t intervalMs = 30000;
static uint32_t lastReport = 0, displayUntil = 0;
static JsonDocument results;
static int batMv = 0;
static String status = "Start …", line4 = "";
static int boardV = 3;
static int lastBle = 0, lastSensors = 0, lastWifi = 0;

static RTC_DATA_ATTR uint32_t loraSeq = 0;
static RTC_DATA_ATTR uint32_t wakeups = 0;

SX1262 radio = new Module(board::LORA_NSS, board::LORA_DIO1, board::LORA_RST, board::LORA_BUSY);
static bool radioOk = false;
LoRaWANNode node(&radio, &EU868);
static RTC_DATA_ATTR uint8_t lwSession[RADIOLIB_LORAWAN_SESSION_BUF_SIZE];
static RTC_DATA_ATTR bool lwJoined = false;
static RTC_DATA_ATTR uint32_t lwBackoff = 60;

// ---------- Hilfen ----------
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
static String macStr(uint64_t m) {
  char b[18];
  snprintf(b, sizeof b, "%02X:%02X:%02X:%02X:%02X:%02X", (int)(m >> 40) & 255, (int)(m >> 32) & 255, (int)(m >> 24) & 255,
           (int)(m >> 16) & 255, (int)(m >> 8) & 255, (int)m & 255);
  return b;
}
static uint64_t macNum(const uint8_t* p) {
  uint64_t m = 0;
  for (int i = 0; i < 6; i++) m = m << 8 | p[i];
  return m;
}
static void macBytes(uint64_t m, uint8_t* out) {
  for (int i = 5; i >= 0; i--, m >>= 8) out[i] = m & 255;
}
static bool sleeping() { return cSleep > 0 && !gateway; }

// ---------- Anzeige ----------
static const char* modeName() {
  return mode == MODE_TTN ? "TTN" : mode == MODE_LORA ? "LoRa" : gateway ? "WLAN+GW" : "WLAN";
}
static void draw() {
  if (!oled.ok()) return;
  if (cDisplay > 0 && (int32_t)(millis() - displayUntil) > 0) {
    oled.power(false);
    return;
  }
  oled.power(true);
  oled.clear();
  char h[24];
  snprintf(h, sizeof h, " machsdir V%d %s", boardV, modeName());
  oled.text(0, h, true);
  String l1;
  if (mode == MODE_WIFI) l1 = WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : String("WLAN getrennt");
  else {
    char b[22];
    snprintf(b, sizeof b, "Knoten %08lx", (unsigned long)nodeId);
    l1 = b;
  }
  oled.text(1, l1);
  char c[24];
  snprintf(c, sizeof c, "BLE %d Sens %d WL %d", lastBle, lastSensors, lastWifi);
  oled.text(2, c);
  oled.text(3, status);
  oled.text(4, line4);
  if (batMv) {
    char b[22];
    int pct = constrain(map(batMv, 3300, 4200, 0, 100), 0, 100);
    snprintf(b, sizeof b, "Akku %.2fV %d%%", batMv / 1000.0, pct);
    oled.text(5, b);
    oled.bar(5, pct);
  } else {
    oled.text(5, cName.c_str());
  }
  oled.show();
}
static void setStatus(const String& s) {
  status = s;
  mdcfg::out.println(s);
  draw();
}
static void wakeDisplay() { displayUntil = millis() + cDisplay * 1000UL; }

// ---------- BLE ----------
class ScanCallback : public BLEAdvertisedDeviceCallbacks {
  void onResult(BLEAdvertisedDevice d) override {
    uint64_t m = macNum(*d.getAddress().getNative());
    uint8_t* p = d.getPayload();
    size_t n = d.getPayloadLength();
    if (n > 31) n = 31;
    uint8_t l = frame::adLength(p, n);
    bool data = frame::hasData(p, l);
    if (xSemaphoreTake(lock, pdMS_TO_TICKS(20)) != pdTRUE) return;
    auto it = seen.find(m);
    if (it == seen.end()) {
      if (seen.size() < 300) {
        Seen s{};
        s.rssi = d.getRSSI();
        s.type = (uint8_t)d.getAddressType();
        if (data) { memcpy(s.adv, p, l); s.advLen = l; } else { memcpy(s.rsp, p, l); s.rspLen = l; }
        seen[m] = s;
      }
    } else {
      Seen& s = it->second;
      if (d.getRSSI() > s.rssi) s.rssi = d.getRSSI();
      if (data) { memcpy(s.adv, p, l); s.advLen = l; } else { memcpy(s.rsp, p, l); s.rspLen = l; }
    }
    xSemaphoreGive(lock);
  }
};

static std::vector<std::pair<uint64_t, Seen>> takeSeen() {
  std::vector<std::pair<uint64_t, Seen>> list;
  xSemaphoreTake(lock, portMAX_DELAY);
  for (auto& kv : seen) list.push_back(kv);
  seen.clear();
  xSemaphoreGive(lock);
  std::sort(list.begin(), list.end(), [](const auto& a, const auto& b) { return a.second.rssi > b.second.rssi; });
  lastBle = list.size();
  lastSensors = 0;
  for (auto& kv : list) lastSensors += kv.second.advLen ? 1 : 0;
  return list;
}

// ---------- WLAN ----------
static bool ensureWifi() {
  if (WiFi.status() == WL_CONNECTED) return true;
  setStatus("WLAN verbinden …");
  WiFi.mode(WIFI_STA);
  WiFi.begin(cSsid.c_str(), cPass.c_str());
  for (int i = 0; i < 40 && WiFi.status() != WL_CONNECTED; i++) mdcfg::wait(250);
  bool ok = WiFi.status() == WL_CONNECTED;
  setStatus(ok ? "WLAN verbunden" : "WLAN fehlgeschlagen");
  return ok;
}

static int scanWifi(std::vector<frame::Wifi>& out) {
  if (mode != MODE_WIFI) WiFi.mode(WIFI_STA);  // nur suchen, nicht verbinden
  int n = WiFi.scanNetworks(false, true);
  for (int i = 0; i < n && i < 60; i++) {
    frame::Wifi w{};
    memcpy(w.bssid, WiFi.BSSID(i), 6);
    w.rssi = (int8_t)WiFi.RSSI(i);
    w.ch = (uint8_t)WiFi.channel(i);
    strncpy(w.ssid, WiFi.SSID(i).c_str(), 32);
    out.push_back(w);
  }
  WiFi.scanDelete();
  if (mode != MODE_WIFI) WiFi.mode(WIFI_OFF);
  lastWifi = out.size();
  return out.size();
}

// ---------- LoRa-Gateway: empfangene Pakete ----------
struct Packet {
  uint32_t node, seq;
  int rssi;
  float snr;
  String b64;
};
static std::vector<Packet> inbox;
static std::map<uint32_t, uint32_t> lastSeq;
static volatile bool rxFlag = false;
static uint32_t gwCount = 0;
static void IRAM_ATTR onRx() { rxFlag = true; }

static String b64(const uint8_t* p, size_t n) {
  static const char* t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  String s;
  for (size_t i = 0; i < n; i += 3) {
    uint32_t v = p[i] << 16 | (i + 1 < n ? p[i + 1] << 8 : 0) | (i + 2 < n ? p[i + 2] : 0);
    s += t[v >> 18 & 63];
    s += t[v >> 12 & 63];
    s += i + 1 < n ? t[v >> 6 & 63] : '=';
    s += i + 2 < n ? t[v & 63] : '=';
  }
  return s;
}

static void loraTask(void*) {
  for (;;) {
    if (!rxFlag) {
      vTaskDelay(pdMS_TO_TICKS(20));
      continue;
    }
    rxFlag = false;
    uint8_t buf[256], plain[256];
    size_t n = radio.getPacketLength();
    int st = radio.readData(buf, n);
    int rssi = (int)radio.getRSSI();
    float snr = radio.getSNR();
    radio.startReceive();
    if (st != RADIOLIB_ERR_NONE) continue;
    uint32_t nd, seq;
    int pn = frame::open(keys, buf, n, plain, nd, seq);
    if (pn < 0) {
      mdcfg::out.printf("LoRa: fremdes oder falsch verschlüsseltes Paket (%u Byte, %d dBm)\n", (unsigned)n, rssi);
      continue;
    }
    xSemaphoreTake(lock, portMAX_DELAY);
    auto it = lastSeq.find(nd);
    bool replay = it != lastSeq.end() && seq <= it->second;
    if (!replay && inbox.size() < 20) {
      lastSeq[nd] = seq;
      inbox.push_back(Packet{nd, seq, rssi, snr, b64(plain, pn)});
      gwCount++;
    }
    xSemaphoreGive(lock);
    char l[24];
    snprintf(l, sizeof l, "LoRa %lu Pk %ddBm", (unsigned long)gwCount, rssi);
    line4 = l;
    mdcfg::out.printf("LoRa: Knoten %08lx #%lu, %d Byte, %d dBm, SNR %.1f%s\n", (unsigned long)nd, (unsigned long)seq, pn, rssi, snr, replay ? " (Wiederholung, verworfen)" : "");
  }
}

// ---------- Funk starten ----------
static bool startRadio() {
  board::fem(true);
  SPI.begin(board::LORA_SCK, board::LORA_MISO, board::LORA_MOSI, board::LORA_NSS);
  float freq = mode == MODE_TTN ? 868.1 : cLoraKhz / 1000.0;
  int st = radio.begin(freq, 125.0, cLoraSf, 7, RADIOLIB_SX126X_SYNC_WORD_PRIVATE, board::radioDbm(cLoraDbm), 8, board::LORA_TCXO, false);
  if (st == RADIOLIB_ERR_NONE) st = radio.setDio2AsRfSwitch(true);
  radioOk = st == RADIOLIB_ERR_NONE;
  if (!radioOk) setStatus("LoRa-Fehler " + String(st));
  return radioOk;
}

// ---------- BLE-Befehl der Gerätebrücke ----------
static void runJob(JsonObject job) {
  JsonObject r = results["results"].add<JsonObject>();
  r["id"] = job["id"];
  String mac = job["mac"] | "";
  String op = job["op"] | "read";
  String svc = job["service"] | "";
  String chr = job["char"] | "";
  String hex = job["hex"] | "";
  uint8_t type = BLE_ADDR_TYPE_PUBLIC;
  uint8_t mb[6];
  if (fromHex(mac.substring(0, 2) + mac.substring(3, 5) + mac.substring(6, 8) + mac.substring(9, 11) + mac.substring(12, 14) + mac.substring(15, 17), mb, 6) == 6) {
    xSemaphoreTake(lock, portMAX_DELAY);
    auto it = seen.find(macNum(mb));
    if (it != seen.end()) type = it->second.type;
    xSemaphoreGive(lock);
  }
  setStatus("Befehl #" + String((int)job["id"]));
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
    c->writeValue(buf, n, c->canWrite());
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

// ---------- Bericht per WLAN ----------
static bool reportWifi() {
  if (!ensureWifi()) return false;
  JsonDocument doc;
  doc["scanner"] = cName.c_str();
  doc["fw"] = FW;
  if (cCommands && !sleeping()) doc["caps"].add("gatt");
  if (batMv) doc["bat"]["mv"] = batMv;
  auto list = takeSeen();
  JsonArray ble = doc["ble"].to<JsonArray>();
  int nb = 0;
  for (auto& kv : list) {
    if (nb++ >= 120) break;
    JsonObject o = ble.add<JsonObject>();
    o["mac"] = macStr(kv.first);
    o["rssi"] = kv.second.rssi;
    o["adv"] = toHex(kv.second.adv, kv.second.advLen) + toHex(kv.second.rsp, kv.second.rspLen);
  }
  if (cScanWifi) {
    std::vector<frame::Wifi> wl;
    scanWifi(wl);
    JsonArray w = doc["wifi"].to<JsonArray>();
    for (auto& x : wl) {
      JsonObject o = w.add<JsonObject>();
      o["bssid"] = macStr(macNum(x.bssid));
      o["ssid"] = x.ssid;
      o["rssi"] = x.rssi;
      o["ch"] = x.ch;
    }
  }
  std::vector<Packet> pk;
  xSemaphoreTake(lock, portMAX_DELAY);
  pk.swap(inbox);
  xSemaphoreGive(lock);
  if (pk.size()) {
    JsonArray la = doc["lora"].to<JsonArray>();
    for (auto& p : pk) {
      JsonObject o = la.add<JsonObject>();
      char id[9];
      snprintf(id, sizeof id, "%08lx", (unsigned long)p.node);
      o["node"] = id;
      o["rssi"] = p.rssi;
      o["snr"] = p.snr;
      o["data"] = p.b64;
    }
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
    setStatus("Fehler HTTP " + String(code));
    mdcfg::out.println(resp.substring(0, 200));
    xSemaphoreTake(lock, portMAX_DELAY);  // Pakete beim nächsten Mal erneut senden
    for (auto& p : pk) if (inbox.size() < 20) inbox.push_back(p);
    xSemaphoreGive(lock);
    return false;
  }
  results.clear();
  JsonDocument in;
  if (deserializeJson(in, resp)) return true;
  lastSensors = in["data"]["sensors"] | lastSensors;
  setStatus("Bericht OK " + String((int)(in["data"]["applied"] | 0)) + " Werte");
  long iv = in["interval"] | 30;
  intervalMs = (uint32_t)constrain(iv, 10L, 600L) * 1000;
  if (cCommands && !sleeping()) {
    JsonArray jobs = in["jobs"];
    if (jobs.size()) {
      scanner->stop();
      for (JsonObject j : jobs) runJob(j);
    }
  }
  return true;
}

// ---------- Nutzdaten für LoRa / LoRaWAN ----------
static size_t buildPayload(uint8_t* out, size_t max) {
  auto list = takeSeen();
  std::vector<frame::Ble> ble;
  for (auto& kv : list) {
    frame::Ble b{};
    macBytes(kv.first, b.mac);
    b.rssi = (int8_t)constrain(kv.second.rssi, -128, 127);
    b.len = kv.second.advLen;
    memcpy(b.adv, kv.second.adv, b.len);
    b.data = b.len > 0;
    ble.push_back(b);
    if (ble.size() >= 60) break;
  }
  std::vector<frame::Wifi> wl;
  if (cScanWifi) scanWifi(wl);
  const char* name = mode == MODE_TTN ? nullptr : cName.c_str();  // bei TTN kommt der Name aus der Geräte-ID
  return frame::build(out, max, name, batMv, lastBle, wl.size(), true, cScanWifi, ble.data(), ble.size(), wl.data(), wl.size());
}

static bool sendLora() {
  if (!radioOk) return false;
  uint8_t plain[200], fr[255];
  size_t n = buildPayload(plain, sizeof plain - frame::OVERHEAD);
  loraSeq++;
  if (loraSeq % 64 == 0) prefs.putUInt("seq", loraSeq);
  size_t fl = frame::seal(keys, nodeId, loraSeq, plain, n, fr, sizeof fr);
  setStatus("LoRa senden …");
  int st = radio.transmit(fr, fl);
  uint32_t air = (uint32_t)(radio.getTimeOnAir(fl) / 1000);
  radio.standby();
  // EU 869.525 MHz: höchstens 10 % Sendezeit
  uint32_t minGap = air * 10;
  if (intervalMs < minGap) intervalMs = minGap;
  char b[24];
  snprintf(b, sizeof b, "#%lu %uB %lums", (unsigned long)loraSeq, (unsigned)fl, (unsigned long)air);
  line4 = b;
  setStatus(st == RADIOLIB_ERR_NONE ? "LoRa gesendet" : "LoRa-Fehler " + String(st));
  return st == RADIOLIB_ERR_NONE;
}

static bool ttnJoin() {
  if (!radioOk) return false;
  node.beginOTAA(joinEui, devEui, appKey, appKey);
  int st;
  Preferences lw;
  lw.begin("lorawan", false);
  if (lw.isKey("nonces")) {
    uint8_t buf[RADIOLIB_LORAWAN_NONCES_BUF_SIZE];
    lw.getBytes("nonces", buf, sizeof buf);
    node.setBufferNonces(buf);
    if (lwJoined) {
      node.setBufferSession(lwSession);
      if (node.activateOTAA() == RADIOLIB_LORAWAN_SESSION_RESTORED) {
        lw.end();
        return true;
      }
    }
  }
  setStatus("TTN beitreten …");
  st = node.activateOTAA();
  lw.putBytes("nonces", node.getBufferNonces(), RADIOLIB_LORAWAN_NONCES_BUF_SIZE);  // DevNonce nie wiederverwenden
  lw.end();
  lwJoined = st == RADIOLIB_LORAWAN_NEW_SESSION;
  setStatus(lwJoined ? "TTN verbunden" : "TTN-Join fehlgeschl. " + String(st));
  if (lwJoined) lwBackoff = 60;
  return lwJoined;
}

static bool sendTtn() {
  if (!radioOk) return false;
  if (!lwJoined && !ttnJoin()) {
    intervalMs = lwBackoff * 1000;
    lwBackoff = std::min<uint32_t>(lwBackoff * 2, 3600);
    return false;
  }
  uint8_t p[222];
  size_t max = node.getMaxPayloadLen();
  if (max > 100) max = 100;  // Fair-Use: kurze Pakete
  size_t n = buildPayload(p, max);
  setStatus("TTN senden …");
  int st = node.sendReceive(p, n, 77);
  memcpy(lwSession, node.getBufferSession(), RADIOLIB_LORAWAN_SESSION_BUF_SIZE);
  char b[24];
  snprintf(b, sizeof b, "TTN %uB max %u", (unsigned)n, (unsigned)max);
  line4 = b;
  setStatus(st >= RADIOLIB_ERR_NONE ? "TTN gesendet" : "TTN-Fehler " + String(st));
  intervalMs = cTtnEvery * 1000UL;
  return st >= RADIOLIB_ERR_NONE;
}

// ---------- Tiefschlaf ----------
static void goSleep() {
  int sec = cSleep;
  if (mode == MODE_TTN) sec = lwJoined ? std::max<int>(sec, cTtnEvery) : std::max<int>(sec, lwBackoff);
  setStatus("Schlafe " + String(sec) + " s");
  mdcfg::wait(cDisplay > 0 && (int32_t)(millis() - displayUntil) < 0 ? 2000 : 50);
  oled.power(false);
  if (radioOk) radio.sleep();
  WiFi.mode(WIFI_OFF);
  board::sleepPins();
  esp_sleep_enable_timer_wakeup((uint64_t)sec * 1000000ULL);
  esp_sleep_enable_ext0_wakeup((gpio_num_t)board::BUTTON, 0);  // PRG-Taste weckt
  esp_deep_sleep_start();
}

// ---------- Start ----------
static uint64_t hex64(const String& s) {
  uint64_t v = 0;
  for (char c : s) {
    int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
    if (d >= 0) v = v << 4 | (uint64_t)d;
  }
  return v;
}

// Sind die nötigen Angaben für die Betriebsart eingetragen?
static bool checkConfig() {
  if (mode == MODE_WIFI) return cSsid.length() && cSsid != "DEIN-WLAN" && cUrl.indexOf("/in/") > 0 && cUrl.indexOf("DEIN-") < 0;
  if (mode == MODE_LORA) return cLoraKey.length() >= 8 && cLoraKey != "bitte-aendern";
  return devEui != 0 && cAppKey.length() == 32 && cAppKey != "00000000000000000000000000000000";
}

void setup() {
  wakeups++;
  bool button = esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT0;
  bool cold = esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_UNDEFINED;
  boardV = cBoard == 3 || cBoard == 4 ? cBoard : board::detect();
  char bn[16];
  snprintf(bn, sizeof bn, "heltec-v%d", boardV);
  mdcfg::begin(FIELDS, sizeof(FIELDS) / sizeof(FIELDS[0]), FW, bn);  // gespeicherte Einstellungen laden
  if (cBoard == 3 || cBoard == 4) boardV = cBoard;
  mode = cMode >= MODE_WIFI && cMode <= MODE_TTN ? cMode : MODE_WIFI;
  gateway = mode == MODE_WIFI && cGateway;
  joinEui = hex64(cJoinEui);
  devEui = hex64(cDevEui);
  fromHex(cAppKey, appKey, 16);
  cBleSeconds = constrain(cBleSeconds, 2, 30);
  cLoraEvery = constrain(cLoraEvery, 10, 3600);
  cTtnEvery = constrain(cTtnEvery, 60, 86400);
  configured = checkConfig();
  board::begin(boardV, cBatCtrl);
  mdcfg::out.printf("\nmachsdir Funk-Scanner " FW " – Heltec V%d, %s\n", boardV, modeName());
  lock = xSemaphoreCreateMutex();
  uint64_t ef = ESP.getEfuseMac();
  nodeId = (uint32_t)(ef >> 16) ^ (uint32_t)ef;
  prefs.begin("machsdir", false);
  if (cold) {
    loraSeq = prefs.getUInt("seq", 0) + 64;  // Zähler steigt auch über Neustarts
    prefs.putUInt("seq", loraSeq);
  }
  frame::derive(cLoraKey.c_str(), keys);
  if (cold || button || cDisplay == 0) wakeDisplay();
  board::vext(true);
  delay(50);
  if (!oled.begin(board::OLED_SDA, board::OLED_SCL, board::OLED_RST)) mdcfg::out.println("Kein OLED gefunden");
  if (cBattery) batMv = board::batteryMv();
  draw();
  if (cold) mdcfg::wait(2500);  // kurz auf Einstellungen aus dem Browser hören
  if (!configured) {
    line4 = "Im Browser einrichten";
    wakeDisplay();
    setStatus("Nicht eingerichtet");
    mdcfg::out.println("Nicht eingerichtet – machsdir → Funk-Scanner → Einrichtung → Heltec → Im Browser einrichten");
    return;
  }

  if (mode != MODE_WIFI || gateway) startRadio();
  if (gateway && radioOk) {
    radio.setPacketReceivedAction(onRx);
    radio.startReceive();
    xTaskCreatePinnedToCore(loraTask, "lora", 6144, nullptr, 2, nullptr, 1);
    line4 = "LoRa: warte …";
  }
  if (mode == MODE_WIFI) ensureWifi();

  BLEDevice::init(cName.c_str());
  scanner = BLEDevice::getScan();
  scanner->setAdvertisedDeviceCallbacks(new ScanCallback(), true);
  scanner->setActiveScan(true);
  scanner->setInterval(160);
  scanner->setWindow(mode == MODE_WIFI ? 80 : 150);
  client = BLEDevice::createClient();

  if (sleeping()) {  // ein Durchgang, dann schlafen
    setStatus("Suche BLE …");
    scanner->start(cBleSeconds, false);
    scanner->clearResults();
    if (mode == MODE_WIFI) reportWifi();
    else if (mode == MODE_LORA) sendLora();
    else sendTtn();
    goSleep();
  }
  if (mode == MODE_LORA) intervalMs = cLoraEvery * 1000UL;
  if (mode == MODE_TTN) intervalMs = 15000;  // erster Versuch bald nach dem Start
  lastReport = millis() - intervalMs + 8000;  // erster Bericht nach einem Suchlauf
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
  static bool btn = false;
  bool b = digitalRead(board::BUTTON) == LOW;
  if (b && !btn) wakeDisplay();
  btn = b;

  scanner->start(cBleSeconds, false);
  scanner->clearResults();
  bool due = millis() - lastReport >= intervalMs;
  if (gateway) {
    xSemaphoreTake(lock, portMAX_DELAY);
    due = due || !inbox.empty();  // Knotenpakete sofort weitergeben
    xSemaphoreGive(lock);
  }
  if (due) {
    lastReport = millis();
    if (cBattery) batMv = board::batteryMv();
    if (mode == MODE_WIFI) reportWifi();
    else if (mode == MODE_LORA) {
      sendLora();
      intervalMs = std::max<uint32_t>(intervalMs, cLoraEvery * 1000UL);
    } else sendTtn();
  }
  draw();
}
