// Copyright (c) 2026 Joachim Sicker – machsdir.io · MIT-Lizenz (siehe LICENSE) · Hinweis auf machsdir.io bei Weitergabe bitte erhalten
/*
  machsdir.io Sensor – Selbstbau-Sensoren für ESP32, ESP32-S2/S3/C3/C6/P4, Heltec V3/V4, Arduino Nano ESP32, Arduino Nesso N1, Olimex ESP32-POE-ISO, WT32-ETH01,
  Raspberry Pi Pico W / Pico 2 W / Pico
  ------------------------------------------------------------------------------------------------------------------------
  WLAN-Boards:
  - Erster Start (oder kein WLAN erreichbar): eigenes WLAN „machsdir-XXXX“ mit Einrichtungsseite (192.168.4.1)
  - Im Heim-WLAN: Weboberfläche unter http://machsdir-xxxx.local bzw. der IP-Adresse (Heltec: steht auf dem Display)
    → Geräteschlüssel (mdk_…) aus machsdir.io eintragen, angeschlossene Module einschalten, Pins wählen
  Pico ohne W: meldet als Zeile „MDREP {…}“ über USB; `machsdir sensor --serial` reicht das an machsdir.io weiter.
  - Meldet alle INTERVAL Sekunden; Bewegung und Tür/Fenster sofort
  - Module: DS18B20/DS1820, BH1750, BME280/BMP280, PIR, Reed-Kontakt, Bodenfeuchte, LDR, HC-SR04
  - Einrichtung auch über USB (MDCFG-Protokoll, z. B. aus machsdir.io im Browser)

  Installieren:
    a) ESP32: machsdir.io → Schnittstellen → Selbstbau-Sensor → „Firmware im Browser installieren“ (Chrome/Edge)
       Pico: .uf2-Datei mit gedrückter BOOTSEL-Taste auf das Laufwerk ziehen
    b) Arduino IDE: Bibliotheken „ArduinoJson“ (7.x), „OneWire“, „DallasTemperature“.
       ESP32: Boardverwalter „esp32“ (Espressif, Core 3.x). Heltec: Board „Heltec WiFi LoRa 32(V3)“ (gilt auch für V4)
       oder ein ESP32-S3-Board mit -DMD_HELTEC. Arduino Nano ESP32: Board „ESP32S3 Dev Module“ mit -DMD_NANO_ESP32
       (oder „Arduino Nano ESP32“ mit Pin-Nummerierung „By GPIO number“). Nesso N1: „ESP32C6 Dev Module“ mit -DMD_NESSO. Pico: Boardverwalter „Raspberry Pi Pico/RP2040/RP2350“ (Earle Philhower).
    Vor dem Kompilieren: tools/dev/sync-firmware.sh (kopiert die gemeinsamen Dateien aus tools/firmware/common).

  Heltec V3/V4: Funkstrecke ohne LoRaWAN-Netz (lora.h) – Sender, Empfänger, Repeater, Kurznachrichten.
    Bibliothek „RadioLib“ (7.x). Region in der Weboberfläche wählen – vorher sendet das Board nichts.

  Werkseinstellungen: BOOT/PRG-Taste (Pico: BOOTSEL) 6 Sekunden gedrückt halten.
  Lizenz: MIT – machsdir.io
*/

#include <ArduinoJson.h>
#include "compat.h"
#include "boards.h"
#define MD_NODE 1  // für gemeinsame Dateien: Sketch machsdir-node (z. B. eingebauter Lagesensor des Nesso N1)
#include "mdcfg.h"
#include "sensors.h"
#include "scan.h"  // Betriebsart Funk-Scanner (ESP32 mit Bluetooth)
#include "act.h"   // Aktoren: Relais, Impuls, Dimmer/PWM
#include "netpath.h"  // Wege ins Internet, Puffer, Display-Modus
#include <time.h>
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
#include <driver/rtc_io.h>  // Akkubetrieb: Pull-up des Melders im Tiefschlaf halten
#define MD_OPEN WIFI_AUTH_OPEN
#endif
#if MD_ETH
#include <ETH.h>  // Olimex ESP32-POE-ISO, WT32-ETH01: LAN8720
#endif
#include "webui.h"
#include "roots.h"  // Zertifikate für offene WLANs
#include "improv.h"  // „Im Browser installieren“ erkennt das Gerät → Update statt Neuinstallation
#include "mqdiag.h"  // MQTT-Selbstdiagnose (1.18.6) – eigene Datei: Arduino erzeugt sonst Prototypen vor dem Typ
// MQTT (Aktoren schalten sofort): Bibliothek PubSubClient ist Pflicht. Kein __has_include – arduino-cli/Arduino IDE
// binden Bibliotheken nur über echte #include-Zeilen ein; mit __has_include fehlte sie bis 1.18.7 in allen Builds
// (Weboberfläche: „Diese Firmware wurde ohne MQTT gebaut“, Befehle nur per HTTP alle 10 s).
// Wer bewusst ohne MQTT bauen will: -DMD_NO_MQTT (bzw. #define MD_NO_MQTT vor diesem Block).
#ifndef MD_NO_MQTT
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
#ifndef MD_MQTT
#define MD_MQTT 0  // ohne WLAN (Pico ohne W): kein MQTT
#endif
#if defined(MD_HELTEC)
#include "heltec.h"
#include "oled.h"
#include <esp_wifi.h>
#include "lora.h"
#include "lorawan.h"  // LoRaWAN (TTN, ChirpStack): nur LoRaWAN oder Ersatzweg für das WLAN
#define HELTEC 1
#define NESSO 0
#elif defined(MD_NESSO)
// Arduino Nesso N1 (1.18.9): Farbdisplay, LoRa SX1262 und LoRaWAN wie bei Heltec – HELTEC steht im Sketch für
// „Board mit Display und LoRa“, NESSO für die wenigen Nesso-Besonderheiten.
#include "nesso.h"
#include "lcd_nesso.h"
#include <esp_wifi.h>
#include "lora.h"
#include "lorawan.h"
#define HELTEC 1
#define NESSO 1
#else
#define HELTEC 0
#define NESSO 0
#endif
// Zigbee-Funkstrecke (1.19.0, nur ESP32-C6/C5): Bau mit „Zigbee ED“ = Sender, mit „Zigbee ZCZR“ = Empfänger (zb.h)
#if defined(ZIGBEE_MODE_ED)
#define MD_ZB 1
#elif defined(ZIGBEE_MODE_ZCZR)
#define MD_ZB 2
#else
#define MD_ZB 0
#endif
#if MD_ZB
#include "zb.h"
#endif
#include "ha.h"      // Home Assistant: MQTT Discovery (1.18) – außerhalb von MD_WIFI, Einstellungen gibt es auf jedem Board (Pico ohne W: ungenutzt)
#include "hwinfo.h"  // Board-Infos: Chip, Speicher, WLAN/Bluetooth/USB/LAN/LoRa
// Repeater (eigenes WLAN mit Internet-Weitergabe): braucht NAPT im ESP-IDF (ab 5.1, im Arduino-Core 3.x eingeschaltet)
// Verschachtelt: ESP_IDF_VERSION_VAL gibt es nur auf dem ESP32 – in einer Zeile mit && bricht der Präprozessor sonst ab (Pico)
#define MD_NAPT 0
#if MD_WIFI && defined(ARDUINO_ARCH_ESP32) && defined(CONFIG_LWIP_IPV4_NAPT)
#if CONFIG_LWIP_IPV4_NAPT && ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 1, 0)
#undef MD_NAPT
#define MD_NAPT 1
#include <esp_netif.h>
#endif
#endif

#if defined(ZIGBEE_MODE_ED)  // Zigbee-Bau (1.19.0): Kennung hinten, damit machsdir.io beim Update wieder den Zigbee-Bau anbietet
static const char* FW = "machsdir-node/1.19.2+zs";
#elif defined(ZIGBEE_MODE_ZCZR)
static const char* FW = "machsdir-node/1.19.2+zr";
#else
static const char* FW = "machsdir-node/1.19.2";
#endif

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
String cMqtt = "auto";  // auto = Broker von machsdir.io, off = nur HTTP, oder host[:port]
String cMqUser = "", cMqPass = "";  // Anmeldung am EIGENEN Broker (leer = Schlüssel von machsdir.io bzw. ohne Anmeldung)
int cPwr = 0;           // Strom (1.18.10): 0 automatisch (sparen, solange keine Ausgänge), 1 volle Leistung, 2 Akkubetrieb (Tiefschlaf),
                        // 3 Akkubetrieb nur Bluetooth (1.18.21): messen, per BTHome senden, schlafen – WLAN nur zur Einrichtung
int pwrSleep = -1;      // eingestellter WLAN-Schlaf (-1 = neu einstellen)
int cNled = 0;          // Nesso: grüne LED im Tiefschlaf (1.18.33) – 0 automatisch (aus, wenn das Gerät zuverlässig aufwacht), 1 an, 2 aus
// Grund des letzten Neustarts (1.18.21) – zeigt, ob das Gerät durch einen Spannungseinbruch, einen Absturz oder einen
// Wächter neu gestartet ist. ESP32: esp_reset_reason(), sonst „unbekannt“.
static const char* resetName() {
#if defined(ARDUINO_ARCH_ESP32)
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "poweron";
    case ESP_RST_EXT: return "ext";
    case ESP_RST_SW: return "sw";
    case ESP_RST_PANIC: return "panic";
    case ESP_RST_INT_WDT: return "int_wdt";
    case ESP_RST_TASK_WDT: return "task_wdt";
    case ESP_RST_WDT: return "wdt";
    case ESP_RST_DEEPSLEEP: return "deepsleep";
    case ESP_RST_BROWNOUT: return "brownout";
    case ESP_RST_USB: return "usb";
    default: return "other";
  }
#else
  return "unknown";
#endif
}
// WLAN-Band (1.18.22): nur Boards mit 5 GHz (ESP32-C5) – 0 automatisch, 1 nur 2,4 GHz, 2 nur 5 GHz
#if defined(ARDUINO_ARCH_ESP32) && defined(CONFIG_SOC_WIFI_SUPPORT_5G)
#include <esp_idf_version.h>
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 4, 0)
#define MD_BAND5 1
#endif
#endif
#ifndef MD_BAND5
#define MD_BAND5 0
#endif
int cWband = 0;
static void bandApply() {
#if MD_BAND5
  esp_wifi_set_band_mode(cWband == 1 ? WIFI_BAND_MODE_2G_ONLY : cWband == 2 ? WIFI_BAND_MODE_5G_ONLY : WIFI_BAND_MODE_AUTO);
#endif
}
int cWeb = 0;           // Weboberfläche (1.18.14): 0 immer an, 1 nur 10 Min. nach dem Start oder einem Tastendruck
// Akkubetrieb (Tiefschlaf) – nicht beim klassischen ESP32: Der Tiefschlaf-Code muss in den IRAM, und der ist dort mit
// WLAN und Bluetooth schon voll („iram0_0_seg overflowed“). Mit -DMD_FORCE_DEEP (z. B. ohne Bluetooth) trotzdem.
#if defined(ARDUINO_ARCH_ESP32) && MD_WIFI && (!defined(CONFIG_IDF_TARGET_ESP32) || defined(MD_FORCE_DEEP))
#define MD_DEEP 1
#else
#define MD_DEEP 0
#endif
#define BLE_SLEEP (MD_DEEP && MD_BLE)  // Akkubetrieb „nur Bluetooth“ (1.18.21)
#define ZB_SLEEP (MD_DEEP && MD_ZB == 1)  // Akkubetrieb „nur Zigbee“ (1.19.0): Strom-Modus 4
#define PWR_MAX (ZB_SLEEP ? 4 : (BLE_SLEEP ? 3 : 2))
static void zbSleepCycle(bool woke);
static bool deepOk();
static bool pwrTimerWake();
static void deepWakePin();
static void bleSleepCycle(bool woke);
static bool pwrSave();
static int deepWakeChoice();
int cDmode = 0;         // Display (Heltec): 0 immer an, 1 aus nach cDsec Sekunden, 2 nur bei Ereignis
int cDsec = 30;
String cSsid2 = "", cPass2 = "", cSsid3 = "", cPass3 = "";  // weitere WLANs (der Reihe nach)
bool cWopen = false;    // offene WLANs nutzen, wenn kein eigenes erreichbar ist (mit Zertifikatsprüfung)
int cCfgSeq = 0;        // zuletzt übernommene Änderung aus machsdir.io (Fernparametrierung)
int cWiz = 0;           // Einrichtungs-Assistent abgeschlossen (1.11): danach hat das Geräte-WLAN ein Passwort
int cHs = 0;            // eigenes WLAN: 0 aus, 1 Insel-Hotspot (Weboberfläche ohne Internet), 2 Repeater (Internet weiterreichen)
String cHsSsid = "";    // Name des eigenen WLANs (leer = machsdir-xxxxxx-net)
String cHsPass = "";    // Passwort (Insel ab 8, Repeater ab 12 Zeichen)
bool cTlsOff = false;   // Zertifikat NICHT prüfen (nur ausdrücklich, Weboberfläche/USB – nie aus der Ferne; offene WLANs prüfen immer)
String cCa = "";        // eigenes Wurzelzertifikat (PEM) für eigenen Server/Broker – zusätzlich zu den eingebauten (roots.h)
String wizPass = "";    // Vorschlag für das Geräte-WLAN-Passwort (zufällig, nur im Speicher, bis er übernommen ist)

mdcfg::Field FIELDS[] = {
    {"name", mdcfg::STR, &cName, false},     {"ssid", mdcfg::STR, &cSsid, false},
    {"pass", mdcfg::STR, &cPass, true},      {"key", mdcfg::STR, &cKey, true},
    {"server", mdcfg::STR, &cServer, false}, {"interval", mdcfg::INT, &cInterval, false},
    {"uipass", mdcfg::STR, &cUiPass, true},  {"mods", mdcfg::STR, &cMods, false},
    {"appass", mdcfg::STR, &cApPass, true},
    {"acts", mdcfg::STR, &cActs, false},   {"mqtt", mdcfg::STR, &cMqtt, false},
    {"mquser", mdcfg::STR, &cMqUser, false}, {"mqpass", mdcfg::STR, &cMqPass, true},
    {"ha", mdcfg::BOOL, &ha::cOn, false},   {"hapre", mdcfg::STR, &ha::cPre, false},
    {"pwr", mdcfg::INT, &cPwr, false},
    {"web", mdcfg::INT, &cWeb, false},
    {"wband", mdcfg::INT, &cWband, false},
#if MD_ZB
    {"zbmode", mdcfg::INT, &zb::cMode, false},
#endif
#if NESSO
    {"imu", mdcfg::INT, &sens::cImu, false}, {"imuang", mdcfg::INT, &sens::cImuAng, false},
    {"imuzp", mdcfg::INT, &sens::cImuZp, false}, {"imuzr", mdcfg::INT, &sens::cImuZr, false},
    {"nled", mdcfg::INT, &cNled, false},
#endif
    {"dmode", mdcfg::INT, &cDmode, false},  {"dsec", mdcfg::INT, &cDsec, false},
    {"ssid2", mdcfg::STR, &cSsid2, false},  {"pass2", mdcfg::STR, &cPass2, true},
    {"ssid3", mdcfg::STR, &cSsid3, false},  {"pass3", mdcfg::STR, &cPass3, true},
    {"wopen", mdcfg::BOOL, &cWopen, false}, {"cseq", mdcfg::INT, &cCfgSeq, false},
    {"wiz", mdcfg::INT, &cWiz, false},
    {"tlsoff", mdcfg::BOOL, &cTlsOff, false},
    {"hs", mdcfg::INT, &cHs, false}, {"hsssid", mdcfg::STR, &cHsSsid, false}, {"hspass", mdcfg::STR, &cHsPass, true}, {"ca", mdcfg::STR, &cCa, false},
    {"bleimp", mdcfg::BOOL, &ble::cImprov, false}, {"bth", mdcfg::INT, &ble::cBth, false}, {"bthkey", mdcfg::STR, &ble::cBthKey, true},
    {"opmode", mdcfg::INT, &scan::cMode, false}, {"scan_wifi", mdcfg::BOOL, &scan::cWifi, false},
    {"probes", mdcfg::BOOL, &scan::cProbes, false}, {"commands", mdcfg::BOOL, &scan::cCommands, false},
#if HELTEC
    {"lmode", mdcfg::INT, &lora::cMode, false}, {"lregion", mdcfg::STR, &lora::cRegion, false},
    {"ldbm", mdcfg::INT, &lora::cDbm, false},   {"lgain", mdcfg::INT, &lora::cGain, false},
    {"lsf", mdcfg::INT, &lora::cSf, false},     {"lnet", mdcfg::STR, &lora::cNet, true},
    {"lwmode", mdcfg::INT, &lw::cMode, false},  {"lwdev", mdcfg::STR, &lw::cDev, false},
    {"lwjoin", mdcfg::STR, &lw::cJoin, false},  {"lwkey", mdcfg::STR, &lw::cKey, true},
    {"lwsleep", mdcfg::INT, &lw::cSleep, false}, {"lwadr", mdcfg::INT, &lw::cAdr, false},
    {"lwsf", mdcfg::INT, &lw::cSf, false},       {"lwfair", mdcfg::INT, &lw::cFair, false},       {"lwdbm", mdcfg::INT, &lw::cDbm, false},
#endif
};

#if MD_WIFI
WebServer web(80);
DNSServer dns;
static int netIdx = -1;  // genutztes gespeichertes WLAN (0–2), -1 = keins/offenes
#endif
String nodeId, host, apSsid, boardName;
bool apOn = false, wifiFail = false;
bool apHs = false;     // läuft das eigene WLAN (Insel/Repeater) statt des Einrichtungs-WLANs?
String viaNode = "";   // Name des machsdir.io-Repeaters, über den dieses Gerät hängt (leer = keiner)
bool hsRestart = false;  // Einstellungen des eigenen WLANs geändert (aus machsdir.io): neu starten
uint32_t staLostAt = 0, staOkAt = 0, wifiTryAt = 0, lastSend = 0, lastEvent = 0, lastRead = 0, btnAt = 0;
int lastCode = 0;
String lastMsg = "";
String lastPath = "";  // Weg des letzten Berichts: "wifi" oder "lora" (Anzeige in der Weboberfläche)
// ---------- Schaltbefehle sofort: MQTT in eigener Aufgabe (ESP32, ab 1.18.3) ----------
// Die Hauptschleife hält gLock, solange sie läuft, und gibt sie nur bei langen Wartezeiten frei (HTTPS-Bericht, Abfrage,
// WLAN-Suche, Messpausen). Genau dann bedient die MQTT-Aufgabe den Broker und schaltet – ohne auf die Schleife zu warten.
// Wer gLock hält, darf alles anfassen; in freigegebenen Abschnitten nur eigene, lokale Daten.
#if MD_MQTT && defined(ARDUINO_ARCH_ESP32)
#define MQ_TASK 1
static SemaphoreHandle_t gLock = nullptr;
static inline void gTake() { if (gLock) xSemaphoreTake(gLock, portMAX_DELAY); }
static inline void gGive() { if (gLock) xSemaphoreGive(gLock); }
#else
#define MQ_TASK 0
static inline void gTake() {}
static inline void gGive() {}
#endif
struct Unlocked {  // Abschnitt ohne Sperre: { Unlocked u; http.POST(…); }
  Unlocked() { gGive(); }
  ~Unlocked() { gTake(); }
};
String liveJson = "{}";
int batMv = 0;
int batPct = -1, batMa = 0;  // Ladestandsanzeige (Nesso N1): % und Strom (> 0 = lädt)
int netFails = 0;              // Berichte in Folge ohne Verbindung zu machsdir.io
uint32_t ethOkAt = 0;          // Ethernet mit Adresse seit (0 = nicht verbunden)

// Online über WLAN oder (Olimex ESP32-POE-ISO) Ethernet
#if MD_WIFI
static bool ethUp() {
#if MD_ETH
  return ETH.linkUp() && ETH.localIP() != IPAddress(0, 0, 0, 0);
#else
  return false;
#endif
}
static bool netUp() { return WiFi.status() == WL_CONNECTED || ethUp(); }
static IPAddress netIP() {
#if MD_ETH
  if (ethUp()) return ETH.localIP();
#endif
  return WiFi.localIP();
}
#endif
bool reportSoon = false;       // gleich melden (z. B. nach übernommenen Einstellungen)
uint32_t restartAt = 0;        // Neustart geplant (übernommene Einstellungen)
uint32_t bufAt = 0, timeOkAt = 0;
int lastInbox = 0;
#if HELTEC
static void wakeDisplay();
#else
static void wakeDisplay() {}
#endif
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
#if defined(MD_BAT_GAUGE)
  batPct = batMv ? board::batteryPct() : -1;
  batMa = batMv ? board::batteryMa() : 0;
#endif
#elif defined(MD_BAT_ADC)
  {  // 1.18.38: Akku über Spannungsteiler (FireBeetle 2 ESP32-C6); unplausible Werte = kein Akku
#ifdef MD_BAT_EN
    pinMode(MD_BAT_EN, OUTPUT);
    digitalWrite(MD_BAT_EN, HIGH);  // 1.18.39: Messung einschalten (XIAO ESP32-C5), danach wieder aus – spart Strom
    delay(3);
#endif
    int mv = analogReadMilliVolts(MD_BAT_ADC) * MD_BAT_MUL;
#ifdef MD_BAT_EN
    digitalWrite(MD_BAT_EN, LOW);
#endif
    batMv = mv > 2500 && mv < 4500 ? mv : 0;
  }
#endif
  ble::values(liveJson, batPct);  // BTHome: aktuelle Werte senden (mit Akkustand, wenn bekannt)
  lastRead = millis();
}

// Board-Infos (hwinfo.h) plus was diese Firmware davon nutzt. local = mit MAC-Adresse (nur Weboberfläche).
static void hwDoc(JsonObject o, bool local) {
  JsonArray on = hw::fill(o, local);
  JsonArray has = o["if"].as<JsonArray>();
#if MD_WIFI
  hw::add(has, "wifi");  // auch über ein Funkmodul neben dem Chip
  hw::add(on, "wifi");
#endif
  if (MD_ETH) {
    hw::add(has, "eth");
    hw::add(on, "eth");
  }
  if ((MD_SCAN && scan::cMode) || ble::used()) hw::add(on, "ble");  // Funk-Scanner, BTHome oder Einrichtung per Handy
#if HELTEC
  hw::add(has, "lora");
  if (lora::cMode || lw::cMode) hw::add(on, "lora");  // 1.19.2: nur wenn genutzt (war immer grün)
  if (lw::cMode) hw::add(on, "lorawan");
#endif
#if MD_ZB
  if (zb::ok) hw::add(on, "thread");  // 1.19.2: Zigbee läuft – Funkteil „Thread / Zigbee“ grün
#endif
  hw::add(on, "usb");  // Einstellungen und Updates über USB gehen immer
#if MD_WIFI
  o["tls"] = !cTlsOff ? (cCa.length() ? "own" : "on") : "off";  // Zertifikatsprüfung (machsdir.io warnt bei „off“)
#endif
}
// Board-Infos beim ersten Bericht und danach alle 6 Stunden mitschicken (ändern sich kaum – spart Daten)
static bool hwDue() {
  static uint32_t at = 0;
  static bool done = false;
  if (done && millis() - at < 21600000UL) return false;
  done = true;
  at = millis();
  return true;
}

