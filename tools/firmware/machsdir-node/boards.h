// Copyright (c) 2026 Joachim Sicker – machsdir.io · MIT-Lizenz (siehe LICENSE) · Hinweis auf machsdir.io bei Weitergabe bitte erhalten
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

// ---------- LILYGO T-SIM7080G-S3 (ESP32-S3 + SIM7080G: LTE-M / NB-IoT) – Sketch machsdir-stm32, Mobilfunk ----------
// Modem: RX 4, TX 5, PWRKEY 41; PMU AXP2101 an I²C 15/7 (versorgt das Modem). Ohne Kamera sind deren Pins frei.
#elif defined(MD_TSIM)
#define MD_FW_ID "tsim7080"
#define MD_BOARD "lilygo-t-sim7080g-s3"
#define MD_WIFI 0
static const int MD_DEF[9] = {13, 21, 14, 47, 48, 1, 2, 16, 17};  // board:tsim
static const int MD_DIG[] = {1, 2, 8, 9, 10, 11, 12, 13, 14, 16, 17, 18, 21, 45, 46, 47, 48};
static const int MD_ADC[] = {1, 2, 8, 9, 10};
static const int MD_RES[] = {3, 4, 5, 6, 7, 15, 19, 20, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44};
static const int MD_BTN = 0;

// ---------- Arduino Nano ESP32 (ESP32-S3, u-blox NORA-W106) ----------
// Gebaut wie das S3-Board (Pin-Nummern = GPIO), mit -DMD_NANO_ESP32. Leiste: D2 = GPIO 5, A4/A5 = GPIO 11/12 …
#elif defined(MD_NANO_ESP32) || defined(ARDUINO_NANO_ESP32)
#define MD_FW_ID "nano-esp32"
#define MD_BOARD "arduino-nano-esp32"
#define MD_TITLE "Arduino Nano ESP32"
#define MD_WIFI 1
static const int MD_DEF[9] = {11, 12, 5, 6, 7, 1, 2, 8, 9};  // board:nano  A4 A5 D2 D3 D4 A0 A1 D5 D6
static const int MD_DIG[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 17, 18, 21, 38, 47, 48};
static const int MD_ADC[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14};
static const int MD_RES[] = {0, 19, 20, 43, 44, 45, 46};
static const int MD_BTN = -1;  // B1 (GPIO 0) ist zugleich die grüne LED – Werkseinstellungen über USB oder Weboberfläche

// ---------- Seeed XIAO ESP32-S3 (1.18.39) – gebaut wie S3 mit -DMD_XIAO_S3 ----------
// Quelle: wiki.seeedstudio.com/xiao_esp32s3_getting_started. 7 + 7 Stifte, USB oben (wie XIAO C6).
// D0–D10 = GPIO 1, 2, 3, 4, 5 (SDA), 6 (SCL), 43 (TX), 44 (RX), 7, 8, 9. LED GPIO 21 (LOW = an), BOOT GPIO 0.
// Kein Akku-Messpunkt auf der Platine (Wiki). GPIO 3 ist ein Strapping-Pin (JTAG-Quelle) – als Eingang unkritisch.
#elif defined(MD_XIAO_S3)
#define MD_FW_ID "xiao-s3"
#define MD_BOARD "xiao-esp32-s3"
#define MD_TITLE "Seeed XIAO ESP32-S3"
#define MD_WIFI 1
static const int MD_DEF[9] = {5, 6, 4, 1, 2, 3, 7, 8, 9};  // board:xiaos3  D4 D5 D3 D0 D1 D2 D8 D9 D10
static const int MD_DIG[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 43, 44};
static const int MD_ADC[] = {1, 2, 3, 4, 5, 6, 7, 8, 9};
static const int MD_RES[] = {0, 19, 20, 21, 45, 46};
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

// ---------- ESP32-H2 (DevKitM-1) – kein WLAN: Sketch machsdir-ble, meldet als BTHome-Bluetooth-Sensor ----------
#elif defined(CONFIG_IDF_TARGET_ESP32H2)
#define MD_FW_ID "h2"
#define MD_BOARD "esp32-h2"
#define MD_WIFI 0
static const int MD_DEF[9] = {12, 22, 10, 11, 25, 4, 5, 0, 1};  // board:h2
static const int MD_DIG[] = {0, 1, 2, 3, 4, 5, 10, 11, 12, 13, 14, 22, 25};
static const int MD_ADC[] = {1, 2, 3, 4, 5};
static const int MD_RES[] = {8, 9, 23, 24, 26, 27};
static const int MD_BTN = 9;

