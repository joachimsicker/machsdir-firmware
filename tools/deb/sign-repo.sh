#!/usr/bin/env bash
# Nimmt die fertigen Pakete aus public/downloads (machsdir_<arch>.deb) in die apt-Paketquelle auf und signiert sie.
# Für den Fall, dass die Pakete woanders gebaut wurden (z. B. ohne Schlüssel) – der private Schlüssel bleibt auf diesem Rechner.
#
#   export GNUPGHOME=~/.machsdir-apt      # einmalig: gpg --import machsdir-apt-privat.asc
#   tools/deb/sign-repo.sh
#
# Danach public/apt/ hochladen. Ohne privaten Schlüssel bricht das Skript ab (die signierte Quelle bleibt unverändert).
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
APT="$ROOT/public/apt"
POOL="$APT/pool/main/m/machsdir"
command -v dpkg-deb >/dev/null || { echo "dpkg-deb fehlt (sudo apt install dpkg)"; exit 1; }
if [ -z "$(gpg --batch --list-secret-keys ${MACHSDIR_APT_KEY:-} 2>/dev/null)" ]; then
  echo "Kein privater Schlüssel gefunden – GNUPGHOME bzw. MACHSDIR_APT_KEY setzen. Nichts geändert."
  exit 1
fi
mkdir -p "$POOL"
VER=""
for arch in amd64 arm64 armhf; do
  src="$ROOT/public/downloads/machsdir_${arch}.deb"
  [ -f "$src" ] || { echo "$src fehlt"; exit 1; }
  v=$(dpkg-deb -f "$src" Version)
  a=$(dpkg-deb -f "$src" Architecture)
  [ "$a" = "$arch" ] || { echo "$src ist $a, nicht $arch"; exit 1; }
  [ -z "$VER" ] || [ "$VER" = "$v" ] || { echo "Unterschiedliche Versionen: $VER / $v"; exit 1; }
  VER=$v
  cp "$src" "$POOL/machsdir_${v}_${arch}.deb"
  echo "✓ machsdir_${v}_${arch}.deb"
done
find "$POOL" -name 'machsdir_*.deb' ! -name "machsdir_${VER}_*" -delete
python3 "$ROOT/tools/deb/repo.py" "$APT"
