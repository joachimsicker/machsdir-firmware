// Copyright (c) 2026 Joachim Sicker – machsdir.io · MIT-Lizenz (siehe LICENSE) · Hinweis auf machsdir.io bei Weitergabe bitte erhalten
// Board-Infos: Chip, Takt, Speicher und welche Schnittstellen (WLAN, Bluetooth, USB, LAN, LoRa …) es gibt.
// Die Firmware zeigt sie in der Weboberfläche und meldet sie beim ersten Bericht und danach alle 6 Stunden an machsdir.io.
//   "hw": {"arch":"esp32","chip":"ESP32-S3","rev":"0.2","cores":2,"mhz":240,"flash_kb":8192,"psram_kb":0,"ram_kb":320,
//          "free_kb":120,"min_kb":80,"sdk":"v5.4.2","reset":"power","usb":"otg","if":["wifi","ble","usb"],"on":["wifi","ble"]}
// "if" = vorhanden (Chip/Board), "on" = von der Firmware genutzt. Die MAC-Adresse nur lokal (Weboberfläche), nie an machsdir.io.
// Nur Werte, die ohne Zusatzbibliothek gelesen werden können – Unbekanntes fehlt einfach.
// Gemeinsame Datei: tools/firmware/common → tools/dev/sync-firmware.sh kopiert sie in die Sketches.
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

#if defined(ARDUINO_ARCH_ESP32)
#include "soc/soc_caps.h"
#include <esp_system.h>
#include <esp_idf_version.h>
#if __has_include(<esp_mac.h>)
#include <esp_mac.h>
#endif
#endif

namespace hw {

// Eintrag nur einmal in die Liste
static void add(JsonArray a, const char* v) {
  for (JsonVariant x : a)
    if (strcmp(x | "", v) == 0) return;
  a.add(v);
}

#if defined(ARDUINO_ARCH_ESP32)
static const char* resetReason() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "power";
    case ESP_RST_EXT: return "pin";
    case ESP_RST_SW: return "software";
    case ESP_RST_PANIC: return "crash";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT: return "watchdog";
    case ESP_RST_DEEPSLEEP: return "deepsleep";
    case ESP_RST_BROWNOUT: return "brownout";
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 2, 0)
    case ESP_RST_USB: return "usb";  // Neustart über USB, z. B. nach dem Flashen
#endif
    default: return "other";
  }
}
#endif

/**
 * Board-Infos in o schreiben. local = true: auch die MAC-Adresse (nur für die eigene Weboberfläche).
 * Gibt die Liste "on" zurück – der Sketch trägt ein, was er nutzt (hw::add(on, "wifi") …).
 */
