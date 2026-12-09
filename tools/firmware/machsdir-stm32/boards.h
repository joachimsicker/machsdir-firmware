// Board-Beschreibung je Ziel: Name, Standard-Pins, erlaubte Pins, Funk.
// Die Standard-Pins (MD_DEF) MÜSSEN zu app/Diy/Boards.php passen – tests/diy.php prüft das.
// Reihenfolge in MD_DEF: sda, scl, onewire, pir, contact, soil, ldr, trig, echo
//
// Gemeinsame Datei: liegt in tools/firmware/common und wird mit tools/dev/sync-firmware.sh in die Sketches kopiert.
#pragma once

// ---------- Heltec WiFi LoRa 32 V3/V4 (ESP32-S3) ----------
#if defined(MD_HELTEC) || defined(ARDUINO_HELTEC_WIFI_LORA_32_V3) || defined(ARDUINO_HELTEC_WIFI_LORA_32_V4)
#ifndef MD_HELTEC
#define MD_HELTEC 1
#endif
#define MD_FW_ID "heltec"
#define MD_WIFI 1
static const int MD_DEF[9] = {41, 42, 47, 48, 39, 6, 4, 40, 3};  // board:heltec
static const int MD_DIG[] = {3, 4, 6, 39, 40, 41, 42, 47, 48};
static const int MD_ADC[] = {3, 4, 6};
static const int MD_RES[] = {0, 1, 2, 5, 7, 8, 9, 10, 11, 12, 13, 14, 17, 18, 19, 20, 21, 26, 33, 34, 35, 36, 37, 38, 43, 44, 45, 46};
static const int MD_BTN = 0;

