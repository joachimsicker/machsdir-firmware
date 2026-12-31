// Copyright (c) 2026 Joachim Sicker – machsdir.io · MIT-Lizenz (siehe LICENSE) · Hinweis auf machsdir.io bei Weitergabe bitte erhalten
// Kleine Anpassungsschicht, damit derselbe Code auf ESP32 (Arduino-Core von Espressif),
// Raspberry Pi Pico (arduino-pico von Earle Philhower) und STM32 (STM32duino) läuft.
// Gemeinsame Datei: tools/firmware/common → mit tools/dev/sync-firmware.sh in die Sketches kopieren.
#pragma once
#include <Arduino.h>
#include <Wire.h>

#if defined(ARDUINO_ARCH_ESP32)
#include <Preferences.h>
#include <esp_mac.h>
// MAC des Chips (6 Byte, wie aufgedruckt, Byte 0 im untersten Byte). Chips mit Zigbee/Thread-Funk (C6, C5, H2) liefern
// die Werks-MAC als EUI-64 mit FF FE in der Mitte (8 Byte) – bis 1.19.0 ergab das Kennungen wie „machsdir-fffe15“,
// gleich für alle Boards einer Charge (auch LoRa-Kennung und DevEUI des Nesso N1). Ab 1.19.1 auf 6 Byte zurückgeführt.
static inline uint64_t md_chip_id() {
  uint8_t m[8] = {0};
  esp_efuse_mac_get_default(m);
#if CONFIG_SOC_IEEE802154_SUPPORTED
  if (m[3] == 0xFF && m[4] == 0xFE) {
    m[3] = m[5]; m[4] = m[6]; m[5] = m[7];
    m[6] = m[7] = 0;
  }
#endif
  uint64_t v = 0;
  for (int i = 5; i >= 0; i--) v = (v << 8) | m[i];
  return v;
}
static inline void md_restart() { ESP.restart(); }
static inline int md_adc_mv(int pin) { return (int)analogReadMilliVolts(pin); }
static inline void md_adc_begin() {}

#else
// ---------- Einstellungen ohne NVS: kleine JSON-Datei bzw. Flash-Ersatz ----------
#include <ArduinoJson.h>
#if defined(ARDUINO_ARCH_RP2040)
#include <LittleFS.h>
#include <pico/unique_id.h>
#define MD_FS 1
#elif defined(ARDUINO_ARCH_ESP8266)
#include <LittleFS.h>
#define MD_FS 1
#elif defined(ARDUINO_ARCH_NRF52)
#include <Adafruit_LittleFS.h>  // XIAO nRF52840: interner Flash (Adafruit-/Seeed-Kern)
#include <InternalFileSystem.h>
#define MD_NRF_FS 1
#elif defined(ARDUINO_ARCH_RENESAS)
#include <EEPROM.h>  // UNO R4: Datenflash, 8 KB
#define MD_EEPROM_R4 1
#ifndef MD_EEPROM_SIZE
#define MD_EEPROM_SIZE 1024
#endif
#elif defined(ARDUINO_ARCH_STM32)
#include <EEPROM.h>
#define MD_EEPROM 1
#ifndef MD_EEPROM_SIZE
#define MD_EEPROM_SIZE 1024
#endif
#endif

// Nachbildung der ESP32-Klasse Preferences (nur was mdcfg.h und die Sketches brauchen)
class Preferences {
 public:
  bool begin(const char*, bool readOnly = false) {
    ro_ = readOnly;
    load();
    return true;
  }
  void end() {
    if (!ro_ && dirty_) save();
    dirty_ = false;
  }
  bool isKey(const char* k) { return !doc_[k].isNull(); }
  String getString(const char* k, const String& d = String()) { return doc_[k].isNull() ? d : doc_[k].as<String>(); }
  int32_t getInt(const char* k, int32_t d = 0) { return doc_[k].isNull() ? d : doc_[k].as<int32_t>(); }
  bool getBool(const char* k, bool d = false) { return doc_[k].isNull() ? d : doc_[k].as<bool>(); }
  size_t putString(const char* k, const String& v) { doc_[k] = v; dirty_ = true; return v.length(); }
  size_t putInt(const char* k, int32_t v) { doc_[k] = v; dirty_ = true; return 4; }
  size_t putBool(const char* k, bool v) { doc_[k] = v; dirty_ = true; return 1; }
  bool clear() { doc_.clear(); doc_.to<JsonObject>(); dirty_ = true; return true; }

