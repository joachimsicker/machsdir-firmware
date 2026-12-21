// Copyright (c) 2026 Joachim Sicker – machsdir.io · MIT-Lizenz (siehe LICENSE) · Hinweis auf machsdir.io bei Weitergabe bitte erhalten
// Bluetooth (ab Firmware 1.17) mit NimBLE – deutlich schlanker als der Bluedroid-Stack des ESP32-Cores (~50 KB RAM weniger).
//   1. Einrichtung per Handy (Improv über BLE, https://www.improv-wifi.com/ble/): WLAN-Daten im Browser (Chrome, Web
//      Bluetooth) oder in Home Assistant eingeben. Offen 5 Minuten nach dem Start, solange kein WLAN eingetragen ist,
//      sonst 2 Minuten nach einem Tastendruck – niemand in Reichweite kann so heimlich umkonfigurieren.
//   2. Eigene Messwerte als BTHome v2 (https://bthome.io) senden – Home Assistant, Shelly-Gateways oder ein anderes
//      machsdir.io-Gerät mit Funk-Scanner empfangen sie ohne WLAN und ohne Kopplung. Optional AES-CCM-verschlüsselt.
//   3. Gemeinsame Grundlage für den Funk-Scanner (scan.h).
// Braucht die Bibliothek NimBLE-Arduino (2.x). Mit -DMD_NO_NIMBLE (oder auf Chips ohne Bluetooth) ist MD_BLE 0 – dann der alte Scanner.
// Gemeinsame Datei: tools/firmware/common → tools/dev/sync-firmware.sh kopiert sie in die Sketches.
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include "improv.h"

#if defined(ARDUINO_ARCH_ESP32)
#include "soc/soc_caps.h"
#endif
#define MD_BLE 0
#if defined(ARDUINO_ARCH_ESP32) && defined(SOC_BLE_SUPPORTED) && !defined(MD_NO_NIMBLE)
// Ohne __has_include: arduino-cli findet Bibliotheken nur über echte #include-Zeilen. NimBLE-Arduino ist damit Pflicht
// (Arduino IDE: Bibliothek „NimBLE-Arduino“ installieren); wer sie nicht will, baut mit -DMD_NO_NIMBLE (alter Scanner).
#if SOC_BLE_SUPPORTED
#undef MD_BLE
#define MD_BLE 1
#include <NimBLEDevice.h>
#include <mbedtls/ccm.h>
#include <Preferences.h>
#include <esp_bt.h>
#endif
#endif

namespace ble {

static bool cImprov = true;   // Einrichtung per Handy erlauben
static int cBth = 0;          // BTHome: 0 aus, 1 offen, 2 verschlüsselt
static String cBthKey = "";   // Schlüssel (32 Hex-Zeichen) – wird auf dem Gerät erzeugt, nur in der Weboberfläche sichtbar

static bool started = false;
static uint32_t impUntil = 0;   // Improv offen bis (millis), 0 = zu
static String lastErr = "";

static bool impOpen(uint32_t now) { return impUntil && (int32_t)(impUntil - now) > 0; }
static bool used() { return MD_BLE && started; }

// Neuen Schlüssel erzeugen (16 Byte Zufall → 32 Hex-Zeichen)
static String newKey() {
  String k;
  for (int i = 0; i < 16; i++) {
#if defined(ARDUINO_ARCH_ESP32)
    uint8_t b = (uint8_t)esp_random();
#else
    uint8_t b = (uint8_t)random(256);
#endif
    char h[3];
    snprintf(h, sizeof h, "%02x", b);
    k += h;
  }
  return k;
}

#if MD_BLE
static const char* IMP_SVC = "00467768-6228-2272-4663-277478268000";
static const char* IMP_STATE = "00467768-6228-2272-4663-277478268001";
static const char* IMP_ERR = "00467768-6228-2272-4663-277478268002";
static const char* IMP_RPC = "00467768-6228-2272-4663-277478268003";
static const char* IMP_RES = "00467768-6228-2272-4663-277478268004";
static const char* IMP_CAP = "00467768-6228-2272-4663-277478268005";
enum : uint8_t { S_AUTH_REQ = 1, S_AUTHORIZED = 2, S_PROVISIONING = 3, S_PROVISIONED = 4 };
enum : uint8_t { E_NONE = 0, E_BAD = 1, E_UNKNOWN = 2, E_CONNECT = 3, E_NOT_AUTH = 4 };

static NimBLEServer* server = nullptr;
static NimBLECharacteristic *chState = nullptr, *chErr = nullptr, *chRes = nullptr;
static bool gatt = false;          // Improv-Dienst angelegt
static uint8_t impState = 0;
static volatile bool rpcNew = false;  // RPC aus dem Bluetooth-Task – ausgewertet in loop()
static uint8_t rpcBuf[160];
static volatile size_t rpcLen = 0;
static bool waiting = false;
static uint32_t waitSince = 0;
static int advMode = -1;           // 0 nichts, 1 Improv, 2 BTHome
static uint8_t bth[31];            // BTHome-Dienstdaten (ohne UUID)
static size_t bthLen = 0;
RTC_DATA_ATTR static uint32_t bthCount = 0;  // Zähler für die Verschlüsselung (nie wiederholen; übersteht den Tiefschlaf)
static uint32_t bthSaved = 0;      // im Flash gemerkte Obergrenze (nach Stromausfall geht es dort weiter)
static bool bthDirty = false;

class RpcCb : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c, NimBLEConnInfo&) override {
    NimBLEAttValue v = c->getValue();
    size_t n = v.size() < sizeof rpcBuf ? v.size() : sizeof rpcBuf;
    memcpy(rpcBuf, v.data(), n);
    rpcLen = n;
    rpcNew = true;
  }
};
static RpcCb rpcCb;

