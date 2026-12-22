// Copyright (c) 2026 Joachim Sicker – machsdir.io · MIT-Lizenz (siehe LICENSE) · Hinweis auf machsdir.io bei Weitergabe bitte erhalten
// Arduino Nesso N1 (ESP32-C6): Pins und Bordfunktionen in derselben Form wie heltec.h – damit Display, LoRa und
// LoRaWAN der Heltec-Firmware auch hier laufen.
//   Display ST7789 135×240 (SPI 20/21, CS 17, DC 16, Reset/Licht am I/O-Expander E1)
//   LoRa SX1262 850–960 MHz (SPI 20/21/22, CS 23, BUSY 19, DIO1 15, Reset/Antenne/LNA am I/O-Expander E0, TCXO 3,0 V)
//   I/O-Expander PI4IOE5V6408: E0 = 0x43 (Tasten KEY1/KEY2, LoRa), E1 = 0x44 (Display, Grove-5V, LED) – I²C 10/8
//   Akku: Ladestandsanzeige BQ27220 (0x55)
#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <Preferences.h>
#include <esp_system.h>

namespace board {

static const int LORA_NSS = 23, LORA_SCK = 20, LORA_MOSI = 21, LORA_MISO = 22, LORA_BUSY = 19, LORA_DIO1 = 15;
static const int LORA_RST = -1;          // Reset hängt am I/O-Expander (RadioLib: RADIOLIB_NC)
static const float LORA_TCXO = 3.0;      // laut Beispiel von M5Stack/Arduino
static const bool LORA_LDO = true;       // Regler: LDO
static const bool LORA_DIO2_SWITCH = false;  // Antennenschalter am I/O-Expander, nicht an DIO2
static const int FEM_GAIN_DB = 0;
static const int LCD_CS = 17, LCD_DC = 16;
static const int BUTTON = -1;            // Tasten am I/O-Expander (keyDown)
static int version = 1;                  // keine Verstärkerstufe wie Heltec V4
static const int OLED_SDA = -1, OLED_SCL = -1, OLED_RST = -1;  // Platzhalter (Display über SPI)

// ---- I/O-Expander PI4IOE5V6408: 0x03 Richtung (1 = Ausgang), 0x05 Ausgang, 0x07 hochohmig (1 = aus),
//      0x0B Pull an, 0x0D Pull-up (1) / -down (0), 0x0F Eingänge ----
static const uint8_t E0 = 0x43, E1 = 0x44;
static uint8_t ioRd(uint8_t a, uint8_t reg) {
  Wire.beginTransmission(a);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return 0;
  Wire.requestFrom(a, (uint8_t)1);
  return Wire.available() ? (uint8_t)Wire.read() : 0;
}
static void ioWr(uint8_t a, uint8_t reg, uint8_t v) {
  Wire.beginTransmission(a);
  Wire.write(reg);
  Wire.write(v);
  Wire.endTransmission();
}
// Ausgang setzen (Pin wird dabei zum Ausgang und nicht hochohmig)
static void ioOut(uint8_t a, int pin, bool on) {
  uint8_t b = (uint8_t)(1u << pin);
  ioWr(a, 0x05, on ? (ioRd(a, 0x05) | b) : (ioRd(a, 0x05) & (uint8_t)~b));
  ioWr(a, 0x03, ioRd(a, 0x03) | b);
  ioWr(a, 0x07, ioRd(a, 0x07) & (uint8_t)~b);
}

// Laden einschalten (1.18.13): Das Ladegerät AW32001 (I²C 0x49) lädt nach dem Start NICHT von selbst – Register 0x01,
// Bit 3 = 1 heißt „Laden aus“. 0xA2 ist die Einstellung, die Arduino/M5Stack zum Reparieren nutzen („fixBMS“): Laden an.
// Wird alle 60 s geprüft, weil der Baustein nach Ablauf seines Wachhunds auf die Grundeinstellung zurückfällt.
static bool chargeOk = false;  // Ladegerät antwortet
static uint32_t chargeFix = 0;  // wie oft das Laden wieder eingeschaltet werden musste (Anzeige)
// 1.18.28: Wachhund des Ladegeräts aus (Register 0x05, Bits 6–5 = 00 – so macht es auch die Arduino-Bibliothek
// Arduino_Nesso_N1, NessoBattery::begin). Ab Werk läuft er 160 s; ungefüttert setzt der Baustein sich zurück und das
// Gerät startet neu oder geht ganz aus – im Tiefschlaf (10 Min. ohne Fütterung) blieb der Nesso so dauerhaft aus.
static void chargeWdOff() {
  Wire.beginTransmission(0x49);
  if (Wire.endTransmission() != 0) return;
  uint8_t v = ioRd(0x49, 0x05);
  if (v & 0x60) ioWr(0x49, 0x05, (uint8_t)(v & ~0x60));
}
static void charge() {
  static uint32_t at = 0;
  if (at && millis() - at < 60000) return;
  at = millis() ? millis() : 1;
  Wire.beginTransmission(0x49);
  chargeOk = Wire.endTransmission() == 0;
  // 1.18.21: nur eingreifen, wenn das Laden wirklich aus ist (Bit 3). Vorher wurde bei jeder Abweichung von 0xA2
  // geschrieben – mit Kabel stehen dort womöglich andere Bits, und jedes Schreiben könnte die Versorgung umschalten.
  if (chargeOk) {
    chargeWdOff();  // fällt der Baustein auf die Grundeinstellung zurück, läuft auch der Wachhund wieder
    uint8_t v = ioRd(0x49, 0x01);
    if (v & 0x08) {
      ioWr(0x49, 0x01, 0xA2);
      chargeFix++;
    }
  }
}
static int detect() { return 1; }
static void begin(int, int) {
  Wire.begin(10, 8, 100000);  // meist schon durch md_board_init() gestartet
  // KEY1/KEY2 (E0 P0/P1): Eingänge mit Pull-up
  ioWr(E0, 0x03, ioRd(E0, 0x03) & (uint8_t)~0x03);
  ioWr(E0, 0x0D, ioRd(E0, 0x0D) | 0x03);
  ioWr(E0, 0x0B, ioRd(E0, 0x0B) | 0x03);
  ioOut(E1, 7, true);  // 1.18.27: grüne LED aus (leuchtet bei LOW) – der Expander behält den Zustand über den Tiefschlaf
  charge();
}
static void vext(bool) {}
// Taste KEY1 gedrückt? (gegen Masse)
static bool keyDown() {
  static uint32_t at = 0;
  static bool down = false;
  if (millis() - at >= 50) {  // höchstens 20-mal pro Sekunde über I²C fragen
    at = millis();
    down = (ioRd(E0, 0x0F) & 0x01) == 0;
  }
  return down;
}

// LoRa einschalten: Reset/Freigabe (E0 P7), Antennenschalter (E0 P6), rauscharmer Verstärker (E0 P5)
static bool loraOn = false;
static void fem(bool on) {
  if (on && !loraOn) {
    ioOut(E0, 7, false);
    delay(10);
    ioOut(E0, 7, true);
    delay(20);
  }
  if (!on) ioOut(E0, 7, false);
  ioOut(E0, 6, on);
  ioOut(E0, 5, on);
  loraOn = on;
}
static int radioDbm(int dbm) { return dbm < -9 ? -9 : (dbm > 22 ? 22 : dbm); }

// Akkuspannung über die Ladestandsanzeige BQ27220 (Befehl 0x08 = Spannung in mV), 0 = unbekannt
static int batteryMv() {
  charge();
  Wire.beginTransmission(0x55);
  Wire.write(0x08);
  if (Wire.endTransmission(false) != 0) return 0;
  if (Wire.requestFrom((uint8_t)0x55, (uint8_t)2) != 2) return 0;
  int mv = Wire.read() | (Wire.read() << 8);
  return (mv >= 2500 && mv <= 4600) ? mv : 0;
}
static bool gauge(uint8_t cmd, int16_t& v) {
  Wire.beginTransmission(0x55);
  Wire.write(cmd);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((uint8_t)0x55, (uint8_t)2) != 2) return false;
  v = (int16_t)(Wire.read() | (Wire.read() << 8));
  return true;
}
// Ladestand in % (Befehl 0x2C = StateOfCharge), -1 = unbekannt
static int batteryPct() {
  int16_t p;
  return gauge(0x2C, p) && p >= 0 && p <= 100 ? p : -1;
}
// Strom in mA (Befehl 0x0C, mit Vorzeichen): > 0 lädt, < 0 entlädt
static int batteryMa() {
  int16_t ma;
  return gauge(0x0C, ma) ? ma : 0;
}
#define MD_BAT_GAUGE 1
// Vor dem Tiefschlaf (1.18.18): Der I/O-Expander behält seine Ausgänge auch im Tiefschlaf – Hintergrundlicht (E1 P6),
// LED (E1 P7) und LoRa (E0) also ausdrücklich abschalten, sonst leuchtet ein leeres Display die ganze Nacht.
static bool keepGrove = false;  // 5 V der Grove-Buchse im Tiefschlaf anlassen (MH-Z19 braucht Vorheizen)

