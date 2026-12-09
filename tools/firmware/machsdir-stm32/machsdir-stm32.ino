/*
  machsdir Sensor für STM32 (STM32duino)
  ---------------------------------------
  Gleiche Module wie die ESP32-Firmware (DS18B20, BH1750, BME280/BMP280, PIR, Reed, Bodenfeuchte, LDR, HC-SR04),
  aber ohne eigenes WLAN. Je nach Board und Build eine dieser Verbindungen:

    MD_NET_ETH   Nucleo-F429ZI / F767ZI: Ethernet (LAN-Buchse), HTTPS über SSLClient (Vertrauensanker in trust_anchors.h)
    MD_NET_AT    Black Pill / Blue Pill: WLAN über ESP32/ESP-01 mit AT-Firmware an Serial2 (PA2 TX → RX des ESP, PA3 RX ← TX)
    MD_NET_LORA  Nucleo-WL55JC: LoRaWAN (OTAA, EU868), Cayenne LPP auf Port 10 – machsdir entschlüsselt selbst
    (immer)      USB: jede Messung zusätzlich als Zeile „MDREP {…}“ – `machsdir sensor --serial` schickt sie weiter

  Einrichtung über USB (115200 Baud, MDCFG-Protokoll) – am einfachsten in machsdir auf der Schnittstellen-Seite
  „Über USB einrichten“ (Chrome/Edge). Felder: name, key, server, interval, mods, ssid, pass, dev_eui, join_eui, app_key.

  Arduino IDE: Boardverwalter „STM32 MCU based boards“ (STMicroelectronics), Bibliotheken „ArduinoJson“ (7.x), „OneWire“,
  „DallasTemperature“ und je nach Verbindung „STM32duino STM32Ethernet“ + „STM32duino LwIP“ + „SSLClient“,
  „WiFiEspAT“ bzw. „STM32duino LoRaWAN“. Vorher tools/dev/sync-firmware.sh ausführen (gemeinsame Dateien).
  Die Verbindung wird je Board gewählt (Nucleo-F429ZI/F767ZI: Ethernet, Nucleo-WL55JC: LoRaWAN, Black Pill: ESP-AT,
  Blue Pill F103C8: nur USB); mit -DMD_NET_ETH / _AT / _LORA / _USB lässt sie sich festlegen.

  Lizenz: MIT – machsdir.io
*/

#include <ArduinoJson.h>
#include "compat.h"
#include "boards.h"
#include "mdcfg.h"
#include "sensors.h"
#include "lpp.h"

// Verbindung je Board automatisch wählen (per -DMD_NET_… überschreibbar)
#if !defined(MD_NET_ETH) && !defined(MD_NET_AT) && !defined(MD_NET_LORA) && !defined(MD_NET_USB)
#if defined(ARDUINO_NUCLEO_F429ZI) || defined(ARDUINO_NUCLEO_F767ZI)
#define MD_NET_ETH 1
#elif defined(ARDUINO_NUCLEO_WL55JC1)
#define MD_NET_LORA 1
#elif defined(ARDUINO_BLACKPILL_F411CE) || defined(ARDUINO_BLACKPILL_F401CE) || defined(ARDUINO_BLUEPILL_F103CB)
#define MD_NET_AT 1
#else
#define MD_NET_USB 1  // Blue Pill F103C8: 64 KB Flash – nur USB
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
#else
#define MD_NET "usb"
#endif

static const char* FW = "machsdir-stm32/1.0";

// ---------------- Einstellungen ----------------
String cName = "";
String cKey = "";  // mdk_<token>_<geheimnis>
String cServer = "https://api.machsdir.io/v1/in/";
int cInterval = 300;
String cMods = "";
String cSsid = "", cPass = "";                // MD_NET_AT
String cDevEui = "", cJoinEui = "0000000000000000", cAppKey = "";  // MD_NET_LORA

