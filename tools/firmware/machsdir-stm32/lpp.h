// Copyright (c) 2026 Joachim Sicker – machsdir.io · MIT-Lizenz (siehe LICENSE) · Hinweis auf machsdir.io bei Weitergabe bitte erhalten
// Cayenne LPP mit festem Kanalplan (Gegenstück: app/Integrations/Lpp.php, LoRaWAN-Port 10).
// Gemeinsame Datei: tools/firmware/common → mit tools/dev/sync-firmware.sh in die Sketches kopieren.
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

namespace lpp {

static const uint8_t PORT = 10;

struct Buf {
  uint8_t b[51];  // EU868 SF12: höchstens 51 Byte Nutzdaten
  uint8_t n = 0;
  bool put(uint8_t ch, uint8_t type, int32_t v, uint8_t len) {
    if (n + 2 + len > (int)sizeof(b)) return false;
    b[n++] = ch;
    b[n++] = type;
    for (int i = len - 1; i >= 0; i--) b[n++] = (uint8_t)((v >> (8 * i)) & 0xFF);
    return true;
  }
};

static int32_t r(float v, float mul) { return (int32_t)lroundf(v * mul); }

// Aus den JSON-Messwerten der Sensoren (sens::read) die LPP-Nutzdaten bauen.
static void encode(JsonObject s, Buf& out, int supplyMv) {
  int ds = 0;
  for (JsonPair p : s) {
    String k = p.key().c_str();
    JsonObject f = p.value().as<JsonObject>();
    if (k.startsWith("ds18b20:") && ds < 4) out.put(1 + ds++, 0x67, r(f["temperature"] | 0.0f, 10), 2);
    else if (k.startsWith("bme280:") || k.startsWith("bmp280:")) {
      out.put(10, 0x67, r(f["temperature"] | 0.0f, 10), 2);
      if (!f["humidity"].isNull()) out.put(11, 0x68, r(f["humidity"] | 0.0f, 2), 1);
      if (!f["pressure"].isNull()) out.put(12, 0x73, r(f["pressure"] | 0.0f, 10), 2);
    } else if (k.startsWith("bh1750:")) {
      float lx = f["illuminance"] | 0.0f;
      out.put(13, 0x65, (int32_t)(lx > 65535 ? 65535 : lx), 2);
    } else if (k.startsWith("pir:")) out.put(14, 0x66, (f["motion"] | false) ? 1 : 0, 1);
    else if (k.startsWith("contact:")) out.put(15, 0x00, (f["open"] | false) ? 1 : 0, 1);
    else if (k.startsWith("soil:")) out.put(16, 0x02, r(f["moisture"] | 0.0f, 100), 2);
    else if (k.startsWith("ldr:")) out.put(17, 0x02, r(f["light"] | 0.0f, 100), 2);
    else if (k.startsWith("hcsr04:") || k.startsWith("vl53")) out.put(18, 0x65, r(f["distance"] | 0.0f, 10), 2);
    else if (k.startsWith("sht") || k.startsWith("aht20:") || k.startsWith("dht") || k.startsWith("bme680:")) {
      out.put(20, 0x67, r(f["temperature"] | 0.0f, 10), 2);
      if (!f["humidity"].isNull()) out.put(21, 0x68, r(f["humidity"] | 0.0f, 2), 1);
      if (!f["pressure"].isNull()) out.put(12, 0x73, r(f["pressure"] | 0.0f, 10), 2);
      if (!f["gas_resistance"].isNull()) out.put(44, 0x65, r(f["gas_resistance"] | 0.0f, 1), 2);
    } else if (k.startsWith("scd4x:") || k.startsWith("mhz19:")) out.put(22, 0x65, f["co2"] | 0, 2);
    else if (k.startsWith("sgp30:")) {
      out.put(22, 0x65, f["eco2"] | 0, 2);
      out.put(23, 0x65, f["tvoc"] | 0, 2);
    } else if (k.startsWith("sgp40:")) out.put(43, 0x65, f["voc_raw"] | 0, 2);
    else if (k.startsWith("sds011:") || k.startsWith("pms5003:")) {
      out.put(24, 0x65, r(f["pm25"] | 0.0f, 1), 2);
      out.put(25, 0x65, r(f["pm10"] | 0.0f, 1), 2);
    } else if (k.startsWith("ina2")) {
      out.put(26, 0x02, r(f["voltage"] | 0.0f, 100), 2);
      out.put(27, 0x02, r(f["current"] | 0.0f, 100), 2);
      out.put(28, 0x65, r(fabsf(f["power"] | 0.0f), 1), 2);
    } else if (k.startsWith("acs712:")) out.put(27, 0x02, r(f["current"] | 0.0f, 100), 2);
    else if (k.startsWith("pulse:")) {
      if (!f["power"].isNull()) out.put(28, 0x65, f["power"] | 0, 2);
      if (!f["energy"].isNull()) out.put(31, 0x83, r(f["energy"] | 0.0f, 1000), 4);
      if (!f["flow"].isNull()) out.put(30, 0x02, r(f["flow"] | 0.0f, 100), 2);
      if (!f["volume"].isNull()) out.put(32, 0x83, r(f["volume"] | 0.0f, 1000), 4);
      if (!f["rain"].isNull()) out.put(33, 0x83, r(f["rain"] | 0.0f, 1000), 4);
      if (!f["per_min"].isNull()) out.put(34, 0x02, r(f["per_min"] | 0.0f, 100), 2);
    } else if (k.startsWith("leak:")) out.put(39, 0x00, (f["water"] | false) ? 1 : 0, 1);
    else if (k.startsWith("tsl2591:")) {
      float lx = f["illuminance"] | 0.0f;
      out.put(13, 0x65, (int32_t)(lx > 65535 ? 65535 : lx), 2);
    } else if (k.startsWith("mq:")) out.put(42, 0x02, r(f["gas"] | 0.0f, 100), 2);
    else if (k.startsWith("hx711:") && !f["weight"].isNull()) out.put(29, 0x02, r(f["weight"] | 0.0f, 100), 2);
    else if (k.startsWith("mpu6050:")) {
      out.put(35, 0x02, r(f["pitch"] | 0.0f, 100), 2);
      out.put(36, 0x02, r(f["roll"] | 0.0f, 100), 2);
      out.put(37, 0x02, r(f["vibration"] | 0.0f, 100), 2);
    } else if (k.startsWith("max6675:") || k.startsWith("max31865:")) out.put(38, 0x67, r(f["temperature"] | 0.0f, 10), 2);
  }
  if (supplyMv > 0) out.put(19, 0x02, supplyMv / 10, 2);
}

}  // namespace lpp
