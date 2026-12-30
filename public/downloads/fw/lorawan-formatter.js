// machsdir-Firmware über LoRaWAN – Payload-Formatter für The Things Stack (TTN) und ChirpStack v4
// Copyright (c) 2026 Joachim Sicker – machsdir.io · MIT-Lizenz
//
// Einfügen: TTN → Anwendung → Payload formatters → Uplink (und Downlink) → „Custom Javascript formatter“
//           ChirpStack → Device profile → Codec → „JavaScript functions“
// Für machsdir selbst ist der Formatter nicht nötig – machsdir entschlüsselt Port 11/12 selbst.
// Er ist für alle, die die Werte auch in TTN/ChirpStack, Node-RED, Home Assistant o. Ä. lesbar haben möchten.
//
// Ports: 11 Messwerte · 12 Gerätestatus · 13 Befehle an das Gerät
//
// Beispiel – Uplink (Port 11), Bytes als Hex:
//   01 01 90 02 2b 10 52 0e 23 0f ac 02 90 03 01 22 08 59 02 21 01 e5 03 32 01 8b cd
// ergibt:
//   {
//     "battery": 82, "voltage": 4.012,
//     "temperature": 21.37, "humidity": 48.5, "pressure": 1013.25,
//     "sensors": { "bme280:#90": { "temperature": 21.37, "humidity": 48.5, "pressure": 1013.25 } }
//   }
//   Flache Felder (temperature …) für einfache Auswertung; „sensors“ gegliedert wie im Gerät
//   (#90 = Prüfsumme des Sensorteils hinter „:“, z. B. „bme280:0“).
//
// Beispiel – Downlink (Port 13), JSON in TTN „Schedule downlink“ bzw. ChirpStack „Enqueue“:
//   { "interval": 900 }                       Messintervall 15 Min.
//   { "act": [ { "key": "relais1", "value": 1 } ] }  Ausgang „relais1“ einschalten (Schlüssel wie im Gerät)
//   { "act": [ { "index": 0, "value": 1 } ] }        ersten Ausgang einschalten
//   { "status": true } · { "send": true } · { "restart": true }

var MDP_TYPES = ["sys", "bme280", "bmp280", "bme680", "scd4x", "sgp30", "sgp40", "sds011", "pms5003", "ina219", "ina226",
  "acs712", "pulse", "gps", "soil", "mq", "mpu6050", "hx711", "max31865", "max6675", "mhz19", "ds18b20",
  "dht22", "dht11", "aht20", "sht3x", "sht4x", "bh1750", "tsl2561", "apds9960", "apds9930", "veml7700",
  "tsl2591", "vl53l0x", "vl53l1x", "hcsr04", "pir", "contact", "leak", "ldr"];
var MDP_FIELDS = ["temperature", "humidity", "pressure", "illuminance", "co2", "eco2", "tvoc", "voc_raw", "gas",
  "gas_resistance", "pm1", "pm25", "pm10", "voltage", "current", "power", "energy", "pulses",
  "per_min", "flow", "volume", "rain", "rain_rate", "lat", "lon", "alt", "speed", "sats", "hdop",
  "moisture", "raw", "raw_mv", "pitch", "roll", "vibration", "weight", "resistance", "distance",
  "motion", "open", "water", "light", "battery"];

function mdpName(b, i, tab) {
  var id = b[i++];
  if (id === 0xff) {
    var l = b[i++], s = "";
    for (var k = 0; k < l; k++) s += String.fromCharCode(b[i + k]);
    return [s, i + l];
  }
  return [tab[id - 1] || ("x" + id), i];
}

function mdpValue(b, i) {
  var tag = b[i++], kind = tag >> 4, dec = tag & 15;
  if (kind === 5) return [dec === 1, i];
  if (kind === 6) {
    var dv = new DataView(new ArrayBuffer(4));
    for (var k = 0; k < 4; k++) dv.setUint8(k, b[i + k]);
    return [Math.round(dv.getFloat32(0) * 10000) / 10000, i + 4];
  }
  if (kind < 1 || kind > 4) throw new Error("bad value");
  var v = 0;
  for (var j = 0; j < kind; j++) v = v * 256 + b[i + j];
  var max = Math.pow(2, 8 * kind);
  if (v >= max / 2) v -= max;
  return [dec ? Number((v / Math.pow(10, dec)).toFixed(dec)) : v, i + kind];
}

