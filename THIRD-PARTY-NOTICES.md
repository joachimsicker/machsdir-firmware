# Software Dritter in machsdir

Firmware und Programme von machsdir stehen unter der MIT-Lizenz (siehe `LICENSE` in den Ordnern unter `tools/`). Die ausgelieferten Programmdateien und die Weboberfläche enthalten bzw. nutzen folgende Bestandteile anderer Projekte; es gelten deren Lizenzen. Angaben laut den jeweiligen Projekten.

| Name | Lizenz | Verwendet in | Projekt |
|---|---|---|---|
| Arduino-Core für ESP32 (Espressif) | LGPL-2.1 | Firmware ESP32/Heltec | https://github.com/espressif/arduino-esp32 |
| Arduino-Pico (Earle Philhower) | LGPL-2.1 | Firmware Raspberry Pi Pico | https://github.com/earlephilhower/arduino-pico |
| STM32duino-Core | überwiegend BSD-3-Clause/LGPL (laut Projekt) | Firmware STM32 | https://github.com/stm32duino/Arduino_Core_STM32 |
| ESP8266-Core | LGPL-2.1 | Firmware ESP8266 (D1 mini, NodeMCU) | https://github.com/esp8266/Arduino |
| Arduino-Core für UNO R4 (Renesas) | LGPL-2.1 | Firmware Arduino UNO R4 | https://github.com/arduino/ArduinoCore-renesas |
| Seeed nRF52-Core mit Nordic SoftDevice | Core laut Projekt; SoftDevice: Nordic-Lizenz (Weitergabe nur für Nordic-Chips) | Firmware Seeed XIAO nRF52840 | https://github.com/Seeed-Studio/Adafruit_nRF52_Arduino |
| Espressif WLAN-/Bluetooth-Treiber (im ESP32-Core) | Espressif-Lizenz (Weitergabe nur für Espressif-Chips) | Firmware ESP32/Heltec | https://github.com/espressif/esp32-wifi-lib |
| SSLClient (OPEnS Lab) | GPL-3.0 – die fertigen Dateien für Nucleo-F429ZI/F767ZI stehen deshalb als Gesamtwerk unter der GPL-3.0 | Firmware STM32 mit Ethernet (HTTPS) | https://github.com/OPEnSLab-OSU/SSLClient |
| STM32Ethernet und LwIP (stm32duino) | LwIP: BSD-3-Clause; STM32Ethernet: laut Projekt | Firmware STM32 mit Ethernet | https://github.com/stm32duino/STM32Ethernet |
| STM32duinoLoRaWAN | BSD-3-Clause (laut Projekt, Vorlagen von ST/Semtech) | Firmware Nucleo-WL55 (LoRaWAN) | https://github.com/stm32duino/STM32LoRaWAN |
| STM32duino RTC | laut Projekt | Firmware Nucleo-WL55 | https://github.com/stm32duino/STM32RTC |
| WiFiEspAT (Juraj Andrassy) | LGPL-2.1 | Firmware Black Pill mit ESP-Modul | https://github.com/JAndrassy/WiFiEspAT |
| ArduinoJson (Benoît Blanchon) | MIT | Firmware | https://github.com/bblanchon/ArduinoJson |
| RadioLib (Jan Gromeš) | MIT | Firmware (LoRa) | https://github.com/jgromes/RadioLib |
| OneWire (Paul Stoffregen u. a.) | MIT-ähnlich (siehe OneWire.cpp) | Firmware (DS18B20) | https://github.com/PaulStoffregen/OneWire |
| DallasTemperature (Miles Burton) | MIT | Firmware (DS18B20) | https://github.com/milesburton/Arduino-Temperature-Control-Library |
| VL53L0X / VL53L1X (Pololu) | MIT (Pololu) und BSD-3-Clause-artig (von ST abgeleiteter Teil: Hinweis bei Weitergabe beifügen) | Firmware (Laser-Abstand) | https://github.com/pololu/vl53l0x-arduino |
| PubSubClient (Nick O’Leary) | MIT | Firmware (MQTT) | https://github.com/knolleary/pubsubclient |
| NimBLE-Arduino (Ryan Powell, h2zero) und Apache NimBLE | Apache-2.0 (NOTICE wird mitgeliefert) | Firmware ESP32/Heltec (Bluetooth, ab 1.17) | https://github.com/h2zero/NimBLE-Arduino |
| TinyGSM (Volodymyr Shymanskyy) | LGPL-3.0 | Firmware T-SIM7080G (Mobilfunk) | https://github.com/vshymanskyy/TinyGSM |
| XPowersLib (Lewis He) | MIT | Firmware T-SIM7080G | https://github.com/lewisxhe/XPowersLib |
| Go-Standardbibliothek und Laufzeit | BSD-3-Clause | Kommandozeile, .deb, .exe, macOS | https://go.dev/LICENSE |
| Kotlin-Standardbibliothek | Apache-2.0 | Android-App | https://github.com/JetBrains/kotlin |
| Tailwind CSS | MIT | Weboberfläche (Stylesheet, beim Bauen erzeugt) | https://github.com/tailwindlabs/tailwindcss |
| Schrift Inter (Rasmus Andersson) | SIL Open Font License 1.1 | Weboberfläche | https://github.com/rsms/inter |
| Schrift Roboto Condensed (Google) | SIL Open Font License 1.1 (siehe LICENSE-Roboto.txt) | Weboberfläche (Überschriften) | https://github.com/googlefonts/roboto-classic |
| OpenStreetMap-Kartendaten | ODbL (© OpenStreetMap-Mitwirkende) | Karten (Kacheln werden geladen) | https://www.openstreetmap.org/copyright |
| ESP Web Tools | Apache-2.0 | Installieren im Browser (wird von unpkg.com geladen) | https://github.com/esphome/esp-web-tools |

