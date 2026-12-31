# Software Dritter in machsdir.io

Firmware und Programme von machsdir.io stehen unter der MIT-Lizenz (siehe `LICENSE` in den Ordnern unter `tools/`). Die ausgelieferten Programmdateien und die Weboberfläche enthalten bzw. nutzen folgende Bestandteile anderer Projekte; es gelten deren Lizenzen. Angaben laut den jeweiligen Projekten.

| Name | Lizenz | Verwendet in | Projekt |
|---|---|---|---|
| Arduino-Core für ESP32 (Espressif) | LGPL-2.1 | Firmware ESP32-Boards | https://github.com/espressif/arduino-esp32 |
| Arduino-Pico (Earle Philhower) | LGPL-2.1 | Firmware Raspberry Pi Pico | https://github.com/earlephilhower/arduino-pico |
| Espressif WLAN-/Bluetooth-Treiber (im ESP32-Core) | Apache-2.0 (laut Projekt; Binärbibliotheken) | Firmware ESP32-Boards | https://github.com/espressif/esp32-wifi-lib |
| ESP-IDF (Espressif) im ESP32-Core | Apache-2.0 (einzelne Bestandteile mit eigenen Lizenzen, siehe licenses/esp32-core/) | Firmware ESP32-Boards | https://github.com/espressif/esp-idf |
| mbedTLS (im ESP32-Core) | Apache-2.0 | Firmware ESP32-Boards (HTTPS, BTHome-Verschlüsselung) | https://github.com/Mbed-TLS/mbedtls |
| lwIP | BSD-3-Clause | Firmware ESP32-Boards (Netzwerk) | https://savannah.nongnu.org/projects/lwip/ |
| FreeRTOS (im ESP32-Core) | MIT | Firmware ESP32-Boards | https://github.com/FreeRTOS/FreeRTOS-Kernel |
| Raspberry Pi Pico SDK (im arduino-pico-Core) | BSD-3-Clause | Firmware Raspberry Pi Pico | https://github.com/raspberrypi/pico-sdk |
| CYW43-WLAN-Treiber (Pico W) | laut der im Core enthaltenen Fassung (Lizenztext in licenses/rp2040-core/) | Firmware Raspberry Pi Pico W / Pico 2 W | https://github.com/georgerobotics/cyw43-driver |
| BearSSL | MIT | Firmware Pico W (HTTPS) | https://bearssl.org/ |
| ArduinoJson (Benoît Blanchon) | MIT | Firmware | https://github.com/bblanchon/ArduinoJson |
| RadioLib (Jan Gromeš) | MIT | Firmware (LoRa) | https://github.com/jgromes/RadioLib |
| OneWire (Paul Stoffregen u. a.) | MIT-ähnlich (siehe OneWire.cpp) | Firmware (DS18B20) | https://github.com/PaulStoffregen/OneWire |
| DallasTemperature (Miles Burton) | MIT | Firmware (DS18B20) | https://github.com/milesburton/Arduino-Temperature-Control-Library |
| VL53L0X / VL53L1X (Pololu) | MIT (Pololu) und BSD-3-Clause-artig (von ST abgeleiteter Teil: Hinweis bei Weitergabe beifügen) | Firmware (Laser-Abstand) | https://github.com/pololu/vl53l0x-arduino |
| PubSubClient (Nick O’Leary) | MIT | Firmware (MQTT) | https://github.com/knolleary/pubsubclient |
| NimBLE-Arduino (Ryan Powell, h2zero) und Apache NimBLE | Apache-2.0 (NOTICE wird mitgeliefert) | Firmware ESP32-Boards (Bluetooth, ab 1.17) | https://github.com/h2zero/NimBLE-Arduino |
| Espressif Zigbee SDK (esp-zigbee-lib) und ZBOSS (DSR Corporation, Espressif) | Apache-2.0 (esp-zigbee-lib); ZBOSS: BSD-artige Lizenz, nur vorkompiliert, Reverse Engineering untersagt (Text in licenses/ZBOSS-LICENSE.txt) | Firmware ESP32-C6, Zigbee-Bauten (ab 1.19.0) | https://github.com/espressif/esp-zigbee-sdk |
| SparkFun BMI270 Arduino Library mit Bosch BMI270 Sensor API | MIT (SparkFun) und BSD-3-Clause (Bosch) | Firmware Arduino Nesso N1 (Lagesensor, ab 1.18.9) | https://github.com/sparkfun/SparkFun_BMI270_Arduino_Library |
| Go-Standardbibliothek und Laufzeit | BSD-3-Clause | Kommandozeile, .deb, .exe, macOS | https://go.dev/LICENSE |
| Kotlin-Standardbibliothek | Apache-2.0 | Android-App | https://github.com/JetBrains/kotlin |
| Gradle Wrapper | Apache-2.0 | Bauen der Android-App (liegt im Quellcode, nicht in der App) | https://github.com/gradle/gradle |
| Tailwind CSS | MIT | Weboberfläche (Stylesheet, beim Bauen erzeugt) | https://github.com/tailwindlabs/tailwindcss |
| Schrift Inter (Rasmus Andersson) | SIL Open Font License 1.1 | Weboberfläche | https://github.com/rsms/inter |
| Schrift Roboto Condensed (Google) | SIL Open Font License 1.1 (siehe LICENSE-Roboto.txt) | Weboberfläche (Überschriften) | https://github.com/googlefonts/roboto-classic |
| OpenStreetMap-Kartendaten | ODbL (© OpenStreetMap-Mitwirkende) | Karten (Kacheln werden geladen) | https://www.openstreetmap.org/copyright |
| ESP Web Tools | Apache-2.0 | Installieren im Browser (wird von unpkg.com geladen) | https://github.com/esphome/esp-web-tools |

