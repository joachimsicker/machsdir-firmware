// Copyright (c) 2026 Joachim Sicker – machsdir.io · MIT-Lizenz (siehe LICENSE) · Hinweis auf machsdir.io bei Weitergabe bitte erhalten
// LoRaWAN für Heltec WiFi LoRa 32 V3/V4 (RadioLib LoRaWANNode, LoRaWAN 1.0.4, OTAA).
// Betriebsarten (cMode):  0 = aus · 1 = nur LoRaWAN (WLAN nur zur Einrichtung) · 2 = WLAN bevorzugt, LoRaWAN als Ersatzweg
//   Daten im machsdir.io-Format (mdp.h, Port 11), Status auf Port 12, Befehle per Downlink auf Port 13.
//   Die Sitzung wird gesichert (Zähler im Flash, bei Tiefschlaf im RTC-Speicher) – kein neues Anmelden nach jedem Neustart.
//   Fair Use: Sendezeit je Nachricht wird gemessen; das Intervall wird so verlängert, dass höchstens LW_AIRTIME_DAY ms pro Tag
//   gesendet werden (TTN: 30 s). Die gesetzliche Sendezeit (z. B. 1 % in EU868) hält RadioLib zusätzlich ein.
// Die machsdir.io-Funkstrecke (lora.h) ist dabei aus – beide teilen sich das Funkmodul.
#pragma once
#include <RadioLib.h>
#include <Preferences.h>
#include <esp_sleep.h>
#include "mdp.h"

#ifndef LW_AIRTIME_DAY
#define LW_AIRTIME_DAY 30000UL
#endif

