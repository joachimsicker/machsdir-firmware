# Pakete für Debian, Ubuntu, Raspberry Pi OS

`tools/deb/build.sh` baut `machsdir_<version>_{amd64,arm64,armhf}.deb` und schreibt die apt-Paketquelle nach `public/apt`.
Außerdem legt es Kopien unter `public/downloads/machsdir_<arch>.deb` ab.

Signieren: Den privaten Schlüssel der Paketquelle (machsdir-apt-privat.asc, **nicht** auf den Server legen)
einmalig importieren und vor dem Bauen `GNUPGHOME` setzen:

    export GNUPGHOME=~/.machsdir-apt && mkdir -p -m 700 $GNUPGHOME
    gpg --import machsdir-apt-privat.asc
    tools/deb/build.sh            # Version aus tools/cli/main.go

Danach nur `public/apt/` und `public/downloads/` hochladen.

Nur neu signieren (die .deb liegen schon fertig in `public/downloads/`, z. B. aus einem Update-Zip):

    export GNUPGHOME=~/.machsdir-apt
    tools/deb/sign-repo.sh        # kopiert die .deb in public/apt/pool, baut Release/InRelease neu

Bricht ab, wenn kein privater Schlüssel da ist – eine unsignierte Paketquelle wird nie geschrieben.

Paketinhalt:

- /usr/bin/machsdir
- /lib/systemd/system/machsdir-scan.service (Funk-Scanner)
- /lib/systemd/system/machsdir-bridge.service (Gerätebrücke)
- /etc/machsdir/scan.conf und bridge.conf (conffiles)
- Systembenutzer „machsdir“ (Gruppen dialout und bluetooth)