// ---------- Seeed XIAO ESP32-C3 (1.18.39) – gebaut wie C3 mit -DMD_XIAO_C3 ----------
// Quelle: wiki.seeedstudio.com/XIAO_ESP32C3_Getting_Started. D0–D10 = GPIO 2, 3, 4, 5, 6 (SDA), 7 (SCL), 21 (TX), 20 (RX), 8, 9, 10.
// Analog nur D0–D3 (D3 = ADC2, unzuverlässig) – Bodenfeuchte und Fotowiderstand teilen sich D2. Wecken aus dem Tiefschlaf
// nur GPIO 0–5: PIR auf D1, Kontakt auf D3. GPIO 2, 8, 9 sind Strapping-Pins, GPIO 9 = BOOT. Kein Akku-Messpunkt (Wiki).
#elif defined(MD_XIAO_C3)
#define MD_FW_ID "xiao-c3"
#define MD_BOARD "xiao-esp32-c3"
#define MD_TITLE "Seeed XIAO ESP32-C3"
#define MD_WIFI 1
static const int MD_DEF[9] = {6, 7, 10, 3, 5, 4, 4, 21, 20};  // board:xiaoc3  D4 D5 D10 D1 D3 D2 D2 D6 D7
static const int MD_DIG[] = {2, 3, 4, 5, 6, 7, 10, 20, 21};
static const int MD_ADC[] = {2, 3, 4};
static const int MD_RES[] = {8, 9, 18, 19};
static const int MD_BTN = 9;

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

// ---------- Arduino Nesso N1 (ESP32-C6, Grove, Qwiic, HAT-Leiste) ----------
// Gebaut wie das C6-Board mit -DMD_NESSO. Frei nutzbar: Qwiic (I²C, GPIO 10/8), Grove (GPIO 5/4), HAT D1–D3 (GPIO 7/2/6).
// Display und LoRa-Chip hängen an einem I/O-Expander und bleiben aus. Grove-5V schaltet md_board_init() ein.
#elif defined(MD_NESSO) || defined(ARDUINO_NESSO_N1)
#ifndef MD_NESSO
#define MD_NESSO 1
#endif
#define MD_FW_ID "nesso"
#define MD_BOARD "arduino-nesso-n1"
#define MD_TITLE "Arduino Nesso N1"
#define MD_WIFI 1
static const int MD_DEF[9] = {10, 8, 5, 4, 7, 2, 6, 5, 4};  // board:nesso  Ultraschall teilt sich Grove mit 1-Wire/PIR
static const int MD_DIG[] = {2, 4, 5, 6, 7};
static const int MD_ADC[] = {2, 4, 5, 6};
static const int MD_RES[] = {3, 8, 9, 10, 11, 12, 13, 15, 16, 17, 19, 20, 21, 22, 23};
static const int MD_BTN = -1;  // Tasten hängen am I/O-Expander

// ---------- Seeed XIAO ESP32-C6 (1.18.38) – gebaut wie C6 mit -DMD_XIAO_C6 ----------
// Quelle: wiki.seeedstudio.com/xiao_esp32c6_getting_started (Pinout-Bild, Pin-Map). 7 + 7 Stifte, USB oben.
// Links D0–D6 = GPIO 0, 1, 2, 21, 22 (SDA), 23 (SCL), 16 (TX); rechts 5V, GND, 3V3, D10–D7 = GPIO 18, 20, 19, 17 (RX).
// Funkschalter: GPIO 3 LOW = Schalter an, GPIO 14 LOW = eingebaute Antenne (HIGH = externe). LED GPIO 15, BOOT GPIO 9.
// Nur GPIO 0–2 können messen (ADC) – Fotowiderstand und Bodenfeuchte teilen sich GPIO 2. PIR und Kontakt auf GPIO 0/1 wecken aus dem Tiefschlaf.
#elif defined(MD_XIAO_C6)
#define MD_FW_ID "xiao-c6"
#define MD_BOARD "xiao-esp32-c6"
#define MD_TITLE "Seeed XIAO ESP32-C6"
#define MD_WIFI 1
static const int MD_DEF[9] = {22, 23, 21, 0, 1, 2, 2, 16, 17};  // board:xiaoc6
static const int MD_DIG[] = {0, 1, 2, 16, 17, 18, 19, 20, 21, 22, 23};
static const int MD_ADC[] = {0, 1, 2};
static const int MD_RES[] = {3, 4, 5, 6, 7, 8, 9, 12, 13, 14, 15};
static const int MD_BTN = 9;

