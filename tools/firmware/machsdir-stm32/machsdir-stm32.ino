// Copyright (c) 2026 Joachim Sicker – machsdir.io · MIT-Lizenz (siehe LICENSE) · Hinweis auf machsdir.io bei Weitergabe bitte erhalten
/*
  machsdir.io Sensor für STM32 (STM32duino) und Arduino UNO R4 (ArduinoCore-renesas)
  ------------------------------------------------------------------------------
  Gleiche Module wie die ESP32-Firmware (DS18B20, BH1750, BME280/BMP280, PIR, Reed, Bodenfeuchte, LDR, HC-SR04),
  aber ohne eigenes WLAN. Je nach Board und Build eine dieser Verbindungen:

    MD_NET_ETH   Nucleo-F429ZI / F767ZI: Ethernet (LAN-Buchse), HTTPS über SSLClient (Vertrauensanker in trust_anchors.h)
    MD_NET_AT    Black Pill / Blue Pill: WLAN über ESP32/ESP-01 mit AT-Firmware an Serial2 (PA2 TX → RX des ESP, PA3 RX ← TX)
    MD_NET_LORA  Nucleo-WL55JC: LoRaWAN (OTAA, EU868), Cayenne LPP auf Port 10 – machsdir.io entschlüsselt selbst
    MD_NET_ESP8266 ESP8266 (D1 mini, NodeMCU): WLAN, HTTPS (BearSSL)
    MD_NET_CELL  LILYGO T-SIM7080G-S3: Mobilfunk LTE-M / NB-IoT über das SIM7080G (TinyGSM), Strom über die PMU AXP2101
    MD_NET_WIFIS3 Arduino UNO R4 WiFi: WLAN über das eingebaute ESP32-S3-Modul (WiFiS3), HTTPS mit Zertifikatsprüfung
                 durch das Modul. UNO R4 Minima: nur USB.
    (immer)      USB: jede Messung zusätzlich als Zeile „MDREP {…}“ – `machsdir sensor --serial` schickt sie weiter

  Einrichtung über USB (115200 Baud, MDCFG-Protokoll) – am einfachsten in machsdir.io auf der Schnittstellen-Seite
  „Über USB einrichten“ (Chrome/Edge). Felder: name, key, server, interval, mods, ssid, pass, dev_eui, join_eui, app_key.

  Arduino IDE: Boardverwalter „STM32 MCU based boards“ (STMicroelectronics), Bibliotheken „ArduinoJson“ (7.x), „OneWire“,
  „DallasTemperature“ und je nach Verbindung „STM32duino STM32Ethernet“ + „STM32duino LwIP“ + „SSLClient“,
  „WiFiEspAT“ bzw. „STM32duino LoRaWAN“. Vorher tools/dev/sync-firmware.sh ausführen (gemeinsame Dateien).
  Die Verbindung wird je Board gewählt (Nucleo-F429ZI/F767ZI: Ethernet, Nucleo-WL55JC: LoRaWAN, Black Pill: ESP-AT,
  Blue Pill F103C8: nur USB, UNO R4 WiFi: WiFiS3, UNO R4 Minima: nur USB); mit -DMD_NET_ETH / _AT / _LORA / _WIFIS3 / _USB
  lässt sie sich festlegen. UNO R4: Boardverwalter „Arduino UNO R4 Boards“ – WiFiS3 und EEPROM sind dabei.

  Lizenz: MIT – machsdir.io
*/

#include <ArduinoJson.h>
#include "compat.h"
#include "boards.h"
#include "mdcfg.h"
#include "sensors.h"
#include "lpp.h"

