# machsdir.io Firmware

Offene Firmware für selbst gebaute Geräte, die Messwerte an [machsdir.io](https://machsdir.io) senden und Ausgänge schalten –
ESP32-Familie, Heltec, Arduino Nano ESP32/Nesso N1 und Raspberry Pi Pico W. Eine Firmware für alle, eingerichtet über eine
Weboberfläche im Browser, ohne Programmieren. Heltec-Boards laufen ab 1.12.0 auch als **LoRaWAN-Gerät**
(TTN, ChirpStack) – auf Wunsch ganz ohne WLAN und ohne machsdir.io.

**Aktuelle Version:** machsdir-node **1.18.38**
**Lizenz:** MIT (siehe [`LICENSE`](LICENSE))

> **Wichtig:** Die Steuerung von Geräten (Relais, Impuls, Dimmer) ist **experimentell** und **nicht für
> sicherheitskritische Anwendungen** gedacht. Bitte vor dem Einsatz [`tools/firmware/HINWEISE.txt`](tools/firmware/HINWEISE.txt) lesen.

---

## Inhalt

- [Firmwares und Boards](#firmwares-und-boards)
- [Schnell starten](#schnell-starten)
- [Neu in 1.19.2 – Zigbee-Empfänger: WLAN, MQTT und Speicher](#neu-in-1192--zigbee-empfänger-wlan-mqtt-und-speicher)
- [Neu in 1.19.1 – Zigbee auf echter Hardware: Fehler behoben](#neu-in-1191--zigbee-auf-echter-hardware-fehler-behoben)
- [Neu in 1.19.0 – Zigbee-Funkstrecke (ESP32-C6)](#neu-in-1190--zigbee-funkstrecke-esp32-c6)
- [Neu in 1.18.39 – Weitere Seeed-XIAO-Boards und FireBeetle 2 ESP32-E](#neu-in-11839--weitere-seeed-xiao-boards-und-firebeetle-2-esp32-e)
- [Neu in 1.18.38 – Akku-Boards: Seeed XIAO ESP32-C6 und DFRobot FireBeetle 2 ESP32-C6](#neu-in-11838--akku-boards-seeed-xiao-esp32-c6-und-dfrobot-firebeetle-2-esp32-c6)
- [Ältere Versionen](#ältere-versionen)
- [Ausgänge (Aktoren)](#ausgänge-aktoren)
- [Ohne Cloud steuern](#ohne-cloud-steuern)
- [Aufbau des Repositorys](#aufbau-des-repositorys)
- [Bauen mit GitHub Actions](#bauen-mit-github-actions)
- [Selbst bauen mit arduino-cli](#selbst-bauen-mit-arduino-cli)
- [Sicherheit und Abgrenzung](#sicherheit-und-abgrenzung)
- [Lizenz](#lizenz)

---

## Firmwares und Boards

| Sketch | Version | Boards | Verbindung |
|---|---|---|---|
| `machsdir-node` | 1.19.2 | ESP32, ESP32-S2/S3/C3/C5/C6, Heltec WiFi LoRa 32 V3/V4, Arduino Nano ESP32, Arduino Nesso N1, Seeed XIAO ESP32-C6, DFRobot FireBeetle 2 ESP32-C6, Olimex ESP32-POE-ISO, WT32-ETH01, Raspberry Pi Pico W / Pico 2 W (ESP32-P4 vorbereitet) | WLAN, Ethernet (POE-ISO, WT32), LoRa-Funkstrecke oder LoRaWAN (Heltec, Nesso N1), Zigbee-Funkstrecke (C6-Boards, eigener Bau), USB (Pico ohne W) |

**Nicht mehr unterstützt** (seit Dezember 2026, zu wenig Speicher für HTTPS, Bluetooth und MQTT zugleich): STM32
(Nucleo, Black/Blue Pill), Arduino Uno/Nano (klassisch) und UNO R4, ESP8266, Raspberry Pi Pico/Pico 2 ohne W,
Seeed XIAO nRF52840, ESP32-H2 und LILYGO T-SIM7080G-S3. Die Sketches `machsdir-stm32`, `machsdir-ble` und
`machsdir-mini` sind entfernt; ältere Stände bleiben in der Git-Historie. Bereits geflashte Geräte senden weiter.

`machsdir-node` ist die Firmware: Die Betriebsart in der Weboberfläche legt fest, ob das Gerät **Sensor**
(Messwerte), **Funk-Scanner** (Bluetooth-Geräte in der Nähe, nur Boards mit Bluetooth) oder **beides** ist.
Unterstützt werden u. a. Temperatur/Feuchte (DS18B20, DHT, SHT, AHT, BME280/680), CO₂ (SCD4x, MH-Z19), Feinstaub,
Licht, Abstand (Ultraschall, VL53L0X/L1X), Gewicht (HX711), Strom/Spannung, Zähler-Impulse, GPS und Kontakte.
Details je Board stehen in der `LIESMICH.txt` des jeweiligen Sketch-Ordners.

## Schnell starten

1. In machsdir.io unter **Schnittstellen** eine Schnittstelle „Eigenes Gerät“ anlegen.
2. Firmware installieren:
   - **ESP32:** auf [machsdir.io/build](https://machsdir.io/build) „Im Browser installieren“ (Chrome/Edge, USB-Datenkabel).
   - **Pico W / Pico 2 W:** `.uf2`-Datei laden, BOOTSEL halten, anstecken, Datei auf das Laufwerk ziehen.
3. Das Gerät öffnet das WLAN **`machsdir-XXXX`** – verbinden, Heim-WLAN wählen (sonst `http://192.168.4.1`).
4. Das Gerät zeigt einen **Einrichtungscode** (z. B. `K7Q-4MD`) auf dem Display, der Weboberfläche oder im seriellen
   Monitor (115200 Baud). In machsdir.io unter **Geräte → Gerät hinzufügen → „Gerät mit Code übernehmen“** eingeben.
   Alternativ den Geräteschlüssel (`mdk_…`) in der Weboberfläche eintragen.
5. In der Weboberfläche (`http://machsdir-xxxx.local` oder IP-Adresse) Module anhaken, Pins prüfen, speichern.

**Nur LoRaWAN (Heltec V3/V4):** Firmware installieren, mit dem WLAN `machsdir-XXXX` verbinden, in der Weboberfläche
unter „LoRaWAN“ Betriebsart „Nur LoRaWAN“ und Region wählen, AppKey erzeugen, DevEUI/JoinEUI/AppKey in TTN oder
ChirpStack eintragen und „Jetzt anmelden“ – Details unter [Neu in 1.12.0](#neu-in-1120--lorawan).

Bauanleitungen und Anschlusspläne für jedes Board: [machsdir.io/build](https://machsdir.io/build)

## Neu in 1.19.2 – Zigbee-Empfänger: WLAN, MQTT und Speicher

Weiterer Test mit dem Nesso N1 als Zigbee-Empfänger. Gefunden und behoben:

- **Stärkster Zugangspunkt statt des ersten (alle ESP32):** Die WLAN-Bibliothek verbindet sich standardmäßig mit dem ersten gefundenen Zugangspunkt. Bei mehreren (Mesh, Repeater) hing der Nesso an -73 statt -31 dBm – hohe Pings. Jetzt Suche über alle Kanäle, stärkster zuerst (der schnelle Weg nach dem Tiefschlaf bleibt).
- **MQTT auf Chips mit einem Kern (C6, C5, C3; Core 3.3):** PubSubClient wartet nach dem Anmelden in einer Schleife ohne Pause auf den Broker – der Netzwerkteil bekam keine Rechenzeit, die Antwort kam nie an (Fehler -4, jeder Versuch kostete ~40 KB Speicher). Die MQTT-Verbindungen geben beim Warten jetzt 1 ms ab (`MdYield`).
- **Zigbee braucht weniger Speicher:** Tabellen und Puffer für ein kleines Netz (16 Geräte, 32 Puffer statt 64/80). Dem Empfänger bleiben danach 107 statt 31–38 KB am Stück – genug für TLS.
- **Zigbee-Empfänger ohne PSRAM: kein MQTT über machsdir.io.** Zigbee, WLAN und die HTTPS-Berichte lassen auf dem C6 zu wenig Speicher für eine dauerhafte MQTT-TLS-Verbindung (im Test Tiefstwert 0–8 KB, Verbindungen scheiterten an „Memory allocation“). Ausgänge schalten trotzdem, Befehle kommen per HTTP (alle 10 s); Grund `zbmem` in Weboberfläche und machsdir.io. Ein eigener Broker (`host:port`) bleibt möglich.
- **Weboberfläche:** Kachel „Zigbee“, Status im Zigbee-Abschnitt und in „Funk an/aus“ (Empfänger: „bereit“ statt „nicht verbunden“), „Thread / Zigbee“ grün, wenn Zigbee läuft. „LoRa“ war beim Nesso und bei Heltec immer grün – jetzt nur, wenn LoRa oder LoRaWAN an ist. Speicher (frei, Block, Tiefstwert) in der Zeile „Bericht: OK“ der USB-Ausgabe.
- **WLAN und Zigbee teilen sich den Funk:** `esp_coex_wifi_i154_enable()` wie im Espressif-Beispiel, Modem-Sleep neben Zigbee immer an.
- **Diagnose:** Die USB-Ausgabe zeigt den Grund jeder WLAN-Trennung, Adresse, Kanal und Signal; bei `NO_AP_FOUND` einmal die gefundenen Netze und den Kanalbereich.

## Neu in 1.19.1 – Zigbee auf echter Hardware: Fehler behoben

Erster Test mit zwei Arduino Nesso N1. Gefunden und behoben:

- **Zigbee-Bauten fehlten:** Mit Core 3.2.0 scheiterten alle acht Zigbee-Varianten (`zbCustomClusterCommand … does not override`), der Lauf zeigte das nur als Warnung. Der Workflow baut sie jetzt in einem eigenen Schritt mit Core **3.3.8** (`ESP32_CORE_ZB`). Scheitert dieser Schritt, wird die übrige Firmware trotzdem fertig.
- **Nesso: Display schwarz (Core 3.3):** UART0 liegt auf dem ESP32-C6 auf GPIO 16/17, beim Nesso die Display-Leitungen DC und CS. `mdcfg` startete `Serial0` nach dem Display, ab Core 3.3 holt das die Pins zurück. Auf dem Nesso läuft die serielle Einrichtung jetzt nur über USB (`MD_UART0`).
- **Einrichtungs-WLAN ging mit Zigbee nicht:** Zugangspunkt und Zigbee vertragen sich auf dem C6 nicht – das WLAN war sichtbar, Verbinden ging nicht. Zigbee startet jetzt erst, wenn kein Einrichtungs-WLAN offen ist; der Empfänger zusätzlich erst, wenn er im WLAN ist (er muss weiterreichen). Ein Zigbee-Sender schließt das Einrichtungs-WLAN nach 10 Minuten. Die Weboberfläche zeigt, worauf Zigbee wartet.
- **WLAN nach Reset über USB taub (C6/C5, Core 3.3):** Nach einem Reset über die USB-Leitung (Flash-Werkzeug, Web-Flasher: `rst:0x15`) fand die WLAN-Suche kein einziges Netz (`NO_AP_FOUND`), auch ohne Zigbee; nach `esp_restart()` ging alles. Die Firmware startet nach so einem Reset jetzt sofort einmal selbst neu.
- **„Netz suchen“ trennte das Handy (alle ESP32):** Die Suche der WLAN-Bibliothek springt 2–4 s über alle Kanäle, ohne zum eigenen zurückzukehren. Mit offenem Einrichtungs-WLAN sucht die Firmware jetzt selbst: höchstens 120 ms je Kanal, dazwischen 60 ms zurück auf dem eigenen Kanal.
- **Fehler behoben (alle ESP32-C6/C5):** Diese Chips liefern die MAC als EUI-64 (8 Byte, `FF FE` in der Mitte). Bis 1.19.0 kamen Gerätekennung, LoRa-Kennung und LoRaWAN-DevEUI deshalb aus den falschen Bytes, z. B. `machsdir-fffe15` – gleich für alle Boards einer Charge, beim Nesso N1 klappte die LoRa-Kopplung zweier solcher Boards nicht. Außerdem lief in `hwinfo.h` ein 6-Byte-Puffer über. Jetzt nutzt `md_chip_id()` die echte 6-Byte-MAC. **Folge:** C6/C5-Geräte melden sich nach dem Update einmal unter neuer Kennung (letzte drei MAC-Bytes), ein Nesso mit LoRaWAN hat eine neue DevEUI (bei TTN/ChirpStack neu eintragen).

## Neu in 1.19.0 – Zigbee-Funkstrecke (ESP32-C6)

Werte per Zigbee statt WLAN senden – wie die LoRa-Funkstrecke, aber mit 2,4-GHz-Zigbee auf dem eingebauten Funk des ESP32-C6. **Ab 1.19.1 auf zwei Nesso N1 im Test** (siehe oben).

- **Sender** (Bau `…-zs`, Zigbee-Endgerät): misst, funkt seine Werte als MDP-Pakete (dasselbe Format wie über LoRaWAN) an den Empfänger, braucht kein WLAN. Neuer Strom-Modus **4 „Akkubetrieb – nur Zigbee“**: aufwachen, dem Netz aus dem Speicher wieder beitreten, senden, schlafen. Nach dem Einschalten bleibt die Weboberfläche 5 Minuten erreichbar.
- **Empfänger** (Bau `…-zr`, Zigbee-Koordinator, am Netzteil): nimmt die Pakete an und reicht sie per WLAN an machsdir.io weiter. Für wenige Sender gedacht (bis etwa 10), weil WLAN und Zigbee sich den Funk teilen.
- **Koppeln:** Der Empfänger öffnet sein Netz nach dem Start 3 Minuten lang, sonst über „Netz zur Kopplung öffnen“ in der Weboberfläche (`POST /api/zigbee {"action":"open"}`). Danach den Sender neu starten. Zigbee verschlüsselt jedes Paket mit dem Netzschlüssel des Empfängers.
- **Boards:** ESP32-C6-DevKitC (`c6-zs`/`c6-zr`), Seeed XIAO ESP32-C6 (`xiao-c6-…`), DFRobot FireBeetle 2 ESP32-C6 (`fb-c6-…`), Arduino Nesso N1 (`nesso-…`, LoRa und Zigbee zugleich). Die Rolle steht beim Bau fest (`ZigbeeMode=ed` bzw. `zczr`). Eigene Partitionstabelle `tools/firmware/partitions/md_zigbee_4MB.csv` (3,25 MB Programm, `zb_storage`, `zb_fct`). Größe: Sender ≈ 2,26 MB, Empfänger ≈ 2,37 MB (Nesso 2,42/2,54 MB).
- Die Firmware-Kennung endet auf `+zs` bzw. `+zr` (z. B. `machsdir-node/1.19.0+zs`), damit machsdir.io beim Update wieder den Zigbee-Bau anbietet. Die Manifeste heißen wie der Grundbau: Ein Update behält die Einstellungen.
- Neue Datei `common/zb.h` (eigener Cluster 0xFC4D), Einstellung `zbmode`, Weboberfläche mit Zigbee-Bereich und Schalter unter „Funk an/aus“.
- Nicht dabei: Matter, Thread und fremde Zigbee-Geräte oder -Zentralen – die Funkstrecke verbindet nur machsdir-Geräte untereinander. ESP32-C5 folgt.
- Lizenz: Der Zigbee-Stack ZBOSS kommt von Espressif nur vorkompiliert. Seine Lizenz (Kopf von `zboss_api.h`) liegt als `licenses/ZBOSS-LICENSE.txt` bei, eingetragen in THIRD-PARTY-NOTICES.

## Neu in 1.18.39 – Weitere Seeed-XIAO-Boards und FireBeetle 2 ESP32-E

Vier weitere Boards mit eigenem Build. Alle sind **vorbereitet und kompilieren, aber noch nicht auf echter Hardware erprobt**.

- **Seeed XIAO ESP32-S3** (`machsdir-node-xiao-s3`, `-DMD_XIAO_S3`): I²C D4/D5 (GPIO 5/6), 1-Wire D3 (4), PIR D0 (1), Kontakt D1 (2), Bodenfeuchte D2 (3), Fotowiderstand D8 (7), Ultraschall D9/D10 (8/9). Alle Stifte messen (ADC1). Tiefschlaf laut Seeed etwa 14 µA.
- **Seeed XIAO ESP32-C3** (`machsdir-node-xiao-c3`, `-DMD_XIAO_C3`): I²C D4/D5 (GPIO 6/7), 1-Wire D10 (10), PIR D1 (3), Kontakt D3 (5), Bodenfeuchte und Fotowiderstand D2 (4, geteilt), Ultraschall D6/D7 (21/20). Boot-Pins D0, D8, D9 bleiben frei.
- **Seeed XIAO ESP32-C5** (`machsdir-node-xiao-c5`, `-DMD_XIAO_C5`, WLAN 6 auf 2,4 und 5 GHz): I²C D4/D5 (GPIO 23/24), 1-Wire D3 (7), PIR D1 (0), Kontakt, Bodenfeuchte und Fotowiderstand D0 (1, geteilt – einziger Analog-Stift). **Akkuspannung** über den Teiler an GPIO 6; die Firmware schaltet die Messung mit GPIO 26 nur kurz ein (`MD_BAT_EN`).
- **DFRobot FireBeetle 2 ESP32-E** (`machsdir-node-fb-e`, `-DMD_FB_E`, ESP32-WROOM-32E): I²C 21/22, 1-Wire 4 (D12), PIR 25 (D2), Kontakt 26 (D3), Bodenfeuchte 34 (A2), Fotowiderstand 35 (A3), Ultraschall 13/14 (D7/D6). GPIO 0, 1, 2, 3 und 12 (Boot-Pins, LED, USB-Seriell) bleiben frei; Taste GPIO 27.
- Manifeste für „Im Browser installieren“, Bau-Workflow ergänzt (C5-Variante im Schritt mit Core 3.3).
- Belegung nach den Seeed- und DFRobot-Wikis (31.12.2026). THIRD-PARTY-NOTICES: SparkFun-BMI270-Bibliothek (Nesso N1) nachgetragen, Abschnitt „Marken und Abbildungen“.

## Neu in 1.18.38 – Akku-Boards: Seeed XIAO ESP32-C6 und DFRobot FireBeetle 2 ESP32-C6

Zwei verbreitete Boards, die für Akkubetrieb gebaut sind (Tiefschlaf laut Hersteller 15 µA bzw. 16–36 µA statt einiger mA bei einfachen DevKits). Beide sind **vorbereitet, aber noch nicht auf echter Hardware erprobt**.

- **Seeed XIAO ESP32-C6** (`machsdir-node-xiao-c6`, gebaut mit `-DMD_XIAO_C6`):
  - Standard-Pins: I²C D4/D5 (GPIO 22/23), 1-Wire D3 (GPIO 21), PIR D0 (GPIO 0), Kontakt D1 (GPIO 1), Bodenfeuchte und Fotowiderstand D2 (GPIO 2, geteilt – nur D0–D2 können messen), Ultraschall/UART D6/D7 (GPIO 16/17).
  - Beim Start schaltet die Firmware den Antennenschalter ein (GPIO 3 LOW) und wählt die eingebaute Antenne (GPIO 14 LOW).
  - Akkuspannung nur mit eigenem Spannungsteiler (noch nicht ausgelesen).
- **DFRobot FireBeetle 2 ESP32-C6** (`machsdir-node-fb-c6`, gebaut mit `-DMD_FB_C6`):
  - Standard-Pins: I²C GPIO 19/20 (wie die GDI-Buchse), 1-Wire 18, PIR 1, Kontakt 7, Bodenfeuchte 2, Fotowiderstand 3, Ultraschall/UART 23/21.
  - Akkuspannung über den Spannungsteiler 1:2 an GPIO 0 – erscheint wie beim Heltec auf der Geräteseite.
- PIR-Melder und Türkontakt liegen bei beiden auf Pins, die das Gerät aus dem Tiefschlaf wecken (LP-GPIO 0–7).
- Belegung abgelesen aus den Pinout-Bildern im Seeed-Wiki und im DFRobot-Wiki (30.12.2026).

## Ältere Versionen

<!-- aeltere-versionen:start -->
<details>
<summary>Frühere Versionen aufklappen (56)</summary>

### Neu in 1.18.37 – „Nur LoRaWAN“: Strom-Modus und Intervall auch in machsdir.io aktuell

- Im Betrieb „Nur LoRaWAN“ meldet das Gerät nicht mehr per WLAN, also auch keine Einstellungen. machsdir.io zeigte deshalb dauerhaft den Stand des letzten WLAN-Berichts – etwa „Automatisch, 5 Min.“, obwohl am Gerät „Akkubetrieb, 15 Min.“ eingestellt war, samt falscher Warnung „bleibt dauerhaft wach“.
- Die Statusmeldung (Port 12) trägt jetzt zusätzlich den Strom-Modus (ein Byte nach dem Neustartgrund; ältere Decoder ignorieren es). Ändern sich Intervall oder Strom-Modus, geht gleich mit dem nächsten Senden ein neuer Status raus – auch im Tiefschlaf (zuletzt gemeldete Werte im RTC-Speicher).
- Formatter für TTN/ChirpStack: Feld `power` (auto, full, battery, ble).

### Neu in 1.18.36 – Funkstrecke: Sender schlafen auf Akku

- **Tiefschlaf für Sender der LoRa-Funkstrecke:** Bisher blieb ein Sender dauernd wach (Funkchip auf Empfang, ESP32 an). Jetzt schläft er zwischen den Messungen, wenn Strom „Akkubetrieb“ gewählt ist – oder bei „automatisch“, sobald die Ladestandsanzeige Akkubetrieb meldet (Nesso N1).
  - Nach dem Aufwachen: messen, Werte funken, 2,5 s zuhören (in dieser Zeit schickt der Empfänger neue Einstellungen), weiterschlafen – ganz ohne WLAN.
  - Das HELLO mit Name, Version und Einstellungen geht nur noch alle 15 Minuten mit.
  - Rahmenzähler, Sendezeit-Konto und Uhr bleiben im RTC-Speicher. Sonst hätte der Zähler nach jedem Aufwachen wieder beim selben Wert begonnen und der Empfänger die Rahmen als Wiederholung verworfen.
  - Türkontakt, Wasser- und Bewegungsmelder wecken sofort; Taste PRG (Heltec) startet normal mit Weboberfläche.
  - Nach dem Einschalten bleibt der Sender wie bisher 5 Minuten wach (Einrichtung).
- **Grenzen:** Ein Repeater muss dauernd zuhören und schläft nie. Mit Ausgängen oder eigenem WLAN schläft ein Sender ebenfalls nicht. Was in der Schlafzeit an ihn gefunkt wird (Kurznachrichten, „Werte anfordern“), kommt nicht an.
- Weboberfläche: Hinweis zum Akkubetrieb passend für Sender der Funkstrecke und für den Nesso.

### Neu in 1.18.35 – Tiefschlaf: Sensoren schlafen mit, Nesso schläft auf Akku von selbst

- **Sensoren im Tiefschlaf aus:** Vor jedem Tiefschlaf (Akkubetrieb WLAN, nur Bluetooth, LoRaWAN) gehen jetzt alle Sensoren in ihren Ruhemodus. Sie hängen an 3,3 V und liefen bisher weiter, während der ESP32 schlief:
  - VL53L0X/VL53L1X maßen alle 100 ms (rund 10 mA),
  - MPU6050 rund 3,5 mA,
  - MAX31865 hielt die Vorspannung am Fühler (PT100 rund 4 mA),
  - HX711 rund 1,5 mA (Takt wird im Schlaf HIGH gehalten),
  - INA219 rund 1 mA, INA226, BH1750, TSL2561/2591, APDS, VEML7700 und BME280 je bis 0,3 mA,
  - SGP40-Heizung aus, Heltec V4: GNSS-Modul stromlos.
  
  Beim Aufwachen stellt die Firmware jeden Sensor wie bisher neu ein.
- **„Nur LoRaWAN“ schläft auf Akku von selbst:** Mit Strom „automatisch“ (Standard) schläft ein Gerät mit Ladestandsanzeige (Nesso N1) zwischen den Messungen, sobald es aus dem Akku läuft. Bisher blieb es wach, wenn nicht eigens „Tiefschlaf“ oder „Akkubetrieb“ gewählt war – der Nesso war so nach 18–24 Stunden leer. Am Ladekabel bleibt es wach; wird das Kabel im Schlaf angesteckt, startet es beim nächsten Aufwachen normal. Mit Ausgängen (Relais, Dimmer) schläft es weiterhin nicht.
- **Schneller zurück ins WLAN (Akkubetrieb):** Kanal und Zugangspunkt der letzten Verbindung bleiben im RTC-Speicher. Nach dem Aufwachen verbindet sich das Gerät direkt, ohne alle Kanäle abzusuchen – das spart pro Runde 1–3 s Funk. Klappt es nicht, sucht der nächste Versuch wie bisher.

### Neu in 1.18.34 – „Nur LoRaWAN“: WLAN wirklich nur zur Einrichtung

- **WLAN aus im Betrieb „Nur LoRaWAN“ (Heltec, Nesso N1):** Bisher blieb das Gerät mit eingetragenem Heim-WLAN dauerhaft verbunden. Es holte die Uhrzeit per NTP, fragte ohne NTP-Antwort alle 5 Min. bei api.machsdir.io nach der Uhrzeit und, ohne Geräteschlüssel, alle paar Sekunden nach der Kopplung. Das kostete Akku und widersprach „WLAN nur zur Einrichtung“.
- Jetzt ist das WLAN nur noch an: in den ersten 10 Min. nach dem Start, 10 Min. nach einem Tastendruck, solange die Weboberfläche benutzt wird oder jemand im Einrichtungs-WLAN hängt. Danach schaltet das Gerät das WLAN ganz ab (Meldung „Nur LoRaWAN: WLAN aus“ auf der seriellen Konsole).
- Ausnahme: Mit eigenem WLAN (Insel-Hotspot oder Repeater) bleibt es an.

### Neu in 1.18.33 – Nesso: LED im Tiefschlaf aus, wenn es sicher geht

- **Grüne LED im Tiefschlaf (Arduino Nesso N1):** Die LED (Ausgang E1 P7, leuchtet bei LOW) braucht im Tiefschlaf dauerhaft ein paar mA. 1.18.27 hatte sie schon einmal abgeschaltet – danach wachte der Nesso nicht mehr auf. 1.18.28 schaltete aber zusätzlich den Wachhund des Ladegeräts (AW32001) ab, der wahrscheinlicher schuld war. Statt zu raten, prüft das Gerät jetzt selbst:
  - Es schläft mit LED aus und merkt sich das vorher im Flash.
  - Wacht es danach vom Zeitgeber auf, hat es geklappt. Nach fünf erfolgreichen Schlafphasen steht das fest, danach wird nichts mehr geschrieben.
  - Startet es stattdessen „frisch“ (Strom war weg), schläft es künftig mit LED an. Einmal die Taste drücken genügt, dann merkt es sich das.
- **Neue Einstellung `nled`** (machsdir.io → Gerät → Einstellungen, nur Nesso): 0 automatisch (Standard, wie oben), 1 immer an, 2 immer aus. Wer wieder auf „automatisch“ stellt, startet die Prüfung neu. Den Stand meldet das Gerät als `nledst` (0 wird geprüft, 1 aus klappt, 2 an nötig).

### Neu in 1.18.32 – Akku hält länger, Ausgänge über LoRaWAN

- **Nesso N1: Display schläft wirklich.** „Aus“ schaltete bisher nur das Bild und das Hintergrundlicht ab. Der
  Display-Treiber (ST7789) lief mit Spannungswandler und Taktgeber weiter, auch die ganze Zeit im Tiefschlaf (mehrere mA).
  Jetzt geht er in den Schlafmodus (0x10, wenige µA), ebenso beim Start einer Messrunde aus dem Tiefschlaf.
- **Kein dauerhaft offenes Einrichtungs-WLAN auf Akku.** Fand ein eingerichtetes Gerät sein WLAN nicht, öffnete es nach
  60 s das Einrichtungs-WLAN „machsdir-…“ und ließ es offen (rund 100 mA), dazu alle 20 s eine WLAN-Suche. Auf Akku
  (Akkubetrieb gewählt oder die Ladestandsanzeige meldet Entladen) oder mit LoRa-Funkstrecke bzw. „nur LoRaWAN“ als Weg
  ins Internet ist es jetzt nur 10 Minuten nach dem Start oder einem Tastendruck offen. Nach 5 Minuten ohne Verbindung
  sucht das Gerät nur noch alle 5 Minuten nach seinem WLAN.
- **LoRaWAN-Tiefschlaf nicht mit Ausgängen.** Im Tiefschlaf fallen Relais und Dimmer ab, und Schaltbefehle kämen nie an.
  Mit Ausgängen bleibt ein LoRaWAN-Gerät deshalb wach.
- **Ausgänge über LoRaWAN schalten.** Jede LoRaWAN-Nachricht (Port 11) enthält jetzt den Zustand der Ausgänge, als
  Eintrag „act“ direkt nach „sys“. Ältere Decoder zeigen ihn als unbekannten Sensor. machsdir.io schaltet über einen
  Downlink (Port 13, Befehl 0x06). Nach dem Schalten bestätigt das Gerät mit der nächsten Nachricht, frühestens nach 15 s.
  LoRaWAN Klasse A: Der Befehl kommt an, sobald das Gerät das nächste Mal sendet.
- LoRaWAN: Ladestand aus der Ladestandsanzeige (Nesso) statt geschätzt aus der Spannung.
- Bericht über WLAN: Strom laut Ladestandsanzeige (`bat.ma`, < 0 = Verbrauch aus dem Akku). machsdir.io zeigt damit, was
  das Gerät gerade braucht.

### Neu in 1.18.31 – Neustart aus der Ferne auch über die LoRa-Funkstrecke

- Geräte, die über die LoRa-Funkstrecke melden (Sender), lassen sich jetzt aus machsdir.io neu starten. Der Empfänger
  meldet die Fähigkeit für Sender ab 1.18.27 und funkt den Befehl im CFG-Rahmen weiter. Der Sender bestätigt ihn wie
  andere Einstellungen und startet nach 4 s neu.
- Nur der **Empfänger** braucht 1.18.31. Sender ab 1.18.27 verstehen den Befehl schon. Sender im Tiefschlaf starten
  beim nächsten Aufwachen neu, wenn sie wieder zuhören.

### Neu in 1.18.30 – Nesso: LED im Tiefschlaf wieder an (Test)

- Nesso N1: Die grüne LED bleibt im Tiefschlaf wieder an wie bis 1.18.26. Seit sie in 1.18.27 aus war, wachte der Nesso
  nicht mehr aus dem Tiefschlaf auf (danach „Strom eingeschaltet“). Vermutung: Ohne die paar mA Last schaltet die
  Versorgung ab. Wach bleibt die LED aus.

### Neu in 1.18.29 – Aktoren über die LoRa-Funkstrecke

- Ein Gerät, das über die Funkstrecke meldet (Sender), funkt seine Aktoren mit den Werten (Art, Zustand, Nummer). Der
  Empfänger meldet sie für ihn an machsdir.io – dort erscheinen sie wie bei einem WLAN-Gerät und lassen sich schalten.
- Schalten: Der Empfänger holt die Befehle für seine Sender mit Aktoren reihum alle 5 s bei machsdir.io ab und funkt sie
  (neuer Rahmentyp ACT). Der Sender schaltet und funkt den Zustand gleich zurück – das ist die Bestätigung. Ohne
  Bestätigung wiederholt der Empfänger höchstens alle 10 s, maximal 8-mal. Impulse älter als 60 s verwirft der Sender.
- Abschalten bei Verbindungsverlust: Beim Sender zählt jeder Rahmen aus dem eigenen Funknetz als Kontakt. Empfänger
  funken spätestens alle 15 Min. – die Abschaltzeit daher auf mindestens 20 Min. stellen.
- Empfänger und Sender brauchen beide 1.18.29.

### Neu in 1.18.28 – Nesso bleibt im Tiefschlaf an

- Nesso N1: Im Akkubetrieb ging er im Tiefschlaf aus und meldete sich nicht mehr. Ursache war vermutlich der Wachhund des
  Ladegeräts AW32001 (ab Werk 160 s): ungefüttert setzt er den Baustein zurück. Er wird jetzt beim Start und vor jedem
  Tiefschlaf abgeschaltet (Register 0x05, Bits 6–5 = 00 – wie in der Arduino-Bibliothek Arduino_Nesso_N1).

### Neu in 1.18.27 – Neustart aus dem Portal, Nesso: Display und LED bleiben aus

- Neustart aus machsdir.io: Knopf „Neu starten“ in der Geräteansicht – das Gerät startet mit seinem nächsten Bericht neu
  (meldet dafür „reboot“ in caps).
- Nesso N1: Das Display bleibt beim Aufwachen aus dem Tiefschlaf aus (blitzte bisher beim Start kurz auf, auch am Kabel).
- Nesso N1: Die grüne LED bleibt aus. Sie leuchtet bei LOW – die Firmware hat sie beim Einschlafen versehentlich
  eingeschaltet, danach blieb sie an und kostete im Tiefschlaf Akku.

### Neu in 1.18.26 – Uhrzeit auch ohne NTP

- Antwortet NTP nicht (z. B. abgeschottete IoT-WLANs, die nur HTTP/HTTPS ins Internet lassen), stellt die Firmware die
  Uhr über den „Date“-Kopf einer einfachen HTTP-Anfrage an den Server (15 s nach dem Verbinden, danach alle 5 Min.).
  Ohne Uhrzeit wartete sie bisher je Verbindung 60 s und pufferte die Messwerte.
- Weboberfläche: „warte auf die Uhrzeit (NTP)“ statt „Fehler -2 · kein WLAN“, wenn genau das der Grund ist.

### Neu in 1.18.25 – Warnung bei wenig Speicher, Display bleibt in Messrunden dunkel

- Weboberfläche: Hat das Board keinen PSRAM, läuft Bluetooth und wird der Speicher knapp (größter freier Block unter
  45 KB, Tiefstwert unter 25 KB oder HTTPS schon am Speicher gescheitert), zeigen „Funk an/aus“ und „Board“ einen
  Hinweis. BTHome oder Funk-Scanner auf einem Board ohne PSRAM einzuschalten, fragt vorher nach.
- Funk-Scanner: Gefundene Geräte werden nicht mehr zwischengespeichert, sondern direkt verarbeitet.
- Board-Infos melden den größten freien Block (`max_kb`).
- Display (Nesso N1, Heltec): Vom Zeitgeber oder einem Melder aus dem Tiefschlaf geweckt, bleibt es dunkel – auch im
  Modus „immer an“ und am Ladekabel. Nur die Taste weckt es in dieser Runde.

### Neu in 1.18.24 – Speicher selbst optimieren, PSRAM automatisch, schwache Boards entfernt

- Bluetooth-Speicher wird automatisch freigegeben, sobald nach dem Start nichts Bluetooth braucht (kein BTHome, kein
  Funk-Scanner, Einrichtung per Handy nicht offen). Für die Einrichtung per Handy die Taste 2–5 s halten: kurzer
  Neustart, danach 2 Minuten offen. Kurz drücken weckt weiter nur das Display, 6 s = Werkseinstellungen.
- PSRAM: ESP32, S2, S3 (Octal), Heltec und C5 werden mit PSRAM-Unterstützung gebaut; die Firmware erkennt beim Start
  selbst, ob welcher verbaut ist. Geht ein Bau mit PSRAM nicht, baut der Workflow das Board automatisch ohne.
- Board-Tabelle der Weboberfläche: PSRAM „genutzt“ und „Bluetooth-Speicher freigegeben“.
- Nicht mehr gebaut: STM32, Arduino Uno/Nano/UNO R4, ESP8266, Pico/Pico 2 ohne W, XIAO nRF52840, ESP32-H2,
  T-SIM7080G-S3 (siehe „Firmwares und Boards“).

### Neu in 1.18.23 – mehr Speicher für TLS, MQTT bleibt verbunden

- Gegen „SSL - Memory allocation failed“ auf ESP32 ohne PSRAM: Ist Bluetooth ganz aus (kein BTHome, kein
  Funk-Scanner, keine Einrichtung per Handy), gibt die Firmware den Bluetooth-Speicher nach dem Start frei – beim
  klassischen ESP32 und beim S3 ein spürbarer Block für TLS. MQTT bleibt immer verbunden (Echtzeit).
- Scheitert TLS trotzdem am Speicher, folgt nach 1,5 s ein zweiter Versuch.
- Board-Tabelle der Weboberfläche zeigt immer eine PSRAM-Zeile – so sieht man, ob die Firmware PSRAM nutzt.

### Neu in 1.18.22 – Funk an/aus mit klaren Schaltern, WLAN-Band

- Weboberfläche, Reiter „Verbindungen“: neue Karte **„Funk an/aus“** ganz oben. Jede Verbindung hat einen Schalter,
  einen Status und einen Link zu ihren Einstellungen: WLAN, WLAN 5 GHz, Bluetooth – Messwerte senden (BTHome),
  Bluetooth – Einrichtung per Handy, Bluetooth – Funk-Scanner, eigenes WLAN, LoRa-Funkstrecke, LoRaWAN.
- Ausschalten speichert sofort (nach Rückfrage, das Gerät startet neu). Einschalten öffnet die Einstellungen, wenn noch
  etwas einzutragen ist (LoRaWAN-Schlüssel, LoRa-Rolle und Region, Hotspot-Passwort).
- WLAN zeigt, ob es nur zur Einrichtung dient (bei „Nur LoRaWAN“ oder Strom „nur Bluetooth“) und welches Band es nutzt.
  LoRa und LoRaWAN schließen sich sichtbar aus (gemeinsamer Funkchip).
- **WLAN-Band** wählbar auf Boards mit 5 GHz (ESP32-C5): automatisch / nur 2,4 GHz / nur 5 GHz.

### Neu in 1.18.21 – Akkubetrieb nur Bluetooth, Nesso-Lagesensor mit Auf/zu, Neustartgrund

**Akkubetrieb „nur Bluetooth“** (Strom → „Akkubetrieb – nur Bluetooth senden“, ESP32-S3/C3/C6 mit Bluetooth):
- Aufwachen, messen, die Werte 1,5 s lang dicht (alle 100 ms) als BTHome senden, schlafen – ohne WLAN und LoRa.
- Ein anderes machsdir.io-Gerät mit Funk-Scanner in Reichweite reicht die Werte an machsdir.io weiter; Home Assistant
  und Shelly-Gateways empfangen sie ebenfalls. Für den Weg über machsdir.io BTHome „offen“ lassen.
- Melder (Tür, Wasser, Bewegung) an weckfähigen Pins wecken sofort. Nach dem Einschalten oder einem Tastendruck
  5 Minuten Weboberfläche über WLAN.
- BTHome enthält jetzt den Akkustand; der Verschlüsselungs-Zähler übersteht Tiefschlaf und Stromausfall.

**Nesso N1 – eingebauter Lagesensor nur bei Bedarf:**
- Einstellung „Eingebauter Lagesensor“ (Gerät → Allgemein, auch in machsdir.io): Aus (Standard) / Lage – nur
  Beschleunigung / Lage und Bewegung – mit Drehrate. Vor jedem Tiefschlaf Ruhemodus (wenige µA statt ~1 mA).
- **Auf/zu-Erkennung** (z. B. Garagentor): „Jetzige Lage als ‚zu‘ merken“ – danach `open` (1 = offen) und `tilt`
  (Abweichung in Grad), Schwelle einstellbar (Standard 30°).
- Grove-5 V auch im LoRaWAN-Tiefschlaf aus (außer mit MH-Z19). Laden wird nur noch eingeschaltet, wenn es aus ist.

**Neustartgrund:** als Chip in der Weboberfläche, im WLAN-Bericht (erste 15 Minuten) und als zusätzliches Byte im
LoRaWAN-Statuspaket. Der Formatter (`public/downloads/fw/lorawan-formatter.js`) zeigt ihn als `reset` – dafür den
Formatter in TTN einmal neu einfügen.

### Neu in 1.18.20 – LoRaWAN-Tiefschlaf im richtigen Takt

- Nach dem Start bleibt das Gerät 5 Minuten wach und geht dann in den LoRaWAN-Tiefschlaf. Die Schlafzeit wurde ab dem
  Einschlafen gerechnet – bis zum nächsten Paket vergingen so bis zu 15 statt 10 Minuten. Jetzt zählt sie ab dem
  letzten Paket.
- Weboberfläche: Mit aktivem LoRaWAN tauchte der Bereich „Funkstrecke“ alle 4 Sekunden kurz auf und verschob die Seite
  („Zucken“) – er bleibt jetzt verborgen.

### Neu in 1.18.19 – LoRaWAN: ein Paket pro Intervall, immer mit Messwerten

- „Nur LoRaWAN“ hat zwei Pakete pro Intervall geschickt (die normale Meldeschleife und die LoRaWAN-Planung) – bei
  10 Min. also etwa alle 5 Min. Jetzt plant nur noch LoRaWAN; Melder-Ereignisse und „Jetzt senden“ gehen weiter sofort.
- Nach einem Start schickt das Gerät ein Statuspaket (Board, Firmware, Intervall, Akku – ohne Messwerte). Die Messwerte
  folgen jetzt gleich danach statt erst nach einem Intervall. Tiefschlaf-Runden senden immer Messwerte; der
  LoRaWAN-Tiefschlaf beginnt erst nach dem ersten Messwert-Paket.
- Sendezeit-Zähler (24 h): zählte ohne Zeitabgleich nicht (zeigte 0,0 s) – behoben.
- „Akkubetrieb“ wirkt bei „Nur LoRaWAN“ als LoRaWAN-Tiefschlaf.
- Tiefschlaf-Runden warten auf den eingebauten Lagesensor des Nesso (bis 6 s; er lädt beim Start etwa 1 s eine Konfiguration).
- Weboberfläche: neuer Bereich **„Allgemein“** unter „Gerät“ mit Name, Messintervall (gilt für alle Wege und Sensoren),
  Strom und Weboberfläche. Die LoRaWAN-Einstellungen zeigen den Status nur beim Öffnen – nichts springt mehr.

### Neu in 1.18.18 – Nesso: Display aus im Tiefschlaf, Lagewerte im Paket

- Der I/O-Expander des Nesso behält seine Ausgänge auch im Tiefschlaf. Die Firmware schaltet vor dem Schlafen jetzt
  Display-Licht und LED ab – bisher leuchtete das Display leer weiter (und kostete Akku).
- Die kurzen Mess-Runden im LoRaWAN-Tiefschlaf laufen ohne Display.

### Neu in 1.18.17 – LoRaWAN: Sendezeit als Tagesbudget

- Die Fair-Use-Grenze von TTN (30 s Sendezeit am Tag) zählt die Firmware jetzt als **Budget der letzten 24 Stunden**
  (24 Stundenfächer, übersteht den Tiefschlaf). Bisher wurde jede Nachricht abgelehnt, die kürzer als der hochgerechnete
  Mindestabstand nach der letzten kam – „Jetzt senden“ ging dadurch oft nicht („Fehler -8 · lorawan: airtime“).
- „Jetzt senden“ geht jetzt, solange noch Sendezeit übrig ist. Automatische Meldungen werden weiter gleichmäßig über den
  Tag verteilt.
- Neuer Haken **„TTN-Sendevorgaben einhalten (30 s Sendezeit am Tag)“** im LoRaWAN-Bereich – abschaltbar für eigene
  Netze (ChirpStack, eigenes Gateway).
- Der LoRaWAN-Status (gesendet, empfangen, Empfang, FCnt, Sendezeit der letzten 24 h, kürzestes Intervall) steht jetzt
  als Tabelle auf der **Übersicht**. Im Einstellungsbereich bleibt nur der Verbindungszustand – das Formular springt nicht mehr.

### Neu in 1.18.16 – Heltec: Funkchip schläft mit

- Vor jedem Tiefschlaf (Akkubetrieb und LoRaWAN-Tiefschlaf) schickt die Firmware den LoRa-Chip SX1262 in den Schlaf
  („SetSleep“). Bisher blieb er im Bereitschaftsmodus und zog rund 0,6 mA – ein Vielfaches des ESP32 im Tiefschlaf.
  Beim nächsten Start wird er wie gewohnt neu eingestellt.

### Neu in 1.18.15 – LoRaWAN: Spreizfaktor und Leistung

- Im LoRaWAN-Bereich der Weboberfläche gibt es jetzt **Reichweite (Spreizfaktor)** – „Automatisch (ADR, empfohlen)“
  oder fest SF7 … SF12 – und **Leistung (dBm)** – „Höchste erlaubte“ oder 14 … 2 dBm an der Antenne. Bisher gab es das
  nur bei der Funkstrecke, die im LoRaWAN-Betrieb ausgeblendet ist.
- Ein fester Spreizfaktor schaltet ADR ab. Die Firmware hält weiter das Sendezeit-Limit ein (TTN: 30 s am Tag) und sendet
  bei hohem SF entsprechend seltener. Die Leistung geht nie über das Erlaubte (EU868: 16 dBm EIRP; Heltec V4 rechnet
  den Verstärker ab).

### Neu in 1.18.14 – Weboberfläche abschaltbar

- Neue Einstellung **Weboberfläche**: „Immer an“ (wie bisher) oder „Nur 10 Minuten nach dem Start oder einem
  Tastendruck“. Danach ist die Seite im Heimnetz zu (Port 80), das Gerät meldet weiter an machsdir.io. Solange jemand
  sie benutzt, bleibt sie offen; im Einrichtungsmodus (eigenes WLAN „machsdir-…“) immer.
- Wieder öffnen: Taste kurz drücken, Gerät neu starten oder auf der Geräteseite in machsdir.io umstellen.

### Neu in 1.18.13 – Nesso N1 lädt den Akku

- Das Ladegerät des Nesso N1 (AW32001) lädt nach dem Start nicht von selbst. Die Firmware schaltet das Laden jetzt ein
  und prüft es jede Minute (der Baustein fällt sonst nach Ablauf seines Wachhunds zurück).
- Weboberfläche: Liefert die Ladestandsanzeige noch keinen Wert (Akku leer), steht dort „Akku: kein Wert – leer? Wird
  jetzt geladen“. Ein leerer Akku braucht am Netzteil etwa eine Stunde.

### Neu in 1.18.12 – Messintervall als Auswahl, CO₂/Feinstaub/GPS seltener messen

- **Messintervall** in der Weboberfläche als Auswahl (30 Sek., 1, 2, 5, 10, 15, 30 Min., 1, 2, 3, 6, 12, 24 Std.).
  Ein früher frei eingetragener Wert bleibt als eigene Option erhalten.
- **CO₂ (SCD4x, MH-Z19), Feinstaub (SDS011, PMS5003) und GPS**: neue Modul-Einstellung „Messen (spart Strom)“ – bei jeder
  Messung oder nur bei jeder 2./3./4./6./12./24. Beispiel: Intervall 5 Min., Feinstaub „jede 12. Messung“ = stündlich.
- Im **Akkubetrieb** wird der Feinstaub-Sensor nur für seine Runde geweckt (Lüfter etwa 30 s einschwingen, dann
  Messwert), CO₂ wartet auf die erste Messung (~5 s), GPS auf eine Position (höchstens 90 s). Vor dem Tiefschlaf gehen
  Lüfter und CO₂-Messung aus. Weckt ein Türkontakt das Gerät, meldet es sofort, ohne auf diese Sensoren zu warten.

### Neu in 1.18.11 – Melder wecken aus dem Tiefschlaf

- Im **Akkubetrieb** wecken Türkontakt, Wassermelder oder Bewegungsmelder das Gerät sofort – bei jedem Wechsel
  (Tür auf **und** zu). Die Meldung ist nach etwa 2–4 s (WLAN-Verbindung) in machsdir.io. Der Pull-up bleibt im Schlaf an.
- Geht an Pins, die im Tiefschlaf wecken können: ESP32 25–27 und 32–39, S2/S3 0–21, C6/Nesso 0–7, C3 0–5. Die
  Weboberfläche zeigt, ob der Melder wecken kann. Bei mehreren Meldern weckt einer (Türkontakt vor Wasser vor Bewegung).

### Neu in 1.18.10 – Strom sparen und Akkubetrieb

Neue Einstellung **Strom** (Weboberfläche des Geräts, aus der Ferne auf der Geräteseite in machsdir.io):

- **Automatisch** (Standard): Ohne Ausgänge schläft der WLAN-Funk zwischen den Paketen (Modem-Sleep, die Verbindung
  bleibt), der Prozessor läuft mit 80 MHz – grob ein Drittel des Stroms. **Mit Ausgängen bleibt alles voll an –
  Schaltbefehle kommen sofort an.**
- **Volle Leistung**: wie bisher.
- **Akkubetrieb**: Tiefschlaf zwischen den Messungen – aufwachen, messen, senden, schlafen. Weboberfläche 5 Minuten nach
  dem Einschalten oder einem Tastendruck (Taste weckt bei ESP32, S2, S3, Heltec). Nicht mit Ausgängen, Funk-Scanner,
  Funkstrecke, LoRaWAN oder eigenem WLAN. Ohne WLAN nach 40 s wieder schlafen, frühestens nach 5 Minuten neuer Versuch.

### Neu in 1.18.9 – Arduino Nesso N1: Display, LoRa, Lagesensor, Akku

- **Farbdisplay** (ST7789, 240 × 135): zeigt dasselbe wie das OLED beim Heltec – Name, WLAN/IP, Status, Funkstrecke,
  Einrichtungscode in Großschrift. Display-Modus (immer an / aus nach Zeit / nur bei Ereignis) in der Weboberfläche.
- **LoRa** über den eingebauten SX1262: Funkstrecke (Sender, Empfänger, Repeater, Automatisch) und LoRaWAN (TTN,
  ChirpStack) sind jetzt auch beim Nesso wählbar. Antennenschalter und Verstärker steuert die Firmware über den I/O-Expander.
- **Eingebauter Lagesensor BMI270**: meldet `bmi270:0` mit Neigung (`pitch`, `roll` in °), Vibration (g, Spitzenwert)
  und Drehung (`rotation`, °/s) – immer aktiv, ohne Modul-Schalter.
- **Eingebauter Akku**: Spannung, Ladestand in % und „lädt“ aus der Ladestandsanzeige BQ27220 (Weboberfläche, Display, machsdir.io).
- Taste **KEY1** wie PRG beim Heltec (kurz: Display wecken, 6 s: Werkseinstellungen).
- Bau: neue Bibliothek **SparkFun BMI270 Arduino Library** (`arduino-cli lib install "SparkFun BMI270 Arduino Library"`).

### Neu in 1.18.8 – MQTT wirklich eingebaut

- Die Bibliothek PubSubClient wird jetzt fest eingebunden. Bisher stand sie hinter `__has_include` – arduino-cli und die
  Arduino IDE binden Bibliotheken aber nur über echte `#include`-Zeilen ein. Dadurch liefen alle bisherigen Builds ohne
  MQTT („Diese Firmware wurde ohne MQTT gebaut“) und holten Schaltbefehle nur per HTTP alle 10 s.
- Selbst bauen: Bibliothek „PubSubClient“ (Nick O'Leary) installieren. Bewusst ohne MQTT: `-DMD_NO_MQTT`.

### Neu in 1.18.7 – Grund, warum kein MQTT

- Läuft MQTT gerade nicht, nennen Weboberfläche und machsdir.io den Grund in Klartext.

### Neu in 1.18.6 – MQTT stabiler, Selbstdiagnose

- Die zweite Verbindung zum Broker von machsdir.io (bei eigenem Broker) meldet sich mit eigener Client-ID (`<gerät>-md`) an.
  Zeigt der „eigene“ Broker in Wahrheit auch auf machsdir.io, werfen sich die beiden Verbindungen nicht mehr gegenseitig hinaus.
- Reißt MQTT ab, verbindet das Gerät sofort neu und holt Befehle eine Minute lang alle 2 s per HTTP (sonst alle 10 s).
  Nach fehlgeschlagenen Anmeldungen wartet es mit Ausgängen höchstens 1 Minute bis zum nächsten Versuch (vorher bis 5 Min.).
- Selbstdiagnose je Verbindung: verbunden seit, Abbrüche, fehlgeschlagene Anmeldungen, letzter Fehler in Klartext –
  in der Weboberfläche (Aktoren) und auf der Geräteseite in machsdir.io (ab Plattform 4.96.5).

### Neu in 1.18.5 – Name überall „machsdir.io“

- Weboberfläche, USB-Meldungen und Display nennen die Plattform jetzt „machsdir.io“. Nur Texte.

### Neu in 1.18.4 – Eigener Broker: Befehle aus machsdir.io trotzdem sofort

- Wer einen **eigenen Broker** eingetragen hat (z. B. für Home Assistant), bekam Befehle aus machsdir.io (Dashboard,
  Regeln, Baustein) bisher nur über die HTTP-Abfrage alle 10 s – machsdir.io schickt seine Befehle an den eigenen Broker
  von machsdir.io, nicht an deinen. Jetzt hält das Gerät (ESP32) zusätzlich eine Verbindung zum Broker von machsdir.io,
  nur für Befehle (`…/set`) und Zustände (`…/state`). Ergebnis: Schalten aus machsdir.io in Bruchteilen einer Sekunde,
  machsdir.io sieht die Bestätigung sofort; Home Assistant läuft unverändert über deinen Broker.
- Weboberfläche (Aktoren): „· Befehle aus machsdir.io sofort (Broker von machsdir.io)“, wenn die zweite Verbindung steht.
- Ist der eigene Broker derselbe wie der von machsdir.io, bleibt es bei einer Verbindung. ESP8266/Pico: unverändert.

### Neu in 1.18.3 – Schaltbefehle sofort: MQTT in eigener Aufgabe

- **ESP32 (alle Varianten):** MQTT läuft in einer eigenen Aufgabe. Bisher wurde der Broker nur in der Hauptschleife
  bedient – während eines HTTPS-Berichts an machsdir.io (TLS-Aufbau 1–3 s, Zeitgrenze 8 s), der WLAN-Suche des
  Funk-Scanners oder Messpausen kamen Schaltbefehle erst danach an (bis zu ~8 s). Jetzt schaltet das Gerät in der
  Regel innerhalb von ~100 ms, auch mit eigenem Broker und Home Assistant.
- Umsetzung: Die Hauptschleife hält eine Sperre und gibt sie nur bei langen Wartezeiten frei (HTTP-Bericht,
  Befehlsabfrage, WLAN-Suche, Messpausen); genau dann bedient die MQTT-Aufgabe den Broker, schaltet, beendet Impulse
  pünktlich und meldet den neuen Zustand. Gemeinsame Daten werden so nie gleichzeitig verändert.
- Pico/ESP8266/STM32 unverändert (eine Schleife, MQTT wie bisher auch in Messpausen).

### Neu in 1.18.2 – Helligkeit: unplausible Werte von APDS-9960-Nachbauten verwerfen

- APDS-9960: Werte nur noch lesen, wenn der Chip eine fertige Messung meldet (Status-Bit AVALID).
- Liegt ein Farbkanal über dem physikalisch möglichen Höchstwert (1025 × 37 = 37925 bei 103 ms Messzeit), wird die
  Messung verworfen statt gemeldet – Nachbauten mit anderer Registerbelegung (z. B. ID 0x93) lieferten sonst
  gleichbleibend um 20.000 lx. Die Rohwerte stehen als Hinweis in der I²C-Suche und im Bericht an machsdir.io.
- Raspberry Pi Pico (ohne WLAN) baut wieder (ha.h außerhalb des WLAN-Blocks, MD_MQTT-Vorgabe).

### Neu in 1.18.1 – Funkstrecke: Spreizfaktor beim Koppeln angleichen

- **Geräte finden sich immer:** Sender, Empfänger und Repeater müssen auf demselben Spreizfaktor (SF) und in derselben
  Region funken – sonst hören sie sich nicht. Die Kopplung („Netz öffnen“ / „Einem Netz beitreten“) läuft jetzt immer
  auf SF9; das beitretende Gerät übernimmt dabei den Spreizfaktor des Netzes und speichert ihn. Danach funken beide
  wieder auf dem Spreizfaktor des Netzes. Die Region muss weiter auf allen Geräten gleich eingestellt sein (Funkrecht).
- **Hinweis in der Weboberfläche** neben „Reichweite (Spreizfaktor)“ und im Einrichtungs-Assistenten.
- **machsdir.io warnt:** Das Gerät meldet seinen Spreizfaktor (`cfg.lsf`); haben Geräte einer Schnittstelle unterschiedliche
  Spreizfaktoren oder Regionen, zeigt machsdir.io das auf der Geräteseite an.
- Kompatibel: Die Antwort der Kopplung trägt den Spreizfaktor als zusätzliches Byte – ältere Geräte ignorieren es.

### Neu in 1.18.0 – Weboberfläche mit Reitern und Home Assistant

- **Aufgeräumte Weboberfläche:** fünf Reiter statt einer langen Seite – *Übersicht* (Messwerte, Schalten),
  *Sensoren & Ausgänge*, *Verbindungen* (WLAN, eigenes WLAN, Bluetooth, LoRa, LoRaWAN – aufklappbar, mit Status),
  *machsdir.io & Smart Home* (machsdir.io, MQTT & Home Assistant, Funk-Scanner) und *Gerät* (Display, Passwörter,
  HTTPS-Prüfung, Board-Infos). Speichern-Leiste immer unten; auf dem Handy lassen sich die Reiter wischen.
- **„Was dieses Board kann“:** In der Übersicht eine Kachel je Funktion – *genutzt*, *verfügbar, aus* oder
  *auf diesem Board nicht verfügbar* (z. B. LoRa auf einem ESP32-C3). Ein Tipp auf die Kachel öffnet die Einstellung.
- **Home Assistant (MQTT Discovery):** Mit eigenem Broker (Reiter *machsdir.io & Smart Home* → MQTT-Broker `host:port`,
  z. B. Mosquitto in Home Assistant) und „Bei Home Assistant anmelden“ erscheint das Gerät von selbst in Home Assistant:
  Messwerte als Sensoren mit Einheit (Temperatur, Feuchte, CO₂, Strom …), Bewegung/Tür als Binärsensor, Relais als
  Schalter, Impuls als Taster, Dimmer als Schieberegler (0–100 %). Benutzer und Passwort für den Broker lassen sich
  eintragen (das Passwort bleibt auf dem Gerät). Ausschalten meldet die Einträge wieder ab. Auch in machsdir.io einstellbar.
  Themen: `md/<token|local>/<gerät>/values`, `…/<ausgang>/ha` (Befehle), `…/<ausgang>/ha_state`, `…/status`.

### Neu in 1.17.0 – Bluetooth mit NimBLE: Einrichtung per Handy und BTHome

- **Schlanker:** Bluetooth läuft mit [NimBLE-Arduino](https://github.com/h2zero/NimBLE-Arduino) statt dem Bluedroid-Stack
  des ESP32-Cores – auf dem klassischen ESP32 rund 50 KB mehr freier Arbeitsspeicher (Funk-Scanner und eigenes WLAN
  passen dann zusammen). Selbst bauen: Bibliothek „NimBLE-Arduino“ 2.x installieren (`-DMD_NO_NIMBLE` = alter Stack).
- **Einrichtung per Handy (Improv über Bluetooth):** WLAN-Daten in Chrome ([improv-wifi.com](https://www.improv-wifi.com))
  oder in Home Assistant eingeben. Offen 5 Minuten nach dem Start, solange kein WLAN eingetragen ist, sonst 2 Minuten
  nach Druck auf die Taste – niemand in Reichweite kann das Gerät heimlich umkonfigurieren.
- **Messwerte als BTHome v2** (aus / offen / verschlüsselt mit AES-CCM): Home Assistant, Shelly-Gateways und
  machsdir.io-Geräte mit Funk-Scanner empfangen Temperatur, Feuchte, Druck, Licht, CO₂, Bewegung, Kontakt … ohne WLAN und
  ohne Kopplung. Den Schlüssel erzeugt das Gerät; er steht nur in der Weboberfläche (Bereich „Bluetooth“).
- **Bluetooth aus, wenn unbenutzt:** kein Scanner, kein BTHome, Einrichtung vorbei → Stack wird freigegeben.
- Beides auch in machsdir.io einstellbar (Geräte & Einstellungen → Bluetooth); Boards ohne Bluetooth zeigen
  „nicht verfügbar“. Funk-Scanner nutzt ebenfalls NimBLE.

### Neu in 1.16.0 – WLAN und eigenes WLAN aus machsdir.io

In machsdir.io (Schnittstellen → Geräte & Einstellungen) lassen sich jetzt auch einstellen:

- **Eigenes WLAN:** Betriebsart (aus, Insel-Hotspot, Repeater), Name und Passwort. Kann das Board keinen Repeater,
  ist die Option gesperrt („auf diesem Board nicht verfügbar“).
- **2. und 3. WLAN** mit Passwort. Das gerade genutzte WLAN lässt sich aus der Ferne nicht ändern – sonst könnte das
  Gerät die Verbindung verlieren. Feld leeren = WLAN entfernen.
- **Passwörter nur schreiben:** Sie gehen nur über HTTPS mit Zertifikatsprüfung ans Gerät, werden nie zurückgemeldet
  und von machsdir.io gelöscht, sobald das Gerät sie übernommen hat. Nie über die LoRa-Funkstrecke.
- **Nur am Gerät:** Geräteschlüssel, Server, Haupt-WLAN, Zertifikatsprüfung und die Passwörter von Weboberfläche und
  Einrichtungs-WLAN – damit niemand über ein fremdes machsdir.io-Konto das Gerät übernehmen kann.

### Neu in 1.15.1 – weniger Speicherbedarf

Klassischer ESP32 mit Funk-Scanner (Bluetooth) stürzte nach dem Verbinden ab – der Arbeitsspeicher war aufgebraucht.

- Für machsdir.io lädt das Gerät nur die zwei Let's-Encrypt-Wurzeln statt aller neun (spart beim Verbindungsaufbau
  gut 10 KB). Klappt die Prüfung damit nicht, nimmt es ab dann alle eingebauten.
- Eigenes WLAN (Insel/Repeater) startet nur mit genug freiem Speicher (~60 KB) – sonst Hinweis in der Weboberfläche
  statt Absturz. Ohne PSRAM (ESP32, C3, C6) höchstens 3 Geräte am Repeater.
- Board-Infos: freier Arbeitsspeicher und Tiefstwert seit dem Start; machsdir.io warnt unter 20 KB.

### Neu in 1.15.0 – Eigenes WLAN: Insel-Hotspot und Repeater

Weboberfläche → **Eigenes WLAN (Hotspot)**, drei Betriebsarten:

- **Aus** (Standard).
- **Insel-Hotspot:** Das Gerät macht dauerhaft ein eigenes WLAN auf (WPA2, Passwort ab 8 Zeichen). Mit dem Handy
  verbinden – die Weboberfläche mit Werten und Schaltern öffnet sich von selbst, auch ganz ohne Router.
  Für Gartenhaus, Wohnmobil, Boot oder Baustelle. Alle Boards mit WLAN.
- **Repeater:** Andere Geräte verbinden sich mit diesem WLAN und kommen über das Gerät ins Internet (NAPT) –
  bis 6 Geräte, wenige Mbit/s, gedacht für Sensoren. Passwort ab 12 Zeichen. Läuft, solange das Gerät selbst per
  WLAN oder LAN verbunden ist, auf dem Kanal des Routers; braucht Dauerstrom. Auf den anderen Geräten das
  Repeater-WLAN als 2. oder 3. WLAN eintragen. Nur ESP32-Familie (ESP-IDF ≥ 5.1 mit NAPT).
  Hinweis: Geräte im Repeater-WLAN sind im Heimnetz wie im normalen WLAN – Passwort nur für eigene Geräte.
- Kann ein Board eine Betriebsart nicht, steht sie als „auf diesem Board nicht verfügbar“ in der Auswahl.
- machsdir.io zeigt am Repeater, welche Geräte darüber verbunden sind, und am Gerät „Verbunden über Repeater …“
  (Geräte fragen dazu `http://192.168.4.1/api/hsid` – nur der Gerätename).

### Neu in 1.14.0 – Zertifikat immer prüfen

- **HTTPS und MQTT mit Zertifikatsprüfung, auch im eigenen WLAN** (vorher nur in offenen WLANs). Ohne Prüfung könnte
  jemand im Netz (gekaperter Router, fremdes Gerät) den Geräteschlüssel mitlesen oder mit gefälschten Antworten Aktoren
  schalten. Gilt für Berichte, Aktoren-Abfrage, Einrichtungscode und MQTT.
- **Eingebaute Wurzelzertifikate** (`common/roots.h`): Let's Encrypt ISRG X1/X2, DigiCert G2/G3, Google Trust Services
  R1/R4, Sectigo USERTrust RSA/ECC, Amazon Root CA 1 – passt für machsdir.io und die meisten eigenen Server und Broker.
- **Eigener Server/Broker mit anderem Zertifikat** (z. B. selbst signiert): Weboberfläche → machsdir.io → Sicherheit (HTTPS)
  → eigenes Wurzelzertifikat (PEM) eintragen; gilt zusätzlich zu den eingebauten. Prüfung ausschalten geht nur dort oder
  über USB (`{"tlsoff":true}`), **nie aus der Ferne**; in offenen WLANs wird immer geprüft.
- **Uhrzeit:** Nach dem Verbinden wartet das Gerät bis zu 60 s auf NTP und puffert so lange die Messungen.
- **Fehler sichtbar:** Die Weboberfläche zeigt den TLS-Fehler (z. B. `TLS: X509 - Certificate verification failed`).
  machsdir.io zeigt in den Board-Infos, ob geprüft wird, und warnt bei „aus“.
- **machsdir-esp8266 1.3:** prüft mit Let's Encrypt (wenig Speicher) und holt die Uhrzeit per NTP.
  Mobilfunk (T-SIM7080G): TLS läuft im Modem, dort noch ohne Prüfung. LAN-Boards und UNO R4 WiFi prüften schon.
- Board-Infos: Neustart über USB (z. B. nach dem Flashen) wird als solcher angezeigt.

### Neu in 1.13.0 und machsdir-stm32 1.2 – Board-Infos

- **Was kann das Board?** Die Firmware liest aus, was der Chip und das Board mitbringen, und zeigt es in der
  Weboberfläche im neuen Abschnitt „Board“: Chip und Revision, Kerne und Takt, Flash, PSRAM, Arbeitsspeicher,
  Software-Basis (ESP-IDF), Grund des letzten Neustarts (z. B. Absturz, Watchdog, Spannungseinbruch) und die MAC-Adresse.
- **Schnittstellen:** WLAN 2,4 GHz, WLAN 6, WLAN 5 GHz (C5), Bluetooth LE, Bluetooth Classic (ESP32), Thread/Zigbee
  (802.15.4: C6, H2, C5, nRF52840), USB (direkt am Chip oder über Wandler-Chip), LAN, LoRa/LoRaWAN, LTE-M/NB-IoT.
  Grün = nutzt die Firmware, grau = vorhanden, aber nicht genutzt.
- **An machsdir.io:** beim ersten Bericht nach dem Start und danach alle 6 Stunden (Feld `"hw"`, ohne MAC-Adresse).
  machsdir.io zeigt die Infos unter Schnittstellen → Geräte & Einstellungen. Über die LoRa-Funkstrecke wird nichts
  zusätzlich gesendet.
- Gemeinsame Datei `common/hwinfo.h` (ESP32-Familie, ESP8266, RP2040/RP2350, nRF52, Renesas RA4M1, STM32).
  machsdir-stm32: alle Varianten außer der Blue Pill (Flash voll).

### Neu in 1.12.3

- **Einstellungen für Funk-Sender kommen zuverlässig an:** Der Empfänger merkt sich Änderungen aus machsdir.io und schickt
  sie nach jedem Rahmen des Senders erneut (bis zu 6-mal), bis der Sender sie bestätigt. Vorher ging der Rahmen nur
  einmal je Bericht raus – verpasste ihn der Sender, blieb die Änderung „unterwegs“.

### Neu in machsdir-stm32 1.1.1 und beim Bauen

- **Black Pill F401/F411:** baut wieder – das ESP-Modul (AT-Firmware) hängt an `Serial2` (USART2, PA2/PA3).
  Angelegt wird sie über `build_opt.h` im Sketch-Ordner (`-DENABLE_HWSERIAL2`); der STM32-Core legt sie sonst nicht an.
- **Blue Pill F103C8:** gebaut für 128 KB Flash (viele C8 haben das). In 64 KB passt die Firmware nicht.
- **ESP32-C5/H2:** gebaut mit ESP32-Core 3.3.5. Ab Core 4.0 gibt es `BLEDevice.h` nicht mehr (neue BLE-Schnittstelle).
  Der Funk-Scanner nutzt auf dem C5 NimBLE – die Adressart heißt dort `BLE_ADDR_PUBLIC` statt `BLE_ADDR_TYPE_PUBLIC` (scan.h).

### Neu in 1.12.2

- **Zustand sofort in machsdir.io, auch mit MQTT:** Wird am Gerät geschaltet (Weboberfläche, Taste) oder schaltet die
  Sicherheitsabschaltung, meldet das Gerät den neuen Zustand zusätzlich direkt an machsdir.io – sichtbar nach ~2 s statt
  bis zu einer Minute. Mit eigenem Broker gilt das für jede Änderung.
- **Befehle kommen auch an, wenn machsdir.io den Broker nicht erreicht:** Mit dem Broker von machsdir.io fragt das Gerät
  trotzdem jede Minute per HTTP nach (ohne MQTT weiter alle 10 s).

### Neu in 1.12.1

- **Schneller schalten per MQTT:** Während das Gerät auf Sensoren wartet (DS18B20, DHT, BME680, AHT), nimmt es
  Schaltbefehle trotzdem sofort an – vorher konnten sie bis zu ~2 s liegen bleiben.
- **Eigener MQTT-Broker:** Befehle aus machsdir.io (Regeln, Dashboard) kommen jetzt auch dann nach höchstens ~10 s an.
  Vorher fragte das Gerät mit eigenem Broker nicht mehr bei machsdir.io nach – Befehle kamen erst mit dem nächsten Bericht.
- **LoRa-Funkstrecke:** Sender melden ihre Firmware-Version mit (im HELLO alle 15 Min.) – machsdir.io zeigt dann auch
  bei Funk-Geräten an, wenn ein Update vorliegt. Ältere Sender (vor 1.12.1) erscheinen als „machsdir-node/lora“ mit Update-Hinweis.
- **Raspberry Pi Pico:** baut wieder (WLAN-Suche mit `scanNetworks()` ohne Zusatzparameter).

### Neu in 1.12.0 – LoRaWAN

Heltec WiFi LoRa 32 V3/V4 können jetzt auch als **LoRaWAN-Gerät** laufen (The Things Network, ChirpStack oder jedes
andere LoRaWAN-Netz mit Gateway in Reichweite). Die Firmware lässt sich damit auch **nur für LoRaWAN** nutzen –
ganz ohne WLAN und ohne machsdir.io.

- **Drei Betriebsarten** (Weboberfläche → „LoRaWAN“): *Aus* · *Nur LoRaWAN* (WLAN nur zur Einrichtung) ·
  *WLAN mit Ersatzweg* (normal über WLAN, bei Ausfall über LoRaWAN). Die LoRa-Funkstrecke ist dabei aus – es gibt nur ein Funkmodul.
- **OTAA, LoRaWAN 1.0.4.** DevEUI wird aus der Chipnummer gebildet, AppKey erzeugt das Gerät selbst („Neu erzeugen“).
  JoinEUI frei wählbar (leer = 0000000000000000). Regionen EU868, UK868, US915, CA915, AU915, IN865.
- **Akku-Betrieb:** Bei „Nur LoRaWAN“ optional Tiefschlaf zwischen den Messungen. Sitzung bleibt im RTC-Speicher,
  kein erneutes Anmelden nach dem Aufwachen. Weboberfläche 5 Min. nach dem Einschalten bzw. nach Drücken von PRG.
- **Fair Use:** Das Gerät misst die Sendezeit und verlängert das Intervall, damit 30 s pro Tag (TTN) nicht überschritten werden.
  Lange Datensätze werden auf mehrere Nachrichten verteilt.
- **Downlinks (Port 13):** Intervall setzen, Ausgang (Relais/Dimmer) schalten, Status anfordern, Messwerte senden, Neustart.
- **Datenformat machsdir.io v1 (MDP):** Port 11 Messwerte, Port 12 Status. Kompakt, mit Typ- und Feldnummern, ohne festes Schema –
  neue Sensoren brauchen keine neue Firmware auf der Gegenseite.
- **Formatter für TTN/ChirpStack:** [`public/downloads/fw/lorawan-formatter.js`](public/downloads/fw/lorawan-formatter.js)
  (`decodeUplink`, `encodeDownlink`, `decodeDownlink`). In TTN unter *Payload formatters → Uplink/Downlink → Custom JavaScript* einfügen.
  Mit machsdir.io ist kein Formatter nötig – die TTN-/ChirpStack-Schnittstelle entschlüsselt die Daten selbst und ordnet sie
  demselben Gerät zu wie über WLAN.

**TTN einrichten:** End device manuell anlegen → Frequency plan passend zur Region (EU: „Europe 863-870 MHz (SF9 for RX2 – recommended)“) →
LoRaWAN 1.0.4, Regional Parameters RP002-1.0.3 → DevEUI, JoinEUI und AppKey aus der Weboberfläche eintragen → im Gerät „Jetzt anmelden“.

Beispiel (Port 11, Hex) und Ergebnis des Formatters:

```
01 01 90 02 2b 10 52 0e 23 0f ac 02 90 03 01 22 08 59 02 21 01 e5 03 32 01 8b cd …

{ "battery": 82, "voltage": 4.012, "temperature": 21.37, "humidity": 48.5, "pressure": 1013.25,
  "sensors": { "bme280:#90": { "temperature": 21.37, "humidity": 48.5, "pressure": 1013.25 }, … } }
```

Downlink mit `encodeDownlink`: `{ "interval": 900 }` · `{ "act": [ { "key": "relais1", "value": 1 } ] }` · `{ "status": true }` · `{ "restart": true }`.

> Class A: Ein Downlink kommt erst nach der nächsten Meldung des Geräts an. Im Tiefschlaf gehen Ausgänge nicht.

### Neu in 1.11.5

- **Update-Hinweis in der Weboberfläche:** Meldet machsdir.io eine neuere Firmware, zeigt das Gerät „Firmware x.y.z ist verfügbar“
  mit dem Knopf „In machsdir.io aktualisieren“ – er öffnet die Installationsseite mit vorausgewähltem Board und Betriebsart.
  (Das Aktualisieren selbst läuft weiter per USB im Browser; Einstellungen bleiben erhalten.)

### Neu in 1.11.4

- Helligkeit: neu **VEML7700/VEML6030** auf 0x10 (`veml7700:0`); VEML6075 (UV) wird erkannt und als „keine Helligkeit“ gemeldet.
- Erkennung auf 0x39/0x49 sicherer: erst ID-Register lesen, dann zuordnen. Ein APDS-Chip wird nicht mehr fälschlich
  als TSL2561 erkannt (Folge war dauerhaft 0 lx). Unbekannte IDs werden angezeigt statt geraten.
- APDS-9960: bei LED-Licht Schätzung aus dem Klarkanal, wenn die Farbformel 0 ergibt.
- Die Weboberfläche zeigt den erkannten Chip mit Adresse und ID-Bytes, z. B. „TSL2561 (0x39, ID 00/50) gefunden“.
- **I²C-Suche bewertet jede Adresse:** aktiv · „erkannt, Modul aus“ mit Knopf zum Einschalten · „Modul an, Chip nicht erkannt“ ·
  „Unbekannter Sensor“. Ohne eingeschaltetes I²C-Modul lässt sich auf Wunsch trotzdem suchen.
- Das Gerät meldet den I²C-Bus beim ersten Bericht und alle 6 Stunden an machsdir.io (Adressen, eingeschaltete I²C-Module,
  Diagnose; nur über WLAN und nur, wenn ein I²C-Modul an ist). machsdir.io zeigt daraus unbekannte und ungenutzte Sensoren.

### Neu in 1.11.3

- Helligkeit: Erkennung auf 0x39/0x49 robuster – TSL2561 auch als Nachbau (Steuerregister statt ID), dazu
  **APDS-9930/TSL2572** (`apds9930:0`). Wird ein Chip nicht erkannt, zeigt die Weboberfläche Adresse und ID-Bytes an.

### Neu in 1.11.2

- Modul „Helligkeit“ erkennt neben dem BH1750 (0x23/0x5C) auch **TSL2561** (0x39/0x49) und **APDS-9960** (0x39) automatisch –
  viele als „Lichtsensor“ verkaufte Platinen tragen einen dieser Chips. Messwert als `tsl2561:0` bzw. `apds9960:0` (lx).
- Die I²C-Suche in der Weboberfläche benennt 0x39 und 0x49.

### Neu in 1.11.1

- Funk-Region (Funkstandard) lässt sich auch in machsdir.io unter Schnittstellen → Gerät einstellen (nur über WLAN).
- Hinweis zum offenen Geräte-WLAN klarer; Region ohne Bestätigungs-Häkchen, der Hinweis zum Funkrecht bleibt.

### Neu in 1.11.0

- **Einrichtungs-Assistent** beim ersten Aufruf der Weboberfläche (Geräte-WLAN absichern → WLAN → machsdir.io → Module/Funk).
  Das Geräte-WLAN `machsdir-XXXX` bekommt dabei **automatisch ein Passwort**. Bestehende Geräte mit offenem Geräte-WLAN
  zeigen „Mit Passwort absichern“.
- **Funkstrecke (Heltec):** „Jetzt senden“ und die Statuszeile nutzen den aktiven Weg (per Funk / über WLAN);
  „Automatisch“ ohne eingetragenes WLAN funkt sofort. Kurznachrichten eingeklappt.
- **Funkrecht:** Hinweis bei der Region. Die Region muss dem Land des Betriebs entsprechen – eine
  falsche Einstellung kann als Ordnungswidrigkeit oder Straftat verfolgt werden.
- **I²C-Fehlersuche:** „I²C-Bus durchsuchen“ zeigt alle Adressen; fehlende Sensoren werden alle 30 s erneut gesucht,
  der BH1750 nach Aussetzern neu gestartet.

### Neu in 1.10.0

- **Abschalten bei Verbindungsverlust (je Ausgang):** Für Relais und Dimmer lässt sich eine Frist in Minuten
  einstellen (1–1440). Hat das Gerät so lange keinen Kontakt zu machsdir.io (Bericht, Abfrage oder MQTT) und wurde der
  Ausgang auch nicht am Gerät selbst geschaltet, geht er in den sicheren Zustand „aus“ bzw. 0 % – und bleibt aus,
  bis ein neuer Befehl kommt, auch wenn die Verbindung zurückkehrt.
- Weboberfläche: neues Feld „Aus nach … Minuten ohne Verbindung“ je Ausgang, Anzeige „aus – Verbindung verloren“.
- Bericht an machsdir.io enthält die Frist (`fs`) und den Zustand (`tripped`); machsdir.io zeigt beides beim Ausgang an.

</details>
<!-- aeltere-versionen:end -->

## Ausgänge (Aktoren)

Ausgänge werden in der Weboberfläche unter **„Ausgänge einrichten“** angelegt oder in der Einstellung `acts`
(eine Zeile, Einträge mit `;` getrennt):

```
name:art:pin[:umgekehrt[:ms[:abschalten]]]
```

| Feld | Bedeutung |
|---|---|
| `name` | a–z, 0–9, `_`, höchstens 24 Zeichen |
| `art` | `relay` (an/aus), `pulse` (kurzer Impuls, z. B. Tor), `pwm` (Dimmer 0–100 %) |
| `pin` | GPIO-Nummer |
| `umgekehrt` | `1` für Relaisplatinen, die bei LOW schalten |
| `ms` | Impulsdauer (nur `pulse`, 50–30000) |
| `abschalten` | Minuten ohne Verbindung bis zum sicheren Aus (ab 1.10, `0` = aus, nicht für `pulse`) |

Beispiele:

```
licht:relay:26                 Relais an GPIO 26
tor:pulse:27:0:800             Impuls 800 ms (z. B. Garagentor-Taster)
luefter:pwm:25                 Dimmer/PWM 0–100 %
heizung:relay:26:0:0:30        Relais, aus nach 30 Minuten ohne Kontakt zu machsdir.io
```

Was die Firmware selbst für die Sicherheit tut:

- Nach dem Einschalten sind alle Ausgänge aus, bis ein Befehl kommt.
- Impulse werden nur ausgeführt, wenn sie höchstens 60 Sekunden alt sind.
- Ab 1.10: Abschalten bei Verbindungsverlust (siehe oben).

Auf der Server-Seite schaltet machsdir.io erst, nachdem der Kontoinhaber die Sicherheitshinweise einmalig bestätigt hat,
und begrenzt die Befehle auf 30 je Ausgang und Minute.

## Ohne Cloud steuern

- **Weboberfläche des Geräts** im eigenen Netz (`http://<IP-Adresse>/`): Ausgänge schalten, Werte ansehen,
  Einstellungen ändern – auch wenn machsdir.io nicht erreichbar ist. Mit eigenem Passwort schützbar.
- **Eigener MQTT-Broker:** in der Weboberfläche „MQTT-Broker“ auf `host:port` stellen (z. B. für Home Assistant oder
  Node-RED im eigenen Netz). `auto` = wie von machsdir.io vorgegeben, `off` = nur HTTP (neue Befehle alle 10 s).
- **LoRaWAN (ab 1.12.0):** Ausgänge, Intervall, Status und Neustart per Downlink auf Port 13 – aus TTN/ChirpStack
  (mit `encodeDownlink` aus dem Formatter) oder aus machsdir.io.

## Aufbau des Repositorys

```
.github/workflows/firmware.yml   Baut alle Firmwares (GitHub Actions)
public/downloads/fw/             Manifeste für „Im Browser installieren“ (ESP Web Tools), LoRaWAN-Formatter
tools/firmware/common/           Gemeinsame Dateien – hier ändern!
tools/firmware/machsdir-node/    Sketch ESP32 / Heltec / Pico W (Kopien aus common/)
tools/dev/sync-firmware.sh       Kopiert common/ in die Sketch-Ordner
```

> **Gemeinsame Dateien immer in `tools/firmware/common/` ändern.** Arduino kompiliert nur Dateien im Sketch-Ordner,
> deshalb liegen dort Kopien. `tools/dev/sync-firmware.sh` (läuft auch im Workflow) überschreibt die Kopien mit
> dem Stand aus `common/` – eine Änderung nur im Sketch-Ordner geht beim Bauen verloren.

Die Firmware-Version steht im Sketch, z. B. in `machsdir-node.ino`:

```cpp
static const char* FW = "machsdir-node/1.12.3";
```

Der Workflow liest sie von dort und schreibt sie in die Manifeste.

## Bauen mit GitHub Actions

Der Workflow **„Firmware“** startet bei jedem Push auf `tools/firmware/**` oder `.github/workflows/firmware.yml`
und lässt sich unter **Actions → Firmware → Run workflow** auch von Hand starten.

1. Änderungen pushen (gemeinsame Dateien in `common/`, Version im Sketch erhöhen).
2. Warten, bis der Lauf grün ist. Einzelne Boards (Pico W, C5, P4) dürfen scheitern, ohne den Lauf abzubrechen;
   fehlen ESP32 oder Heltec, schlägt er fehl. Geht ein Bau mit PSRAM nicht, baut der Workflow das Board ohne.
3. Das Artefakt **`machsdir-firmware`** herunterladen. Es enthält:
   - `machsdir-node-*.bin` – zusammengeführte Abbilder für ESP Web Tools, dazu `boot_app0.bin`
   - `machsdir-node-*.uf2` – Raspberry Pi Pico W / Pico 2 W
   - `manifest-node-*.json` mit der gebauten Version, `SHA256SUMS.txt`
4. Den Inhalt nach `public/downloads/fw/` auf den Server kopieren.

Optionale Boards (Pico W, C5, P4) brechen den Lauf nicht ab: Scheitert eins, steht unter
*Annotations* eine Warnung „… nicht gebaut“ mit der ersten Compiler-Meldung (Datei:Zeile). Rot wird der Lauf nur,
wenn ESP32 oder Heltec nicht gebaut werden. Manifeste nicht gebauter Boards fehlen im Artefakt – auf dem Server bleibt
dann der bisherige Stand.

Verwendete Versionen (alle im Workflow festgelegt): ESP32-Core 3.2.0 (C5: 3.3.5), arduino-pico 6.5.0; RadioLib 7.7.1,
ArduinoJson 7.4.3, OneWire 2.3.8, DallasTemperature 4.0.3, VL53L0X/VL53L1X 1.3.1, PubSubClient 2.8,
NimBLE-Arduino 2.6.0, SparkFun BMI270 (Nesso N1).

Jedes Firmware-Paket enthält `BUILD-INFO.txt` (Git-Commit und tatsächlich gebaute Versionen – gibt es eine festgelegte
Version nicht mehr, nimmt der Bau die neueste und warnt) sowie im Ordner `licenses/` die Lizenztexte aller Bibliotheken
und Cores (vor dem Aufräumen gesichert, `tools/dev/ci-licenses.sh`). Damit lässt sich jede Firmware mit genau diesem
Stand neu bauen – auch mit geänderten LGPL-Bibliotheken.

## Selbst bauen mit arduino-cli

```bash
# Kopien aktualisieren
bash tools/dev/sync-firmware.sh

# ESP32-Core und Bibliotheken
URL=https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core install esp32:esp32@3.2.0 --additional-urls "$URL"
arduino-cli lib install "RadioLib@7.7.1" "ArduinoJson@7.4.3" "OneWire@2.3.8" \
  "DallasTemperature@4.0.3" "VL53L0X@1.3.1" "VL53L1X@1.3.1" "PubSubClient@2.8" "NimBLE-Arduino@2.6.0"

# Beispiel: ESP32-S3
arduino-cli compile --fqbn "esp32:esp32:esp32s3:CDCOnBoot=cdc,PartitionScheme=huge_app" \
  --export-binaries --output-dir out/node-s3 tools/firmware/machsdir-node

# Beispiel: Heltec V3/V4
arduino-cli compile --fqbn "esp32:esp32:esp32s3:CDCOnBoot=cdc,FlashSize=8M,PartitionScheme=default_8MB" \
  --build-property compiler.cpp.extra_flags=-DMD_HELTEC \
  --export-binaries --output-dir out/node-heltec tools/firmware/machsdir-node
```

Weitere Boards und Schalter (`-DMD_POE`, `-DMD_WT32`, `-DMD_NANO_ESP32`, `-DMD_NESSO`, `-DMD_TSIM`, …) stehen in
`.github/workflows/firmware.yml`. In der Arduino IDE genügt es, den Sketch-Ordner zu öffnen – vorher
`sync-firmware.sh` ausführen.

## Sicherheit und Abgrenzung

> **Schaltpläne prüfen:** Schaltpläne, Anschluss- und Teilelisten (auf machsdir.io und in diesem Repository) werden
> automatisch erzeugt bzw. sind Beispiele und können Fehler enthalten. Prüfe sie vor dem Anschließen selbst anhand der
> Datenblätter von Board und Bauteilen – vor allem Pinbelegung, Versorgungsspannung (3,3 V oder 5 V), Polarität und
> Stromaufnahme. Der Nachbau erfolgt auf eigene Verantwortung.

- **Nicht für sicherheitskritische Anwendungen:** kein Personenschutz, kein Brandschutz, keine medizinischen Geräte,
  keine Türen und Tore ohne eigene Sicherung (Lichtschranke, Endschalter, Kraftbegrenzung).
- **Netzspannung (230 V)** nur durch eine Elektrofachkraft. Für Versuche Kleinspannung (5–24 V) verwenden.
- **Schutzeinrichtungen** (Überhitzungsschutz, Endschalter, NOT-AUS) müssen unabhängig von machsdir.io wirken.
- Befehle laufen über das Internet und können **verzögert ankommen oder ausbleiben**.
- machsdir.io ist ein Online-Dienst. Es wird keine Hardware verkauft und es werden keine Geräte gebaut; für Auswahl,
  Aufbau, Anschluss und Betrieb ist der Nutzer verantwortlich.
- Dienste Dritter, die das Gerät nutzen kann (z. B. eigene MQTT-Broker, LoRaWAN-Netze, Mobilfunk-Anbieter), sind
  nicht Teil des Angebots von machsdir.io; dort gelten deren Bedingungen und Kosten.

Ausführlich in [`tools/firmware/HINWEISE.txt`](tools/firmware/HINWEISE.txt).

## Lizenz

MIT License – Copyright (c) 2026 Joachim Sicker – machsdir.io.
Die Software wird ohne Gewährleistung bereitgestellt; Einzelheiten in [`tools/firmware/LICENSE`](tools/firmware/LICENSE).

**Weitergabe:** Nutzen, Ändern und Weitergeben sind erlaubt – auch kommerziell. Bei jeder Weitergabe, auch veränderter
Fassungen, müssen der Urheberrechtsvermerk „Copyright (c) 2026 Joachim Sicker – machsdir.io“ und der Lizenztext
beiliegen. Bitte entferne dabei auch die Hinweise auf machsdir.io in den Quelldateien nicht – so finden andere den
Ursprung, die Sicherheitshinweise und neue Versionen.

Verwendete Software Dritter und deren Lizenzen: [`THIRD-PARTY-NOTICES.md`](THIRD-PARTY-NOTICES.md).

**Fertige Firmware-Dateien:** Sie enthalten neben dem eigenen Code die Arduino-Cores und Bibliotheken der jeweiligen
Boards (u. a. LGPL-2.1/3.0, MIT, BSD). Weil der gesamte Quellcode und der Bau-Workflow hier öffentlich sind, lässt sich
jede Firmware mit geänderten Bibliotheken neu bauen. **Ausnahme GPL-3.0:** Die Dateien für Nucleo-F429ZI und F767ZI
(Ethernet mit HTTPS) binden SSLClient (GPL-3.0) ein und werden deshalb als Gesamtwerk unter der GPL-3.0 weitergegeben;
der Quellcode in diesem Repository bleibt MIT. Die ESP32- und nRF52-Dateien enthalten außerdem Treiber der
Chiphersteller (Espressif, Nordic), die nur für deren Chips weitergegeben werden dürfen. Der Workflow legt
`THIRD-PARTY-NOTICES.md`, `LICENSE.txt` und die Lizenztexte aller Bibliotheken (`licenses/`) jedem Firmware-Paket bei.
