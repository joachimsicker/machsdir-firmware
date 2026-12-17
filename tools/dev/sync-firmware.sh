#!/bin/sh
# Kopiert die gemeinsamen Firmware-Dateien (tools/firmware/common) in alle Sketches.
# Arduino IDE und arduino-cli kompilieren nur Dateien im Sketch-Ordner – deshalb liegen Kopien dort.
# tests/diy.php prüft, dass die Kopien aktuell sind.
set -e
cd "$(dirname "$0")/../.."
C=tools/firmware/common
for d in tools/firmware/machsdir-node tools/firmware/machsdir-stm32 tools/firmware/machsdir-ble; do
  [ -d "$d" ] || continue
  for f in mdcfg.h sensors.h boards.h compat.h; do cp "$C/$f" "$d/$f"; done
done
cp "$C/webui.h" tools/firmware/machsdir-node/webui.h
cp "$C/p2p.h" tools/firmware/machsdir-node/p2p.h  # Funkstrecke (Heltec)
cp "$C/scan.h" tools/firmware/machsdir-node/scan.h  # Betriebsart Funk-Scanner (ESP32 mit Bluetooth)
cp "$C/act.h" tools/firmware/machsdir-node/act.h    # Aktoren (Relais, Impuls, Dimmer)
cp "$C/netpath.h" tools/firmware/machsdir-node/netpath.h  # Wege ins Internet, Puffer, Display-Modus
cp "$C/roots.h" tools/firmware/machsdir-node/roots.h      # Zertifikate für offene WLANs
cp "$C/improv.h" tools/firmware/machsdir-node/improv.h    # Improv Serial (Update im Installationsfenster)
cp "$C/mdp.h" tools/firmware/machsdir-node/mdp.h          # LoRaWAN-Datenformat (Heltec)
cp "$C/hwinfo.h" tools/firmware/machsdir-node/hwinfo.h    # Board-Infos (Chip, Schnittstellen)
cp "$C/ble.h" tools/firmware/machsdir-node/ble.h          # Bluetooth (NimBLE): Einrichtung per Handy, BTHome
cp "$C/ha.h" tools/firmware/machsdir-node/ha.h            # Home Assistant: MQTT Discovery (1.18)
[ -d tools/firmware/machsdir-stm32 ] && cp "$C/hwinfo.h" tools/firmware/machsdir-stm32/hwinfo.h
[ -d tools/firmware/machsdir-stm32 ] && cp "$C/roots.h" tools/firmware/machsdir-stm32/roots.h  # ESP8266: Zertifikatsprüfung
[ -f "$C/lpp.h" ] && [ -d tools/firmware/machsdir-stm32 ] && cp "$C/lpp.h" tools/firmware/machsdir-stm32/lpp.h
# Weboberfläche auch für den Raspberry Pi (Go, eingebettet)
mkdir -p tools/cli
sed -n '/R"HTML(/,/)HTML"/p' "$C/webui.h" | sed '1s/.*R"HTML(//; $s/)HTML".*//' > tools/cli/webui.html
echo "Firmware-Dateien abgeglichen."