// ---- Grüne LED im Tiefschlaf (1.18.33): ausprobieren statt raten ----
// Bis 1.18.26 leuchtete sie im Tiefschlaf (versehentlich, ein paar mA Dauerlast). 1.18.27 schaltete sie aus – danach
// wachte der Nesso nicht mehr auf. 1.18.28 schaltete aber auch den Wachhund des Ladegeräts ab, der wahrscheinlicher
// schuld war; seit 1.18.30 leuchtet sie wieder. Jetzt prüft das Gerät selbst: Es schläft mit LED aus und merkt sich das
// im Flash. Wacht es danach vom Zeitgeber auf, hat es geklappt (nach 5 Mal steht es fest, danach kein Schreiben mehr).
// Startet es stattdessen „frisch“ (Strom war weg), schläft es künftig mit LED an. Einstellung „nled“: 0 automatisch,
// 1 immer an, 2 immer aus. Zustand „nledst“: 0 wird geprüft, 1 aus klappt, 2 an nötig.
static int ledMode = 0, ledState = 0;
static bool ledProbe = false;  // dieser Schlaf ist ein Versuch mit LED aus
static void ledLearn(int mode) {
  ledMode = mode;
  Preferences p;
  p.begin("mdcfg", false);
  ledState = p.getInt("nledst", 0);
  if (p.getBool("nledzz", false)) {  // letzter Schlaf war ein Versuch
    esp_reset_reason_t r = esp_reset_reason();
    if (r == ESP_RST_DEEPSLEEP) {
      int ok = p.getInt("nledok", 0) + 1;
      p.putInt("nledok", ok);
      if (ok >= 5) ledState = 1;
    } else if (r == ESP_RST_POWERON || r == ESP_RST_BROWNOUT) {
      ledState = 2;  // Versorgung ist im Tiefschlaf weggefallen
    }
    p.putBool("nledzz", false);
    p.putInt("nledst", ledState);
  }
  p.end();
}
// Automatik zurücksetzen (Einstellung neu auf „automatisch“ gestellt): wieder prüfen
static void ledRelearn() {
  Preferences p;
  p.begin("mdcfg", false);
  p.putInt("nledst", 0);
  p.putInt("nledok", 0);
  p.putBool("nledzz", false);
  p.end();
  ledState = 0;
}
static bool ledOnInSleep() { return ledMode == 1 || (ledMode == 0 && ledState == 2); }

static void sleepPins() {
  chargeWdOff();  // 1.18.28: sicher aus, bevor das Gerät für Minuten niemanden mehr füttert
  fem(false);  // LoRa-Chip bleibt im Reset (E0 P7)
  ioOut(E1, 6, false);
  // Grüne LED (leuchtet bei LOW): siehe ledLearn()
  bool led = ledOnInSleep();
  ioOut(E1, 7, !led);
  if (!led && ledMode == 0 && ledState == 0) {  // Versuch: vor dem Schlaf merken
    Preferences p;
    p.begin("mdcfg", false);
    p.putBool("nledzz", true);
    p.end();
  }
  if (!keepGrove) ioOut(E1, 2, false);  // 1.18.21: Grove-5 V auch im LoRaWAN-Tiefschlaf aus
  // 1.18.21: Lagesensor in den Ruhemodus – er ist im Tiefschlaf ohnehin nutzlos (weckt nicht), braucht an aber ~1 mA
  ioWr(0x68, 0x7D, 0x00);
  delayMicroseconds(500);
  ioWr(0x68, 0x7C, 0x03);
}

}  // namespace board
