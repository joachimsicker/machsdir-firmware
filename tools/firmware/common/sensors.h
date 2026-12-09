// Sensor-Treiber für machsdir Sensor. Jeder Sensor liefert ein JSON-Objekt mit seinen Feldern,
// der Schlüssel ist „typ:kennung“ (so erwartet es machsdir, siehe app/Integrations/Diy.php).
// Gemeinsame Datei: tools/firmware/common → mit tools/dev/sync-firmware.sh in die Sketches kopieren.
#pragma once
#include <Arduino.h>
#include "compat.h"
#include "boards.h"
#include <Wire.h>
#include <algorithm>
#include <cmath>
#include <ArduinoJson.h>
#include <OneWire.h>
#include <DallasTemperature.h>

namespace sens {

// ---------------- Einstellungen der Module ----------------
struct Mods {
  int sda = 21, scl = 22;
  bool ds = false;     int dsPin = 4;
  bool bh = false;
  bool bme = false;
  bool pir = false;    int pirPin = 27;
  bool con = false;    int conPin = 26;  bool conInv = false;
  bool soil = false;   int soilPin = 34; int soilDry = 2800, soilWet = 1200;
  bool ldr = false;    int ldrPin = 35;
  bool sr = false;     int trig = 5, echo = 18;
};

static Mods m;
static TwoWire* bus = &Wire;

// Standard-Pins des Boards (common/boards.h, MD_DEF)
static void defaults() {
  m = Mods();
  m.sda = MD_DEF[0]; m.scl = MD_DEF[1]; m.dsPin = MD_DEF[2]; m.pirPin = MD_DEF[3]; m.conPin = MD_DEF[4];
  m.soilPin = MD_DEF[5]; m.ldrPin = MD_DEF[6]; m.trig = MD_DEF[7]; m.echo = MD_DEF[8];
}

static void fromJson(const String& s) {
  JsonDocument d;
  if (s.length() == 0 || deserializeJson(d, s)) return;
  auto I = [&](const char* k, int& v) { if (!d[k].isNull()) v = d[k].as<int>(); };
  auto B = [&](const char* k, bool& v) { if (!d[k].isNull()) v = d[k].as<bool>(); };
  I("sda", m.sda); I("scl", m.scl);
  B("ds18b20", m.ds); I("ds_pin", m.dsPin);
  B("bh1750", m.bh);
  B("bme280", m.bme);
  B("pir", m.pir); I("pir_pin", m.pirPin);
  B("contact", m.con); I("contact_pin", m.conPin); B("contact_inv", m.conInv);
  B("soil", m.soil); I("soil_pin", m.soilPin); I("soil_dry", m.soilDry); I("soil_wet", m.soilWet);
  B("ldr", m.ldr); I("ldr_pin", m.ldrPin);
  B("hcsr04", m.sr); I("trig", m.trig); I("echo", m.echo);
}

static void toJson(JsonObject o) {
  o["sda"] = m.sda; o["scl"] = m.scl;
  o["ds18b20"] = m.ds; o["ds_pin"] = m.dsPin;
  o["bh1750"] = m.bh;
  o["bme280"] = m.bme;
  o["pir"] = m.pir; o["pir_pin"] = m.pirPin;
  o["contact"] = m.con; o["contact_pin"] = m.conPin; o["contact_inv"] = m.conInv;
  o["soil"] = m.soil; o["soil_pin"] = m.soilPin; o["soil_dry"] = m.soilDry; o["soil_wet"] = m.soilWet;
  o["ldr"] = m.ldr; o["ldr_pin"] = m.ldrPin;
  o["hcsr04"] = m.sr; o["trig"] = m.trig; o["echo"] = m.echo;
}

// ---------------- I²C-Hilfen ----------------
static bool i2cWrite(uint8_t a, uint8_t reg, uint8_t v) {
  bus->beginTransmission(a);
  bus->write(reg);
  bus->write(v);
  return bus->endTransmission() == 0;
}
static bool i2cRead(uint8_t a, uint8_t reg, uint8_t* buf, size_t n) {
  bus->beginTransmission(a);
  bus->write(reg);
  if (bus->endTransmission(false) != 0) return false;
  if (bus->requestFrom(a, (uint8_t)n) != n) return false;
  for (size_t i = 0; i < n; i++) buf[i] = (uint8_t)bus->read();
  return true;
}
static bool present(uint8_t a) {
  bus->beginTransmission(a);
  return bus->endTransmission() == 0;
}

// ---------------- BH1750 ----------------
static uint8_t bhAddr = 0;
static void bhBegin() {
  bhAddr = present(0x23) ? 0x23 : (present(0x5C) ? 0x5C : 0);
  if (!bhAddr) return;
  bus->beginTransmission(bhAddr);
  bus->write(0x01);  // einschalten
  bus->endTransmission();
  bus->beginTransmission(bhAddr);
  bus->write(0x10);  // fortlaufend, hohe Auflösung (1 lx, 120 ms)
  bus->endTransmission();
}
static bool bhRead(float& lx) {
  if (!bhAddr) return false;
  if (bus->requestFrom(bhAddr, (uint8_t)2) != 2) return false;
  uint16_t raw = ((uint16_t)bus->read() << 8) | (uint16_t)bus->read();
  lx = raw / 1.2f;
  return true;
}

// ---------------- BME280 / BMP280 (Formeln aus dem Bosch-Datenblatt) ----------------
static uint8_t bmeAddr = 0;
static bool bmeHum = false;
static uint16_t T1, P1;
static int16_t T2, T3, P2, P3, P4, P5, P6, P7, P8, P9, H2, H4, H5;
static uint8_t H1, H3;
static int8_t H6;

static void bmeBegin() {
  for (uint8_t a : {(uint8_t)0x76, (uint8_t)0x77}) {
    uint8_t id = 0;
    if (i2cRead(a, 0xD0, &id, 1) && (id == 0x60 || id == 0x58)) {
      bmeAddr = a;
      bmeHum = id == 0x60;
      break;
    }
  }
  if (!bmeAddr) return;
  uint8_t c[26];
  if (!i2cRead(bmeAddr, 0x88, c, 26)) { bmeAddr = 0; return; }
  auto u16 = [&](int i) { return (uint16_t)(c[i] | (c[i + 1] << 8)); };
  auto s16 = [&](int i) { return (int16_t)u16(i); };
  T1 = u16(0); T2 = s16(2); T3 = s16(4);
  P1 = u16(6); P2 = s16(8); P3 = s16(10); P4 = s16(12); P5 = s16(14); P6 = s16(16); P7 = s16(18); P8 = s16(20); P9 = s16(22);
  H1 = c[25];
  if (bmeHum) {
    uint8_t h[7];
    if (i2cRead(bmeAddr, 0xE1, h, 7)) {
      H2 = (int16_t)(h[0] | (h[1] << 8));
      H3 = h[2];
      H4 = (int16_t)(((int16_t)(int8_t)h[3] * 16) | (h[4] & 0x0F));
      H5 = (int16_t)(((int16_t)(int8_t)h[5] * 16) | (h[4] >> 4));
      H6 = (int8_t)h[6];
    }
    i2cWrite(bmeAddr, 0xF2, 0x01);  // Feuchte x1 (muss vor ctrl_meas)
  }
  i2cWrite(bmeAddr, 0xF5, 0xA0);  // 1 s Pause, kein Filter
  i2cWrite(bmeAddr, 0xF4, 0x27);  // Temp x1, Druck x1, Dauerbetrieb
}

static bool bmeRead(float& t, float& p, float& h) {
  if (!bmeAddr) return false;
  uint8_t d[8];
  if (!i2cRead(bmeAddr, 0xF7, d, bmeHum ? 8 : 6)) return false;
  int32_t adcP = ((int32_t)d[0] << 12) | ((int32_t)d[1] << 4) | (d[2] >> 4);
  int32_t adcT = ((int32_t)d[3] << 12) | ((int32_t)d[4] << 4) | (d[5] >> 4);
  if (adcT == 0x80000) return false;  // noch keine Messung
  int32_t v1 = ((((adcT >> 3) - ((int32_t)T1 << 1))) * (int32_t)T2) >> 11;
  int32_t v2 = (((((adcT >> 4) - (int32_t)T1) * ((adcT >> 4) - (int32_t)T1)) >> 12) * (int32_t)T3) >> 14;
  int32_t fine = v1 + v2;
  t = ((fine * 5 + 128) >> 8) / 100.0f;

  int64_t a = (int64_t)fine - 128000;
  int64_t b = a * a * (int64_t)P6;
  b = b + ((a * (int64_t)P5) << 17);
  b = b + (((int64_t)P4) << 35);
  a = ((a * a * (int64_t)P3) >> 8) + ((a * (int64_t)P2) << 12);
  a = ((((int64_t)1) << 47) + a) * ((int64_t)P1) >> 33;
  p = NAN;
  if (a != 0) {
    int64_t q = 1048576 - adcP;
    q = (((q << 31) - b) * 3125) / a;
    int64_t c1 = (((int64_t)P9) * (q >> 13) * (q >> 13)) >> 25;
    int64_t c2 = (((int64_t)P8) * q) >> 19;
    q = ((q + c1 + c2) >> 8) + (((int64_t)P7) << 4);
    p = (float)q / 256.0f / 100.0f;
  }

  h = NAN;
  if (bmeHum) {
    int32_t adcH = ((int32_t)d[6] << 8) | d[7];
    int32_t x = fine - (int32_t)76800;
    x = (((((adcH << 14) - (((int32_t)H4) << 20) - (((int32_t)H5) * x)) + (int32_t)16384) >> 15) *
         (((((((x * (int32_t)H6) >> 10) * (((x * (int32_t)H3) >> 11) + (int32_t)32768)) >> 10) + (int32_t)2097152) * (int32_t)H2 + 8192) >> 14));
    x = x - (((((x >> 15) * (x >> 15)) >> 7) * (int32_t)H1) >> 4);
    x = x < 0 ? 0 : (x > 419430400 ? 419430400 : x);
    h = (x >> 12) / 1024.0f;
  }
  return true;
}

// ---------------- DS18B20 ----------------
static OneWire* ow = nullptr;
static DallasTemperature* dt = nullptr;
static uint8_t dsCount = 0;
static DeviceAddress dsAddr[8];
static uint32_t dsAsked = 0;

static void dsBegin() {
  ow = new OneWire(m.dsPin);
  dt = new DallasTemperature(ow);
  dt->begin();
  dsCount = 0;
  for (uint8_t i = 0; i < dt->getDeviceCount() && dsCount < 8; i++)
    if (dt->getAddress(dsAddr[dsCount], i)) dsCount++;
  dt->setResolution(12);
  dt->setWaitForConversion(false);
  dt->requestTemperatures();
  dsAsked = millis();
}

static String hexAddr(const uint8_t* a) {
  static const char* H = "0123456789abcdef";
  String s;
  for (int i = 0; i < 8; i++) {
    s += H[a[i] >> 4];
    s += H[a[i] & 15];
  }
  return s;
}

// ---------------- Ultraschall ----------------
static float srRead() {
  float best[3];
  int n = 0;
  for (int i = 0; i < 3; i++) {
    digitalWrite(m.trig, LOW);
    delayMicroseconds(3);
    digitalWrite(m.trig, HIGH);
    delayMicroseconds(10);
    digitalWrite(m.trig, LOW);
    unsigned long us = pulseIn(m.echo, HIGH, 30000);
    if (us > 0) best[n++] = us / 58.0f;
    delay(30);
  }
  if (n == 0) return NAN;
  std::sort(best, best + n);
  return best[n / 2];  // Median gegen Ausreißer
}

static int adcMv(int pin) {
  uint32_t s = 0;
  for (int i = 0; i < 8; i++) s += md_adc_mv(pin);
  return (int)(s / 8);
}

// ---------------- Start, Ereignisse, Messen ----------------
static int lastPir = -1, lastCon = -1;
static int soilMv = 0;

static void begin() {
  md_adc_begin();
  if (m.bh || m.bme) {
#if defined(MD_HELTEC)
    bus = md_i2c(m.sda, m.scl, true);  // Wire gehört dem Display
#else
    bus = md_i2c(m.sda, m.scl, false);
#endif
    if (m.bh) bhBegin();
    if (m.bme) bmeBegin();
  }
  if (m.ds) dsBegin();
  if (m.pir) pinMode(m.pirPin, INPUT);
  if (m.con) pinMode(m.conPin, INPUT_PULLUP);
  if (m.sr) {
    pinMode(m.trig, OUTPUT);
    digitalWrite(m.trig, LOW);
    pinMode(m.echo, INPUT);
  }
}

static bool pirNow() { return digitalRead(m.pirPin) == HIGH; }
static bool conOpen() { return (digitalRead(m.conPin) == HIGH) != m.conInv; }

// true, wenn sich Bewegung oder Kontakt geändert hat (→ sofort melden)
static bool changed() {
  bool c = false;
  if (m.pir) {
    int v = pirNow();
    if (lastPir >= 0 && v != lastPir) c = true;
    lastPir = v;
  }
  if (m.con) {
    int v = conOpen();
    if (lastCon >= 0 && v != lastCon) c = true;
    lastCon = v;
  }
  return c;
}

// Alle aktiven Sensoren lesen und in o eintragen. Liefert die Zahl gefundener Sensoren.
static int read(JsonObject o) {
  int n = 0;
  if (m.ds && dt) {
    if (millis() - dsAsked < 800) delay(800 - (millis() - dsAsked));
    for (uint8_t i = 0; i < dsCount; i++) {
      float c = dt->getTempC(dsAddr[i]);
      if (c > -100 && c < 125 && c != 85.0f) {
        o["ds18b20:" + hexAddr(dsAddr[i])]["temperature"] = roundf(c * 100) / 100;
        n++;
      }
    }
    dt->requestTemperatures();  // nächste Messung läuft im Hintergrund
    dsAsked = millis();
  }
  float a, b, c;
  if (m.bh && bhRead(a)) {
    o["bh1750:0"]["illuminance"] = roundf(a * 10) / 10;
    n++;
  }
  if (m.bme && bmeRead(a, b, c)) {
    JsonObject x = o[bmeHum ? "bme280:0" : "bmp280:0"].to<JsonObject>();
    x["temperature"] = roundf(a * 100) / 100;
    if (!std::isnan(b)) x["pressure"] = roundf(b * 10) / 10;
    if (bmeHum && !std::isnan(c)) x["humidity"] = roundf(c * 10) / 10;
    n++;
  }
  if (m.pir) {
    o["pir:0"]["motion"] = pirNow();
    n++;
  }
  if (m.con) {
    o["contact:0"]["open"] = conOpen();
    n++;
  }
  if (m.soil) {
    soilMv = adcMv(m.soilPin);
    int span = m.soilDry - m.soilWet;
    float pct = span != 0 ? (float)(m.soilDry - soilMv) * 100.0f / span : 0;
    JsonObject x = o["soil:0"].to<JsonObject>();
    x["moisture"] = roundf(constrain(pct, 0.0f, 100.0f));
    x["raw_mv"] = soilMv;
    n++;
  }
  if (m.ldr) {
    o["ldr:0"]["light"] = roundf(constrain(adcMv(m.ldrPin) * 100.0f / 3100.0f, 0.0f, 100.0f));
    n++;
  }
  if (m.sr) {
    float d = srRead();
    if (!std::isnan(d) && d >= 2 && d <= 450) {
      o["hcsr04:0"]["distance"] = roundf(d * 10) / 10;
      n++;
    }
  }
  return n;
}

// Für die Weboberfläche: was wurde gefunden?
static void info(JsonObject o) {
  if (m.ds) o["ds18b20"] = dsCount;
  if (m.bh) o["bh1750"] = bhAddr ? 1 : 0;
  if (m.bme) o["bme280"] = bmeAddr ? (bmeHum ? "BME280" : "BMP280") : "";
  if (m.soil) o["soil_mv"] = soilMv;
}

}  // namespace sens
