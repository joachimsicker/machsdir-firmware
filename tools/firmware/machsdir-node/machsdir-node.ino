/*
  machsdir Sensor – Selbstbau-Sensoren für ESP32, ESP32-S2/S3/C3/C6/P4, Heltec V3/V4, Raspberry Pi Pico W / Pico 2 W / Pico
  ------------------------------------------------------------------------------------------------------------------------
  WLAN-Boards:
  - Erster Start (oder kein WLAN erreichbar): eigenes WLAN „machsdir-XXXX“ mit Einrichtungsseite (192.168.4.1)
  - Im Heim-WLAN: Weboberfläche unter http://machsdir-xxxx.local bzw. der IP-Adresse (Heltec: steht auf dem Display)
    → Geräteschlüssel (mdk_…) aus machsdir eintragen, angeschlossene Module einschalten, Pins wählen
  Pico ohne W: meldet als Zeile „MDREP {…}“ über USB; `machsdir sensor --serial` reicht das an machsdir weiter.
  - Meldet alle INTERVAL Sekunden; Bewegung und Tür/Fenster sofort
  - Module: DS18B20/DS1820, BH1750, BME280/BMP280, PIR, Reed-Kontakt, Bodenfeuchte, LDR, HC-SR04
  - Einrichtung auch über USB (MDCFG-Protokoll, z. B. aus machsdir im Browser)

  Installieren:
    a) ESP32: machsdir → Schnittstellen → Selbstbau-Sensor → „Firmware im Browser installieren“ (Chrome/Edge)
       Pico: .uf2-Datei mit gedrückter BOOTSEL-Taste auf das Laufwerk ziehen
    b) Arduino IDE: Bibliotheken „ArduinoJson“ (7.x), „OneWire“, „DallasTemperature“.
       ESP32: Boardverwalter „esp32“ (Espressif, Core 3.x). Heltec: Board „Heltec WiFi LoRa 32(V3)“ (gilt auch für V4)
       oder ein ESP32-S3-Board mit -DMD_HELTEC. Pico: Boardverwalter „Raspberry Pi Pico/RP2040/RP2350“ (Earle Philhower).
    Vor dem Kompilieren: tools/dev/sync-firmware.sh (kopiert die gemeinsamen Dateien aus tools/firmware/common).

  Heltec V3/V4: Funkstrecke ohne LoRaWAN-Netz (lora.h) – Sender, Empfänger, Repeater, Kurznachrichten.
    Bibliothek „RadioLib“ (7.x). Region in der Weboberfläche wählen – vorher sendet das Board nichts.

  Werkseinstellungen: BOOT/PRG-Taste (Pico: BOOTSEL) 6 Sekunden gedrückt halten.
  Lizenz: MIT – machsdir.io
*/

#include <ArduinoJson.h>
#include "compat.h"
#include "boards.h"
#include "mdcfg.h"
#include "sensors.h"
#include "scan.h"  // Betriebsart Funk-Scanner (ESP32 mit Bluetooth)
#include "act.h"   // Aktoren: Relais, Impuls, Dimmer/PWM
#if MD_WIFI
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <DNSServer.h>
#if defined(ARDUINO_ARCH_RP2040)
#include <LEAmDNS.h>
#define MD_OPEN ENC_TYPE_NONE
#else
#include <ESPmDNS.h>
#define MD_OPEN WIFI_AUTH_OPEN
#endif
#include "webui.h"
// MQTT (Aktoren schalten sofort). Fehlt die Bibliothek PubSubClient, baut die Firmware trotzdem –
// Ausgänge holen ihre Befehle dann nur per HTTP (alle 10 s).
#if __has_include(<PubSubClient.h>)
#include <PubSubClient.h>
#define MD_MQTT 1
#else
#define MD_MQTT 0
struct PubSubClient {
  void setClient(Client&) {}
  void setServer(const char*, uint16_t) {}
  bool setBufferSize(uint16_t) { return true; }
  void setKeepAlive(uint16_t) {}
  void setSocketTimeout(uint16_t) {}
  void setCallback(void (*)(char*, uint8_t*, unsigned int)) {}
  bool connect(const char*, const char*, const char*, const char*, uint8_t, bool, const char*) { return false; }
  bool connected() { return false; }
  void disconnect() {}
  bool loop() { return false; }
  bool publish(const char*, const char*, bool) { return false; }
  bool subscribe(const char*, uint8_t) { return false; }
  int state() { return -99; }
};
#endif
#endif
#if defined(MD_HELTEC)
#include "heltec.h"
#include "oled.h"
#include <esp_wifi.h>
#include "lora.h"
#define HELTEC 1
#else
#define HELTEC 0
#endif

static const char* FW = "machsdir-node/1.5";

// ---------------- Einstellungen (Vorgaben; was im Gerät gespeichert ist, hat Vorrang) ----------------
String cName = "";
String cSsid = "";
String cPass = "";
String cKey = "";  // mdk_<token>_<geheimnis>
String cServer = "https://api.machsdir.io/v1/in/";
int cInterval = 300;
String cUiPass = "";
String cApPass = "";  // Passwort für das eigene WLAN machsdir-XXXX (leer = offen, sonst mind. 8 Zeichen, WPA2)
String cMods = "";
String cActs = "";      // Aktoren, z. B. "relais1:relay:26:1;tor:pulse:27:0:500;luefter:pwm:25" (siehe act.h)
String cMqtt = "auto";  // auto = Broker von machsdir, off = nur HTTP, oder host[:port]

mdcfg::Field FIELDS[] = {
    {"name", mdcfg::STR, &cName, false},     {"ssid", mdcfg::STR, &cSsid, false},
    {"pass", mdcfg::STR, &cPass, true},      {"key", mdcfg::STR, &cKey, true},
    {"server", mdcfg::STR, &cServer, false}, {"interval", mdcfg::INT, &cInterval, false},
    {"uipass", mdcfg::STR, &cUiPass, true},  {"mods", mdcfg::STR, &cMods, false},
    {"appass", mdcfg::STR, &cApPass, true},
    {"acts", mdcfg::STR, &cActs, false},   {"mqtt", mdcfg::STR, &cMqtt, false},
    {"opmode", mdcfg::INT, &scan::cMode, false}, {"scan_wifi", mdcfg::BOOL, &scan::cWifi, false},
    {"probes", mdcfg::BOOL, &scan::cProbes, false}, {"commands", mdcfg::BOOL, &scan::cCommands, false},
#if HELTEC
    {"lmode", mdcfg::INT, &lora::cMode, false}, {"lregion", mdcfg::STR, &lora::cRegion, false},
    {"ldbm", mdcfg::INT, &lora::cDbm, false},   {"lgain", mdcfg::INT, &lora::cGain, false},
    {"lsf", mdcfg::INT, &lora::cSf, false},     {"lnet", mdcfg::STR, &lora::cNet, true},
#endif
};

