# Sicherheits-Scanner

Prüft eine laufende JS-API-Installation von außen auf typische Schwachstellen – ohne Abhängigkeiten (PHP-CLI mit curl).

```bash
# Grundprüfung (nur harmlose, lesende Anfragen)
php tools/security-scan.php https://api.jsicker.de

# Vollständig: mit API-Benutzern und Zugriffstest auf ein fremdes Konto, Bericht als HTML
php tools/security-scan.php https://api.jsicker.de \
  --key=jsk_…            # API-Benutzer mit Recht „Verwalten“ (legt eine Test-Instanz an und löscht sie wieder)
  --read-key=jsk_…       # API-Benutzer nur „Lesen“
  --foreign-uuid=…       # UUID einer Instanz eines ANDEREN Kontos (darf nicht zugreifbar sein)
  --aggressive           # Drossel-Tests (Login, API-Schlüssel) – sperrt die eigene IP evtl. für bis zu 1 Stunde
  --report=bericht.html  # oder bericht.json
```

| Bereich | Was geprüft wird |
|---|---|
| HTTPS | Umleitung HTTP → HTTPS, HSTS, gültiges Zertifikat |
| Header | CSP, Clickjacking-Schutz, nosniff, Referrer-/Permissions-Policy, Versionsnummern, CORS |
| Cookies | HttpOnly, Secure, SameSite |
| Dateien | app/config.php, storage/, Datenbank, .git, .env, Backups, phpinfo, Verzeichnislisten, offener Installer |
| Zugriff | Konto-/Admin-Seiten, API ohne/mit falschem Schlüssel, MCP, Feed-Links, CSRF, offene Weiterleitungen |
| Eingaben | reflektiertes XSS, SQL-Fehlermeldungen, Pfad-Traversal, Fehlerseiten mit Interna, HTTP TRACE |
| Mit Schlüssel | Instanz-Passwort, Lese-Rechte, Zugriff auf fremde Instanzen (IDOR), MCP ohne Löschen |
| Drossel | Login-Fehlversuche, Raten von API-Schlüsseln |

Rückgabewert 1 bei kritischen oder hohen Befunden – damit lässt sich der Scan z. B. nach jedem Update automatisch ausführen.
Den Ordner `tools/` nicht in den Webspace-Ordner `public/` kopieren. Nur gegen eigene Installationen verwenden.
