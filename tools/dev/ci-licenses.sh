#!/usr/bin/env bash
# Copyright (c) 2026 Joachim Sicker – machsdir.io · MIT-Lizenz (siehe LICENSE)
# Für GitHub Actions: Lizenztexte eines Arduino-Cores (samt SDK, Treibern und Toolchain-Laufzeit) sichern, BEVOR der
# Schritt „Aufräumen“ den Core löscht – und die installierten Versionen für BUILD-INFO.txt notieren.
# Aufruf:  bash tools/dev/ci-licenses.sh <Name> <Ordner> [<Ordner> …]
#   z. B.  bash tools/dev/ci-licenses.sh pico ~/.arduino15/packages/rp2040
# Ergebnis: keep/licenses/<Name>/<Pfad im Core>/LICENSE… und keep/versions.txt (wird im Schritt „Zusammenstellen“ beigelegt)
set -u
name="${1:?Name fehlt}"
shift
dst="keep/licenses/$name"
mkdir -p "$dst"
n=0
for root in "$@"; do
  [ -d "$root" ] || { echo "Lizenzen $name: $root fehlt"; continue; }
  while IFS= read -r -d '' f; do
    rel="${f#"$root"/}"
    mkdir -p "$dst/$(dirname "$rel")"
    cp "$f" "$dst/$rel"
    n=$((n + 1))
  done < <(find "$root" -type f \( -iname 'LICENSE*' -o -iname 'LICENCE*' -o -iname 'COPYING*' -o -iname 'NOTICE*' -o -iname 'COPYRIGHT*' \) -size -1024k -print0)
done
echo "Lizenzen $name: $n Dateien gesichert ($(du -sh "$dst" | cut -f1))"
{
  echo "== $name =="
  arduino-cli core list 2>/dev/null || true
  echo
} >> keep/versions.txt