static void setState(uint8_t s) {
  if (!chState || s == impState) return;
  impState = s;
  chState->setValue(&s, 1);
  chState->notify();
}
static void setErr(uint8_t e) {
  if (!chErr) return;
  chErr->setValue(&e, 1);
  chErr->notify();
}
// RPC-Ergebnis: Befehl | Länge | (Textlänge | Text)… | Prüfsumme
static void result(uint8_t cmd, const char* txt) {
  if (!chRes) return;
  uint8_t b[96];
  size_t n = 2;
  if (txt) {
    size_t l = strlen(txt);
    if (l > 80) l = 80;
    b[n++] = (uint8_t)l;
    memcpy(b + n, txt, l);
    n += l;
  }
  b[0] = cmd;
  b[1] = (uint8_t)(n - 2);
  uint8_t sum = 0;
  for (size_t i = 0; i < n; i++) sum += b[i];
  b[n++] = sum;
  chRes->setValue(b, n);
  chRes->notify();
}

static void gattBegin() {
  if (gatt) return;
  server = NimBLEDevice::createServer();
  NimBLEService* s = server->createService(IMP_SVC);
  chState = s->createCharacteristic(IMP_STATE, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY);
  chErr = s->createCharacteristic(IMP_ERR, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY);
  NimBLECharacteristic* rpc = s->createCharacteristic(IMP_RPC, NIMBLE_PROPERTY::WRITE);
  rpc->setCallbacks(&rpcCb);
  chRes = s->createCharacteristic(IMP_RES, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY);
  NimBLECharacteristic* cap = s->createCharacteristic(IMP_CAP, NIMBLE_PROPERTY::READ);
  uint8_t c0 = 0;  // keine „Identify“-Funktion
  cap->setValue(&c0, 1);
  uint8_t e0 = 0;
  chErr->setValue(&e0, 1);
  server->start();
  server->advertiseOnDisconnect(false);  // Werbung steuert loop()
  gatt = true;
}

// Werbung umschalten: Improv (verbindbar) oder BTHome (nur senden)
static void advertise(int mode) {
  NimBLEAdvertising* a = NimBLEDevice::getAdvertising();
  if (mode == advMode && !(mode == 2 && bthDirty)) return;
  a->stop();
  advMode = mode;
  bthDirty = false;
  if (mode == 0) return;
  NimBLEAdvertisementData d;
  d.setFlags(BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP);
  if (mode == 1) {
    d.addServiceUUID(NimBLEUUID(IMP_SVC));
    uint8_t sd[6] = {impState, 0, 0, 0, 0, 0};
    d.setServiceData(NimBLEUUID((uint16_t)0x4677), sd, sizeof sd);
    a->setConnectableMode(BLE_GAP_CONN_MODE_UND);
    a->setMinInterval(160);  // 100 ms
    a->setMaxInterval(320);
  } else {
    d.setServiceData(NimBLEUUID((uint16_t)0xFCD2), bth, bthLen);
    a->setConnectableMode(BLE_GAP_CONN_MODE_NON);
    a->setMinInterval(1600);  // 1 s – sparsam, reicht für Messwerte
    a->setMaxInterval(2400);
  }
  a->setAdvertisementData(d);
  a->start();
}