#if MD_WIFI
WebServer web(80);
DNSServer dns;
#endif
String nodeId, host, apSsid, boardName;
bool apOn = false, wifiFail = false;
uint32_t staLostAt = 0, staOkAt = 0, wifiTryAt = 0, lastSend = 0, lastEvent = 0, lastRead = 0, btnAt = 0;
int lastCode = 0;
String lastMsg = "";
String liveJson = "{}";
int batMv = 0;
#if HELTEC
Oled oled;
#endif

// ---------------- Speichern ----------------
static void store(const char* k, const String& v) {
  Preferences p;
  p.begin("mdcfg", false);
  p.putString(k, v);
  p.end();
}
static void storeInt(const char* k, int v) {
  Preferences p;
  p.begin("mdcfg", false);
  p.putInt(k, v);
  p.end();
}
static void storeBool(const char* k, bool v) {
  Preferences p;
  p.begin("mdcfg", false);
  p.putBool(k, v);
  p.end();
}

// ---------------- Pins je Board (für die Auswahl in der Weboberfläche) ----------------
static void pinLists(JsonObject o) {
  JsonArray r = o["reserved"].to<JsonArray>();
  for (int x : MD_RES) r.add(x);
  JsonObject p = o["pins"].to<JsonObject>();
  JsonArray d = p["dig"].to<JsonArray>();
  JsonArray i = p["in"].to<JsonArray>();
  JsonArray a = p["adc"].to<JsonArray>();
  for (int x : MD_DIG) { d.add(x); i.add(x); }
  for (int x : MD_INONLY) if (x >= 0) i.add(x);  // nur Eingang (ESP32: 34–39)
  for (int x : MD_ADC) a.add(x);
}

// Für die Einrichtung über USB: Pins, Module und aktuelle Werte mit ausgeben
static void cfgExtra(JsonObject o) {
  pinLists(o);
  sens::toJson(o["mods"].to<JsonObject>());
  JsonDocument live;
  deserializeJson(live, liveJson);
  o["values"] = live.as<JsonObject>();
  o["node"] = nodeId;
  o["wifi"] = MD_WIFI;
}

// ---------------- Schlüssel ----------------
static bool keyParts(String& token, String& secret) {
  if (!cKey.startsWith("mdk_") || cKey.length() < 4 + 64 + 1 + 12) return false;
  token = cKey.substring(4, 68);
  secret = cKey.substring(69);
  if (cKey.charAt(68) != '_') return false;
  for (size_t i = 0; i < token.length(); i++) if (!isxdigit((unsigned char)token.charAt(i))) return false;
  for (size_t i = 0; i < secret.length(); i++) if (!isalnum((unsigned char)secret.charAt(i))) return false;
  return true;
}

// ---------------- Messen und Melden ----------------
static void readLive() {
  JsonDocument d;
  sens::read(d.to<JsonObject>());
  liveJson = "";
  serializeJson(d, liveJson);
#if HELTEC
  batMv = board::batteryMv();
#endif
  lastRead = millis();
}

static void baseDoc(JsonDocument& doc) {
  doc["node"] = nodeId;
  doc["name"] = cName.length() ? cName : nodeId;
  doc["fw"] = FW;
  doc["board"] = boardName;
  doc["uptime"] = (uint32_t)(millis() / 1000);
  if (batMv) doc["bat"]["mv"] = batMv;
  JsonDocument live;
  deserializeJson(live, liveJson);
  doc["sensors"] = live.as<JsonObject>();
  if (act::n) {
    JsonObject o = doc["actuators"].to<JsonObject>();
    for (int i = 0; i < act::n; i++) {
      const act::Act& a = act::list[i];
      JsonObject x = o[a.key].to<JsonObject>();
      x["t"] = act::typeName(a.type);
      if (a.type == act::PWM) x["val"] = a.val;
      else x["on"] = a.on;
      x["pin"] = a.pin;
      x["seq"] = act::reportSeq(a);
    }
  }
}

// ---------------- Aktoren: Pins, Zähler, Befehle ----------------
static bool isOutPin(int p) {
  for (int x : MD_RES) if (x == p) return false;
  for (int x : MD_DIG) if (x == p) return true;
  return false;
}
static void actOut(const act::Act& a) {
  if (a.type == act::PWM) analogWrite(a.pin, act::level(a));
  else digitalWrite(a.pin, act::level(a) ? HIGH : LOW);
}
static void actSave(const act::Act&) {
  char b[300];
  act::seqs(b, sizeof b);
  Preferences p;
  p.begin("mdcfg", false);
  p.putString("aseq", b);
  p.end();
}
static void actSetup() {
  act::out = actOut;
  act::saveSeq = actSave;
  act::parse(cActs.c_str(), isOutPin);
  for (int i = 0; i < act::n; i++) pinMode(act::list[i].pin, OUTPUT);
  Preferences p;
  if (p.begin("mdcfg", true)) {
    String q = p.getString("aseq", "");
    p.end();
    act::loadSeqs(q.c_str());
  }
  act::begin();
  act::dirty = false;
  if (act::n) mdcfg::out.printf("Aktoren: %d\n", act::n);
}
// Befehl {"v":…,"seq":…,"ms":…,"age":…} übernehmen
static void actCommand(const char* key, JsonVariantConst c, uint32_t age) {
  JsonVariantConst v = c["v"];
  bool isNum = !v.is<bool>() && v.is<int>();
  act::Result r = act::apply(key, isNum, v.as<int>(), v.as<bool>(), c["seq"].as<uint32_t>(), c["age"].isNull() ? age : c["age"].as<uint32_t>(), c["ms"] | 0, millis());
  if (r == act::APPLIED) mdcfg::out.printf("Aktor %s: %s\n", key, v.as<String>().c_str());
  else if (r == act::EXPIRED) mdcfg::out.printf("Aktor %s: Impuls zu alt, verworfen\n", key);
}

