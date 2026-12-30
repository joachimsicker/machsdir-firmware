// Copyright (c) 2026 Joachim Sicker – machsdir.io · MIT-Lizenz (siehe LICENSE) · Hinweis auf machsdir.io bei Weitergabe bitte erhalten
// Sensor-Treiber für machsdir.io Sensor. Jeder Sensor liefert ein JSON-Objekt mit seinen Feldern,
// der Schlüssel ist „typ:kennung“ (so erwartet es machsdir.io, siehe app/Integrations/Diy.php).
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
#include <VL53L0X.h>
#include <VL53L1X.h>
#if defined(MD_NESSO) && defined(MD_NODE)
#include <SparkFun_BMI270_Arduino_Library.h>  // eingebauter Lagesensor des Nesso N1 (braucht beim Start eine Konfigurationsdatei)
#endif

namespace sens {

// Wartezeiten beim Messen (DS18B20, DHT, BME680, AHT): währenddessen ruft die Firmware idle() auf – so nimmt sie
// Schaltbefehle per MQTT auch mitten im Messen an, statt sie bis zu ~2 s liegen zu lassen.
static void (*idle)() = nullptr;
static void wait(uint32_t ms) {
  uint32_t t0 = millis();
  while ((uint32_t)(millis() - t0) < ms) {
    if (idle) idle();
    delay(2);
  }
}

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
  // Klima und Luft (I²C ohne eigene Pins)
  bool sht = false, aht = false, b68 = false, scd = false, sgp = false;
  bool dht = false;    int dhtPin = 4;   int dhtType = 22;
  // UART-Sensoren (einer zur Zeit): Sensor-TX → uartRx, Sensor-RX ← uartTx
  bool mhz = false, sds = false, pms = false;  int uartRx = 18, uartTx = 5;
  // Energie und Wasser
  bool ina = false;    int inaShunt = 100;  // mΩ
  bool acs = false;    int acsPin = 34;  int acsSens = 185;  int acsZero = 0;  bool acsAc = false;
  bool pulse = false;  int pulsePin = 26; int pulseKind = 0;  float pulsePer = 1000;  // 0 Strom, 1 Wasser, 2 Regen, 3 Zähler
  bool leak = false;   int leakPin = 27; bool leakInv = false;
  // Abstand, Gewicht, Bewegung
  bool vl = false, mpu = false;
  bool hx = false;     int hxDt = 18, hxSck = 5;  long hxOff = 0;  float hxScale = 0;  // Zählschritte pro Gramm
  // Feinstaub, Gas, Sonstiges
  bool mq = false;     int mqPin = 35;
  bool tc = false, rtd = false;  int spiSck = 5, spiMiso = 18, spiMosi = 26, spiCs = 27;
  int rtdR0 = 100, rtdRef = 430, rtdWires = 4;
  bool tsl = false;
  // GPS-Empfänger (NMEA, 9600 Baud): GPS-TX → gpsRx, GPS-RX ← gpsTx. Heltec V4: GNSS-Buchse, Pins fest.
  bool gps = false;    int gpsRx = 18, gpsTx = 5;
  // Stromhungrige Sensoren nur bei jeder n-ten Messung (1 = jede): CO₂, Feinstaub, GPS
  int scdEvery = 1, mhzEvery = 1, pmEvery = 1, gpsEvery = 1;
};

static Mods m;
static TwoWire* bus = &Wire;
static bool gnssBuiltin = false;  // Heltec V4: GNSS-Buchse (setzt der Sketch)

// Standard-Pins des Boards (common/boards.h, MD_DEF)
static void defaults() {
  m = Mods();
  m.sda = MD_DEF[0]; m.scl = MD_DEF[1]; m.dsPin = MD_DEF[2]; m.pirPin = MD_DEF[3]; m.conPin = MD_DEF[4];
  m.soilPin = MD_DEF[5]; m.ldrPin = MD_DEF[6]; m.trig = MD_DEF[7]; m.echo = MD_DEF[8];
  // Neue Module nutzen dieselben Standard-Pins (Boards.php: ALIAS) – einzeln umstellbar
  m.dhtPin = MD_DEF[2]; m.leakPin = MD_DEF[3]; m.pulsePin = MD_DEF[4]; m.acsPin = MD_DEF[5]; m.mqPin = MD_DEF[6];
  m.uartTx = m.hxSck = m.spiSck = MD_DEF[7]; m.uartRx = m.hxDt = m.spiMiso = MD_DEF[8];
  m.spiCs = MD_DEF[3]; m.spiMosi = MD_DEF[4];
  m.gpsTx = MD_DEF[7]; m.gpsRx = MD_DEF[8];
}

static void fromJson(const String& s) {
  JsonDocument d;
  if (s.length() == 0 || deserializeJson(d, s)) return;
  auto rI = [&](const char* k, int& v) { if (!d[k].isNull()) v = d[k].as<int>(); };
  auto rB = [&](const char* k, bool& v) { if (!d[k].isNull()) v = d[k].as<bool>(); };
  auto rL = [&](const char* k, long& v) { if (!d[k].isNull()) v = d[k].as<long>(); };
  auto rF = [&](const char* k, float& v) { if (!d[k].isNull()) v = d[k].as<float>(); };
  rI("sda", m.sda); rI("scl", m.scl);
  rB("ds18b20", m.ds); rI("ds_pin", m.dsPin);
  rB("bh1750", m.bh);
  rB("bme280", m.bme);
  rB("pir", m.pir); rI("pir_pin", m.pirPin);
  rB("contact", m.con); rI("contact_pin", m.conPin); rB("contact_inv", m.conInv);
  rB("soil", m.soil); rI("soil_pin", m.soilPin); rI("soil_dry", m.soilDry); rI("soil_wet", m.soilWet);
  rB("ldr", m.ldr); rI("ldr_pin", m.ldrPin);
  rB("hcsr04", m.sr); rI("trig", m.trig); rI("echo", m.echo);
  rB("sht", m.sht); rB("aht20", m.aht); rB("bme680", m.b68); rB("scd4x", m.scd); rB("sgp", m.sgp);
  rB("dht", m.dht); rI("dht_pin", m.dhtPin); rI("dht_type", m.dhtType);
  rB("mhz19", m.mhz); rB("sds011", m.sds); rB("pms5003", m.pms); rI("uart_rx", m.uartRx); rI("uart_tx", m.uartTx);
  rB("ina", m.ina); rI("ina_shunt", m.inaShunt);
  rB("acs712", m.acs); rI("acs_pin", m.acsPin); rI("acs_sens", m.acsSens); rI("acs_zero", m.acsZero); rB("acs_ac", m.acsAc);
  rB("pulse", m.pulse); rI("pulse_pin", m.pulsePin); rI("pulse_kind", m.pulseKind); rF("pulse_per", m.pulsePer);
  rB("leak", m.leak); rI("leak_pin", m.leakPin); rB("leak_inv", m.leakInv);
  rB("vl53", m.vl); rB("mpu6050", m.mpu);
  rB("hx711", m.hx); rI("hx_dt", m.hxDt); rI("hx_sck", m.hxSck); rL("hx_off", m.hxOff); rF("hx_scale", m.hxScale);
  rB("mq", m.mq); rI("mq_pin", m.mqPin);
  rB("max6675", m.tc); rB("max31865", m.rtd); rI("spi_sck", m.spiSck); rI("spi_miso", m.spiMiso); rI("spi_mosi", m.spiMosi); rI("spi_cs", m.spiCs);
  rI("rtd_r0", m.rtdR0); rI("rtd_ref", m.rtdRef); rI("rtd_wires", m.rtdWires);
  rB("tsl2591", m.tsl);
  rB("gps", m.gps); rI("gps_rx", m.gpsRx); rI("gps_tx", m.gpsTx);
  rI("scd_every", m.scdEvery); rI("mhz_every", m.mhzEvery); rI("pm_every", m.pmEvery); rI("gps_every", m.gpsEvery);
  for (int* e : {&m.scdEvery, &m.mhzEvery, &m.pmEvery, &m.gpsEvery}) *e = constrain(*e, 1, 48);
  if (m.pulsePer <= 0) m.pulsePer = 1;
}

// all = false: nur eingeschaltete Module mit ihren Einstellungen (zum Speichern – der STM32 hat wenig Platz).
// Fehlende Schlüssel gelten beim Laden als Standard (defaults()).
static void toJson(JsonObject o, bool all = true) {
  auto on = [&](const char* k, bool v) { if (all || v) o[k] = v; return all || v; };
  o["sda"] = m.sda; o["scl"] = m.scl;
  if (on("ds18b20", m.ds)) o["ds_pin"] = m.dsPin;
  on("bh1750", m.bh);
  on("bme280", m.bme);
  if (on("pir", m.pir)) o["pir_pin"] = m.pirPin;
  if (on("contact", m.con)) { o["contact_pin"] = m.conPin; o["contact_inv"] = m.conInv; }
  o["soil_dry"] = m.soilDry; o["soil_wet"] = m.soilWet;  // Kalibrierung immer behalten
  if (on("soil", m.soil)) o["soil_pin"] = m.soilPin;
  if (on("ldr", m.ldr)) o["ldr_pin"] = m.ldrPin;
  if (on("hcsr04", m.sr)) { o["trig"] = m.trig; o["echo"] = m.echo; }
  on("sht", m.sht); on("aht20", m.aht); on("bme680", m.b68); on("sgp", m.sgp);
  if (on("scd4x", m.scd)) o["scd_every"] = m.scdEvery;
  if (on("dht", m.dht)) { o["dht_pin"] = m.dhtPin; o["dht_type"] = m.dhtType; }
  bool u = on("mhz19", m.mhz) | on("sds011", m.sds) | on("pms5003", m.pms);
  if (u) { o["uart_rx"] = m.uartRx; o["uart_tx"] = m.uartTx; }
  if (all || m.mhz) o["mhz_every"] = m.mhzEvery;
  if (all || m.sds || m.pms) o["pm_every"] = m.pmEvery;
  if (on("ina", m.ina)) o["ina_shunt"] = m.inaShunt;
  if (on("acs712", m.acs)) { o["acs_pin"] = m.acsPin; o["acs_sens"] = m.acsSens; o["acs_zero"] = m.acsZero; o["acs_ac"] = m.acsAc; }
  if (on("pulse", m.pulse)) { o["pulse_pin"] = m.pulsePin; o["pulse_kind"] = m.pulseKind; o["pulse_per"] = m.pulsePer; }
  if (on("leak", m.leak)) { o["leak_pin"] = m.leakPin; o["leak_inv"] = m.leakInv; }
  on("vl53", m.vl); on("mpu6050", m.mpu);
  if (on("hx711", m.hx)) { o["hx_dt"] = m.hxDt; o["hx_sck"] = m.hxSck; o["hx_off"] = m.hxOff; o["hx_scale"] = m.hxScale; }
  if (on("mq", m.mq)) o["mq_pin"] = m.mqPin;
  bool sp = on("max6675", m.tc) | on("max31865", m.rtd);
  if (sp) { o["spi_sck"] = m.spiSck; o["spi_miso"] = m.spiMiso; o["spi_mosi"] = m.spiMosi; o["spi_cs"] = m.spiCs; }
  if (all || m.rtd) { o["rtd_r0"] = m.rtdR0; o["rtd_ref"] = m.rtdRef; o["rtd_wires"] = m.rtdWires; }
  on("tsl2591", m.tsl);
  if (on("gps", m.gps)) { o["gps_rx"] = m.gpsRx; o["gps_tx"] = m.gpsTx; o["gps_every"] = m.gpsEvery; }
}