static void handleRpc(uint32_t now) {
  uint8_t b[160];
  size_t n = rpcLen;
  memcpy(b, rpcBuf, n);
  rpcNew = false;
  if (n < 3 || b[1] + 3u > n) { setErr(E_BAD); return; }
  uint8_t sum = 0;
  for (size_t i = 0; i < 2u + b[1]; i++) sum += b[i];
  if (sum != b[2 + b[1]]) { setErr(E_BAD); return; }
  if (b[0] != 1) { setErr(E_UNKNOWN); return; }   // nur „WLAN-Daten senden“
  if (!impOpen(now)) { setErr(E_NOT_AUTH); return; }
  const uint8_t* p = b + 2;
  size_t pl = b[1];
  if (pl < 1 || p[0] > 32 || p[0] + 1u > pl) { setErr(E_BAD); return; }
  char ssid[33], pass[65];
  size_t sl = p[0];
  memcpy(ssid, p + 1, sl);
  ssid[sl] = 0;
  size_t pi = 1 + sl, ps = pi < pl ? p[pi] : 0;
  if (ps > 64 || pi + 1 + ps > pl) ps = 0;
  if (ps) memcpy(pass, p + pi + 1, ps);
  pass[ps] = 0;
  setErr(E_NONE);
  setState(S_PROVISIONING);
  waiting = true;
  waitSince = now;
  if (improv::wifi) improv::wifi(ssid, pass);  // gleiche Übernahme wie Improv über USB
}

// ---- BTHome v2 ----
struct Obj { uint8_t id; const char* key; float factor; uint8_t bytes; bool sign; };
// Nach Objekt-ID sortiert (BTHome verlangt aufsteigende Reihenfolge)
static const Obj OBJS[] = {
    {0x02, "temperature", 100, 2, true},  {0x03, "humidity", 100, 2, false},   {0x04, "pressure", 100, 3, false},
    {0x05, "illuminance", 100, 3, false}, {0x06, "weight", 100, 2, false},     {0x0A, "energy", 1000, 3, false},
    {0x0B, "power", 100, 3, false},       {0x0C, "voltage", 1000, 2, false},   {0x0D, "pm25", 1, 2, false},
    {0x0E, "pm10", 1, 2, false},          {0x11, "open", 1, 1, false},         {0x12, "co2", 1, 2, false},
    {0x13, "tvoc", 1, 2, false},          {0x14, "moisture", 100, 2, false},   {0x21, "motion", 1, 1, false},
    {0x40, "distance", 10, 2, false},     {0x43, "current", 1000, 2, false},
};

static bool keyBytes(uint8_t* k) {
  if (cBthKey.length() != 32) return false;
  for (int i = 0; i < 16; i++) {
    char h[3] = {cBthKey[2 * i], cBthKey[2 * i + 1], 0};
    char* e;
    k[i] = (uint8_t)strtol(h, &e, 16);
    if (*e) return false;
  }
  return true;
}

