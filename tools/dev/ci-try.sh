#!/usr/bin/env bash
# Für GitHub Actions: führt die Befehle von stdin aus (wie ein Schritt mit „set -e“).
# Scheitert etwas, wird daraus EINE Warnung mit der ersten Fehlermeldung des Compilers – kein roter Fehler,
# denn diese Boards sind optional. Aufruf im Workflow:
#   bash tools/dev/ci-try.sh "ESP8266" <<'EOS'
#   arduino-cli compile …
#   EOS
name="${1:-Schritt}"
log=$(mktemp)
set -o pipefail
if bash -e -s 2>&1 | tee "$log"; then
  exit 0
fi
# erste echte Compiler-Meldung bevorzugen, sonst irgendeine Fehlerzeile
# Reihenfolge: Linker-Ursache (collect2 sagt nur „ld returned 1“) → Compiler-Fehler → irgendeine Fehlerzeile
err=$(grep -m1 -E "undefined reference|overflowed by|will not fit in region|multiple definition of|cannot find -l" "$log" \
  || grep -E ': (fatal )?error: ' "$log" | grep -vm1 'collect2' \
  || grep -m1 -iE 'error|fehler|failed' "$log")
err=$(printf '%s' "$err" | tr -d '\r' | sed -E 's#^.*/(tools/firmware/)#\1#; s#^/home/runner/##' | cut -c1-300)
echo "::warning title=${name} nicht gebaut::${err:-Ursache steht im Log dieses Schritts}"
exit 0