// ---------------- Messrunden: stromhungrige Sensoren nur bei jeder n-ten Messung (1.18.12) ----------------
// cycle zählt die regulären Berichte (übersteht den Tiefschlaf). Im Akkubetrieb weckt die Firmware Feinstaub-Sensoren
// nur für ihre Runde auf, wartet, bis sie eingeschwungen sind, und schickt sie vor dem Tiefschlaf wieder schlafen.
#if defined(ARDUINO_ARCH_ESP32)
RTC_DATA_ATTR static uint32_t cycle = 0;
#else
static uint32_t cycle = 0;
#endif
static bool skipHeavy = false;  // von einem Melder geweckt: nur kurz melden, nicht auf CO₂/Feinstaub/GPS warten
static bool due(int every) { return !skipHeavy && (every <= 1 || cycle % (uint32_t)every == 0); }
static void nextCycle() { cycle++; }

// Braucht das Gerät den I²C-Bus?
static bool needI2c() { return m.bh || m.bme || m.sht || m.aht || m.b68 || m.scd || m.sgp || m.ina || m.vl || m.mpu || m.tsl; }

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

// ---------------- Helligkeit: BH1750, ersatzweise TSL2561 oder APDS-9960 ----------------
// Das Modul „Helligkeit“ erkennt den Chip selbst: BH1750 (0x23/0x5C), sonst TSL2561 (0x39/0x49, ID-Register)
// oder APDS-9960 (0x39, ID 0xAB). Viele als „Lichtsensor“ verkaufte Platinen tragen statt des BH1750 einen dieser Chips.
static uint8_t bhAddr = 0;
static uint8_t bhFails = 0;
static uint8_t luxChip = 0;    // 0 BH1750, 1 TSL2561, 2 APDS-9960, 3 APDS-9930/TSL2572, 4 VEML7700/VEML6030
static bool i2cBusOn = false;  // I²C-Bus gestartet (begin() oder Suche aus der Weboberfläche)
static char luxHint[40] = "";  // Diagnose, wenn ein unbekannter Chip antwortet
static char luxInfo[40] = "";  // erkannter Chip mit gelesenen ID-Bytes (Anzeige „… gefunden“)
static const char* luxName() {
  static const char* n[] = {"BH1750", "TSL2561", "APDS-9960", "APDS-9930/TSL2572", "VEML7700"};
  return n[luxChip < 5 ? luxChip : 0];
}
static const char* luxKey() {
  static const char* k[] = {"bh1750:0", "tsl2561:0", "apds9960:0", "apds9930:0", "veml7700:0"};
  return k[luxChip < 5 ? luxChip : 0];
}
static bool i2cWrite16(uint8_t a, uint8_t reg, uint16_t v) {  // 16 Bit, niederwertiges Byte zuerst (VEML)
  bus->beginTransmission(a);
  bus->write(reg);
  bus->write((uint8_t)(v & 0xFF));
  bus->write((uint8_t)(v >> 8));
  return bus->endTransmission() == 0;
}
static void luxFound(uint8_t a, uint8_t chip, const char* ids) {
  bhAddr = a;
  luxChip = chip;
  snprintf(luxInfo, sizeof(luxInfo), "%s (0x%02X, ID %s)", luxName(), a, ids);
}
static void bhBegin() {
  bhFails = 0;
  luxChip = 0;
  luxHint[0] = 0;
  luxInfo[0] = 0;
  bhAddr = present(0x23) ? 0x23 : (present(0x5C) ? 0x5C : 0);
  if (bhAddr) {
    bus->beginTransmission(bhAddr);
    bus->write(0x01);  // einschalten
    bus->endTransmission();
    bus->beginTransmission(bhAddr);
    bus->write(0x10);  // fortlaufend, hohe Auflösung (1 lx, 120 ms)
    bus->endTransmission();
    snprintf(luxInfo, sizeof(luxInfo), "BH1750");
    return;
  }
  char ids[12];
  for (uint8_t a : {(uint8_t)0x39, (uint8_t)0x49}) {  // 0x29 bleibt TSL2591/VL53 vorbehalten
    if (!present(a)) continue;
    // Erst nur lesen, nichts schreiben: 0x92 = ID der APDS-/TAOS-Familie, 0x8A = ID des TSL2561
    uint8_t id = 0, id2 = 0, ctl = 0;
    bool r92 = i2cRead(a, 0x92, &id, 1);
    bool r8a = i2cRead(a, 0x8A, &id2, 1);
    snprintf(ids, sizeof(ids), "%s%02X/%s%02X", r92 ? "" : "?", id, r8a ? "" : "?", id2);
    bool apdsId = r92 && id != 0x00 && id != 0xFF && id != id2;  // TSL2561 hat kein Register 0x12
    if (apdsId && id >= 0x90 && id <= 0xAF) {  // APDS-9960 (0xAB, Nachbauten 0xA8/0x9C/…)
      luxFound(a, 2, ids);
      i2cWrite(a, 0x81, 0xDB);  // ATIME: 37 Zyklen ≈ 103 ms
      i2cWrite(a, 0x8F, 0x01);  // Verstärkung 4×
      i2cWrite(a, 0x80, 0x03);  // einschalten + Helligkeit messen
      return;
    }
    if (apdsId && (id == 0x39 || id == 0x30 || id == 0x34 || id == 0x3D || id == 0x29 || id == 0x20)) {
      luxFound(a, 3, ids);
      i2cWrite(a, 0x81, 0xDB);  // ATIME ≈ 101 ms
      i2cWrite(a, 0x8F, 0x20);  // Verstärkung 1×
      i2cWrite(a, 0x80, 0x03);  // einschalten + Helligkeit messen
      return;
    }
    if (apdsId) {  // anderer Chip mit ID-Register 0x12: nicht raten (sonst falsche Werte, z. B. immer 0 lx)
      snprintf(luxHint, sizeof(luxHint), "0x%02X: ID %s", a, ids);
      continue;
    }
    // TSL2561: einschalten und Steuerregister zurücklesen (wie die Adafruit-Bibliothek, auch Nachbauten)
    i2cWrite(a, 0x80, 0x03);
    delay(5);
    if (i2cRead(a, 0x80, &ctl, 1) && (ctl & 0x03) == 0x03) {
      luxFound(a, 1, ids);
      i2cWrite(a, 0x81, 0x02);  // 402 ms, Verstärkung 1×
      return;
    }
    snprintf(luxHint, sizeof(luxHint), "0x%02X: ID %s", a, ids);
  }
  // VEML7700 / VEML6030 auf 0x10 (VEML6075 ist ein UV-Sensor mit ID 0x26 in Register 0x0C – keine Helligkeit)
  if (present(0x10)) {
    uint8_t v[2] = {0, 0}, u[2] = {0, 0};
    bool rv = i2cRead(0x10, 0x07, v, 2);
    bool ru = i2cRead(0x10, 0x0C, u, 2);
    snprintf(ids, sizeof(ids), "%s%02X%02X", rv ? "" : "?", v[1], v[0]);
    if (ru && u[0] == 0x26 && u[1] == 0x00) {
      snprintf(luxHint, sizeof(luxHint), "0x10: VEML6075 (UV, keine Helligkeit)");
    } else if (rv) {
      luxFound(0x10, 4, ids);
      i2cWrite16(0x10, 0x00, 0x0000);  // Verstärkung 1×, 100 ms, eingeschaltet
      i2cWrite16(0x10, 0x03, 0x0000);  // Stromsparmodus aus
    } else {
      snprintf(luxHint, sizeof(luxHint), "0x10: ID %s", ids);
    }
  }
}
static bool bhFail() {
  if (++bhFails >= 3) bhAddr = 0;  // dreimal keine Antwort: als fehlend werten, i2cRetry() sucht neu
  return false;
}
static bool bhRead(float& lx) {
  if (!bhAddr) return false;
  if (luxChip == 1) {  // TSL2561 (Formeln aus dem Datenblatt, T-Gehäuse; Werte für Verstärkung 16× → ×16)
    uint8_t b0[2], b1[2];
    if (!i2cRead(bhAddr, 0xAC, b0, 2) || !i2cRead(bhAddr, 0xAE, b1, 2)) return bhFail();
    bhFails = 0;
    float c0 = (float)(b0[0] | (b0[1] << 8)), c1 = (float)(b1[0] | (b1[1] << 8));
    if (c0 >= 65535 || c1 >= 65535) return false;  // übersteuert (sehr hell)
    if (c0 <= 0) { lx = 0; return true; }
    float r = c1 / c0, v;
    if (r <= 0.50f) v = 0.0304f * c0 - 0.062f * c0 * powf(r, 1.4f);
    else if (r <= 0.61f) v = 0.0224f * c0 - 0.031f * c1;
    else if (r <= 0.80f) v = 0.0128f * c0 - 0.0153f * c1;
    else if (r <= 1.30f) v = 0.00146f * c0 - 0.00112f * c1;
    else v = 0;
    lx = v * 16.0f;
    if (lx < 0) lx = 0;
    return true;
  }
  if (luxChip == 2) {  // APDS-9960: Näherung aus Rot/Grün/Blau (Faktoren wie bei TCS-Sensoren, ±20 %)
    uint8_t st = 0, b[8];
    if (!i2cRead(bhAddr, 0x93, &st, 1)) return bhFail();
    if (!(st & 0x01)) return false;  // AVALID: noch kein fertiger Messwert – nichts melden (kein Fehler)
    if (!i2cRead(bhAddr, 0x94, b, 8)) return bhFail();
    bhFails = 0;
    uint16_t c16 = b[0] | (b[1] << 8), r16 = b[2] | (b[3] << 8), g16 = b[4] | (b[5] << 8), b16 = b[6] | (b[7] << 8);
    // Höchstwert bei 37 Zyklen: 1025 × 37 = 37925. Mehr kann ein echter APDS-9960 nicht liefern – Nachbauten mit
    // anderer Registerbelegung (z. B. ID 0x93) liefern hier Unsinn (gleichbleibend ~20.000 lx). Dann nichts melden.
    if (c16 > 37925 || r16 > 37925 || g16 > 37925 || b16 > 37925 || (c16 == 0 && (r16 | g16 | b16))) {
      snprintf(luxHint, sizeof(luxHint), "unplausibel C%u R%u G%u B%u", c16, r16, g16, b16);
      return false;
    }
    luxHint[0] = 0;
    float rr = (float)r16, gg = (float)g16, bb = (float)b16;
    float cc = (float)c16;
    lx = (-0.32466f * rr + 1.57837f * gg - 0.73191f * bb) / 4.0f;
    if (lx <= 0 && cc > 0) lx = cc / 4.0f * 0.25f;  // Formel versagt bei manchem LED-Licht: grob aus dem Klarkanal
    if (lx < 0) lx = 0;
    return true;
  }
  if (luxChip == 3) {  // APDS-9930 / TSL2572: CH0/CH1 ab 0x14, Formel aus dem Datenblatt (GA 0.49, DF 52, 1×, 101 ms)
    uint8_t b[4];
    if (!i2cRead(bhAddr, 0xB4, b, 4)) return bhFail();
    bhFails = 0;
    float c0 = (float)(b[0] | (b[1] << 8)), c1 = (float)(b[2] | (b[3] << 8));
    if (c0 >= 37888) return false;  // übersteuert (ATIME 37 Zyklen)
    float i1 = c0 - 1.862f * c1, i2 = 0.746f * c0 - 1.291f * c1, v = i1 > i2 ? i1 : i2;
    lx = v > 0 ? v * (0.49f * 52.0f / 101.0f) : 0;
    return true;
  }
  if (luxChip == 4) {  // VEML7700: 0,0576 lx je Zählschritt bei 1× / 100 ms, Korrektur laut Hersteller für hohe Werte
    uint8_t b[2];
    if (!i2cRead(bhAddr, 0x04, b, 2)) return bhFail();
    bhFails = 0;
    float x = (float)(b[0] | (b[1] << 8)) * 0.0576f;
    if (x > 1000) x = ((6.0135e-13f * x - 9.3924e-9f) * x + 8.1488e-5f) * x * x + 1.0023f * x;
    lx = x;
    return true;
  }
  if (bus->requestFrom(bhAddr, (uint8_t)2) != 2) return bhFail();
  bhFails = 0;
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

// ---------------- Sensirion-Hilfen (SHT, SCD4x, SGP) ----------------
static uint8_t crc8(const uint8_t* d, int n) {
  uint8_t c = 0xFF;
  for (int i = 0; i < n; i++) {
    c ^= d[i];
    for (int b = 0; b < 8; b++) c = (c & 0x80) ? (uint8_t)((c << 1) ^ 0x31) : (uint8_t)(c << 1);
  }
  return c;
}
static bool cmd16(uint8_t a, uint16_t c) {
  bus->beginTransmission(a);
  bus->write((uint8_t)(c >> 8));
  bus->write((uint8_t)c);
  return bus->endTransmission() == 0;
}
static bool rawRead(uint8_t a, uint8_t* b, size_t n) {
  if (bus->requestFrom(a, (uint8_t)n) != n) return false;
  for (size_t i = 0; i < n; i++) b[i] = (uint8_t)bus->read();
  return true;
}
// n Wörter mit je 2 Byte + CRC lesen
static bool words(uint8_t a, uint16_t* w, int n) {
  uint8_t b[18];
  if (n > 6 || !rawRead(a, b, n * 3)) return false;
  for (int i = 0; i < n; i++) {
    if (crc8(b + i * 3, 2) != b[i * 3 + 2]) return false;
    w[i] = ((uint16_t)b[i * 3] << 8) | b[i * 3 + 1];
  }
  return true;
}
static bool reg16(uint8_t a, uint8_t reg, uint16_t& v) {
  uint8_t b[2];
  if (!i2cRead(a, reg, b, 2)) return false;
  v = ((uint16_t)b[0] << 8) | b[1];
  return true;
}
static bool wreg16(uint8_t a, uint8_t reg, uint16_t v) {
  bus->beginTransmission(a);
  bus->write(reg);
  bus->write((uint8_t)(v >> 8));
  bus->write((uint8_t)v);
  return bus->endTransmission() == 0;
}

// ---------------- SHT3x / SHT4x ----------------
static uint8_t shtAddr = 0;
static bool sht4 = false;
static void shtBegin() {
  for (uint8_t a : {(uint8_t)0x44, (uint8_t)0x45, (uint8_t)0x46}) {
    if (!present(a)) continue;
    uint16_t w[2];
    if (cmd16(a, 0xF32D)) {  // SHT3x: Status lesen (1 Wort)
      delay(2);
      if (words(a, w, 1)) { shtAddr = a; sht4 = false; return; }
    }
    bus->beginTransmission(a);  // SHT4x: Seriennummer (2 Wörter)
    bus->write(0x89);
    if (bus->endTransmission() == 0) {
      delay(2);
      if (words(a, w, 2)) { shtAddr = a; sht4 = true; return; }
    }
  }
}
static bool shtRead(float& t, float& h) {
  if (!shtAddr) return false;
  if (sht4) {
    bus->beginTransmission(shtAddr);
    bus->write(0xFD);  // hohe Genauigkeit
    if (bus->endTransmission() != 0) return false;
    delay(10);
  } else {
    if (!cmd16(shtAddr, 0x2400)) return false;  // Einzelmessung, hohe Wiederholbarkeit
    delay(16);
  }
  uint16_t w[2];
  if (!words(shtAddr, w, 2)) return false;
  t = -45.0f + 175.0f * w[0] / 65535.0f;
  h = sht4 ? -6.0f + 125.0f * w[1] / 65535.0f : 100.0f * w[1] / 65535.0f;
  h = constrain(h, 0.0f, 100.0f);
  return true;
}

// ---------------- AHT20 / AHT10 ----------------
static bool ahtOk = false;
static void ahtBegin() {
  if (!present(0x38)) return;
  uint8_t st = 0;
  delay(40);
  rawRead(0x38, &st, 1);
  if (!(st & 0x08)) {  // nicht kalibriert → Initialisieren (AHT20: 0xBE, AHT10: 0xE1)
    uint8_t c[2][3] = {{0xBE, 0x08, 0x00}, {0xE1, 0x08, 0x00}};
    for (auto& x : c) {
      bus->beginTransmission(0x38);
      bus->write(x, 3);
      bus->endTransmission();
      delay(15);
      if (rawRead(0x38, &st, 1) && (st & 0x08)) break;
    }
  }
  ahtOk = true;
}
static bool ahtRead(float& t, float& h) {
  if (!ahtOk) return false;
  uint8_t c[3] = {0xAC, 0x33, 0x00}, d[6];
  bus->beginTransmission(0x38);
  bus->write(c, 3);
  if (bus->endTransmission() != 0) return false;
  wait(85);
  if (!rawRead(0x38, d, 6) || (d[0] & 0x80)) return false;  // noch beschäftigt
  uint32_t rh = ((uint32_t)d[1] << 12) | ((uint32_t)d[2] << 4) | (d[3] >> 4);
  uint32_t rt = (((uint32_t)d[3] & 0x0F) << 16) | ((uint32_t)d[4] << 8) | d[5];
  h = rh * 100.0f / 1048576.0f;
  t = rt * 200.0f / 1048576.0f - 50.0f;
  return true;
}

// ---------------- BME680 (Formeln aus der Bosch-BME68x-API, Gleitkomma) ----------------
static uint8_t b68Addr = 0;
static float bT1, bT2, bT3, bP1, bP2, bP3, bP4, bP5, bP6, bP7, bP8, bP9, bP10, bH1, bH2, bH3, bH4, bH5, bH6, bH7, bG1, bG2, bG3;
static uint8_t bHeatRange, bHeatVal;
static int8_t bSwErr;
static float b68Amb = 25;
static void b68Begin() {
  for (uint8_t a : {(uint8_t)0x77, (uint8_t)0x76}) {
    uint8_t id = 0;
    if (i2cRead(a, 0xD0, &id, 1) && id == 0x61) { b68Addr = a; break; }
  }
  if (!b68Addr) return;
  uint8_t c[42];
  if (!i2cRead(b68Addr, 0x8A, c, 23) || !i2cRead(b68Addr, 0xE1, c + 23, 14) || !i2cRead(b68Addr, 0x00, c + 37, 5)) { b68Addr = 0; return; }
  auto U = [&](int m, int l) { return (float)(uint16_t)((c[m] << 8) | c[l]); };
  auto S = [&](int m, int l) { return (float)(int16_t)((c[m] << 8) | c[l]); };
  bT1 = U(32, 31); bT2 = S(1, 0); bT3 = (int8_t)c[2];
  bP1 = U(5, 4); bP2 = S(7, 6); bP3 = (int8_t)c[8]; bP4 = S(11, 10); bP5 = S(13, 12); bP6 = (int8_t)c[15]; bP7 = (int8_t)c[14];
  bP8 = S(19, 18); bP9 = S(21, 20); bP10 = c[22];
  bH1 = (float)(uint16_t)((c[25] << 4) | (c[24] & 0x0F)); bH2 = (float)(uint16_t)((c[23] << 4) | (c[24] >> 4));
  bH3 = (int8_t)c[26]; bH4 = (int8_t)c[27]; bH5 = (int8_t)c[28]; bH6 = c[29]; bH7 = (int8_t)c[30];
  bG2 = S(34, 33); bG1 = (int8_t)c[35]; bG3 = (int8_t)c[36];
  bHeatVal = c[37]; bHeatRange = (c[39] & 0x30) >> 4; bSwErr = (int8_t)(c[41] & 0xF0) / 16;
}
static bool b68Read(float& t, float& p, float& h, float& gas) {
  if (!b68Addr) return false;
  // Heizplatte 320 °C für 100 ms
  float v1 = bG1 / 16.0f + 49.0f, v2 = (bG2 / 32768.0f) * 0.0005f + 0.00235f, v3 = bG3 / 1024.0f;
  float v5 = v1 * (1.0f + v2 * 320.0f) + v3 * b68Amb;
  uint8_t heat = (uint8_t)(3.4f * ((v5 * (4.0f / (4.0f + bHeatRange)) * (1.0f / (1.0f + bHeatVal * 0.002f))) - 25));
  i2cWrite(b68Addr, 0x5A, heat);
  i2cWrite(b68Addr, 0x64, 0x59);  // 100 ms
  i2cWrite(b68Addr, 0x71, 0x10);  // Gasmessung an, Profil 0
  i2cWrite(b68Addr, 0x72, 0x01);  // Feuchte x1
  i2cWrite(b68Addr, 0x75, 0x00);
  i2cWrite(b68Addr, 0x74, (2 << 5) | (5 << 2) | 1);  // Temp x2, Druck x16, Einzelmessung
  wait(200);
  uint8_t d[15];
  if (!i2cRead(b68Addr, 0x1D, d, 15) || !(d[0] & 0x80)) return false;
  float aP = (float)(((uint32_t)d[2] << 12) | ((uint32_t)d[3] << 4) | (d[4] >> 4));
  float aT = (float)(((uint32_t)d[5] << 12) | ((uint32_t)d[6] << 4) | (d[7] >> 4));
  float aH = (float)(((uint16_t)d[8] << 8) | d[9]);
  uint16_t aG = ((uint16_t)d[13] << 2) | (d[14] >> 6);
  uint8_t gr = d[14] & 0x0F;
  float x1 = (aT / 16384.0f - bT1 / 1024.0f) * bT2;
  float x2 = (aT / 131072.0f - bT1 / 8192.0f);
  x2 = x2 * x2 * (bT3 * 16.0f);
  float fine = x1 + x2;
  t = fine / 5120.0f;
  b68Amb = t;
  x1 = fine / 2.0f - 64000.0f;
  x2 = x1 * x1 * (bP6 / 131072.0f) + x1 * bP5 * 2.0f;
  x2 = x2 / 4.0f + bP4 * 65536.0f;
  x1 = ((bP3 * x1 * x1) / 16384.0f + bP2 * x1) / 524288.0f;
  x1 = (1.0f + x1 / 32768.0f) * bP1;
  p = NAN;
  if (x1 != 0) {
    float pr = ((1048576.0f - aP) - x2 / 4096.0f) * 6250.0f / x1;
    float y1 = bP9 * pr * pr / 2147483648.0f, y2 = pr * (bP8 / 32768.0f), y3 = (pr / 256.0f) * (pr / 256.0f) * (pr / 256.0f) * (bP10 / 131072.0f);
    p = (pr + (y1 + y2 + y3 + bP7 * 128.0f) / 16.0f) / 100.0f;
  }
  float hv1 = aH - (bH1 * 16.0f + (bH3 / 2.0f) * t);
  float hv2 = hv1 * ((bH2 / 262144.0f) * (1.0f + (bH4 / 16384.0f) * t + (bH5 / 1048576.0f) * t * t));
  h = hv2 + (bH6 / 16384.0f + (bH7 / 2097152.0f) * t) * hv2 * hv2;
  h = constrain(h, 0.0f, 100.0f);
  static const float K1[16] = {0, 0, 0, 0, 0, -1, 0, -0.8f, 0, 0, -0.2f, -0.5f, 0, -1, 0, 0};
  static const float K2[16] = {0, 0, 0, 0, 0.1f, 0.7f, 0, -0.8f, -0.1f, 0, 0, 0, 0, 0, 0, 0};
  gas = NAN;
  if ((d[14] & 0x30) == 0x30) {  // gültig und Heizplatte stabil
    float g1 = (1340.0f + 5.0f * bSwErr) * (1.0f + K1[gr] / 100.0f), g2 = 1.0f + K2[gr] / 100.0f;
    gas = 1.0f / (g2 * 0.000000125f * (float)(1u << gr) * ((aG - 512.0f) / g1 + 1.0f)) / 1000.0f;  // kΩ
  }
  return true;
}

// ---------------- SCD40/SCD41 (CO₂) ----------------
static bool scdOk = false;
static float scdCo2 = NAN, scdT = NAN, scdH = NAN;
static void scdBegin() {
  if (!present(0x62)) return;
  cmd16(0x62, 0x3F86);  // laufende Messung stoppen
  delay(500);
  scdOk = cmd16(0x62, 0x21B1);  // alle 5 s messen
}
static void scdPoll() {
  if (!scdOk) return;
  uint16_t w[3];
  if (!cmd16(0x62, 0xE4B8)) return;
  delay(2);
  if (!words(0x62, w, 1) || (w[0] & 0x07FF) == 0) return;  // noch nichts Neues
  if (!cmd16(0x62, 0xEC05)) return;
  delay(2);
  if (!words(0x62, w, 3) || w[0] == 0) return;
  scdCo2 = w[0];
  scdT = -45.0f + 175.0f * w[1] / 65535.0f;
  scdH = 100.0f * w[2] / 65535.0f;
}

// ---------------- SGP30 / SGP40 (Luftgüte) ----------------
static uint8_t sgpAddr = 0;
static float sgpCo2 = NAN, sgpVoc = NAN;
static uint32_t sgpAt = 0, sgpStart = 0;
static void sgpBegin() {
  if (present(0x58)) {  // SGP30
    sgpAddr = 0x58;
    cmd16(0x58, 0x2003);
    sgpStart = millis();
  } else if (present(0x59)) sgpAddr = 0x59;  // SGP40
}
static void sgp30Tick() {  // Der SGP30 will jede Sekunde gemessen werden (Grundlinie)
  if (sgpAddr != 0x58 || millis() - sgpAt < 1000) return;
  sgpAt = millis();
  uint16_t w[2];
  if (!cmd16(0x58, 0x2008)) return;
  delay(13);
  if (words(0x58, w, 2) && millis() - sgpStart > 15000) { sgpCo2 = w[0]; sgpVoc = w[1]; }
}
static bool sgp40Raw(uint16_t& raw) {
  if (sgpAddr != 0x59) return false;
  const uint8_t c[8] = {0x26, 0x0F, 0x80, 0x00, 0xA2, 0x66, 0x66, 0x93};  // Standard: 50 %, 25 °C
  bus->beginTransmission(0x59);
  bus->write(c, 8);
  if (bus->endTransmission() != 0) return false;
  delay(30);
  return words(0x59, &raw, 1);
}

// ---------------- INA219 / INA226 (Gleichstrom) ----------------
static uint8_t inaAddr = 0;
static bool ina226 = false;
static void inaBegin() {
  for (uint8_t a : {(uint8_t)0x40, (uint8_t)0x41}) {  // 0x44/0x45 gehören den SHT-Sensoren
    if (!present(a)) continue;
    uint16_t id = 0;
    inaAddr = a;
    ina226 = reg16(a, 0xFE, id) && id == 0x5449;
    if (ina226) wreg16(a, 0x00, 0x4527);  // 16-fach mitteln
    else wreg16(a, 0x00, 0x399F);  // INA219: Grundeinstellung (vor dem Tiefschlaf abgeschaltet)
    return;
  }
}
static bool inaRead(float& v, float& i) {
  if (!inaAddr) return false;
  uint16_t sh, bv;
  if (!reg16(inaAddr, 0x01, sh) || !reg16(inaAddr, 0x02, bv)) return false;
  float shuntMv = ina226 ? (int16_t)sh * 0.0025f : (int16_t)sh * 0.01f;
  v = ina226 ? bv * 0.00125f : (bv >> 3) * 0.004f;
  i = shuntMv / (float)(m.inaShunt > 0 ? m.inaShunt : 100);  // mV / mΩ = A
  return true;
}

// ---------------- TSL2591 (Helligkeit bis 88 000 lx) ----------------
static bool tslOk = false;
static uint8_t tslGain = 1;  // 0 niedrig, 1 mittel, 2 hoch, 3 maximal
static void tslSet() {
  i2cWrite(0x29, 0xA1, (uint8_t)(tslGain << 4));  // Verstärkung, 100 ms
}
static void tslBegin() {
  uint8_t id = 0;
  if (!i2cRead(0x29, 0xB2, &id, 1) || id != 0x50) return;
  tslOk = true;
  i2cWrite(0x29, 0xA0, 0x03);  // an + Messung
  tslSet();
}
static bool tslRead(float& lx) {
  if (!tslOk) return false;
  uint8_t d[4];
  if (!i2cRead(0x29, 0xB4, d, 4)) return false;
  float c0 = (uint16_t)(d[0] | (d[1] << 8)), c1 = (uint16_t)(d[2] | (d[3] << 8));
  static const float G[4] = {1, 25, 428, 9876};
  float g = G[tslGain];
  if (c0 >= 37000 && tslGain > 0) { tslGain--; tslSet(); }       // zu hell: nächstes Mal weniger Verstärkung
  else if (c0 < 100 && tslGain < 3) { tslGain++; tslSet(); }     // zu dunkel: mehr
  if (c0 <= 0 || c0 >= 65535) return false;
  float cpl = 100.0f * g / 408.0f;
  lx = (c0 - c1) * (1.0f - c1 / c0) / cpl;
  if (lx < 0) lx = 0;
  return true;
}

// ---------------- VL53L0X / VL53L1X (Laser-Abstand, Pololu-Bibliotheken) ----------------
static VL53L0X* vl0 = nullptr;
static VL53L1X* vl1 = nullptr;
static void vlBegin() {
  vl1 = new VL53L1X();
  vl1->setBus(bus);
  vl1->setTimeout(500);
  if (vl1->init()) {
    vl1->setDistanceMode(VL53L1X::Long);
    vl1->setMeasurementTimingBudget(50000);
    vl1->startContinuous(100);
    return;
  }
  delete vl1;
  vl1 = nullptr;
  vl0 = new VL53L0X();
  vl0->setBus(bus);
  vl0->setTimeout(500);
  if (vl0->init()) {
    vl0->startContinuous(100);
    return;
  }
  delete vl0;
  vl0 = nullptr;
}
static bool vlRead(float& cm) {
  if (vl1) {
    uint16_t mm = vl1->read();
    if (vl1->timeoutOccurred() || vl1->ranging_data.range_status != VL53L1X::RangeValid) return false;
    cm = mm / 10.0f;
    return true;
  }
  if (vl0) {
    uint16_t mm = vl0->readRangeContinuousMillimeters();
    if (vl0->timeoutOccurred() || mm >= 8190) return false;
    cm = mm / 10.0f;
    return true;
  }
  return false;
}

// ---------------- MPU6050 (Neigung, Vibration) ----------------
static uint8_t mpuAddr = 0;
static float mpuPeak = 0;
static uint32_t mpuAt = 0;
static void mpuBegin() {
  for (uint8_t a : {(uint8_t)0x68, (uint8_t)0x69}) {
    uint8_t id = 0;
    if (i2cRead(a, 0x75, &id, 1) && (id == 0x68 || id == 0x70 || id == 0x71 || id == 0x73)) { mpuAddr = a; break; }
  }
  if (!mpuAddr) return;
  i2cWrite(mpuAddr, 0x6B, 0x00);  // aufwecken
  i2cWrite(mpuAddr, 0x1A, 0x03);  // Tiefpass 44 Hz
  i2cWrite(mpuAddr, 0x1C, 0x00);  // ±2 g
}
static bool mpuAccel(float& x, float& y, float& z) {
  uint8_t d[6];
  if (!mpuAddr || !i2cRead(mpuAddr, 0x3B, d, 6)) return false;
  x = (int16_t)((d[0] << 8) | d[1]) / 16384.0f;
  y = (int16_t)((d[2] << 8) | d[3]) / 16384.0f;
  z = (int16_t)((d[4] << 8) | d[5]) / 16384.0f;
  return true;
}
static void mpuTick() {  // 50-mal pro Sekunde: Ausschlag merken, langsam abklingen lassen (~10 s)
  if (!mpuAddr || millis() - mpuAt < 20) return;
  mpuAt = millis();
  float x, y, z;
  if (!mpuAccel(x, y, z)) return;
  float dev = fabsf(sqrtf(x * x + y * y + z * z) - 1.0f);
  mpuPeak = std::max(mpuPeak * 0.9965f, dev);
}

// ---------------- DHT22 / DHT11 ----------------
static int dhtPulse(int level) {
  uint32_t s = micros();
  while (digitalRead(m.dhtPin) == level)
    if (micros() - s > 200) return -1;
  return (int)(micros() - s);
}
static uint32_t dhtAt = 0;
static bool dhtRead(float& t, float& h) {
  if (millis() - dhtAt < 2100 && dhtAt) wait(2100 - (millis() - dhtAt));  // höchstens alle 2 s
  dhtAt = millis();
  uint8_t d[5] = {0, 0, 0, 0, 0};
  pinMode(m.dhtPin, OUTPUT);
  digitalWrite(m.dhtPin, LOW);
  delay(m.dhtType == 11 ? 20 : 2);
  pinMode(m.dhtPin, INPUT_PULLUP);
  delayMicroseconds(55);
  int lo[40], hi[40];
  bool ok = true;
  md_lock();
  if (dhtPulse(LOW) < 0 || dhtPulse(HIGH) < 0) ok = false;
  for (int i = 0; i < 40 && ok; i++) {
    lo[i] = dhtPulse(LOW);
    hi[i] = dhtPulse(HIGH);
    if (lo[i] < 0 || hi[i] < 0) ok = false;
  }
  md_unlock();
  if (!ok) return false;
  for (int i = 0; i < 40; i++) d[i / 8] = (uint8_t)((d[i / 8] << 1) | (hi[i] > lo[i] ? 1 : 0));
  if ((uint8_t)(d[0] + d[1] + d[2] + d[3]) != d[4]) return false;
  if (m.dhtType == 11) {
    h = d[0] + d[1] / 10.0f;
    t = (d[2] & 0x7F) + d[3] / 10.0f;
    if (d[2] & 0x80) t = -t;
  } else {
    h = (((uint16_t)d[0] << 8) | d[1]) / 10.0f;
    t = ((((uint16_t)d[2] & 0x7F) << 8) | d[3]) / 10.0f;
    if (d[2] & 0x80) t = -t;
  }
  return h >= 0 && h <= 100 && t > -45 && t < 90;
}

// ---------------- UART: MH-Z19 (CO₂), SDS011 und PMS5003 (Feinstaub) ----------------
static Stream* uart = nullptr;
static uint8_t ubuf[32];
static uint8_t un = 0;
static float pm1 = NAN, pm25 = NAN, pm10 = NAN;
static uint32_t pmAt = 0;
static uint32_t pmWakeAt = 0;  // Akkubetrieb: Zeitpunkt des Aufweckens (Lüfter braucht ~30 s bis zu stabilen Werten)
// Feinstaub-Sensor schlafen legen bzw. wecken (Lüfter und Laser aus: SDS011 < 4 mA, PMS5003 < 0,2 mA)
static void pmPower(bool on) {
  if (!uart || (!m.sds && !m.pms)) return;
  if (m.sds) {
    uint8_t c[19] = {0xAA, 0xB4, 0x06, 0x01, (uint8_t)(on ? 1 : 0), 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF, 0, 0xAB};
    uint8_t cs = 0;
    for (int i = 2; i < 17; i++) cs += c[i];
    c[17] = cs;
    uart->write(c, 19);
  } else {
    uint8_t c[7] = {0x42, 0x4D, 0xE4, 0x00, (uint8_t)(on ? 1 : 0), 0x01, (uint8_t)(on ? 0x74 : 0x73)};
    uart->write(c, 7);
  }
  uart->flush();
  if (on) pmWakeAt = millis() ? millis() : 1;
}
static void uartTick() {  // Feinstaub-Sensoren senden selbstständig – laufend einsammeln
  if (!uart || m.mhz) return;
  while (uart->available()) {
    uint8_t c = (uint8_t)uart->read();
    if (m.sds) {
      if (un == 0 && c != 0xAA) continue;
      if (un == 1 && c != 0xC0) { un = 0; continue; }
      ubuf[un++] = c;
      if (un == 10) {
        uint8_t cs = 0;
        for (int i = 2; i < 8; i++) cs += ubuf[i];
        if (cs == ubuf[8] && ubuf[9] == 0xAB) {
          pm25 = (ubuf[2] | (ubuf[3] << 8)) / 10.0f;
          pm10 = (ubuf[4] | (ubuf[5] << 8)) / 10.0f;
          pmAt = millis();
        }
        un = 0;
      }
    } else {
      if (un == 0 && c != 0x42) continue;
      if (un == 1 && c != 0x4D) { un = 0; continue; }
      ubuf[un++] = c;
      if (un == 32) {
        uint16_t cs = 0;
        for (int i = 0; i < 30; i++) cs += ubuf[i];
        if (cs == ((ubuf[30] << 8) | ubuf[31])) {
          pm1 = (ubuf[10] << 8) | ubuf[11];  // Werte für die Außenluft („atmospheric“)
          pm25 = (ubuf[12] << 8) | ubuf[13];
          pm10 = (ubuf[14] << 8) | ubuf[15];
          pmAt = millis();
        }
        un = 0;
      }
    }
  }
}
static bool mhzRead(int& ppm) {
  if (!uart) return false;
  while (uart->available()) uart->read();
  const uint8_t q[9] = {0xFF, 0x01, 0x86, 0, 0, 0, 0, 0, 0x79};
  uart->write(q, 9);
  uint8_t r[9];
  int n = 0;
  uint32_t t = millis();
  while (n < 9 && millis() - t < 300) {
    if (uart->available()) {
      uint8_t c = (uint8_t)uart->read();
      if (n == 0 && c != 0xFF) continue;
      r[n++] = c;
    } else delay(2);
  }
  if (n < 9 || r[1] != 0x86) return false;
  uint8_t cs = 0;
  for (int i = 1; i < 8; i++) cs += r[i];
  if ((uint8_t)(0xFF - cs + 1) != r[8]) return false;
  ppm = r[2] * 256 + r[3];
  return ppm > 0 && ppm < 10000;
}

// ---------------- Nesso N1: eingebauter Lagesensor BMI270 (Neigung, Vibration, Drehung) ----------------
// Sitzt fest im Gerät (I²C 0x68 am internen Bus 10/8). Meldet „bmi270:0“.
// 1.18.21: nur noch an, wenn eingeschaltet (cImu) – sonst bleibt er im Ruhemodus (wenige µA statt ~1 mA):
//   0 = aus, 1 = Lage (nur Beschleunigung, sparsam), 2 = Lage und Bewegung (zusätzlich Drehrate)
// Auf/zu (z. B. Garagentor): Ist eine „Zu“-Lage gespeichert (cImuZp/cImuZr in Zehntelgrad), meldet er „open“ = 1,
// sobald die Lage mehr als cImuAng Grad davon abweicht.
static int cImu = 0, cImuAng = 30, cImuZp = 9999, cImuZr = 9999;
#if defined(MD_NESSO) && defined(MD_NODE)
static BMI270 imu;
static bool imuOk = false;
static uint8_t imuTries = 0;
static uint32_t imuAt = 0;
static float imuPeak = 0, imuRot = 0, imuX = 0, imuY = 0, imuZ = 1;
static uint32_t imuN = 0;  // gelesene Messungen seit dem Start (Tiefschlaf-Runden warten auf die ersten)
static void imuBegin() {
  if (imuOk || imuTries >= 3) return;
  imuTries++;
  imuOk = imu.beginI2C(0x68, Wire) == BMI2_OK;
  if (imuOk && cImu == 1) imu.disableFeature(BMI2_GYRO);  // nur Lage: Drehrate aus (spart den größten Teil)
}
// Ruhemodus: Beschleunigung und Drehrate aus, erweitertes Stromsparen an (Register PWR_CTRL 0x7D / PWR_CONF 0x7C)
static void imuOff() {
  for (uint8_t r : {(uint8_t)0x7D, (uint8_t)0x7C}) {
    Wire.beginTransmission(0x68);
    Wire.write(r);
    Wire.write(r == 0x7D ? 0x00 : 0x03);
    Wire.endTransmission();
    delayMicroseconds(500);
  }
  imuOk = false;
  imuN = 0;
}
static void imuTick() {  // 50-mal pro Sekunde: Ausschlag und Drehung merken, langsam abklingen lassen (~10 s)
  if (millis() - imuAt < 20) return;
  imuAt = millis();
  if (!cImu) {  // ausgeschaltet (auch nachträglich): einmal in den Ruhemodus schicken
    static bool off = false;
    if (imuOk || !off) { imuOff(); off = true; }
    return;
  }
  if (!imuOk) {
    static uint32_t tryAt = 0;  // erster Versuch nach 0,3 s (Tiefschlaf-Runden messen nach 1,5 s), danach höchstens alle 60 s (insgesamt 3)
    if (millis() > 300 && (!tryAt || millis() - tryAt > 60000)) {
      tryAt = millis();
      imuBegin();
    }
    return;
  }
  if (imu.getSensorData() != BMI2_OK) return;
  imuN++;
  imuX = imu.data.accelX;
  imuY = imu.data.accelY;
  imuZ = imu.data.accelZ;
  float dev = fabsf(sqrtf(imuX * imuX + imuY * imuY + imuZ * imuZ) - 1.0f);
  imuPeak = std::max(imuPeak * 0.9965f, dev);
  float gx = imu.data.gyroX, gy = imu.data.gyroY, gz = imu.data.gyroZ;
  imuRot = std::max(imuRot * 0.9965f, sqrtf(gx * gx + gy * gy + gz * gz));
}
// Lagesensor bereit? Der Start lädt erst eine Konfigurationsdatei in den Sensor (~1 s über I²C), danach braucht er
// ein paar Messungen. Ohne Sensor (Start gescheitert) nicht warten.
static bool imuReady() { return !cImu || imuN >= 5 || (imuTries >= 1 && !imuOk && millis() > 2500); }
// Jetzige Lage als „zu“ merken (set) oder löschen. false = kein Messwert
static bool imuZu(bool set) {
  if (!set) { cImuZp = cImuZr = 9999; return true; }
  if (!imuOk || imuN < 5) return false;
  cImuZp = (int)lroundf(atan2f(-imuX, sqrtf(imuY * imuY + imuZ * imuZ)) * 572.958f);
  cImuZr = (int)lroundf(atan2f(imuY, imuZ) * 572.958f);
  return true;
}
// Abweichung von der gespeicherten „Zu“-Lage in Grad (Winkel zwischen den Schwerkraft-Richtungen), -1 = keine gespeichert
static float imuAway() {
  if (cImuZp == 9999 || cImuZr == 9999) return -1;
  float p = cImuZp / 572.958f, r = cImuZr / 572.958f;  // Zehntelgrad → Bogenmaß
  float rx = -sinf(p), ry = cosf(p) * sinf(r), rz = cosf(p) * cosf(r);
  float n = sqrtf(imuX * imuX + imuY * imuY + imuZ * imuZ);
  if (n < 0.3f) return -1;
  float c = (rx * imuX + ry * imuY + rz * imuZ) / n;
  return acosf(c > 1 ? 1 : (c < -1 ? -1 : c)) * 57.2958f;
}
#else
static void imuTick() {}
static bool imuReady() { return true; }
static bool imuZu(bool) { return false; }
#endif

// ---------------- Impulse: S0-Stromzähler, Durchfluss YF-S201, Regenmesser, Zähler ----------------
static volatile uint32_t pCount = 0, pLast = 0, pGap = 0;
static uint16_t pDebounce = 20;
static void IRAM_ATTR onPulse() {
  uint32_t n = millis();
  if (n - pLast < pDebounce) return;
  if (pLast) pGap = n - pLast;
  pLast = n;
  pCount++;
}
static float pRate = 0;  // Impulse pro Sekunde
static uint32_t pTickAt = 0, pTickCount = 0;
static void pulseTick() {
  if (!m.pulse || millis() - pTickAt < 2000) return;
  uint32_t now = millis(), c, last, gap;
  md_lock();
  c = pCount; last = pLast; gap = pGap;
  md_unlock();
  uint32_t dp = c - pTickCount, dt = now - pTickAt;
  pTickAt = now;
  pTickCount = c;
  if (dp >= 3) pRate = dp * 1000.0f / dt;                            // viele Impulse: über das Zeitfenster
  else if (dp > 0 && gap > 0) pRate = 1000.0f / gap;                 // wenige: Abstand der letzten zwei
  else if (last && now - last > 3600000UL) pRate = 0;                 // eine Stunde nichts: steht
  else if (last) pRate = std::min(pRate, 1000.0f / (now - last));     // seit dem letzten Impuls nichts mehr
}

// ---------------- HX711 (Wägezelle) ----------------
static bool hxRaw(long& v) {
  uint32_t t = millis();
  while (digitalRead(m.hxDt) == HIGH) {
    if (millis() - t > 300) return false;
    delay(1);
  }
  uint32_t x = 0;
  md_lock();
  for (int i = 0; i < 24; i++) {
    digitalWrite(m.hxSck, HIGH);
    delayMicroseconds(1);
    x = (x << 1) | (digitalRead(m.hxDt) ? 1 : 0);
    digitalWrite(m.hxSck, LOW);
    delayMicroseconds(1);
  }
  digitalWrite(m.hxSck, HIGH);  // 25. Takt: Kanal A, Verstärkung 128
  delayMicroseconds(1);
  digitalWrite(m.hxSck, LOW);
  md_unlock();
  if (x & 0x800000) x |= 0xFF000000;
  v = (long)(int32_t)x;
  return true;
}
static long hxLast = 0;
static bool hxMedian(long& v) {
  long r[5];
  int n = 0;
  for (int i = 0; i < 5; i++)
    if (hxRaw(r[n])) n++;
  if (!n) return false;
  std::sort(r, r + n);
  v = hxLast = r[n / 2];
  return true;
}

// ---------------- MAX6675 (Thermoelement Typ K) und MAX31865 (PT100/PT1000), Software-SPI ----------------
static uint8_t spiByte(uint8_t out) {  // Modus 1: schreiben bei steigender, lesen bei fallender Flanke
  uint8_t in = 0;
  for (int i = 7; i >= 0; i--) {
    digitalWrite(m.spiSck, HIGH);
    digitalWrite(m.spiMosi, (out >> i) & 1);
    delayMicroseconds(2);
    digitalWrite(m.spiSck, LOW);
    delayMicroseconds(2);
    in = (uint8_t)((in << 1) | (digitalRead(m.spiMiso) ? 1 : 0));
  }
  return in;
}
static bool tcRead(float& t) {
  digitalWrite(m.spiSck, LOW);
  digitalWrite(m.spiCs, LOW);
  delayMicroseconds(10);
  uint16_t v = 0;
  for (int i = 15; i >= 0; i--) {
    digitalWrite(m.spiSck, LOW);
    delayMicroseconds(10);
    if (digitalRead(m.spiMiso)) v |= (uint16_t)(1u << i);
    digitalWrite(m.spiSck, HIGH);
    delayMicroseconds(10);
  }
  digitalWrite(m.spiSck, LOW);
  digitalWrite(m.spiCs, HIGH);
  if (v & 0x4) return false;  // kein Fühler angeschlossen
  t = (v >> 3) * 0.25f;
  return true;
}
static void rtdWrite(uint8_t reg, uint8_t v) {
  digitalWrite(m.spiCs, LOW);
  spiByte(reg | 0x80);
  spiByte(v);
  digitalWrite(m.spiCs, HIGH);
}
static uint8_t rtdCfg() { return 0xC1 | (m.rtdWires == 3 ? 0x10 : 0); }  // Vorspannung, Dauerwandlung, 50-Hz-Filter
static void rtdBegin() { rtdWrite(0x00, rtdCfg() | 0x02); }
static bool rtdRead(float& t, float& ohm) {
  digitalWrite(m.spiCs, LOW);
  spiByte(0x01);
  uint16_t v = ((uint16_t)spiByte(0xFF) << 8) | spiByte(0xFF);
  digitalWrite(m.spiCs, HIGH);
  if (v & 1) {  // Fehler: Fühler offen oder Kurzschluss → Fehler löschen
    rtdWrite(0x00, rtdCfg() | 0x02);
    return false;
  }
  ohm = (v >> 1) * (float)m.rtdRef / 32768.0f;
  if (ohm < 1) return false;
  const float A = 3.9083e-3f, B = -5.775e-7f, R0 = (float)m.rtdR0;
  t = (sqrtf(A * A - 4 * B + 4 * B / R0 * ohm) - A) / (2 * B);  // Callendar-Van-Dusen ab 0 °C
  if (t < 0) {  // darunter Näherungspolynom
    float r = ohm / R0 * 100, p = r;
    t = -242.02f + 2.2228f * p;
    p *= r; t += 2.5859e-3f * p;
    p *= r; t -= 4.8260e-6f * p;
    p *= r; t -= 2.8183e-8f * p;
    p *= r; t += 1.5243e-10f * p;
  }
  return true;
}

// ---------------- Analog: ACS712 (Strom), MQ-2/MQ-135 (Gas) ----------------
// Beide Module laufen an 5 V; zwischen Ausgang und Pin sitzt ein Teiler 10 kΩ / 20 kΩ (× 2/3).
static float acsRead(int& mvOut) {
  int zero = m.acsZero > 0 ? m.acsZero : 1667;  // 2,5 V × 2/3
  float sens = (float)(m.acsSens > 0 ? m.acsSens : 185);
  if (!m.acsAc) {
    mvOut = adcMv(m.acsPin);
    return (mvOut - zero) * 1.5f / sens;
  }
  double sq = 0;  // Wechselstrom: Effektivwert über 200 ms (10 Perioden bei 50 Hz)
  long sum = 0;
  int n = 0;
  uint32_t t = millis();
  while (millis() - t < 200 && n < 4000) {
    int v = md_adc_mv(m.acsPin);
    float d = (float)(v - zero);
    sq += d * d;
    sum += v;
    n++;
  }
  mvOut = n ? (int)(sum / n) : 0;
  return n ? (float)sqrt(sq / n) * 1.5f / sens : 0;
}

// ---------------- GPS (NMEA: $GxRMC, $GxGGA) ----------------
// Heltec V4 mit GNSS-Modul an der Buchse: Pins und Stromversorgung fest (gnssBuiltin setzt der Sketch).
static Stream* gpsU = nullptr;
static char gline[100];
static uint8_t gn = 0;
static double gLat = NAN, gLon = NAN;
static float gAlt = NAN, gHdop = NAN, gKmh = NAN;
static int gSats = 0;
static uint32_t gFixAt = 0;
static double nmeaDeg(const char* v, const char* hemi) {  // ddmm.mmmm → Grad
  if (!*v) return NAN;
  double x = atof(v);
  int d = (int)(x / 100);
  double r = d + (x - d * 100) / 60.0;
  return (*hemi == 'S' || *hemi == 'W') ? -r : r;
}
static void gpsLine() {
  // Prüfsumme *HH
  char* star = strchr(gline, '*');
  if (!star || gline[0] != '$') return;
  uint8_t cs = 0;
  for (char* p = gline + 1; p < star; p++) cs ^= (uint8_t)*p;
  if (strtol(star + 1, nullptr, 16) != cs) return;
  *star = 0;
  const char* f[16] = {nullptr};
  int nf = 0;
  for (char* p = gline; nf < 16; nf++) {
    f[nf] = p;
    char* c = strchr(p, ',');
    if (!c) { nf++; break; }
    *c = 0;
    p = c + 1;
  }
  if (nf < 8 || strlen(f[0]) < 6) return;
  const char* t = f[0] + 3;  // GPRMC, GNRMC …
  if (!strcmp(t, "RMC") && nf >= 8 && *f[2] == 'A') {
    gLat = nmeaDeg(f[3], f[4]);
    gLon = nmeaDeg(f[5], f[6]);
    gKmh = *f[7] ? (float)(atof(f[7]) * 1.852) : NAN;
    gFixAt = millis();
  } else if (!strcmp(t, "GGA") && nf >= 10) {
    gSats = atoi(f[7]);
    gHdop = *f[8] ? (float)atof(f[8]) : NAN;
    gAlt = *f[9] ? (float)atof(f[9]) : NAN;
  }
}
static void gpsBegin() {
  int rx = m.gpsRx, tx = m.gpsTx;
#if defined(MD_HELTEC)
  if (gnssBuiltin) {
    rx = 39;  // GNSS_TX des Moduls → ESP32
    tx = 38;
    gpio_hold_dis((gpio_num_t)34);  // im Tiefschlaf stromlos gehalten (sleepAll)
    pinMode(34, OUTPUT);
    digitalWrite(34, LOW);   // VGNSS_Ctrl: Strom an
    pinMode(42, OUTPUT);
    digitalWrite(42, HIGH);  // GNSS_RST: nicht zurücksetzen
    pinMode(40, OUTPUT);
    digitalWrite(40, HIGH);  // GNSS_Wakeup: wach
  }
#endif
#if defined(ARDUINO_ARCH_ESP32) && SOC_UART_NUM > 2
  Serial2.begin(9600, SERIAL_8N1, rx, tx);  // eigene UART – MH-Z19 & Co. bleiben auf Serial1
  gpsU = &Serial2;
#else
  gpsU = md_uart(rx, tx, 9600);
#endif
}
static void gpsTick() {
  if (!gpsU) return;
  while (gpsU->available()) {
    char c = (char)gpsU->read();
    if (c == '$') gn = 0;
    if (c == '\r' || c == '\n') {
      if (gn) {
        gline[gn] = 0;
        gpsLine();
      }
      gn = 0;
    } else if (gn < sizeof(gline) - 1) {
      gline[gn++] = c;
    }
  }
}

// ---------------- Start, Ereignisse, Messen ----------------
static int lastPir = -1, lastCon = -1, lastLeak = -1;
static int soilMv = 0;

static void begin() {
  md_adc_begin();
#if defined(MD_HELTEC)
  // Heltec V4 mit GNSS-Modul: GPIO 38–42 gehören dem GPS – I²C auf 47/48 verlegen
  if (gnssBuiltin && m.gps && ((m.sda >= 38 && m.sda <= 42) || (m.scl >= 38 && m.scl <= 42))) {
    m.sda = 47;
    m.scl = 48;
  }
#endif
  if (needI2c()) {
#if defined(MD_HELTEC)
    bus = md_i2c(m.sda, m.scl, true);  // Wire gehört dem Display
#else
    bus = md_i2c(m.sda, m.scl, false);
#endif
    i2cBusOn = true;
    if (m.bh) bhBegin();
    if (m.bme) bmeBegin();
    if (m.sht) shtBegin();
    if (m.aht) ahtBegin();
    if (m.b68) b68Begin();
    if (m.scd) scdBegin();
    if (m.sgp) sgpBegin();
    if (m.ina) inaBegin();
    if (m.tsl) tslBegin();
    if (m.vl) vlBegin();
    if (m.mpu) mpuBegin();
  }
  if (m.ds) dsBegin();
  if (m.dht) pinMode(m.dhtPin, INPUT_PULLUP);
  if (m.pir) pinMode(m.pirPin, INPUT);
  if (m.con) pinMode(m.conPin, INPUT_PULLUP);
  if (m.leak) pinMode(m.leakPin, INPUT_PULLUP);
  if (m.sr) {
    pinMode(m.trig, OUTPUT);
    digitalWrite(m.trig, LOW);
    pinMode(m.echo, INPUT);
  }
  if (m.mhz || m.sds || m.pms) uart = md_uart(m.uartRx, m.uartTx, 9600);
  if (m.gps) gpsBegin();
  if (m.pulse) {
    static const uint16_t DB[4] = {20, 1, 60, 5};  // Entprellen je Art (ms)
    pDebounce = DB[constrain(m.pulseKind, 0, 3)];
    pinMode(m.pulsePin, INPUT_PULLUP);
    attachInterrupt(digitalPinToInterrupt(m.pulsePin), onPulse, FALLING);
    pTickAt = millis();
  }
  if (m.hx) {
#if defined(ARDUINO_ARCH_ESP32)
    gpio_hold_dis((gpio_num_t)m.hxSck);  // im Tiefschlaf festgehalten (sleepAll)
#endif
    pinMode(m.hxDt, INPUT);
    pinMode(m.hxSck, OUTPUT);
    digitalWrite(m.hxSck, LOW);
  }
  if (m.tc || m.rtd) {
    pinMode(m.spiSck, OUTPUT);
    pinMode(m.spiCs, OUTPUT);
    pinMode(m.spiMiso, INPUT);
    digitalWrite(m.spiCs, HIGH);
    digitalWrite(m.spiSck, LOW);
    if (m.rtd) {
      pinMode(m.spiMosi, OUTPUT);
      rtdBegin();
    }
  }
}

// Akkubetrieb: zu Beginn einer Runde stromhungrige Sensoren wecken (wenn diese Runde dran) oder schlafen legen
static void heavyStart() {
  if (m.sds || m.pms) pmPower(due(m.pmEvery));
  if (m.scd && scdOk && !due(m.scdEvery)) cmd16(0x62, 0x3F86);  // nicht dran: Messung anhalten
}
// Sind alle Sensoren dieser Runde so weit? (Feinstaub ~30 s, CO₂ ~5 s, GPS bis zur Position – jeweils mit Höchstzeit)
static bool heavyReady() {
  uint32_t t = millis();
  if (!imuReady() && t < 6000) return false;  // eingebauter Lagesensor (Nesso N1)
  if ((m.sds || m.pms) && due(m.pmEvery) && pmWakeAt && t - pmWakeAt < 45000 && !(pmAt && pmAt - pmWakeAt > 25000)) return false;
  if (m.scd && scdOk && due(m.scdEvery) && std::isnan(scdCo2) && t < 15000) { scdPoll(); return false; }
  if (m.gps && due(m.gpsEvery) && !(gFixAt && t - gFixAt < 30000) && t < 90000) return false;
  return true;
}
static uint32_t heavyWaitMs() {  // längste Wartezeit dieser Runde (für die Schlaf-Entscheidung)
  uint32_t w = 0;
  if ((m.sds || m.pms) && due(m.pmEvery)) w = 45000;
  if (m.scd && due(m.scdEvery)) w = std::max(w, (uint32_t)15000);
  if (m.gps && due(m.gpsEvery)) w = 90000;
  return w;
}
// vor dem Tiefschlaf: Lüfter aus, CO₂-Messung anhalten
static void heavySleep() {
  if (m.sds || m.pms) pmPower(false);
  if (m.scd && scdOk) cmd16(0x62, 0x3F86);
}

// 1.18.35: vor dem Tiefschlaf ALLE Sensoren in ihren Ruhemodus. Sie hängen an 3,3 V und laufen sonst im Schlaf des
// ESP32 weiter: VL53 misste alle 100 ms (~10 mA), MPU6050 ~3,5 mA, MAX31865 hielt die Vorspannung am Fühler
// (PT100 ~4 mA), HX711 ~1,5 mA, INA219 ~1 mA, Helligkeitssensoren je 0,1–0,3 mA. Beim Aufwachen stellt begin() alles
// wieder ein (jede Begin-Funktion schreibt ihren Betriebsmodus neu).
static void sleepAll() {
  heavySleep();
  if (vl1) vl1->stopContinuous();
  if (vl0) vl0->stopContinuous();
  if (mpuAddr) i2cWrite(mpuAddr, 0x6B, 0x40);  // SLEEP-Bit
  if (inaAddr) wreg16(inaAddr, 0x00, ina226 ? 0x4520 : 0x0000);  // Betriebsart 000 = Abschalten
  if (bhAddr) {
    if (luxChip == 0) { bus->beginTransmission(bhAddr); bus->write(0x00); bus->endTransmission(); }  // BH1750: Power Down
    else if (luxChip == 4) i2cWrite16(0x10, 0x00, 0x0001);  // VEML7700: ALS_SD
    else i2cWrite(bhAddr, 0x80, 0x00);  // TSL2561 / APDS: aus
  }
  if (tslOk) i2cWrite(0x29, 0xA0, 0x00);  // TSL2591: aus
  if (bmeAddr) i2cWrite(bmeAddr, 0xF4, 0x24);  // BME280: Schlafmodus (Messbits bleiben)
  if (sgpAddr == 0x59) cmd16(0x59, 0x3615);  // SGP40: Heizung aus
  if (m.rtd) rtdWrite(0x00, (uint8_t)(rtdCfg() & ~0xC0));  // MAX31865: Vorspannung und Dauerwandlung aus
  if (m.hx) {  // HX711: Takt länger als 60 µs HIGH = Abschalten; im Tiefschlaf so halten
    digitalWrite(m.hxSck, HIGH);
#if defined(ARDUINO_ARCH_ESP32)
    gpio_hold_en((gpio_num_t)m.hxSck);
#endif
  }
#if defined(MD_HELTEC)
  if (m.gps && gnssBuiltin) {  // Heltec V4: GNSS-Modul stromlos
    digitalWrite(34, HIGH);
    gpio_hold_en((gpio_num_t)34);
  }
#endif
#if defined(ARDUINO_ARCH_ESP32) && defined(SOC_GPIO_SUPPORT_HOLD_SINGLE_IO_IN_DSLP) && !SOC_GPIO_SUPPORT_HOLD_SINGLE_IO_IN_DSLP
  if (m.hx || m.gps) gpio_deep_sleep_hold_en();  // ESP32 (klassisch): Halten gilt im Tiefschlaf erst damit
#endif
}

// Laufende Arbeit zwischen den Messungen (wird aus changed() bei jedem Schleifendurchlauf aufgerufen)
static void tick() {
  sgp30Tick();
  mpuTick();
  imuTick();
  uartTick();
  pulseTick();
  gpsTick();
}

static bool pirNow() { return digitalRead(m.pirPin) == HIGH; }
static bool conOpen() { return (digitalRead(m.conPin) == HIGH) != m.conInv; }
static bool leakWet() { return (digitalRead(m.leakPin) == LOW) != m.leakInv; }  // Melder ziehen bei Wasser nach GND

// true, wenn sich Bewegung, Kontakt oder Wassermelder geändert hat (→ sofort melden)
static bool changed() {
  tick();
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
  if (m.leak) {
    int v = leakWet();
    if (lastLeak >= 0 && v != lastLeak) c = true;
    lastLeak = v;
  }
  return c;
}

static float r1(float v) { return roundf(v * 10) / 10; }
static float r2(float v) { return roundf(v * 100) / 100; }
static void climate(JsonObject o, const char* key, float t, float h) {
  JsonObject x = o[key].to<JsonObject>();
  x["temperature"] = r2(t);
  if (!std::isnan(h)) x["humidity"] = r1(h);
}

// Alle aktiven Sensoren lesen und in o eintragen. Liefert die Zahl gefundener Sensoren.
// Nicht gefundene I²C-Sensoren alle 30 s erneut suchen – z. B. später eingesteckt oder die Versorgung kam erst
// nach dem Start. (BME680, SCD4x und VL53 brauchen eine lange Einrichtung und bleiben beim Start-Ergebnis.)
static uint32_t i2cRetryAt = 0;
static void i2cRetry() {
  if (!i2cBusOn || millis() - i2cRetryAt < 30000) return;
  i2cRetryAt = millis();
  if (m.bh && !bhAddr) bhBegin();
  if (m.bme && !bmeAddr) bmeBegin();
  if (m.sht && !shtAddr) shtBegin();
  if (m.aht && !ahtOk) ahtBegin();
  if (m.sgp && !sgpAddr) sgpBegin();
  if (m.ina && !inaAddr) inaBegin();
  if (m.tsl && !tslOk) tslBegin();
  if (m.mpu && !mpuAddr) mpuBegin();
}

// Für die Weboberfläche: alle antwortenden Adressen am I²C-Bus (Fehlersuche). -1 = kein I²C-Modul eingeschaltet.
// I²C-Module, die eingeschaltet sind (Schlüssel wie in der Weboberfläche) – für die Bewertung gefundener Adressen
static void i2cMods(JsonArray a) {
  if (m.bh) a.add("bh1750");
  if (m.bme) a.add("bme280");
  if (m.sht) a.add("sht");
  if (m.aht) a.add("aht20");
  if (m.b68) a.add("bme680");
  if (m.scd) a.add("scd4x");
  if (m.sgp) a.add("sgp");
  if (m.ina) a.add("ina");
  if (m.vl) a.add("vl53");
  if (m.mpu) a.add("mpu6050");
  if (m.tsl) a.add("tsl2591");
}

// force: auch ohne eingeschaltetes I²C-Modul suchen (nur auf ausdrücklichen Wunsch – die Pins könnten anders belegt sein)
static int i2cScan(JsonArray a, bool force = false) {
  if (!needI2c() && !force) return -1;
  if (!i2cBusOn) {
#if defined(MD_HELTEC)
    bus = md_i2c(m.sda, m.scl, true);
#else
    bus = md_i2c(m.sda, m.scl, false);
#endif
    i2cBusOn = true;
  }
  int n = 0;
  for (uint8_t ad = 0x08; ad < 0x78; ad++) {
    if (present(ad)) {
      a.add(ad);
      n++;
    }
  }
  return n;
}

static int read(JsonObject o) {
  i2cRetry();
  int n = 0;
  if (m.ds && dt) {
    if (millis() - dsAsked < 800) wait(800 - (millis() - dsAsked));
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
  float a, b, c, g;
  if (m.bh && bhRead(a)) {
    o[luxKey()]["illuminance"] = r1(a);
    n++;
  }
  if (m.bme && bmeRead(a, b, c)) {
    JsonObject x = o[bmeHum ? "bme280:0" : "bmp280:0"].to<JsonObject>();
    x["temperature"] = r2(a);
    if (!std::isnan(b)) x["pressure"] = r1(b);
    if (bmeHum && !std::isnan(c)) x["humidity"] = r1(c);
    n++;
  }
  if (m.sht && shtRead(a, b)) { climate(o, sht4 ? "sht4x:0" : "sht3x:0", a, b); n++; }
  if (m.aht && ahtRead(a, b)) { climate(o, "aht20:0", a, b); n++; }
  if (m.dht && dhtRead(a, b)) { climate(o, m.dhtType == 11 ? "dht11:0" : "dht22:0", a, b); n++; }
  if (m.b68 && b68Read(a, b, c, g)) {
    JsonObject x = o["bme680:0"].to<JsonObject>();
    x["temperature"] = r2(a);
    x["humidity"] = r1(c);
    if (!std::isnan(b)) x["pressure"] = r1(b);
    if (!std::isnan(g)) x["gas_resistance"] = r1(g);
    n++;
  }
  if (m.scd && due(m.scdEvery)) {
    scdPoll();
    if (!std::isnan(scdCo2)) {
      JsonObject x = o["scd4x:0"].to<JsonObject>();
      x["co2"] = (int)scdCo2;
      x["temperature"] = r2(scdT);
      x["humidity"] = r1(scdH);
      n++;
    }
  }
  if (m.sgp) {
    uint16_t raw;
    if (sgpAddr == 0x58 && !std::isnan(sgpCo2)) {
      JsonObject x = o["sgp30:0"].to<JsonObject>();
      x["eco2"] = (int)sgpCo2;
      x["tvoc"] = (int)sgpVoc;
      n++;
    } else if (sgp40Raw(raw)) {
      o["sgp40:0"]["voc_raw"] = raw;
      n++;
    }
  }
  int ppm;
  if (m.mhz && due(m.mhzEvery) && mhzRead(ppm)) {
    o["mhz19:0"]["co2"] = ppm;
    n++;
  }
  if ((m.sds || m.pms) && due(m.pmEvery) && pmAt && millis() - pmAt < 30000 && (!pmWakeAt || pmAt - pmWakeAt > 25000)) {
    JsonObject x = o[m.sds ? "sds011:0" : "pms5003:0"].to<JsonObject>();
    if (m.pms) x["pm1"] = r1(pm1);
    x["pm25"] = r1(pm25);
    x["pm10"] = r1(pm10);
    n++;
  }
  if (m.ina && inaRead(a, b)) {
    JsonObject x = o[ina226 ? "ina226:0" : "ina219:0"].to<JsonObject>();
    x["voltage"] = roundf(a * 1000) / 1000;
    x["current"] = roundf(b * 1000) / 1000;
    x["power"] = r2(a * b);
    n++;
  }
  if (m.acs) {
    int mv;
    float i = acsRead(mv);
    JsonObject x = o["acs712:0"].to<JsonObject>();
    x["current"] = r2(i);
    x["raw_mv"] = mv;
    n++;
  }
  if (m.pulse) {
    uint32_t cnt;
    md_lock();
    cnt = pCount;
    md_unlock();
    JsonObject x = o["pulse:0"].to<JsonObject>();
    float per = m.pulsePer > 0 ? m.pulsePer : 1;
    switch (m.pulseKind) {
      case 0:  // Strom: Impulse pro kWh
        x["power"] = roundf(pRate * 3600.0f / per * 1000.0f);
        x["energy"] = roundf(cnt / per * 1000) / 1000;
        break;
      case 1:  // Wasser: Impulse pro Liter
        x["flow"] = r2(pRate * 60.0f / per);
        x["volume"] = r2(cnt / per);
        break;
      case 2:  // Regen: Impulse pro mm
        x["rain"] = r2(cnt / per);
        x["rain_rate"] = r2(pRate * 3600.0f / per);
        break;
      default:
        x["per_min"] = r1(pRate * 60.0f);
    }
    x["pulses"] = cnt;
    n++;
  }
  if (m.leak) {
    o["leak:0"]["water"] = leakWet();
    n++;
  }
  if (m.pir) {
    o["pir:0"]["motion"] = pirNow();
    n++;
  }
  if (m.gps && due(m.gpsEvery)) {
    gpsTick();
    JsonObject x = o["gps:0"].to<JsonObject>();
    x["sats"] = gSats;
    if (gFixAt && millis() - gFixAt < 30000 && !std::isnan(gLat)) {  // nur mit aktueller Position
      x["lat"] = round(gLat * 1e6) / 1e6;  // double: 6 Nachkommastellen ≈ 0,1 m
      x["lon"] = round(gLon * 1e6) / 1e6;
      if (!std::isnan(gHdop)) x["hdop"] = r1(gHdop);
      if (!std::isnan(gAlt)) x["alt"] = r1(gAlt);
      if (!std::isnan(gKmh)) x["speed"] = r1(gKmh);
    }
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
  if (m.tsl && tslRead(a)) {
    o["tsl2591:0"]["illuminance"] = r1(a);
    n++;
  }
  if (m.mq) {
    int mv = adcMv(m.mqPin);
    JsonObject x = o["mq:0"].to<JsonObject>();
    x["gas"] = roundf(constrain(mv * 100.0f / 3300.0f, 0.0f, 100.0f));
    x["raw_mv"] = mv;
    n++;
  }
  if (m.sr) {
    float d = srRead();
    if (!std::isnan(d) && d >= 2 && d <= 600) {
      o["hcsr04:0"]["distance"] = r1(d);
      n++;
    }
  }
  if (m.vl && vlRead(a)) {
    o[vl1 ? "vl53l1x:0" : "vl53l0x:0"]["distance"] = r1(a);
    n++;
  }
  if (m.mpu) {
    float x, y, z;
    if (mpuAccel(x, y, z)) {
      JsonObject q = o["mpu6050:0"].to<JsonObject>();
      q["pitch"] = r1(atan2f(-x, sqrtf(y * y + z * z)) * 57.2958f);
      q["roll"] = r1(atan2f(y, z) * 57.2958f);
      q["vibration"] = roundf(mpuPeak * 1000) / 1000;
      n++;
    }
  }
#if defined(MD_NESSO) && defined(MD_NODE)
  if (imuOk) {
    JsonObject q = o["bmi270:0"].to<JsonObject>();
    q["pitch"] = r1(atan2f(-imuX, sqrtf(imuY * imuY + imuZ * imuZ)) * 57.2958f);
    q["roll"] = r1(atan2f(imuY, imuZ) * 57.2958f);
    q["vibration"] = roundf(imuPeak * 1000) / 1000;
    if (cImu == 2) q["rotation"] = r1(imuRot);  // stärkste Drehung der letzten Sekunden in °/s
    float a = imuAway();
    if (a >= 0) {
      q["open"] = a > cImuAng ? 1 : 0;  // Garagentor, Klappe, Deckel: 1 = offen
      q["tilt"] = r1(a);                // Abweichung von der „Zu“-Lage in Grad
    }
    n++;
  }
#endif
  if (m.hx) {
    long raw;
    if (hxMedian(raw)) {
      JsonObject x = o["hx711:0"].to<JsonObject>();
      if (m.hxScale != 0) x["weight"] = roundf((raw - m.hxOff) / m.hxScale) / 1000.0f;  // kg
      x["raw"] = raw;
      n++;
    }
  }
  if (m.tc && tcRead(a)) {
    o["max6675:0"]["temperature"] = r2(a);
    n++;
  }
  if (m.rtd && rtdRead(a, b)) {
    JsonObject x = o["max31865:0"].to<JsonObject>();
    x["temperature"] = r2(a);
    x["resistance"] = r2(b);
    n++;
  }
  return n;
}

// Kalibrieren über die Weboberfläche: soil dry/wet, hx711 tare/weight (Gramm in v), acs712 zero.
// Liefert false, wenn das Modul aus ist.
static bool calib(const String& what, float v) {
  if (what == "dry" || what == "wet") {
    if (!m.soil) return false;
    int mv = adcMv(m.soilPin);
    if (what == "dry") m.soilDry = mv;
    else m.soilWet = mv;
    return true;
  }
  if (what == "tare" || what == "weight") {
    long raw;
    if (!m.hx || !hxMedian(raw)) return false;
    if (what == "tare") m.hxOff = raw;
    else if (v > 0 && raw != m.hxOff) m.hxScale = (raw - m.hxOff) / v;
    else return false;
    return true;
  }
  if (what == "zero") {
    if (!m.acs) return false;
    m.acsZero = adcMv(m.acsPin);
    return true;
  }
  return false;
}

// Für die Weboberfläche: was wurde gefunden?
static void info(JsonObject o) {
  if (m.ds) o["ds18b20"] = dsCount;
  if (m.bh) {
    o["bh1750"] = bhAddr ? (const char*)luxInfo : "";
    if (luxHint[0]) o["bh1750_hint"] = luxHint;
  }
  if (m.bme) o["bme280"] = bmeAddr ? (bmeHum ? "BME280" : "BMP280") : "";
  if (m.sht) o["sht"] = shtAddr ? (sht4 ? "SHT4x" : "SHT3x") : "";
  if (m.aht) o["aht20"] = ahtOk ? 1 : 0;
  if (m.b68) o["bme680"] = b68Addr ? 1 : 0;
  if (m.scd) o["scd4x"] = scdOk ? 1 : 0;
  if (m.sgp) o["sgp"] = sgpAddr == 0x58 ? "SGP30" : (sgpAddr == 0x59 ? "SGP40" : "");
  if (m.ina) o["ina"] = inaAddr ? (ina226 ? "INA226" : "INA219") : "";
  if (m.tsl) o["tsl2591"] = tslOk ? 1 : 0;
  if (m.vl) o["vl53"] = vl1 ? "VL53L1X" : (vl0 ? "VL53L0X" : "");
  if (m.mpu) o["mpu6050"] = mpuAddr ? 1 : 0;
#if defined(MD_NESSO) && defined(MD_NODE)
  if (cImu) o["bmi270"] = imuOk ? 1 : 0;  // eingebauter Lagesensor (nur wenn eingeschaltet)
#endif
  if (m.sds || m.pms) o[m.sds ? "sds011" : "pms5003"] = pmAt ? 1 : 0;
  if (m.soil) o["soil_mv"] = soilMv;
  if (m.hx) o["hx_raw"] = hxLast;
  if (m.gps) o["gps"] = gFixAt && millis() - gFixAt < 30000 ? gSats : 0;
}

}  // namespace sens