function mdpData(b) {
  var out = { sensors: {} }, flat = {}, i = 1;
  if (b[0] !== 1) return { errors: ["unknown version"] };
  while (i < b.length) {
    var t = mdpName(b, i, MDP_TYPES); i = t[1];
    var inst = ("0" + b[i++].toString(16)).slice(-2);
    var cnt = b[i++], vals = {};
    for (var k = 0; k < cnt; k++) {
      var f = mdpName(b, i, MDP_FIELDS); i = f[1];
      var v = mdpValue(b, i); i = v[1];
      vals[f[0]] = v[0];
    }
    if (t[0] === "sys") {
      for (var a in vals) out[a] = vals[a];
    } else {
      out.sensors[t[0] + ":#" + inst] = vals;
      for (var c in vals) {
        var n = flat[c] === undefined && out[c] === undefined ? c : t[0] + "_" + c;  // gleicher Name mehrfach: mit Sensortyp
        flat[n] = vals[c];
      }
    }
  }
  for (var x in flat) if (out[x] === undefined) out[x] = flat[x];
  return out;
}

function mdpStatus(b) {
  var i = 1, l = b[i++], fw = "", board = "";
  for (var k = 0; k < l; k++) fw += String.fromCharCode(b[i + k]);
  i += l; l = b[i++];
  for (k = 0; k < l; k++) board += String.fromCharCode(b[i + k]);
  i += l;
  var st = { fw: fw, board: board, interval: b[i] * 256 + b[i + 1], voltage: (b[i + 2] * 256 + b[i + 3]) / 1000 };
  // ab Firmware 1.18.21: Grund des letzten Neustarts
  var R = ["unknown", "poweron", "ext", "sw", "panic", "int_wdt", "task_wdt", "wdt", "deepsleep", "brownout", "sdio", "usb", "jtag", "efuse", "pwr_glitch", "cpu_lockup"];
  if (b.length > i + 4) st.reset = R[b[i + 4]] || "other";
  // ab Firmware 1.18.37: Strom-Modus (0 automatisch, 1 voll, 2 Akkubetrieb, 3 nur Bluetooth)
  if (b.length > i + 5 && b[i + 5] <= 3) st.power = ["auto", "full", "battery", "ble"][b[i + 5]];
  return st;
}

// TTN (The Things Stack v3) und ChirpStack v4
function decodeUplink(input) {
  try {
    if (input.fPort === 11) return { data: mdpData(input.bytes) };
    if (input.fPort === 12) return { data: mdpStatus(input.bytes) };
    return { data: {}, warnings: ["port " + input.fPort + " is not a machsdir port"] };
  } catch (e) {
    return { errors: [String(e.message || e)] };
  }
}

function encodeDownlink(input) {
  var d = input.data || {}, b = [];
  if (d.interval !== undefined) {
    var s = Math.max(30, Math.min(65535, Math.round(d.interval)));
    b.push(1, s >> 8, s & 255);
  }
  (d.act || []).forEach(function (a) {
    var v = Math.max(0, Math.min(100, Math.round(a.value)));
    if (a.key !== undefined) {  // Ausgang über seinen Schlüssel (wie im Gerät eingerichtet, z. B. "relais1")
      var k = String(a.key).replace(/[^A-Za-z0-9_\-]/g, "").slice(0, 24);
      b.push(6, k.length); for (var i = 0; i < k.length; i++) b.push(k.charCodeAt(i)); b.push(v);
    } else b.push(4, a.index & 255, v);
  });
  if (d.status) b.push(3);
  if (d.send) b.push(5);
  if (d.restart) b.push(2);
  return { fPort: 13, bytes: b };
}

function decodeDownlink(input) {
  var b = input.bytes, i = 0, d = {};
  while (i < b.length) {
    var c = b[i++];
    if (c === 1) { d.interval = b[i] * 256 + b[i + 1]; i += 2; }
    else if (c === 4) { (d.act = d.act || []).push({ index: b[i], value: b[i + 1] }); i += 2; }
    else if (c === 6) { var l = b[i++], k = ""; for (var j = 0; j < l; j++) k += String.fromCharCode(b[i + j]); (d.act = d.act || []).push({ key: k, value: b[i + l] }); i += l + 1; }
    else if (c === 3) d.status = true;
    else if (c === 5) d.send = true;
    else if (c === 2) d.restart = true;
    else break;
  }
  return { data: d };
}

if (typeof module !== "undefined") module.exports = { decodeUplink: decodeUplink, encodeDownlink: encodeDownlink, decodeDownlink: decodeDownlink, MDP_TYPES: MDP_TYPES, MDP_FIELDS: MDP_FIELDS };
