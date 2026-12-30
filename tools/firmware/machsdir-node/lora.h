// Copyright (c) 2026 Joachim Sicker – machsdir.io · MIT-Lizenz (siehe LICENSE) · Hinweis auf machsdir.io bei Weitergabe bitte erhalten
// Funkstrecke für Heltec WiFi LoRa 32 V3/V4: zwei oder mehr Boards verbinden sich direkt per LoRa (ohne LoRaWAN-Netz).
//   Sender     misst und funkt seine Werte (braucht kein WLAN)
//   Empfänger  nimmt die Werte an und gibt sie per WLAN an machsdir.io weiter (jedes Gerät erscheint dort mit eigenem Namen)
//   Repeater   wiederholt Rahmen fremder Geräte (höchstens 3 Sprünge) und überbrückt so Entfernungen
//   Automatisch  mit WLAN wie ein Empfänger (gibt Werte anderer weiter), ohne WLAN wie ein Sender – so sucht sich
//              jedes Gerät selbst einen Weg ins Internet über ein anderes Gerät der Funkstrecke
// Einstellungen aus machsdir.io für Sender gehen als CFG-Rahmen über den Empfänger (nur kleine Felder, siehe .ino).
// Alle Geräte können Kurznachrichten schicken und Werte anfordern – im Browser des Geräts (auch am Handy über das WLAN „machsdir-XXXX“).
// Funkrecht: Frequenz, Bandbreite, höchste Leistung und Sendezeit kommen aus der gewählten Region (p2p.h). Ohne Region bleibt der Sender aus.
#pragma once
#include <RadioLib.h>
#include <Preferences.h>
#include "p2p.h"