#if MD_WIFI
// Bericht als JSON an machsdir schicken (eigener oder – beim LoRa-Empfänger – weitergereichter)
static int httpPost(const String& body, String& errMsg, String* respOut = nullptr) {
  String token, secret;
  if (!keyParts(token, secret)) return -1;
  if (WiFi.status() != WL_CONNECTED) return -2;
  String url = cServer;
  if (!url.endsWith("/")) url += "/";
  url += token;
  HTTPClient http;
  WiFiClientSecure tls;
  WiFiClient plain;
  if (url.startsWith("https")) {
    tls.setInsecure();  // ohne Zertifikatsprüfung (einfach). Für mehr Sicherheit tls.setCACert(…) verwenden.
    http.begin(tls, url);
  } else {
    http.begin(plain, url);
  }
  http.addHeader("Content-Type", "application/json");
  http.addHeader("X-Machsdir-Secret", secret.c_str());
  http.setTimeout(8000);  // kürzer: solange gesendet wird, antwortet die Weboberfläche nicht
  int code = http.POST(body);
  String resp = http.getString();
  http.end();
  if (respOut) *respOut = resp;
  errMsg = "";
  if (code != 200) {
    JsonDocument e;
    if (!deserializeJson(e, resp)) errMsg = e["error"]["message"] | "";
  }
  return code;
}

// MQTT-Zugang (von machsdir in der Antwort auf den Bericht oder per Einstellung „mqtt“)
static String mqHostRx = "";  // vom Server
static int mqPortRx = 0;
static bool mqTlsRx = true;
static String mqHost = "";    // aktuell verwendet (PubSubClient merkt sich nur den Zeiger)
static int mqPort = 0;
static int mqErr = 0;
static uint32_t mqTryAt = 0, mqWait = 5000, actPollAt = 0, actRepAt = 0;
WiFiClientSecure mqTls;
WiFiClient mqPlain;
PubSubClient mq;

static void actResponse(const String& resp) {
  JsonDocument d;
  if (deserializeJson(d, resp)) return;
  if (d["act"].is<JsonObject>())
    for (JsonPairConst kv : d["act"].as<JsonObjectConst>()) actCommand(kv.key().c_str(), kv.value(), 0);
  if (d["mqtt"].is<JsonObject>()) {
    mqHostRx = d["mqtt"]["host"] | "";
    mqPortRx = d["mqtt"]["port"] | 8883;
    mqTlsRx = d["mqtt"]["tls"] | true;
  }
}

static String mqBase() {
  String token, secret;
  keyParts(token, secret);
  return "md/" + token + "/" + nodeId;
}

// Ziel ermitteln: Einstellung „mqtt“ (host[:port]) oder Angabe von machsdir
static bool mqTarget(String& h, int& port, bool& tls) {
  if (cMqtt == "off") return false;
  if (cMqtt.length() && cMqtt != "auto") {
    int c = cMqtt.lastIndexOf(':');
    h = c > 0 ? cMqtt.substring(0, c) : cMqtt;
    port = c > 0 ? cMqtt.substring(c + 1).toInt() : 8883;
    tls = port != 1883;
    return h.length() > 0 && port > 0;
  }
  if (!mqHostRx.length()) return false;
  h = mqHostRx;
  port = mqPortRx;
  tls = mqTlsRx;
  return true;
}

static void mqMessage(char* topic, byte* payload, unsigned int len) {
  char key[25];
  String base = mqBase();
  if (!act::keyFromTopic(topic, base.c_str(), key, sizeof key)) return;
  JsonDocument d;
  if (deserializeJson(d, payload, len)) return;
  actCommand(key, d.as<JsonVariantConst>(), 0);
}

static void mqPublishStates() {
  if (!mq.connected()) return;
  String base = mqBase();
  char b[64];
  for (int i = 0; i < act::n; i++) {
    const act::Act& a = act::list[i];
    if (a.fresh) continue;  // Ruhezustand nach dem Start nicht als Zustand melden
    act::stateJson(a, b, sizeof b);
    mq.publish((base + "/" + a.key + "/state").c_str(), b, true);
  }
}

static void mqttLoop() {
  if (!MD_MQTT) return;  // ohne PubSubClient gebaut: nur HTTP
  bool want = act::n > 0 && WiFi.status() == WL_CONNECTED;
  if (!want) {
    if (mq.connected()) mq.disconnect();
    return;
  }
  if (mq.connected()) {
    mq.loop();
    return;
  }
  String h, token, secret;
  int port = 0;
  bool tls = true;
  if (!mqTarget(h, port, tls) || !keyParts(token, secret)) return;
  if (mqTryAt && millis() - mqTryAt < mqWait) return;
  mqTryAt = millis();
  mqHost = h;
  mqPort = port;
  if (tls) {
    mqTls.setInsecure();  // wie beim Bericht: ohne Zertifikatsprüfung
    mq.setClient(mqTls);
  } else {
    mq.setClient(mqPlain);
  }
  mq.setServer(mqHost.c_str(), mqPort);
  mq.setBufferSize(512);
  mq.setKeepAlive(30);
  mq.setSocketTimeout(4);
  mq.setCallback(mqMessage);
  String base = mqBase();
  String will = base + "/status";
  if (!mq.connect(nodeId.c_str(), token.c_str(), secret.c_str(), will.c_str(), 1, true, "offline")) {
    mqErr = mq.state();
    mqWait = mqWait < 300000 ? mqWait * 2 : 300000;  // 5 s, 10 s, … höchstens 5 Min.
    mdcfg::out.printf("MQTT %s:%d: Fehler %d\n", mqHost.c_str(), mqPort, mqErr);
    return;
  }
  mqErr = 0;
  mqWait = 5000;
  mq.publish(will.c_str(), "online", true);
  mq.subscribe((base + "/+/set").c_str(), 1);
  mqPublishStates();
  mdcfg::out.printf("MQTT verbunden: %s:%d\n", mqHost.c_str(), mqPort);
}