// Messwerte (liveJson der .ino: {"bme280:0":{"temperature":20.5,…},…}) in ein BTHome-Paket packen
static void values(const String& json, int bat = -1) {
  if (!started || !cBth) return;
  JsonDocument d;
  if (deserializeJson(d, json)) return;
  bool enc = cBth == 2;
  size_t room = enc ? 23 - 1 - 8 : 23 - 1;  // 31 − Flags (3) − Kopf Dienstdaten (4) − Geräteinfo (1) [− Zähler + MIC]
  uint8_t obj[24];
  size_t n = 0;
  if (bat >= 0 && bat <= 100) {  // 1.18.21: Akkustand (Objekt 0x01) – zuerst, BTHome will aufsteigende IDs
    obj[n++] = 0x01;
    obj[n++] = (uint8_t)bat;
  }
  for (const Obj& o : OBJS) {
    bool found = false;
    float f = 0;
    for (JsonPair m : d.as<JsonObject>()) {  // erster Sensor mit diesem Wert
      auto x = m.value()[o.key];
      if (x.is<bool>()) { f = x.as<bool>() ? 1 : 0; found = true; break; }
      if (x.is<float>()) { f = x.as<float>(); found = true; break; }
    }
    if (!found || n + 1 + o.bytes > room) continue;
    long x = lroundf(f * o.factor);
    if (!o.sign && x < 0) x = 0;
    obj[n++] = o.id;
    for (int i = 0; i < o.bytes; i++) obj[n++] = (uint8_t)((uint32_t)x >> (8 * i));  // Little Endian
  }
  if (!n) return;
  if (!enc) {
    bth[0] = 0x40;  // BTHome v2, unverschlüsselt
    memcpy(bth + 1, obj, n);
    bthLen = 1 + n;
  } else {
    uint8_t key[16];
    if (!keyBytes(key)) return;
    uint8_t mac[6];
    const uint8_t* nm = NimBLEDevice::getAddress().getVal();  // Little Endian
    for (int i = 0; i < 6; i++) mac[i] = nm[5 - i];
    // Zähler muss immer steigen (Empfänger verwerfen sonst Wiederholungen): im Flash nur alle 1000 Pakete eine Obergrenze
    if (!bthSaved || bthCount + 1 >= bthSaved) {
      Preferences p;
      if (p.begin("mdble", false)) {
        uint32_t s = p.getUInt("cnt", 0);
        if (bthCount < s) bthCount = s;  // nach Stromausfall: hinter allem weitermachen, was schon gesendet sein kann
        bthSaved = bthCount + 1000;
        p.putUInt("cnt", bthSaved);
        p.end();
      }
    }
    bthCount++;
    uint8_t cnt[4] = {(uint8_t)bthCount, (uint8_t)(bthCount >> 8), (uint8_t)(bthCount >> 16), (uint8_t)(bthCount >> 24)};
    uint8_t nonce[13];
    memcpy(nonce, mac, 6);
    nonce[6] = 0xD2;
    nonce[7] = 0xFC;
    nonce[8] = 0x41;
    memcpy(nonce + 9, cnt, 4);
    uint8_t out[24], tag[4];
    mbedtls_ccm_context c;
    mbedtls_ccm_init(&c);
    int r = mbedtls_ccm_setkey(&c, MBEDTLS_CIPHER_ID_AES, key, 128);
    if (!r) r = mbedtls_ccm_encrypt_and_tag(&c, n, nonce, sizeof nonce, nullptr, 0, obj, out, tag, 4);
    mbedtls_ccm_free(&c);
    if (r) { lastErr = "BTHome: Verschlüsselung fehlgeschlagen"; return; }
    bth[0] = 0x41;  // BTHome v2, verschlüsselt
    memcpy(bth + 1, out, n);
    memcpy(bth + 1 + n, cnt, 4);
    memcpy(bth + 5 + n, tag, 4);
    bthLen = 9 + n;
  }
  bthDirty = true;
}
// Akkubetrieb „nur Bluetooth“ (1.18.21): die Werte kurz und dicht senden (alle 100 ms), dann Funk aus.
// Ein Funk-Scanner (machsdir.io-Gerät), Home Assistant oder ein Shelly-Gateway hört dauernd zu und reicht weiter.
static void burst(uint32_t ms) {
  if (!started || !bthLen) return;
  NimBLEAdvertising* a = NimBLEDevice::getAdvertising();
  a->stop();
  NimBLEAdvertisementData d;
  d.setFlags(BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP);
  d.setServiceData(NimBLEUUID((uint16_t)0xFCD2), bth, bthLen);
  a->setConnectableMode(BLE_GAP_CONN_MODE_NON);
  a->setMinInterval(160);  // 100 ms
  a->setMaxInterval(192);
  a->setAdvertisementData(d);
  a->start();
  delay(ms);
  a->stop();
  advMode = -1;
  bthDirty = false;
}
#else
static void values(const String&, int = -1) {}
static void burst(uint32_t) {}
#endif

