// Copyright (c) 2026 Joachim Sicker – machsdir.io · MIT-Lizenz (siehe LICENSE) · Hinweis auf machsdir.io bei Weitergabe bitte erhalten
// Aktoren (Ausgänge) der Selbstbau-Firmware: Relais (an/aus), Impuls (Taster, z. B. Tor) und Dimmer/PWM (0–100 %).
// Ohne Arduino-Abhängigkeit – das Schalten der Pins und das Merken der Zähler übernimmt der Sketch über Rückrufe.
// Im Test auf dem PC: g++ -std=c++17 -Itools/firmware/common tests/firmware/act_test.cpp (tests/diy.php).
// Gemeinsame Datei: tools/firmware/common → mit tools/dev/sync-firmware.sh in die Sketches kopieren.
//
// Einstellung „acts“ (eine Zeile, Einträge mit ; getrennt):   name:art:pin[:umgekehrt[:ms[:abschalten]]]
//   relais1:relay:26:1      Relais an GPIO 26, aktiv bei LOW (viele Relaisplatinen)
//   tor:pulse:27:0:500      Impuls 500 ms an GPIO 27
//   luefter:pwm:25          Dimmer/PWM an GPIO 25
//   heizung:relay:26:0:0:30 Relais, schaltet nach 30 Minuten ohne Kontakt zu machsdir.io aus (ab 1.10)
//
// Abschalten bei Verbindungsverlust (ab 1.10, je Ausgang, 0 = aus, höchstens 1440 Minuten):
//   Hat das Gerät so lange keinen Kontakt zu machsdir.io (Bericht, Abfrage oder MQTT) und wurde der Ausgang auch nicht
//   am Gerät selbst geschaltet, geht Relais/Dimmer in den sicheren Zustand „aus“ bzw. 0 %. Er bleibt aus, bis ein
//   neuer Befehl kommt – auch wenn die Verbindung zurückkehrt. Impulse sind ohnehin nach Millisekunden vorbei.
// Name: a–z, 0–9, _ (höchstens 24 Zeichen). Höchstens 8 Ausgänge.
//
// Befehle von machsdir.io (MQTT …/<name>/set oder HTTP-Antwort "act"): {"v":true|false|0..100,"seq":n[,"ms":500][,"age":s]}
//   - nur übernommen, wenn seq größer ist als der zuletzt übernommene (alte/doppelte Befehle werden ignoriert);
//     nach einem Neustart stellt der erste Befehl mit gleichem Zähler Relais/Dimmer wieder her (Zähler bleibt im Flash)
//   - Impulse nur, wenn sie höchstens 60 s alt sind (kein Tor-Öffnen nach Stromausfall)
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace act {

enum Type : uint8_t { RELAY = 0, PULSE = 1, PWM = 2 };
static const int MAX = 8;
static const uint32_t PULSE_MAX_AGE = 60;   // Sekunden
static const int PULSE_MIN = 50, PULSE_MAX = 30000, PULSE_DEFAULT = 500;

struct Act {
  char key[25];
  Type type;
  int pin;
  bool inv;     // aktiv bei LOW
  int ms;       // Impulsdauer (Vorgabe)
  bool on;      // Relais/Impuls
  int val;      // PWM 0..100
  uint32_t seq; // zuletzt übernommener Befehl von machsdir.io
  uint32_t pulseEnd;
  bool fresh;   // seit dem Start noch kein Befehl: gleicher Zähler stellt Relais/Dimmer wieder her (nicht Impulse)
  int fs;       // Abschalten nach so vielen Minuten ohne Kontakt (0 = aus)
  bool tripped; // wegen Verbindungsverlust abgeschaltet (bis zum nächsten Befehl)
  uint32_t localAt;  // zuletzt am Gerät geschaltet (zählt wie Kontakt)
};
static const int FS_MAX = 1440;

static Act list[MAX];
static int n = 0;
// Rückrufe des Sketches: Pin schalten (Zustand hat sich geändert), Zähler dauerhaft merken
static void (*out)(const Act&) = nullptr;
static void (*saveSeq)(const Act&) = nullptr;
static bool dirty = false;  // Zustand geändert → melden (MQTT state bzw. Bericht)
static bool tell = false;   // am Gerät geändert (Weboberfläche, Taste, Abschaltung) → machsdir.io auch per HTTP sofort melden
static uint32_t lastContact = 0;  // millis() des letzten Kontakts zu machsdir.io (0 = seit dem Start keiner)

static const char* typeName(Type t) { return t == PULSE ? "pulse" : t == PWM ? "pwm" : "relay"; }

static bool validKey(const char* k, size_t len) {
  if (len < 1 || len > 24) return false;
  for (size_t i = 0; i < len; i++) {
    char c = k[i];
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) return false;
  }
  return true;
}