// Ohne MQTT: alle 10 s neue Befehle abholen (GET …/in/<token>/act?node=…)
static void actPoll() {
  if (!act::n || mq.connected() || WiFi.status() != WL_CONNECTED || millis() - actPollAt < 10000) return;
  actPollAt = millis();
  String token, secret;
  if (!keyParts(token, secret)) return;
  String url = cServer;
  if (!url.endsWith("/")) url += "/";
  url += token + "/act?node=" + nodeId;
  HTTPClient http;
  WiFiClientSecure tls;
  WiFiClient plain;
  if (url.startsWith("https")) {
    tls.setInsecure();
    http.begin(tls, url);
  } else {
    http.begin(plain, url);
  }
  http.addHeader("X-Machsdir-Secret", secret.c_str());
  http.setTimeout(6000);
  int code = http.GET();
  String resp = http.getString();
  http.end();
  if (code == 200) actResponse(resp);
}

static int report();
// Zustand geändert: per MQTT melden, sonst mit einem Bericht (höchstens alle 2 s)
static void actFlush() {
  if (!act::dirty) return;
  if (mq.connected()) {
    act::dirty = false;
    mqPublishStates();
  } else if (millis() - actRepAt > 2000 && WiFi.status() == WL_CONNECTED && cKey.length()) {
    act::dirty = false;
    actRepAt = millis();
    report();
  }
}

static int report() {
  String token, secret;
  if (!keyParts(token, secret)) { lastCode = -1; lastMsg = "key"; lastSend = millis(); return -1; }
  if (WiFi.status() != WL_CONNECTED) { lastCode = -2; lastMsg = "wifi"; lastSend = millis(); return -2; }
  readLive();
  JsonDocument doc;
  baseDoc(doc);
  doc["rssi"] = WiFi.RSSI();
  doc["ip"] = WiFi.localIP().toString();
  String body;
  serializeJson(doc, body);
  String resp;
  int code = httpPost(body, lastMsg, &resp);
  if (code == 200 && act::n) actResponse(resp);
  lastCode = code;
  if (code != 200) mdcfg::out.printf("Bericht: HTTP %d %s\n", code, lastMsg.c_str());
  else mdcfg::out.println("Bericht: OK");
  lastSend = millis();
  return code;
}
// Funk-Scanner-Bericht (Betriebsart „Funk-Scanner“ oder „beides“) an dieselbe Schnittstelle
static void scanReport() {
  JsonDocument doc;
  scan::build(doc, cName.length() ? cName : nodeId, FW);
  String body, err, resp;
  serializeJson(doc, body);
  int code = httpPost(body, err, &resp);
  scan::answer(code, resp);
  scan::lastMsg = err;
  scan::lastReport = millis();
  mdcfg::out.printf("Scanner-Bericht: HTTP %d, %d Bluetooth-Geräte\n", code, scan::lastBle);
}
#else
// Ohne Funk: eine Zeile über USB, `machsdir sensor --serial` schickt sie mit dem Geräteschlüssel weiter
static int report() {
  readLive();
  JsonDocument doc;
  baseDoc(doc);
  mdcfg::out.print("MDREP ");
  serializeJson(doc, mdcfg::out);
  mdcfg::out.println();
  lastCode = 200;
  lastMsg = "usb";
  lastSend = millis();
  return 200;
}
#endif

static void factoryReset() {
  Preferences p;
  p.begin("mdcfg", false);
  p.clear();
  p.end();
  mdcfg::out.println("Werkseinstellungen – Neustart");
  delay(300);
  md_restart();
}

// ---------------- WLAN ----------------
#if MD_WIFI
static bool mdnsOn = false;
static void startAp() {
  if (apOn) return;
  WiFi.mode(WIFI_AP_STA);
  // Mit Passwort (WPA2) nur, wenn eines gesetzt ist – sonst offen, damit die Ersteinrichtung ohne Vorwissen klappt
  WiFi.softAP(apSsid.c_str(), cApPass.length() >= 8 ? cApPass.c_str() : nullptr);
  dns.start(53, "*", WiFi.softAPIP());
  apOn = true;
  mdcfg::out.printf("Einrichtung: WLAN %s%s, http://192.168.4.1\n", apSsid.c_str(), cApPass.length() >= 8 ? " (mit Passwort)" : " (offen)");
}
static void stopAp() {
  if (!apOn) return;
  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  apOn = false;
}
static void connectSta() {
  if (cSsid.length() == 0) return;
  WiFi.begin(cSsid.c_str(), cPass.c_str());
  wifiTryAt = millis();
  wifiFail = false;
}

static void wifiLoop() {
  bool ok = WiFi.status() == WL_CONNECTED;
  if (ok) {
    if (!staOkAt) {
      staOkAt = millis();
      mdcfg::out.printf("WLAN verbunden: http://%s (oder http://%s.local)\n", WiFi.localIP().toString().c_str(), host.c_str());
      // Name im Heimnetz nach jeder (Neu-)Verbindung frisch anmelden – sonst ist „….local“ nach einem WLAN-Aussetzer weg
      if (mdnsOn) MDNS.end();
      mdnsOn = MDNS.begin(host.c_str());
      if (mdnsOn) MDNS.addService("http", "tcp", 80);
#if defined(ARDUINO_ARCH_ESP32)
      // Erst MIT Verbindung das Stromsparen abschalten (die Weboberfläche antwortet dann zuverlässig im Heimnetz).
      // Neben Bluetooth (Funk-Scanner) muss Modem-Sleep an bleiben.
      if (!scan::active()) WiFi.setSleep(false);
#endif
    }
    staLostAt = 0;
    // Einrichtungs-WLAN 2 Minuten nach erfolgreicher Verbindung abschalten (wenn niemand mehr dran hängt)
    if (apOn && millis() - staOkAt > 120000 && WiFi.softAPgetStationNum() == 0) stopAp();
  } else {
    staOkAt = 0;
    if (!staLostAt) staLostAt = millis();
    if (wifiTryAt && millis() - wifiTryAt > 25000) wifiFail = true;
    if (cSsid.length() == 0 || millis() - staLostAt > 60000) startAp();
    if (cSsid.length() && millis() - wifiTryAt > 30000) connectSta();  // erneut versuchen
  }
}

