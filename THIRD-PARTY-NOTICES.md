# Software Dritter in machsdir

Firmware und Programme von machsdir stehen unter der MIT-Lizenz (siehe `LICENSE` in den Ordnern unter `tools/`). Die ausgelieferten Programmdateien und die Weboberfläche enthalten bzw. nutzen folgende Bestandteile anderer Projekte; es gelten deren Lizenzen. Angaben laut den jeweiligen Projekten.

| Name | Lizenz | Verwendet in | Projekt |
|---|---|---|---|
| Arduino-Core für ESP32 (Espressif) | LGPL-2.1 | Firmware ESP32/Heltec | https://github.com/espressif/arduino-esp32 |
| Arduino-Pico (Earle Philhower) | LGPL-2.1 | Firmware Raspberry Pi Pico | https://github.com/earlephilhower/arduino-pico |
| STM32duino-Core | überwiegend BSD-3-Clause/LGPL (laut Projekt) | Firmware STM32 | https://github.com/stm32duino/Arduino_Core_STM32 |
| ArduinoJson (Benoît Blanchon) | MIT | Firmware | https://github.com/bblanchon/ArduinoJson |
| RadioLib (Jan Gromeš) | MIT | Firmware (LoRa) | https://github.com/jgromes/RadioLib |
| OneWire (Paul Stoffregen u. a.) | MIT-ähnlich (siehe OneWire.cpp) | Firmware (DS18B20) | https://github.com/PaulStoffregen/OneWire |
| DallasTemperature (Miles Burton) | MIT | Firmware (DS18B20) | https://github.com/milesburton/Arduino-Temperature-Control-Library |
| VL53L0X / VL53L1X (Pololu) | Lizenz des Herstellers (siehe Projekt) | Firmware (Laser-Abstand) | https://github.com/pololu/vl53l0x-arduino |
| PubSubClient (Nick O’Leary) | MIT | Firmware (MQTT) | https://github.com/knolleary/pubsubclient |
| TinyGSM (Volodymyr Shymanskyy) | LGPL-3.0 | Firmware T-SIM7080G (Mobilfunk) | https://github.com/vshymanskyy/TinyGSM |
| XPowersLib (Lewis He) | MIT | Firmware T-SIM7080G | https://github.com/lewisxhe/XPowersLib |
| Go-Standardbibliothek und Laufzeit | BSD-3-Clause | Kommandozeile, .deb, .exe, macOS | https://go.dev/LICENSE |
| Kotlin-Standardbibliothek | Apache-2.0 | Android-App | https://github.com/JetBrains/kotlin |
| Tailwind CSS | MIT | Weboberfläche (Stylesheet, beim Bauen erzeugt) | https://github.com/tailwindlabs/tailwindcss |
| Schrift Inter (Rasmus Andersson) | SIL Open Font License 1.1 | Weboberfläche | https://github.com/rsms/inter |
| Schrift Roboto Condensed (Google) | SIL Open Font License 1.1 (siehe LICENSE-Roboto.txt) | Weboberfläche (Überschriften) | https://github.com/googlefonts/roboto-classic |
| OpenStreetMap-Kartendaten | ODbL (© OpenStreetMap-Mitwirkende) | Karten (Kacheln werden geladen) | https://www.openstreetmap.org/copyright |
| ESP Web Tools | Apache-2.0 | Installieren im Browser (wird von unpkg.com geladen) | https://github.com/esphome/esp-web-tools |

Für LGPL-Bestandteile in der Firmware ist der vollständige Quellcode in diesem Repository verfügbar; die Firmware lässt sich damit mit geänderten Bibliotheken neu bauen (siehe README, Abschnitt „Selbst bauen“).

Die Lizenztexte der Go-Standardbibliothek gibt das Programm mit `machsdir license` aus; im .deb-Paket stehen sie unter `/usr/share/doc/machsdir/copyright`.

Stand: Liste in `app/Diy/ThirdParty.php` – bei neuen Bibliotheken dort und hier ergänzen.
