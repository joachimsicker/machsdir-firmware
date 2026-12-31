// Copyright (c) 2026 Joachim Sicker – machsdir.io · MIT-Lizenz (siehe LICENSE) · Hinweis auf machsdir.io bei Weitergabe bitte erhalten
// Zigbee-Funkstrecke (ab 1.19.0, nur ESP32-C6/C5): wie die LoRa-Funkstrecke, aber über Zigbee (IEEE 802.15.4, 2,4 GHz).
//   Sender     (Bau mit „Zigbee ED“):   misst, funkt seine Werte als MDP-Pakete an den Empfänger und schläft (Akku)
//   Empfänger  (Bau mit „Zigbee ZCZR“): Koordinator des Zigbee-Netzes, nimmt die Pakete an und reicht sie per WLAN an machsdir.io weiter
// Die Rolle steht beim Bau fest (Espressif liefert die Zigbee-Bibliothek getrennt für Endgerät und Koordinator).
//
// Paket (eigener Cluster 0xFC4D, Befehl 0x01, höchstens ~80 Byte – ohne Zigbee-Fragmentierung):
//   'M' | Version 1 | Port | Länge Gerätekennung | Gerätekennung (machsdir-xxxxxx) | MDP-Nutzlast (wie LoRaWAN, siehe mdp.h)
//   Port 11 = Messwerte (passt nicht alles hinein, gehen mehrere Pakete), Port 12 = Gerätestatus (Firmware, Board, Intervall, Akku).
// Sicherheit: Zigbee verschlüsselt jedes Paket mit dem Netzschlüssel des Empfängers (AES-128). Beitreten kann ein Sender nur,
// solange der Empfänger sein Netz geöffnet hat (Kopplung, 3 Minuten). machsdir.io entschlüsselt MDP selbst (app/Integrations/Mdp.php).
// Funk: ein 2,4-GHz-Funk für WLAN, Bluetooth und Zigbee – der Empfänger teilt ihn per Zeitscheiben (Koexistenz), deshalb ist er
// für wenige Sender gedacht (bis etwa 10). Der Sender braucht kein WLAN.
// Gemeinsame Datei: tools/firmware/common → mit tools/dev/sync-firmware.sh in die Sketches kopieren.
#pragma once
#if defined(ZIGBEE_MODE_ED) || defined(ZIGBEE_MODE_ZCZR)
#include <Arduino.h>
#include <ArduinoJson.h>
#include "Zigbee.h"
#include <esp_coexist.h>
#include <WiFi.h>
#include "mdp.h"