// ---------- DFRobot FireBeetle 2 ESP32-C6 (1.18.38) – gebaut wie C6 mit -DMD_FB_C6 ----------
// Quelle: wiki.dfrobot.com/SKU_DFR1075_FireBeetle_2_Board_ESP32_C6 (Pinout-Bild). Links 18, rechts 14 Stifte, USB oben.
// I²C wie die GDI-Buchse auf GPIO 19/20. Akku über Spannungsteiler 1:2 an GPIO 0. LED GPIO 15, BOOT GPIO 9.
// PIR und Kontakt auf GPIO 1/7 wecken aus dem Tiefschlaf (LP-GPIO 0–7).
#elif defined(MD_FB_C6)
#define MD_FW_ID "fb-c6"
#define MD_BOARD "firebeetle2-esp32-c6"
#define MD_TITLE "FireBeetle 2 ESP32-C6"
#define MD_WIFI 1
#define MD_BAT_ADC 0   // Akkuspannung über Teiler 1:2 (DFRobot-Wiki: analogReadMilliVolts(0) * 2)
#define MD_BAT_MUL 2
static const int MD_DEF[9] = {19, 20, 18, 1, 7, 2, 3, 23, 21};  // board:fbc6
static const int MD_DIG[] = {1, 2, 3, 6, 7, 14, 16, 17, 18, 19, 20, 21, 22, 23};
static const int MD_ADC[] = {1, 2, 3, 6};
static const int MD_RES[] = {0, 4, 5, 8, 9, 12, 13, 15};
static const int MD_BTN = 9;

// ---------- ESP32-C5 (DevKitC-1: 2,4 + 5 GHz WLAN, Wi-Fi 6) – braucht Arduino-Core ab 3.3 ----------
// ---------- Seeed XIAO ESP32-C5 (1.18.39) – gebaut wie C5 mit -DMD_XIAO_C5 ----------
// Quelle: wiki.seeedstudio.com/xiao_esp32c5_getting_started. D0–D10 = GPIO 1, 0, 25, 7, 23 (SDA), 24 (SCL), 11 (TX), 12 (RX), 8, 9, 10.
// Analog am Stift nur D0 (GPIO 1) – Kontakt, Bodenfeuchte und Fotowiderstand teilen ihn. Akku: GPIO 6 über Teiler 1:2,
// Messung mit GPIO 26 = HIGH einschalten. BOOT GPIO 28, LED GPIO 27. GPIO 2–5 (JTAG) frei lassen.
#elif defined(MD_XIAO_C5)
#define MD_FW_ID "xiao-c5"
#define MD_BOARD "xiao-esp32-c5"
#define MD_TITLE "Seeed XIAO ESP32-C5"
#define MD_WIFI 1
#define MD_BAT_ADC 6
#define MD_BAT_MUL 2
#define MD_BAT_EN 26
static const int MD_DEF[9] = {23, 24, 7, 0, 1, 1, 1, 25, 11};  // board:xiaoc5  D4 D5 D3 D1 D0 D0 D0 D2 D6
static const int MD_DIG[] = {0, 1, 7, 8, 9, 10, 11, 12, 23, 24, 25};
static const int MD_ADC[] = {1};
static const int MD_RES[] = {2, 3, 4, 5, 6, 26, 27, 28};
static const int MD_BTN = 28;

#elif defined(CONFIG_IDF_TARGET_ESP32C5)
#define MD_FW_ID "c5"
#define MD_BOARD "esp32-c5"
#define MD_WIFI 1
static const int MD_DEF[9] = {9, 10, 23, 24, 8, 5, 6, 0, 1};  // board:c5
static const int MD_DIG[] = {0, 1, 2, 3, 4, 5, 6, 8, 9, 10, 23, 24};
static const int MD_ADC[] = {1, 2, 3, 4, 5, 6};
static const int MD_RES[] = {7, 11, 12, 13, 14, 15, 25, 26, 27, 28};
static const int MD_BTN = 28;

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

// ---------- WT32-ETH01 (ESP32 + LAN8720, Takt vom 50-MHz-Oszillator) ----------
// Gebaut wie ESP32 mit -DMD_WT32. Ethernet: PHY-Adresse 1, MDC 23, MDIO 18, Oszillator-Freigabe GPIO 16, Takt-Eingang GPIO 0.
#elif defined(MD_WT32)
#define MD_FW_ID "wt32"
#define MD_BOARD "wt32-eth01"
#define MD_TITLE "WT32-ETH01"
#define MD_WIFI 1
#define MD_ETH 1
#define MD_ETH_ADDR 1
#define MD_ETH_POWER 16
#define MD_ETH_CLK ETH_CLOCK_GPIO0_IN
static const int MD_DEF[9] = {33, 32, 4, 35, 2, 36, 39, 14, 15};  // board:wt32
static const int MD_DIG[] = {2, 4, 5, 14, 15, 17, 32, 33};
static const int MD_ADC[] = {32, 33, 35, 36, 39};
static const int MD_INONLY[] = {35, 36, 39};
static const int MD_RES[] = {0, 1, 3, 6, 7, 8, 9, 10, 11, 12, 16, 18, 19, 21, 22, 23, 25, 26, 27};
static const int MD_BTN = -1;  // GPIO 0 ist der Ethernet-Takt – keine Taste abfragen
#define MD_HAS_INONLY 1