// ---------------- Weboberfläche ----------------
static bool auth() {
  if (cUiPass.length() == 0) return true;
  if (web.authenticate("admin", cUiPass.c_str())) return true;
  web.requestAuthentication(BASIC_AUTH, "machsdir Sensor");
  return false;
}
// Schreibende Anfragen nur als JSON: Fremde Webseiten können so nichts heimlich ändern (CORS-Vorabprüfung).
static bool jsonPost(JsonDocument& d) {
  if (!auth()) return false;
  if (!web.header("Content-Type").startsWith("application/json") || deserializeJson(d, web.arg("plain"))) {
    web.send(400, "application/json", "{\"ok\":false,\"error\":\"json\"}");
    return false;
  }
  return true;
}
static void sendJson(JsonDocument& d) {
  String s;
  serializeJson(d, s);
  web.sendHeader("Cache-Control", "no-store");
  web.send(200, "application/json", s);
}

static void hState() {
  if (!auth()) return;
  JsonDocument d;
  d["node"] = nodeId;
  d["name"] = cName;
  d["fw"] = FW;
  d["board"] = boardName;
  d["host"] = host;
  d["uptime"] = (uint32_t)(millis() / 1000);
  d["bat_mv"] = batMv;
  d["wifi_fail"] = wifiFail;
  JsonObject ap = d["ap"].to<JsonObject>();
  ap["on"] = apOn;
  ap["ssid"] = apSsid;
  ap["clients"] = apOn ? WiFi.softAPgetStationNum() : 0;
  ap["locked"] = cApPass.length() >= 8;
  JsonObject sta = d["sta"].to<JsonObject>();
  bool ok = WiFi.status() == WL_CONNECTED;
  sta["ok"] = ok;
  sta["ssid"] = cSsid;
  sta["ip"] = ok ? WiFi.localIP().toString() : String("");
  sta["rssi"] = ok ? WiFi.RSSI() : 0;
  JsonObject r = d["report"].to<JsonObject>();
  r["code"] = lastCode;
  r["msg"] = lastMsg;
  r["ago"] = lastSend ? (millis() - lastSend) / 1000 : 0;
  uint32_t due = (uint32_t)cInterval * 1000;
  r["next"] = lastSend && millis() - lastSend < due ? (due - (millis() - lastSend)) / 1000 : 0;
  JsonDocument live;
  deserializeJson(live, liveJson);
  d["values"] = live.as<JsonObject>();
  sens::info(d["found"].to<JsonObject>());
  if (sens::m.soil) d["soil_mv"] = sens::soilMv;
  JsonObject c = d["cfg"].to<JsonObject>();
  c["name"] = cName;
  c["ssid"] = cSsid;
  c["server"] = cServer;
  c["interval"] = cInterval;
  c["key_set"] = cKey.length() > 0;
  c["pass_set"] = cPass.length() > 0;
  c["uipass_set"] = cUiPass.length() > 0;
  c["appass_set"] = cApPass.length() >= 8;
  sens::toJson(c["mods"].to<JsonObject>());
  scan::state(d["scan"].to<JsonObject>());
  JsonObject ao = d["act"].to<JsonObject>();
  ao["spec"] = cActs;
  ao["mqtt_cfg"] = cMqtt;
  ao["mqtt"] = mq.connected();
  String mh;
  int mp = 0;
  bool mt = true;
  if (mqTarget(mh, mp, mt)) ao["mqtt_host"] = mh + ":" + mp;
  ao["mqtt_err"] = mqErr;
  JsonArray al = ao["list"].to<JsonArray>();
  for (int i = 0; i < act::n; i++) {
    const act::Act& a = act::list[i];
    JsonObject x = al.add<JsonObject>();
    x["key"] = a.key;
    x["t"] = act::typeName(a.type);
    x["pin"] = a.pin;
    x["inv"] = a.inv;
    x["ms"] = a.ms;
    x["on"] = a.on;
    x["val"] = a.val;
    x["seq"] = a.seq;
  }
  pinLists(d.as<JsonObject>());
#if HELTEC
  lora::state(d["lora"].to<JsonObject>());
#endif
  sendJson(d);
}

static void restartSoon() {
  web.client().flush();
  delay(400);
  md_restart();
}

static void hConfig() {
  JsonDocument d;
  if (!jsonPost(d)) return;
  if (!d["key"].isNull()) {
    String k = d["key"].as<String>();
    k.trim();
    String old = cKey, t, s;
    cKey = k;
    if (!keyParts(t, s)) {
      cKey = old;
      web.send(200, "application/json", "{\"ok\":false,\"error\":\"key\"}");
      return;
    }
    store("key", k);
  }
  if (!d["name"].isNull()) store("name", d["name"].as<String>().substring(0, 24));
  if (!d["server"].isNull()) {
    String s = d["server"].as<String>();
    if (s.startsWith("http")) store("server", s.substring(0, 200));
  }
  if (!d["acts"].isNull()) {
    String a = d["acts"].as<String>();
    a.trim();
    int want = 0;
    for (int i = 0, st = 0; i <= (int)a.length(); i++)
      if (i == (int)a.length() || a.charAt(i) == ';') { if (i > st) want++; st = i + 1; }
    int got = act::check(a.c_str(), isOutPin);
    if (got != want || a.length() > 600) {
      web.send(200, "application/json", "{\"ok\":false,\"error\":\"acts\"}");
      return;
    }
    store("acts", a);
  }
  if (!d["mqtt"].isNull()) {
    String m = d["mqtt"].as<String>();
    m.trim();
    if (m.length() > 100 || m.indexOf(' ') >= 0) {
      web.send(200, "application/json", "{\"ok\":false,\"error\":\"mqtt\"}");
      return;
    }
    store("mqtt", m.length() ? m : String("auto"));
  }
  if (!d["interval"].isNull()) storeInt("interval", constrain(d["interval"].as<int>(), 30, 86400));
  if (!d["opmode"].isNull()) storeInt("opmode", constrain(d["opmode"].as<int>(), 0, MD_SCAN ? 2 : 0));
  for (const char* k : {"scan_wifi", "probes", "commands"})
    if (!d[k].isNull()) storeBool(k, d[k].as<bool>());
  if (!d["uipass"].isNull()) {
    String p = d["uipass"].as<String>();
    store("uipass", p == "-" ? String("") : p.substring(0, 64));
  }
  if (!d["appass"].isNull()) {
    String p = d["appass"].as<String>();
    if (p == "-") store("appass", "");
    else if (p.length() >= 8 && p.length() <= 63) store("appass", p);
    else {
      web.send(200, "application/json", "{\"ok\":false,\"error\":\"appass\"}");
      return;
    }
  }
  if (d["mods"].is<JsonObject>()) {
    sens::fromJson(cMods);  // bestehende Werte (z. B. Kalibrierung) behalten
    String in;
    serializeJson(d["mods"], in);
    sens::fromJson(in);
    JsonDocument m;
    sens::toJson(m.to<JsonObject>(), false);
    String out;
    serializeJson(m, out);
    store("mods", out);
  }
  web.send(200, "application/json", "{\"ok\":true,\"restart\":true}");
  restartSoon();
}