## Hinweise zu den fertigen Firmware-Dateien

Jedes Firmware-Paket enthält diese Datei, `LICENSE.txt` (MIT) und im Ordner `licenses/` die Lizenztexte aller eingebundenen Bibliotheken.


- **GPL-3.0:** Die Dateien für Nucleo-F429ZI und Nucleo-F767ZI (Ethernet mit HTTPS) binden SSLClient (GPL-3.0) ein und werden deshalb als Gesamtwerk unter der GPL-3.0 weitergegeben. Der vollständige Quellcode steht im Repository; der Quellcode von machsdir selbst bleibt MIT.
- **LGPL:** Für die LGPL-Bestandteile (Arduino-Cores, TinyGSM, WiFiEspAT) ist der vollständige Quellcode samt Bau-Workflow öffentlich; jede Firmware lässt sich mit geänderten Bibliotheken neu bauen.
- **Herstellertreiber:** Die ESP32- und nRF52-Dateien enthalten geschlossene Treiber von Espressif bzw. Nordic, die nur für Chips dieser Hersteller weitergegeben werden dürfen.
- **Apache-2.0 (NimBLE-Arduino):** Lizenztext und NOTICE-Datei der Bibliothek liegen jeder Firmware im Ordner `licenses/` bei.
- **Pololu VL53L0X/L1X:** Ein von ST abgeleiteter Teil verlangt bei Weitergabe als Programmdatei, dass Copyright-Hinweis und Haftungsausschluss beiliegen – der Bau-Workflow legt dafür die Lizenztexte aller eingebundenen Bibliotheken wörtlich in den Ordner `licenses/` jedes Firmware-Pakets. Der Name STMicroelectronics wird nicht zur Werbung genutzt.

Die Lizenztexte der Go-Standardbibliothek gibt das Programm mit `machsdir license` aus; im .deb-Paket stehen sie unter `/usr/share/doc/machsdir/copyright`.

Stand: Liste in `app/Diy/ThirdParty.php` – bei neuen Bibliotheken dort und hier ergänzen.