// Verbindung je Board automatisch wählen (per -DMD_NET_… überschreibbar)
#if !defined(MD_NET_ETH) && !defined(MD_NET_AT) && !defined(MD_NET_LORA) && !defined(MD_NET_WIFIS3) && !defined(MD_NET_ESP8266) && !defined(MD_NET_CELL) && !defined(MD_NET_USB)
#if defined(ARDUINO_ARCH_ESP8266)
#define MD_NET_ESP8266 1
#elif defined(MD_TSIM)
#define MD_NET_CELL 1
#elif defined(ARDUINO_ARCH_RENESAS) && !defined(MD_R4_MINIMA) && !defined(ARDUINO_MINIMA)
#define MD_NET_WIFIS3 1
#elif defined(ARDUINO_ARCH_RENESAS)
#define MD_NET_USB 1
#elif defined(ARDUINO_NUCLEO_F429ZI) || defined(ARDUINO_NUCLEO_F767ZI)
#define MD_NET_ETH 1
#elif defined(ARDUINO_NUCLEO_WL55JC1)
#define MD_NET_LORA 1
#elif defined(ARDUINO_BLACKPILL_F411CE) || defined(ARDUINO_BLACKPILL_F401CE) || defined(ARDUINO_BLUEPILL_F103CB)
#define MD_NET_AT 1
#else
#define MD_NET_USB 1  // Blue Pill F103C8: nur USB (gebaut für 128 KB Flash – in 64 KB passt die Firmware nicht)
#endif
#endif

#if defined(MD_NET_ETH)
#include <LwIP.h>
#include <STM32Ethernet.h>
#include <SSLClient.h>
#include "trust_anchors.h"
#define MD_NET "eth"
#elif defined(MD_NET_AT)
#include <WiFiEspAT.h>
#define MD_NET "wifi-at"
#elif defined(MD_NET_LORA)
#include <STM32LoRaWAN.h>
#define MD_NET "lorawan"
#elif defined(MD_NET_WIFIS3)
#include <WiFiS3.h>
#define MD_NET "wifi"
#elif defined(MD_NET_ESP8266)
#include <ESP8266WiFi.h>
#include <WiFiClientSecure.h>
#include <time.h>
#include "roots.h"  // ab 1.3: Zertifikat prüfen (Let's Encrypt reicht für machsdir.io; wenig Speicher)
#define MD_NET "wifi"
#elif defined(MD_NET_CELL)
#define TINY_GSM_MODEM_SIM7080
#define TINY_GSM_RX_BUFFER 1024
#include <TinyGsmClient.h>
#define XPOWERS_CHIP_AXP2101  // sonst gibt es den Typ XPowersPMU nicht (XPowersLib 0.2.x)
#include <XPowersLib.h>
#define MD_NET "cell"
#else
#define MD_NET "usb"
#endif

#if defined(ARDUINO_ARCH_RENESAS)
static const char* FW = "machsdir-uno/1.2";
#elif defined(ARDUINO_ARCH_ESP8266)
static const char* FW = "machsdir-esp8266/1.3";
#elif defined(MD_NET_CELL)
static const char* FW = "machsdir-cell/1.2";
#else
static const char* FW = "machsdir-stm32/1.2";
#endif

// Board-Infos (Chip, Takt, Schnittstellen) – nicht auf der Blue Pill: dort ist der Flash schon voll
#if !defined(ARDUINO_BLUEPILL_F103C8) && !defined(ARDUINO_BLUEPILL_F103CB)
#include "hwinfo.h"
#define MD_HW 1
#else
#define MD_HW 0
#endif

// ---------------- Einstellungen ----------------
String cName = "";
String cKey = "";  // mdk_<token>_<geheimnis>
String cServer = "https://api.machsdir.io/v1/in/";
int cInterval = 300;
String cMods = "";
String cSsid = "", cPass = "";                // MD_NET_AT, MD_NET_WIFIS3
String cDevEui = "", cJoinEui = "0000000000000000", cAppKey = "";  // MD_NET_LORA
String cApn = "", cApnUser = "", cApnPass = "", cSimPin = "";  // MD_NET_CELL
int cRat = 3;                                                  // MD_NET_CELL: 1 LTE-M, 2 NB-IoT, 3 beides

