// Copyright (c) 2026 Joachim Sicker – machsdir.io · MIT-Lizenz (siehe LICENSE) · Hinweis auf machsdir.io bei Weitergabe bitte erhalten
// „Sucht sich selbst einen Weg ins Internet“ – Logik ohne Arduino-Abhängigkeit (Test auf dem PC: tests/firmware/net_test.cpp):
//   route  Reihenfolge der WLANs: gespeicherte (bis zu 3) → offenes WLAN (wenn erlaubt) → wieder von vorn;
//          offene Netze, über die machsdir.io nicht erreichbar war (Anmeldeseite, kein Internet), eine Stunde meiden
//   buf    Messungen puffern, solange kein Weg da ist, und später mit Zeitstempel nachsenden (höchstens 48)
//   disp   Display-Modus: immer an / aus nach x Sekunden / nur bei Ereignis
// Gemeinsame Datei: tools/firmware/common → mit tools/dev/sync-firmware.sh in die Sketches kopieren.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace route {

static const int SAVED = 3;       // gespeicherte WLANs
static const int OPEN = SAVED;    // Index „offenes WLAN“
static const uint32_t TRY_MS = 20000;      // so lange auf eine Verbindung warten
static const uint32_t BAD_MS = 3600000UL;  // offenes Netz ohne Internet so lange meiden

/** Nächster Kandidat nach cur (-1 = von vorn): gespeicherte mit Namen, dann offenes WLAN; -1 = keiner. */
static int next(const bool have[SAVED], bool wopen, int cur) {
  for (int step = 1; step <= SAVED + 1; step++) {
    int i = (cur + step + SAVED + 1) % (SAVED + 1);
    if (cur < 0) i = step - 1;
    if (i < SAVED ? have[i] : wopen) return i;
  }
  return -1;
}

struct Bad {
  char ssid[33] = {0};
  uint32_t at = 0;
};
static Bad bad[4];

static void markBad(const char* ssid, uint32_t now) {
  int slot = 0;
  for (int i = 0; i < 4; i++) {
    if (strcmp(bad[i].ssid, ssid) == 0) { slot = i; break; }
    if (bad[i].at < bad[slot].at || !bad[i].ssid[0]) slot = i;
  }
  strncpy(bad[slot].ssid, ssid, 32);
  bad[slot].ssid[32] = 0;
  bad[slot].at = now ? now : 1;
}
static bool isBad(const char* ssid, uint32_t now) {
  for (const Bad& b : bad)
    if (b.ssid[0] && strcmp(b.ssid, ssid) == 0 && now - b.at < BAD_MS) return true;
  return false;
}

/** Bestes offenes Netz aus einer Suche (Index in der Liste) oder -1. */
static int pickOpen(int n, const char* const* ssids, const int* rssi, const bool* open, uint32_t now) {
  int best = -1;
  for (int i = 0; i < n; i++) {
    if (!open[i] || !ssids[i][0] || isBad(ssids[i], now)) continue;
    if (rssi[i] < -85) continue;  // zu schwach für eine stabile Verbindung
    if (best < 0 || rssi[i] > rssi[best]) best = i;
  }
  return best;
}

}  // namespace route

namespace buf {

static const int MAX = 48;
static const size_t LEN = 400;
struct Entry {
  uint32_t at;     // millis() der Messung
  char json[LEN];  // Messwerte (Objekt „sensors“)
};
static Entry ring[MAX];
static int head = 0, count = 0;
static uint32_t dropped = 0;

/** Messung merken; false, wenn sie zu groß ist. Volle Liste: älteste fällt weg. */
static bool push(uint32_t at, const char* json) {
  size_t l = strlen(json);
  if (l == 0 || l >= LEN) return false;
  int i = (head + count) % MAX;
  if (count == MAX) {
    head = (head + 1) % MAX;
    dropped++;
  } else {
    count++;
  }
  ring[i].at = at;
  memcpy(ring[i].json, json, l + 1);
  return true;
}
static const Entry* oldest() { return count ? &ring[head] : nullptr; }
static void pop() {
  if (!count) return;
  head = (head + 1) % MAX;
  count--;
}
/** Unix-Zeit der Messung aus der aktuellen Uhrzeit (0 = Uhr nicht gestellt). */
static uint32_t stamp(const Entry& e, uint32_t nowMs, uint32_t epochNow) {
  if (epochNow < 1700000000UL) return 0;
  return epochNow - (nowMs - e.at) / 1000;
}

}  // namespace buf

namespace disp {

enum Mode { ON = 0, TIMEOUT = 1, EVENT = 2 };
static int mode = ON;
static uint32_t sec = 30;
static uint32_t until = 0;
static bool lit = true;
static bool quiet = false;  // aus dem Tiefschlaf geweckt: dunkel bleiben, bis eine Taste/ein Ereignis weckt

/** Beim Start: an (Modus 0/1), aus (Modus 2). */
static void begin(int m, uint32_t s, uint32_t now) {
  mode = m < 0 || m > 2 ? ON : m;
  sec = s < 5 ? 5 : s > 3600 ? 3600 : s;
  lit = mode != EVENT;
  until = now + sec * 1000;
}
/** Taste oder Ereignis: Display für sec Sekunden an. */
static void wake(uint32_t now) {
  if (quiet) return;  // Messrunde aus dem Tiefschlaf: nur die Taste weckt (button)
  until = now + sec * 1000;
  lit = true;
}
/** Taste gedrückt: Display immer wecken, auch in einer Messrunde. */
static void button(uint32_t now) {
  quiet = false;
  wake(now);
}
/** Vom Zeitgeber/Melder aus dem Tiefschlaf geweckt: Display bleibt aus (auch im Modus „immer an“). */
static void stayDark() {
  quiet = true;
  lit = false;
}
/** Soll das Display jetzt leuchten? */
static bool on(uint32_t now) {
  if (quiet) return false;
  if (mode == ON) return true;
  if (lit && (int32_t)(now - until) >= 0) lit = false;
  return lit;
}

}  // namespace disp