## Marken und Abbildungen

Produkt- und Firmennamen wie Espressif, ESP32, Heltec, Seeed Studio, XIAO, DFRobot, FireBeetle, Raspberry Pi, Arduino, Olimex, LoRa, LoRaWAN, Bluetooth, Zigbee und Thread sind Marken ihrer jeweiligen Inhaber. Sie stehen hier nur, um zu sagen, mit welcher Hardware die Firmware läuft – machsdir.io ist mit diesen Herstellern nicht verbunden und wird von ihnen nicht unterstützt. Die Board-Zeichnungen auf machsdir.io sind eigene, vereinfachte Darstellungen nach den veröffentlichten Maßen und Fotos, keine Herstellerabbildungen; Pinbelegungen stammen aus den verlinkten Datenblättern und Wikis der Hersteller.

## Hinweise zu den fertigen Firmware-Dateien

Jedes Firmware-Paket enthält diese Datei, `LICENSE.txt` (MIT), `BUILD-INFO.txt` und im Ordner `licenses/` die Lizenztexte aller eingebundenen Bibliotheken **und Arduino-Cores** (samt SDK, Treibern und Laufzeitbibliotheken; je Core ein Unterordner, z. B. `licenses/esp32-core/`). Die Lizenz von OneWire steht im Kopf von `OneWire.cpp` und liegt als `licenses/OneWire-LICENSE.txt` bei.

`BUILD-INFO.txt` nennt den Git-Commit, aus dem die Dateien gebaut wurden, und die Versionen aller Cores und Bibliotheken. Alle Versionen sind im Bau-Workflow festgeschrieben – jede Firmware lässt sich so mit genau diesem Stand (und auf Wunsch mit geänderten LGPL-Bibliotheken) neu bauen. Auf machsdir.io stehen die Lizenztexte der ausgelieferten Firmware unter „Open Source“ als ZIP bereit.


- **LGPL:** Für die LGPL-Bestandteile (Arduino-Cores für ESP32 und Raspberry Pi Pico) ist der vollständige Quellcode samt Bau-Workflow öffentlich; jede Firmware lässt sich mit geänderten Bibliotheken neu bauen.
- **Herstellertreiber:** Die WLAN-/Bluetooth-Treiber von Espressif stehen laut Projekt unter Apache-2.0. Die Android-App zeigt ihre Lizenzen unter „Open-Source-Lizenzen“.
- **Zigbee (ZBOSS):** Nur die Zigbee-Bauten (Sender/Empfänger, ab 1.19.0) enthalten den Zigbee-Stack ZBOSS. Espressif liefert ihn nur vorkompiliert; seine Lizenz (im Kopf von `zboss_api.h`) liegt als `licenses/ZBOSS-LICENSE.txt` bei. Diese Teile lassen sich nicht aus Quellcode neu bauen.
- **Apache-2.0 (NimBLE-Arduino):** Lizenztext und NOTICE-Datei der Bibliothek liegen jeder Firmware im Ordner `licenses/` bei.
- **Pololu VL53L0X/L1X:** Ein von ST abgeleiteter Teil verlangt bei Weitergabe als Programmdatei, dass Copyright-Hinweis und Haftungsausschluss beiliegen – der Bau-Workflow legt dafür die Lizenztexte aller eingebundenen Bibliotheken wörtlich in den Ordner `licenses/` jedes Firmware-Pakets. Der Name STMicroelectronics wird nicht zur Werbung genutzt.

Die Lizenztexte der Go-Standardbibliothek gibt das Programm mit `machsdir license` aus; im .deb-Paket stehen sie unter `/usr/share/doc/machsdir/copyright`.

Stand: Liste in `app/Diy/ThirdParty.php` – bei neuen Bibliotheken dort und hier ergänzen.
