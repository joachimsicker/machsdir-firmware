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
    else if (k.startsWith("hcsr04:")) out.put(18, 0x65, r(f["distance"] | 0.0f, 10), 2);
  }
  if (supplyMv > 0) out.put(19, 0x02, supplyMv / 10, 2);
}

}  // namespace lpp