#if defined(MD_NET_ESP8266)
bool cTlsOff = false;  // Zertifikat NICHT prüfen (nur ausdrücklich über USB: {"tlsoff":true}) – z. B. eigener Server, selbst signiert
#endif
mdcfg::Field FIELDS[] = {
    {"name", mdcfg::STR, &cName, false},        {"key", mdcfg::STR, &cKey, true},
    {"server", mdcfg::STR, &cServer, false},    {"interval", mdcfg::INT, &cInterval, false},
    {"mods", mdcfg::STR, &cMods, false},        {"ssid", mdcfg::STR, &cSsid, false},
    {"pass", mdcfg::STR, &cPass, true},         {"dev_eui", mdcfg::STR, &cDevEui, false},
    {"join_eui", mdcfg::STR, &cJoinEui, false}, {"app_key", mdcfg::STR, &cAppKey, true},
#if defined(MD_NET_ESP8266)
    {"tlsoff", mdcfg::BOOL, &cTlsOff, false},
#endif
#if defined(MD_NET_CELL)
    {"apn", mdcfg::STR, &cApn, false},          {"apn_user", mdcfg::STR, &cApnUser, false},
    {"apn_pass", mdcfg::STR, &cApnPass, true},  {"sim_pin", mdcfg::STR, &cSimPin, true},
    {"rat", mdcfg::INT, &cRat, false},
#endif
};

String nodeId;
String liveJson = "{}";
uint32_t lastSend = 0, lastEvent = 0, lastRead = 0, btnAt = 0;
int lastCode = 0;
bool joined = false;

#if defined(MD_NET_ETH)
EthernetClient ethClient;
SSLClient tlsClient(ethClient, TAs, TAs_NUM, A5);  // A5 als Zufallsquelle (offener Analog-Eingang)
#elif defined(MD_NET_AT) || defined(MD_NET_WIFIS3)
WiFiSSLClient tlsClient;
WiFiClient plainClient;
#elif defined(MD_NET_LORA)
STM32LoRaWAN modem;
#endif
#if defined(MD_NET_WIFIS3)
uint32_t wifiTry = 0;
#elif defined(MD_NET_ESP8266)
BearSSL::WiFiClientSecure tlsClient;
WiFiClient plainClient;
#elif defined(MD_NET_CELL)
TinyGsm modem(Serial1);
TinyGsmClientSecure tlsClient(modem, 0);
TinyGsmClient plainClient(modem, 1);
XPowersPMU pmu;
uint32_t cellTry = 0;
bool pmuOk = false;
#endif

// ---------------- Pins mit Namen (für die Einrichtung im Browser) ----------------
static String pinName(int p) {
#if defined(MD_ARDUINO_NAMES)
  if (p >= A0 && p <= A5) return String("A") + (p - A0);
  return String("D") + p;
#elif defined(ARDUINO_ARCH_RENESAS)
  return String("D") + p;
#elif defined(ARDUINO_ARCH_ESP8266)
  // Beschriftung von D1 mini / NodeMCU
  static const int G[] = {16, 5, 4, 0, 2, 14, 12, 13, 15};
  for (int i = 0; i < 9; i++)
    if (G[i] == p) return String("D") + i + " (GPIO " + p + ")";
  return p == 17 ? String("A0") : String("GPIO ") + p;
#elif defined(ARDUINO_ARCH_ESP32)
  return String("GPIO ") + p;
#else
  PinName n = digitalPinToPinName(p);
  if (n == NC) return String(p);
  String s = "P";
  s += (char)('A' + ((n >> 4) & 0xF));
  s += String((int)(n & 0xF));
  return s;
#endif
}

static void pinArray(JsonArray a, const int* list, size_t n) {
  for (size_t i = 0; i < n; i++) {
    JsonArray x = a.add<JsonArray>();
    x.add(list[i]);
    x.add(pinName(list[i]));
  }
}