// ---------- Olimex ESP32-POE-ISO (ESP32-WROOM, LAN8720, Strom über das Netzwerkkabel) ----------
// Gebaut wie ESP32 mit -DMD_POE. Ethernet: MDC 23, MDIO 18, PHY-Strom 12, Takt GPIO 17 (WROVER-Variante: GPIO 0).
#elif defined(MD_POE)
#define MD_FW_ID "poe"
#define MD_BOARD "olimex-esp32-poe-iso"
#define MD_TITLE "Olimex ESP32-POE-ISO"
#define MD_WIFI 1
#define MD_ETH 1
#define MD_ETH_ADDR 0
#define MD_ETH_POWER 12
#if defined(MD_ETH_CLK0)
#define MD_ETH_CLK ETH_CLOCK_GPIO0_OUT  // WROVER-Variante
#else
#define MD_ETH_CLK ETH_CLOCK_GPIO17_OUT
#endif
static const int MD_DEF[9] = {13, 16, 4, 33, 32, 36, 35, 5, 14};  // board:poe
static const int MD_DIG[] = {2, 4, 5, 13, 14, 15, 16, 32, 33};
static const int MD_ADC[] = {32, 33, 35, 36, 39};
static const int MD_INONLY[] = {34, 35, 36, 39};
static const int MD_RES[] = {0, 1, 3, 6, 7, 8, 9, 10, 11, 12, 17, 18, 19, 21, 22, 23, 25, 26, 27};
static const int MD_BTN = 34;  // Taste BUT1 (10 kΩ Pull-up)
#define MD_HAS_INONLY 1

// ---------- ESP32 (DevKitC, DevKit V1) ----------
// ---------- DFRobot FireBeetle 2 ESP32-E (1.18.39) – gebaut wie ESP32 mit -DMD_FB_E ----------
// Quelle: wiki.dfrobot.com/dfr0654 (Pinout-Bild, Pin-Tabelle). Modul ESP32-WROOM-32E, USB-C (CH340), Akkubuchse PH2.0.
// Leiste links (18): RST 3V3 NC GND EN 18 23 19 22 21 2 13 14 0 26 25 1 3; rechts ab Höhe Stift 5 (14): VCC 3V3 GND 22 21 15 35 34 39 36 12 4 16 17.
// Taste GPIO 27, LED GPIO 2, RGB-LED GPIO 5. PIR/Kontakt auf GPIO 25/26 wecken aus dem Tiefschlaf. Kein Akku-Messpunkt laut Wiki.
#elif defined(MD_FB_E)
#define MD_FW_ID "fb-e"
#define MD_BOARD "firebeetle2-esp32-e"
#define MD_TITLE "FireBeetle 2 ESP32-E"
#define MD_WIFI 1
static const int MD_DEF[9] = {21, 22, 4, 25, 26, 34, 35, 13, 14};  // board:fbe
static const int MD_DIG[] = {4, 13, 14, 15, 16, 17, 18, 19, 21, 22, 23, 25, 26};  // ohne 34–39 (nur Eingang) und 12 (Strapping: Flash-Spannung)
static const int MD_ADC[] = {34, 35, 36, 39};  // nur ADC1 an der Leiste (ADC2 geht nicht mit WLAN)
static const int MD_RES[] = {0, 1, 2, 3, 5, 6, 7, 8, 9, 10, 11, 12, 27};
static const int MD_BTN = 27;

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

