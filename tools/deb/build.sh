#!/usr/bin/env bash
# Baut die .deb-Pakete (amd64, arm64, armhf) und die signierte apt-Paketquelle unter public/apt.
#
#   tools/deb/build.sh [version]
#
# Signieren: GNUPGHOME auf das Verzeichnis mit dem privaten Schlüssel der Paketquelle setzen
# (oder MACHSDIR_APT_KEY=<Fingerabdruck>). Ohne Schlüssel entstehen nur die Pakete.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
SRC="$ROOT/tools/deb/files"
VER=${1:-$(sed -n 's/^var version = "\(.*\)"/\1/p' "$ROOT/tools/cli/main.go")}
APT="$ROOT/public/apt"
POOL="$APT/pool/main/m/machsdir"
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
mkdir -p "$POOL"

declare -A GOARCH=([amd64]=amd64 [arm64]=arm64 [armhf]=arm)
for arch in amd64 arm64 armhf; do
  t="$WORK/$arch"
  mkdir -p "$t/DEBIAN" "$t/usr/bin" "$t/lib/systemd/system" "$t/etc/machsdir" "$t/usr/share/doc/machsdir"
  (cd "$ROOT/tools/cli" && CGO_ENABLED=0 GOOS=linux GOARCH=${GOARCH[$arch]} GOARM=6 go build -trimpath -ldflags "-s -w" -o "$t/usr/bin/machsdir" .)
  install -m 0644 "$SRC"/systemd/*.service "$t/lib/systemd/system/"
  install -m 0640 "$SRC"/etc/scan.conf "$SRC"/etc/bridge.conf "$SRC"/etc/sensor.conf "$t/etc/machsdir/"
  install -m 0644 "$SRC/copyright" "$t/usr/share/doc/machsdir/copyright"
  printf 'machsdir (%s) stable; urgency=medium\n\n  * Version %s – siehe https://machsdir.io\n\n -- machsdir <info@machsdir.io>  %s\n' "$VER" "$VER" "$(date -R)" | gzip -9n > "$t/usr/share/doc/machsdir/changelog.gz"
  install -m 0755 "$SRC"/debian/postinst "$SRC"/debian/prerm "$SRC"/debian/postrm "$t/DEBIAN/"
  printf '/etc/machsdir/scan.conf\n/etc/machsdir/bridge.conf\n/etc/machsdir/sensor.conf\n' > "$t/DEBIAN/conffiles"
  size=$(du -sk --exclude=DEBIAN "$t" | cut -f1)
  cat > "$t/DEBIAN/control" <<CTRL
Package: machsdir
Version: $VER
Architecture: $arch
Maintainer: machsdir <info@machsdir.io>
Installed-Size: $size
Section: net
Priority: optional
Homepage: https://machsdir.io
Description: Kommandozeile, Funk-Scanner und Gerätebrücke für machsdir.io
 machsdir verbindet Bausteine, Dashboards und Automationen per REST-API.
 Dieses Paket enthält das Programm „machsdir“ und zwei Dienste:
  - machsdir-scan: meldet Bluetooth-LE-Sensoren, WLAN-Netze und LAN-Geräte
    an eine Schnittstelle „Funk-Scanner“ (fremde Geräte nur anonym gezählt).
  - machsdir-bridge: führt Befehle der Gerätebrücke ohne Browser aus
    (HTTP im lokalen Netz, seriell, Modbus RTU).
  - machsdir-sensor: Raspberry Pi als Selbstbau-Sensor (DS18B20, BH1750,
    BME280, ADS1115, PIR, Reed, HC-SR04) mit Weboberfläche; leitet auch
    Berichte von Pico/STM32 über USB weiter.
CTRL
  (cd "$t" && find . -type f ! -path './DEBIAN/*' -printf '%P\0' | xargs -0 md5sum > DEBIAN/md5sums)
  dpkg-deb --root-owner-group -Zxz --build "$t" "$POOL/machsdir_${VER}_${arch}.deb" >/dev/null
  cp "$POOL/machsdir_${VER}_${arch}.deb" "$ROOT/public/downloads/machsdir_${arch}.deb"
  echo "✓ machsdir_${VER}_${arch}.deb"
done
# Nur die aktuelle Version in der Paketquelle behalten
find "$POOL" -name 'machsdir_*.deb' ! -name "machsdir_${VER}_*" -delete
python3 "$ROOT/tools/deb/repo.py" "$APT"