#if defined(MD_NET_ETH) || defined(MD_NET_AT) || defined(MD_NET_WIFIS3) || defined(MD_NET_ESP8266) || defined(MD_NET_CELL)
static String claimCode();
#endif
static void cfgExtra(JsonObject o) {
  JsonObject p = o["pins"].to<JsonObject>();
  pinArray(p["dig"].to<JsonArray>(), MD_DIG, MD_COUNT(MD_DIG));
  pinArray(p["in"].to<JsonArray>(), MD_DIG, MD_COUNT(MD_DIG));
  pinArray(p["adc"].to<JsonArray>(), MD_ADC, MD_COUNT(MD_ADC));
  sens::toJson(o["mods"].to<JsonObject>());
  JsonDocument live;
  deserializeJson(live, liveJson);
  o["values"] = live.as<JsonObject>();
  o["node"] = nodeId;
  o["net"] = MD_NET;
  o["wifi"] = 0;
  JsonObject st = o["status"].to<JsonObject>();
  st["code"] = lastCode;
#if defined(MD_NET_ETH) || defined(MD_NET_AT) || defined(MD_NET_WIFIS3) || defined(MD_NET_ESP8266) || defined(MD_NET_CELL)
  if (!cKey.length() && claimCode().length()) o["claim"] = claimCode();
#endif
  st["ago"] = lastSend ? (millis() - lastSend) / 1000 : 0;
#if defined(MD_NET_LORA)
  st["joined"] = joined;
#elif defined(MD_NET_ETH)
  st["ip"] = Ethernet.localIP().toString();
#elif defined(MD_NET_AT) || defined(MD_NET_WIFIS3) || defined(MD_NET_ESP8266)
  st["ip"] = WiFi.localIP().toString();
#elif defined(MD_NET_CELL)
  st["ip"] = modem.isGprsConnected() ? modem.localIP().toString() : String("");
  st["csq"] = modem.getSignalQuality();
  st["pmu"] = pmuOk;
#endif
}

// ---------------- Messen ----------------
static void readLive() {
  JsonDocument d;
  sens::read(d.to<JsonObject>());
  liveJson = "";
  serializeJson(d, liveJson);
  lastRead = millis();
}

static bool keyParts(String& token, String& secret) {
  if (!cKey.startsWith("mdk_") || cKey.length() < 4 + 64 + 1 + 12 || cKey.charAt(68) != '_') return false;
  token = cKey.substring(4, 68);
  secret = cKey.substring(69);
  for (size_t i = 0; i < token.length(); i++) if (!isxdigit((unsigned char)token.charAt(i))) return false;
  for (size_t i = 0; i < secret.length(); i++) if (!isalnum((unsigned char)secret.charAt(i))) return false;
  return true;
}

// ---------------- HTTP(S) von Hand (die Clients bringen keinen HTTP-Client mit) ----------------
#if defined(MD_NET_ETH) || defined(MD_NET_AT) || defined(MD_NET_WIFIS3) || defined(MD_NET_ESP8266) || defined(MD_NET_CELL)
#define MD_HTTP 1
// POST; mit resp auch den Antwortinhalt lesen (höchstens 2 KB)
static int httpPost(Client& c, const String& host, uint16_t port, const String& path, const String& secret, const String& body, String* resp = nullptr) {
  if (!c.connect(host.c_str(), port)) return -3;
  c.print(String("POST ") + path + " HTTP/1.1\r\nHost: " + host + "\r\nContent-Type: application/json\r\n" +
          (secret.length() ? String("X-Machsdir-Secret: ") + secret + "\r\n" : String("")) +
          "Content-Length: " + body.length() + "\r\nConnection: close\r\n\r\n");
  c.print(body);
  uint32_t t = millis();
  String line;
  while (c.connected() && millis() - t < 15000) {
    if (c.available()) {
      char ch = (char)c.read();
      if (ch == '\n') break;
      line += ch;
    }
  }
  if (resp) {
    *resp = "";
    String h;
    bool inBody = false;
    while ((c.connected() || c.available()) && millis() - t < 15000) {
      if (!c.available()) {
        delay(2);
        continue;
      }
      char ch = (char)c.read();
      if (!inBody) {
        if (ch == '\n') {
          if (h.length() == 0 || h == "\r") inBody = true;
          h = "";
        } else {
          h += ch;
        }
      } else if (resp->length() < 2048) {
        *resp += ch;
      }
    }
  }
  c.stop();
  // „HTTP/1.1 200 OK“
  int sp = line.indexOf(' ');
  return sp > 0 ? line.substring(sp + 1, sp + 4).toInt() : -4;
}

static bool netReady() {
#if defined(MD_NET_ETH)
  return true;
#elif defined(MD_NET_CELL)
  return modem.isGprsConnected();
#else
  return WiFi.status() == WL_CONNECTED;
#endif
}