static JsonArray fill(JsonObject o, bool local = false) {
  JsonArray has = o["if"].to<JsonArray>();
#if defined(ARDUINO_ARCH_ESP32)
  o["arch"] = "esp32";
  o["chip"] = ESP.getChipModel();
  {
    uint16_t r = ESP.getChipRevision();  // Hauptversion * 100 + Unterversion
    char b[12];
    snprintf(b, sizeof b, "%u.%u", (unsigned)(r / 100), (unsigned)(r % 100));
    o["rev"] = b;
  }
  o["cores"] = ESP.getChipCores();
  o["mhz"] = ESP.getCpuFreqMHz();
  o["flash_kb"] = (uint32_t)(ESP.getFlashChipSize() / 1024);
  o["psram_kb"] = (uint32_t)(ESP.getPsramSize() / 1024);
  o["ram_kb"] = (uint32_t)(ESP.getHeapSize() / 1024);
  o["free_kb"] = (uint32_t)(ESP.getFreeHeap() / 1024);     // jetzt frei
  o["min_kb"] = (uint32_t)(ESP.getMinFreeHeap() / 1024);   // Tiefstwert seit dem Start (unter ~20 KB wird es kritisch)
  o["max_kb"] = (uint32_t)(ESP.getMaxAllocHeap() / 1024);  // größter Block am Stück (HTTPS braucht ~40 KB)
  o["sdk"] = ESP.getSdkVersion();
  o["reset"] = resetReason();
#if defined(SOC_WIFI_SUPPORTED) && SOC_WIFI_SUPPORTED
  add(has, "wifi");
#if defined(SOC_WIFI_HE_SUPPORT) && SOC_WIFI_HE_SUPPORT
  add(has, "wifi6");
#endif
#if defined(SOC_WIFI_SUPPORT_5G) && SOC_WIFI_SUPPORT_5G
  add(has, "5ghz");
#endif
#endif
#if defined(SOC_BLE_SUPPORTED) && SOC_BLE_SUPPORTED
  add(has, "ble");
#endif
#if defined(SOC_BT_CLASSIC_SUPPORTED) && SOC_BT_CLASSIC_SUPPORTED
  add(has, "bt");
#endif
#if defined(SOC_IEEE802154_SUPPORTED) && SOC_IEEE802154_SUPPORTED
  add(has, "thread");  // IEEE 802.15.4: Thread, Zigbee, Matter
#endif
#if defined(SOC_USB_OTG_SUPPORTED) && SOC_USB_OTG_SUPPORTED
  o["usb"] = "otg";    // echtes USB (Gerät/Host)
#elif defined(SOC_USB_SERIAL_JTAG_SUPPORTED) && SOC_USB_SERIAL_JTAG_SUPPORTED
  o["usb"] = "jtag";   // USB direkt am Chip, nur seriell + Fehlersuche
#else
  o["usb"] = "uart";   // USB über einen Wandler-Chip auf dem Board
#endif
  add(has, "usb");
  if (local) {
    uint8_t m[8] = {0};   // C6/C5: 8 Byte (EUI-64) – mit 6 Byte lief der Puffer über
    esp_efuse_mac_get_default(m);
#if CONFIG_SOC_IEEE802154_SUPPORTED
    if (m[3] == 0xFF && m[4] == 0xFE) { m[3] = m[5]; m[4] = m[6]; m[5] = m[7]; }
#endif
    char b[18];
    snprintf(b, sizeof b, "%02X:%02X:%02X:%02X:%02X:%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
    o["mac"] = b;
  }

#elif defined(ARDUINO_ARCH_ESP8266)
  o["arch"] = "esp8266";
  o["chip"] = "ESP8266";
  o["cores"] = 1;
  o["mhz"] = ESP.getCpuFreqMHz();
  o["flash_kb"] = (uint32_t)(ESP.getFlashChipRealSize() / 1024);
  o["ram_kb"] = 80;
  o["sdk"] = ESP.getCoreVersion();
  add(has, "wifi");
  o["usb"] = "uart";
  add(has, "usb");

#elif defined(ARDUINO_ARCH_RP2040)
  o["arch"] = "rp2040";
#if defined(PICO_RP2350)
  o["chip"] = "RP2350";
#else
  o["chip"] = "RP2040";
#endif
  o["cores"] = 2;
  o["mhz"] = (uint32_t)(rp2040.f_cpu() / 1000000UL);
#ifdef PICO_FLASH_SIZE_BYTES
  o["flash_kb"] = (uint32_t)(PICO_FLASH_SIZE_BYTES / 1024);
#endif
  o["ram_kb"] = (uint32_t)(rp2040.getTotalHeap() / 1024);
  o["free_kb"] = (uint32_t)(rp2040.getFreeHeap() / 1024);
#if defined(ARDUINO_RASPBERRY_PI_PICO_W) || defined(ARDUINO_RASPBERRY_PI_PICO_2W)
  add(has, "wifi");  // Funkchip CYW43439
  add(has, "ble");
#endif
  o["usb"] = "native";
  add(has, "usb");

#elif defined(ARDUINO_ARCH_NRF52)
  o["arch"] = "nrf52";
#if defined(NRF52840_XXAA)
  o["chip"] = "nRF52840";
  o["flash_kb"] = 1024;
  o["ram_kb"] = 256;
  add(has, "thread");
  o["usb"] = "native";
#else
  o["chip"] = "nRF52832";
  o["flash_kb"] = 512;
  o["ram_kb"] = 64;
  o["usb"] = "uart";
#endif
  o["cores"] = 1;
  o["mhz"] = 64;
  add(has, "ble");
  add(has, "usb");

#elif defined(ARDUINO_ARCH_RENESAS)
  o["arch"] = "renesas";
  o["chip"] = "RA4M1";
  o["cores"] = 1;
  o["mhz"] = 48;
  o["flash_kb"] = 256;
  o["ram_kb"] = 32;
#if defined(ARDUINO_UNOWIFIR4)
  add(has, "wifi");  // Funkmodul ESP32-S3
  add(has, "ble");
#endif
  o["usb"] = "native";
  add(has, "usb");

#elif defined(ARDUINO_ARCH_STM32)
  o["arch"] = "stm32";
#if defined(STM32F1xx)
  o["chip"] = "STM32F1";
#elif defined(STM32F4xx)
  o["chip"] = "STM32F4";
#elif defined(STM32F7xx)
  o["chip"] = "STM32F7";
#elif defined(STM32WLxx)
  o["chip"] = "STM32WL";
  add(has, "lora");  // Funkteil im Chip
#else
  o["chip"] = "STM32";
#endif
  o["cores"] = 1;
  o["mhz"] = (uint32_t)(SystemCoreClock / 1000000UL);
#if defined(ETH)
  add(has, "eth");   // Ethernet-MAC im Chip (Nucleo: Buchse auf dem Board)
#endif
#if defined(USB_OTG_FS) || defined(USB)
  o["usb"] = "native";
#else
  o["usb"] = "uart";
#endif
  add(has, "usb");
#else
  o["arch"] = "other";
#endif
  return o["on"].to<JsonArray>();
}

}  // namespace hw
