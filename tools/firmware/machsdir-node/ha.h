// machsdir.io – Home Assistant: MQTT Discovery (seit 1.18.0)
// Meldet Messwerte und Ausgänge eines Geräts bei Home Assistant an (homeassistant/<typ>/<gerät>/<objekt>/config).
// Nur mit EIGENEM Broker (Einstellung „mqtt“ = host[:port]) – den Broker von machsdir.io erreicht Home Assistant nicht.
// Themen des Geräts: <basis>/values (alle Messwerte als JSON), <basis>/<ausgang>/ha_state (ON/OFF bzw. 0–100), Befehle aus Home Assistant
// an <basis>/<ausgang>/ha ("ON", "OFF", "PRESS" oder 0–100), Verfügbarkeit <basis>/status (online/offline).
//
// Lizenz: MIT (wie die übrige Firmware)
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

namespace ha {

static bool cOn = false;                 // Discovery an (Weboberfläche oder aus machsdir.io)
static String cPre = "homeassistant";    // Discovery-Präfix (wie in Home Assistant eingestellt)

struct Kind { const char* key; const char* unit; const char* cls; };
// Einheit und Geräteklasse je Messwert (Schlüssel wie in sensors.h); unbekannte Werte ohne Klasse
static const Kind KINDS[] = {
    {"temperature", "°C", "temperature"}, {"humidity", "%", "humidity"},     {"pressure", "hPa", "pressure"},
    {"illuminance", "lx", "illuminance"}, {"moisture", "%", "moisture"},     {"co2", "ppm", "carbon_dioxide"},
    {"eco2", "ppm", nullptr},             {"tvoc", "ppb", nullptr},          {"pm1", "µg/m³", "pm1"},
    {"pm25", "µg/m³", "pm25"},            {"pm10", "µg/m³", "pm10"},         {"voltage", "V", "voltage"},
    {"current", "A", "current"},          {"power", "W", "power"},           {"energy", "kWh", "energy"},
    {"flow", "l/min", nullptr},           {"volume", "l", "water"},          {"rain", "mm", "precipitation"},
    {"rain_rate", "mm/h", "precipitation_intensity"}, {"per_min", "/min", nullptr}, {"weight", "kg", "weight"},
    {"distance", "cm", "distance"},       {"pitch", "°", nullptr},           {"roll", "°", nullptr},
    {"vibration", "g", nullptr},          {"gas", "%", nullptr},             {"gas_resistance", "kΩ", nullptr},
    {"resistance", "Ω", nullptr},         {"raw_mv", "mV", "voltage"},       {"light", "%", nullptr},
    {"speed", "km/h", "speed"},           {"alt", "m", "distance"},          {"sats", nullptr, nullptr},
};
// Ja/Nein-Werte → binary_sensor
static const char* binClass(const char* k) {
  if (!strcmp(k, "motion")) return "motion";
  if (!strcmp(k, "open")) return "door";
  if (!strcmp(k, "leak")) return "moisture";
  return nullptr;
}
static const Kind* kind(const char* k) {
  for (const Kind& x : KINDS)
    if (!strcmp(x.key, k)) return &x;
  return nullptr;
}
// Werte, die Home Assistant nicht als Sensor braucht (Rohwerte, Koordinaten als eigener Tracker wären zu viel)
static bool skip(const char* k) {
  return !strcmp(k, "raw") || !strcmp(k, "lat") || !strcmp(k, "lon") || !strcmp(k, "hdop") || !strcmp(k, "pulses");
}

// Nur a–z, 0–9 und _ (für object_id/unique_id und Themen)
static String id(const String& s) {
  String o;
  for (size_t i = 0; i < s.length() && o.length() < 40; i++) {
    char c = tolower((unsigned char)s.charAt(i));
    o += (!(c & 0x80) && isalnum((unsigned char)c)) ? c : '_';
  }
  return o;
}

typedef bool (*Pub)(const String& topic, const String& payload, bool retain);

struct Dev { String node, name, model, fw, url, base; };

static String sent = "";      // angemeldete Konfig-Themen (";"-getrennt) – zum Abmelden
static String sigSens = "";   // zuletzt angemeldete Messwerte (Modul:Wert,…)
static String sigAct = "";    // zuletzt angemeldete Ausgänge

// Geräte-ID für Home Assistant (machsdir-xxxxxx → machsdir_xxxxxx)
static String nid(const Dev& v) {
  String n = id(v.node);
  return n.indexOf("machsdir") == 0 ? n : "machsdir_" + n;
}

static void devJson(JsonObject d, const Dev& v) {
  d["ids"].to<JsonArray>().add(nid(v));
  d["name"] = v.name.length() ? v.name : v.node;
  d["mf"] = "machsdir";
  d["mdl"] = v.model;
  d["sw"] = v.fw;
  if (v.url.length()) d["cu"] = v.url;
}

static bool put(Pub pub, const String& comp, const Dev& v, const String& obj, JsonDocument& doc) {
  String t = cPre + "/" + comp + "/" + nid(v) + "/" + obj + "/config";
  doc["uniq_id"] = nid(v) + "_" + obj;
  doc["obj_id"] = id(v.name.length() ? v.name : v.node) + "_" + obj;
  doc["avty_t"] = v.base + "/status";
  devJson(doc["dev"].to<JsonObject>(), v);
  String p;
  serializeJson(doc, p);
  if (!pub(t, p, true)) return false;
  if (sent.indexOf(t + ";") < 0 && sent.length() < 3000) sent += t + ";";
  return true;
}

// Messwerte anmelden, wenn sich die Liste geändert hat (oder force nach dem Verbinden)
static void sensors(Pub pub, const Dev& v, const String& liveJson, bool force) {
  JsonDocument d;
  if (deserializeJson(d, liveJson)) return;
  String sig;
  for (JsonPair m : d.as<JsonObject>()) {
    if (!m.value().is<JsonObject>()) continue;
    for (JsonPair f : m.value().as<JsonObject>()) sig += String(m.key().c_str()) + ":" + f.key().c_str() + ",";
  }
  if (!force && sig == sigSens) return;
  int mods = 0;
  for (JsonPair m : d.as<JsonObject>()) if (m.value().is<JsonObject>()) mods++;
  bool ok = true;
  for (JsonPair m : d.as<JsonObject>()) {
    if (!m.value().is<JsonObject>()) continue;
    String mk = m.key().c_str();
    String mod = mk.substring(0, mk.indexOf(':') < 0 ? mk.length() : mk.indexOf(':'));
    for (JsonPair f : m.value().as<JsonObject>()) {
      const char* fk = f.key().c_str();
      if (skip(fk)) continue;
      bool bin = f.value().is<bool>();
      if (!bin && !f.value().is<float>()) continue;
      JsonDocument c;
      String obj = id(mk + "_" + fk);
      String nm = fk;
      if (mods > 1) nm += " (" + mod + ")";
      c["name"] = nm;
      c["stat_t"] = v.base + "/values";
      String path = "value_json['" + mk + "']['" + fk + "']";
      if (bin) {
        c["val_tpl"] = "{{ 'ON' if " + path + " else 'OFF' }}";
        const char* bc = binClass(fk);
        if (bc) c["dev_cla"] = bc;
        ok &= put(pub, "binary_sensor", v, obj, c);
      } else {
        c["val_tpl"] = "{{ " + path + " }}";
        const Kind* k = kind(fk);
        if (k && k->unit) c["unit_of_meas"] = k->unit;
        if (k && k->cls) c["dev_cla"] = k->cls;
        c["stat_cla"] = (k && k->cls && !strcmp(k->cls, "energy")) ? "total_increasing" : "measurement";
        ok &= put(pub, "sensor", v, obj, c);
      }
    }
  }
  if (ok) sigSens = sig;
}

// Ausgänge: Relais → switch, Impuls → button, PWM → number (0–100 %)
struct Out { const char* key; const char* type; };
static void outputs(Pub pub, const Dev& v, const Out* list, int n, bool force) {
  String sig;
  for (int i = 0; i < n; i++) sig += String(list[i].key) + ":" + list[i].type + ",";
  if (!force && sig == sigAct) return;
  bool ok = true;
  for (int i = 0; i < n; i++) {
    JsonDocument c;
    String k = list[i].key;
    c["name"] = k;
    c["cmd_t"] = v.base + "/" + k + "/ha";
    String obj = "out_" + id(k);
    if (!strcmp(list[i].type, "pulse")) {
      c["pl_prs"] = "PRESS";
      ok &= put(pub, "button", v, obj, c);
    } else if (!strcmp(list[i].type, "pwm")) {
      c["stat_t"] = v.base + "/" + k + "/ha_state";
      c["min"] = 0;
      c["max"] = 100;
      c["unit_of_meas"] = "%";
      c["mode"] = "slider";
      ok &= put(pub, "number", v, obj, c);
    } else {
      c["stat_t"] = v.base + "/" + k + "/ha_state";
      c["pl_on"] = "ON";
      c["pl_off"] = "OFF";
      ok &= put(pub, "switch", v, obj, c);
    }
  }
  if (ok) sigAct = sig;
}

// Alles wieder abmelden (leere Nachricht, gespeichert) – wenn Discovery ausgeschaltet wird
static int clear(Pub pub) {
  int n = 0, st = 0;
  for (int i = 0; i < (int)sent.length(); i++)
    if (sent.charAt(i) == ';') {
      if (i > st && pub(sent.substring(st, i), "", true)) n++;
      st = i + 1;
    }
  sent = "";
  sigSens = "";
  sigAct = "";
  return n;
}

// Befehl aus Home Assistant: <basis>/<ausgang>/ha → Schlüssel und Wert (ON/PRESS = 1, OFF = 0, Zahl 0–100)
static bool command(const char* topic, const String& base, const byte* p, unsigned len, char* key, size_t size, int& val) {
  size_t bl = base.length();
  if (strncmp(topic, base.c_str(), bl) != 0 || topic[bl] != '/') return false;
  const char* k = topic + bl + 1;
  const char* sl = strchr(k, '/');
  if (!sl || strcmp(sl, "/ha") != 0) return false;
  size_t l = (size_t)(sl - k);
  if (l < 1 || l >= size) return false;
  memcpy(key, k, l);
  key[l] = 0;
  char b[12];
  size_t n = len < sizeof b - 1 ? len : sizeof b - 1;
  memcpy(b, p, n);
  b[n] = 0;
  if (!strcasecmp(b, "ON") || !strcasecmp(b, "PRESS")) val = 1;
  else if (!strcasecmp(b, "OFF")) val = 0;
  else {
    char* e;
    long x = strtol(b, &e, 10);
    if (e == b) return false;
    val = x < 0 ? 0 : x > 100 ? 100 : (int)x;
  }
  return true;
}

}  // namespace ha