// An machsdir.io schicken: Server-Adresse (https://host[:port]/pfad/) + tail
static int srvPost(const String& tail, const String& secret, const String& body, String* resp = nullptr) {
  if (!netReady()) return -2;
#if defined(MD_NET_ESP8266)
  // Prüfung braucht die Uhrzeit: nach dem Start bis zu 60 s auf NTP warten (Bericht kommt beim nächsten Mal)
  static uint32_t upAt = 0;
  if (!upAt) upAt = millis();
  if (!cTlsOff && time(nullptr) < 1700000000 && millis() - upAt < 60000) return -2;
#endif
  String u = cServer;
  bool tls = u.startsWith("https://");
  u = u.substring(tls ? 8 : 7);
  int slash = u.indexOf('/');
  String hp = slash < 0 ? u : u.substring(0, slash);
  String path = slash < 0 ? String("/") : u.substring(slash);
  if (!path.endsWith("/")) path += "/";
  int colon = hp.indexOf(':');
  String host = colon < 0 ? hp : hp.substring(0, colon);
  uint16_t port = colon < 0 ? (tls ? 443 : 80) : (uint16_t)hp.substring(colon + 1).toInt();
#if defined(MD_NET_ETH)
  return tls ? httpPost(tlsClient, host, port, path + tail, secret, body, resp) : httpPost(ethClient, host, port, path + tail, secret, body, resp);
#else
  return tls ? httpPost(tlsClient, host, port, path + tail, secret, body, resp) : httpPost(plainClient, host, port, path + tail, secret, body, resp);
#endif
}

// Einrichtungscode: ohne Schlüssel einen kurzen Code bei machsdir.io holen, über USB ausgeben und nachfragen.
// Gibt der Kunde den Code in machsdir.io ein, bekommt das Gerät seinen Schlüssel (nur mit dem geheimen Zufallswert).
namespace claim {
String code = "";
String nonce = "";
uint32_t nextAt = 0;
uint32_t rnd() {
#if defined(ARDUINO_ARCH_ESP8266)
  return ESP.random();
#elif defined(ESP32)
  return esp_random();
#else
  return (uint32_t)random(0x7fffffff) ^ (micros() << 7) ^ (uint32_t)analogRead(MD_ADC[0]);
#endif
}
}  // namespace claim

static void claimLoop() {
  if (cKey.length() || !netReady() || (int32_t)(millis() - claim::nextAt) < 0) return;
  if (!claim::nonce.length()) {
    char b[33];
    for (int i = 0; i < 4; i++) snprintf(b + i * 8, 9, "%08lx", (unsigned long)claim::rnd());
    claim::nonce = b;
    claim::code = "";
  }
  JsonDocument q;
  q["node"] = nodeId;
  q["nonce"] = claim::nonce;
  q["board"] = MD_BOARD;
  q["fw"] = FW;
  if (cName.length()) q["name"] = cName;
  String body, resp;
  serializeJson(q, body);
  int c = srvPost(claim::code.length() ? "claim/poll" : "claim", "", body, &resp);
  claim::nextAt = millis() + 5000;
  if (c != 200) {
    if (c == 404) claim::nonce = "";
    claim::nextAt = millis() + (c == 429 ? 600000UL : 30000UL);
    return;
  }
  JsonDocument r;
  if (deserializeJson(r, resp)) return;
  String st = r["data"]["status"] | "";
  if (st == "pending") {
    String nc = r["data"]["code"] | "";
    if (nc != claim::code) {
      claim::code = nc;
      mdcfg::out.printf("Einrichtungscode: %s – in machsdir.io unter Geräte → Gerät hinzufügen eingeben\n", nc.c_str());
    }
  } else if (st == "expired" || st == "done") {
    claim::nonce = "";
    claim::nextAt = millis() + 1000;
  } else if (st == "ready") {
    String k = r["data"]["key"] | "";
    if (!k.startsWith("mdk_")) return;
    JsonDocument cfg;
    cfg["key"] = k;
    String sv = r["data"]["server"] | "";
    if (sv.startsWith("http")) cfg["server"] = sv;
    String nm = r["data"]["name"] | "";
    if (!cName.length() && nm.length()) cfg["name"] = nm.substring(0, 24);
    String j;
    serializeJson(cfg, j);
    mdcfg::out.println("Von machsdir.io übernommen – Geräteschlüssel gespeichert, starte neu");
    mdcfg::apply(j.c_str());  // speichert und startet neu
  }
}
static String claimCode() { return claim::code; }
#endif