// Ausgang am Gerät schalten: {"key":"relais1","v":true|false|0..100}
static void hAct() {
  JsonDocument d;
  if (!jsonPost(d)) return;
  String k = d["key"] | "";
  JsonVariant v = d["v"];
  int val = v.is<bool>() ? (v.as<bool>() ? 1 : 0) : v.as<int>();
  bool ok = act::local(k.c_str(), val, millis());
  web.send(200, "application/json", ok ? "{\"ok\":true}" : "{\"ok\":false}");
}

static void hWifi() {
  JsonDocument d;
  if (!jsonPost(d)) return;
  String ssid = d["ssid"] | "";
  ssid.trim();
  if (ssid.length() == 0 || ssid.length() > 32) {
    web.send(400, "application/json", "{\"ok\":false}");
    return;
  }
  cSsid = ssid;
  cPass = d["pass"] | "";
  store("ssid", cSsid);
  store("pass", cPass);
  web.send(200, "application/json", "{\"ok\":true}");
  staOkAt = 0;
  WiFi.disconnect();
  connectSta();
}

static void hScan() {
  if (!auth()) return;
  int n = WiFi.scanNetworks(false, false);
  JsonDocument d;
  JsonArray a = d.to<JsonArray>();
  for (int i = 0; i < n && i < 25; i++) {
    if (WiFi.SSID(i).length() == 0) continue;
    JsonObject o = a.add<JsonObject>();
    o["ssid"] = WiFi.SSID(i);
    o["rssi"] = WiFi.RSSI(i);
    o["lock"] = WiFi.encryptionType(i) != MD_OPEN;
  }
  WiFi.scanDelete();
  sendJson(d);
}

static void hCalib() {
  JsonDocument d;
  if (!jsonPost(d)) return;
  String w = d["what"] | "";
  if (!sens::calib(w, d["value"] | 0.0f)) {  // Bodenfeuchte trocken/nass, Waage tarieren/Gewicht, Strom-Nullpunkt
    web.send(200, "application/json", "{\"ok\":false}");
    return;
  }
  JsonDocument m;
  sens::toJson(m.to<JsonObject>(), false);
  cMods = "";
  serializeJson(m, cMods);
  store("mods", cMods);
  web.send(200, "application/json", "{\"ok\":true}");
}

static void hSend() {
  JsonDocument d;
  if (!jsonPost(d)) return;
  int c = report();
  web.send(200, "application/json", String("{\"code\":") + c + "}");
}

static void hRestart() {
  JsonDocument d;
  if (!jsonPost(d)) return;
  web.send(200, "application/json", "{\"ok\":true}");
  restartSoon();
}

static void hReset() {
  JsonDocument d;
  if (!jsonPost(d)) return;
  web.send(200, "application/json", "{\"ok\":true}");
  web.client().flush();
  delay(300);
  factoryReset();
}

#if HELTEC
// ---------------- Funkstrecke (LoRa) ----------------
static String fwdQ[6];
static int fwdN = 0;
static void loraForward(const String& j) {
  if (fwdN < 6) fwdQ[fwdN++] = j;
}
// Kurznachrichten der Funkstrecke an machsdir weitergeben (gesendete und empfangene), damit man sie dort
// anzeigen, in einen Baustein schreiben und in Automationen nutzen kann. Ohne Geräteschlüssel bleibt alles lokal.
static void loraMsg(uint32_t from, uint32_t to, const String& text, bool mine, int rssi, float snr, uint32_t seq) {
  if (!cKey.length() || !text.length()) return;
  JsonDocument d;
  d["node"] = nodeId;
  d["name"] = cName.length() ? cName : nodeId;
  d["fw"] = FW;
  d["board"] = boardName;
  JsonObject m = d["messages"].to<JsonArray>().add<JsonObject>();
  m["id"] = lora::idHex(from) + "-" + String(seq);
  m["from"] = lora::nameOf(from);
  m["to"] = to == p2p::ALL ? String("*") : lora::nameOf(to);
  m["text"] = text;
  m["dir"] = mine ? "out" : "in";
  if (!mine) {
    m["rssi"] = rssi;
    m["snr"] = roundf(snr * 10) / 10;
  }
  String s;
  serializeJson(d, s);
  loraForward(s);
}
static void forwardLoop() {
  if (!fwdN || WiFi.status() != WL_CONNECTED) return;
  String err;
  int c = httpPost(fwdQ[0], err);
  if (c != 200) mdcfg::out.printf("LoRa weiterreichen: HTTP %d %s\n", c, err.c_str());
  if (c == 200 || c > 0) {  // Serverantwort (auch Fehler): nicht endlos wiederholen
    for (int i = 1; i < fwdN; i++) fwdQ[i - 1] = fwdQ[i];
    fwdN--;
  }
}

