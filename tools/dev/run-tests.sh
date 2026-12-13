#!/usr/bin/env bash
# Alle Tests nacheinander. Vorher: Dev-Server starten (siehe CLAUDE.md).
# Ergebnis: eine Zeile je Testdatei, am Ende Zusammenfassung; Exit-Code 1 bei Fehlern.
cd "$(dirname "$0")/../.."
fail=0
for f in tests/*.php; do
  case "$f" in *router.php) continue;; esac
  php tools/dev/reset.php > /dev/null
  out=$(timeout 600 php "$f" 2>&1); rc=$?
  last=$(echo "$out" | grep -E 'bestanden|passed' | tail -1)
  printf '%-40s rc=%s  %s\n' "$f" "$rc" "$last"
  if [ $rc -ne 0 ] || echo "$last" | grep -qE '[1-9][0-9]* fehlgeschlagen'; then fail=1; echo "$out" | grep -E '✗' | head -20; fi
done
[ $fail -eq 0 ] && echo "ALLE TESTS GRÜN" || { echo "FEHLER – siehe oben"; exit 1; }