static int report() {
  readLive();
  JsonDocument doc;
  doc["node"] = nodeId;
  doc["name"] = cName.length() ? cName : nodeId;
  doc["fw"] = FW;
  doc["board"] = MD_BOARD;
  doc["uptime"] = (uint32_t)(millis() / 1000);
  JsonDocument live;
  deserializeJson(live, liveJson);
  doc["sensors"] = live.as<JsonObject>();
#if MD_HW
  // Board-Infos beim ersten Bericht und danach alle 6 Stunden
  static uint32_t hwAt = 0;
  static bool hwDone = false;
  if (!hwDone || millis() - hwAt > 21600000UL) {
    hwDone = true;
    hwAt = millis();
    JsonObject h = doc["hw"].to<JsonObject>();
    JsonArray on = hw::fill(h);
    JsonArray has = h["if"].as<JsonArray>();
    const char* net = MD_NET;
    if (!strcmp(net, "eth")) { hw::add(has, "eth"); hw::add(on, "eth"); }
    else if (!strncmp(net, "wifi", 4)) { hw::add(has, "wifi"); hw::add(on, "wifi"); }  // auch WLAN-Modul (ESP-AT)
    else if (!strcmp(net, "cell")) { hw::add(has, "lte"); hw::add(on, "lte"); }       // LTE-M / NB-IoT
    else if (!strcmp(net, "lorawan")) { hw::add(has, "lora"); hw::add(on, "lora"); hw::add(on, "lorawan"); }
    hw::add(on, "usb");
  }
#endif
  // immer auch über USB (für `machsdir sensor --serial`)
  mdcfg::out.print("MDREP ");
  serializeJson(doc, mdcfg::out);
  mdcfg::out.println();
  int code = 200;

#if defined(MD_NET_ETH) || defined(MD_NET_AT) || defined(MD_NET_WIFIS3) || defined(MD_NET_ESP8266) || defined(MD_NET_CELL)
  String token, secret;
  if (!keyParts(token, secret)) {
    code = -1;
  } else {
    String body;
    serializeJson(doc, body);
    code = srvPost(token, secret, body);
  }
#elif defined(MD_NET_LORA)
  if (!joined) {
    code = -2;
  } else {
    lpp::Buf b;
    lpp::encode(live.as<JsonObject>(), b, 0);
    modem.setPort(lpp::PORT);
    modem.beginPacket();
    modem.write(b.b, b.n);
    code = modem.endPacket() > 0 ? 200 : -5;
  }
#endif
  lastCode = code;
  lastSend = millis();
  mdcfg::out.printf("Bericht (%s): %d\n", MD_NET, code);
  return code;
}