static Act* find(const char* key) {
  for (int i = 0; i < n; i++)
    if (strcmp(list[i].key, key) == 0) return &list[i];
  return nullptr;
}

// Pin auf den Ruhezustand bzw. aktuellen Zustand bringen
static void drive(Act& a) {
  if (out) out(a);
}

/**
 * Einstellung lesen. Ungültige Einträge werden übersprungen.
 * isPin(pin) prüft, ob der Pin als Ausgang taugt (nullptr = alle ≥ 0).
 * @return Anzahl der Ausgänge
 */
static int parse(const char* spec, bool (*isPin)(int) = nullptr) {
  n = 0;
  if (!spec) return 0;
  const char* p = spec;
  while (*p && n < MAX) {
    const char* end = strchr(p, ';');
    size_t len = end ? (size_t)(end - p) : strlen(p);
    char item[80];
    if (len > 0 && len < sizeof(item)) {
      memcpy(item, p, len);
      item[len] = 0;
      char* parts[6] = {nullptr};
      int k = 0;
      char* s = item;
      parts[k++] = s;
      while (*s && k < 6) {
        if (*s == ':') { *s = 0; parts[k++] = s + 1; }
        s++;
      }
      Act a;
      memset(&a, 0, sizeof(a));
      bool ok = k >= 3 && validKey(parts[0], strlen(parts[0])) && !find(parts[0]);
      if (ok) {
        strncpy(a.key, parts[0], 24);
        if (strcmp(parts[1], "relay") == 0) a.type = RELAY;
        else if (strcmp(parts[1], "pulse") == 0) a.type = PULSE;
        else if (strcmp(parts[1], "pwm") == 0) a.type = PWM;
        else ok = false;
        char* e = nullptr;
        a.pin = (int)strtol(parts[2], &e, 10);
        if (!*parts[2] || *e || a.pin < 0 || (isPin && !isPin(a.pin))) ok = false;
        for (int i = 0; ok && i < n; i++) if (list[i].pin == a.pin) ok = false;  // Pin doppelt
        a.inv = k >= 4 && strcmp(parts[3], "1") == 0;
        a.ms = k >= 5 ? atoi(parts[4]) : 0;
        if (a.ms <= 0) a.ms = PULSE_DEFAULT;
        if (a.ms < PULSE_MIN) a.ms = PULSE_MIN;
        if (a.ms > PULSE_MAX) a.ms = PULSE_MAX;
        a.fs = k >= 6 ? atoi(parts[5]) : 0;
        if (a.fs < 0 || a.type == PULSE) a.fs = 0;
        if (a.fs > FS_MAX) a.fs = FS_MAX;
      }
      if (ok) list[n++] = a;
    }
    if (!end) break;
    p = end + 1;
  }
  return n;
}

// Einstellung prüfen, ohne die laufenden Ausgänge anzufassen: Anzahl gültiger Einträge
static int check(const char* spec, bool (*isPin)(int) = nullptr) {
  static Act keep[MAX];
  int kn = n;
  memcpy(keep, list, sizeof(list));
  int r = parse(spec, isPin);
  memcpy(list, keep, sizeof(list));
  n = kn;
  return r;
}

