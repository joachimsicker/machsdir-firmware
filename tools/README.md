# machsdir.io – Werkzeuge

Firmware, Programme und Hilfsskripte rund um [machsdir.io](https://machsdir.io). Alles in diesem Ordner steht unter der
**MIT-Lizenz** (siehe `LICENSE` im jeweiligen Unterordner); verwendete Software Dritter steht in `THIRD-PARTY-NOTICES.md`.
Bei Weitergabe – auch veränderter Fassungen – bitte den Hinweis auf machsdir.io erhalten.

| Ordner | Inhalt |
|---|---|
| [`firmware/`](firmware/) | Firmware für eigene Geräte: `machsdir-node` – eine Firmware für die ESP32-Familie (ESP32, S2, S3, C3, C5, C6), Heltec WiFi LoRa 32 V3/V4, Arduino Nano ESP32, Arduino Nesso N1, Olimex ESP32-POE-ISO, WT32-ETH01 und Raspberry Pi Pico W / Pico 2 W. Gemeinsame Dateien liegen in `firmware/common/`. STM32, Arduino Uno/Nano/UNO R4, ESP8266, Pico ohne W, XIAO nRF52840, ESP32-H2 und T-SIM7080G werden nicht mehr unterstützt (ältere Stände in der Git-Historie). |
| [`cli/`](cli/) | Kommandozeile `machsdir` (Go): Bausteine lesen und schreiben, Funk-Scanner, Gerätebrücke, Raspberry Pi als Sensor. Grundlage der .deb-Pakete und der Programme für Windows und macOS. |
| [`deb/`](deb/) | Paketbau für Debian, Ubuntu und Raspberry Pi OS (Dienste `machsdir-scan`, `machsdir-bridge`, `machsdir-sensor`) und die signierte Paketquelle. |
| [`chrome-extension/`](chrome-extension/) | Chrome-Erweiterung: Benachrichtigungen, Werte im Blick, „An machsdir.io senden“. |
| [`android/`](android/) | Android-App „machsdir.io Scanner“ (Kotlin): meldet Bluetooth-Geräte in der Nähe an eine Schnittstelle „Funk-Scanner“. |
| [`dev/sync-firmware.sh`](dev/sync-firmware.sh) | Kopiert die gemeinsamen Firmware-Dateien aus `firmware/common/` in die Sketch-Ordner (läuft auch im Bau-Workflow). |

## Bauen

- **Firmware:** GitHub Actions → Workflow „Firmware“ (startet bei jeder Änderung unter `tools/firmware/`). Selbst bauen mit
  `arduino-cli` – siehe README im Hauptordner.
- **Kommandozeile:** `cd tools/cli && go build -o machsdir.io .` – Lizenztexte mit `machsdir license`.
- **.deb-Pakete:** `tools/deb/build.sh` (signiert die Paketquelle, wenn der private Schlüssel vorhanden ist).
- **Android-App:** GitHub Actions → Workflow „Android-App“, Ergebnis im Artefakt `machsdir-scanner-apk`.

## Sicherheit

Steuern von Geräten (Relais, Impuls, Dimmer) ist experimentell und nicht für sicherheitskritische Anwendungen gedacht.
Bitte vor dem Einsatz `firmware/HINWEISE.txt` lesen. Dienste Dritter (KI-Anbieter, MQTT-Broker, LoRaWAN-Netze,
Hersteller-Clouds) sind nicht Teil des Angebots von machsdir.io.
