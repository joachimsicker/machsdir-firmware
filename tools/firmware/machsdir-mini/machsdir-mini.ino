// Copyright (c) 2026 Joachim Sicker – machsdir.io · MIT-Lizenz (siehe LICENSE) · Hinweis auf machsdir.io bei Weitergabe bitte erhalten
/*
  machsdir.io Mini – Selbstbau-Sensor für den klassischen Arduino Uno (R3) und Arduino Nano (ATmega328P)
  ---------------------------------------------------------------------------------------------------
  Diese Boards haben kein Netz und nur 2 KB Arbeitsspeicher. Der Sketch misst und schreibt jede Messung als Zeile
  „MDREP {…}“ über USB. Ein PC oder Raspberry Pi mit `machsdir sensor --serial /dev/ttyACM0` (Windows: COM3 …)
  reicht die Werte mit dem Geräteschlüssel an machsdir.io weiter – der Schlüssel liegt also nicht auf dem Arduino.

  Module (unten einschalten, Pins wie in der Bauanleitung auf machsdir.io/build):
    DS18B20 (Temperatur, mehrere am selben Pin), BH1750 (Helligkeit, I²C an A4/A5), PIR (Bewegung),
    Reed-Kontakt (Tür/Fenster), Bodenfeuchte (analog), LDR (Helligkeit, analog), HC-SR04 (Abstand)
  Bewegung und Tür/Fenster werden sofort gemeldet, alles andere im Abstand INTERVAL_S.

  Arduino IDE: Board „Arduino Uno“ bzw. „Arduino Nano“ (bei Nachbauten oft „ATmega328P (Old Bootloader)“),
  Bibliotheken „OneWire“ und „DallasTemperature“ (nur wenn USE_DS18B20 1 ist). Hochladen – fertig.

  Lizenz: MIT – machsdir.io
*/

// ---------------- Einstellungen ----------------
#define NAME "arduino-sensor"  // erscheint in machsdir.io als Gerätename (leer = Kennung)
#define INTERVAL_S 60          // Messabstand in Sekunden (mind. 10)

#define USE_DS18B20 1  // Temperatur
#define USE_BH1750 0   // Helligkeit in Lux (I²C: SDA = A4, SCL = A5)
#define USE_PIR 0      // Bewegungsmelder
#define USE_CONTACT 0  // Reed-Kontakt (Tür/Fenster), schaltet nach GND
#define USE_SOIL 0     // Bodenfeuchte, kapazitiv (analog)
#define USE_LDR 0      // Fotowiderstand mit 10 kΩ nach GND (analog)
#define USE_HCSR04 0   // Ultraschall-Abstand

#define PIN_ONEWIRE 2
#define PIN_PIR 3
#define PIN_CONTACT 4
#define PIN_TRIG 5
#define PIN_ECHO 6
#define PIN_SOIL A0
#define PIN_LDR A1

// Bodenfeuchte: Messwert in mV trocken (an der Luft) und nass (im Wasserglas) – einmal nachmessen und eintragen
#define SOIL_DRY_MV 3000
#define SOIL_WET_MV 1300

// ---------------- ab hier nichts ändern ----------------
#include <EEPROM.h>
#if USE_DS18B20
#include <OneWire.h>
#include <DallasTemperature.h>
#endif
#if USE_BH1750
#include <Wire.h>
#endif

#define FW "machsdir-mini/1.0"
#if defined(ARDUINO_AVR_NANO)
#define BOARD "arduino-nano"
#else
#define BOARD "arduino-uno"
#endif

#if USE_DS18B20
OneWire ow(PIN_ONEWIRE);
DallasTemperature ds(&ow);
#endif

static char nodeId[16];
static unsigned long lastSend = 0, lastEvent = 0;
static int lastPir = -1, lastCon = -1;

// Kennung einmal zufällig erzeugen und im EEPROM behalten (Adresse 0: Kennzeichen 0x6D, 1–3: Zufall)
static void makeId() {
  if (EEPROM.read(0) != 0x6D) {
    randomSeed(analogRead(A3) ^ (analogRead(A2) << 4) ^ micros());
    for (int i = 1; i <= 3; i++) EEPROM.update(i, (uint8_t)random(256));
    EEPROM.update(0, 0x6D);
  }
  snprintf(nodeId, sizeof(nodeId), "machsdir-%02x%02x%02x", EEPROM.read(1), EEPROM.read(2), EEPROM.read(3));
}

static int adcMv(uint8_t pin) {
  long s = 0;
  for (int i = 0; i < 8; i++) s += analogRead(pin);
  return (int)(s * 5000L / 8 / 1023);  // 5-V-Referenz
}

#if USE_HCSR04
static float distanceCm() {
  float best = -1;
  for (int i = 0; i < 3; i++) {
    digitalWrite(PIN_TRIG, LOW);
    delayMicroseconds(2);
    digitalWrite(PIN_TRIG, HIGH);
    delayMicroseconds(10);
    digitalWrite(PIN_TRIG, LOW);
    unsigned long us = pulseIn(PIN_ECHO, HIGH, 30000UL);
    if (us > 0) {
      float d = us / 58.0f;
      if (best < 0 || d < best) best = d;  // kürzester Wert: Echos von weiter weg ignorieren
    }
    delay(30);
  }
  return best;
}
#endif