// Einstellung wieder als Zeile (für die Weboberfläche)
static void spec(char* buf, size_t size) {
  size_t o = 0;
  buf[0] = 0;
  for (int i = 0; i < n && o < size; i++) {
    const Act& a = list[i];
    int w = a.type == PULSE ? snprintf(buf + o, size - o, "%s%s:%s:%d:%d:%d", i ? ";" : "", a.key, typeName(a.type), a.pin, a.inv ? 1 : 0, a.ms)
          : a.fs > 0        ? snprintf(buf + o, size - o, "%s%s:%s:%d:%d:0:%d", i ? ";" : "", a.key, typeName(a.type), a.pin, a.inv ? 1 : 0, a.fs)
                            : snprintf(buf + o, size - o, "%s%s:%s:%d:%d", i ? ";" : "", a.key, typeName(a.type), a.pin, a.inv ? 1 : 0);
    if (w < 0) break;
    o += (size_t)w;
  }
}

// Start: alle Ausgänge aus (Relais/Impuls) bzw. 0 % – den letzten Sollwert liefert machsdir.io gleich nach
static void begin() {
  for (int i = 0; i < n; i++) {
    list[i].on = false;
    list[i].val = 0;
    list[i].pulseEnd = 0;
    list[i].fresh = true;
    list[i].tripped = false;
    list[i].localAt = 0;
    drive(list[i]);
  }
}

static void setOn(Act& a, bool on, uint32_t now, int ms) {
  if (a.type == PULSE) {
    if (!on) {
      if (a.on) { a.on = false; drive(a); dirty = true; }
      return;
    }
    int d = ms > 0 ? ms : a.ms;
    if (d < PULSE_MIN) d = PULSE_MIN;
    if (d > PULSE_MAX) d = PULSE_MAX;
    a.on = true;
    a.pulseEnd = now + (uint32_t)d;
    if (a.pulseEnd == 0) a.pulseEnd = 1;
    drive(a);
    dirty = true;
    return;
  }
  if (a.on == on) return;
  a.on = on;
  drive(a);
  dirty = true;
}

static void setVal(Act& a, int v) {
  if (v < 0) v = 0;
  if (v > 100) v = 100;
  if (a.val == v) return;
  a.val = v;
  a.on = v > 0;
  drive(a);
  dirty = true;
}

enum Result { IGNORED = 0, APPLIED = 1, OLD = 2, EXPIRED = 3, UNKNOWN = 4 };

/**
 * Befehl von machsdir.io übernehmen.
 * isNum: Wert ist eine Zahl (num), sonst Wahrheitswert (b). age: Alter in Sekunden (MQTT: 0).
 */
static Result apply(const char* key, bool isNum, int num, bool b, uint32_t seq, uint32_t age, int ms, uint32_t now) {
  Act* a = find(key);
  if (!a) return UNKNOWN;
  bool restore = a->fresh && a->type != PULSE && seq == a->seq && seq > 0;
  if (seq <= a->seq && !restore) return OLD;
  a->fresh = false;
  a->tripped = false;  // neuer Befehl: Abschaltung aufgehoben
  if (seq != a->seq) {
    a->seq = seq;
    if (saveSeq) saveSeq(*a);
  }
  if (a->type == PULSE && age > PULSE_MAX_AGE) return EXPIRED;
  if (a->type == PWM) {
    setVal(*a, isNum ? num : (b ? 100 : 0));
  } else {
    setOn(*a, isNum ? num != 0 : b, now, ms);
  }
  dirty = true;  // auch ohne Änderung bestätigen (machsdir.io wartet auf seq)
  return APPLIED;
}

// Am Gerät geschaltet (Weboberfläche): Zähler bleibt, machsdir.io übernimmt den Zustand aus dem Bericht
static bool local(const char* key, int v, uint32_t now) {
  Act* a = find(key);
  if (!a) return false;
  if (a->type == PWM) setVal(*a, v);
  else setOn(*a, v != 0, now, 0);
  a->fresh = false;
  a->tripped = false;
  a->localAt = now ? now : 1;  // am Gerät geschaltet: zählt für diesen Ausgang wie Kontakt
  dirty = true;
  tell = true;
  return true;
}

// Regelmäßig aufrufen: beendet Impulse
static void loop(uint32_t now) {
  for (int i = 0; i < n; i++) {
    Act& a = list[i];
    if (a.type == PULSE && a.on && (int32_t)(now - a.pulseEnd) >= 0) {
      a.on = false;
      a.pulseEnd = 0;
      drive(a);
      dirty = true;
    }
  }
}