namespace lora {

enum Mode { OFF = 0, SENDER = 1, RECEIVER = 2, REPEATER = 3, AUTO = 4 };

// ---------- Einstellungen (in FIELDS der .ino) ----------
static int cMode = OFF;
static String cRegion = "";
static int cDbm = 14;    // gewünschte Leistung am Antennenausgang
static int cGain = 2;    // Antennengewinn in dBi (Heltec-Stabantenne ≈ 2–3 dBi)
static int cSf = 9;      // Spreizfaktor 7 (schnell) … 12 (weit) – muss auf allen Geräten eines Netzes gleich sein
static const int PAIR_SF = 9;  // Kopplung immer auf SF9 (ab 1.18.1): so finden sich Geräte auch bei unterschiedlichem Spreizfaktor
static String cNet = ""; // Netzschlüssel: 32 Hex-Zeichen + ':' + 4 Hex-Zeichen Netz (geheim)

SX1262 radio = new Module(board::LORA_NSS, board::LORA_DIO1, board::LORA_RST, board::LORA_BUSY);
static bool ok = false;
static const p2p::Region* reg = nullptr;
static int dbm = 0;
static p2p::Keys keys;
static uint8_t netKey[16];
static uint32_t myId = 0, seq = 0;
static p2p::Duty duty;
static volatile bool rxFlag = false;
static void IRAM_ATTR onRx() { rxFlag = true; }
static String lastErr = "";
static uint32_t txCount = 0, rxCount = 0, fwdCount = 0, dutyDrops = 0;
static uint32_t heard = 0;  // alle empfangenen Funkrahmen (auch Kopplung und fremde Netze) – zur Fehlersuche
static int heardRssi = 0;

struct Peer {
  uint32_t id = 0;
  String name;
  String values = "{}";
  int rssi = 0;
  float snr = 0;
  uint8_t hops = 0, mode = 0;
  uint16_t mv = 0;
  uint32_t seen = 0, lastSeq = 0;
  String node;      // Gerätekennung des Senders (Automatisch), sonst leer → lora-xxxxxxxx
  String cfg;       // zuletzt per HELLO gemeldete Einstellungen
  String fw;        // Firmware-Version des Senders aus HELLO („1.12.1“), leer = älter als 1.12.1
  String cfgOut;    // Einstellungen aus machsdir.io, die der Sender noch nicht bestätigt hat (CFG-Rahmen)
  uint32_t cfgS = 0, cfgAt = 0;
  uint8_t cfgTries = 0;
  uint32_t cs = 0;  // Zähler der übernommenen Einstellungen
  // Aktoren des Senders (1.18.29): zuletzt gemeldet {"key":[art,wert,seq]} und Befehle aus machsdir.io, die er noch nicht
  // bestätigt hat {"key":[wert,seq,alter,ms]} – Bestätigung = gemeldeter seq ≥ Befehls-seq
  String acts;
  String actOut;
  uint32_t actAt = 0, actGot = 0, actTx = 0;
  uint8_t actTries = 0;
};
static Peer peers[12];

struct Msg {
  uint32_t from = 0, to = 0, at = 0, seq = 0;
  String text;
  bool mine = false, acked = false;
};
static Msg inbox[20];
static int inboxN = 0;

// Rahmen, die ein Repeater schon gesehen hat (von|zähler)
static uint64_t seen[48];
static int seenI = 0;
static bool seenBefore(uint32_t src, uint32_t sq) {
  uint64_t k = (uint64_t)src << 32 | sq;
  for (uint64_t v : seen)
    if (v == k) return true;
  seen[seenI++ % 48] = k;
  return false;
}

// Weiterleiten an machsdir.io (Empfänger): wird von der .ino gesetzt
static void (*forward)(const String& json) = nullptr;
// Kurznachricht an machsdir.io weitergeben (gesendet oder empfangen): von, an, Text, eigene?, RSSI, SNR, Zähler
static void (*onMsg)(uint32_t from, uint32_t to, const String& text, bool mine, int rssi, float snr, uint32_t seq) = nullptr;
static String (*myValues)() = nullptr;    // aktuelle eigene Messwerte als JSON-Objekt
static String (*myName)() = nullptr;
static const char* (*myFw)() = nullptr;  // „machsdir-node/1.12.1“ – Version geht im HELLO mit, damit machsdir.io Updates anzeigen kann
static int (*myBattery)() = nullptr;
static bool (*online)() = nullptr;        // Automatisch: hat dieses Gerät gerade selbst Internet?
static void (*onData)(int res) = nullptr;  // nach dem Funken der eigenen Werte (Statuszeile der Weboberfläche)
static bool autoSend = false;             // Automatisch: kein Internet → eigene Werte funken (setzt die .ino)
static String (*myNode)() = nullptr;      // Gerätekennung (machsdir-xxxxxx), damit Werte über Funk beim selben Gerät landen
static String (*myCfg)() = nullptr;       // kleine Einstellungen für HELLO: {"i":…,"d":…,"ds":…,"p":…,"w":…,"s":…}
static uint32_t (*myCfgSeq)() = nullptr;
static void (*onCfg)(const JsonDocument& d) = nullptr;  // Einstellungen aus machsdir.io angekommen
static String (*myActs)() = nullptr;      // eigene Aktoren kurz {"key":[art,wert,seq]} (1.18.29) – geht mit den Werten mit
static void (*onAct)(const JsonDocument& d) = nullptr;  // Schaltbefehl aus machsdir.io über den Empfänger angekommen
static void (*onHeard)() = nullptr;       // gültiger Rahmen aus dem eigenen Netz empfangen (Kontakt für die Aktor-Abschaltung)
// Sind wir gerade Empfänger (geben Werte anderer ins WLAN)?
static bool gateway() { return cMode == RECEIVER || (cMode == AUTO && online && online()); }
// Funken wir gerade eigene Werte?
static bool sending() { return cMode == SENDER || cMode == REPEATER || (cMode == AUTO && autoSend); }
static bool wantData = false;             // jemand hat unsere Werte angefordert
static uint32_t lastHello = 0, lastData = 0;
static uint8_t retxBuf[p2p::MAXFRAME];
static size_t retxLen = 0;
static uint32_t retxAt = 0;

// ---------- Kopplung ----------
static int pairMode = 0;  // 1 = Netz offen (wir sind Inhaber), 2 = wir treten bei
static uint32_t pairUntil = 0;
static uint8_t pPriv[32], pPub[32];
static int pairCode = -1;
static String pairPeer = "";
static uint32_t pairShownUntil = 0;

static const char* modeName(int m) { return m == SENDER ? "sender" : m == RECEIVER ? "receiver" : m == REPEATER ? "repeater" : m == AUTO ? "auto" : "off"; }
static String idHex(uint32_t id) {
  char b[9];
  snprintf(b, sizeof b, "%08lx", (unsigned long)id);
  return b;
}
// Anzeigename eines Geräts im Funknetz (eigener Name, bekannter Name oder lora-xxxxxxxx)
static String nameOf(uint32_t id) {
  if (id == p2p::ALL) return "";
  if (id == myId) return myName ? myName() : "lora-" + idHex(id);
  for (const Peer& p : peers)
    if (p.id == id && p.name.length()) return p.name;
  return "lora-" + idHex(id);
}

static bool parseNet(const String& s) {
  if (s.length() != 37 || s.charAt(32) != ':') return false;
  auto hx = [](char c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; };
  for (int i = 0; i < 16; i++) {
    int a = hx(s[i * 2]), b = hx(s[i * 2 + 1]);
    if (a < 0 || b < 0) return false;
    netKey[i] = (uint8_t)(a << 4 | b);
  }
  uint16_t net = 0;
  for (int i = 33; i < 37; i++) {
    int a = hx(s[i]);
    if (a < 0) return false;
    net = (uint16_t)(net << 4 | a);
  }
  p2p::derive(netKey, net, keys);
  return true;
}
static String netString(const uint8_t k[16], uint16_t net) {
  char b[38];
  for (int i = 0; i < 16; i++) snprintf(b + i * 2, 3, "%02x", k[i]);
  snprintf(b + 32, 6, ":%04x", net);
  return b;
}
static void storeNet(const String& s) {
  Preferences p;
  p.begin("mdcfg", false);
  p.putString("lnet", s);
  p.end();
  cNet = s;
}

// Neues Netz anlegen (Zufallsschlüssel)
static void newNet() {
  uint8_t k[16], n[2];
  p2p::randomBytes(k, 16);
  p2p::randomBytes(n, 2);
  storeNet(netString(k, (uint16_t)(n[0] << 8 | n[1])));
  parseNet(cNet);
}

// ---------- Senden ----------
// Tiefschlaf der Sender (1.18.36): Zähler, Sendezeit-Konto und Uhr überstehen den Schlaf im RTC-Speicher. Ohne das
// begann der Rahmenzähler nach jedem Aufwachen wieder beim selben Wert (der Empfänger hätte die Rahmen als Wiederholung
// verworfen), und die Sendezeit-Grenze hätte nach jedem Aufwachen bei null angefangen.
RTC_DATA_ATTR static bool rtcOk = false;
RTC_DATA_ATTR static uint32_t rtcSeq = 0, rtcClockMs = 0, rtcHelloMs = 0;
RTC_DATA_ATTR static p2p::Duty rtcDuty;
static uint32_t clockBase = 0;  // Millisekunden vor diesem Start (Summe der Wach- und Schlafzeiten seit dem Einschalten)
static uint32_t clockMs() { return clockBase + millis(); }
static uint32_t nowMin() { return clockMs() / 60000; }

// 0 = gesendet, -1 = Sendezeit erschöpft, -2 = Funkfehler, -3 = zu groß/kein Schlüssel
static int txRaw(const uint8_t* f, size_t n) {
  if (!ok) return -2;
  uint32_t air = (uint32_t)(radio.getTimeOnAir(n) / 1000) + 1;
  if (!duty.allowed(nowMin(), air, reg->duty)) {
    dutyDrops++;
    lastErr = "duty";
    return -1;
  }
  int st = radio.transmit(f, n);
  duty.add(nowMin(), air);
  radio.startReceive();
  if (st != RADIOLIB_ERR_NONE) {
    lastErr = "tx " + String(st);
    return -2;
  }
  txCount++;
  return 0;
}

static int tx(uint8_t type, uint32_t dst, const String& plain, uint32_t* usedSeq = nullptr) {
  if (!keys.ok) return -3;
  p2p::Head h;
  h.type = type;
  h.net = keys.net;
  h.src = myId;
  h.dst = dst;
  h.seq = ++seq;
  if (seq % 32 == 0) {
    Preferences p;
    p.begin("mdcfg", false);
    p.putUInt("lseq", seq);
    p.end();
  }
  if (usedSeq) *usedSeq = h.seq;
  uint8_t f[p2p::MAXFRAME];
  size_t n = p2p::seal(keys, h, (const uint8_t*)plain.c_str(), plain.length(), f, sizeof f);
  if (!n) return -3;
  seenBefore(h.src, h.seq);
  return txRaw(f, n);
}

static void addMsg(uint32_t from, uint32_t to, const String& text, bool mine, uint32_t sq) {
  if (inboxN == 20) {
    for (int i = 1; i < 20; i++) inbox[i - 1] = inbox[i];
    inboxN = 19;
  }
  Msg& m = inbox[inboxN++];
  m.from = from;
  m.to = to;
  m.text = text;
  m.mine = mine;
  m.acked = false;
  m.seq = sq;
  m.at = millis();
}

// Kurznachricht (höchstens 160 Zeichen) an ein Gerät oder alle (to = p2p::ALL)
static int sendMsg(uint32_t to, String text) {
  text.trim();
  if (text.length() == 0) return -3;
  if (text.length() > 160) text = text.substring(0, 160);
  JsonDocument d;
  d["t"] = text;
  String s;
  serializeJson(d, s);
  uint32_t sq = 0;
  int r = tx(p2p::MSG, to, s, &sq);
  if (r == 0) {
    addMsg(myId, to, text, true, sq);
    if (onMsg) onMsg(myId, to, text, true, 0, 0, sq);
  }
  return r;
}

// Firmware-Stand eines Senders („1.18.27“) mindestens a.b.c? Leer = älter als 1.12.1
static bool fwAtLeast(const String& v, int a, int b, int c) {
  int x = 0, y = 0, z = 0;
  if (sscanf(v.c_str(), "%d.%d.%d", &x, &y, &z) < 2) return false;
  if (x != a) return x > a;
  if (y != b) return y > b;
  return z >= c;
}

static int sendReq(uint32_t to) { return tx(p2p::REQ, to, "{}"); }

// Einstellungen aus machsdir.io an einen Sender funken (Empfänger nach der Serverantwort)
static int sendCfg(uint32_t to, const String& json) { return tx(p2p::CFG, to, json); }
static Peer& peer(uint32_t id);
// Einstellungen für einen Sender merken und senden. Bis er sie bestätigt (Zähler „cs“ im HELLO/Bericht), geht der Rahmen
// nach jedem seiner Rahmen erneut raus – dann hört er sicher zu. Höchstens 6 Versuche.
static int queueCfg(uint32_t to, const String& json, uint32_t s) {
  Peer& p = peer(to);
  if (s && p.cs >= s) return 0;  // schon übernommen
  if (p.cfgS != s || p.cfgOut != json) p.cfgTries = 0;
  p.cfgOut = json;
  p.cfgS = s;
  p.cfgTries++;
  p.cfgAt = 0;
  return sendCfg(to, json);
}

// Schaltbefehle an einen Sender (1.18.29): sofort funken; danach nach jedem seiner Rahmen erneut, bis er den Zustand mit
// passender Nummer meldet. Höchstens 8 Versuche je Befehl und höchstens alle 10 s (Sendezeit-Grenze) – danach erst wieder bei
// einem neuen Befehl. Das Alter wächst mit – zu alte Impulse verwirft der Sender selbst.
static bool actDone(const Peer& p) {
  JsonDocument o, r;
  if (deserializeJson(o, p.actOut)) return true;
  deserializeJson(r, p.acts);
  for (JsonPair kv : o.as<JsonObject>())
    if ((r[kv.key().c_str()][2] | 0u) < (kv.value()[1] | 0u)) return false;
  return true;
}
static int sendAct(Peer& p) {
  JsonDocument c;
  if (deserializeJson(c, p.actOut)) return -1;
  uint32_t el = (millis() - p.actGot) / 1000;
  for (JsonPair kv : c.as<JsonObject>()) kv.value()[2] = (kv.value()[2] | 0u) + el;
  String s;
  serializeJson(c, s);
  p.actTries++;
  p.actAt = 0;
  p.actTx = millis() ? millis() : 1;
  return tx(p2p::ACT, p.id, s);
}
static int queueAct(uint32_t to, const String& json) {
  Peer& p = peer(to);
  if (p.actOut != json) {
    p.actOut = json;
    p.actGot = millis() ? millis() : 1;
    p.actTries = 0;
  } else if (p.actTries >= 8 || (p.actTx && millis() - p.actTx < 10000)) {
    return 0;  // aufgegeben bzw. gerade erst gesendet
  }
  return sendAct(p);
}

// Funk-Kennung zu einer Gerätekennung aus machsdir.io („lora-xxxxxxxx“ oder „machsdir-xxxxxx“ eines Automatik-Geräts); 0 = unbekannt
static uint32_t idOfNode(const String& node) {
  for (const Peer& p : peers)
    if (p.id && (p.node == node || "lora-" + idHex(p.id) == node)) return p.id;
  return 0;
}

// Eigene Werte funken – aufgeteilt, falls sie nicht in einen Rahmen passen
static int sendData() {
  if (!myValues) return -3;
  JsonDocument all;
  deserializeJson(all, myValues());
  String name = myName ? myName() : "";
  int mv = myBattery ? myBattery() : 0;
  int res = 0, parts = 0;
  JsonDocument hd;
  hd["n"] = name;
  if (mv) hd["b"] = mv;
  hd["m"] = cMode;
  if (cMode == AUTO && myNode) hd["i"] = myNode();
  if (myCfgSeq) hd["cs"] = myCfgSeq();
  String head;
  serializeJson(hd, head);
  head.remove(head.length() - 1);  // schließende Klammer, es folgt "s"
  // Aktoren (1.18.29) nur im ersten Rahmen: Zustand und Nummer – so sieht machsdir.io sie und der Empfänger die Bestätigung
  String acts = myActs ? myActs() : "";
  String headA = acts.length() > 2 && acts.length() <= 140 ? head + ",\"a\":" + acts : head;
  String chunk;
  auto flush = [&]() {
    int r = tx(p2p::DATA, p2p::ALL, (parts == 0 ? headA : head) + ",\"s\":{" + chunk + "}}");
    if (r) res = r;
    parts++;
    chunk = "";
  };
  for (JsonPair p : all.as<JsonObject>()) {
    String v;
    serializeJson(p.value(), v);
    String item = "\"" + String(p.key().c_str()) + "\":" + v;
    size_t hl = parts == 0 ? headA.length() : head.length();
    if (chunk.length() && chunk.length() + item.length() + hl + 8 > p2p::MAXPLAIN) { flush(); hl = head.length(); }
    if (item.length() + hl + 8 > p2p::MAXPLAIN) continue;  // einzelner Sensor zu groß
    if (chunk.length()) chunk += ",";
    chunk += item;
  }
  if (chunk.length() || parts == 0) flush();
  lastData = millis();
  if (onData) onData(res);
  return res;
}

static void hello() {
  JsonDocument d;
  d["n"] = myName ? myName() : "";
  d["m"] = cMode;
  if (myFw) {
    const char* f = strchr(myFw(), '/');
    if (f) d["v"] = f + 1;  // nur die Nummer (spart Platz im Funkrahmen)
  }
  if (myCfg) {
    JsonDocument c;
    if (!deserializeJson(c, myCfg())) d["c"] = c;
  }
  String s;
  serializeJson(d, s);
  tx(p2p::HELLO, p2p::ALL, s);
  lastHello = millis();
  rtcHelloMs = clockMs() ? clockMs() : 1;  // Tiefschlaf: nächstes HELLO erst nach 15 Min. (1.18.36)
}

// ---------- Kopplung ----------
// Während der Kopplung funken beide Seiten auf PAIR_SF; danach wieder auf dem eigenen Spreizfaktor.
// Das beitretende Gerät übernimmt den Spreizfaktor des Netzes (kommt in der Antwort mit).
static int curSf = 0;
static void useSf(int sf) {
  sf = constrain(sf, 7, 12);
  if (!ok || sf == curSf) return;
  radio.standby();
  if (radio.setSpreadingFactor(sf) == RADIOLIB_ERR_NONE) curSf = sf;
  radio.startReceive();
}
static void storeSf(int sf) {
  Preferences p;
  p.begin("mdcfg", false);
  p.putInt("lsf", sf);
  p.end();
  cSf = sf;
}
static int netSf = 0;  // Spreizfaktor, den das Netz beim Beitreten gemeldet hat (Anzeige)
// Netz öffnen (2 Minuten): andere Geräte im Kopplungsmodus bekommen den Netzschlüssel
static void pairOpen() {
  if (!keys.ok) newNet();
  useSf(PAIR_SF);
  pairMode = 1;
  pairUntil = millis() + 120000;
  pairCode = -1;
  pairPeer = "";
}
// Einem Netz beitreten: Anfrage alle 5 s, 2 Minuten lang
static uint32_t pairReqAt = 0;
static void pairJoin() {
  p2p::x25519Keypair(pPriv, pPub);
  useSf(PAIR_SF);
  netSf = 0;
  pairMode = 2;
  pairUntil = millis() + 120000;
  pairReqAt = 0;
  pairCode = -1;
  pairPeer = "";
}
static void pairStop() {
  pairMode = 0;
  useSf(cSf);
}
static void pairLoop() {
  if (!pairMode) return;
  if ((int32_t)(millis() - pairUntil) > 0) {
    pairMode = 0;
    useSf(cSf);  // Kopplung vorbei: zurück auf den Spreizfaktor des Netzes
    return;
  }
  if (pairMode == 2 && ok && millis() - pairReqAt > 5000) {
    pairReqAt = millis();
    uint8_t f[p2p::MAXFRAME];
    String n = myName ? myName() : "";
    size_t l = p2p::pairRequest(myId, pPub, n.c_str(), f);
    txRaw(f, l);
  }
}

// ---------- Empfang ----------
static Peer& peer(uint32_t id) {
  int free = -1, oldest = 0;
  for (int i = 0; i < 12; i++) {
    if (peers[i].id == id) return peers[i];
    if (!peers[i].id && free < 0) free = i;
    if (peers[i].seen < peers[oldest].seen) oldest = i;
  }
  Peer& p = peers[free >= 0 ? free : oldest];
  p = Peer();
  p.id = id;
  return p;
}

static void handle(const uint8_t* f, size_t n, int rssi, float snr) {
  p2p::Head h;
  if (!p2p::peek(f, n, h) || h.src == myId) return;
  // Kopplung (ohne Netzschlüssel)
  if (h.type == p2p::PAIR_REQ) {
    uint8_t jp[32];
    char nm[25];
    if (pairMode != 1 || !p2p::readPairRequest(f, n, h, jp, nm)) return;
    uint8_t oPriv[32], oPub[32], sh[32];
    if (!p2p::x25519Keypair(oPriv, oPub) || !p2p::x25519Shared(oPriv, jp, sh)) return;
    p2p::Keys pk;
    uint16_t code;
    p2p::pairKeys(sh, jp, oPub, pk, code);
    uint8_t out[p2p::MAXFRAME];
    String me = myName ? myName() : "";
    size_t l = p2p::pairResponse(pk, myId, h.src, netKey, keys.net, me.c_str(), oPub, out, (uint8_t)constrain(cSf, 7, 12));
    if (l && txRaw(out, l) == 0) {
      pairUntil = millis() + 3000;  // gleich zurück auf den Spreizfaktor des Netzes (weitere Geräte: Netz erneut öffnen)
      pairCode = code;
      pairPeer = nm;
      pairShownUntil = millis() + 120000;
      Peer& p = peer(h.src);
      p.name = nm;
      p.seen = millis();
      p.rssi = rssi;
      p.snr = snr;
    }
    return;
  }
  if (h.type == p2p::PAIR_RESP) {
    if (pairMode != 2 || h.dst != myId) return;
    uint8_t nk[16];
    uint16_t net, code;
    char nm[25];
    uint8_t sf = 0;
    if (!p2p::readPairResponse(f, n, pPriv, pPub, nk, net, nm, code, &sf)) return;
    storeNet(netString(nk, net));
    parseNet(cNet);
    pairMode = 0;
    if (sf >= 7 && sf <= 12) {  // Spreizfaktor des Netzes übernehmen (sonst hört man sich danach nicht)
      netSf = sf;
      if (sf != cSf) storeSf(sf);
    }
    useSf(cSf);
    pairCode = code;
    pairPeer = nm;
    pairShownUntil = millis() + 120000;
    lastHello = millis() - (15UL * 60000 - 6000);  // HELLO in 6 s – bis dahin ist der Inhaber zurück auf seinem Spreizfaktor
    return;
  }
  if (!keys.ok || h.net != keys.net) return;
  if (seenBefore(h.src, h.seq)) return;  // schon da gewesen (z. B. direkt und über Repeater)
  // Repeater: fremde Rahmen nach kurzer Zufallspause wiederholen
  if (cMode == REPEATER && h.hops < p2p::MAX_HOPS && h.dst != myId && !retxLen) {
    memcpy(retxBuf, f, n);
    retxBuf[p2p::HDR - 1]++;
    retxLen = n;
    retxAt = millis() + 150 + esp_random() % 400;
  }
  if (h.dst != myId && h.dst != p2p::ALL) return;
  uint8_t plain[p2p::MAXPLAIN + 1];
  int pl = p2p::open(keys, f, n, h, plain);
  if (pl < 0) return;
  plain[pl] = 0;
  Peer& p = peer(h.src);
  if (h.seq <= p.lastSeq && p.lastSeq - h.seq < 1000000) return;  // Wiederholung (Angriff oder Echo)
  p.lastSeq = h.seq;
  p.seen = millis();
  p.rssi = rssi;
  p.snr = snr;
  p.hops = h.hops;
  rxCount++;
  JsonDocument d;
  if (deserializeJson(d, (const char*)plain)) return;
  if (d["n"].is<const char*>()) p.name = d["n"].as<String>().substring(0, 24);
  if (!d["m"].isNull()) p.mode = d["m"] | 0;
  if (d["i"].is<const char*>()) {
    String i = d["i"].as<String>();
    bool okId = i.startsWith("machsdir-") && i.length() <= 24;
    for (size_t k = 0; okId && k < i.length(); k++) okId = isalnum((unsigned char)i.charAt(k)) || i.charAt(k) == '-';
    if (okId) p.node = i;
  }
  if (!d["cs"].isNull()) p.cs = d["cs"] | 0;
  if (d["v"].is<const char*>()) {
    String v = d["v"].as<String>();
    bool okV = v.length() > 0 && v.length() <= 12;
    for (size_t k = 0; okV && k < v.length(); k++) okV = isdigit((unsigned char)v.charAt(k)) || v.charAt(k) == '.';
    if (okV) p.fw = v;
  }
  if (d["c"].is<JsonObject>()) {
    p.cfg = "";
    serializeJson(d["c"], p.cfg);
    if (!d["c"]["s"].isNull()) p.cs = d["c"]["s"] | 0;
  }
  if (onHeard) onHeard();
  if (d["a"].is<JsonObject>()) {  // Aktoren des Senders (1.18.29)
    p.acts = "";
    serializeJson(d["a"], p.acts);
  }
  if (p.actOut.length()) {
    if (actDone(p)) {
      p.actOut = "";  // bestätigt
      p.actAt = 0;
    } else if (p.actTries < 8) {
      p.actAt = millis() + 900;  // nach seinem Rahmen erneut (nach einer CFG-Wiederholung)
      if (!p.actAt) p.actAt = 1;
    }
  }
  if (p.cfgS) {
    if (p.cs >= p.cfgS) {
      p.cfgS = 0;  // vom Sender bestätigt
      p.cfgOut = "";
    } else if (p.cfgTries < 6) {
      p.cfgAt = millis() + 400;  // gleich nach seinem Rahmen erneut senden (dann ist sein Empfänger an)
      if (!p.cfgAt) p.cfgAt = 1;
    }
  }
  switch (h.type) {
    case p2p::DATA: {
      if (!d["b"].isNull()) p.mv = d["b"] | 0;
      // Teilberichte zusammenführen
      JsonDocument v;
      deserializeJson(v, p.values);
      for (JsonPair s : d["s"].as<JsonObject>()) v[s.key().c_str()] = s.value();
      p.values = "";
      serializeJson(v, p.values);
      if (gateway() && forward) {
        JsonDocument r;
        r["node"] = p.node.length() ? p.node : "lora-" + idHex(h.src);
        r["name"] = p.name.length() ? p.name : "lora-" + idHex(h.src);
        // Version aus dem HELLO des Senders (ab 1.12.1); ältere Sender melden keine – dann „lora“ (kein Update-Hinweis möglich)
        r["fw"] = p.fw.length() ? "machsdir-node/" + p.fw : String("machsdir-node/lora");
        r["board"] = "heltec";
        r["sensors"] = d["s"];
        if (d["a"].is<JsonObject>()) {  // Aktoren in der Form, die machsdir.io von WLAN-Geräten kennt
          static const char* tn[] = {"relay", "pulse", "pwm"};
          JsonObject ao = r["actuators"].to<JsonObject>();
          for (JsonPair a : d["a"].as<JsonObject>()) {
            int t = a.value()[0] | 0;
            if (t < 0 || t > 2 || strlen(a.key().c_str()) > 24) continue;
            JsonObject o = ao[a.key().c_str()].to<JsonObject>();
            o["t"] = tn[t];
            if (t == 2) o["val"] = a.value()[1] | 0;
            else o["on"] = (a.value()[1] | 0) != 0;
            o["seq"] = a.value()[2] | 0u;
          }
        }
        if (p.mv) r["bat"]["mv"] = p.mv;
        r["lora"]["rssi"] = rssi;
        r["lora"]["snr"] = roundf(snr * 10) / 10;
        r["lora"]["hops"] = h.hops;
        r["lora"]["id"] = idHex(h.src);
        // Einstellungen des Senders (aus HELLO) für machsdir.io: kurze Namen auf die Feldnamen der Fernparametrierung
        r["cfg_seq"] = p.cs;
        if (p.cfg.length()) {
          JsonDocument c;
          if (!deserializeJson(c, p.cfg)) {
            JsonObject o = r["cfg"].to<JsonObject>();
            o["name"] = p.name;
            if (!c["i"].isNull()) o["interval"] = c["i"];
            if (!c["d"].isNull()) o["dmode"] = c["d"];
            if (!c["ds"].isNull()) o["dsec"] = c["ds"];
            if (!c["p"].isNull()) o["ldbm"] = c["p"];
            if (!c["w"].isNull()) o["wopen"] = c["w"];
            JsonObject caps = r["caps"].to<JsonObject>();
            caps["lora"] = true;
            caps["oled"] = true;
            caps["wifi"] = p.mode == AUTO;
            // Neustart aus machsdir.io über die Funkstrecke (1.18.31): Sender ab 1.18.27 verstehen „reboot“ im CFG-Rahmen
            caps["reboot"] = fwAtLeast(p.fw, 1, 18, 27);
          }
        }
        String s;
        serializeJson(r, s);
        forward(s);
        fwdCount++;
      }
      break;
    }
    case p2p::MSG: {
      addMsg(h.src, h.dst, d["t"] | "", false, h.seq);
      if (onMsg) onMsg(h.src, h.dst, d["t"] | "", false, rssi, snr, h.seq);
      if (h.dst == myId) {
        JsonDocument a;
        a["a"] = h.seq;
        String s;
        serializeJson(a, s);
        tx(p2p::ACK, h.src, s);
      }
      break;
    }
    case p2p::ACK: {
      uint32_t ref = d["a"] | 0;
      for (int i = 0; i < inboxN; i++)
        if (inbox[i].mine && inbox[i].seq == ref) inbox[i].acked = true;
      break;
    }
    case p2p::REQ:
      if (h.dst == myId) wantData = true;
      break;
    case p2p::CFG:
      if (h.dst == myId && onCfg) onCfg(d);
      break;
    case p2p::ACT:
      if (h.dst == myId && onAct) onAct(d);
      break;
    default:
      break;  // HELLO: Name/Art oben schon übernommen
  }
}

// ---------- Start und Schleife ----------
static bool begin(uint32_t id) {
  myId = id;
  Preferences pr;
  pr.begin("mdcfg", true);
  seq = pr.getUInt("lseq", 0) + 64;  // nach Neustart nie einen Zähler doppelt verwenden
  // aus dem Tiefschlaf geweckt: genau dort weiterzählen (lseq wird nur alle 32 Rahmen geschrieben)
  if (rtcOk && esp_sleep_get_wakeup_cause() != ESP_SLEEP_WAKEUP_UNDEFINED && rtcSeq + 64 >= seq) {
    seq = rtcSeq;
    duty = rtcDuty;
    clockBase = rtcClockMs;
  }
  rtcOk = false;
  if (cNet.length() == 0) cNet = pr.getString("lnet", String());
  pr.end();
  if (cNet.length()) parseNet(cNet);
  reg = p2p::region(cRegion.c_str());
  if (cMode == OFF) return false;
  if (!reg) {
    lastErr = "region";  // ohne gewählte Region wird nicht gesendet
    return false;
  }
  board::fem(true);
  SPI.begin(board::LORA_SCK, board::LORA_MISO, board::LORA_MOSI, board::LORA_NSS);
  int boardMax = board::version == 4 ? 28 : 22;
  dbm = p2p::allowedDbm(*reg, cDbm, cGain, boardMax);
  int sf = constrain(cSf, 7, 12);
  int st = radio.begin(reg->khz / 1000.0f, reg->bw, sf, 5, RADIOLIB_SX126X_SYNC_WORD_PRIVATE, board::radioDbm(dbm), 12, board::LORA_TCXO, board::LORA_LDO);
  curSf = sf;
  if (st == RADIOLIB_ERR_NONE && board::LORA_DIO2_SWITCH) st = radio.setDio2AsRfSwitch(true);
  if (st == RADIOLIB_ERR_NONE) st = radio.setCRC(2);
  ok = st == RADIOLIB_ERR_NONE;
  if (!ok) {
    lastErr = "radio " + String(st);
    return false;
  }
  radio.setPacketReceivedAction(onRx);
  radio.startReceive();
  return true;
}

static void loop(uint32_t intervalS) {
  if (!ok) return;
  if (rxFlag) {
    rxFlag = false;
    uint8_t buf[p2p::MAXFRAME];
    size_t n = radio.getPacketLength();
    int st = n <= sizeof buf ? radio.readData(buf, n) : RADIOLIB_ERR_PACKET_TOO_LONG;
    int rssi = (int)radio.getRSSI();
    float snr = radio.getSNR();
    radio.startReceive();
    if (st == RADIOLIB_ERR_NONE) {
      heard++;
      heardRssi = rssi;
      handle(buf, n, rssi, snr);
    }
  }
  if (retxLen && (int32_t)(millis() - retxAt) >= 0) {
    txRaw(retxBuf, retxLen);
    retxLen = 0;
  }
  pairLoop();
  if (!keys.ok) return;
  for (Peer& p : peers) {
    if (p.id && p.actAt && p.actOut.length() && (int32_t)(millis() - p.actAt) >= 0) sendAct(p);
    if (p.id && p.cfgAt && (int32_t)(millis() - p.cfgAt) >= 0) {
      p.cfgAt = 0;
      p.cfgTries++;
      sendCfg(p.id, p.cfgOut);
    }
  }
  if (!lastHello || millis() - lastHello > 15UL * 60000) hello();
  // Sender und Repeater funken ihre eigenen Werte (Empfänger melden direkt per WLAN)
  bool due = sending() && (lastData == 0 ? millis() > 10000 : millis() - lastData > intervalS * 1000UL);
  if (wantData || due) {
    wantData = false;
    sendData();
  }
}

// ---------- Tiefschlaf der Sender (1.18.36) ----------
// Eine Runde nach dem Aufwachen: HELLO nur alle 15 Min. (Uhr läuft über den Schlaf weiter), Werte funken, danach kurz
// zuhören – der Empfänger schickt Einstellungen 0,4 s und Schaltbefehle 0,9 s nach jedem Rahmen des Senders.
static void sleepRound() {
  if (!ok || !keys.ok) return;
  if (!rtcHelloMs || clockMs() - rtcHelloMs > 15UL * 60000) hello();
  else lastHello = millis();  // sonst schickt loop() gleich eins hinterher
  sendData();
  uint32_t t0 = millis(), last = millis();
  while (millis() - last < 2500 && millis() - t0 < 10000) {
    uint32_t tx0 = txCount;
    loop(4000000UL);  // empfängt und beantwortet; Intervall riesig = keine eigenen Werte nebenbei
    if (txCount != tx0) last = millis();  // selbst gefunkt (Antwort, neue Werte): weiter zuhören
    delay(5);
  }
}
// vor dem Tiefschlaf: Stand merken; sec = geplante Schlafdauer (für die Uhr)
static void sleepSave(uint32_t sec) {
  rtcSeq = seq;
  rtcDuty = duty;
  rtcClockMs = clockMs() + sec * 1000UL;
  rtcOk = true;
}

// Ereignis (Bewegung, Tür): sofort funken, wenn die Sendezeit reicht
static void event() {
  if (ok && keys.ok && sending() && millis() - lastData > 3000) sendData();
}

// Für die Weboberfläche und /api/lora
static void state(JsonObject o) {
  o["mode"] = modeName(cMode);
  o["region"] = cRegion;
  o["ok"] = ok;
  o["err"] = lastErr;
  o["id"] = idHex(myId);
  o["paired"] = keys.ok;
  o["net"] = keys.ok ? idHex(keys.net).substring(4) : String("");
  o["dbm"] = dbm;
  o["want_dbm"] = cDbm;
  o["gain"] = cGain;
  o["sf"] = cSf;
  o["sf_now"] = curSf;  // während der Kopplung PAIR_SF
  if (netSf) o["sf_net"] = netSf;
  if (reg) {
    o["mhz"] = reg->khz / 1000.0;
    o["bw"] = reg->bw;
    o["rule"] = reg->rule;
    o["duty_max_s"] = 3600 * reg->duty / 1000;
  }
  o["duty_used_s"] = duty.used(nowMin()) / 1000;
  o["tx"] = txCount;
  o["rx"] = rxCount;
  o["heard"] = heard;
  o["heard_rssi"] = heardRssi;
  o["fwd"] = fwdCount;
  o["drops"] = dutyDrops;
  o["pair"] = pairMode == 1 ? "open" : pairMode == 2 ? "join" : "";
  o["pair_left"] = pairMode ? (pairUntil - millis()) / 1000 : 0;
  if (pairCode >= 0 && millis() < pairShownUntil) {
    char c[5];
    snprintf(c, sizeof c, "%04d", pairCode);
    o["code"] = c;
    o["code_peer"] = pairPeer;
  }
  JsonArray rs = o["regions"].to<JsonArray>();
  for (const auto& r : p2p::REGIONS) rs.add(r.id);
  JsonArray ps = o["peers"].to<JsonArray>();
  for (const Peer& p : peers) {
    if (!p.id) continue;
    JsonObject x = ps.add<JsonObject>();
    x["id"] = idHex(p.id);
    x["name"] = p.name;
    x["rssi"] = p.rssi;
    x["snr"] = p.snr;
    x["hops"] = p.hops;
    x["mode"] = modeName(p.mode);
    x["ago"] = (millis() - p.seen) / 1000;
    if (p.mv) x["mv"] = p.mv;
    JsonDocument v;
    deserializeJson(v, p.values);
    x["values"] = v.as<JsonObject>();
  }
  JsonArray ms = o["msgs"].to<JsonArray>();
  for (int i = inboxN - 1; i >= 0; i--) {
    const Msg& m = inbox[i];
    JsonObject x = ms.add<JsonObject>();
    x["from"] = m.mine ? String("") : idHex(m.from);
    x["to"] = m.to == p2p::ALL ? String("*") : idHex(m.to);
    x["text"] = m.text;
    x["mine"] = m.mine;
    x["acked"] = m.acked;
    x["ago"] = (millis() - m.at) / 1000;
  }
}

static uint32_t parseId(const String& s) { return s == "*" || s.length() == 0 ? p2p::ALL : (uint32_t)strtoul(s.c_str(), nullptr, 16); }

}  // namespace lora