 private:
  JsonDocument doc_;
  bool ro_ = false, dirty_ = false;
  void load() {
    doc_.clear();
#if defined(MD_FS)
    static bool mounted = false;
    if (!mounted) mounted = LittleFS.begin();
    File f = LittleFS.open("/mdcfg.json", "r");
    if (f) { deserializeJson(doc_, f); f.close(); }
#elif defined(MD_EEPROM)
    String s;
    eeprom_buffer_fill();  // ganze Flash-Seite in den RAM
    for (int i = 0; i < MD_EEPROM_SIZE; i++) {
      char c = (char)eeprom_buffered_read_byte(i);
      if (c == 0 || (uint8_t)c == 0xFF) break;
      s += c;
    }
    deserializeJson(doc_, s);
#elif defined(MD_NRF_FS)
    static bool mounted = false;
    if (!mounted) mounted = InternalFS.begin();
    Adafruit_LittleFS_Namespace::File f(InternalFS);
    if (f.open("/mdcfg.json", Adafruit_LittleFS_Namespace::FILE_O_READ)) {
      deserializeJson(doc_, f);
      f.close();
    }
#elif defined(MD_EEPROM_R4)
    String s;
    for (int i = 0; i < MD_EEPROM_SIZE; i++) {
      char c = (char)EEPROM.read(i);
      if (c == 0 || (uint8_t)c == 0xFF) break;
      s += c;
    }
    deserializeJson(doc_, s);
#endif
    if (!doc_.is<JsonObject>()) doc_.to<JsonObject>();
  }
  void save() {
#if defined(MD_FS)
    File f = LittleFS.open("/mdcfg.json", "w");
    if (f) { serializeJson(doc_, f); f.close(); }
#elif defined(MD_EEPROM)
    String s;
    serializeJson(doc_, s);
    if (s.length() >= MD_EEPROM_SIZE) return;  // zu groß: lieber nichts überschreiben
    eeprom_buffer_fill();
    for (size_t i = 0; i < s.length(); i++) eeprom_buffered_write_byte(i, s[i]);
    eeprom_buffered_write_byte(s.length(), 0);
    eeprom_buffer_flush();  // einmal schreiben statt Byte für Byte (schont den Flash)
#elif defined(MD_NRF_FS)
    InternalFS.remove("/mdcfg.json");  // FILE_O_WRITE hängt sonst an
    Adafruit_LittleFS_Namespace::File f(InternalFS);
    if (f.open("/mdcfg.json", Adafruit_LittleFS_Namespace::FILE_O_WRITE)) {
      serializeJson(doc_, f);
      f.close();
    }
#elif defined(MD_EEPROM_R4)
    String s;
    serializeJson(doc_, s);
    if (s.length() >= MD_EEPROM_SIZE) return;
    for (size_t i = 0; i < s.length(); i++) EEPROM.update((int)i, (uint8_t)s[i]);  // update: nur geänderte Bytes
    EEPROM.update((int)s.length(), 0);
#endif
  }
};

#if defined(ARDUINO_ARCH_RP2040)
static inline uint64_t md_chip_id() {
  pico_unique_board_id_t id;
  pico_get_unique_board_id(&id);
  uint64_t v = 0;
  for (int i = 0; i < 8; i++) v = (v << 8) | id.id[i];
  return v;
}
static inline void md_restart() { rp2040.reboot(); }
static inline void md_adc_begin() { analogReadResolution(12); }
static inline int md_adc_mv(int pin) { return (int)((uint32_t)analogRead(pin) * 3300u / 4095u); }
#elif defined(ARDUINO_ARCH_STM32)
static inline uint64_t md_chip_id() { return ((uint64_t)HAL_GetUIDw1() << 32) ^ HAL_GetUIDw0() ^ ((uint64_t)HAL_GetUIDw2() << 16); }
static inline void md_restart() { NVIC_SystemReset(); }
static inline void md_adc_begin() { analogReadResolution(12); }
static inline int md_adc_mv(int pin) { return (int)((uint32_t)analogRead(pin) * 3300u / 4095u); }
#elif defined(ARDUINO_ARCH_ESP8266)
static inline uint64_t md_chip_id() { return ((uint64_t)ESP.getFlashChipId() << 32) ^ ESP.getChipId(); }
static inline void md_restart() { ESP.restart(); }
static inline void md_adc_begin() {}
static inline int md_adc_mv(int pin) { return (int)((uint32_t)analogRead(pin) * 3300u / 1023u); }  // D1 mini/NodeMCU: Teiler auf 3,3 V
#elif defined(ARDUINO_ARCH_NRF52)
static inline uint64_t md_chip_id() { return ((uint64_t)NRF_FICR->DEVICEID[1] << 32) | NRF_FICR->DEVICEID[0]; }
static inline void md_restart() { NVIC_SystemReset(); }
static inline void md_adc_begin() { analogReadResolution(12); }
static inline int md_adc_mv(int pin) { return (int)((uint32_t)analogRead(pin) * 3600u / 4095u); }  // Referenz 3,6 V (Standard)
#elif defined(ARDUINO_ARCH_RENESAS)
// UNO R4: eindeutige Kennung aus dem Chip (FSP), Neustart über CMSIS, ADC mit 5 V Referenz (14 Bit)
static inline uint64_t md_chip_id() {
  const bsp_unique_id_t* u = R_BSP_UniqueIdGet();
  return ((uint64_t)u->unique_id_words[0] << 32) ^ u->unique_id_words[1] ^ ((uint64_t)u->unique_id_words[2] << 16) ^ u->unique_id_words[3];
}
static inline void md_restart() { NVIC_SystemReset(); }
static inline void md_adc_begin() { analogReadResolution(14); }
static inline int md_adc_mv(int pin) { return (int)((uint32_t)analogRead(pin) * 5000u / 16383u); }
#endif
#endif