static void hLora() {
  if (!auth()) return;
  JsonDocument d;
  lora::state(d.to<JsonObject>());
  sendJson(d);
}
static void hLoraCfg() {
  JsonDocument d;
  if (!jsonPost(d)) return;
  String m = d["mode"] | "";
  int mode = m == "sender" ? 1 : m == "receiver" ? 2 : m == "repeater" ? 3 : 0;
  String r = d["region"] | "";
  if (r.length() && !p2p::region(r.c_str())) r = "";
  storeInt("lmode", mode);
  store("lregion", r);
  storeInt("ldbm", constrain(d["dbm"] | 14, -9, 30));
  storeInt("lgain", constrain(d["gain"] | 2, 0, 12));
  storeInt("lsf", constrain(d["sf"] | 9, 7, 12));
  web.send(200, "application/json", "{\"ok\":true,\"restart\":true}");
  restartSoon();
}
static void hLoraPair() {
  JsonDocument d;
  if (!jsonPost(d)) return;
  String a = d["action"] | "";
  if (a == "open") lora::pairOpen();
  else if (a == "join") lora::pairJoin();
  else if (a == "stop") lora::pairMode = 0;
  else if (a == "forget") {
    store("lnet", "");
    web.send(200, "application/json", "{\"ok\":true,\"restart\":true}");
    restartSoon();
    return;
  } else {
    web.send(400, "application/json", "{\"ok\":false}");
    return;
  }
  web.send(200, "application/json", "{\"ok\":true}");
}
static void loraResult(int r) { web.send(200, "application/json", String("{\"ok\":") + (r == 0 ? "true" : "false") + ",\"code\":" + r + "}"); }
static void hLoraMsg() {
  JsonDocument d;
  if (!jsonPost(d)) return;
  loraResult(lora::sendMsg(lora::parseId(d["to"] | "*"), d["text"] | ""));
}
static void hLoraReq() {
  JsonDocument d;
  if (!jsonPost(d)) return;
  loraResult(lora::sendReq(lora::parseId(d["to"] | "*")));
}
static void hLoraSend() {
  JsonDocument d;
  if (!jsonPost(d)) return;
  readLive();
  loraResult(lora::sendData());
}
#endif

static void hRoot() {
  if (!auth()) return;
  web.sendHeader("Cache-Control", "no-store");
  web.send(200, "text/html; charset=utf-8", WEBUI_HTML);
}

// Handys prüfen beim Verbinden bekannte Adressen – im Einrichtungs-WLAN leiten wir alles auf die Seite um
static void hCaptive() {
  // Nur Anfragen über das Einrichtungs-WLAN umleiten – aus dem Heimnetz nie auf 192.168.4.1 (dort nicht erreichbar)
  if (apOn && web.client().localIP() == WiFi.softAPIP() && web.hostHeader() != WiFi.softAPIP().toString() && web.hostHeader() != host + ".local") {
    web.sendHeader("Location", "http://192.168.4.1/", true);
    web.send(302, "text/plain", "");
    return;
  }
  web.send(404, "text/plain", "404");
}

static void webBegin() {
#if defined(ARDUINO_ARCH_RP2040)
  web.collectHeaders("Content-Type");  // arduino-pico: nur die Variante mit einzelnen Namen
#else
  const char* hdr[] = {"Content-Type"};
  web.collectHeaders(hdr, 1);
#endif
  web.on("/", HTTP_GET, hRoot);
  web.on("/api/state", HTTP_GET, hState);
  web.on("/api/config", HTTP_POST, hConfig);
  web.on("/api/wifi", HTTP_POST, hWifi);
  web.on("/api/wifi/scan", HTTP_GET, hScan);
  web.on("/api/calib", HTTP_POST, hCalib);
  web.on("/api/send", HTTP_POST, hSend);
  web.on("/api/restart", HTTP_POST, hRestart);
  web.on("/api/reset", HTTP_POST, hReset);
  web.on("/api/act", HTTP_POST, hAct);
#if HELTEC
  web.on("/api/lora", HTTP_GET, hLora);
  web.on("/api/lora", HTTP_POST, hLoraCfg);
  web.on("/api/lora/pair", HTTP_POST, hLoraPair);
  web.on("/api/lora/msg", HTTP_POST, hLoraMsg);
  web.on("/api/lora/req", HTTP_POST, hLoraReq);
  web.on("/api/lora/send", HTTP_POST, hLoraSend);
#endif
  web.onNotFound(hCaptive);
  web.begin();
}
#endif  // MD_WIFI

// ---------------- Display (Heltec) ----------------
#if HELTEC
static void showOled() {
  if (!oled.ok()) return;
  oled.clear();
  oled.text(0, cName.length() ? cName : nodeId, true);
  if (WiFi.status() == WL_CONNECTED) oled.text(1, WiFi.localIP().toString());
  else if (apOn) oled.text(1, "WLAN " + apSsid);
  else oled.text(1, "WLAN ...");
  String st = lastCode == 200 ? "OK vor " + String((millis() - lastSend) / 1000) + " s"
              : lastCode == 0 ? (cKey.length() ? "wartet" : "Schluessel fehlt")
              : "Fehler " + String(lastCode);
  if (batMv) st += "  " + String(batMv / 1000.0f, 2) + "V";
  oled.text(2, st);
  if (lora::cMode) {
    JsonDocument ls;
    lora::state(ls.to<JsonObject>());
    if (!ls["code"].isNull()) {
      oled.text(3, "Kopplung: Code", true);
      oled.text(4, ls["code"].as<String>() + " " + ls["code_peer"].as<String>());
      oled.show();
      return;
    }
    String pm = ls["pair"].as<String>();
    String l = String("LoRa ") + (pm == "open" ? String("Netz offen") : pm == "join" ? String("koppelt ...") : !lora::ok ? "aus: " + lora::lastErr
               : String(lora::cMode == 1 ? "S" : lora::cMode == 2 ? "E" : "R") + " " + String(lora::txCount) + "/" + String(lora::rxCount));
    oled.text(3, l);
    if (lora::inboxN) {
      oled.text(4, lora::inbox[lora::inboxN - 1].text.substring(0, 21));
      oled.show();
      return;
    }
  }
  JsonDocument live;
  deserializeJson(live, liveJson);
  int line = 3;
  for (JsonPair s : live.as<JsonObject>()) {
    for (JsonPair f : s.value().as<JsonObject>()) {
      if (line > 5) break;
      String v = f.value().is<bool>() ? (f.value().as<bool>() ? "ja" : "nein") : f.value().as<String>();
      oled.text(line++, String(f.key().c_str()) + ": " + v);
    }
  }
  oled.show();
}
#endif

// ---------------- Start ----------------
// Startschritte auf der seriellen Konsole (ESP Web Tools → Logs & Console): zeigt bei einem Absturz, wie weit der Start kam
#if defined(ARDUINO_ARCH_ESP32)
#define BOOT(x) do { Serial0.printf("[start] %s\n", x); Serial0.flush(); } while (0)
#else
#define BOOT(x) do { } while (0)
#endif