#if USE_BH1750
static bool bhOk = false;
static void bhBegin() {
  Wire.begin();
  Wire.beginTransmission(0x23);
  Wire.write(0x10);  // dauernd messen, hohe Auflösung
  bhOk = Wire.endTransmission() == 0;
}
static float bhLux() {
  if (!bhOk) return -1;
  Wire.requestFrom(0x23, 2);
  if (Wire.available() < 2) return -1;
  uint16_t v = ((uint16_t)Wire.read() << 8) | Wire.read();
  return v / 1.2f;
}
#endif

// Ein Messwert als JSON-Objekt: "schlüssel":{"feld":wert}
static bool first;
static void item(const char* key, const char* field) {
  if (!first) Serial.print(',');
  first = false;
  Serial.print('"');
  Serial.print(key);
  Serial.print(F("\":{\""));
  Serial.print(field);
  Serial.print(F("\":"));
}

static void report() {
  first = true;
  Serial.print(F("MDREP {\"node\":\""));
  Serial.print(nodeId);
  Serial.print(F("\",\"name\":\""));
  Serial.print(strlen(NAME) ? NAME : nodeId);
  Serial.print(F("\",\"fw\":\"" FW "\",\"board\":\"" BOARD "\",\"uptime\":"));
  Serial.print(millis() / 1000);
  Serial.print(F(",\"sensors\":{"));
#if USE_DS18B20
  ds.requestTemperatures();
  DeviceAddress a;
  for (uint8_t i = 0; i < ds.getDeviceCount() && i < 8; i++) {
    if (!ds.getAddress(a, i)) continue;
    float c = ds.getTempC(a);
    if (c == DEVICE_DISCONNECTED_C || c == 85.0f) continue;
    char k[26];
    snprintf(k, sizeof(k), "ds18b20:%02x%02x%02x%02x%02x%02x%02x%02x", a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7]);
    item(k, "temperature");
    Serial.print(c, 2);
    Serial.print('}');
  }
#endif
#if USE_BH1750
  float lx = bhLux();
  if (lx >= 0) {
    item("bh1750:0", "illuminance");
    Serial.print(lx, 1);
    Serial.print('}');
  }
#endif
#if USE_PIR
  item("pir:0", "motion");
  Serial.print(digitalRead(PIN_PIR) == HIGH ? F("true}") : F("false}"));
#endif
#if USE_CONTACT
  item("contact:0", "open");
  Serial.print(digitalRead(PIN_CONTACT) == HIGH ? F("true}") : F("false}"));
#endif
#if USE_SOIL
  int mv = adcMv(PIN_SOIL);
  long pct = (long)(SOIL_DRY_MV - mv) * 100 / (SOIL_DRY_MV - SOIL_WET_MV);
  item("soil:0", "moisture");
  Serial.print(constrain(pct, 0, 100));
  Serial.print(F(",\"raw_mv\":"));
  Serial.print(mv);
  Serial.print('}');
#endif
#if USE_LDR
  long lt = (long)adcMv(PIN_LDR) * 100 / 4700;  // LDR mit 10 kΩ an 5 V erreicht hell etwa 4,7 V
  item("ldr:0", "light");
  Serial.print(lt > 100 ? 100 : lt);
  Serial.print('}');
#endif
#if USE_HCSR04
  float d = distanceCm();
  if (d >= 2 && d <= 600) {
    item("hcsr04:0", "distance");
    Serial.print(d, 1);
    Serial.print('}');
  }
#endif
  Serial.println(F("}}"));
  lastSend = millis();
}

void setup() {
  Serial.begin(115200);
  makeId();
#if USE_DS18B20
  ds.begin();
#endif
#if USE_BH1750
  bhBegin();
#endif
#if USE_PIR
  pinMode(PIN_PIR, INPUT);
#endif
#if USE_CONTACT
  pinMode(PIN_CONTACT, INPUT_PULLUP);
#endif
#if USE_HCSR04
  pinMode(PIN_TRIG, OUTPUT);
  pinMode(PIN_ECHO, INPUT);
#endif
  Serial.print(F(FW " "));
  Serial.print(nodeId);
  Serial.println(F(" (" BOARD ") bereit – Werte gehen über USB an `machsdir sensor --serial`"));
}

void loop() {
  bool ev = false;
#if USE_PIR
  int p = digitalRead(PIN_PIR);
  if (lastPir >= 0 && p != lastPir) ev = true;
  lastPir = p;
#endif
#if USE_CONTACT
  int c = digitalRead(PIN_CONTACT);
  if (lastCon >= 0 && c != lastCon) ev = true;
  lastCon = c;
#endif
  if (ev && millis() - lastEvent > 3000) {
    lastEvent = millis();
    report();
  }
  unsigned long every = (unsigned long)(INTERVAL_S < 10 ? 10 : INTERVAL_S) * 1000UL;
  if (lastSend == 0 ? millis() > 3000 : millis() - lastSend > every) report();
  delay(20);
}