/** Beim Start: Bluetooth nur, wenn etwas es braucht (Scanner, BTHome oder Einrichtung ohne WLAN). */
static void begin(const String& name, bool haveWifi, bool scanner, uint32_t now) {
#if MD_BLE
  if (cImprov && !haveWifi) impUntil = now + 300000;  // 5 Minuten Einrichtung per Handy
  if (cBth == 2 && cBthKey.length() != 32) cBthKey = newKey();  // Aufrufer speichert ihn (keyNew)
  {  // 1.18.24: per Taste angeforderte Einrichtung – nach dem Neustart 2 Minuten offen
    Preferences p;
    if (p.begin("mdble", false)) {
      if (p.getBool("imp", false)) {
        p.remove("imp");
        if (cImprov) impUntil = now + 120000;
      }
      p.end();
    }
  }
  if (!(scanner || cBth || impOpen(now))) return;
  NimBLEDevice::init(name.c_str());
  started = true;
  if (impOpen(now)) gattBegin();
#else
  (void)name; (void)haveWifi; (void)scanner; (void)now;
#endif
}
static bool memFreed = false;  // Bluetooth-Speicher an den Heap zurückgegeben – bis zum Neustart kein Bluetooth
/** Bluetooth läuft nach dem Start nicht (kein BTHome, kein Scanner, Einrichtung per Handy gerade nicht offen):
 *  Speicher des Bluetooth-Teils freigeben (1.18.24 automatisch). Die Einrichtung per Handy holt sich die Taste dann
 *  über einen kurzen Neustart (setupRestart). Nur einmal nach dem Start aufrufen. */
static bool freeMem() {
#if MD_BLE && defined(CONFIG_BT_ENABLED)
  if (started || cBth || memFreed) return false;
  memFreed = esp_bt_mem_release(ESP_BT_MODE_BTDM) == ESP_OK;
  return memFreed;
#else
  return false;
#endif
}
/** Speicher ist freigegeben: Einrichtung per Handy für den nächsten Start vormerken (Aufrufer startet neu). */
static bool setupRestart() {
#if MD_BLE
  if (!cImprov || !memFreed) return false;
  Preferences p;
  if (!p.begin("mdble", false)) return false;
  p.putBool("imp", true);
  p.end();
  return true;
#else
  return false;
#endif
}
/** Taste gedrückt: Einrichtung per Handy 2 Minuten öffnen. */
static void authorize(const String& name, uint32_t now) {
#if MD_BLE
  if (!cImprov || memFreed) return;
  if (!started) {
    NimBLEDevice::init(name.c_str());
    started = true;
  }
  impUntil = now + 120000;
  gattBegin();
#else
  (void)name; (void)now;
#endif
}

/** In loop(): Einrichtung auswerten, Werbung umschalten, Bluetooth abschalten, wenn nichts es mehr braucht. */
static void loop(uint32_t now, bool scanner) {
#if MD_BLE
  if (!started) return;
  bool open = impOpen(now);
  if (!open && impUntil) impUntil = 0;
  if (gatt) {
    if (rpcNew) handleRpc(now);
    bool prov = improv::provisioned && improv::provisioned();
    if (waiting) {
      if (prov) {
        waiting = false;
        setState(S_PROVISIONED);
        result(1, improv::url ? improv::url() : nullptr);
      } else if (now - waitSince > 30000) {
        waiting = false;
        setErr(E_CONNECT);
        setState(open ? S_AUTHORIZED : S_AUTH_REQ);
      }
    } else {
      setState(prov ? S_PROVISIONED : open ? S_AUTHORIZED : S_AUTH_REQ);
    }
  }
  advertise(open ? 1 : (cBth && bthLen ? 2 : 0));
  // Nichts braucht Bluetooth mehr (Einrichtung vorbei, kein Scanner, kein BTHome): Speicher freigeben
  if (!open && !scanner && !cBth && !waiting) {
    NimBLEDevice::deinit(true);
    started = false;
    gatt = false;
    server = nullptr;
    chState = chErr = chRes = nullptr;
    advMode = -1;
    impState = 0;
  }
#else
  (void)now; (void)scanner;
#endif
}

/** Zustand für die Weboberfläche */
static void state(JsonObject o, uint32_t now, bool local) {
  o["avail"] = (bool)MD_BLE;
  o["on"] = used();
  o["imp"] = cImprov;
  o["imp_open"] = impOpen(now) ? (uint32_t)((impUntil - now) / 1000) : 0;
  o["bth"] = cBth;
  if (local && cBth == 2) o["key"] = cBthKey;
#if MD_BLE
  if (local && started) o["mac"] = String(NimBLEDevice::getAddress().toString().c_str());
#endif
  if (lastErr.length()) o["err"] = lastErr;
}

}  // namespace ble