// ---------- ESP32-S3 (DevKitC-1) ----------
#elif defined(CONFIG_IDF_TARGET_ESP32S3)
#define MD_FW_ID "s3"
#define MD_BOARD "esp32-s3"
#define MD_WIFI 1
static const int MD_DEF[9] = {8, 9, 4, 5, 6, 1, 2, 17, 18};  // board:s3
static const int MD_DIG[] = {1, 2, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 21, 39, 40, 41, 42, 47, 48};
static const int MD_ADC[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
static const int MD_RES[] = {0, 3, 19, 20, 35, 36, 37, 38, 43, 44, 45, 46};
static const int MD_BTN = 0;

// ---------- ESP32-S2 (DevKitM-1) ----------
#elif defined(CONFIG_IDF_TARGET_ESP32S2)
#define MD_FW_ID "s2"
#define MD_BOARD "esp32-s2"
#define MD_WIFI 1
static const int MD_DEF[9] = {8, 9, 4, 5, 6, 1, 2, 10, 11};  // board:s2
static const int MD_DIG[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 21, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42};
static const int MD_ADC[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
static const int MD_RES[] = {0, 18, 19, 20, 26, 43, 44, 45, 46};
static const int MD_BTN = 0;

// ---------- ESP32-C3 (DevKitM-1) ----------
#elif defined(CONFIG_IDF_TARGET_ESP32C3)
#define MD_FW_ID "c3"
#define MD_BOARD "esp32-c3"
#define MD_WIFI 1
static const int MD_DEF[9] = {5, 6, 7, 10, 3, 0, 1, 4, 18};  // board:c3
static const int MD_DIG[] = {0, 1, 3, 4, 5, 6, 7, 10, 18, 19};
static const int MD_ADC[] = {0, 1, 3, 4};
static const int MD_RES[] = {2, 8, 9, 20, 21};
static const int MD_BTN = 9;

// ---------- ESP32-C6 (DevKitC-1) ----------
#elif defined(CONFIG_IDF_TARGET_ESP32C6)
#define MD_FW_ID "c6"
#define MD_BOARD "esp32-c6"
#define MD_WIFI 1
static const int MD_DEF[9] = {22, 23, 21, 20, 19, 2, 3, 10, 11};  // board:c6
static const int MD_DIG[] = {0, 1, 2, 3, 6, 7, 10, 11, 18, 19, 20, 21, 22, 23};
static const int MD_ADC[] = {0, 1, 2, 3, 6};
static const int MD_RES[] = {4, 5, 8, 9, 12, 13, 15, 16, 17};
static const int MD_BTN = 9;

// ---------- ESP32-P4 (Function-EV-Board, WLAN über ESP32-C6/ESP-Hosted) ----------
#elif defined(CONFIG_IDF_TARGET_ESP32P4)
#define MD_FW_ID "p4"
#define MD_BOARD "esp32-p4"
#define MD_WIFI 1
static const int MD_DEF[9] = {7, 8, 5, 6, 4, 20, 21, 32, 33};  // board:p4
static const int MD_DIG[] = {2, 3, 4, 5, 6, 7, 8, 20, 21, 22, 23, 26, 27, 32, 33, 46, 47, 48, 53, 54};
static const int MD_ADC[] = {20, 21, 22, 23, 53, 54};
static const int MD_RES[] = {35, 36, 37, 38};
static const int MD_BTN = 35;

// ---------- ESP32 (DevKitC, DevKit V1) ----------
#elif defined(CONFIG_IDF_TARGET_ESP32)
#define MD_FW_ID "esp32"
#define MD_BOARD "esp32"
#define MD_WIFI 1
static const int MD_DEF[9] = {21, 22, 4, 27, 26, 34, 35, 5, 18};  // board:esp32
static const int MD_DIG[] = {4, 5, 13, 14, 16, 17, 18, 19, 21, 22, 23, 25, 26, 27, 32, 33};
static const int MD_ADC[] = {32, 33, 34, 35, 36, 39};
static const int MD_INONLY[] = {34, 35, 36, 39};
static const int MD_RES[] = {0, 1, 2, 3, 6, 7, 8, 9, 10, 11, 12, 15};
static const int MD_BTN = 0;
#define MD_HAS_INONLY 1

// ---------- Raspberry Pi Pico W / Pico 2 W / Pico (arduino-pico) ----------
#elif defined(ARDUINO_ARCH_RP2040)
#if defined(ARDUINO_RASPBERRY_PI_PICO_2W)
#define MD_FW_ID "pico2w"
#define MD_BOARD "pico2-w"
#define MD_WIFI 1
#elif defined(ARDUINO_RASPBERRY_PI_PICO_W)
#define MD_FW_ID "picow"
#define MD_BOARD "pico-w"
#define MD_WIFI 1
#elif defined(ARDUINO_RASPBERRY_PI_PICO_2)
#define MD_FW_ID "pico2"
#define MD_BOARD "pico2"
#define MD_WIFI 0
#else
#define MD_FW_ID "pico"
#define MD_BOARD "pico"
#define MD_WIFI 0
#endif
static const int MD_DEF[9] = {4, 5, 2, 3, 6, 26, 27, 14, 15};  // board:pico
static const int MD_DIG[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 26, 27, 28};
static const int MD_ADC[] = {26, 27, 28};
static const int MD_RES[] = {23, 24, 25, 29};
static const int MD_BTN = -1;  // BOOTSEL wird extra abgefragt

// ---------- STM32 (STM32duino) ----------
#elif defined(ARDUINO_NUCLEO_F429ZI) || defined(ARDUINO_NUCLEO_F767ZI) || defined(ARDUINO_NUCLEO_WL55JC1)
#if defined(ARDUINO_NUCLEO_F429ZI)
#define MD_FW_ID "stm32-f429zi"
#define MD_BOARD "nucleo-f429zi"
#elif defined(ARDUINO_NUCLEO_F767ZI)
#define MD_FW_ID "stm32-f767zi"
#define MD_BOARD "nucleo-f767zi"
#else
#define MD_FW_ID "stm32-wl55jc"
#define MD_BOARD "nucleo-wl55jc"
#endif
#define MD_WIFI 0
#define MD_ARDUINO_NAMES 1  // Pins heißen wie auf der Arduino-Leiste: D2 … D15, A0 … A5
static const int MD_DEF[9] = {14, 15, 2, 3, 4, A0, A1, 5, 6};  // board:nucleo D14 D15 D2 D3 D4 A0 A1 D5 D6
static const int MD_DIG[] = {2, 3, 4, 5, 6, 7, 8, 9, 10, 12, 13, 14, 15};
static const int MD_ADC[] = {A0, A1, A2, A3, A4, A5};
static const int MD_RES[] = {0, 1, 11};
#ifdef USER_BTN
static const int MD_BTN = USER_BTN;
#else
static const int MD_BTN = -1;
#endif

#elif defined(ARDUINO_BLACKPILL_F411CE) || defined(ARDUINO_BLACKPILL_F401CE)
#if defined(ARDUINO_BLACKPILL_F411CE)
#define MD_FW_ID "stm32-f411"
#else
#define MD_FW_ID "stm32-f401"
#endif
#define MD_BOARD "blackpill"
#define MD_WIFI 0
static const int MD_DEF[9] = {PB7, PB6, PB12, PB13, PB14, PA1, PA4, PB15, PA8};  // board:blackpill
static const int MD_DIG[] = {PA1, PA4, PA5, PA6, PA7, PA8, PA15, PB0, PB1, PB3, PB4, PB5, PB6, PB7, PB8, PB9, PB10, PB12, PB13, PB14, PB15};
static const int MD_ADC[] = {PA1, PA4, PA5, PA6, PA7, PB0, PB1};
static const int MD_RES[] = {PA0, PA2, PA3, PA9, PA10, PA11, PA12, PA13, PA14, PC13, PC14, PC15};
static const int MD_BTN = PA0;

#elif defined(ARDUINO_BLUEPILL_F103C8) || defined(ARDUINO_BLUEPILL_F103CB)
#define MD_FW_ID "stm32-f103"
#define MD_BOARD "bluepill"
#define MD_WIFI 0
static const int MD_DEF[9] = {PB7, PB6, PB12, PB13, PB14, PA0, PA1, PB15, PA8};  // board:bluepill
static const int MD_DIG[] = {PA0, PA1, PA4, PA5, PA6, PA7, PA8, PA15, PB0, PB1, PB3, PB4, PB5, PB6, PB7, PB8, PB9, PB10, PB11, PB12, PB13, PB14, PB15};
static const int MD_ADC[] = {PA0, PA1, PA4, PA5, PA6, PA7, PB0, PB1};
static const int MD_RES[] = {PA2, PA3, PA9, PA10, PA11, PA12, PA13, PA14, PC13, PC14, PC15};
static const int MD_BTN = -1;

#else
#error "Unbekanntes Board – siehe common/boards.h"
#endif

#ifndef MD_HAS_INONLY
static const int MD_INONLY[] = {-1};
#endif
#define MD_COUNT(a) (sizeof(a) / sizeof((a)[0]))