// ---------------- Verbindung ----------------
#if defined(MD_NET_CELL)
// T-SIM7080G-S3: PMU (AXP2101) versorgt das Modem – ohne sie bleibt das SIM7080G stumm
static bool pmuBegin() {
  if (!pmu.begin(Wire1, AXP2101_SLAVE_ADDRESS, 15, 7)) return false;
  pmu.disableTSPinMeasure();              // kein Temperaturfühler am Akku – sonst lädt er nicht
  pmu.setDC3Voltage(3000);                // Modem
  pmu.enableDC3();
  pmu.setBLDO1Voltage(3300);              // Pegelwandler ESP32 ↔ Modem (nie abschalten)
  pmu.enableBLDO1();
  pmu.setBLDO2Voltage(3300);              // GPS-Teil des Modems
  pmu.enableBLDO2();
  return true;
}
static void modemPower() {
  pinMode(41, OUTPUT);  // PWRKEY
  digitalWrite(41, LOW);
  delay(100);
  digitalWrite(41, HIGH);
  delay(1000);
  digitalWrite(41, LOW);
}
// Ins Mobilfunknetz: höchstens alle 5 Minuten ein Versuch (blockiert bis ca. 1 Minute)
static void cellJoin() {
  cellTry = millis();
  if (!cApn.length()) {
    mdcfg::out.println("Mobilfunk: APN fehlt – über USB einrichten (z. B. „iot.1nce.net“, „internet.telekom“)");
    return;
  }
  if (!modem.testAT(1000)) {
    modemPower();
    int n = 0;
    while (!modem.testAT(1000) && ++n < 15) delay(500);
    if (n >= 15) {
      mdcfg::out.println("Mobilfunk: Modem antwortet nicht (PMU/Strom, Antenne?)");
      return;
    }
  }
  modem.init();
  if (cSimPin.length() && modem.getSimStatus() != SIM_READY) modem.simUnlock(cSimPin.c_str());
  modem.setNetworkMode(38);                          // nur LTE
  modem.setPreferredMode(cRat >= 1 && cRat <= 3 ? cRat : 3);  // 1 LTE-M, 2 NB-IoT, 3 beides
  mdcfg::out.println("Mobilfunk: suche Netz …");
  if (!modem.waitForNetwork(60000L)) {
    mdcfg::out.println("Mobilfunk: kein Netz (SIM, Abdeckung, LTE-M/NB-IoT freigeschaltet?)");
    return;
  }
  if (!modem.gprsConnect(cApn.c_str(), cApnUser.c_str(), cApnPass.c_str())) {
    mdcfg::out.println("Mobilfunk: Datenverbindung fehlgeschlagen (APN prüfen)");
    return;
  }
  mdcfg::out.print("Mobilfunk verbunden: ");
  mdcfg::out.println(modem.localIP().toString());
}
#endif
#if defined(MD_NET_WIFIS3)
// UNO R4 WiFi: WiFi.begin blockiert einige Sekunden – nur beim Start und danach höchstens jede Minute neu versuchen
static void wifiJoin() {
  wifiTry = millis();
  if (!cSsid.length()) {
    mdcfg::out.println("WLAN: noch kein Name eingetragen – über USB einrichten");
    return;
  }
  mdcfg::out.print("WLAN: verbinde mit ");
  mdcfg::out.println(cSsid);
  if (cPass.length()) WiFi.begin(cSsid.c_str(), cPass.c_str());
  else WiFi.begin(cSsid.c_str());
  if (WiFi.status() == WL_CONNECTED) {
    mdcfg::out.print("WLAN verbunden: ");
    mdcfg::out.println(WiFi.localIP().toString());
  }
}
#endif

static void netBegin() {
#if defined(MD_NET_ETH)
  Ethernet.begin();  // DHCP
  mdcfg::out.print("Ethernet: ");
  mdcfg::out.println(Ethernet.localIP().toString());
#elif defined(MD_NET_AT)
  // Serial2 = USART2 (PA2/PA3). Angelegt wird sie über build_opt.h (-DENABLE_HWSERIAL2) – der STM32-Core legt
  // sie sonst nicht an, und ab Core 3.0 lässt sich HardwareSerial nicht mehr selbst erzeugen.
  Serial2.begin(115200);
  WiFi.init(Serial2);
  if (WiFi.status() == WL_NO_MODULE) {
    mdcfg::out.println("ESP-Modul antwortet nicht (AT-Firmware, PA2/PA3, 115200 Baud?)");
    return;
  }
  if (cSsid.length()) {
    WiFi.begin(cSsid.c_str(), cPass.c_str());  // das ESP-Modul merkt sich die Verbindung
  }
#elif defined(MD_NET_ESP8266)
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  configTime(0, 0, "pool.ntp.org", "time.google.com");
  if (cTlsOff) {
    tlsClient.setInsecure();
  } else {
    static BearSSL::X509List roots(MD_ROOTS_LE);
    tlsClient.setTrustAnchors(&roots);
  }
  if (cSsid.length()) WiFi.begin(cSsid.c_str(), cPass.c_str());
  else mdcfg::out.println("WLAN: noch kein Name eingetragen – über USB einrichten");
#elif defined(MD_NET_CELL)
  Wire1.begin(15, 7);
  pmuOk = pmuBegin();
  if (!pmuOk) mdcfg::out.println("PMU (AXP2101) antwortet nicht – Modem bleibt ohne Strom");
  Serial1.begin(115200, SERIAL_8N1, 4, 5);  // Modem: RX 4, TX 5
  cellJoin();
#elif defined(MD_NET_WIFIS3)
  if (WiFi.status() == WL_NO_MODULE) {
    mdcfg::out.println("WLAN-Modul antwortet nicht – Firmware des ESP32-S3 auf dem UNO R4 WiFi aktualisieren");
    return;
  }
  wifiJoin();
#elif defined(MD_NET_LORA)
  if (cAppKey.length() != 32) {
    mdcfg::out.println("LoRaWAN: AppKey fehlt – über USB einrichten");
    return;
  }
  modem.begin(EU868);
  // Reihenfolge wie MKRWAN: joinOTAA(AppEUI/JoinEUI, AppKey[, DevEUI]); ohne DevEUI nimmt der Chip seine eigene
  joined = cDevEui.length() == 16 ? modem.joinOTAA(cJoinEui.c_str(), cAppKey.c_str(), cDevEui.c_str()) : modem.joinOTAA(cJoinEui.c_str(), cAppKey.c_str());
  mdcfg::out.println(joined ? "LoRaWAN: verbunden" : "LoRaWAN: Join fehlgeschlagen – Schlüssel und Abdeckung prüfen");
#endif
}