namespace lw {

enum Mode { OFF = 0, ONLY = 1, FALLBACK = 2 };

// ---------- Einstellungen (in FIELDS der .ino) ----------
static int cMode = OFF;
static String cDev = "";    // DevEUI, 16 Hex (leer = aus der Chipnummer)
static String cJoin = "";   // JoinEUI/AppEUI, 16 Hex (leer = 0000000000000000)
static String cKey = "";    // AppKey, 32 Hex (geheim)
static int cSleep = 0;      // 1 = Tiefschlaf zwischen den Messungen (nur „nur LoRaWAN“)
static int cAdr = 1;        // automatische Datenrate
static int cSf = 0;         // fester Spreizfaktor 7…12 (1.18.15) – 0 = automatisch (ADR wie cAdr)
static int cDbm = 0;        // Sendeleistung in dBm an der Antenne (1.18.15) – 0 = höchste erlaubte

static LoRaWANNode* node = nullptr;
static SX1262* rad = nullptr;
static String region = "";
static const LoRaWANBand_t* band = nullptr;
static uint8_t subBand = 0;
static uint64_t devEui = 0, joinEui = 0;
static uint8_t appKey[16];
static bool keyOk = false, joined = false, began = false;
static String lastErr = "";
static int lastState = 0;
static uint32_t upCount = 0, downCount = 0, joinTries = 0;
static uint32_t lastUp = 0, lastJoinTry = 0, lastStatus = 0;
static uint32_t lastToA = 0;   // ms der letzten Nachricht
static int lastRssi = 0;
static float lastSnr = 0;
static int nextFrom = 0;       // Rotation, wenn nicht alle Sensoren in eine Nachricht passen
static bool wantData = false, wantStatus = false;
static uint32_t dataCount = 0;  // seit dem Start gesendete Messwert-Pakete (Tiefschlaf erst danach – 1.18.19)

// Rückrufe der .ino
static String (*myValues)() = nullptr;     // eigene Messwerte (JSON)
static int (*myBattery)() = nullptr;       // mV (0 = kein Akku)
static String (*myActs)() = nullptr;       // 1.18.32: Zustand der Ausgänge (JSON {"name": an/aus bzw. 0–100})
static int (*myPct)() = nullptr;           // 1.18.32: Ladestand in % aus der Ladestandsanzeige (−1 = keine)
static void (*onInterval)(int s) = nullptr;
static void (*onAct)(int index, int value) = nullptr;
static void (*onActKey)(const String& key, int value) = nullptr;
static void (*onRestart)() = nullptr;
static const char* (*myFw)() = nullptr;
static const char* (*myBoard)() = nullptr;
static int (*myInterval)() = nullptr;
static int (*myPwr)() = nullptr;  // Strom-Modus (1.18.37) – geht im Status mit, damit machsdir.io ihn auch ohne WLAN kennt
// Zuletzt im Status gemeldet (über den Tiefschlaf): ändert sich Intervall oder Strom-Modus, geht gleich ein neuer Status raus
RTC_DATA_ATTR static int32_t rtcSentIv = -1;
RTC_DATA_ATTR static int8_t rtcSentPwr = -1;
static bool cfgChanged() { return (myInterval && myInterval() != rtcSentIv) || (myPwr && myPwr() != rtcSentPwr); }

// Sitzung über den Tiefschlaf retten
RTC_DATA_ATTR static uint8_t rtcSession[RADIOLIB_LORAWAN_SESSION_BUF_SIZE];
RTC_DATA_ATTR static bool rtcValid = false;
RTC_DATA_ATTR static uint32_t rtcBoots = 0;
RTC_DATA_ATTR static uint32_t rtcToA = 0;
// Sendezeit der letzten 24 Stunden (1.18.17): 24 Stundenfächer, überstehen den Tiefschlaf. Die Uhr des ESP32 läuft im
// Tiefschlaf weiter (ohne Internet ab dem Einschalten gezählt) – nach dem ersten Zeitabgleich beginnt die Zählung neu.
RTC_DATA_ATTR static uint32_t airMs[24];
RTC_DATA_ATTR static uint32_t airAt[24];
static int cFair = 1;  // TTN-Sendevorgaben (Fair Use, LW_AIRTIME_DAY pro Tag) einhalten – 0 = nur die gesetzlichen Grenzen
static uint32_t airHour() { return (uint32_t)(time(nullptr) / 3600) + 1; }  // +1: 0 heißt „Fach leer“
static uint32_t airUsed() {
  uint32_t h = airHour(), s = 0;
  for (int i = 0; i < 24; i++)
    if (airAt[i] && h - airAt[i] < 24) s += airMs[i];
  return s;
}
static void airAdd(uint32_t ms) {
  uint32_t h = airHour();
  int i = h % 24;
  if (airAt[i] != h) { airAt[i] = h; airMs[i] = 0; }
  airMs[i] += ms;
}

static const char* modeName(int m) { return m == ONLY ? "only" : m == FALLBACK ? "fallback" : "off"; }

static bool hex2bytes(const String& h, uint8_t* out, size_t n) {
  if (h.length() != n * 2) return false;
  for (size_t i = 0; i < n; i++) {
    char b[3] = {h[i * 2], h[i * 2 + 1], 0};
    if (!isxdigit((unsigned char)b[0]) || !isxdigit((unsigned char)b[1])) return false;
    out[i] = (uint8_t)strtoul(b, nullptr, 16);
  }
  return true;
}
static bool hex2u64(const String& h, uint64_t& v) {
  uint8_t b[8];
  if (!hex2bytes(h, b, 8)) return false;
  v = 0;
  for (int i = 0; i < 8; i++) v = (v << 8) | b[i];
  return true;
}
static String u64hex(uint64_t v) {
  char b[17];
  snprintf(b, sizeof b, "%08lX%08lX", (unsigned long)(v >> 32), (unsigned long)(v & 0xFFFFFFFFUL));
  return String(b);
}
// DevEUI aus der Chipnummer (MAC): EUI-64 = MAC[0..2] FF FE MAC[3..5] – machsdir.io erkennt daran das Gerät (machsdir-xxxxxx)
static uint64_t eui64(uint64_t mac) {
  uint8_t m[6];
  for (int i = 0; i < 6; i++) m[i] = (uint8_t)(mac >> (8 * i));
  uint8_t e[8] = {m[0], m[1], m[2], 0xFF, 0xFE, m[3], m[4], m[5]};
  uint64_t v = 0;
  for (int i = 0; i < 8; i++) v = (v << 8) | e[i];
  return v;
}
// Region der Weboberfläche → LoRaWAN-Frequenzplan (TTN nutzt in US915/AU915 Unterband 2)
static bool pickBand(const String& r) {
  subBand = 0;
  if (r == "EU868" || r == "UK868") band = &EU868;
  else if (r == "US915" || r == "CA915") { band = &US915; subBand = 2; }
  else if (r == "AU915") { band = &AU915; subBand = 2; }
  else if (r == "IN865") band = &IN865;
  else band = nullptr;
  return band != nullptr;
}

// Neuen AppKey erzeugen (Hex)
static String newKey() {
  String s;
  for (int i = 0; i < 16; i++) {
    char b[3];
    snprintf(b, sizeof b, "%02X", (uint8_t)(esp_random() & 0xFF));
    s += b;
  }
  return s;
}

static void saveNonces() {
  if (!node) return;
  Preferences p;
  p.begin("lwan", false);
  p.putBytes("nonces", node->getBufferNonces(), RADIOLIB_LORAWAN_NONCES_BUF_SIZE);
  p.end();
}
static void saveSession() {
  if (!node) return;
  memcpy(rtcSession, node->getBufferSession(), RADIOLIB_LORAWAN_SESSION_BUF_SIZE);
  rtcValid = true;
  Preferences p;  // auch im Flash: übersteht Stromausfall (Zähler dürfen nie zurückspringen)
  p.begin("lwan", false);
  p.putBytes("session", rtcSession, RADIOLIB_LORAWAN_SESSION_BUF_SIZE);
  p.end();
}
static void forget() {
  Preferences p;
  p.begin("lwan", false);
  p.clear();
  p.end();
  rtcValid = false;
  joined = false;
  if (node) node->clearSession();
}

// Start: Funkmodul (gemeinsam mit lora.h), Schlüssel prüfen, gesicherte Sitzung laden
// Spreizfaktor und Leistung setzen (1.18.15) – nach dem Wiederherstellen der Sitzung und nach dem Anmelden erneut,
// weil beides in der Sitzung gespeichert ist und sie sonst überschreibt
static int chipMax = 0;
static void applyRadio() {
  if (!node) return;
  int maxDbm = chipMax;
  node->setADR(cSf == 0 && cAdr != 0);
  if (cSf >= 7 && cSf <= 12) {
    // Fester Spreizfaktor: Datenrate je nach Region (EU868 & Co.: DR0 = SF12 … DR5 = SF7; US915: DR0 = SF10 … DR3 = SF7)
    bool us = region == "US915" || region == "CA915";
    int sf = us ? constrain(cSf, 7, 10) : cSf;
    node->setDatarate((uint8_t)((us ? 10 : 12) - sf));
  }
  // Leistung: Heltec V4 hat einen Verstärker – am Chip um dessen Verstärkung weniger (maxDbm ist dann schon gesenkt).
  // Eigene Leistung (cDbm) gilt an der Antenne und nie über dem Erlaubten.
  if (cDbm > 0) {
    int lim = (region == "US915" || region == "CA915" || region == "AU915") ? 30 : 16;  // erlaubt an der Antenne (EIRP)
    int chip = (cDbm > lim ? lim : cDbm) - (maxDbm > 0 ? board::FEM_GAIN_DB : 0);
    if (maxDbm > 0 && chip > maxDbm) chip = maxDbm;
    node->setTxPower((int8_t)chip);
  } else if (maxDbm > 0) {
    node->setTxPower((int8_t)maxDbm);
  }
}

static bool begin(SX1262& radio, const String& region, uint64_t mac, int maxDbm) {
  lastErr = "";
  if (cMode == OFF) return false;
  devEui = 0;
  if (cDev.length() == 16) hex2u64(cDev, devEui);
  if (!devEui) devEui = eui64(mac);
  joinEui = 0;
  if (cJoin.length() == 16) hex2u64(cJoin, joinEui);
  keyOk = hex2bytes(cKey, appKey, 16);
  if (!keyOk) {
    lastErr = "key";
    return false;
  }
  if (!pickBand(region)) {
    lastErr = "region";
    return false;
  }
  rad = &radio;
  lw::region = region;
  board::fem(true);
  SPI.begin(board::LORA_SCK, board::LORA_MISO, board::LORA_MOSI, board::LORA_NSS);
  int st = radio.begin(868.0, 125.0, 9, 7, RADIOLIB_SX126X_SYNC_WORD_PRIVATE, board::radioDbm(14), 8, board::LORA_TCXO, board::LORA_LDO);
  if (st == RADIOLIB_ERR_NONE && board::LORA_DIO2_SWITCH) st = radio.setDio2AsRfSwitch(true);
  if (st != RADIOLIB_ERR_NONE) {
    lastErr = "radio " + String(st);
    return false;
  }
  node = new LoRaWANNode(&radio, band, subBand);
  // LoRaWAN 1.0.x: ein Schlüssel (AppKey) – für beide Parameter derselbe
  st = node->beginOTAA(joinEui, devEui, appKey, appKey);
  if (st != RADIOLIB_ERR_NONE) {
    lastErr = "otaa " + String(st);
    return false;
  }
  chipMax = maxDbm;
  applyRadio();
  Preferences p;
  p.begin("lwan", true);
  uint8_t buf[RADIOLIB_LORAWAN_NONCES_BUF_SIZE];
  if (p.getBytes("nonces", buf, sizeof buf) == sizeof buf) node->setBufferNonces(buf);
  if (!rtcValid) {
    if (p.getBytes("session", rtcSession, sizeof rtcSession) == sizeof rtcSession) rtcValid = true;
  }
  p.end();
  if (rtcValid && node->setBufferSession(rtcSession) == RADIOLIB_ERR_NONE) {
    joined = node->isActivated();
  }
  applyRadio();
  began = true;
  rtcBoots++;
  return true;
}

// Anmelden (OTAA). Blockiert einige Sekunden (Empfangsfenster); Abstände wachsen bei Misserfolg.
static bool join() {
  if (!began || !node) return false;
  if (joined) return true;
  uint32_t wait = joinTries < 3 ? 15000UL : (joinTries < 8 ? 120000UL : 900000UL);
  if (lastJoinTry && millis() - lastJoinTry < wait) return false;
  lastJoinTry = millis();
  joinTries++;
  int st = node->activateOTAA();
  lastState = st;
  saveNonces();
  if (st == RADIOLIB_LORAWAN_NEW_SESSION || st == RADIOLIB_LORAWAN_SESSION_RESTORED) {
    joined = true;
    applyRadio();  // Anmeldung setzt Datenrate/Leistung zurück
    joinTries = 0;
    lastErr = "";
    wantStatus = true;
    saveSession();
    return true;
  }
  lastErr = st == RADIOLIB_ERR_NO_JOIN_ACCEPT ? "no_accept" : "join " + String(st);
  return false;
}

// Befehle aus einem Downlink (Port 13)
static void command(const uint8_t* d, size_t n) {
  size_t i = 0;
  while (i < n) {
    uint8_t c = d[i++];
    if (c == 0x01 && i + 2 <= n) {
      int s = (d[i] << 8) | d[i + 1];
      i += 2;
      if (onInterval && s >= 30) onInterval(s);
    } else if (c == 0x02) {
      if (onRestart) onRestart();
    } else if (c == 0x03) {
      wantStatus = true;
    } else if (c == 0x04 && i + 2 <= n) {
      if (onAct) onAct(d[i], d[i + 1]);
      i += 2;
    } else if (c == 0x05) {
      wantData = true;
    } else if (c == 0x06 && i < n) {  // Ausgang über seinen Schlüssel: [Länge][Schlüssel][Wert 0–100]
      uint8_t l = d[i++];
      if (l == 0 || l > 24 || i + l + 1 > n) break;
      String k;
      for (uint8_t j = 0; j < l; j++) k += (char)d[i + j];
      if (onActKey) onActKey(k, d[i + l]);
      i += l + 1;
    } else {
      break;  // unbekannt: Rest verwerfen
    }
  }
}

// Eine Nachricht senden (und ggf. Downlink empfangen). Rückgabe 0 = gesendet, <0 Fehler
static int send(uint8_t port, const uint8_t* data, size_t len) {
  if (!joined && !join()) return -7;
  // Fair Use: reicht die restliche Sendezeit des Tages für diese Nachricht? (Schätzung: Dauer der letzten)
  if (cFair && airUsed() + (lastToA ? lastToA : 300) > LW_AIRTIME_DAY) {
    lastErr = "airtime";
    return -8;
  }
  uint8_t down[64];
  size_t downLen = 0;
  LoRaWANEvent_t evUp, evDown;
  int st = node->sendReceive(data, len, port, down, &downLen, false, &evUp, &evDown);
  lastState = st;
  lastToA = node->getLastToA();
  rtcToA += lastToA;
  airAdd(lastToA);
  if (st < RADIOLIB_ERR_NONE) {
    lastErr = "send " + String(st);
    if (st == RADIOLIB_ERR_NETWORK_NOT_JOINED) joined = false;
    return st;
  }
  upCount++;
  lastUp = millis();
  lastErr = "";
  if (st > 0) {  // Downlink empfangen
    downCount++;
    lastRssi = (int)rad->getRSSI();
    lastSnr = rad->getSNR();
    if (evDown.fPort == mdp::PORT_CMD && downLen) command(down, downLen);
  }
  saveSession();
  return 0;
}

// Kürzestes Intervall nach Fair Use (Sendezeit der letzten Nachricht hochgerechnet auf einen Tag)
static uint32_t minIntervalS() {
  if (!lastToA || !cFair) return 60;
  uint32_t perDay = LW_AIRTIME_DAY / (lastToA ? lastToA : 1);
  if (perDay < 1) perDay = 1;
  uint32_t s = 86400UL / perDay;
  return s < 60 ? 60 : s;
}

// Messwerte senden (Rotation bei zu vielen Sensoren). Rückgabe wie send()
static int sendData() {
  if (!myValues) return -1;
  JsonDocument d;
  if (deserializeJson(d, myValues())) return -1;
  int mv = myBattery ? myBattery() : 0;
  int pct = mv > 0 ? constrain((mv - 3300) * 100 / (4150 - 3300), 0, 100) : -1;
  if (mv > 0 && myPct && myPct() >= 0) pct = myPct();
  JsonDocument a;
  if (myActs) {
    String js = myActs();
    if (js.length()) deserializeJson(a, js);
  }
  static mdp::Buf b;
  size_t max = node ? node->getMaxPayloadLen() : 51;
  if (max < 11) max = 11;
  if (max > sizeof(b.b)) max = sizeof(b.b);
  int from = nextFrom;
  mdp::encode(d.as<JsonObjectConst>(), pct, mv, b, max, from, a.as<JsonObjectConst>());
  nextFrom = from;
  int r = send(mdp::PORT_DATA, b.b, b.n);
  if (r == 0) dataCount++;
  return r;
}
static int sendStatus() {
  static mdp::Buf b;
  int iv = myInterval ? myInterval() : 0, pw = myPwr ? myPwr() : -1;
  size_t n = mdp::status(b, myFw ? myFw() : "", myBoard ? myBoard() : "", iv, myBattery ? myBattery() : 0, (int)esp_reset_reason(), pw);
  int r = send(mdp::PORT_STATUS, b.b, n);
  if (r == 0) {
    rtcSentIv = iv;
    rtcSentPwr = (int8_t)pw;
    lastStatus = millis();
    wantStatus = false;
  }
  return r;
}

// Regelmäßig (nur LoRaWAN): anmelden, im Intervall senden, Status einmal am Tag
static void loop(uint32_t intervalS, bool due) {
  if (!began) return;
  if (!joined) {
    join();
    return;
  }
  uint32_t iv = intervalS < minIntervalS() ? minIntervalS() : intervalS;
  bool timeUp = lastUp == 0 || millis() - lastUp > iv * 1000UL;
  if (wantStatus || cfgChanged() || (lastStatus == 0 && upCount == 0) || millis() - lastStatus > 86400000UL) {
    if (!lastUp || millis() - lastUp > 30000UL) {
      // Das Statuspaket (Board, Firmware, Intervall, Akku) enthält keine Messwerte – danach gleich die Werte senden,
      // statt ein ganzes Intervall zu warten (1.18.19)
      if (sendStatus() == 0 && dataCount == 0) wantData = true;
    }
    return;
  }
  if ((wantData && millis() - lastUp > 15000UL) || (due && timeUp)) {
    wantData = false;
    sendData();
  }
}

// Tiefschlaf bis zur nächsten Messung (Taste PRG weckt sofort und startet die Weboberfläche)
static void sleep(uint32_t seconds) {
  if (node) saveSession();
  if (seconds < 30) seconds = 30;
  board::sleepPins();
  esp_sleep_enable_timer_wakeup((uint64_t)seconds * 1000000ULL);
#if !defined(MD_NESSO)  // Nesso N1: Tasten am I/O-Expander, ESP32-C6 ohne ext0 – nur der Zeitgeber weckt
  esp_sleep_enable_ext0_wakeup((gpio_num_t)board::BUTTON, 0);
#endif
  esp_deep_sleep_start();
}
static bool wokeByTimer() { return esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER; }

static void state(JsonObject o) {
  o["mode"] = modeName(cMode);
  o["dev_eui"] = u64hex(devEui);
  o["join_eui"] = u64hex(joinEui);
  o["key_set"] = keyOk;
  o["joined"] = joined;
  o["err"] = lastErr;
  o["up"] = upCount;
  o["down"] = downCount;
  o["toa_ms"] = lastToA;
  o["fair"] = cFair;
  o["air_ms"] = airUsed();          // Sendezeit der letzten 24 h
  o["air_max"] = LW_AIRTIME_DAY;
  o["min_interval"] = minIntervalS();
  o["sleep"] = cSleep;
  o["adr"] = cAdr;
  o["sf"] = cSf;    // 0 = automatisch
  o["dbm"] = cDbm;  // 0 = höchste erlaubte
  if (lastUp) o["up_ago"] = (millis() - lastUp) / 1000;
  if (downCount) {
    o["rssi"] = lastRssi;
    o["snr"] = lastSnr;
  }
  if (node && joined) o["fcnt"] = node->getFCntUp();
  o["region"] = region;
}

}  // namespace lw
