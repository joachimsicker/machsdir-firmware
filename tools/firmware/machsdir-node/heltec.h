// Copyright (c) 2026 Joachim Sicker – machsdir.io · MIT-Lizenz (siehe LICENSE) · Hinweis auf machsdir.io bei Weitergabe bitte erhalten
// Heltec WiFi LoRa 32 V3 / V4: Pins, Stromversorgung, Akku, LoRa-Verstärker (V4).
#pragma once
#include <Arduino.h>
#include <SPI.h>
#include <driver/gpio.h>
#include <esp_flash.h>

namespace board {

// gemeinsam für V3 und V4 (pinkompatibel)
static const int OLED_SDA = 17, OLED_SCL = 18, OLED_RST = 21;
static const int VEXT = 36;       // schaltet OLED-Versorgung, LOW = an
static const int LED = 35;
static const int BUTTON = 0;      // PRG-Taste
static const int VBAT = 1;        // Akkuspannung über Teiler 390k/100k
static const int ADC_CTRL = 37;   // schaltet den Teiler zu
static const int LORA_NSS = 8, LORA_SCK = 9, LORA_MOSI = 10, LORA_MISO = 11, LORA_RST = 12, LORA_BUSY = 13, LORA_DIO1 = 14;
static const float LORA_TCXO = 1.8;
static const bool LORA_LDO = false;          // Regler: DC-DC
static const bool LORA_DIO2_SWITCH = true;   // Antennenschalter über DIO2
// nur V4: Sende-/Empfangsverstärker (FEM). V4.2 = GC1109, V4.3 = KCT8103L – wir bedienen beide.
static const int FEM_POWER = 7, FEM_EN = 2, FEM_PA_V42 = 46, FEM_CTX_V43 = 5;
static const int FEM_GAIN_DB = 11;  // Verstärkung bei kleiner Eingangsleistung

static int version = 3;
static bool adcCtrlHigh = false;

// V3 hat 8 MB Flash, V4 16 MB – so lässt sich das Board ohne Einstellung erkennen
static int detect() {
  uint32_t size = 0;
  if (esp_flash_get_physical_size(NULL, &size) == ESP_OK && size >= 16u * 1024 * 1024) return 4;
  return 3;
}

static void release(int pin) { gpio_hold_dis((gpio_num_t)pin); }

static void begin(int v, int adcHigh) {
  version = v;
  adcCtrlHigh = adcHigh < 0 ? (v == 4) : adcHigh;  // V4: HIGH, V3: LOW (V3.2 teils HIGH – in den Einstellungen umstellbar)
  for (int p : {VEXT, FEM_POWER, FEM_EN, FEM_PA_V42, FEM_CTX_V43, LORA_NSS, LORA_RST}) release(p);  // 1.18.16: auch Funkchip-Pins
  pinMode(BUTTON, INPUT_PULLUP);
}

// OLED-Versorgung
static void vext(bool on) {
  pinMode(VEXT, OUTPUT);
  digitalWrite(VEXT, on ? LOW : HIGH);
}

// LoRa-Verstärker der V4 ein/aus (V3 hat keinen)
static void fem(bool on) {
  if (version != 4) return;
  pinMode(FEM_POWER, OUTPUT);
  pinMode(FEM_EN, OUTPUT);
  pinMode(FEM_PA_V42, OUTPUT);
  pinMode(FEM_CTX_V43, OUTPUT);
  digitalWrite(FEM_POWER, on ? HIGH : LOW);
  digitalWrite(FEM_EN, on ? HIGH : LOW);
  digitalWrite(FEM_PA_V42, on ? HIGH : LOW);  // V4.2: Verstärker statt Bypass
  digitalWrite(FEM_CTX_V43, LOW);             // V4.3: Empfang über LNA; Senden schaltet DIO2
}

// Sendeleistung am SX1262, damit am Antennenausgang etwa „dbm“ ankommen
static int radioDbm(int dbm) {
  int r = version == 4 ? dbm - FEM_GAIN_DB : dbm;
  return r < -9 ? -9 : (r > 22 ? 22 : r);
}

// Akkuspannung in mV, 0 = kein Akku erkennbar
static int batteryMv() {
  pinMode(ADC_CTRL, OUTPUT);
  digitalWrite(ADC_CTRL, adcCtrlHigh ? HIGH : LOW);
  delay(5);
  uint32_t s = 0;
  for (int i = 0; i < 8; i++) s += analogReadMilliVolts(VBAT);
  pinMode(ADC_CTRL, INPUT);  // Teiler wieder abtrennen (spart Strom)
  int mv = (int)(s / 8 * 4.9f * 1.045f);
  return (mv >= 2500 && mv <= 4600) ? mv : 0;
}

// Vor dem Tiefschlaf: alles aus und so festhalten
// Funkchip SX1262 schlafen legen (1.18.16): Nach dem Einschalten steht er im Bereitschaftsmodus und zieht so rund
// 0,6 mA – auch wenn LoRa gar nicht benutzt wird und der ESP32 im Tiefschlaf liegt (ein Vielfaches des ESP32 selbst).
// „SetSleep“ (0x84) per SPI senkt das auf etwa 1 µA. Weckt sich beim nächsten Start von selbst (NSS low).
static void radioSleep() {
  pinMode(LORA_RST, OUTPUT);
  digitalWrite(LORA_RST, HIGH);
  pinMode(LORA_NSS, OUTPUT);
  digitalWrite(LORA_NSS, HIGH);
  pinMode(LORA_BUSY, INPUT);
  SPI.begin(LORA_SCK, LORA_MISO, LORA_MOSI, -1);
  uint32_t t = millis();
  while (digitalRead(LORA_BUSY) == HIGH && millis() - t < 20) delay(1);
  SPI.beginTransaction(SPISettings(2000000, MSBFIRST, SPI_MODE0));
  digitalWrite(LORA_NSS, LOW);
  SPI.transfer(0x84);  // SetSleep
  SPI.transfer(0x00);  // Kaltstart (Einstellungen werden beim nächsten Start ohnehin neu gesetzt)
  digitalWrite(LORA_NSS, HIGH);
  SPI.endTransaction();
  delay(2);
  gpio_hold_en((gpio_num_t)LORA_NSS);  // NSS im Tiefschlaf HIGH halten (LOW würde den Chip wecken)
}
static void sleepPins() {
  radioSleep();
  vext(false);
  fem(false);
  gpio_hold_en((gpio_num_t)VEXT);
  gpio_hold_en((gpio_num_t)LORA_RST);
  if (version == 4)
    for (int p : {FEM_POWER, FEM_EN, FEM_PA_V42}) gpio_hold_en((gpio_num_t)p);
#if defined(SOC_GPIO_SUPPORT_HOLD_SINGLE_IO_IN_DSLP) && !SOC_GPIO_SUPPORT_HOLD_SINGLE_IO_IN_DSLP
  gpio_deep_sleep_hold_en();
#endif
}

}  // namespace board