static void factoryReset() {
  Preferences p;
  p.begin("mdcfg", false);
  p.clear();
  p.end();
  mdcfg::out.println("Werkseinstellungen – Neustart");
  delay(300);
  md_restart();
}

void setup() {
  md_board_init();
  mdcfg::extra = cfgExtra;
  mdcfg::begin(FIELDS, sizeof(FIELDS) / sizeof(FIELDS[0]), FW, MD_BOARD);
  if (MD_BTN >= 0) pinMode(MD_BTN, INPUT_PULLUP);
  uint64_t id = md_chip_id();
  char b[16];
  snprintf(b, sizeof(b), "%02x%02x%02x", (uint8_t)(id >> 16), (uint8_t)(id >> 8), (uint8_t)id);
  nodeId = String("machsdir-") + b;
  sens::defaults();
  sens::fromJson(cMods);
  sens::begin();
  netBegin();
  readLive();
  mdcfg::out.printf("%s %s (%s, %s) bereit\n", FW, nodeId.c_str(), MD_BOARD, MD_NET);
}

void loop() {
  mdcfg::poll();
#if defined(MD_NET_ETH)
  Ethernet.maintain();
#elif defined(MD_NET_WIFIS3)
  if (WiFi.status() != WL_CONNECTED && cSsid.length() && millis() - wifiTry > 60000) wifiJoin();
#elif defined(MD_NET_CELL)
  if (!modem.isGprsConnected() && millis() - cellTry > 300000) cellJoin();
#endif
  if (MD_BTN >= 0 && digitalRead(MD_BTN) == LOW) {
    if (!btnAt) btnAt = millis();
    if (millis() - btnAt > 6000) factoryReset();
  } else {
    btnAt = 0;
  }
#if !defined(MD_NET_LORA)
  // Bewegung/Tür sofort (LoRaWAN nicht: Sendezeit ist begrenzt)
  if (sens::changed() && millis() - lastEvent > 3000) {
    lastEvent = millis();
    report();
  }
#endif
  if (millis() - lastRead > 5000) readLive();
#if defined(MD_NET_LORA)
  uint32_t every = (uint32_t)(cInterval < 300 ? 300 : cInterval) * 1000;  // Fair Use bei TTN: höchstens alle 5 Minuten
#elif defined(MD_NET_CELL)
  uint32_t every = (uint32_t)(cInterval < 60 ? 60 : cInterval) * 1000;  // Datenvolumen: höchstens jede Minute
#else
  uint32_t every = (uint32_t)cInterval * 1000;
#endif
#if defined(MD_HTTP)
  claimLoop();  // ohne Schlüssel: Einrichtungscode holen und nachfragen
#endif
  if (lastSend == 0 ? millis() > 8000 : millis() - lastSend > every) report();
  delay(5);
}