static void baseDoc(JsonDocument& doc) {
  doc["node"] = nodeId;
  doc["name"] = cName.length() ? cName : nodeId;
  doc["fw"] = FW;
  doc["board"] = boardName;
  doc["uptime"] = (uint32_t)(millis() / 1000);
  if (millis() < 900000UL) doc["reset"] = resetName();  // 1.18.21: in den ersten 15 Min. nach dem Start: warum neu gestartet
  if (batMv) doc["bat"]["mv"] = batMv;
  if (batMv && batPct >= 0) doc["bat"]["pct"] = batPct;   // Nesso N1: Ladestand aus der Ladestandsanzeige
  if (batMv && batMa > 20) doc["bat"]["charging"] = true;
  if (batMv && batMa) doc["bat"]["ma"] = batMa;  // 1.18.32: Strom laut Ladestandsanzeige (< 0 = Verbrauch aus dem Akku)
  JsonDocument live;
  deserializeJson(live, liveJson);
  doc["sensors"] = live.as<JsonObject>();
  // Einstellungen für die Fernparametrierung in machsdir.io (ohne Passwörter/Schlüssel)
  doc["cfg_seq"] = cCfgSeq;
  JsonObject c = doc["cfg"].to<JsonObject>();
  c["name"] = cName;
  c["interval"] = cInterval;
  c["pwr"] = cPwr;
  c["web"] = cWeb;
  if (MD_BAND5) c["wband"] = cWband;
#if NESSO
  c["imu"] = sens::cImu;  // eingebauter Lagesensor (1.18.21)
  c["imuang"] = sens::cImuAng;
  c["nled"] = cNled;                 // grüne LED im Tiefschlaf (1.18.33)
  c["nledst"] = board::ledState;     // 0 wird geprüft, 1 aus klappt, 2 an nötig
#endif
#if HELTEC
  c["dmode"] = cDmode;
  c["dsec"] = cDsec;
  c["ldbm"] = lora::cDbm;
  c["lmode"] = lora::cMode;
  c["lregion"] = lora::cRegion;
  c["lsf"] = lora::cSf;   // Spreizfaktor (ab 1.18.1): machsdir.io warnt, wenn Geräte einer Funkstrecke unterschiedliche haben
#endif
#if MD_WIFI
  c["wopen"] = cWopen;
  c["bth"] = ble::cBth;                   // BTHome (ab 1.17)
  c["bleimp"] = ble::cImprov;             // Einrichtung per Handy erlaubt
  c["hs"] = cHs;                         // eigenes WLAN (ab 1.16 aus der Ferne einstellbar)
  c["hsssid"] = cHsSsid;
  c["hspass_set"] = cHsPass.length() > 0;  // nur „gesetzt“, nie das Passwort
  c["ssid2"] = cSsid2;                    // weitere WLANs: nur die Namen, nie die Passwörter
  c["ssid3"] = cSsid3;
  c["wnow"] = WiFi.status() == WL_CONNECTED ? netIdx : -1;  // gerade genutztes (lässt sich aus der Ferne nicht ändern)
  c["acts"] = cActs;
  c["mqtt"] = cMqtt;
  c["ha"] = ha::cOn;                     // Home Assistant (MQTT Discovery, ab 1.18)
  c["hapre"] = ha::cPre;
  if (MD_SCAN) c["opmode"] = scan::cMode;
#endif
  JsonObject caps = doc["caps"].to<JsonObject>();
  caps["oled"] = (bool)HELTEC;
  caps["lora"] = (bool)HELTEC;
  caps["zigbee"] = MD_ZB;  // 0 nein, 1 Sender, 2 Empfänger (1.19.0)
  caps["scan"] = (bool)(MD_WIFI && MD_SCAN);
  caps["act"] = (bool)MD_WIFI;
#if defined(ARDUINO_ARCH_ESP32)
  caps["pwr"] = true;  // Stromsparen/Akkubetrieb aus der Ferne einstellbar (1.18.10)
#endif
  caps["reboot"] = true;        // Neustart aus machsdir.io (1.18.27)
  caps["web"] = (bool)MD_WIFI;  // Weboberfläche begrenzbar (1.18.14)
  caps["wband"] = (bool)MD_BAND5;  // WLAN-Band wählbar (1.18.22)
  caps["imu"] = (bool)NESSO;    // eingebauter Lagesensor schaltbar, Auf/zu-Erkennung (1.18.21)
  caps["nled"] = (bool)NESSO;   // grüne LED im Tiefschlaf einstellbar (1.18.33)
  caps["wifi"] = (bool)MD_WIFI;
  caps["hs"] = (bool)MD_WIFI;     // eigenes WLAN aus der Ferne
  caps["hsrep"] = (bool)MD_NAPT;  // … auch als Repeater
  caps["wset"] = (bool)MD_WIFI;   // weitere WLANs (2/3) aus der Ferne
  caps["blex"] = true;            // Firmware kennt Bluetooth-Einstellungen (1.17)
  caps["ble"] = (bool)MD_BLE;     // … und dieses Board kann sie
  caps["ha"] = (bool)(MD_WIFI && MD_MQTT);  // Home Assistant (MQTT Discovery, 1.18)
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
      if (a.fs > 0) x["fs"] = a.fs;            // Abschalten bei Verbindungsverlust (Minuten)
      if (a.tripped) x["tripped"] = true;      // gerade deswegen abgeschaltet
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

// ---------------- Einstellungen aus machsdir.io (Fernparametrierung) ----------------
// Kommt mit der Antwort auf einen Bericht ({"cfg":{"seq":n,"set":{…}}}) oder – bei LoRa-Sendern – als CFG-Rahmen über den
// Empfänger. Nur bekannte Felder, geprüft wie auf der Geräteseite; Passwörter, WLAN und Schlüssel nie aus der Ferne.
static void applyRemote(JsonVariantConst set, uint32_t seq, bool viaLora) {
  if (seq <= (uint32_t)cCfgSeq || !set.is<JsonObjectConst>()) return;
  JsonObjectConst s = set.as<JsonObjectConst>();
  bool restart = false;
  int n = 0;
  if (s["reboot"] | false) { restart = true; n++; }  // Neustart aus machsdir.io (1.18.27)
  if (s["name"].is<const char*>()) {
    cName = s["name"].as<String>().substring(0, 24);
    store("name", cName);
    n++;
  }
  if (s["interval"].is<int>()) {
    int v = s["interval"].as<int>();
    if (v >= 30 && v <= 86400) { cInterval = v; storeInt("interval", v); n++; }
  }
  if (s["web"].is<int>()) {  // Weboberfläche aus der Ferne wieder dauerhaft einschalten (oder begrenzen)
    int v = s["web"].as<int>();
    if (v >= 0 && v <= 1) { cWeb = v; storeInt("web", v); n++; }
  }
  if (MD_BAND5 && s["wband"].is<int>()) {  // gilt nach dem Neustart
    int v = s["wband"].as<int>();
    if (v >= 0 && v <= 2) { cWband = v; storeInt("wband", v); n++; }
  }
#if NESSO
  if (s["imu"].is<int>()) {
    int v = s["imu"].as<int>();
    if (v >= 0 && v <= 2) { sens::cImu = v; storeInt("imu", v); n++; }
  }
  if (s["imuang"].is<int>()) {
    int v = s["imuang"].as<int>();
    if (v >= 5 && v <= 90) { sens::cImuAng = v; storeInt("imuang", v); n++; }
  }
  if (s["nled"].is<int>()) {  // gilt ab dem nächsten Tiefschlaf; „automatisch“ prüft neu
    int v = s["nled"].as<int>();
    if (v >= 0 && v <= 2) {
      if (v == 0 && cNled != 0) board::ledRelearn();
      cNled = v; board::ledMode = v; storeInt("nled", v); n++;
    }
  }
  if (s["imuzp"].is<int>() && s["imuzr"].is<int>()) {  // 9999 löscht die „Zu“-Lage
    int p = s["imuzp"].as<int>(), r = s["imuzr"].as<int>();
    if ((p == 9999 && r == 9999) || (abs(p) <= 900 && abs(r) <= 1800)) { sens::cImuZp = p; sens::cImuZr = r; storeInt("imuzp", p); storeInt("imuzr", r); n++; }
  }
#endif
  if (s["pwr"].is<int>()) {  // gilt sofort (powerTick/deepTick lesen cPwr laufend)
    int v = s["pwr"].as<int>();
    if (v >= 0 && v <= PWR_MAX) { cPwr = v; storeInt("pwr", v); pwrSleep = -1; n++; }
  }
#if MD_ZB
  if (s["zbmode"].is<int>()) {  // Zigbee an/aus (1.19.0) – braucht einen Neustart
    int v = s["zbmode"].as<int>();
    if (v == 0 || v == 1) { storeInt("zbmode", v); restart = true; n++; }
  }
#endif
#if HELTEC
  if (s["dmode"].is<int>()) {
    int v = s["dmode"].as<int>();
    if (v >= 0 && v <= 2) { cDmode = v; storeInt("dmode", v); disp::begin(cDmode, cDsec, millis()); n++; }
  }
  if (s["dsec"].is<int>()) {
    int v = s["dsec"].as<int>();
    if (v >= 5 && v <= 3600) { cDsec = v; storeInt("dsec", v); disp::sec = v; n++; }
  }
  if (s["ldbm"].is<int>()) {
    int v = s["ldbm"].as<int>();
    if (v >= -9 && v <= 30) { storeInt("ldbm", v); restart = true; n++; }
  }
  if (!viaLora && s["lmode"].is<int>()) {
    int v = s["lmode"].as<int>();
    if (v >= 0 && v <= 4) { storeInt("lmode", v); restart = true; n++; }
  }
  if (!viaLora && s["lregion"].is<const char*>()) {  // Funk-Region (nicht über Funk – sonst bricht die Strecke ab)
    String rg = s["lregion"].as<String>();
    bool known = rg.length() == 0;
    for (const auto& r : p2p::REGIONS) if (rg == r.id) known = true;
    if (known) { store("lregion", rg); restart = true; n++; }
  }
#endif
#if MD_WIFI
  if (!s["wopen"].isNull()) { cWopen = s["wopen"].as<bool>(); storeBool("wopen", cWopen); n++; }
  if (!viaLora && s["acts"].is<const char*>()) {
    String a = s["acts"].as<String>();
    int want = 0;
    for (int i = 0, st = 0; i <= (int)a.length(); i++)
      if (i == (int)a.length() || a.charAt(i) == ';') { if (i > st) want++; st = i + 1; }
    if (a.length() <= 600 && act::check(a.c_str(), isOutPin) == want) { store("acts", a); restart = true; n++; }
  }
  if (!viaLora && s["mqtt"].is<const char*>()) {
    String m = s["mqtt"].as<String>();
    if (m.length() <= 100 && m.indexOf(' ') < 0) { store("mqtt", m.length() ? m : String("auto")); restart = true; n++; }
  }
  // Home Assistant (ab 1.18): Discovery an/aus und Präfix – gilt nur mit eigenem Broker
  if (!viaLora && !s["ha"].isNull() && s["ha"].as<bool>() != ha::cOn) {
    storeBool("ha", s["ha"].as<bool>());
    restart = true;
    n++;
  }
  if (!viaLora && s["hapre"].is<const char*>()) {
    String v = ha::id(s["hapre"].as<String>());
    if (v.length() && v != ha::cPre) { store("hapre", v); restart = true; n++; }
  }
  if (!viaLora && MD_SCAN && s["opmode"].is<int>()) {
    int v = s["opmode"].as<int>();
    if (v >= 0 && v <= 2) { storeInt("opmode", v); restart = true; n++; }
  }
  // Bluetooth (ab 1.17): BTHome und Einrichtung per Handy – Neustart, damit Bluetooth passend startet
  if (!viaLora && s["bth"].is<int>()) {
    int v = s["bth"].as<int>();
    if (v >= 0 && v <= 2 && v != ble::cBth) { storeInt("bth", v); restart = true; n++; }
  }
  if (!viaLora && !s["bleimp"].isNull() && s["bleimp"].as<bool>() != ble::cImprov) {
    storeBool("bleimp", s["bleimp"].as<bool>());
    restart = true;
    n++;
  }
  // Eigenes WLAN (ab 1.16): Betriebsart, Name, Passwort – nie über LoRa (Passwort!), gleiche Regeln wie am Gerät
  if (!viaLora && (!s["hs"].isNull() || !s["hsssid"].isNull() || !s["hspass"].isNull())) {
    int m = s["hs"] | cHs;
    String ss = s["hsssid"].is<const char*>() ? s["hsssid"].as<String>() : cHsSsid;
    ss.trim();
    String pw = s["hspass"].is<const char*>() ? s["hspass"].as<String>() : String("");
    if (!pw.length()) pw = cHsPass;
    if (m >= 0 && m <= 2 && !(m == 2 && !MD_NAPT) && ss.length() <= 32 && pw.length() <= 63 && (!m || pw.length() >= (m == 2 ? 12u : 8u))) {
      cHs = m;
      cHsSsid = ss;
      cHsPass = pw;
      storeInt("hs", m);
      store("hsssid", ss);
      store("hspass", pw);
      hsRestart = true;
      n++;
    } else {
      mdcfg::out.println("Eigenes WLAN aus machsdir.io abgelehnt (Passwort zu kurz oder auf diesem Board nicht möglich)");
    }
  }
  // Weitere WLANs 2 und 3 – nie das gerade genutzte (sonst könnte man sich aussperren); Haupt-WLAN nur am Gerät
  for (int k = 1; k <= 2; k++) {
    const char* ks = k == 1 ? "ssid2" : "ssid3";
    const char* kp = k == 1 ? "pass2" : "pass3";
    if (viaLora || !s[ks].is<const char*>()) continue;
    if (WiFi.status() == WL_CONNECTED && netIdx == k) {
      mdcfg::out.printf("%s aus machsdir.io abgelehnt: gerade in Benutzung\n", ks);
      continue;
    }
    String& cs = k == 1 ? cSsid2 : cSsid3;
    String& cp = k == 1 ? cPass2 : cPass3;
    String ss = s[ks].as<String>();
    ss.trim();
    String pw = s[kp].is<const char*>() ? s[kp].as<String>() : (ss == cs ? cp : String(""));
    if (ss.length() > 32 || pw.length() > 63 || (pw.length() && pw.length() < 8)) continue;
    cs = ss;
    cp = ss.length() ? pw : String("");
    store(ks, cs);
    store(kp, cp);
    n++;
  }
#endif
  cCfgSeq = (int)seq;
  storeInt("cseq", cCfgSeq);
  mdcfg::out.printf("Einstellungen aus machsdir.io übernommen: %d (Nr. %lu)%s\n", n, (unsigned long)seq, restart ? ", Neustart" : "");
  wakeDisplay();
  reportSoon = true;
  if (restart) restartAt = millis() + 4000;  // Antwort/Bestätigung noch rausgehen lassen
}

#if MD_WIFI
// Wege ins Internet: Index des aktuellen WLANs (route), offenes Netz?
static bool netOpen = false;
static String netSsid = "";
static uint32_t netOpenAt = 0;
// Zertifikat des Servers immer prüfen (ab 1.14, auch im eigenen WLAN): sonst könnte jemand im Netz den Geräteschlüssel
// mitlesen oder mit gefälschten Antworten Aktoren schalten. Eigenes Wurzelzertifikat (cCa) oder die eingebauten (roots.h).
// Ohne Prüfung nur, wenn ausdrücklich ausgeschaltet – und nie in offenen WLANs.
static bool tlsCheck() { return !cTlsOff || netOpen; }
static String caAll = "";  // eigenes Wurzelzertifikat + eingebaute (nur wenn ein eigenes eingetragen ist)
// Speicher sparen (1.15.1): Jede Wurzel kostet beim Verbindungsaufbau RAM. Für machsdir.io reichen die zwei von
// Let's Encrypt; schlägt die Prüfung damit fehl, ab dann alle eingebauten (tlsFull).
static bool tlsFull = false, tlsLe = false;
// Uhrzeit ohne NTP (1.18.26): Manche WLANs (z. B. abgeschottete IoT-Netze) sperren NTP. Dann die Uhrzeit aus dem
// „Date“-Kopf einer einfachen HTTP-Anfrage an den Server übernehmen (Port 80, nur zum Stellen der Uhr – ohne Daten).
static String urlHost(const String& url);
static void timeFallback() {
#if defined(ARDUINO_ARCH_ESP32)
  static uint32_t triedAt = 0;
  if (time(nullptr) > 1700000000 || !staOkAt || millis() - staOkAt < 15000) return;
  if (triedAt && millis() - triedAt < 300000) return;
  triedAt = millis();
  HTTPClient http;
  WiFiClient plain;
  const char* hdr[] = {"Date"};
  http.collectHeaders(hdr, 1);
  http.setTimeout(4000);
  if (!http.begin(plain, "http://" + urlHost(cServer) + "/")) return;
  int code = http.sendRequest("HEAD");
  String d = http.header("Date");  // z. B. „Mon, 21 Dec 2026 15:50:00 GMT“
  http.end();
  struct tm t = {};
  if (code > 0 && d.length() && strptime(d.c_str(), "%a, %d %b %Y %H:%M:%S", &t)) {
    setenv("TZ", "UTC0", 1);
    tzset();
    time_t e = mktime(&t);
    if (e > 1700000000) {
      struct timeval tv = {e, 0};
      settimeofday(&tv, nullptr);
      mdcfg::out.printf("Uhrzeit über HTTP gestellt (NTP gesperrt?): %s\n", d.c_str());
    }
  }
#endif
}
static String urlHost(const String& url) {
  int a = url.indexOf("://");
  a = a < 0 ? 0 : a + 3;
  int e = a;
  while (e < (int)url.length() && url[e] != '/' && url[e] != ':') e++;
  return url.substring(a, e);
}
static void tlsSetup(WiFiClientSecure& tls, const String& host) {
  tlsLe = false;
  if (!tlsCheck()) {
    tls.setInsecure();
  } else if (cCa.length()) {
    if (!caAll.length()) caAll = cCa + "\n" + MD_ROOTS;  // zusätzlich – machsdir.io bleibt erreichbar
    tls.setCACert(caAll.c_str());
  } else if (!tlsFull && (host == "machsdir.io" || host.endsWith(".machsdir.io"))) {
    tlsLe = true;
    tls.setCACert(MD_ROOTS_LE);
  } else {
    tls.setCACert(MD_ROOTS);
  }
}
// Die Prüfung braucht die Uhrzeit (Gültigkeit des Zertifikats). Nach dem Verbinden bis zu 60 s auf NTP warten –
// Messungen werden so lange gepuffert. Danach trotzdem versuchen (manche Netze sperren NTP).
static bool tlsWait() {
  if (!tlsCheck() || time(nullptr) > 1700000000) return false;
  uint32_t up = staOkAt;
#if MD_ETH
  if (!up) up = ethOkAt;
#endif
  return up && millis() - up < 60000;
}
static String tlsErr = "";  // letzter TLS-Fehler (Weboberfläche)
// Fehlertext der TLS-Verbindung (ESP32) – z. B. „X509 - Certificate verification failed“
static void tlsNote(WiFiClientSecure& tls, int code) {
#if defined(ARDUINO_ARCH_ESP32)
  if (code >= 0) { tlsErr = ""; return; }
  char b[96] = {0};
  if (tls.lastError(b, sizeof b) && b[0]) {
    tlsErr = b;
    if (tlsLe && strstr(b, "X509")) tlsFull = true;  // Zertifikat nicht von Let's Encrypt: ab jetzt alle Wurzeln
  }
#else
  (void)tls;
  if (code >= 0) tlsErr = "";
#endif
}
static uint32_t tlsMemN = 0;  // so oft TLS am Speicher gescheitert (Weboberfläche)
static bool tlsMemErr() { return tlsErr.indexOf("emory") >= 0 || tlsErr.indexOf("alloc") >= 0; }
// Bericht als JSON an machsdir.io schicken (eigener oder – beim LoRa-Empfänger – weitergereichter)
static int httpPost(const String& body, String& errMsg, String* respOut = nullptr) {
  String token, secret;
  if (!keyParts(token, secret)) return -1;
  if (!netUp()) return -2;
  String url = cServer;
  if (!url.endsWith("/")) url += "/";
  url += token;
  bool https = url.startsWith("https");
  int code = -1;
  String resp;
  for (int attempt = 0; attempt < 2; attempt++) {
    HTTPClient http;
    WiFiClientSecure tls;
    WiFiClient plain;
    if (https) {
      tlsSetup(tls, urlHost(url));
      http.begin(tls, url);
    } else {
      http.begin(plain, url);
    }
    http.addHeader("Content-Type", "application/json");
    http.addHeader("X-Machsdir-Secret", secret.c_str());
    http.setTimeout(8000);  // kürzer: solange gesendet wird, antwortet die Weboberfläche nicht
    {
      Unlocked u;  // MQTT läuft währenddessen weiter (Schaltbefehle)
      code = http.POST(body);
      resp = http.getString();
    }
    if (https) tlsNote(tls, code);
    http.end();
    // „SSL - Memory allocation failed“: einmal kurz warten und neu versuchen (MQTT bleibt verbunden – Echtzeit)
    if (!(https && code < 0 && tlsMemErr() && attempt == 0)) break;
    tlsMemN++;
    delay(1500);
  }
  if (respOut) *respOut = resp;
  errMsg = "";
  if (code != 200) {
    JsonDocument e;
    if (!deserializeJson(e, resp)) errMsg = e["error"]["message"] | "";
  }
  if (code < 0 && tlsErr.length()) errMsg = "TLS: " + tlsErr;
  return code;
}

// MQTT-Zugang (von machsdir.io in der Antwort auf den Bericht oder per Einstellung „mqtt“)
static String mqHostRx = "";  // vom Server
static int mqPortRx = 0;
static bool mqTlsRx = true;
static String mqHost = "";    // aktuell verwendet (PubSubClient merkt sich nur den Zeiger)
static int mqPort = 0;
static int mqErr = 0;
static uint32_t mqTryAt = 0, mqWait = 5000, actPollAt = 0, actRepAt = 0;
#if defined(ARDUINO_ARCH_ESP32)
// 1.19.2: PubSubClient wartet nach dem Anmelden in einer Schleife ohne Pause auf die Antwort des Brokers. Auf Chips mit
// einem Kern (C6, C5, C3) bekam der Netzwerkteil mit Core 3.3 dann keine Rechenzeit – die Antwort kam nie an (Fehler -4,
// jeder Versuch kostete zudem Speicher). Beim Warten jeweils 1 ms abgeben.
template <class C>
class MdYield : public C {
 public:
  int available() override {
    int n = C::available();
    if (n <= 0) delay(1);
    return n;
  }
};
MdYield<WiFiClientSecure> mqTls;
MdYield<WiFiClient> mqPlain;
#else
WiFiClientSecure mqTls;
WiFiClient mqPlain;
#endif
PubSubClient mq;
// Zweite Verbindung (ab 1.18.4, nur ESP32): Mit eigenem Broker (z. B. Home Assistant) schickt machsdir.io seine Befehle
// trotzdem an den Broker von machsdir.io – ohne diese Verbindung kämen sie erst mit der HTTP-Abfrage (alle 10 s) an.
#if MD_MQTT && defined(ARDUINO_ARCH_ESP32)
#define MQ2 1
MdYield<WiFiClientSecure> mq2Tls;
MdYield<WiFiClient> mq2Plain;
PubSubClient mq2;
static String mq2Host = "";
static int mq2Err = 0;
static uint32_t mq2TryAt = 0, mq2Wait = 5000;
#else
#define MQ2 0
#endif
#if MQ2
static inline bool mq2Up() { return mq2.connected(); }
#else
static inline bool mq2Up() { return false; }
#endif

// Einrichtungscode: Ohne Schlüssel holt sich das Gerät bei machsdir.io einen kurzen Code (z. B. K7Q-4MD), zeigt ihn an
// (Display, Weboberfläche, USB) und fragt alle 5 s nach. Gibt der Kunde den Code in machsdir.io ein, bekommt das Gerät
// seinen Schlüssel – abholen kann ihn nur, wer den geheimen Zufallswert (nonce) kennt, also nur dieses Gerät.
namespace claim {
String code = "";       // aktueller Code (leer = noch keiner)
String nonce = "";      // geheimer Zufallswert, bleibt im RAM
uint32_t left = 0;      // Restlaufzeit beim letzten Nachfragen (s)
uint32_t at = 0;        // wann zuletzt nachgefragt
uint32_t nextAt = 0;    // nächste Anfrage
bool on() { return !cKey.length() && netUp(); }
uint32_t rnd() {
#if defined(ARDUINO_ARCH_RP2040)
  return rp2040.hwrand32();
#elif defined(ESP32)
  return esp_random();
#else
  return (uint32_t)random(0x7fffffff) ^ micros();
#endif
}
}  // namespace claim

static int claimPost(const char* path, const String& body, String& resp) {
  String url = cServer;
  if (!url.endsWith("/")) url += "/";
  url += path;
  HTTPClient http;
  WiFiClientSecure tls;
  WiFiClient plain;
  if (url.startsWith("https")) {
    tlsSetup(tls, urlHost(url));
    http.begin(tls, url);
  } else {
    http.begin(plain, url);
  }
  http.addHeader("Content-Type", "application/json");
  http.setTimeout(8000);
  int code;
  {
    Unlocked u;
    code = http.POST(body);
    resp = http.getString();
  }
  http.end();
  return code;
}

static void claimLoop() {
  if (!claim::on() || (int32_t)(millis() - claim::nextAt) < 0 || tlsWait()) return;
  if (!claim::nonce.length()) {
    char b[33];
    for (int i = 0; i < 4; i++) snprintf(b + i * 8, 9, "%08lx", (unsigned long)claim::rnd());
    claim::nonce = b;
    claim::code = "";
  }
  JsonDocument q;
  q["node"] = nodeId;
  q["nonce"] = claim::nonce;
  q["board"] = boardName;
  q["fw"] = FW;
  if (cName.length()) q["name"] = cName;
  String body, resp;
  serializeJson(q, body);
  int c = claimPost(claim::code.length() ? "claim/poll" : "claim", body, resp);
  claim::nextAt = millis() + 5000;
  claim::at = millis();
  if (c != 200) {
    if (c == 404) claim::nonce = "";  // Server kennt den Code nicht (mehr): neu anfordern
    claim::nextAt = millis() + (c == 429 ? 600000UL : 30000UL);
    return;
  }
  JsonDocument r;
  if (deserializeJson(r, resp)) return;
  String st = r["data"]["status"] | "";
  if (st == "pending") {
    String nc = r["data"]["code"] | "";
    claim::left = r["data"]["expires_in"] | 0;
    if (nc != claim::code) {
      claim::code = nc;
      mdcfg::out.printf("Einrichtungscode: %s – in machsdir.io unter Geräte → Gerät hinzufügen eingeben (%lu min gültig)\n", nc.c_str(), (unsigned long)(claim::left / 60));
      wakeDisplay();
    }
  } else if (st == "expired" || st == "done") {
    claim::nonce = "";  // neuer Zufallswert → neuer Code
    claim::nextAt = millis() + 1000;
  } else if (st == "ready") {
    String k = r["data"]["key"] | "";
    String sv = r["data"]["server"] | "";
    String nm = r["data"]["name"] | "";
    String old = cKey, t, s;
    cKey = k;
    if (!keyParts(t, s)) {
      cKey = old;
      return;
    }
    if (sv.startsWith("http")) store("server", sv.substring(0, 200));
    if (!cName.length() && nm.length()) store("name", nm.substring(0, 24));
    store("key", k);
    claim::code = "";
    mdcfg::out.println("Von machsdir.io übernommen – Geräteschlüssel gespeichert, starte neu");
    wakeDisplay();
    restartAt = millis() + 2000;
  }
}

// Neuere Firmware laut machsdir.io (Version und Link zur Seite „Firmware aktualisieren“ mit vorausgewähltem Board)
static String fwNew, fwNewUrl;

static void actResponse(const String& resp) {
  JsonDocument d;
  if (deserializeJson(d, resp)) return;
  if (d["fw"].is<JsonObject>()) {
    fwNew = String((const char*)(d["fw"]["latest"] | ""));
    String u = d["fw"]["url"] | "";
    fwNewUrl = u.startsWith("https://") || u.startsWith("http://") ? u : "";
  } else if (d["ok"].is<bool>()) {
    fwNew = "";  // aktuell (oder Hinweis zurückgenommen)
  }
  if (d["cfg"].is<JsonObject>()) applyRemote(d["cfg"]["set"], d["cfg"]["seq"] | 0u, false);
  if (d["act"].is<JsonObject>())
    for (JsonPairConst kv : d["act"].as<JsonObjectConst>()) actCommand(kv.key().c_str(), kv.value(), 0);
  if (d["mqtt"].is<JsonObject>()) {
    mqHostRx = d["mqtt"]["host"] | "";
    mqPortRx = d["mqtt"]["port"] | 8883;
    mqTlsRx = d["mqtt"]["tls"] | true;
  }
}

static bool mqOwn() { return cMqtt.length() && cMqtt != "auto" && cMqtt != "off"; }
static bool haOn() { return MD_MQTT && ha::cOn && mqOwn(); }  // Home Assistant nur mit eigenem Broker
static String mqBase() {
  String token, secret;
  if (!keyParts(token, secret)) token = "local";  // eigener Broker ohne machsdir.io-Schlüssel
  return "md/" + token + "/" + nodeId;
}

// Ziel ermitteln: Einstellung „mqtt“ (host[:port]) oder Angabe von machsdir.io
// 1.19.2: Zigbee-Empfänger ohne PSRAM (C6): Zigbee, WLAN und die HTTPS-Berichte lassen für eine dauerhafte MQTT-Verbindung
// (TLS ~40 KB) zu wenig Speicher – im Test fiel der Tiefstwert auf 0–8 KB, Verbindungen scheiterten an „Memory allocation“.
// Dann kein MQTT über machsdir.io: Ausgänge schalten weiter per HTTP (alle 10 s). Ein eigener Broker bleibt möglich.
static bool zbLowMem() {
#if MD_ZB == 2 && defined(ARDUINO_ARCH_ESP32)
  return zb::cMode && !psramFound();
#else
  return false;
#endif
}
static bool mqZbNoMem() { return zbLowMem() && !mqOwn(); }
static bool mqTarget(String& h, int& port, bool& tls) {
  if (cMqtt == "off") return false;
  if (cMqtt.length() && cMqtt != "auto") {
    int c = cMqtt.lastIndexOf(':');
    h = c > 0 ? cMqtt.substring(0, c) : cMqtt;
    port = c > 0 ? cMqtt.substring(c + 1).toInt() : 8883;
    tls = port != 1883;
    return h.length() > 0 && port > 0;
  }
  if (mqZbNoMem()) return false;
  if (!mqHostRx.length()) return false;
  h = mqHostRx;
  port = mqPortRx;
  tls = mqTlsRx;
  return true;
}

static void mqMessage(char* topic, byte* payload, unsigned int len) {
  char key[25];
  String base = mqBase();
  int hv = 0;
  if (haOn() && ha::command(topic, base, payload, len, key, sizeof key, hv)) {  // aus Home Assistant
    if (act::local(key, hv, millis())) mdcfg::out.printf("Aktor %s: %d (Home Assistant)\n", key, hv);
    return;
  }
  if (!act::keyFromTopic(topic, base.c_str(), key, sizeof key)) return;
  JsonDocument d;
  if (deserializeJson(d, payload, len)) return;
  actCommand(key, d.as<JsonVariantConst>(), 0);
}

static bool haOn();
static void mqPublishStates() {
  bool m1 = mq.connected();
  if (!m1 && !mq2Up()) return;
  String base = mqBase();
  char b[64];
  for (int i = 0; i < act::n; i++) {
    const act::Act& a = act::list[i];
    if (m1 && haOn()) {  // Home Assistant: einfacher Zustand, auch direkt nach dem Start
      if (a.type == act::PWM) snprintf(b, sizeof b, "%d", a.val);
      else snprintf(b, sizeof b, "%s", a.on ? "ON" : "OFF");
      if (a.type != act::PULSE) mq.publish((base + "/" + a.key + "/ha_state").c_str(), b, true);
    }
    if (a.fresh) continue;  // Ruhezustand nach dem Start nicht als Zustand melden
    act::stateJson(a, b, sizeof b);
    String t = base + "/" + a.key + "/state";
    if (m1) mq.publish(t.c_str(), b, true);
#if MQ2
    if (mq2.connected()) mq2.publish(t.c_str(), b, true);  // machsdir.io erkennt daran die Bestätigung
#endif
  }
}

#if MQ2
// Verbindung zum Broker von machsdir.io zusätzlich zum eigenen – nur Befehle (…/set) und Zustände (…/state)
static bool mq2Want() {
  return mqOwn() && act::n > 0 && mqHostRx.length() && !(mqHostRx == mqHost && mqPortRx == mqPort) && !zbLowMem();  // zweite TLS-Verbindung: zu viel neben Zigbee
}
static void mq2Loop() {
  if (!mq2Want()) {
    if (mq2.connected()) mq2.disconnect();
    mq2D.was = false;  // gewollt getrennt – kein Abbruch
    mq2D.since = 0;
    return;
  }
  if (mq2.connected()) {
    mq2.loop();
    act::contact(millis());
  }
  if (mqDiagTick(mq2D, mq2.connected(), mq2.state())) {
    mq2TryAt = 0;  // abgebrochen: sofort neu verbinden
    mq2Wait = 5000;
    mdcfg::out.printf("MQTT machsdir.io getrennt (Status %d) – verbinde neu\n", mq2D.err);
  }
  if (mq2.connected()) return;
  String token, secret;
  if (!keyParts(token, secret)) return;
  if (mq2TryAt && millis() - mq2TryAt < mq2Wait) return;
  if (mqTlsRx && tlsWait()) return;
  mq2TryAt = millis();
  mq2Host = mqHostRx;
  if (mqTlsRx) {
    tlsSetup(mq2Tls, mq2Host);
    mq2.setClient(mq2Tls);
  } else {
    mq2.setClient(mq2Plain);
  }
  mq2.setServer(mq2Host.c_str(), mqPortRx);
  mq2.setBufferSize(512);
  mq2.setKeepAlive(30);
  mq2.setSocketTimeout(4);
  mq2.setCallback(mqMessage);
  String base = mqBase();
  String will = base + "/status";
  // eigene Client-ID: Läuft der „eigene“ Broker doch über machsdir.io (andere Schreibweise/Port), würden sich zwei
  // Verbindungen mit gleicher ID gegenseitig hinauswerfen – Befehle kämen dann nur noch per HTTP
  String cid = nodeId + "-md";
  if (!mq2.connect(cid.c_str(), token.c_str(), secret.c_str(), will.c_str(), 1, true, "offline")) {
    mq2Err = mq2.state();
    mqDiagFail(mq2D, mq2Err);
    mq2Wait = mq2Wait < 60000 ? mq2Wait * 2 : 60000;  // 5 s, 10 s, … höchstens 1 Min. (Befehle sollen schnell wieder ankommen)
    mdcfg::out.printf("MQTT machsdir.io %s:%d: Fehler %d\n", mq2Host.c_str(), mqPortRx, mq2Err);
    return;
  }
  mq2Err = 0;
  mq2Wait = 5000;
  mq2.publish(will.c_str(), "online", true);
  mq2.subscribe((base + "/+/set").c_str(), 1);
  mqPublishStates();
  mdcfg::out.printf("MQTT machsdir.io verbunden: %s:%d (Befehle aus machsdir.io)\n", mq2Host.c_str(), mqPortRx);
}
#endif

// ---- Home Assistant (MQTT Discovery) ----
static bool haPub(const String& t, const String& p, bool retain) { return mq.publish(t.c_str(), p.c_str(), retain); }
static ha::Dev haDev() {
  ha::Dev v;
  v.node = nodeId;
  v.name = cName;
  v.model = boardName;
  v.fw = FW;
  if (WiFi.status() == WL_CONNECTED) v.url = "http://" + WiFi.localIP().toString();
  v.base = mqBase();
  return v;
}
static uint32_t haAt = 0;
static String haLast = "";
static bool haNow = false;  // Bewegung/Tür: sofort senden
static void haAnnounce(bool force) {
  ha::Dev v = haDev();
  ha::Out o[act::MAX];
  for (int i = 0; i < act::n; i++) o[i] = {act::list[i].key, act::typeName(act::list[i].type)};
  ha::outputs(haPub, v, o, act::n, force);
  ha::sensors(haPub, v, liveJson, force);
}
// Messwerte an <basis>/values: bei Änderung höchstens alle 10 s, sonst jede Minute (und sofort bei Ereignissen)
static void haLoop() {
  if (!haOn() || !mq.connected()) return;
  uint32_t now = millis();
  bool changed = liveJson != haLast;
  if (!(haNow || (changed && now - haAt >= 10000) || now - haAt >= 60000)) return;
  haNow = false;
  haAt = now;
  ha::sensors(haPub, haDev(), liveJson, false);  // neue Sensoren nachmelden
  if (mq.publish((mqBase() + "/values").c_str(), liveJson.c_str(), true)) haLast = liveJson;
}

static void mqttLoop() {
  if (!MD_MQTT) return;  // ohne PubSubClient gebaut: nur HTTP
  bool want = (act::n > 0 || haOn()) && netUp();
  if (!want) {
    if (mq.connected()) mq.disconnect();
    mqD.was = false;
    mqD.since = 0;
#if MQ2
    if (mq2.connected()) mq2.disconnect();
    mq2D.was = false;
    mq2D.since = 0;
#endif
    return;
  }
#if MQ2
  mq2Loop();
#endif
  if (mq.connected()) {
    mq.loop();
    act::contact(millis());  // Verbindung zum Broker steht
    haLoop();
  }
  if (mqDiagTick(mqD, mq.connected(), mq.state())) {
    mqTryAt = 0;  // abgebrochen: sofort neu verbinden statt erst nach der Wartezeit
    mqWait = 5000;
    mdcfg::out.printf("MQTT getrennt (Status %d) – verbinde neu\n", mqD.err);
  }
  if (mq.connected()) return;
  String h, token, secret;
  int port = 0;
  bool tls = true;
  if (!mqTarget(h, port, tls)) return;
  // Anmeldung: eigener Broker mit Benutzer/Passwort, sonst Schlüssel von machsdir.io; eigener Broker notfalls ohne
  bool key = keyParts(token, secret);
  if (mqOwn() && cMqUser.length()) {
    token = cMqUser;
    secret = cMqPass;
    key = true;
  }
  if (!key && !mqOwn()) return;
  if (mqTryAt && millis() - mqTryAt < mqWait) return;
  if (tls && tlsWait()) return;
  mqTryAt = millis();
  mqHost = h;
  mqPort = port;
  if (tls) {
    tlsSetup(mqTls, h);  // wie beim Bericht
    mq.setClient(mqTls);
  } else {
    mq.setClient(mqPlain);
  }
  mq.setServer(mqHost.c_str(), mqPort);
  mq.setBufferSize(haOn() ? 2048 : 512);  // Discovery und alle Messwerte in einer Nachricht
  mq.setKeepAlive(30);
  mq.setSocketTimeout(4);
  mq.setCallback(mqMessage);
  String base = mqBase();
  String will = base + "/status";
  if (!mq.connect(nodeId.c_str(), key ? token.c_str() : nullptr, key ? secret.c_str() : nullptr, will.c_str(), 1, true, "offline")) {
    mqErr = mq.state();
    mqDiagFail(mqD, mqErr);
    // 5 s, 10 s, … – mit Ausgängen höchstens 1 Min. (Befehle sollen schnell wieder ankommen), sonst 5 Min.
    uint32_t cap = act::n > 0 ? 60000 : 300000;
    mqWait = mqWait < cap ? mqWait * 2 : cap;
#if defined(ARDUINO_ARCH_ESP32)
    // 1.19.2: mit TLS-Fehler und Speicher – „Fehler -2“ allein sagte nicht, ob Netz, Zertifikat oder RAM
    {
      char tb[96] = {0};
      if (tls) mqTls.lastError(tb, sizeof tb);
      mdcfg::out.printf("MQTT %s:%d: Fehler %d%s%s (frei %u KB, groesster Block %u KB)\n", mqHost.c_str(), mqPort, mqErr, tb[0] ? " – " : "", tb,
                        (unsigned)(ESP.getFreeHeap() / 1024), (unsigned)(ESP.getMaxAllocHeap() / 1024));
    }
#else
    mdcfg::out.printf("MQTT %s:%d: Fehler %d\n", mqHost.c_str(), mqPort, mqErr);
#endif
    return;
  }
  mqErr = 0;
  mqWait = 5000;
  mq.publish(will.c_str(), "online", true);
  mq.subscribe((base + "/+/set").c_str(), 1);
  if (haOn()) {
    mq.subscribe((base + "/+/ha").c_str(), 1);
    haAnnounce(true);
    haAt = 0;
    haNow = true;
  }
  mqPublishStates();
  mdcfg::out.printf("MQTT verbunden: %s:%d\n", mqHost.c_str(), mqPort);
}

static void actFlush(bool http = true);
static bool loraActDue = false;  // LoRa-Sender: Aktor-Zustand bald funken (Bestätigung/Änderung, 1.18.29)
// Warum gerade kein MQTT? (1.18.7) – Klartext in Weboberfläche und machsdir.io statt nur „HTTP alle 10 s“
static const char* mqWhy() {
  if (!MD_MQTT) return "nolib";                 // ohne Bibliothek PubSubClient gebaut
  if (mq.connected()) return "";
  if (cMqtt == "off") return "off";             // Feld MQTT-Broker = off
  if (act::n == 0 && !haOn()) return "noact";   // keine Ausgänge
  if (!netUp()) return "nonet";
  String h, t, s2;
  int p = 0;
  bool tl = true;
  if (mqZbNoMem()) return "zbmem";             // Zigbee-Empfänger ohne PSRAM: zu wenig Speicher für MQTT
  if (!mqTarget(h, p, tl)) return "nohost";     // machsdir.io hat (noch) keinen Broker mitgeteilt
  if (!keyParts(t, s2) && !mqOwn()) return "nokey";
  if (mqErr) return "err";
  return "wait";                                // Verbindung wird gerade aufgebaut
}

#if MQ_TASK
static void mqTaskFn(void*) {
  for (;;) {
    gTake();
    if (netUp()) {
      mqttLoop();
      act::loop(millis());  // Impulse pünktlich beenden, auch wenn die Hauptschleife gerade sendet
      actFlush(false);      // neuen Zustand gleich an den Broker
    }
    gGive();
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}
static void mqTaskStart() {
  gLock = xSemaphoreCreateMutex();
  // gleicher Kern wie die Hauptschleife, höhere Priorität: läuft, sobald die Schleife wartet; TLS braucht Stapel
  xTaskCreatePinnedToCore(mqTaskFn, "mqtt", 12288, nullptr, 2, nullptr, ARDUINO_RUNNING_CORE);
}
#endif

// Ohne MQTT von machsdir.io: alle 10 s neue Befehle abholen (GET …/in/<token>/act?node=…).
// Auch mit EIGENEM Broker (Einstellung „mqtt“ = host:port): machsdir.io kann dort nichts hineinschicken – sonst kämen
// Befehle aus machsdir.io (Regeln, Dashboard) erst mit dem nächsten Bericht an.
static int actGet(const String& node, String& resp);
static void actPoll() {
  // Mit dem Broker von machsdir.io trotzdem jede Minute nachfragen: erreicht machsdir.io den Broker gerade nicht,
  // schickt es Befehle nur per HTTP – das Gerät bekäme sie sonst erst mit dem nächsten Bericht.
  bool live = (mq.connected() && !mqOwn()) || mq2Up();
  uint32_t every = live ? 60000 : 10000;
  // Gerade abgebrochen bzw. Anmeldung fehlgeschlagen: eine Minute lang alle 2 s nachfragen, bis MQTT wieder steht
  if (!live && actFastUntil && (int32_t)(millis() - actFastUntil) < 0) every = 2000;
  if (!act::n || !netUp() || millis() - actPollAt < every || tlsWait()) return;
  actPollAt = millis();
  String resp;
  if (actGet(nodeId, resp) == 200) {
    actResponse(resp);
    act::contact(millis());
  }
}
// Sollwerte eines Geräts abholen (eigene oder – als LoRa-Empfänger – die eines Senders, 1.18.29)
static int actGet(const String& node, String& resp) {
  String token, secret;
  if (!keyParts(token, secret)) return -1;
  String url = cServer;
  if (!url.endsWith("/")) url += "/";
  url += token + "/act?node=" + node;
  HTTPClient http;
  WiFiClientSecure tls;
  WiFiClient plain;
  if (url.startsWith("https")) {
    tlsSetup(tls, urlHost(url));
    http.begin(tls, url);
  } else {
    http.begin(plain, url);
  }
  http.addHeader("X-Machsdir-Secret", secret.c_str());
  http.setTimeout(6000);
  int code;
  {
    Unlocked u;
    code = http.GET();
    resp = http.getString();
  }
  http.end();
  return code;
}

static int report();
// Zustand geändert: per MQTT melden und/oder mit einem Bericht (höchstens alle 2 s)
// Zusätzlich per HTTP (Bericht), wenn machsdir.io den Broker nicht mitliest: ohne MQTT, mit eigenem Broker, oder wenn am Gerät
// geschaltet wurde (machsdir.io liest den eigenen Broker nur einmal pro Minute – so ist der Zustand nach ~2 s sichtbar).
static bool actHttpDue = false;
static void actFlush(bool http) {
  if (act::dirty) {
    act::dirty = false;
#if HELTEC
    if (lora::sending()) loraActDue = true;  // LoRa-Sender: neuen Zustand funken (1.18.29)
    if (lw::cMode == lw::ONLY) lw::wantData = true;  // nur LoRaWAN: mit der nächsten Nachricht melden (1.18.32)
#endif
    if (mq.connected()) mqPublishStates();
    if (!mq.connected() || mqOwn() || act::tell) actHttpDue = true;
    act::tell = false;
  }
  if (!http) return;  // MQTT-Aufgabe: nur melden, der HTTP-Bericht bleibt Sache der Hauptschleife
  if (actHttpDue && millis() - actRepAt > 2000 && netUp() && cKey.length()) {
    actHttpDue = false;
    actRepAt = millis();
    report();
  }
}

#if HELTEC
// LoRaWAN als Ersatzweg: WLAN seit 90 s weg (oder keins eingetragen) bzw. machsdir.io zweimal nicht erreicht
static bool lwFallbackNow() {
  if (lw::cMode != lw::FALLBACK || !lw::began) return false;
  bool conn = netUp();
  return (conn && netFails >= 2) || (!conn && (!anySaved() || (staLostAt && millis() - staLostAt > 90000)));
}
static bool manualSend = false;  // „Jetzt senden“: kein Mindestabstand, nur das Tagesbudget der Sendezeit zählt
static int lwReport() {
  readLive();
  lastPath = "lorawan";
  lastSend = millis();
  // Automatisch: gleichmäßig über den Tag verteilen (Mindestabstand aus der Sendezeit). Von Hand: nur das Tagesbudget.
  if (!manualSend && lw::lastUp && millis() - lw::lastUp < lw::minIntervalS() * 1000UL) {
    lastCode = -8; lastMsg = "lorawan: airtime";
    return lastCode;
  }
  int r = lw::sendData();
  lastCode = r == 0 ? 200 : r;
  lastMsg = r == 0 ? String("") : String("lorawan: ") + lw::lastErr;
  if (r == -8) lastMsg = "lorawan: airtime (" + String(lw::airUsed() / 1000) + " s / " + String(LW_AIRTIME_DAY / 1000) + " s in 24 h)";
  return lastCode;
}
#endif

static int report() {
#if HELTEC
  if (lw::cMode == lw::ONLY) return lwReport();
  if (lwFallbackNow()) return lwReport();
  // Sender, Repeater oder „Automatisch“ ohne Internet: über die Funkstrecke – nie über ein fehlendes WLAN
  if (lora::cMode != lora::OFF && lora::sending()) {
    readLive();
    if (!lora::ok) {
      lastPath = "lora"; lastCode = -5; lastMsg = String("lora: ") + lora::lastErr; lastSend = millis();
      return lastCode;
    }
    lora::sendData();  // setzt lastCode/lastMsg/lastSend über lora::onData
    return lastCode;
  }
#endif
  String token, secret;
  lastPath = "wifi";
  if (!keyParts(token, secret)) { lastCode = -1; lastMsg = "key"; lastSend = millis(); return -1; }
  if (!netUp()) {
    readLive();
    buf::push(millis(), liveJson.c_str());  // kein Weg: merken und später nachsenden
    lastCode = -2; lastMsg = "wifi"; lastSend = millis();
    return -2;
  }
  if (cServer.startsWith("https") && tlsWait()) {  // Uhrzeit fehlt noch: merken, gleich nachsenden
    readLive();
    buf::push(millis(), liveJson.c_str());
    lastCode = -2; lastMsg = "time"; lastSend = millis();
    return -2;
  }
  readLive();
  JsonDocument doc;
  baseDoc(doc);
  if (WiFi.status() == WL_CONNECTED) doc["rssi"] = WiFi.RSSI();
  doc["ip"] = netIP().toString();
  if (hwDue()) hwDoc(doc["hw"].to<JsonObject>(), false);
  if (MD_MQTT && (act::n > 0 || haOn())) {  // MQTT-Selbstdiagnose (1.18.6)
    JsonObject q = doc["mqd"].to<JsonObject>();
    q["own"] = mqOwn();
    q["why"] = mqWhy();
    mqDiagJson(q["m"].to<JsonObject>(), mqD);
#if MQ2
    if (mq2Want()) mqDiagJson(q["md"].to<JsonObject>(), mq2D);
#endif
  }
  if (cHs) {  // eigenes WLAN: Betriebsart, läuft es, wie viele Geräte hängen dran
    JsonObject h = doc["hs"].to<JsonObject>();
    h["m"] = cHs;
    h["on"] = apHs;
    h["cl"] = apHs ? WiFi.softAPgetStationNum() : 0;
  }
  if (viaNode.length()) doc["via"] = viaNode;
  // I²C-Bus beim ersten Bericht und danach alle 6 Stunden melden: machsdir.io zeigt unbekannte oder ungenutzte Sensoren
  static uint32_t i2cRepAt = 0;
  static bool i2cRepDone = false;
  if (sens::needI2c() && (!i2cRepDone || millis() - i2cRepAt > 21600000UL)) {
    i2cRepDone = true;
    i2cRepAt = millis();
    JsonObject ic = doc["i2c"].to<JsonObject>();
    sens::i2cScan(ic["a"].to<JsonArray>());
    sens::i2cMods(ic["m"].to<JsonArray>());
    if (sens::luxHint[0]) ic["h"] = (const char*)sens::luxHint;
  }
  String body;
  serializeJson(doc, body);
  String resp;
  int code = httpPost(body, lastMsg, &resp);
  if (code == 200) {
    actResponse(resp);
    act::contact(millis());
  }
  lastCode = code;
  if (code == 200) {
    netFails = 0;
  } else if (code <= 0 || code >= 500) {
    if (code <= 0) netFails++;  // keine Verbindung zu machsdir.io (Server-Fehler zählen nicht als Netzproblem)
    // Messung puffern und später nachsenden
    buf::push(millis(), liveJson.c_str());
    wakeDisplay();
    if (netOpen && code <= 0) {  // offenes Netz ohne Internet (Anmeldeseite?): eine Stunde meiden
      route::markBad(netSsid.c_str(), millis());
      WiFi.disconnect();
    }
  }
  if (code != 200) mdcfg::out.printf("Bericht: HTTP %d %s\n", code, lastMsg.c_str());
#if defined(ARDUINO_ARCH_ESP32)
  else mdcfg::out.printf("Bericht: OK (frei %u KB, Block %u KB, Tiefstwert %u KB)\n", (unsigned)(ESP.getFreeHeap() / 1024),
                         (unsigned)(ESP.getMaxAllocHeap() / 1024), (unsigned)(ESP.getMinFreeHeap() / 1024));
#else
  else mdcfg::out.println("Bericht: OK");
#endif
  lastSend = millis();
  return code;
}
// Gepufferte Messung mit Zeitstempel nachsenden (eine je Aufruf)
static void sendBuffered() {
  const buf::Entry* e = buf::oldest();
  if (!e || tlsWait()) return;
  uint32_t ts = buf::stamp(*e, millis(), (uint32_t)time(nullptr));
  if (!ts) {
    if (timeOkAt == 0 && staOkAt && millis() - staOkAt > 600000) while (buf::count) buf::pop();  // Uhr geht nicht: verwerfen
    return;
  }
  JsonDocument doc;
  doc["node"] = nodeId;
  doc["name"] = cName.length() ? cName : nodeId;
  doc["fw"] = FW;
  doc["board"] = boardName;
  doc["ts"] = ts;
  JsonDocument s;
  deserializeJson(s, e->json);
  doc["sensors"] = s.as<JsonObject>();
  String body, err;
  serializeJson(doc, body);
  int code = httpPost(body, err);
  if (code == 200 || (code >= 400 && code < 500 && code != 429)) buf::pop();
  else if (code <= 0) netFails++;
  bufAt = millis();
}
// Funk-Scanner-Bericht (Betriebsart „Funk-Scanner“ oder „beides“) an dieselbe Schnittstelle
static void scanReport() {
  if (tlsWait()) return;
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
  if (hwDue()) hwDoc(doc["hw"].to<JsonObject>(), false);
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
  apHs = false;
}

// ---- Eigenes WLAN: Insel-Hotspot oder Repeater ----
static String hsName() { return cHsSsid.length() ? cHsSsid : apSsid + "-net"; }
static bool hsOk() {  // Einstellung gültig und auf diesem Board möglich?
  if (cHs == 1) return cHsPass.length() >= 8;
  if (cHs == 2) return MD_NAPT && cHsPass.length() >= 12;
  return false;
}
static bool hsUp() {  // Verbindung nach draußen (für den Repeater)
  if (WiFi.status() == WL_CONNECTED) return true;
#if MD_ETH
  if (ethUp()) return true;
#endif
  return false;
}
// Repeater: Internet über NAPT weiterreichen, DNS des Routers per DHCP an die Geräte geben
static void hsNapt() {
#if MD_NAPT
  esp_netif_t* ap = esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");
  if (!ap) return;
  IPAddress d = WiFi.status() == WL_CONNECTED ? WiFi.dnsIP(0) : IPAddress(9, 9, 9, 9);
#if MD_ETH
  if (WiFi.status() != WL_CONNECTED && ethUp()) d = ETH.dnsIP(0);
#endif
  esp_netif_dns_info_t di = {};
  di.ip.type = ESP_IPADDR_TYPE_V4;
  di.ip.u_addr.ip4.addr = (uint32_t)d;
  esp_netif_dhcps_stop(ap);
  esp_netif_set_dns_info(ap, ESP_NETIF_DNS_MAIN, &di);
  uint8_t offer = 0x02;  // OFFER_DNS: DNS-Server per DHCP mitgeben
  esp_netif_dhcps_option(ap, ESP_NETIF_OP_SET, ESP_NETIF_DOMAIN_NAME_SERVER, &offer, sizeof offer);
  esp_netif_dhcps_start(ap);
  esp_err_t e = esp_netif_napt_enable(ap);
  mdcfg::out.printf("Repeater %s: %s\n", hsName().c_str(), e == ESP_OK ? "Internet wird weitergereicht" : "NAPT fehlgeschlagen");
#endif
}
// Eigenes WLAN braucht ~40 KB Arbeitsspeicher (Funk-Puffer, Weitergabe). Zu wenig frei (klassischer ESP32 mit
// Funk-Scanner/Bluetooth): nicht starten statt abzustürzen – die Weboberfläche zeigt den Grund.
static bool hsLowMem = false;
static uint32_t hsFreeKb() {
#if defined(ARDUINO_ARCH_ESP32)
  return ESP.getFreeHeap() / 1024;
#else
  return 999;
#endif
}
static void startHs() {
  if (hsFreeKb() < 60) {
    if (!hsLowMem) mdcfg::out.printf("Eigenes WLAN: zu wenig Arbeitsspeicher (%u KB frei) – nicht gestartet\n", (unsigned)hsFreeKb());
    hsLowMem = true;
    return;
  }
  hsLowMem = false;
  if (apOn) stopAp();
  WiFi.mode(WIFI_AP_STA);
  String n = hsName();
#if defined(ARDUINO_ARCH_ESP32)
  // Kanal des Routers (ESP kann nur einen) – bis 6 Geräte beim Repeater
  // Ohne PSRAM (klassischer ESP32, C3, C6) höchstens 3 Geräte am Repeater
  WiFi.softAP(n.c_str(), cHsPass.c_str(), WiFi.status() == WL_CONNECTED ? WiFi.channel() : 1, 0, cHs == 2 ? (ESP.getPsramSize() ? 6 : 3) : 4);
#else
  WiFi.softAP(n.c_str(), cHsPass.c_str());
#endif
  apOn = true;
  apHs = true;
  if (cHs == 1) {
    dns.start(53, "*", WiFi.softAPIP());  // Insel: Handy öffnet die Weboberfläche von selbst
    mdcfg::out.printf("Insel-Hotspot: WLAN %s, http://192.168.4.1\n", n.c_str());
  } else {
    hsNapt();  // Repeater: echtes DNS, keine Umleitung
  }
}
static void hsLoop() {
  if (hsRestart) {  // aus machsdir.io geändert: mit neuen Einstellungen neu aufmachen
    hsRestart = false;
    if (apHs) stopAp();
  }
  if (!hsOk()) {
    if (apHs) stopAp();
    return;
  }
  static uint32_t tryAt = 0;
  if (cHs == 1) {
    if (!apHs && (!tryAt || millis() - tryAt > 10000)) {
      tryAt = millis();
      startHs();
    }
    return;
  }
  // Repeater nur mit eigener Verbindung; ein offenes Einrichtungs-WLAN läuft erst aus (2 Min.)
  bool up = hsUp();
  if (up && !apOn && millis() - tryAt > 10000) {
    tryAt = millis();
    startHs();
  } else if (!up && apHs) {
    stopAp();
  }
}

// Hängt dieses Gerät an einem machsdir.io-Repeater? Dann dessen Namen merken (für machsdir.io: „über Repeater …“)
static void viaCheck() {
  viaNode = "";
  if (!(WiFi.gatewayIP() == IPAddress(192, 168, 4, 1))) return;
  WiFiClient c;
  HTTPClient h;
  h.setTimeout(2000);
  if (h.begin(c, "http://192.168.4.1/api/hsid") && h.GET() == 200) {
    JsonDocument d;
    if (!deserializeJson(d, h.getString())) {
      String n = d["node"] | "";
      if (n.startsWith("machsdir-") && n.length() <= 40) viaNode = n;
    }
  }
  h.end();
}
static bool lora_auto() {
#if HELTEC
  return lora::cMode == lora::AUTO;
#else
  return false;
#endif
}
static bool anySaved() { return cSsid.length() || cSsid2.length() || cSsid3.length(); }
// Nächstes WLAN probieren: gespeicherte der Reihe nach, dann (wenn erlaubt) das stärkste offene Netz

// WLAN-Suche (blockierend, ohne versteckte Netze). arduino-pico kennt nur scanNetworks(async).
#if defined(ARDUINO_ARCH_ESP32)
// Zugang zu den Statusbits der WLAN-Bibliothek (geschützt) – für eine Suche mit eigenen Einstellungen
struct MdScanBits : WiFiGenericClass {
  static void start() {
    clearStatusBits(WIFI_SCAN_DONE_BIT);
    setStatusBits(WIFI_SCANNING_BIT);
  }
  static void stop() { clearStatusBits(WIFI_SCANNING_BIT); }
};
#endif
static int wifiScan() {
#if defined(ARDUINO_ARCH_RP2040)
  return WiFi.scanNetworks();
#else
  // 1.19.0: Mit offenem Einrichtungs-WLAN springt die Suche sonst 2–4 s lang über alle Kanäle, ohne zum eigenen zurückzukehren
  // (die Bibliothek setzt home_chan_dwell_time = 0) – das Handy verlor das Einrichtungs-WLAN („Netz suchen“ trennte).
  // Deshalb hier selbst: höchstens 120 ms je Kanal, dazwischen 60 ms zurück auf dem Kanal des Einrichtungs-WLANs.
  if (WiFi.getMode() & WIFI_MODE_AP) {
    WiFi.enableSTA(true);
    WiFi.scanDelete();
    wifi_scan_config_t c = {};
    c.scan_type = WIFI_SCAN_TYPE_ACTIVE;
    c.scan_time.active.min = 0;
    c.scan_time.active.max = 120;
    c.home_chan_dwell_time = 60;
    MdScanBits::start();
    if (esp_wifi_scan_start(&c, false) == ESP_OK && WiFiGenericClass::waitStatusBits(WIFI_SCAN_DONE_BIT, 15000)) return WiFi.scanComplete();
    MdScanBits::stop();
    return 0;
  }
  return WiFi.scanNetworks(false, false);
#endif
}

// 1.18.35: Schnell wieder ins WLAN nach dem Aufwachen (Akkubetrieb): Kanal und Zugangspunkt der letzten Verbindung
// im RTC-Speicher merken und damit direkt verbinden – ohne die Suche über alle Kanäle (spart pro Runde 1–3 s Funk).
// Klappt das nicht (Router umgezogen, anderer Kanal), geht der nächste Versuch wieder den normalen Weg.
#if defined(ARDUINO_ARCH_ESP32)
RTC_DATA_ATTR static uint8_t rtcBssid[6];
RTC_DATA_ATTR static int8_t rtcCh = 0, rtcNet = -1;
static bool fastTried = false;
#endif
static void connectSta() {
  bool have[route::SAVED] = {cSsid.length() > 0, cSsid2.length() > 0, cSsid3.length() > 0};
  int nxt = route::next(have, cWopen, netIdx);
  wifiTryAt = millis();
  wifiFail = false;
  if (nxt < 0) return;
  netIdx = nxt;
  netOpen = false;
  if (nxt == route::OPEN) {
    int n = wifiScan();  // blockiert 2–3 s
    static String names[20];
    const char* ss[20];
    int rs[20];
    bool op[20];
    int m = n < 0 ? 0 : (n > 20 ? 20 : n);
    for (int i = 0; i < m; i++) {
      names[i] = WiFi.SSID(i);
      ss[i] = names[i].c_str();
      rs[i] = WiFi.RSSI(i);
      op[i] = WiFi.encryptionType(i) == MD_OPEN;
    }
    int b = route::pickOpen(m, ss, rs, op, millis());
    WiFi.scanDelete();
    if (b < 0) return;  // kein brauchbares offenes Netz – beim nächsten Mal wieder die eigenen
    netSsid = names[b];
    netOpen = true;
    netOpenAt = millis();
    mdcfg::out.printf("Offenes WLAN: %s (%d dBm)\n", netSsid.c_str(), rs[b]);
    bandApply();
    WiFi.begin(netSsid.c_str());
    return;
  }
  netSsid = nxt == 0 ? cSsid : nxt == 1 ? cSsid2 : cSsid3;
  const String& pw = nxt == 0 ? cPass : nxt == 1 ? cPass2 : cPass3;
  bandApply();
#if defined(ARDUINO_ARCH_ESP32)
  if (!fastTried && pwrTimerWake() && rtcCh > 0 && rtcNet == nxt) {
    fastTried = true;
    WiFi.begin(netSsid.c_str(), pw.c_str(), rtcCh, rtcBssid);
    return;
  }
  if (fastTried) rtcCh = 0;  // schneller Weg hat nicht geklappt: beim nächsten Aufwachen normal suchen
  // 1.19.2: Alle Kanäle absuchen und den stärksten Zugangspunkt nehmen. Vorgabe der Bibliothek ist „schnell“ = der erste
  // gefundene – bei mehreren Zugangspunkten (Mesh, Repeater) landete das Gerät am schwachen (Nesso: -73 statt -33 dBm).
  WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
  WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);
#endif
  WiFi.begin(netSsid.c_str(), pw.c_str());
}

#if MD_ETH
// Ethernet (Olimex ESP32-POE-ISO): mit Adresse wie ein verbundenes WLAN behandeln – Uhrzeit, Name im Netz, Einrichtungs-WLAN aus
static bool ethLoop() {
  if (!ethUp()) {
    if (ethOkAt) mdcfg::out.println("LAN getrennt");
    ethOkAt = 0;
    return false;
  }
  if (!ethOkAt) {
    ethOkAt = millis();
    mdcfg::out.printf("LAN verbunden: http://%s (oder http://%s.local)\n", ETH.localIP().toString().c_str(), host.c_str());
    configTime(0, 0, "pool.ntp.org", "time.google.com");
    if (mdnsOn) MDNS.end();
    mdnsOn = MDNS.begin(host.c_str());
    if (mdnsOn) MDNS.addService("http", "tcp", 80);
  }
  if (apOn && !apHs && millis() - ethOkAt > 120000 && WiFi.softAPgetStationNum() == 0) stopAp();
  return true;
}
#endif

static bool apQuiet();
static bool lwWifiOff();
static volatile bool wifiDiagScan = false;  // 1.19.2: einmal ausgeben, welche Netze das Gerät sieht (bei „NO_AP_FOUND“)
static void wifiDiag() {
  static bool done = false;
  if (done || !wifiDiagScan) return;
  done = true;
  WiFi.disconnect();
  delay(200);
  int n = WiFi.scanNetworks(false, true);
  mdcfg::out.printf("WLAN-Suche: %d Netze, gesucht \"%s\"\n", n, cSsid.c_str());
  for (int i = 0; i < n && i < 15; i++)
    mdcfg::out.printf("  %-32s Kanal %2ld  %4ld dBm%s\n", WiFi.SSID(i).c_str(), (long)WiFi.channel(i), (long)WiFi.RSSI(i), WiFi.SSID(i) == cSsid ? "  <- gesucht" : "");
  WiFi.scanDelete();
  wifi_country_t c;
  if (esp_wifi_get_country(&c) == ESP_OK) mdcfg::out.printf("WLAN-Land: %.2s, Kanaele %d-%d\n", c.cc, c.schan, c.schan + c.nchan - 1);
  connectSta();
}
static void wifiLoop() {
  wifiDiag();
#if HELTEC
  // 1.18.34: „Nur LoRaWAN“ – WLAN nur zur Einrichtung. Vorher blieb das Gerät dauerhaft im Heim-WLAN, holte die
  // Uhrzeit (NTP) und fragte ohne Geräteschlüssel ständig bei machsdir.io nach der Kopplung.
  static bool lwOff = false;
  if (lwWifiOff()) {
    if (!lwOff) {
      lwOff = true;
      mdcfg::out.println("Nur LoRaWAN: WLAN aus (Taste druecken oeffnet es 10 Min. zur Einrichtung)");
      if (mdnsOn) MDNS.end();
      mdnsOn = false;
      if (apOn) stopAp();
      WiFi.disconnect(true);
      WiFi.mode(WIFI_OFF);
      staOkAt = 0;
      staLostAt = 0;
      viaNode = "";
    }
    return;
  }
  if (lwOff) {
    lwOff = false;
    mdcfg::out.println("Nur LoRaWAN: WLAN zur Einrichtung an");
    wifiTryAt = 0;
  }
#endif
#if MD_ETH
  // Kabel steckt und kein WLAN eingetragen: nichts weiter zu tun
  if (ethLoop() && !anySaved() && !cWopen) return;
#endif
  bool ok = WiFi.status() == WL_CONNECTED;
  if (!ok) viaNode = "";
  if (ok) {
    if (!staOkAt) {
      staOkAt = millis();
#if defined(ARDUINO_ARCH_ESP32)
      if (!netOpen && WiFi.channel() > 0) {  // für das schnelle Wiederverbinden nach dem Tiefschlaf
        rtcCh = (int8_t)WiFi.channel();
        memcpy(rtcBssid, WiFi.BSSID(), 6);
        rtcNet = (int8_t)netIdx;
      }
#endif
      mdcfg::out.printf("WLAN verbunden (%s%s): http://%s (oder http://%s.local)\n", netSsid.c_str(), netOpen ? ", offen" : "", WiFi.localIP().toString().c_str(), host.c_str());
      // Uhrzeit für nachgesendete Messungen
#if defined(ARDUINO_ARCH_RP2040)
      NTP.begin("pool.ntp.org", "time.google.com");
#else
      configTime(0, 0, "pool.ntp.org", "time.google.com");
#endif
      // Name im Heimnetz nach jeder (Neu-)Verbindung frisch anmelden – sonst ist „….local“ nach einem WLAN-Aussetzer weg
      if (mdnsOn) MDNS.end();
      mdnsOn = MDNS.begin(host.c_str());
      if (mdnsOn) MDNS.addService("http", "tcp", 80);
      viaCheck();
#if defined(ARDUINO_ARCH_ESP32)
      // Erst MIT Verbindung das Stromsparen abschalten (die Weboberfläche antwortet dann zuverlässig im Heimnetz).
      // Neben Bluetooth (Funk-Scanner) muss Modem-Sleep an bleiben.
      // Ab 1.18.10 stellt powerTick() das ein: mit Ausgängen ohne Schlafpausen (Schaltbefehle sofort), sonst Modem-Sleep
      pwrSleep = -1;
#endif
    }
    staLostAt = 0;
    // Verbunden, aber machsdir.io nicht erreichbar: nächstes WLAN probieren; offenes Netz nach 15 Min. verlassen,
    // damit das Gerät zurück in ein eigenes WLAN findet
    if (netFails >= 3 || (netOpen && anySaved() && millis() - netOpenAt > 900000)) {
      netFails = 0;
      WiFi.disconnect();
      connectSta();
      return;
    }
    // Einrichtungs-WLAN 2 Minuten nach erfolgreicher Verbindung abschalten (wenn niemand mehr dran hängt)
    if (apOn && !apHs && millis() - staOkAt > 120000 && WiFi.softAPgetStationNum() == 0) stopAp();
  } else {
    staOkAt = 0;
    if (!staLostAt) staLostAt = millis();
    if (wifiTryAt && millis() - wifiTryAt > 25000) wifiFail = true;
    // Mit LAN-Anschluss: Einrichtungs-WLAN erst, wenn nach 30 s weder Kabel noch WLAN da ist
    // 1.18.32: Auf Akku oder mit Funk als Weg ins Internet das Einrichtungs-WLAN nicht dauerhaft offen halten – es
    // brauchte ständig rund 100 mA (Nesso, Heltec als LoRa-Sender ohne WLAN in Reichweite). Taste drücken öffnet es wieder.
    bool quiet = apQuiet();
    if (quiet) {
      if (apOn && !apHs && WiFi.softAPgetStationNum() == 0) stopAp();
    } else if (!(MD_ETH && (ethUp() || millis() < 30000)) && (!anySaved() || millis() - staLostAt > 60000)) startAp();
    // dazu seltener nach dem WLAN suchen: nach 5 Min. ohne Verbindung nur noch alle 5 Min. statt alle 20 s
    uint32_t tryMs = quiet && millis() - staLostAt > 300000UL ? 300000UL : route::TRY_MS;
    if ((anySaved() || cWopen) && millis() - wifiTryAt > tryMs) connectSta();  // nächstes WLAN versuchen
  }
}

// ---------------- Weboberfläche ----------------
static uint32_t webAt = 0;  // letzte Anfrage an die Weboberfläche (LoRaWAN-Tiefschlaf wartet, solange jemand einrichtet)
// Weboberfläche nur zeitweise (1.18.14): 10 Min. nach dem Start oder einem Tastendruck, solange sie benutzt wird
// auch länger; im Einrichtungsmodus (eigenes WLAN „machsdir-…“) immer. Danach ist Port 80 zu – das Gerät meldet
// nur noch an machsdir.io. Wieder an: Taste drücken, Gerät neu starten oder in machsdir.io umstellen.
static uint32_t webWakeAt = 0;
// 1.18.32: Strom sparen ohne WLAN – eingerichtetes Gerät auf Akku (Akkubetrieb gewählt, Ladestandsanzeige meldet Entladen)
// oder mit Funk als Weg ins Internet: Einrichtungs-WLAN nur 10 Min. nach dem Start oder einem Tastendruck
static bool apQuiet() {
#if MD_ZB
  if (zb::ok) return true;  // Zugangspunkt und Zigbee gehen nicht zusammen (siehe zbTick)
#endif
#if HELTEC
  bool radio = lw::cMode == lw::ONLY || lora::cMode == lora::SENDER || lora::cMode == lora::REPEATER;
#else
  bool radio = false;
#endif
#if MD_ZB == 1
  radio = radio || zb::cMode;  // Zigbee-Sender braucht kein WLAN: Einrichtungs-WLAN nach 10 Min. zu
#endif
  bool battery = cPwr >= 2 || radio || (batMv && batMa < -5);
  bool configured = cKey.length() > 0 || radio;
  return battery && configured && millis() > 600000UL && millis() - webWakeAt > 600000UL;
}
// 1.18.34: „Nur LoRaWAN“ braucht kein WLAN – nur in den ersten 10 Min. nach dem Start, 10 Min. nach einem Tastendruck,
// solange die Weboberfläche benutzt wird oder jemand im Einrichtungs-WLAN hängt. Eigenes WLAN (Hotspot) bleibt an.
static bool lwWifiOff() {
#if HELTEC
  if (lw::cMode != lw::ONLY || cHs != 0) return false;
  if (millis() < 600000UL || millis() - webWakeAt < 600000UL || (webAt && millis() - webAt < 120000UL)) return false;
  if (apOn && WiFi.softAPgetStationNum() > 0) return false;
  return true;
#else
  return false;
#endif
}
static bool webOn = true;
static void webTick() {
  bool want = cWeb == 0 || apOn || millis() - webWakeAt < 600000UL || (webAt && millis() - webAt < 120000UL);
  if (want == webOn) return;
  webOn = want;
  if (want) web.begin(); else web.stop();
  mdcfg::out.printf("Weboberflaeche %s\n", want ? "an" : "aus (Taste druecken zum Einschalten)");
}
static bool auth() {
  webAt = millis();
  if (cUiPass.length() == 0) return true;
  if (web.authenticate("admin", cUiPass.c_str())) return true;
  web.requestAuthentication(BASIC_AUTH, "machsdir.io Sensor");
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
#if defined(ARDUINO_ARCH_ESP32)
  d["heap"] = (uint32_t)ESP.getFreeHeap();          // freier Speicher – hilft bei der Fehlersuche
  d["heap_max"] = (uint32_t)ESP.getMaxAllocHeap();  // größter zusammenhängender Block
  d["tls_mem"] = tlsMemN;  // so oft TLS am Speicher gescheitert (1.18.23)
  d["bt_freed"] = ble::memFreed;  // Bluetooth-Speicher freigegeben (1.18.23)
#endif
  d["bat_mv"] = batMv;
  if (batPct >= 0) d["bat_pct"] = batPct;
  if (batMa) d["bat_ma"] = batMa;
#if defined(MD_NESSO)
  d["bat_chg"] = board::chargeOk;  // Ladegerät gefunden (Laden eingeschaltet)
#endif
  hwDoc(d["hw"].to<JsonObject>(), true);
#if defined(ARDUINO_ARCH_ESP32)
  d["hw"]["bt_free"] = ble::memFreed;  // Bluetooth-Speicher freigegeben (1.18.24)
#endif
  d["wifi_fail"] = wifiFail;
  if (fwNew.length()) { d["fw_new"]["v"] = fwNew; d["fw_new"]["url"] = fwNewUrl; }
#if HELTEC
  if (lw::cMode) lw::state(d["lorawan"].to<JsonObject>());
  d["lorawan_ok"] = true;  // Board kann LoRaWAN
#endif
  d["i2c_scan"] = true;
#if defined(ARDUINO_ARCH_ESP32)
  d["pwr_ok"] = true;          // Stromsparen einstellbar (1.18.10)
  d["pwr_deep"] = deepOk();    // Tiefschlaf gerade möglich?
  d["pwr_ble"] = (bool)BLE_SLEEP;
  d["pwr_zb"] = (bool)ZB_SLEEP;  // Akkubetrieb „nur Zigbee“ möglich (1.19.0)
  d["zb_role"] = MD_ZB;
  d["band5"] = (bool)MD_BAND5;  // WLAN-Band wählbar (1.18.22)  // Akkubetrieb „nur Bluetooth“ möglich (1.18.21)
  d["pwr_chip"] = (bool)MD_DEEP;
  d["reset"] = resetName();  // Grund des letzten Neustarts
#if defined(MD_NESSO)
  d["chg_fix"] = board::chargeFix;
#endif
#if HELTEC
  d["pwr_lw"] = lw::cMode == lw::ONLY;  // „Nur LoRaWAN“: Akkubetrieb = LoRaWAN-Tiefschlaf
  d["pwr_lora"] = lw::cMode == 0 && lora::cMode == lora::SENDER;  // 1.18.36: Sender der Funkstrecke schläft im Akkubetrieb
#endif  // kann dieser Chip/Build überhaupt Tiefschlaf (klassischer ESP32: nein)
  d["pwr_save"] = pwrSave();
  d["pwr_wake"] = deepWakeChoice();  // Melder-Pin, der im Tiefschlaf weckt (-1 = keiner)
  d["pwr_event"] = sens::m.con || sens::m.leak || sens::m.pir;
#endif
  if (!cWiz) {  // Einrichtungs-Assistent anzeigen, mit Passwort-Vorschlag
    if (!wizPass.length()) wizPass = genPass();
    d["wiz"]["pass"] = wizPass;
  } else if (cApPass.length() < 8) {
    if (!wizPass.length()) wizPass = genPass();
    d["ap_suggest"] = wizPass;  // offenes Geräte-WLAN: Vorschlag zum Absichern
  }
  ble::state(d["ble"].to<JsonObject>(), millis(), true);
  JsonObject hs = d["hs"].to<JsonObject>();
  hs["island"] = true;
  hs["rep"] = (bool)MD_NAPT;
  hs["on"] = apHs;
  hs["clients"] = apHs ? WiFi.softAPgetStationNum() : 0;
  hs["ssid"] = hsName();
  hs["via"] = viaNode;
  hs["lowmem"] = hsLowMem;
  hs["free_kb"] = hsFreeKb();
  JsonObject ap = d["ap"].to<JsonObject>();
  ap["on"] = apOn && !apHs;
  ap["ssid"] = apSsid;
  ap["clients"] = apOn ? WiFi.softAPgetStationNum() : 0;
  ap["locked"] = cApPass.length() >= 8;
  JsonObject sta = d["sta"].to<JsonObject>();
  bool ok = WiFi.status() == WL_CONNECTED;
  sta["ok"] = ok;
  sta["ssid"] = cSsid;
  sta["ip"] = ok ? WiFi.localIP().toString() : String("");
  sta["rssi"] = ok ? WiFi.RSSI() : 0;
  if (ok) sta["ch"] = WiFi.channel();  // Kanal > 14 = 5 GHz
  JsonObject r = d["report"].to<JsonObject>();
  r["code"] = lastCode;
  r["msg"] = lastMsg;
  r["via"] = lastPath;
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
  c["pwr"] = cPwr;
  c["web"] = cWeb;
  if (MD_BAND5) c["wband"] = cWband;
#if NESSO
  c["imu"] = sens::cImu;  // eingebauter Lagesensor (1.18.21)
  c["imuang"] = sens::cImuAng;
  if (sens::cImuZp != 9999) { c["imuzp"] = sens::cImuZp; c["imuzr"] = sens::cImuZr; }
#endif
  c["key_set"] = cKey.length() > 0;
  if (claim::on()) {
    JsonObject cl = d["claim"].to<JsonObject>();
    cl["code"] = claim::code;
    uint32_t gone = (millis() - claim::at) / 1000;
    cl["left"] = claim::code.length() && claim::left > gone ? claim::left - gone : 0;
  }
  c["pass_set"] = cPass.length() > 0;
  c["uipass_set"] = cUiPass.length() > 0;
  c["appass_set"] = cApPass.length() >= 8;
  c["ssid2"] = cSsid2;
  c["ssid3"] = cSsid3;
  c["pass2_set"] = cPass2.length() > 0;
  c["pass3_set"] = cPass3.length() > 0;
  c["wopen"] = cWopen;
  c["tlsoff"] = cTlsOff;
  c["hs"] = cHs;
  c["hsssid"] = cHsSsid;
  c["hspass_set"] = cHsPass.length() > 0;
  c["bth"] = ble::cBth;
  c["bleimp"] = ble::cImprov;
  c["ca_set"] = cCa.length() > 0;
  c["mquser"] = cMqUser;
  c["mqpass_set"] = cMqPass.length() > 0;
  c["ha"] = ha::cOn;
  c["hapre"] = ha::cPre;
  d["tls_err"] = tlsErr;
  c["dmode"] = cDmode;
  c["dsec"] = cDsec;
  c["cfg_seq"] = cCfgSeq;
  d["oled"] = (bool)HELTEC;
  JsonObject nt = d["net"].to<JsonObject>();
  nt["open"] = netOpen;
  nt["ssid"] = netSsid;
  nt["buf"] = buf::count;
  nt["dropped"] = buf::dropped;
  nt["fails"] = netFails;
  nt["time"] = time(nullptr) > 1700000000;
#if HELTEC
  nt["lora"] = lora::sending() && lora::cMode == lora::AUTO;
#else
  nt["lora"] = false;
#endif
  sens::toJson(c["mods"].to<JsonObject>());
  scan::state(d["scan"].to<JsonObject>());
  JsonObject ao = d["act"].to<JsonObject>();
  ao["spec"] = cActs;
  ao["mqtt_cfg"] = cMqtt;
  ao["mqtt"] = mq.connected();
  ao["mqtt_md"] = mq2Up();  // zusätzlich mit dem Broker von machsdir.io verbunden (eigener Broker + Befehle aus machsdir.io)
  String mh;
  int mp = 0;
  bool mt = true;
  if (mqTarget(mh, mp, mt)) ao["mqtt_host"] = mh + ":" + mp;
  ao["mqtt_err"] = mqErr;
  ao["mqtt_why"] = mqWhy();
  mqDiagJson(ao["mqd"].to<JsonObject>(), mqD);
#if MQ2
  if (mq2Want()) mqDiagJson(ao["mqd2"].to<JsonObject>(), mq2D);
#endif
  JsonObject hao = d["ha"].to<JsonObject>();  // Home Assistant (1.18)
  hao["avail"] = (bool)MD_MQTT;
  hao["own"] = mqOwn();
  hao["live"] = haOn() && mq.connected();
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
    x["fs"] = a.fs;
    x["tripped"] = a.tripped;
  }
  pinLists(d.as<JsonObject>());
#if HELTEC
  lora::state(d["lora"].to<JsonObject>());
#endif
#if MD_ZB
  zb::state(d["zigbee"].to<JsonObject>());
#endif
  sendJson(d);
}