namespace zb {

#if defined(ZIGBEE_MODE_ED)
static const int ROLE = 1;  // Sender
#else
static const int ROLE = 2;  // Empfänger
#endif
static const uint16_t CLUSTER = 0xFC4D;  // herstellerspezifischer Bereich (0xFC00–0xFFFF)
static const uint8_t CMD_DATA = 0x01, EP = 10, MAGIC = 'M', VER = 1;
static const size_t MAX_MDP = 48;        // MDP-Teil je Paket (Kopf + Kennung kommen dazu, Summe < 82 Byte)
static const uint8_t PAIR_S = 180;       // so lange ist das Netz zur Kopplung offen

static int cMode = 1;  // 0 aus, 1 an (Einstellung „zbmode“) – im Zigbee-Bau standardmäßig an

// Zähler und Zustand (Weboberfläche, /api/status)
static uint32_t txCount = 0, rxCount = 0, fwdCount = 0, txFail = 0;
static String lastErr = "";
static uint32_t openUntil = 0;
static bool ok = false;
static uint32_t heapKb = 0, blockKb = 0;  // freier Speicher direkt nach dem Start (Diagnose)

// vom Sketch gesetzt
static String (*myValues)() = nullptr;      // aktuelle Messwerte als JSON (wie für LoRa/LoRaWAN)
static String (*myNode)() = nullptr;        // Gerätekennung machsdir-xxxxxx
static const char* (*myFw)() = nullptr;
static const char* (*myBoard)() = nullptr;
static uint32_t (*myInterval)() = nullptr;
static int (*myBattery)() = nullptr;        // mV, 0 = keiner
static int (*myPct)() = nullptr;            // % aus dem Akkuwächter, -1 = keiner
static int (*myPwr)() = nullptr;
static void (*forward)(const String& json) = nullptr;  // Empfänger: an machsdir.io weitergeben

// ---------- Endpunkt mit eigenem Cluster ----------
class MdEp : public ZigbeeEP {
 public:
  explicit MdEp(uint8_t ep) : ZigbeeEP(ep) {
    _device_id = ESP_ZB_HA_SIMPLE_SENSOR_DEVICE_ID;
    _cluster_list = esp_zb_zcl_cluster_list_create();
    esp_zb_basic_cluster_cfg_t bc = {.zcl_version = ESP_ZB_ZCL_BASIC_ZCL_VERSION_DEFAULT_VALUE, .power_source = (uint8_t)(ROLE == 1 ? 0x03 : 0x01)};
    esp_zb_cluster_list_add_basic_cluster(_cluster_list, esp_zb_basic_cluster_create(&bc), ESP_ZB_ZCL_CLUSTER_SERVER_ROLE);
    esp_zb_identify_cluster_cfg_t ic = {.identify_time = 0};
    esp_zb_cluster_list_add_identify_cluster(_cluster_list, esp_zb_identify_cluster_create(&ic), ESP_ZB_ZCL_CLUSTER_SERVER_ROLE);
    static uint8_t ver = VER;
    esp_zb_attribute_list_t* c = esp_zb_zcl_attr_list_create(CLUSTER);
    esp_zb_custom_cluster_add_custom_attr(c, 0x0000, ESP_ZB_ZCL_ATTR_TYPE_U8, ESP_ZB_ZCL_ATTR_ACCESS_READ_ONLY, &ver);
    esp_zb_cluster_list_add_custom_cluster(_cluster_list, c, ROLE == 1 ? ESP_ZB_ZCL_CLUSTER_CLIENT_ROLE : ESP_ZB_ZCL_CLUSTER_SERVER_ROLE);
    _ep_config = {.endpoint = ep, .app_profile_id = ESP_ZB_AF_HA_PROFILE_ID, .app_device_id = ESP_ZB_HA_SIMPLE_SENSOR_DEVICE_ID, .app_device_version = 0};
  }
  void zbCustomClusterCommand(const esp_zb_zcl_custom_cluster_command_message_t* m) override;
};
static MdEp* ep = nullptr;

// ---------- Empfänger: Pakete puffern (Zigbee-Task) und im loop() weiterreichen ----------
struct In {
  uint8_t b[96];
  uint8_t n = 0;
  int8_t rssi = 0;
  uint16_t from = 0;
};
static In inq[8];
static volatile uint8_t inHead = 0, inTail = 0;

static String hex(const uint8_t* b, size_t n) {
  static const char* h = "0123456789abcdef";
  String s;
  s.reserve(n * 2);
  for (size_t i = 0; i < n; i++) {
    s += h[b[i] >> 4];
    s += h[b[i] & 15];
  }
  return s;
}

/** Paket prüfen: true, wenn Kopf stimmt; liefert Port, Kennung und Lage der MDP-Daten. Ohne Arduino-Abhängigkeit testbar. */
static bool parse(const uint8_t* b, size_t n, uint8_t& port, String& node, size_t& off) {
  if (n < 5 || b[0] != MAGIC || b[1] != VER) return false;
  port = b[2];
  size_t l = b[3];
  if (l == 0 || l > 32 || 4 + l >= n) return false;
  node = "";
  for (size_t i = 0; i < l; i++) {
    char c = (char)b[4 + i];
    if (!isalnum((unsigned char)c) && c != '-' && c != '_') return false;
    node += c;
  }
  off = 4 + l;
  return port == mdp::PORT_DATA || port == mdp::PORT_STATUS;
}

void MdEp::zbCustomClusterCommand(const esp_zb_zcl_custom_cluster_command_message_t* m) {
  if (ROLE != 2 || !m || m->info.cluster != CLUSTER || m->info.command.id != CMD_DATA || !m->data.value) return;
  const uint8_t* v = (const uint8_t*)m->data.value;
  size_t n = m->data.size;
  if (n && v[0] == n - 1) {  // Octet-String mit Längenbyte vorn
    v++;
    n--;
  }
  uint8_t next = (inHead + 1) % 8;
  if (next == inTail || n > sizeof(inq[0].b)) return;  // voll: verwerfen (Sender schickt im nächsten Intervall wieder)
  In& e = inq[inHead];
  memcpy(e.b, v, n);
  e.n = (uint8_t)n;
  e.rssi = m->info.header.rssi;
  e.from = m->info.src_address.u.short_addr;
  inHead = next;
  rxCount++;
}

// ---------- Sender: Pakete bauen und senden ----------
static bool sendRaw(uint8_t port, const uint8_t* d, size_t n) {
  if (!ok || !Zigbee.connected()) {
    lastErr = "nicht verbunden";
    txFail++;
    return false;
  }
  String node = myNode ? myNode() : String("");
  if (node.length() > 32) node = node.substring(0, 32);
  static uint8_t buf[100];
  size_t k = 0;
  buf[k++] = 0;  // Längenbyte (Octet-String)
  buf[k++] = MAGIC;
  buf[k++] = VER;
  buf[k++] = port;
  buf[k++] = (uint8_t)node.length();
  memcpy(buf + k, node.c_str(), node.length());
  k += node.length();
  if (k + n > sizeof buf) n = sizeof buf - k;
  memcpy(buf + k, d, n);
  k += n;
  buf[0] = (uint8_t)(k - 1);
  esp_zb_zcl_custom_cluster_cmd_req_t r = {};
  r.zcl_basic_cmd.dst_addr_u.addr_short = 0x0000;  // Koordinator = Empfänger
  r.zcl_basic_cmd.dst_endpoint = EP;
  r.zcl_basic_cmd.src_endpoint = EP;
  r.address_mode = ESP_ZB_APS_ADDR_MODE_16_ENDP_PRESENT;
  r.profile_id = ESP_ZB_AF_HA_PROFILE_ID;
  r.cluster_id = CLUSTER;
  r.direction = ESP_ZB_ZCL_CMD_DIRECTION_TO_SRV;
  r.dis_default_resp = 1;
  r.custom_cmd_id = CMD_DATA;
  r.data.type = ESP_ZB_ZCL_ATTR_TYPE_OCTET_STRING;
  r.data.size = (uint16_t)k;
  r.data.value = buf;
  esp_zb_lock_acquire(portMAX_DELAY);
  esp_zb_zcl_custom_cluster_cmd_req(&r);
  esp_zb_lock_release();
  txCount++;
  lastErr = "";
  return true;
}

/** Alle Messwerte senden (bei Bedarf in mehreren Paketen) und danach den Gerätestatus. Rückgabe: Anzahl Pakete. */
static int sendAll() {
  if (!myValues) return 0;
  JsonDocument d;
  if (deserializeJson(d, myValues())) return 0;
  int mv = myBattery ? myBattery() : 0;
  int pct = mv > 0 ? constrain((mv - 3300) * 100 / (4150 - 3300), 0, 100) : -1;
  if (mv > 0 && myPct && myPct() >= 0) pct = myPct();
  int total = 0;
  for (JsonPair p : d.as<JsonObject>()) {
    (void)p;
    total++;
  }
  static mdp::Buf b;
  int from = 0, sent = 0;
  for (int round = 0; round < 8; round++) {  // höchstens 8 Pakete je Runde
    int before = from;
    mdp::encode(d.as<JsonObjectConst>(), round == 0 ? pct : -1, round == 0 ? mv : 0, b, MAX_MDP, from);
    if (b.n > 1 && sendRaw(mdp::PORT_DATA, b.b, b.n)) sent++;
    if (from >= total || from == before) break;
    delay(60);
  }
  size_t n = mdp::status(b, myFw ? myFw() : "", myBoard ? myBoard() : "", myInterval ? myInterval() : 0, mv, (int)esp_reset_reason(), myPwr ? myPwr() : -1);
  if (n && n <= MAX_MDP + 30 && sendRaw(mdp::PORT_STATUS, b.b, n)) sent++;
  return sent;
}

// ---------- Start, Schleife, Kopplung ----------
static void openNet(uint8_t s = PAIR_S) {
  if (ROLE != 2 || !ok) return;
  Zigbee.openNetwork(s);
  openUntil = millis() + s * 1000UL;
}

/** Start. Sender: tritt dem Netz bei (gespeichert: in ~1 s, neu: sucht bis waitMs). Empfänger: gründet/öffnet sein Netz. */
static bool begin(uint32_t waitMs = 10000) {
  if (!cMode || ok) return ok;
  ep = new MdEp(EP);
  ep->setManufacturerAndModel("machsdir.io", ROLE == 1 ? "machsdir-node Sender" : "machsdir-node Empfänger");
  if (ROLE == 1 && myBattery && myBattery() > 0) ep->setPowerSource(ZB_POWER_SOURCE_BATTERY, 100);
  Zigbee.addEndpoint(ep);
  Zigbee.setTimeout(waitMs);
  if (ROLE == 2) Zigbee.setRebootOpenNetwork(PAIR_S);  // nach dem Start 3 Minuten zum Koppeln offen
  // 1.19.2: Tabellen und Puffer für ein kleines Netz (bis etwa 10 Sender) statt der Vorgaben (64 Geräte, je 80 Puffer).
  // Mit den Vorgaben blieben dem Empfänger (C6 ohne PSRAM) nur 31–38 KB am Stück – zu wenig für TLS (MQTT scheiterte
  // mit -2/-4, „X509 … verification failed“). Wirkt nur vor esp_zb_init (Zigbee.begin).
  esp_zb_overall_network_size_set(16);
  esp_zb_io_buffer_size_set(32);
  esp_zb_scheduler_queue_size_set(32);
  esp_zb_aps_src_binding_table_size_set(4);
  esp_zb_aps_dst_binding_table_size_set(4);
#if defined(ZIGBEE_MODE_ED)
  esp_zb_cfg_t cfg = ZIGBEE_DEFAULT_ED_CONFIG();
  cfg.nwk_cfg.zed_cfg.keep_alive = 10000;  // wie im Espressif-Beispiel für schlafende Sensoren
  ok = Zigbee.begin(&cfg, false);
#else
  ok = Zigbee.begin(ZIGBEE_COORDINATOR);
#endif
  // 1.19.2: WLAN und Zigbee teilen sich auf dem C6 eine Antenne. Ohne diese Aufteilung (wie im Espressif-Beispiel)
  // und ohne Modem-Sleep bekam das WLAN kaum Sendezeit – Ping 0,5–6 s und Aussetzer (Nesso N1 als Empfänger).
#if CONFIG_ESP_COEX_SW_COEXIST_ENABLE && !defined(MD_NO_COEX)
  if (ok) esp_coex_wifi_i154_enable();
#endif
#if !defined(MD_NO_COEX)
  if (ok && WiFi.getMode() != WIFI_MODE_NULL) WiFi.setSleep(true);
#endif
  heapKb = ESP.getFreeHeap() / 1024;
  blockKb = ESP.getMaxAllocHeap() / 1024;
  if (ROLE == 2 && ok) openUntil = millis() + PAIR_S * 1000UL;
  if (!ok) lastErr = ROLE == 1 ? "kein Zigbee-Netz gefunden (Empfänger zur Kopplung öffnen)" : "Zigbee-Start fehlgeschlagen";
  return ok;
}

/** Empfänger: angekommene Pakete als JSON an machsdir.io weiterreichen (über den Sketch, wie bei LoRa). */
static void loop() {
  if (ROLE != 2) return;
  while (inTail != inHead) {
    In& e = inq[inTail];
    uint8_t port;
    String node;
    size_t off;
    if (parse(e.b, e.n, port, node, off) && forward) {
      JsonDocument r;
      r["node"] = node;
      r["name"] = node;
      r["mdp"]["port"] = port;
      r["mdp"]["hex"] = hex(e.b + off, e.n - off);
      r["zigbee"]["rssi"] = e.rssi;
      r["zigbee"]["addr"] = String(e.from, HEX);
      String s;
      serializeJson(r, s);
      forward(s);
      fwdCount++;
    }
    inTail = (inTail + 1) % 8;
  }
}

static void state(JsonObject o) {
  o["role"] = ROLE == 1 ? "sender" : "receiver";
  o["mode"] = cMode;
  o["ok"] = ok;
  o["connected"] = ok && Zigbee.connected();
  o["tx"] = txCount;
  o["tx_fail"] = txFail;
  o["rx"] = rxCount;
  o["fwd"] = fwdCount;
  if (ok && Zigbee.connected()) o["channel"] = esp_zb_get_current_channel();
  if (ROLE == 2) o["open_s"] = openUntil > millis() ? (openUntil - millis()) / 1000 : 0;
  if (lastErr.length()) o["error"] = lastErr;
  else if (cMode && !ok) o["wait"] = true;  // startet erst ohne Einrichtungs-WLAN (Empfänger: im WLAN)
}

}  // namespace zb
#endif