mdcfg::Field FIELDS[] = {
    {"name", mdcfg::STR, &cName, false},        {"key", mdcfg::STR, &cKey, true},
    {"server", mdcfg::STR, &cServer, false},    {"interval", mdcfg::INT, &cInterval, false},
    {"mods", mdcfg::STR, &cMods, false},        {"ssid", mdcfg::STR, &cSsid, false},
    {"pass", mdcfg::STR, &cPass, true},         {"dev_eui", mdcfg::STR, &cDevEui, false},
    {"join_eui", mdcfg::STR, &cJoinEui, false}, {"app_key", mdcfg::STR, &cAppKey, true},
};

String nodeId;
String liveJson = "{}";
uint32_t lastSend = 0, lastEvent = 0, lastRead = 0, btnAt = 0;
int lastCode = 0;
bool joined = false;

#if defined(MD_NET_ETH)
EthernetClient ethClient;
SSLClient tlsClient(ethClient, TAs, TAs_NUM, A5);  // A5 als Zufallsquelle (offener Analog-Eingang)
#elif defined(MD_NET_AT)
WiFiSSLClient tlsClient;
WiFiClient plainClient;
#elif defined(MD_NET_LORA)
STM32LoRaWAN modem;
#endif

// ---------------- Pins mit Namen (für die Einrichtung im Browser) ----------------
static String pinName(int p) {
#if defined(MD_ARDUINO_NAMES)
  if (p >= A0 && p <= A5) return String("A") + (p - A0);
  return String("D") + p;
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
  st["ago"] = lastSend ? (millis() - lastSend) / 1000 : 0;
#if defined(MD_NET_LORA)
  st["joined"] = joined;
#elif defined(MD_NET_ETH)
  st["ip"] = Ethernet.localIP().toString();
#elif defined(MD_NET_AT)
  st["ip"] = WiFi.localIP().toString();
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
#if defined(MD_NET_ETH) || defined(MD_NET_AT)
static int httpPost(Client& c, const String& host, uint16_t port, const String& path, const String& secret, const String& body) {
  if (!c.connect(host.c_str(), port)) return -3;
  c.print(String("POST ") + path + " HTTP/1.1\r\nHost: " + host + "\r\nContent-Type: application/json\r\nX-Machsdir-Secret: " + secret +
          "\r\nContent-Length: " + body.length() + "\r\nConnection: close\r\n\r\n");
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
  c.stop();
  // „HTTP/1.1 200 OK“
  int sp = line.indexOf(' ');
  return sp > 0 ? line.substring(sp + 1, sp + 4).toInt() : -4;
}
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
  // immer auch über USB (für `machsdir sensor --serial`)
  mdcfg::out.print("MDREP ");
  serializeJson(doc, mdcfg::out);
  mdcfg::out.println();
  int code = 200;

#if defined(MD_NET_ETH) || defined(MD_NET_AT)
  String token, secret;
  if (!keyParts(token, secret)) {
    code = -1;
  } else {
    // Server-Adresse zerlegen: https://host[:port]/pfad/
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
    String body;
    serializeJson(doc, body);
#if defined(MD_NET_ETH)
    code = tls ? httpPost(tlsClient, host, port, path + token, secret, body) : httpPost(ethClient, host, port, path + token, secret, body);
#else
    code = WiFi.status() != WL_CONNECTED ? -2
           : (tls ? httpPost(tlsClient, host, port, path + token, secret, body) : httpPost(plainClient, host, port, path + token, secret, body));
#endif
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
static void netBegin() {
#if defined(MD_NET_ETH)
  Ethernet.begin();  // DHCP
  mdcfg::out.print("Ethernet: ");
  mdcfg::out.println(Ethernet.localIP().toString());
#elif defined(MD_NET_AT)
  Serial2.begin(115200);
  WiFi.init(Serial2);
  if (WiFi.status() == WL_NO_MODULE) {
    mdcfg::out.println("ESP-Modul antwortet nicht (AT-Firmware, PA2/PA3, 115200 Baud?)");
    return;
  }
  if (cSsid.length()) {
    WiFi.begin(cSsid.c_str(), cPass.c_str());  // das ESP-Modul merkt sich die Verbindung
  }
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
#else
  uint32_t every = (uint32_t)cInterval * 1000;
#endif
  if (lastSend == 0 ? millis() > 8000 : millis() - lastSend > every) report();
  delay(5);
}