// ---------- Arduino UNO R4 WiFi / Minima (Renesas RA4M1, ArduinoCore-renesas) ----------
// Sketch machsdir-stm32 (gleiche Module, eigene Verbindung): R4 WiFi über WiFiS3, Minima nur USB. 5-V-Logik!
#elif defined(ARDUINO_ARCH_RENESAS) || defined(ARDUINO_UNOWIFIR4) || defined(ARDUINO_MINIMA)
#if defined(MD_R4_MINIMA) || defined(ARDUINO_MINIMA)
#define MD_FW_ID "uno-r4minima"
#define MD_BOARD "arduino-uno-r4-minima"
#else
#define MD_FW_ID "uno-r4wifi"
#define MD_BOARD "arduino-uno-r4-wifi"
#endif
#define MD_WIFI 0
#define MD_ARDUINO_NAMES 1
static const int MD_DEF[9] = {A4, A5, 2, 3, 4, A0, A1, 5, 6};  // board:unor4  A4 A5 D2 D3 D4 A0 A1 D5 D6
static const int MD_DIG[] = {2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13};
static const int MD_ADC[] = {A0, A1, A2, A3, A4, A5};
static const int MD_RES[] = {0, 1};
static const int MD_BTN = -1;

// ---------- Seeed XIAO nRF52840 (Bluetooth, Akku) – Sketch machsdir-ble ----------
#elif defined(ARDUINO_ARCH_NRF52) || defined(ARDUINO_NRF52_ADAFRUIT)
#define MD_FW_ID "xiao-nrf52840"
#define MD_BOARD "xiao-nrf52840"
#define MD_WIFI 0
#define MD_ARDUINO_NAMES 1
static const int MD_DEF[9] = {4, 5, 1, 6, 7, 2, 3, 8, 9};  // board:xiao  D4 D5 D1 D6 D7 D2 D3 D8 D9
static const int MD_DIG[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
static const int MD_ADC[] = {0, 1, 2, 3, 4, 5};
static const int MD_RES[] = {-1};
static const int MD_BTN = -1;

// ---------- ESP8266 (Wemos D1 mini, NodeMCU) – Sketch machsdir-stm32 (WLAN, Einrichtung über USB) ----------
#elif defined(ARDUINO_ARCH_ESP8266)
#define MD_FW_ID "esp8266"
#define MD_BOARD "esp8266"
#define MD_WIFI 0
static const int MD_DEF[9] = {4, 5, 2, 14, 12, 17, 17, 13, 16};  // board:esp8266  D2 D1 D4 D5 D6 A0 A0 D7 D0
static const int MD_DIG[] = {0, 2, 4, 5, 12, 13, 14, 15, 16};
static const int MD_ADC[] = {17};
static const int MD_RES[] = {1, 3, 6, 7, 8, 9, 10, 11};
static const int MD_BTN = 0;  // NodeMCU: FLASH-Taste

#else
#error "Unbekanntes Board – siehe common/boards.h"
#endif

#ifndef MD_HAS_INONLY
static const int MD_INONLY[] = {-1};
#endif
#define MD_COUNT(a) (sizeof(a) / sizeof((a)[0]))

#ifndef MD_TITLE
#define MD_TITLE ""
#endif
#ifndef MD_ETH
#define MD_ETH 0
#endif

// Board-eigene Vorbereitung beim Start (vor den Sensoren)
#if defined(MD_NESSO)
#include <Wire.h>
// Nesso N1: I/O-Expander PI4IOE5V6408 (E1, I²C 0x44 auf GPIO 10/8). P2 schaltet die 5 V der Grove-Buchse.
// Register: 0x03 Richtung (1 = Ausgang), 0x05 Ausgang, 0x07 hochohmig (1 = aus). Nur Bit 2 wird verändert.
static uint8_t md_x_rd(uint8_t reg) {
  Wire.beginTransmission(0x44);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return 0;
  Wire.requestFrom((uint8_t)0x44, (uint8_t)1);
  return Wire.available() ? (uint8_t)Wire.read() : 0;
}
static void md_x_wr(uint8_t reg, uint8_t v) {
  Wire.beginTransmission(0x44);
  Wire.write(reg);
  Wire.write(v);
  Wire.endTransmission();
}
static void md_board_init() {
  Wire.begin(10, 8, 100000);
  md_x_wr(0x05, md_x_rd(0x05) | 0x04);         // Ausgang P2 = an
  md_x_wr(0x03, md_x_rd(0x03) | 0x04);         // P2 als Ausgang
  md_x_wr(0x07, md_x_rd(0x07) & (uint8_t)~0x04);  // P2 nicht hochohmig
}
#elif defined(MD_XIAO_C6)
// XIAO ESP32-C6: Funkschalter einschalten und die eingebaute Antenne wählen (sonst kein bzw. schwaches WLAN)
static void md_board_init() {
  pinMode(3, OUTPUT);
  digitalWrite(3, LOW);   // Funkschalter an
  pinMode(14, OUTPUT);
  digitalWrite(14, LOW);  // eingebaute Keramikantenne (HIGH = externe Antenne am U.FL-Anschluss)
}
#else
static inline void md_board_init() {}
#endif