// Kontakt zu machsdir.io (Bericht mit HTTP 200, Abfrage mit HTTP 200, MQTT verbunden)
static void contact(uint32_t now) { lastContact = now ? now : 1; }

/**
 * Regelmäßig aufrufen: schaltet Relais/Dimmer mit eingestellter Frist in den sicheren Zustand, wenn so lange weder
 * Kontakt zu machsdir.io bestand noch am Gerät geschaltet wurde. Gibt die Anzahl abgeschalteter Ausgänge zurück.
 */
static int failsafe(uint32_t now) {
  int c = 0;
  for (int i = 0; i < n; i++) {
    Act& a = list[i];
    if (a.fs <= 0 || a.type == PULSE || a.tripped || !(a.on || a.val > 0)) continue;
    uint32_t ref = lastContact > a.localAt ? lastContact : a.localAt;  // 0 = seit dem Start kein Kontakt
    if ((uint32_t)(now - ref) < (uint32_t)a.fs * 60000UL) continue;
    a.tripped = true;
    if (a.type == PWM) { a.val = 0; a.on = false; } else { a.on = false; }
    drive(a);
    dirty = true;
    tell = true;
    c++;
  }
  return c;
}

// Zähler für den Bericht: direkt nach dem Start 0 – sonst übernähme machsdir.io den Ruhezustand „aus“ in den Baustein,
// bevor das Gerät den letzten Sollwert wiederhergestellt hat
static uint32_t reportSeq(const Act& a) { return a.fresh ? 0 : a.seq; }

// Pegel für den Pin (Relais/Impuls) bzw. Tastverhältnis 0..255 (PWM)
static int level(const Act& a) {
  if (a.type == PWM) {
    int d = a.val * 255 / 100;
    return a.inv ? 255 - d : d;
  }
  return a.on != a.inv ? 1 : 0;
}

// Zustand als JSON-Objekt (MQTT …/state, ohne Klammern um mehrere): {"on":true,"seq":3} bzw. {"val":40,"seq":3}
static int stateJson(const Act& a, char* buf, size_t size) {
  if (a.type == PWM) return snprintf(buf, size, "{\"val\":%d,\"seq\":%lu}", a.val, (unsigned long)a.seq);
  return snprintf(buf, size, "{\"on\":%s,\"seq\":%lu}", a.on ? "true" : "false", (unsigned long)a.seq);
}

// Zähler aus dem Speicher wiederherstellen ("relais1=5;tor=3")
static void loadSeqs(const char* s) {
  if (!s) return;
  const char* p = s;
  while (*p) {
    const char* eq = strchr(p, '=');
    if (!eq) break;
    char k[25];
    size_t l = (size_t)(eq - p);
    if (l > 0 && l < sizeof(k)) {
      memcpy(k, p, l);
      k[l] = 0;
      Act* a = find(k);
      if (a) a->seq = (uint32_t)strtoul(eq + 1, nullptr, 10);
    }
    const char* semi = strchr(eq, ';');
    if (!semi) break;
    p = semi + 1;
  }
}
static void seqs(char* buf, size_t size) {
  size_t o = 0;
  buf[0] = 0;
  for (int i = 0; i < n && o < size; i++) {
    int w = snprintf(buf + o, size - o, "%s%s=%lu", i ? ";" : "", list[i].key, (unsigned long)list[i].seq);
    if (w < 0) break;
    o += (size_t)w;
  }
}

// Topic …/<name>/set → name (in buf); false, wenn das Topic nicht passt
static bool keyFromTopic(const char* topic, const char* base, char* buf, size_t size) {
  size_t bl = strlen(base);
  if (strncmp(topic, base, bl) != 0 || topic[bl] != '/') return false;
  const char* k = topic + bl + 1;
  const char* sl = strchr(k, '/');
  if (!sl || strcmp(sl, "/set") != 0) return false;
  size_t l = (size_t)(sl - k);
  if (!validKey(k, l) || l >= size) return false;
  memcpy(buf, k, l);
  buf[l] = 0;
  return true;
}

}  // namespace act