void setup() {
#if defined(ARDUINO_ARCH_ESP32)
  Serial0.setRxBufferSize(4096);  // vor begin(), sonst bleibt der Puffer klein (Einrichtung über USB braucht 4 KB)
  Serial0.begin(115200);
  Serial0.printf("\n[start] %s\n", FW);
#endif
#if HELTEC
  int v = board::detect();
  board::begin(v, -1);
  boardName = v == 4 ? "heltec-v4" : "heltec-v3";
  board::vext(true);
  delay(50);
  oled.begin(board::OLED_SDA, board::OLED_SCL, board::OLED_RST);
#else
  boardName = MD_BOARD;
#endif
  BOOT("einstellungen");
  mdcfg::extra = cfgExtra;
  mdcfg::begin(FIELDS, sizeof(FIELDS) / sizeof(FIELDS[0]), FW, boardName.c_str());
  if (MD_BTN >= 0) pinMode(MD_BTN, INPUT_PULLUP);

  uint64_t mac = md_chip_id();
  char b[16];
  snprintf(b, sizeof(b), "%02x%02x%02x", (uint8_t)(mac >> 24), (uint8_t)(mac >> 32), (uint8_t)(mac >> 40));
  nodeId = String("machsdir-") + b;
  host = String("machsdir-") + String(b).substring(2);
  snprintf(b, sizeof(b), "%02X%02X", (uint8_t)(mac >> 32), (uint8_t)(mac >> 40));
  apSsid = String("machsdir-") + b;

  BOOT("module");
  sens::defaults();
  sens::fromJson(cMods);
  sens::begin();
#if MD_WIFI
  actSetup();
#endif

#if MD_WIFI
#if defined(ARDUINO_ARCH_ESP32)
  WiFi.persistent(false);
  WiFi.setAutoReconnect(true);
#endif
  WiFi.setHostname(host.c_str());
  // WLAN startet mit den Werkseinstellungen (wie Firmware 1.1). Den Stromsparmodus beim Start umzustellen,
  // ließ den ESP32-S3 abstürzen (pm_disconnected_wake, Neustart-Schleife in 1.2.1–1.3.2) – siehe wifiLoop().
#if defined(ARDUINO_ARCH_ESP32)
  if (!MD_SCAN) scan::cMode = 0;  // Board ohne Bluetooth: nur Sensor
  scan::guard();                  // nach wiederholten Abstürzen Scanner für diesen Start aus
#endif
  BOOT("wlan");
  WiFi.mode(WIFI_STA);
#if defined(ARDUINO_ARCH_RP2040)
  WiFi.noLowPowerMode();
#endif
  BOOT("verbinden");
  if (cSsid.length()) connectSta();
  else startAp();
  BOOT("web");
  webBegin();
#endif
  readLive();
#if HELTEC
  lora::forward = loraForward;
  lora::onMsg = loraMsg;
  lora::myValues = []() { return liveJson; };
  lora::myName = []() { return cName.length() ? cName : nodeId; };
  lora::myBattery = []() { return batMv; };
  BOOT("lora");
  // LoRa-Kennung aus den hinteren 4 Byte der MAC: Die vorderen 3 sind die Herstellerkennung (bei allen Heltecs gleich).
  // Bis 1.3.3 wurden die vorderen 4 Byte genommen – zwei Boards einer Charge hatten dann dieselbe Kennung
  // und verwarfen die Funkrahmen des anderen als eigene (Kopplung kam nie zustande).
  uint32_t loraId = (uint32_t)(md_chip_id() >> 16);
  if (loraId == 0 || loraId == 0xFFFFFFFFu) loraId ^= 0x4D440001u;
  if (lora::begin(loraId)) mdcfg::out.printf("LoRa: %s, %s, %d dBm\n", lora::modeName(lora::cMode), lora::cRegion.c_str(), lora::dbm);
  else if (lora::cMode) mdcfg::out.printf("LoRa aus: %s\n", lora::lastErr.c_str());
#endif
#if MD_WIFI
  BOOT("scanner");
  scan::begin(cName.length() ? cName : host);
  if (scan::active()) mdcfg::out.printf("Betriebsart: %s\n", scan::cMode == 1 ? "Funk-Scanner" : "Sensor + Funk-Scanner");
#endif
  mdcfg::out.printf("%s %s (%s) bereit\n", FW, nodeId.c_str(), boardName.c_str());
}

static bool buttonDown() {
#if defined(ARDUINO_ARCH_RP2040)
  return BOOTSEL;
#else
  return MD_BTN >= 0 && digitalRead(MD_BTN) == LOW;
#endif
}

void loop() {
  mdcfg::poll();
#if MD_WIFI
  if (apOn) dns.processNextRequest();
  web.handleClient();
#if defined(ARDUINO_ARCH_RP2040)
  MDNS.update();
#endif
  wifiLoop();
  act::loop(millis());
  mqttLoop();
  actPoll();
  actFlush();
#endif

  // Werkseinstellungen: Taste 6 s halten
  if (buttonDown()) {
    if (!btnAt) btnAt = millis();
    if (millis() - btnAt > 6000) factoryReset();
  } else {
    btnAt = 0;
  }

#if HELTEC
  lora::loop(cInterval);
  forwardLoop();
  // Sender/Repeater melden über Funk statt über WLAN
  bool viaLora = lora::cMode == lora::SENDER || lora::cMode == lora::REPEATER;
#else
  bool viaLora = false;
#endif
  // Bewegung/Tür sofort melden (höchstens alle 3 s)
  if (scan::sensors() && sens::changed() && millis() - lastEvent > 3000) {
    lastEvent = millis();
#if HELTEC
    if (viaLora) {
      readLive();
      lora::event();
    } else
#endif
      report();
  }
  if (millis() - lastRead > 5000) {
    readLive();
#if HELTEC
    showOled();
#endif
  }
#if MD_WIFI
  bool ready = WiFi.status() == WL_CONNECTED && cKey.length();
#else
  bool ready = true;
#endif
  if (ready && !viaLora && scan::sensors() && (lastSend == 0 ? millis() > 8000 : millis() - lastSend > (uint32_t)cInterval * 1000)) report();
  scan::stable();
#if MD_WIFI
  // Funk-Scanner: Bluetooth-Suche läuft im Hintergrund, Bericht alle 30 s (oder wie machsdir es vorgibt)
  if (scan::active() && scan::loop(ready, apOn)) scanReport();
#endif
  delay(5);
}
