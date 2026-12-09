// Kleine Anpassungsschicht, damit derselbe Code auf ESP32 (Arduino-Core von Espressif),
// Raspberry Pi Pico (arduino-pico von Earle Philhower) und STM32 (STM32duino) läuft.
// Gemeinsame Datei: tools/firmware/common → mit tools/dev/sync-firmware.sh in die Sketches kopieren.
#pragma once
#include <Arduino.h>
#include <Wire.h>

#if defined(ARDUINO_ARCH_ESP32)
#include <Preferences.h>
static inline uint64_t md_chip_id() { return ESP.getEfuseMac(); }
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
#if defined(ARDUINO_ARCH_STM32)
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