// I²C mit freien Pins starten. Liefert den passenden Bus.
static TwoWire* md_i2c(int sda, int scl, bool second) {
#if defined(ARDUINO_ARCH_ESP32)
#if SOC_I2C_NUM > 1
  TwoWire* w = second ? &Wire1 : &Wire;
#else
  (void)second;
  TwoWire* w = &Wire;
#endif
  w->begin(sda, scl, 100000);
  return w;
#elif defined(ARDUINO_ARCH_RP2040)
  (void)second;
  // I2C0: SDA 0/4/8/12/16/20, SCL 1/5/9/13/17/21 – sonst I2C1
  TwoWire* w = (sda % 4 == 0) ? &Wire : &Wire1;
  w->setSDA(sda);
  w->setSCL(scl);
  w->begin();
  w->setClock(100000);
  return w;
#elif defined(ARDUINO_ARCH_ESP8266)
  (void)second;
  Wire.begin(sda, scl);
  Wire.setClock(100000);
  return &Wire;
#elif defined(ARDUINO_ARCH_NRF52)
  (void)second;
  Wire.setPins(sda, scl);
  Wire.begin();
  Wire.setClock(100000);
  return &Wire;
#elif defined(ARDUINO_ARCH_RENESAS)
  // UNO R4: I²C liegt fest auf SDA/SCL (= A4/A5)
  (void)sda;
  (void)scl;
  (void)second;
  Wire.begin();
  Wire.setClock(100000);
  return &Wire;
#else
  (void)second;
  Wire.setSDA(sda);
  Wire.setSCL(scl);
  Wire.begin();
  Wire.setClock(100000);
  return &Wire;
#endif
}

// Kurze, zeitkritische Abschnitte (DHT22, HX711): Unterbrechungen sperren.
#if defined(ARDUINO_ARCH_ESP32)
static portMUX_TYPE md_mux = portMUX_INITIALIZER_UNLOCKED;
static inline void md_lock() { portENTER_CRITICAL(&md_mux); }
static inline void md_unlock() { portEXIT_CRITICAL(&md_mux); }
#else
static inline void md_lock() { noInterrupts(); }
static inline void md_unlock() { interrupts(); }
#endif
#ifndef IRAM_ATTR
#define IRAM_ATTR
#endif

// Serielle Schnittstelle für UART-Sensoren (MH-Z19, SDS011, PMS5003) auf freien Pins.
#if defined(ARDUINO_ARCH_STM32) || defined(ARDUINO_ARCH_RENESAS) || defined(ARDUINO_ARCH_ESP8266) || defined(ARDUINO_ARCH_NRF52)
#include <SoftwareSerial.h>
#endif
static Stream* md_uart(int rx, int tx, uint32_t baud) {
#if defined(ARDUINO_ARCH_ESP32)
  Serial1.begin(baud, SERIAL_8N1, rx, tx);
  return &Serial1;
#elif defined(ARDUINO_ARCH_RP2040)
  SerialPIO* s = new SerialPIO(tx, rx, 64);  // PIO: jeder Pin geht
  s->begin(baud);
  return s;
#else
  SoftwareSerial* s = new SoftwareSerial(rx, tx);
  s->begin(baud);
  return s;
#endif
}