static void restartSoon() {
  web.client().flush();
  delay(400);
  md_restart();
}

// ---------- Einrichtungs-Assistent (1.11) ----------
// Beim ersten Aufruf der Weboberfläche: Geräte-WLAN-Passwort (Vorschlag), WLAN, machsdir.io, Module/Funk.
// Das Passwort wird am Ende automatisch gesetzt – auch bei „Überspringen“ (dann der Vorschlag).
static String genPass() {
  const char* A = "abcdefghjkmnpqrstuvwxyz23456789";  // ohne l, i, o, 0, 1 (verwechselbar)
  String s;
  for (int i = 0; i < 12; i++) {
    if (i == 4 || i == 8) s += '-';
    s += A[claim::rnd() % 31];
  }
  return s;
}
static void hWizard() {
  JsonDocument d;
  if (!jsonPost(d)) return;
  String p = d["appass"] | "";
  p.trim();
  if (!p.length()) p = wizPass.length() ? wizPass : genPass();
  if (p.length() < 8 || p.length() > 63) {
    web.send(200, "application/json", "{\"ok\":false,\"error\":\"appass\"}");
    return;
  }
  store("appass", p);
  cApPass = p;
  cWiz = 1;
  storeInt("wiz", 1);
#if HELTEC
  // Funk aus dem Assistenten: Rolle und Region (die Weboberfläche verlangt die Bestätigung des Funkrechts)
  if (!d["lmode"].isNull()) storeInt("lmode", constrain((int)(d["lmode"] | 0), 0, 4));
  if (!d["lregion"].isNull()) {
    String rg = d["lregion"] | "";
    bool known = rg.length() == 0;
    for (const auto& r : p2p::REGIONS) if (rg == r.id) known = true;
    if (known) store("lregion", rg);
  }
#endif
  JsonDocument o;
  o["ok"] = true;
  o["appass"] = p;
  String out;
  serializeJson(o, out);
  web.send(200, "application/json", out);
  wizPass = "";
}
// Fehlersuche „Sensor wird nicht erkannt“: alle Adressen am I²C-Bus
static void hI2c() {
  JsonDocument d;
  JsonArray a = d["found"].to<JsonArray>();
  int n = sens::i2cScan(a, web.arg("force") == "1");
  d["ok"] = n >= 0;
  if (sens::luxHint[0]) d["hint"] = (const char*)sens::luxHint;
  d["sda"] = sens::m.sda;
  d["scl"] = sens::m.scl;
  String out;
  serializeJson(d, out);
  web.send(200, "application/json", out);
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
  if (!d["mquser"].isNull()) store("mquser", d["mquser"].as<String>().substring(0, 64));
  if (!d["mqpass"].isNull()) {
    String p = d["mqpass"].as<String>();
    store("mqpass", p == "-" ? String("") : p.substring(0, 64));
  }
  if (!d["hapre"].isNull()) {
    String v = ha::id(d["hapre"].as<String>());
    store("hapre", v.length() ? v : String("homeassistant"));
  }
  if (!d["ha"].isNull()) {
    bool on = d["ha"].as<bool>();
    if (!on && ha::cOn && mq.connected()) {  // ausgeschaltet: Geräte in Home Assistant wieder abmelden
      ha::sigSens = "";
      ha::sigAct = "";
      haAnnounce(true);  // Themen merken …
      ha::clear(haPub);  // … und leer überschreiben
    }
    storeBool("ha", on);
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
  for (const char* k : {"ssid2", "ssid3"})
    if (!d[k].isNull()) store(k, d[k].as<String>().substring(0, 32));
  for (const char* k : {"pass2", "pass3"})
    if (!d[k].isNull()) {
      String p = d[k].as<String>();
      store(k, p == "-" ? String("") : p.substring(0, 64));
    }
  if (!d["wopen"].isNull()) storeBool("wopen", d["wopen"].as<bool>());
  if (!d["tlsoff"].isNull()) storeBool("tlsoff", d["tlsoff"].as<bool>());
  if (d["bth"].is<int>() && d["bth"].as<int>() >= 0 && d["bth"].as<int>() <= 2) storeInt("bth", d["bth"].as<int>());
  if (!d["bleimp"].isNull()) storeBool("bleimp", d["bleimp"].as<bool>());
  if (d["bthnew"] | false) store("bthkey", ble::newKey());  // neuer BTHome-Schlüssel (Home Assistant neu einrichten)
  if (!d["hs"].isNull() || !d["hsssid"].isNull() || !d["hspass"].isNull()) {
    int m = d["hs"] | cHs;
    String ss = d["hsssid"].isNull() ? cHsSsid : d["hsssid"].as<String>();
    ss.trim();
    String pw = d["hspass"].isNull() ? String("") : d["hspass"].as<String>();
    if (!pw.length()) pw = cHsPass;
    if (m < 0 || m > 2 || (m == 2 && !MD_NAPT) || ss.length() > 32 || pw.length() > 63 || (m && pw.length() < (m == 2 ? 12u : 8u))) {
      web.send(200, "application/json", "{\"ok\":false,\"error\":\"hs\"}");
      return;
    }
    storeInt("hs", m);
    store("hsssid", ss);
    store("hspass", pw);
  }
  if (!d["ca"].isNull()) {
    String c = d["ca"].as<String>();
    c.trim();
    if (c == "-") c = "";  // eigenes Zertifikat entfernen
    else if (!c.length() || !c.startsWith("-----BEGIN CERTIFICATE-----") || c.indexOf("-----END CERTIFICATE-----") < 0 || c.length() > 2500) {
      web.send(200, "application/json", "{\"ok\":false,\"error\":\"ca\"}");
      return;
    }
    store("ca", c.length() ? c + "\n" : c);
  }
  if (!d["dmode"].isNull()) storeInt("dmode", constrain(d["dmode"].as<int>(), 0, 2));
  if (!d["pwr"].isNull()) storeInt("pwr", constrain(d["pwr"].as<int>(), 0, PWR_MAX));
#if MD_ZB
  if (!d["zbmode"].isNull()) storeInt("zbmode", constrain(d["zbmode"].as<int>(), 0, 1));
#endif
  if (!d["web"].isNull()) storeInt("web", constrain(d["web"].as<int>(), 0, 1));
  if (!d["wband"].isNull()) storeInt("wband", constrain(d["wband"].as<int>(), 0, 2));
#if NESSO
  if (!d["imu"].isNull()) storeInt("imu", constrain(d["imu"].as<int>(), 0, 2));
  if (!d["imuang"].isNull()) storeInt("imuang", constrain(d["imuang"].as<int>(), 5, 90));
  if (!d["imuzp"].isNull() && !d["imuzr"].isNull()) {
    int zp = d["imuzp"].as<int>(), zr = d["imuzr"].as<int>();
    if ((zp == 9999 && zr == 9999) || (abs(zp) <= 900 && abs(zr) <= 1800)) { storeInt("imuzp", zp); storeInt("imuzr", zr); }
  }
#endif
  if (!d["dsec"].isNull()) storeInt("dsec", constrain(d["dsec"].as<int>(), 5, 3600));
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
    else if (p.length() >= 8 && p.length() <= 63) { store("appass", p); cApPass = p; }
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

// ---------------- Improv Serial (Installationsfenster im Browser) ----------------
// Name wie im Manifest (public/downloads/fw/manifest-node-*.json) – nur dann bietet das Fenster „Update“ an
static String fwTitle() {
#if HELTEC && !NESSO
  return "machsdir.io Firmware (Heltec WiFi LoRa 32 V3/V4)";
#else
  if (MD_TITLE[0]) return String("machsdir.io Firmware (") + MD_TITLE + ")";  // Arduino-Boards: Name wie im Manifest
  String b = MD_BOARD;
  b.toUpperCase();
  return "machsdir.io Firmware (" + b + ")";
#endif
}
static void improvSetup() {
  mdcfg::onByte = [](uint8_t c) { improv::feed(c, millis()); };
  improv::send = [](const uint8_t* b, size_t n) { mdcfg::out.write(b, n); };
  improv::info = [](const char** fw, const char** ver, const char** chip, const char** name) {
    static String f, v, c, n;
    f = fwTitle();
    v = String(FW).substring(String(FW).indexOf('/') + 1);
    c = f.substring(f.indexOf('(') + 1, f.length() - 1);
#if HELTEC && !NESSO
    c = "ESP32-S3";
#endif
    n = cName.length() ? cName : nodeId;
    *fw = f.c_str();
    *ver = v.c_str();
    *chip = c.c_str();
    *name = n.c_str();
  };
  improv::provisioned = []() { return netUp(); };
  improv::url = []() {
    static String u;
    u = "http://" + netIP().toString();
    return u.c_str();
  };
  improv::wifi = [](const char* ssid, const char* pass) {
    cSsid = ssid;
    cPass = pass;
    store("ssid", cSsid);
    store("pass", cPass);
    staOkAt = 0;
    WiFi.disconnect();
    netIdx = -1;
    connectSta();
  };
  improv::scan = []() {
    int n = wifiScan();
    for (int i = 0; i < n && i < 15; i++) {
      String ss = WiFi.SSID(i), rs = String(WiFi.RSSI(i));
      if (ss.length()) improv::result(improv::SCAN, ss.c_str(), rs.c_str(), WiFi.encryptionType(i) == MD_OPEN ? "NO" : "YES");
    }
    WiFi.scanDelete();
    improv::done(improv::SCAN);
  };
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
  netIdx = -1;  // mit dem neuen WLAN beginnen
  connectSta();
}

static void hScan() {
  if (!auth()) return;
  int n = wifiScan();
  JsonDocument d;
  JsonArray a = d.to<JsonArray>();
  for (int i = 0; i < n && i < 25; i++) {
    if (String(WiFi.SSID(i)).length() == 0) continue;  // Pico: SSID() liefert const char*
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
  if (w == "imu_zu" || w == "imu_clear") {  // Nesso N1: Auf/zu-Erkennung – „Zu“-Lage merken (1.18.21)
    bool ok = sens::imuZu(w == "imu_zu");
    if (ok) { storeInt("imuzp", sens::cImuZp); storeInt("imuzr", sens::cImuZr); }
    web.send(200, "application/json", ok ? "{\"ok\":true}" : "{\"ok\":false}");
    return;
  }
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
#if HELTEC
  manualSend = true;
#endif
  int c = report();
#if HELTEC
  manualSend = false;
#endif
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

// ---------------- Zigbee-Funkstrecke (1.19.0) ----------------
#if MD_ZB == 2
// Empfänger: Pakete der Sender (MDP) an machsdir.io weiterreichen – machsdir.io entschlüsselt MDP selbst
static String zbQ[6];
static int zbN = 0;
static void zbForward(const String& j) {
  if (zbN < 6) zbQ[zbN++] = j;
}
static void zbForwardLoop() {
  if (!zbN || !netUp() || !cKey.length()) return;
  String err;
  int c = httpPost(zbQ[0], err);
  if (c != 200) mdcfg::out.printf("Zigbee weiterreichen: HTTP %d %s\n", c, err.c_str());
  if (c > 0) {  // Serverantwort (auch Fehler): nicht endlos wiederholen
    for (int i = 1; i < zbN; i++) zbQ[i - 1] = zbQ[i];
    zbN--;
  }
}
#endif
#if MD_ZB
static void zbHooks() {
  zb::myValues = []() { return liveJson; };
  zb::myNode = []() { return nodeId; };
  zb::myFw = []() { return FW; };
  zb::myBoard = []() { return boardName.c_str(); };
  zb::myInterval = []() { return (uint32_t)cInterval; };
  zb::myBattery = []() { return batMv; };
  zb::myPct = []() { return batPct; };
  zb::myPwr = []() { return cPwr; };
#if MD_ZB == 2
  zb::forward = zbForward;
#endif
}
// Zigbee und der eigene Zugangspunkt (Einrichtungs-WLAN) vertragen sich auf dem ESP32-C6 nicht: Mit laufendem Zigbee
// war das Einrichtungs-WLAN sichtbar, Verbinden ging aber nicht (Nesso N1, 1.19.0). WLAN als Client neben Zigbee geht.
// Deshalb: Zigbee erst, wenn kein Zugangspunkt offen ist – der Empfänger zusätzlich erst im WLAN (er muss weiterreichen).
static void zbTick() {
  static bool tried = false;
  if (!zb::cMode || zb::ok || tried || apOn || cHs != 0) return;
#if MD_ZB == 2
  if (!netUp()) return;
#endif
  tried = true;
  zb::begin(MD_ZB == 1 ? 15000 : 30000);
  mdcfg::out.printf("Zigbee (%s): %s %s (frei %u KB, groesster Block %u KB)\n", MD_ZB == 1 ? "Sender" : "Empfaenger", zb::ok ? "bereit" : "aus",
                    zb::lastErr.c_str(), (unsigned)zb::heapKb, (unsigned)zb::blockKb);
}
static void hZb() {
  if (!auth()) return;
  JsonDocument d;
  zb::state(d.to<JsonObject>());
  sendJson(d);
}
// {"mode":0|1} schaltet Zigbee an/aus (Neustart), {"action":"open"} öffnet das Netz des Empfängers zur Kopplung,
// {"action":"leave"} vergisst das Netz (Sender sucht danach neu, Empfänger gründet ein neues)
static void hZbCfg() {
  JsonDocument d;
  if (!jsonPost(d)) return;
  String a = d["action"] | "";
  if (!d["mode"].isNull()) {
    storeInt("zbmode", constrain((int)(d["mode"] | 0), 0, 1));
    web.send(200, "application/json", "{\"ok\":true,\"restart\":true}");
    restartSoon();
    return;
  }
  if (a == "open" && MD_ZB == 2) zb::openNet();
  else if (a == "leave") {
    web.send(200, "application/json", "{\"ok\":true,\"restart\":true}");
    delay(200);
    Zigbee.factoryReset(true);
    return;
  } else {
    web.send(400, "application/json", "{\"ok\":false}");
    return;
  }
  web.send(200, "application/json", "{\"ok\":true}");
}
#endif

#if HELTEC
// ---------------- Funkstrecke (LoRa) ----------------
static String fwdQ[6];
static int fwdN = 0;
// ---------- LoRaWAN (TTN, ChirpStack) ----------
static uint32_t lwSeen = 0;
static void lwSetup() {
  lw::myValues = []() { return liveJson; };
  lw::myBattery = []() { return batMv; };
  lw::myFw = []() { return FW; };
  lw::myBoard = []() { return boardName.c_str(); };
  lw::myInterval = []() { return cInterval; };
  lw::myPwr = []() { return cPwr; };  // 1.18.37: Strom-Modus im Status (machsdir.io zeigt ihn sonst ohne WLAN veraltet)
  lw::onInterval = [](int sec) {  // Downlink: neues Intervall
    cInterval = sec;
    storeInt("interval", sec);
    mdcfg::out.printf("LoRaWAN: Intervall %d s\n", sec);
  };
  lw::onRestart = []() { restartAt = millis() + 1500; };
  lw::onAct = [](int i, int v) {  // Downlink: Ausgang schalten (Nummer in der Reihenfolge der Aktoren)
    if (i >= 0 && i < act::n) {
      act::local(act::list[i].key, v, millis());
      act::contact(millis());
      lw::wantData = true;  // 1.18.32: neuen Zustand mit der nächsten Nachricht bestätigen (frühestens nach 15 s)
    }
  };
  lw::onActKey = [](const String& k, int v) {
    if (act::local(k.c_str(), v, millis())) {
      act::contact(millis());
      lw::wantData = true;
    }
  };
  // 1.18.32: Zustand der Ausgänge in jeder LoRaWAN-Nachricht (als Eintrag „act“ vor den Sensoren)
  lw::myActs = []() {
    String s;
    if (!act::n) return s;
    JsonDocument d;
    for (int i = 0; i < act::n; i++) {
      if (act::list[i].type == act::PWM) d[act::list[i].key] = act::list[i].val;
      else d[act::list[i].key] = act::list[i].on;
    }
    serializeJson(d, s);
    return s;
  };
#if defined(MD_BAT_GAUGE)
  lw::myPct = []() { return batPct; };  // Ladestandsanzeige statt Schätzung aus der Spannung
#endif
  // Heltec V4: Verstärker auf der Platine (+FEM_GAIN_DB) – höchste Leistung am Chip so senken, dass an der Antenne
  // nicht mehr als erlaubt ankommt (EU868/IN865 16 dBm EIRP, US915/AU915 30 dBm)
  int limit = (lora::cRegion == "US915" || lora::cRegion == "CA915" || lora::cRegion == "AU915") ? 30 : 16;
  int maxDbm = board::version == 4 ? limit - board::FEM_GAIN_DB : 0;
  lw::begin(lora::radio, lora::cRegion, md_chip_id(), maxDbm);
}
// Tiefschlaf-Betrieb: geweckt vom Zeitgeber → messen, senden, schlafen (kommt nicht zurück)
// 1.18.35: „Nur LoRaWAN“ mit Strom „automatisch“ (Standard): auf Akku von selbst Tiefschlaf zwischen den Messungen.
// Bisher schlief das Gerät nur, wenn „Tiefschlaf“ bzw. „Akkubetrieb“ eigens gewählt war – sonst lief es dauernd wach
// (Nesso: nach 18–24 Stunden leer). Akku erkennt die Ladestandsanzeige (Strom fließt aus dem Akku); am Ladekabel
// bleibt es wach wie bisher. Ausgänge (Relais, Dimmer) halten es ebenfalls wach.
RTC_DATA_ATTR static bool lwAutoSlept = false;
static bool lwAutoSleep() {
#if defined(MD_BAT_GAUGE)
  return cPwr == 0 && batMv && batMa < -5;
#else
  return false;
#endif
}
static void lwSleepCycle() {
#if defined(MD_BAT_GAUGE)
  // automatisch eingeschlafen, inzwischen hängt das Ladekabel dran: normal starten (Weboberfläche, Einrichtung)
  if (!lw::cSleep && cPwr != 2) {
    batMv = board::batteryMv();
    batMa = batMv ? board::batteryMa() : 0;
    if (!lwAutoSleep()) {
      lwAutoSlept = false;
      mdcfg::out.println("LoRaWAN: Ladekabel erkannt - kein Tiefschlaf");
      return;
    }
  }
#endif
#if NESSO
  oled.power(false);  // kurze Mess-Runde ohne Display (sonst leuchtet es leer, bis der Nesso wieder schläft)
#endif
  lwSetup();
  uint32_t iv = (uint32_t)cInterval;
  if (lw::began) {
    // Sensoren einschwingen lassen – dabei laufen die Hintergrund-Messungen (z. B. Lagesensor, Feinstaub) schon mit
    for (uint32_t t0 = millis(); millis() - t0 < 1500 || (!sens::imuReady() && millis() - t0 < 6000);) {
      sens::tick();
      delay(10);
    }
    readLive();
    if (lw::join()) {
      // Status nach dem Anmelden und etwa einmal am Tag – die Messwerte gehen trotzdem in jeder Runde raus (1.18.19)
      if (lw::wantStatus || lw::cfgChanged() || lw::rtcBoots % 96 == 1) {  // 1.18.37: auch nach geänderten Einstellungen
        lw::sendStatus();
        delay(3000);
      }
      lw::sendData();
    }
    if (iv < lw::minIntervalS()) iv = lw::minIntervalS();
    if (!lw::joined && iv < 900) iv = 900;  // kein Netz: seltener versuchen (Akku)
  } else {
    iv = 3600;  // falsch eingerichtet: stündlich aufwachen; Taste PRG startet die Weboberfläche
  }
  if (restartAt) md_restart();
#if NESSO
  board::keepGrove = sens::m.mhz;  // MH-Z19 braucht die 5 V zum Vorheizen
#endif
  oled.power(false);
  sens::sleepAll();  // 1.18.35: Sensoren in den Ruhemodus
  lwAutoSlept = !lw::cSleep && cPwr != 2;
  lw::sleep(iv);
}

// ---- Tiefschlaf für Sender der LoRa-Funkstrecke (1.18.36) ----
// Bisher blieb ein Sender dauernd wach (Funkchip auf Empfang, ESP32 an). Jetzt schläft er zwischen den Messungen,
// wenn Strom „Akkubetrieb“ gewählt ist – oder bei „automatisch“, sobald die Ladestandsanzeige Akkubetrieb meldet
// (Nesso). Ein Repeater muss dauernd zuhören und schläft nie; mit Ausgängen oder eigenem WLAN auch nicht.
// Nach dem Aufwachen: messen, Werte funken, 2,5 s zuhören (Einstellungen kommen dann an), weiterschlafen – ohne WLAN.
// Was in der Schlafzeit an den Sender gefunkt wird (Kurznachrichten, „Werte anfordern“), kommt nicht an.
RTC_DATA_ATTR static bool loraSlept = false;
static bool loraSleepOn() {
  if (lw::cMode || lora::cMode != lora::SENDER || cHs != 0 || cActs.length() > 0) return false;
  if (cPwr == 2) return true;
#if defined(MD_BAT_GAUGE)
  if (cPwr == 0) {
    if (!batMv) {
      batMv = board::batteryMv();
      batMa = batMv ? board::batteryMa() : 0;
    }
    return batMv && batMa < -5;
  }
#endif
  return false;
}
static void loraSleep(uint32_t sec) {
  if (sec < 30) sec = 30;
  mdcfg::out.printf("LoRa-Sender: Tiefschlaf fuer %u s\n", (unsigned)sec);
  mdcfg::out.flush();
  lora::sleepSave(sec);
  loraSlept = true;
  oled.power(false);
#if NESSO
  board::keepGrove = sens::m.mhz;  // MH-Z19 braucht die 5 V zum Vorheizen
#endif
  sens::sleepAll();
#if MD_WIFI
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
#endif
  board::sleepPins();  // Funkchip schlafen bzw. im Reset, Display und Zusatzstrom aus
  esp_sleep_enable_timer_wakeup((uint64_t)sec * 1000000ULL);
  deepWakePin();  // Melder (Tür, Wasser, Bewegung) wecken sofort
#if !defined(MD_NESSO)
  esp_sleep_enable_ext0_wakeup((gpio_num_t)board::BUTTON, 0);  // Taste PRG: normal starten (Weboberfläche)
#endif
  esp_deep_sleep_start();
}
// vom Zeitgeber oder einem Melder geweckt: eine Runde ohne WLAN
static void loraSleepCycle() {
  uint32_t t0 = millis();
  while ((millis() - t0 < 1200 || !sens::heavyReady()) && millis() - t0 < 60000) {
    sens::tick();
    delay(10);
  }
  readLive();
  lora::sleepRound();
  if (restartAt) md_restart();  // übernommene Einstellungen, die einen Neustart brauchen
  uint32_t iv = (uint32_t)cInterval, awake = millis() / 1000;
  loraSleep(iv > awake + 5 ? iv - awake : 5);
}
static void hLorawan() {
  if (!auth()) return;
  JsonDocument d;
  lw::state(d.to<JsonObject>());
  if (!lw::cMode) {  // aus: trotzdem DevEUI aus der Chipnummer zeigen
    d["dev_eui"] = lw::u64hex(lw::cDev.length() == 16 ? 0 : lw::eui64(md_chip_id()));
    if (lw::cDev.length() == 16) d["dev_eui"] = lw::cDev;
    d["join_eui"] = lw::cJoin.length() == 16 ? lw::cJoin : String("0000000000000000");
  }
  d["key_set"] = lw::cKey.length() == 32;
  d["region"] = lora::cRegion;
  sendJson(d);
}
static void hLorawanCfg() {
  JsonDocument d;
  if (!jsonPost(d)) return;
  String a = d["action"] | "";
  if (a == "genkey") {  // neuen AppKey erzeugen und anzeigen (nur hier – danach nie wieder lesbar)
    String k = lw::newKey();
    store("lwkey", k);
    JsonDocument r;
    r["ok"] = true;
    r["key"] = k;
    r["restart"] = lw::cMode != 0;
    sendJson(r);
    if (lw::cMode) { lw::forget(); restartSoon(); }
    return;
  }
  if (a == "join" || a == "send" || a == "forget") {
    if (a == "forget") lw::forget();
    if (a == "join") lw::lastJoinTry = 0;
    int r = a == "send" ? lw::sendData() : (a == "join" ? (lw::join() ? 0 : -7) : 0);
    JsonDocument o;
    o["ok"] = r == 0;
    o["err"] = lw::lastErr;
    sendJson(o);
    return;
  }
  String m = d["mode"] | "";
  int mode = m == "only" ? 1 : m == "fallback" ? 2 : 0;
  String dev = d["dev_eui"] | "", join = d["join_eui"] | "", key = d["key"] | "";
  dev.toUpperCase(); join.toUpperCase(); key.toUpperCase();
  uint64_t tmp;
  uint8_t kb[16];
  if ((dev.length() && !lw::hex2u64(dev, tmp)) || (join.length() && !lw::hex2u64(join, tmp)) || (key.length() && !lw::hex2bytes(key, kb, 16))) {
    web.send(400, "application/json", "{\"ok\":false,\"error\":\"hex\"}");
    return;
  }
  bool changed = dev != lw::cDev || join != lw::cJoin || (key.length() && key != lw::cKey);
  if (changed) lw::forget();  // andere Kennung/Schlüssel: neu anmelden
  storeInt("lwmode", mode);
  store("lwdev", dev);
  store("lwjoin", join);
  if (key.length()) store("lwkey", key);
  storeInt("lwsleep", mode == 1 && (d["sleep"] | false) ? 1 : 0);
  storeInt("lwadr", (d["adr"] | true) ? 1 : 0);
  int sf = d["sf"] | 0, dbm = d["dbm"] | 0;  // 1.18.15: fester Spreizfaktor / eigene Sendeleistung (0 = automatisch/höchste)
  storeInt("lwsf", sf >= 7 && sf <= 12 ? sf : 0);
  storeInt("lwfair", (d["fair"] | true) ? 1 : 0);  // 1.18.17: TTN-Sendevorgaben (30 s am Tag)
  storeInt("lwdbm", dbm >= 2 && dbm <= 30 ? dbm : 0);
  String r = d["region"] | "";
  if (r.length() && p2p::region(r.c_str())) store("lregion", r);
  if (mode) storeInt("lmode", 0);  // Funkstrecke aus (ein Funkmodul)
  web.send(200, "application/json", "{\"ok\":true,\"restart\":true}");
  restartSoon();
}

static void loraForward(const String& j) {
  if (fwdN < 6) fwdQ[fwdN++] = j;
}
// Kurznachrichten der Funkstrecke an machsdir.io weitergeben (gesendete und empfangene), damit man sie dort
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
// Antwort von machsdir.io auf einen weitergereichten Funkbericht: offene Einstellungen per Funk an den Sender geben
// (nur kleine Felder; geht nicht durch, kommt die Änderung mit dem nächsten Bericht des Senders einfach noch mal)
static void relayCfg(const String& req, const String& resp) {
  JsonDocument q, a;
  if (deserializeJson(q, req) || deserializeJson(a, resp) || !a["cfg"].is<JsonObject>()) return;
  uint32_t to = strtoul(q["lora"]["id"] | "0", nullptr, 16);
  if (!to) to = lora::idOfNode(q["node"] | "");
  if (!to) return;
  JsonDocument c;
  c["s"] = a["cfg"]["seq"] | 0u;
  for (const char* k : {"name", "interval", "dmode", "dsec", "ldbm", "wopen"})
    if (!a["cfg"]["set"][k].isNull()) c[k] = a["cfg"]["set"][k];
  if (a["cfg"]["set"]["reboot"] | false) c["reboot"] = true;  // Neustart aus machsdir.io (1.18.31; Sender ab 1.18.27 führen ihn aus)
  String out;
  serializeJson(c, out);
  int r = lora::queueCfg(to, out, c["s"] | 0u);
  mdcfg::out.printf("Einstellungen per Funk an %s: %s\n", lora::nameOf(to).c_str(), r == 0 ? "gesendet" : "nicht gesendet");
}
// Schaltbefehle aus machsdir.io für einen LoRa-Sender (1.18.29): nur die, die er noch nicht gemeldet hat, kurz per Funk
// {"key":[wert,seq,alter,ms]}. Kommen mit der Antwort auf seinen weitergereichten Bericht oder aus der Abfrage alle 5 s.
static void relayAct(lora::Peer& p, const String& resp) {
  JsonDocument a, rep, out;
  if (deserializeJson(a, resp) || !a["act"].is<JsonObject>()) return;
  deserializeJson(rep, p.acts);
  for (JsonPair kv : a["act"].as<JsonObject>()) {
    uint32_t seq = kv.value()["seq"] | 0u;
    if (!seq || seq <= (rep[kv.key().c_str()][2] | 0u)) continue;  // schon übernommen
    JsonVariant v = kv.value()["v"];
    JsonArray x = out[kv.key().c_str()].to<JsonArray>();
    x.add(v.is<bool>() ? (v.as<bool>() ? 1 : 0) : (v | 0));
    x.add(seq);
    x.add(kv.value()["age"] | 0u);
    x.add(kv.value()["ms"] | 0);
  }
  if (!out.size()) return;
  String s;
  serializeJson(out, s);
  if (s.length() > 200) return;
  int r = lora::queueAct(p.id, s);
  if (r) mdcfg::out.printf("Schaltbefehl per Funk an %s: nicht gesendet (%d)\n", lora::nameOf(p.id).c_str(), r);
}
static lora::Peer* peerOf(const String& req) {
  JsonDocument q;
  if (deserializeJson(q, req)) return nullptr;
  uint32_t id = strtoul(q["lora"]["id"] | "0", nullptr, 16);
  if (!id) id = lora::idOfNode(q["node"] | "");
  if (!id) return nullptr;
  for (lora::Peer& p : lora::peers)
    if (p.id == id) return &p;
  return nullptr;
}
// Empfänger: Sollwerte der Sender mit Aktoren reihum abholen (alle 5 s einer) – so schaltet ein Sender nach wenigen Sekunden
static uint32_t peerPollAt = 0;
static int peerPollI = 0;
static void actPollPeers() {
  if (!lora::gateway() || !netUp() || !cKey.length() || fwdN || millis() - peerPollAt < 5000 || tlsWait()) return;
  int found = -1;
  for (int k = 0; k < 12; k++) {
    int i = (peerPollI + k) % 12;
    if (lora::peers[i].id && lora::peers[i].acts.length() > 2) {
      found = i;
      break;
    }
  }
  if (found < 0) return;
  peerPollI = found + 1;
  peerPollAt = millis();
  lora::Peer& p = lora::peers[found];
  String resp;
  if (actGet(p.node.length() ? p.node : "lora-" + lora::idHex(p.id), resp) == 200) relayAct(p, resp);
}
static void forwardLoop() {
  if (!fwdN || !netUp()) return;
  String err, resp;
  int c = httpPost(fwdQ[0], err, &resp);
  if (c == 200 && resp.indexOf("\"cfg\"") >= 0) relayCfg(fwdQ[0], resp);
  if (c == 200 && resp.indexOf("\"act\"") >= 0)
    if (lora::Peer* p = peerOf(fwdQ[0])) relayAct(*p, resp);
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
  int mode = m == "sender" ? 1 : m == "receiver" ? 2 : m == "repeater" ? 3 : m == "auto" ? 4 : 0;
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
  else if (a == "stop") lora::pairStop();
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
  // send_P schreibt direkt aus dem Flash – send(…, String) legte erst eine 44-KB-Kopie an; bei knappem Speicher
  // (WLAN + TLS + Bluetooth) scheiterte das still und der Browser bekam eine leere weiße Seite.
  web.send_P(200, "text/html; charset=utf-8", WEBUI_HTML);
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
  // Für Geräte am Repeater: wer bin ich (nur der Gerätename, ohne Anmeldung)
  web.on("/api/hsid", HTTP_GET, []() { web.send(200, "application/json", String("{\"node\":\"") + host + "\"}"); });
  web.on("/api/wifi", HTTP_POST, hWifi);
  web.on("/api/wifi/scan", HTTP_GET, hScan);
  web.on("/api/calib", HTTP_POST, hCalib);
  web.on("/api/send", HTTP_POST, hSend);
  web.on("/api/wizard", HTTP_POST, hWizard);
  web.on("/api/i2c", HTTP_GET, hI2c);
  web.on("/api/restart", HTTP_POST, hRestart);
  web.on("/api/reset", HTTP_POST, hReset);
  web.on("/api/act", HTTP_POST, hAct);
#if MD_ZB
  web.on("/api/zigbee", HTTP_GET, hZb);
  web.on("/api/zigbee", HTTP_POST, hZbCfg);
#endif
#if HELTEC
  web.on("/api/lora", HTTP_GET, hLora);
  web.on("/api/lora", HTTP_POST, hLoraCfg);
  web.on("/api/lorawan", HTTP_GET, hLorawan);
  web.on("/api/lorawan", HTTP_POST, hLorawanCfg);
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
static bool oledLit = true;
static void showOled() {
  if (!oled.ok()) return;
  // Display-Modus: immer an / aus nach x Sekunden / nur bei Ereignis (Taste, Nachricht, Kopplung, Fehler, Ausgang)
  if (lora::pairMode || millis() < lora::pairShownUntil) disp::wake(millis());
  bool want = disp::on(millis());
  if (want != oledLit) {
    oled.power(want);
    oledLit = want;
  }
  if (!want) return;
  oled.clear();
  oled.text(0, cName.length() ? cName : nodeId, true);
  if (WiFi.status() == WL_CONNECTED) oled.text(1, WiFi.localIP().toString());
  else if (apOn) oled.text(1, "WLAN " + (apHs ? hsName() : apSsid));
  else oled.text(1, "WLAN ...");
  String st = lastCode == 200 ? "OK vor " + String((millis() - lastSend) / 1000) + " s"
              : lastCode == 0 ? (cKey.length() ? "wartet" : "Schluessel fehlt")
              : "Fehler " + String(lastCode);
  if (batMv && batPct >= 0) st += "  " + String(batPct) + "%" + (batMa > 20 ? "+" : "");  // + = lädt
  else if (batMv) st += "  " + String(batMv / 1000.0f, 2) + "V";
  if (claim::on()) {  // Einrichtungscode groß anzeigen
    oled.text(2, claim::code.length() ? "Code in machsdir.io:" : "Code wird geholt ...", true);
    if (claim::code.length()) oled.big(3, claim::code);
    oled.text(5, "Geraete > hinzufuegen");
    oled.show();
    return;
  }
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
               : String(lora::cMode == 1 ? "S" : lora::cMode == 2 ? "E" : lora::cMode == 4 ? (lora::autoSend ? "A>S" : "A>E") : "R") + " " + String(lora::txCount) + "/" + String(lora::rxCount));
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
// Ereignis: Display für die eingestellte Zeit an
static void wakeDisplay() {
  disp::wake(millis());
  if (!oledLit) showOled();
}
#endif

// ---------------- Start ----------------
// Startschritte auf der seriellen Konsole (ESP Web Tools → Logs & Console): zeigt bei einem Absturz, wie weit der Start kam
#if defined(ARDUINO_ARCH_ESP32)
#if MD_UART0 || !ARDUINO_USB_CDC_ON_BOOT
#define BOOT(x) do { Serial0.printf("[start] %s\n", x); Serial0.flush(); } while (0)
#else
#define BOOT(x) do { } while (0)
#endif
#else
#define BOOT(x) do { } while (0)
#endif

void setup() {
#if defined(CONFIG_IDF_TARGET_ESP32C6) || defined(CONFIG_IDF_TARGET_ESP32C5)
  // 1.19.1: Nach einem Reset über die USB-Leitung (Flash-Werkzeug, Web-Flasher: rst 0x15) blieb das WLAN des C6 mit
  // Core 3.3 taub – die Suche fand kein einziges Netz („NO_AP_FOUND“), nach esp_restart() ging alles. Deshalb sofort
  // einmal selbst neu starten (dauert Sekundenbruchteile). Nesso N1, Arduino-Core 3.3.8.
  if (esp_reset_reason() == ESP_RST_USB) esp_restart();
#endif
  bool loraCycle = false;  // 1.18.36: Sender der Funkstrecke, aus dem Tiefschlaf geweckt – Runde ohne WLAN
#if defined(ARDUINO_ARCH_ESP32) && (MD_UART0 || !ARDUINO_USB_CDC_ON_BOOT)
  Serial0.setRxBufferSize(4096);  // vor begin(), sonst bleibt der Puffer klein (Einrichtung über USB braucht 4 KB)
  Serial0.begin(115200);
  Serial0.printf("\n[start] %s\n", FW);
#endif
#if NESSO
  boardName = MD_BOARD;
  md_board_init();  // 5 V für die Grove-Buchse
  board::begin(1, -1);
  oled.startDark = pwrTimerWake();  // 1.18.27: bisher blitzte das Display beim Aufwachen kurz auf (auch am Kabel)
  oled.begin(-1, -1, -1);
#elif HELTEC
  int v = board::detect();
  board::begin(v, -1);
  boardName = v == 4 ? "heltec-v4" : "heltec-v3";
  sens::gnssBuiltin = v == 4;  // V4: GNSS-Buchse (GPS-Modul optional)
  board::vext(true);
  delay(50);
  oled.begin(board::OLED_SDA, board::OLED_SCL, board::OLED_RST);
#else
  boardName = MD_BOARD;
  md_board_init();  // z. B. Nesso N1: 5 V für die Grove-Buchse
#endif
  BOOT("einstellungen");
#if MD_WIFI && defined(ARDUINO_ARCH_ESP32)
  // 1.19.2: Warum klappt das WLAN nicht? Grund der Trennung und die Adresse über USB ausgeben (höchstens alle 10 s)
  WiFi.onEvent([](WiFiEvent_t e, WiFiEventInfo_t info) {
    static uint32_t last = 0;
    if (e == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
      if (info.wifi_sta_disconnected.reason == WIFI_REASON_NO_AP_FOUND) wifiDiagScan = true;
      if (last && millis() - last < 10000) return;
      last = millis();
      mdcfg::out.printf("WLAN: getrennt, Grund %u (%s)\n", info.wifi_sta_disconnected.reason,
                        WiFi.disconnectReasonName((wifi_err_reason_t)info.wifi_sta_disconnected.reason));
    } else if (e == ARDUINO_EVENT_WIFI_STA_GOT_IP) {
      mdcfg::out.printf("WLAN: verbunden, %s, Kanal %d, %d dBm\n", WiFi.localIP().toString().c_str(), WiFi.channel(), WiFi.RSSI());
    }
  });
#endif
  mdcfg::extra = cfgExtra;
  mdcfg::begin(FIELDS, sizeof(FIELDS) / sizeof(FIELDS[0]), FW, boardName.c_str());
#if NESSO
  board::ledLearn(cNled);  // LED im Tiefschlaf: hat der letzte Versuch mit LED aus geklappt? (1.18.33)
  if (board::ledState == 2 && cNled == 0) mdcfg::out.println("Nesso: Strom war im Tiefschlaf weg - LED bleibt dort an");
#endif
  disp::begin(cDmode, cDsec, millis());
#if HELTEC
  // 1.18.25: Vom Zeitgeber oder einem Melder aus dem Tiefschlaf geweckt (Messen und Senden): Display bleibt dunkel –
  // sonst leuchtet es bei jeder Runde auf, auch am Ladekabel. Eine Taste weckt es wie gewohnt.
  if (pwrTimerWake()) {
    disp::stayDark();
    oled.power(false);
  }
#endif
  if (MD_BTN >= 0) pinMode(MD_BTN, INPUT_PULLUP);

  uint64_t mac = md_chip_id();
  char b[16];
  snprintf(b, sizeof(b), "%02x%02x%02x", (uint8_t)(mac >> 24), (uint8_t)(mac >> 32), (uint8_t)(mac >> 40));
  nodeId = String("machsdir-") + b;
  host = String("machsdir-") + String(b).substring(2);
  snprintf(b, sizeof(b), "%02X%02X", (uint8_t)(mac >> 32), (uint8_t)(mac >> 40));
  apSsid = String("machsdir-") + b;

#if MD_WIFI
  // Schon eingerichtete Geräte (Update von 1.10): kein Assistent, aber Hinweis „Geräte-WLAN offen“
  if (!cWiz && (cKey.length() || anySaved())) {
    cWiz = 1;
    storeInt("wiz", 1);
  }
#endif
  BOOT("module");
  sens::defaults();
  sens::fromJson(cMods);
#if MD_DEEP && SOC_RTCIO_INPUT_OUTPUT_SUPPORTED
  // Aus dem Akkubetrieb geweckt: Melder-Pin war als RTC-Pin eingestellt – zurück an die normalen GPIOs geben
  if (esp_sleep_get_wakeup_cause() != ESP_SLEEP_WAKEUP_UNDEFINED)
    for (int p : {sens::m.conPin, sens::m.leakPin, sens::m.pirPin})
      if (p >= 0 && rtc_gpio_is_valid_gpio((gpio_num_t)p)) rtc_gpio_deinit((gpio_num_t)p);
#endif
  sens::begin();
#if BLE_SLEEP
  // Akkubetrieb nur Bluetooth (1.18.21), vom Zeitgeber oder einem Melder geweckt: messen, BTHome senden, schlafen
  if (cPwr == 3 && pwrTimerWake()) bleSleepCycle(true);
#endif
#if ZB_SLEEP
  // Akkubetrieb nur Zigbee (1.19.0), vom Zeitgeber geweckt: messen, an den Empfänger funken, schlafen
  if (cPwr == 4 && zb::cMode && pwrTimerWake()) zbSleepCycle(true);
#endif
#if HELTEC
  // LoRaWAN mit Tiefschlaf, vom Zeitgeber geweckt: messen, senden, wieder schlafen – ohne WLAN und Weboberfläche
  if (lw::cMode == lw::ONLY && (lw::cSleep || cPwr == 2 || (cPwr == 0 && lwAutoSlept)) && lw::wokeByTimer()) lwSleepCycle();
  loraCycle = loraSlept && pwrTimerWake() && loraSleepOn();
  if (!loraCycle) loraSlept = false;
#endif
#if MD_WIFI
  actSetup();
  // Während Messpausen MQTT bedienen (Schaltbefehle kommen sofort an)
  sens::idle = []() {
#if MQ_TASK
    Unlocked u;  // die MQTT-Aufgabe ist dran
    delay(1);
#else
    if (MD_MQTT && mq.connected()) mq.loop();
#endif
  };
  scan::blockHook = [](bool begin) {  // WLAN-Suche des Funk-Scanners: Sperre freigeben
    if (begin) gGive();
    else gTake();
  };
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
#if MD_ETH
  // LAN8720 an – Adresse, Strom-/Freigabe-Pin und Takt je Board (common/boards.h)
  ETH.begin(ETH_PHY_LAN8720, MD_ETH_ADDR, 23, 18, MD_ETH_POWER, MD_ETH_CLK);
  ETH.setHostname(host.c_str());
#endif
  if (!loraCycle) {  // Sender-Runde aus dem Tiefschlaf: kein WLAN, keine Weboberfläche
    if (anySaved() || cWopen) connectSta();
    if (!anySaved() && !MD_ETH) startAp();
    BOOT("web");
    webBegin();
    improvSetup();
  }
#endif
  readLive();
#if MD_ZB
  zbHooks();  // Start später in zbTick(): nicht neben dem Einrichtungs-WLAN (siehe dort)
  if (zb::cMode) mdcfg::out.println(MD_ZB == 1 ? "Zigbee (Sender): startet, sobald das Einrichtungs-WLAN zu ist"
                                               : "Zigbee (Empfaenger): startet, sobald das Geraet im WLAN ist");
#endif
#if HELTEC
  lora::forward = loraForward;
  lora::onData = [](int r) {  // Ergebnis des Funkens für die Statuszeile
    lastPath = "lora";
    lastCode = r == 0 ? 200 : (r == -1 ? -6 : (r == -3 ? -7 : -5));
    lastMsg = r == 0 ? String("") : String(r == -1 ? "airtime" : (r == -3 ? "pair" : "lora"));
    lastSend = millis();
  };
  lora::onMsg = loraMsg;
  lora::myValues = []() { return liveJson; };
  lora::myName = []() { return cName.length() ? cName : nodeId; };
  lora::myFw = []() { return FW; };
  lora::myBattery = []() { return batMv; };
  lora::online = []() { return netUp() && cKey.length() > 0 && netFails < 2; };
  lora::myNode = []() { return nodeId; };
  lora::myCfgSeq = []() { return (uint32_t)cCfgSeq; };
  lora::myCfg = []() {
    JsonDocument c;
    c["i"] = cInterval;
    c["d"] = cDmode;
    c["ds"] = cDsec;
    c["p"] = lora::cDbm;
    c["w"] = cWopen;
    c["s"] = cCfgSeq;
    String o;
    serializeJson(c, o);
    return o;
  };
  // Einstellungen aus machsdir.io per Funk (über den Empfänger): übernehmen und gleich bestätigen
  lora::onCfg = [](const JsonDocument& d) {
    applyRemote(d.as<JsonVariantConst>(), d["s"] | 0u, true);
    lora::hello();
    lora::wantData = true;
  };
  // Aktoren über die Funkstrecke (1.18.29): Zustand mit den Werten funken, Befehle vom Empfänger übernehmen und gleich bestätigen
  lora::myActs = []() -> String {
    if (!act::n) return "";
    JsonDocument d;
    for (int i = 0; i < act::n; i++) {
      const act::Act& a = act::list[i];
      JsonArray x = d[a.key].to<JsonArray>();
      x.add((int)a.type);
      x.add(a.type == act::PWM ? a.val : (a.on ? 1 : 0));
      x.add(act::reportSeq(a));
    }
    String s;
    serializeJson(d, s);
    return s;
  };
  lora::onAct = [](const JsonDocument& d) {
    for (JsonPairConst kv : d.as<JsonObjectConst>()) {
      const act::Act* a = act::find(kv.key().c_str());
      if (!a) continue;
      JsonDocument c;
      if (a->type == act::PWM) c["v"] = kv.value()[0] | 0;
      else c["v"] = (kv.value()[0] | 0) != 0;
      c["seq"] = kv.value()[1] | 0u;
      c["age"] = kv.value()[2] | 0u;
      if ((kv.value()[3] | 0) > 0) c["ms"] = kv.value()[3] | 0;
      actCommand(kv.key().c_str(), c.as<JsonVariantConst>(), 0);
    }
    act::contact(millis());
    loraActDue = true;  // Zustand gleich zurückfunken = Bestätigung
  };
  lora::onHeard = []() { if (lora::sending()) act::contact(millis()); };  // Sender: Funkkontakt zählt wie Kontakt zu machsdir.io
  BOOT("lora");
  // LoRa-Kennung aus den hinteren 4 Byte der MAC: Die vorderen 3 sind die Herstellerkennung (bei allen Heltecs gleich).
  // Bis 1.3.3 wurden die vorderen 4 Byte genommen – zwei Boards einer Charge hatten dann dieselbe Kennung
  // und verwarfen die Funkrahmen des anderen als eigene (Kopplung kam nie zustande).
  uint32_t loraId = (uint32_t)(md_chip_id() >> 16);
  if (loraId == 0 || loraId == 0xFFFFFFFFu) loraId ^= 0x4D440001u;
  if (lw::cMode) {  // LoRaWAN statt Funkstrecke (ein Funkmodul)
    lwSetup();
    lora::cMode = lora::OFF;
    if (lw::began) mdcfg::out.printf("LoRaWAN: %s, %s, DevEUI %s\n", lw::modeName(lw::cMode), lora::cRegion.c_str(), lw::u64hex(lw::devEui).c_str());
    else mdcfg::out.printf("LoRaWAN aus: %s\n", lw::lastErr.c_str());
  } else if (lora::begin(loraId)) mdcfg::out.printf("LoRa: %s, %s, %d dBm\n", lora::modeName(lora::cMode), lora::cRegion.c_str(), lora::dbm);
  else if (lora::cMode) mdcfg::out.printf("LoRa aus: %s\n", lora::lastErr.c_str());
  if (loraCycle) loraSleepCycle();  // kehrt nicht zurück
#endif
  // Bluetooth (NimBLE, ab 1.17): Einrichtung per Handy, BTHome, Grundlage für den Scanner – nur wenn etwas es braucht
  {
    String k0 = ble::cBthKey;
#if MD_WIFI
    bool haveWifi = anySaved();
#else
    bool haveWifi = true;  // ohne WLAN keine Einrichtung per Handy
#endif
    ble::begin(cName.length() ? cName : host, haveWifi, scan::active(), millis());
    if (ble::cBthKey != k0) store("bthkey", ble::cBthKey);  // neu erzeugter BTHome-Schlüssel
    if (ble::used()) mdcfg::out.printf("Bluetooth: %s%s\n", ble::impOpen(millis()) ? "Einrichtung per Handy offen (5 Min.)" : "an",
                                       ble::cBth ? (ble::cBth == 2 ? ", BTHome verschlüsselt" : ", BTHome") : "");
  }
#if MD_WIFI
  BOOT("scanner");
  scan::begin(cName.length() ? cName : host);
  // 1.18.23: Bluetooth ganz aus (kein BTHome, kein Scanner, keine Einrichtung per Handy)? Dann seinen reservierten
  // Speicher an den Heap zurückgeben – beim klassischen ESP32 mehrere Dutzend KB, Platz für TLS und MQTT.
  if (ble::freeMem()) mdcfg::out.println("Bluetooth aus: Speicher freigegeben");
  if (scan::active()) mdcfg::out.printf("Betriebsart: %s\n", scan::cMode == 1 ? "Funk-Scanner" : "Sensor + Funk-Scanner");
#endif
  mdcfg::out.printf("%s %s (%s) bereit\n", FW, nodeId.c_str(), boardName.c_str());
#if MQ_TASK
  mqTaskStart();  // ab hier: MQTT in eigener Aufgabe, Hauptschleife hält gLock (siehe loop)
#endif
}

static bool buttonDown() {
#if defined(ARDUINO_ARCH_RP2040)
  return BOOTSEL;
#elif NESSO
  return board::keyDown();  // KEY1 am I/O-Expander
#else
  return MD_BTN >= 0 && digitalRead(MD_BTN) == LOW;
#endif
}

// ---------------- Strom sparen (1.18.10) ----------------
// Mit Ausgängen (Relais, Impuls, Dimmer) bleibt alles wie bisher: WLAN ohne Schlafpausen, Schaltbefehle sofort.
// Ohne Ausgänge (reine Messgeräte, außer „volle Leistung“ gewählt): WLAN-Funk schläft zwischen den Paketen
// (Modem-Sleep, die Verbindung bleibt) und der Prozessor läuft mit 80 MHz – grob ein Drittel des Stroms.
// „Akkubetrieb“: zusätzlich Tiefschlaf zwischen den Messungen – aufwachen, messen, senden, schlafen.
static bool pwrSave() {
#if defined(ARDUINO_ARCH_ESP32)
  return cPwr != 1 && act::n == 0 && !scan::active();
#else
  return false;
#endif
}
static bool deepOk() {  // Tiefschlaf nur, wenn nichts dauernd zuhören muss
#if MD_DEEP
  if (cPwr != 2 || !pwrSave() || cHs != 0 || ethUp()) return false;
#if HELTEC
  if (lora::cMode != lora::OFF || lw::cMode != 0) return false;  // Funkstrecke/LoRaWAN haben eigene Regeln
#endif
  return cKey.length() > 0;
#else
  return false;
#endif
}
// Kurz wach: vom Zeitgeber oder von einem Melder (Türkontakt, Wassermelder, Bewegung) geweckt – melden und weiterschlafen
static bool pwrTimerWake() {
#if defined(ARDUINO_ARCH_ESP32)
  esp_sleep_wakeup_cause_t w = esp_sleep_get_wakeup_cause();
  return w == ESP_SLEEP_WAKEUP_TIMER || w == ESP_SLEEP_WAKEUP_EXT1 || w == ESP_SLEEP_WAKEUP_GPIO;
#else
  return false;
#endif
}
static bool pwrEventWake() {
#if defined(ARDUINO_ARCH_ESP32)
  esp_sleep_wakeup_cause_t w = esp_sleep_get_wakeup_cause();
  return w == ESP_SLEEP_WAKEUP_EXT1 || w == ESP_SLEEP_WAKEUP_GPIO;
#else
  return false;
#endif
}
static void powerTick() {
#if defined(ARDUINO_ARCH_ESP32)
  static uint32_t at = 0;
  if (at && millis() - at < 2000 && pwrSleep >= 0) return;
  at = millis();
  bool save = pwrSave();
  int want = save || scan::active() ? 1 : 0;  // neben Bluetooth (Funk-Scanner) muss Modem-Sleep immer an bleiben
#if MD_ZB
  if (zb::ok) want = 1;  // 1.19.2: ebenso neben Zigbee (Funk-Aufteilung braucht Modem-Sleep)
#endif
  if (WiFi.status() == WL_CONNECTED && pwrSleep != want) {
    pwrSleep = want;
    WiFi.setSleep(want == 1);
  }
#if !defined(CONFIG_IDF_TARGET_ESP32P4)
#if defined(CONFIG_IDF_TARGET_ESP32C6) || defined(CONFIG_IDF_TARGET_ESP32C5) || defined(CONFIG_IDF_TARGET_ESP32C3)
  uint32_t mhz = save ? 80 : 160;
#else
  uint32_t mhz = save ? 80 : 240;
#endif
  if (getCpuFrequencyMhz() != mhz) setCpuFrequencyMhz(mhz);
#endif
#endif
}
// Melder wecken das Gerät sofort (1.18.11): Türkontakt, sonst Wassermelder, sonst Bewegungsmelder. Geweckt wird beim
// Wechsel – also auf den Pegel, der gerade NICHT anliegt. Geht nur an Pins, die im Tiefschlaf wecken können
// (ESP32: RTC-Pins wie 25, 26, 27, 32–39; S2/S3: 0–21; C6/Nesso: 0–7; C3: 0–5) – sonst bleibt es beim Intervall.
static int deepWakeChoice() {
#if defined(ARDUINO_ARCH_ESP32)
  int pins[3] = {sens::m.con ? sens::m.conPin : -1, sens::m.leak ? sens::m.leakPin : -1, sens::m.pir ? sens::m.pirPin : -1};
  for (int p : pins)
    if (p >= 0 && esp_sleep_is_valid_wakeup_gpio((gpio_num_t)p)) return p;
#endif
  return -1;
}
static void deepWakePin() {
#if MD_DEEP
  int p = deepWakeChoice();
  if (p < 0) return;
  // Kontakt und Wassermelder ziehen gegen GND (Pull-up nötig), Bewegungsmelder treibt selbst
  bool pullUp = (sens::m.con && p == sens::m.conPin) || (sens::m.leak && p == sens::m.leakPin);
  bool high = digitalRead(p) == HIGH;  // jetziger Pegel – geweckt wird beim Wechsel
#if SOC_RTCIO_INPUT_OUTPUT_SUPPORTED
  if (rtc_gpio_is_valid_gpio((gpio_num_t)p)) {  // Pull-up im Tiefschlaf halten
    rtc_gpio_init((gpio_num_t)p);
    rtc_gpio_set_direction((gpio_num_t)p, RTC_GPIO_MODE_INPUT_ONLY);
    if (pullUp) rtc_gpio_pullup_en((gpio_num_t)p); else rtc_gpio_pullup_dis((gpio_num_t)p);
    rtc_gpio_pulldown_dis((gpio_num_t)p);
  }
#endif
#if SOC_PM_SUPPORT_EXT1_WAKEUP
#if defined(CONFIG_IDF_TARGET_ESP32)
  esp_sleep_enable_ext1_wakeup(1ULL << p, high ? ESP_EXT1_WAKEUP_ALL_LOW : ESP_EXT1_WAKEUP_ANY_HIGH);  // ein Pin: ALL_LOW = LOW
#else
  esp_sleep_enable_ext1_wakeup(1ULL << p, high ? ESP_EXT1_WAKEUP_ANY_LOW : ESP_EXT1_WAKEUP_ANY_HIGH);
#endif
#if SOC_PM_SUPPORT_RTC_PERIPH_PD
  if (pullUp) esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);  // sonst fällt der Pull-up im Schlaf weg
#endif
#elif SOC_GPIO_SUPPORT_DEEPSLEEP_WAKEUP
  esp_deep_sleep_enable_gpio_wakeup(1ULL << p, high ? ESP_GPIO_WAKEUP_GPIO_LOW : ESP_GPIO_WAKEUP_GPIO_HIGH);
#endif
  mdcfg::out.printf("Akkubetrieb: Pin %d weckt (jetzt %s)\n", p, high ? "HIGH" : "LOW");
#endif
}
// ---- Akkubetrieb nur Bluetooth (1.18.21) ----
// Aufwachen, messen, die Werte ~1,5 s lang als BTHome senden (alle 100 ms), schlafen. Kein WLAN, kein LoRa – das
// sparsamste, was geht. Ein anderes machsdir.io-Gerät mit Funk-Scanner (oder Home Assistant, Shelly-Gateway) in
// Reichweite empfängt die Werte und reicht sie weiter. Melder an einem weckfähigen Pin wecken sofort.
// ---- Akkubetrieb nur Zigbee (1.19.0) ----
// Aufwachen, messen, dem Netz wieder beitreten (aus dem Speicher, ~1 s), Werte als MDP-Pakete an den Empfänger funken,
// schlafen. Kein WLAN – der Empfänger (zweites C6-Board am Strom) reicht die Werte an machsdir.io weiter.
static void zbSleepCycle(bool woke) {
#if ZB_SLEEP
  uint32_t t0 = millis();
#if NESSO
  if (woke) oled.power(false);
#endif
  if (woke)
    while ((millis() - t0 < 1200 || !sens::heavyReady()) && millis() - t0 < 60000) {
      sens::tick();
      delay(10);
    }
  readLive();
  zbHooks();
#if MD_WIFI
  if (!woke && apOn) stopAp();  // Zugangspunkt und Zigbee gehen nicht zusammen
#endif
  if (!zb::ok) zb::begin(woke ? 8000 : 15000);
  int k = 0;
  if (zb::ok) {
    uint32_t w = millis();
    while (!Zigbee.connected() && millis() - w < 5000) delay(20);
    k = zb::sendAll();
    delay(400);  // Pakete hinausgehen lassen
  }
  uint32_t iv = (uint32_t)cInterval, awake = (millis() - t0) / 1000;
  if (!woke) awake = 0;
  uint32_t sec = iv > awake + 5 ? iv - awake : 5;
  if (!k && sec < 60) sec = 60;  // kein Empfänger erreichbar: nicht im Sekundentakt versuchen
  sens::sleepAll();
  mdcfg::out.printf("Zigbee-Akkubetrieb: %d Pakete, Tiefschlaf fuer %u s\n", k, (unsigned)sec);
  mdcfg::out.flush();
#if HELTEC
  oled.power(false);
#if NESSO
  board::keepGrove = sens::m.mhz;
#endif
  board::sleepPins();
#if !NESSO
  board::vext(false);
#endif
#endif
#if MD_WIFI
  if (!woke) {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
  }
#endif
  esp_sleep_enable_timer_wakeup((uint64_t)sec * 1000000ULL);
  deepWakePin();
#if SOC_PM_SUPPORT_EXT0_WAKEUP
  if (MD_BTN >= 0 && esp_sleep_is_valid_wakeup_gpio((gpio_num_t)MD_BTN)) esp_sleep_enable_ext0_wakeup((gpio_num_t)MD_BTN, 0);
#endif
  esp_deep_sleep_start();
#else
  (void)woke;
#endif
}

static void bleSleepCycle(bool woke) {
#if BLE_SLEEP
  uint32_t t0 = millis();
#if NESSO
  if (woke) oled.power(false);  // kurze Runde ohne Display
#endif
  if (woke)  // Sensoren einschwingen lassen (Lagesensor, Feinstaub, CO₂ … mit ihren Höchstzeiten)
    while ((millis() - t0 < 1200 || !sens::heavyReady()) && millis() - t0 < 60000) {
      sens::tick();
      delay(10);
    }
  if (!ble::cBth) ble::cBth = 1;  // ohne BTHome ergibt der Betrieb keinen Sinn: dann offen senden
  if (!ble::used()) {
    String k0 = ble::cBthKey;
    ble::begin(cName.length() ? cName : host, true, false, millis());
    if (ble::cBthKey != k0) store("bthkey", ble::cBthKey);
  }
  readLive();  // packt die Werte auch ins BTHome-Paket
  ble::burst(1500);
  uint32_t iv = (uint32_t)cInterval, awake = (millis() - t0) / 1000;
  if (!woke) awake = 0;
  uint32_t sec = iv > awake + 5 ? iv - awake : 5;
  sens::sleepAll();  // 1.18.35: alle Sensoren in den Ruhemodus
  mdcfg::out.printf("Bluetooth-Akkubetrieb: Tiefschlaf fuer %u s\n", (unsigned)sec);
  mdcfg::out.flush();
#if HELTEC
  oled.power(false);
#if NESSO
  board::keepGrove = sens::m.mhz;
#endif
  board::sleepPins();
#if !NESSO
  board::vext(false);
#endif
#endif
#if MD_WIFI
  if (!woke) {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
  }
#endif
  esp_sleep_enable_timer_wakeup((uint64_t)sec * 1000000ULL);
  deepWakePin();
#if SOC_PM_SUPPORT_EXT0_WAKEUP
  if (MD_BTN >= 0 && esp_sleep_is_valid_wakeup_gpio((gpio_num_t)MD_BTN)) esp_sleep_enable_ext0_wakeup((gpio_num_t)MD_BTN, 0);
#endif
  esp_deep_sleep_start();
#else
  (void)woke;
#endif
}

// Akkubetrieb: nach dem Senden schlafen. Vom Zeitgeber geweckt gleich wieder; nach dem Einschalten oder einem
// Tastendruck bleibt das Gerät 5 Minuten wach (Weboberfläche), solange sie benutzt wird auch länger.
static void deepTick() {
#if MD_DEEP
  static uint32_t sentAt = 0;
  if (!deepOk() || restartAt || reportSoon) return;
  bool timer = pwrTimerWake();
  if (webAt && millis() - webAt < 120000UL) return;
  if (!timer && millis() < 300000UL) return;
  bool sent = lastSend != 0 && lastSend != sentAt;
  // kein WLAN / machsdir.io nicht erreichbar: trotzdem schlafen (plus Wartezeit für Feinstaub/CO₂/GPS dieser Runde)
  bool giveUp = millis() > (timer ? 40000UL + sens::heavyWaitMs() : 360000UL);
  if (!sent && !giveUp) return;
  if (sent && buf::count && lastCode == 200) return;  // erst Gepuffertes nachsenden
  sentAt = lastSend;
  uint32_t iv = (uint32_t)cInterval, awake = millis() / 1000;
  uint32_t sec = iv > awake + 5 ? iv - awake : 5;
  if (!sent || lastCode != 200) sec = iv < 300 ? 300 : iv;  // Fehler: frühestens in 5 Min. wieder versuchen
  sens::sleepAll();  // 1.18.35: alle Sensoren in den Ruhemodus (vorher nur Lüfter aus, CO₂-Messung anhalten)
  mdcfg::out.printf("Akkubetrieb: Tiefschlaf fuer %u s\n", (unsigned)sec);
  mdcfg::out.flush();
#if HELTEC
  oled.power(false);
  board::sleepPins();
#if !NESSO
  board::vext(false);
#endif
#endif
#if defined(MD_NESSO)
  if (!sens::m.mhz) md_x_wr(0x05, md_x_rd(0x05) & (uint8_t)~0x04);  // 5 V der Grove-Buchse aus (MH-Z19 braucht Vorheizen: an lassen)
#endif
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  esp_sleep_enable_timer_wakeup((uint64_t)sec * 1000000ULL);
  deepWakePin();
#if SOC_PM_SUPPORT_EXT0_WAKEUP
  if (MD_BTN >= 0 && esp_sleep_is_valid_wakeup_gpio((gpio_num_t)MD_BTN)) esp_sleep_enable_ext0_wakeup((gpio_num_t)MD_BTN, 0);
#endif
  esp_deep_sleep_start();
#endif
}

static void loopBody();
void loop() {
  gTake();
  loopBody();
  gGive();
}
static void loopBody() {
  mdcfg::poll();
#if MD_WIFI
  if (apOn && !(apHs && cHs == 2)) dns.processNextRequest();
  webTick();
  if (webOn) web.handleClient();
#if defined(ARDUINO_ARCH_RP2040)
  MDNS.update();
#endif
  wifiLoop();
#if MD_WIFI
  timeFallback();
#endif
  hsLoop();
  improv::loop(millis());
  act::loop(millis());
  if (act::failsafe(millis())) mdcfg::out.println("Aktoren: Verbindung verloren – Ausgaenge sicher abgeschaltet");
#if !MQ_TASK
  mqttLoop();
#endif
  actPoll();
  actFlush();
#if HELTEC
  actPollPeers();
#endif
  claimLoop();
#endif

  ble::loop(millis(), scan::active());
  if (restartAt && (int32_t)(millis() - restartAt) >= 0) md_restart();  // übernommene Einstellungen
  // Werkseinstellungen: Taste 6 s halten (kurz drücken weckt das Display)
  if (buttonDown()) {
    if (!btnAt) {
      btnAt = millis();
#if HELTEC
      disp::button(millis());  // weckt auch in einer Messrunde aus dem Tiefschlaf
#endif
      wakeDisplay();
#if MD_WIFI
      webWakeAt = millis();  // Weboberfläche für 10 Minuten öffnen
#endif
      ble::authorize(cName.length() ? cName : host, millis());  // Einrichtung per Handy für 2 Minuten öffnen
    }
    if (millis() - btnAt > 6000) factoryReset();
  } else {
    // 1.18.24: Bluetooth-Speicher freigegeben – Taste 2 bis 6 s halten startet neu mit Einrichtung per Handy (2 Min.)
    if (btnAt && millis() - btnAt >= 2000 && ble::memFreed && ble::setupRestart()) {
      mdcfg::out.println("Einrichtung per Handy: Neustart mit Bluetooth");
      restartSoon();
    }
    btnAt = 0;
  }

#if HELTEC
  // Automatisch: ohne Internet (WLAN seit 90 s weg oder machsdir.io zweimal nicht erreicht) eigene Werte per Funk
  if (lora::cMode == lora::AUTO) {
    bool conn = WiFi.status() == WL_CONNECTED;
    bool was = lora::autoSend;
    // ohne eingetragenes WLAN sofort Funk (sonst erst nach 90 s ohne Verbindung)
    lora::autoSend = (conn && netFails >= 2) || (!conn && (!anySaved() || (staLostAt && millis() - staLostAt > 90000)));
    if (was != lora::autoSend) mdcfg::out.printf("Weg ins Internet: %s\n", lora::autoSend ? "LoRa-Funkstrecke" : "WLAN");
  }
  lora::loop(cInterval);
  // 1.18.36: Sender auf Akku – nach dem Einrichtungsfenster (5 Min., 2 Min. ohne Weboberfläche) und dem ersten
  // Funken schlafen; vorher 3 s zuhören, ob der Empfänger Einstellungen schickt
  if (lora::cMode == lora::SENDER && act::n == 0 && lora::ok && lora::keys.ok && !lora::pairMode && lora::lastData
      && millis() - lora::lastData > 3000 && millis() > 300000UL && millis() - webAt > 120000UL && !restartAt && loraSleepOn()) {
    uint32_t iv = (uint32_t)cInterval, since = (millis() - lora::lastData) / 1000;
    loraSleep(iv > since + 30 ? iv - since : 30);
  }
  if (lw::cMode == lw::ONLY) {
    lw::loop(cInterval, scan::sensors());
    if (lw::upCount != lwSeen) {  // gesendet: Statuszeile
      lwSeen = lw::upCount;
      lastPath = "lorawan"; lastCode = 200; lastMsg = ""; lastSend = millis();
    }
    // Tiefschlaf: nach dem Einrichtungsfenster (5 Min., 2 Min. ohne Zugriff auf die Weboberfläche) und erster Nachricht
    // 1.18.32: nicht mit Ausgängen – im Tiefschlaf fielen Relais/Dimmer ab, und Schaltbefehle kämen nie an
    if ((lw::cSleep || cPwr == 2 || lwAutoSleep()) && act::n == 0 && lw::joined && lw::dataCount && millis() > 300000UL && millis() - webAt > 120000UL && millis() - lw::lastUp > 3000) {
      mdcfg::out.println("LoRaWAN: Tiefschlaf");
      uint32_t iv = (uint32_t)cInterval < lw::minIntervalS() ? lw::minIntervalS() : (uint32_t)cInterval;
      // Bis zur nächsten fälligen Messung schlafen – gerechnet ab dem letzten Paket, nicht ab jetzt (1.18.20).
      // Sonst kamen nach dem 5-Minuten-Wachfenster bis zu 15 statt 10 Minuten Abstand zustande.
      uint32_t since = (millis() - lw::lastUp) / 1000;
#if NESSO
      board::keepGrove = sens::m.mhz;  // MH-Z19 braucht die 5 V zum Vorheizen
#endif
      oled.power(false);  // 1.18.32: Display schlafen legen (Nesso: sonst lief der Treiber die ganze Nacht)
      sens::sleepAll();   // 1.18.35: Sensoren in den Ruhemodus (vorher liefen sie im LoRaWAN-Tiefschlaf weiter)
      lwAutoSlept = !lw::cSleep && cPwr != 2;
      lw::sleep(iv > since + 30 ? iv - since : 30);
    }
  } else if (lw::cMode == lw::FALLBACK && lw::wantData && lwFallbackNow()) {
    lw::wantData = false;
    lwReport();
  }
  forwardLoop();
  if (lora::inboxN != lastInbox) {  // neue Kurznachricht: Display wecken
    lastInbox = lora::inboxN;
    wakeDisplay();
  }
  // Sender/Repeater (und Automatisch ohne Internet) melden über Funk statt über WLAN; „nur LoRaWAN“ sendet selbst (lw::loop)
  bool viaLora = lora::sending() || lw::cMode == lw::ONLY;
#else
  bool viaLora = false;
#endif
#if HELTEC
  // Aktor geschaltet (Befehl über Funk, Taste, Impulsende): Zustand funken – frühestens 2 s nach dem letzten Rahmen
  if (viaLora && loraActDue && lora::ok && millis() - lora::lastData > 2000) {
    loraActDue = false;
    readLive();
    lora::wantData = true;
  }
#endif
  // Bewegung/Tür sofort melden (höchstens alle 3 s)
  if (scan::sensors() && sens::changed() && millis() - lastEvent > 3000) {
    lastEvent = millis();
#if MD_WIFI
    haNow = true;  // Home Assistant: gleich mit den neuen Werten
#endif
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
  bool ready = netUp() && cKey.length();
#else
  bool ready = true;
#endif
  // Akkubetrieb, vom Zeitgeber geweckt: gleich senden (nur kurz einschwingen lassen) statt 8 s zu warten
  // Akkubetrieb: einmal zu Beginn CO₂/Feinstaub/GPS für diese Runde wecken oder schlafen lassen (1.18.12)
  static bool heavyInit = false;
  if (!heavyInit) {
    heavyInit = true;
    if (deepOk()) {
      sens::skipHeavy = pwrEventWake();  // vom Melder geweckt: nur schnell melden
      sens::heavyStart();
    }
  }
  bool quick = pwrTimerWake() && deepOk();
  bool due = lastSend == 0 ? millis() > (quick ? 1500UL : 8000UL) && (!quick || sens::heavyReady()) : millis() - lastSend > (uint32_t)cInterval * 1000;
#if HELTEC
  // „Nur LoRaWAN“: das Intervall plant lw::loop – hier nicht zusätzlich senden (sonst zwei Pakete pro Intervall).
  // Melder-Ereignisse und „Jetzt senden“ gehen weiter sofort über report().
  if (lw::cMode == lw::ONLY) due = reportSoon = false;
#endif
  if (ready && !viaLora && scan::sensors() && (due || reportSoon)) {
    bool regular = due && !(lastSend == 0 && pwrEventWake());  // Melder-Bericht zählt nicht als Messrunde
    reportSoon = false;
    report();
    if (regular) sens::nextCycle();
  }
#if MD_WIFI
  // Kein WLAN und kein Funkweg: Messungen im Intervall puffern
  if (!ready && !viaLora && scan::sensors() && cKey.length() && due) report();
#if HELTEC
  // Ersatzweg LoRaWAN: auch ohne Geräteschlüssel/WLAN im Intervall über LoRaWAN melden
  if (!ready && scan::sensors() && due && lwFallbackNow() && !cKey.length()) report();
#endif
  // Automatisch über Funk, aber WLAN da: alle 5 Min. prüfen, ob machsdir.io wieder erreichbar ist
  if (ready && viaLora && lora_auto() && millis() - lastSend > 300000) report();
  // Uhr gestellt? Dann gepufferte Messungen nachsenden (alle 3 s eine)
  if (!timeOkAt && time(nullptr) > 1700000000) timeOkAt = millis();
  if (ready && buf::count && lastCode == 200 && millis() - bufAt > 3000) sendBuffered();
#endif
  scan::stable();
  powerTick();
  deepTick();
#if BLE_SLEEP
  // Akkubetrieb nur Bluetooth: nach dem Einschalten 5 Min. Weboberfläche (und ein Bericht über WLAN), dann schlafen
  if (cPwr == 3 && !restartAt && millis() > 300000UL && (!webAt || millis() - webAt > 120000UL)) bleSleepCycle(false);
#endif
#if MD_ZB
  zbTick();
#endif
#if MD_ZB == 1
  {  // Zigbee-Sender ohne Akkubetrieb: Werte im Intervall an den Empfänger funken
    static uint32_t zbAt = 0;
    if (zb::ok && zb::cMode && cPwr != 4 && Zigbee.connected() && (!zbAt || millis() - zbAt > (uint32_t)cInterval * 1000UL)) {
      zbAt = millis();
      int k = zb::sendAll();
      lastPath = "zigbee";
      lastCode = k ? 200 : -5;
      lastMsg = k ? String("") : String("zigbee");
      lastSend = millis();
    }
  }
#elif MD_ZB == 2
  zb::loop();
  zbForwardLoop();
#endif
#if ZB_SLEEP
  // Akkubetrieb nur Zigbee: nach dem Einschalten 5 Min. Weboberfläche (Kopplung, Einstellungen), dann schlafen
  if (cPwr == 4 && zb::cMode && !restartAt && millis() > 300000UL && (!webAt || millis() - webAt > 120000UL)) zbSleepCycle(false);
#endif
#if MD_WIFI
  // Funk-Scanner: Bluetooth-Suche läuft im Hintergrund, Bericht alle 30 s (oder wie machsdir.io es vorgibt)
  if (scan::active() && scan::loop(ready, apOn)) scanReport();
#endif
  delay(5);
}
