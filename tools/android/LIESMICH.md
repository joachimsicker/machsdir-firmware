# machsdir.io Scanner – Android-App

Macht ein Android-Handy (ab Android 8) zum Funk-Scanner für machsdir.io. Die App sucht im
Hintergrund nach **WLAN-Netzen** und **Bluetooth-LE-Geräten** und schickt die Liste regelmäßig
an die Eingangsadresse einer Scanner-Schnittstelle (`…/in/{TOKEN}`) – im selben Format wie
ESP32-Sketch und `machsdir scan`. BTHome-, Ruuvi-, ATC/pvvx- und iBeacon-Daten wertet der Server aus.

## Einrichten

1. APK installieren („Unbekannte Apps installieren“ erlauben).
2. In machsdir.io: Schnittstelle **Funk-Scanner** → Einrichtung → **Android-Handy**.
   QR-Code mit der Kamera scannen oder auf dem Handy **In der App öffnen** tippen.
   Alternativ die Eingangsadresse in die App kopieren.
3. **Start** tippen, Standort, Bluetooth und Benachrichtigungen erlauben.
4. Akku-Optimierung für die App ausschalten (Knopf in der App).

Deep-Link: `machsdir://scanner?url=<Eingangsadresse>&name=<Scannername>`

## Bauen

| Weg | Befehl |
|---|---|
| Android Studio | Ordner `tools/android` öffnen → *Build → Build APK(s)* |
| Kommandozeile (Android SDK + JDK 17) | `cd tools/android && ./gradlew assembleRelease` |
| GitHub | Projekt hochladen, Workflow **Android-App** läuft automatisch (oder per *Run workflow*). Die APK liegt unter *Actions → Lauf → Artifacts*. |

Ergebnis: `app/build/outputs/apk/release/app-release.apk`.
Zum Anbieten auf dem Server als `public/downloads/machsdir-scanner.apk` ablegen –
dann zeigt die Einrichtungsseite automatisch einen Download-Knopf.

### Eigener Signierschlüssel

Ohne Angaben wird mit dem Debug-Schlüssel signiert (reicht zum Installieren, aber Updates
müssen dann immer vom selben Rechner kommen). Für einen festen Schlüssel:

```sh
keytool -genkeypair -v -keystore machsdir.io.jks -alias machsdir.io -keyalg RSA -keysize 4096 -validity 10000
base64 -w0 machsdir.io.jks   # → Secret ANDROID_KEYSTORE_BASE64
```

GitHub-Secrets: `ANDROID_KEYSTORE_BASE64`, `ANDROID_KEYSTORE_PASSWORD`, `ANDROID_KEY_ALIAS`,
`ANDROID_KEY_PASSWORD`. Lokal dieselben Werte als Umgebungsvariablen `MACHSDIR_KEYSTORE`
(Pfad zur .jks), `MACHSDIR_KEYSTORE_PASSWORD`, `MACHSDIR_KEY_ALIAS`, `MACHSDIR_KEY_PASSWORD`.
**Die .jks-Datei nie ins Repository legen.**

## Hinweise

- Android drosselt WLAN-Scans (4 pro 2 Minuten im Vordergrund). Die App fragt alle 2 Minuten neu an
  und meldet sonst die letzten bekannten Netze.
- LAN-Geräte (ARP) kann Android-Apps seit Android 10 nicht mehr lesen – dafür Raspberry Pi oder PC nutzen.
- Keine Fremdbibliotheken, kein Tracking. Die App spricht nur mit der eingetragenen Adresse.
