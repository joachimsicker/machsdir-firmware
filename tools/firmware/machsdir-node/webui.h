// Copyright (c) 2026 Joachim Sicker – machsdir.io · MIT-Lizenz (siehe LICENSE) · Hinweis auf machsdir.io bei Weitergabe bitte erhalten
// Weboberfläche des Geräts (eine Seite, ohne externe Dateien). Spricht mit /api/… (JSON).
#pragma once

static const char WEBUI_HTML[] PROGMEM = R"HTML(<!doctype html>
<html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>machsdir Sensor</title>
<style>
:root{--b:#0f766e;--bg:#f8fafc;--c:#fff;--t:#0f172a;--m:#64748b;--l:#e2e8f0;--w:#b45309;--r:#b91c1c}
@media(prefers-color-scheme:dark){:root{--bg:#0b1120;--c:#111827;--t:#e5e7eb;--m:#94a3b8;--l:#1f2937}}
*{box-sizing:border-box}body{margin:0;font:15px/1.45 system-ui,-apple-system,Segoe UI,sans-serif;background:var(--bg);color:var(--t)}
main{max-width:720px;margin:0 auto;padding:14px}h1{font-size:20px;margin:4px 0 2px}h2{font-size:16px;margin:0 0 10px}
.m{color:var(--m);font-size:13px}.card{background:var(--c);border:1px solid var(--l);border-radius:14px;padding:14px;margin-top:12px}
.chips{display:flex;flex-wrap:wrap;gap:6px;margin-top:8px}.chip{border:1px solid var(--l);border-radius:99px;padding:2px 10px;font-size:12px}
.ok{color:#15803d}.bad{color:var(--r)}.warn{color:var(--w)}
label{display:block;margin:8px 0 2px;font-size:13px;font-weight:600}
label.chk{display:flex;gap:8px;align-items:center;font-weight:400}label.chk input{width:auto;margin:0}
input,select,textarea{width:100%;padding:9px 10px;border:1px solid var(--l);border-radius:10px;background:var(--bg);color:var(--t);font:inherit}
button{border:0;border-radius:10px;padding:9px 14px;font:inherit;font-weight:600;background:var(--b);color:#fff;cursor:pointer}
button.s{background:transparent;color:var(--t);border:1px solid var(--l)}button.d{background:var(--r)}
.row{display:flex;gap:8px;flex-wrap:wrap;align-items:center;margin-top:10px}
#ca{font:12px ui-monospace,monospace;resize:vertical}.grid{display:grid;grid-template-columns:1fr 1fr;gap:0 10px}
table{width:100%;border-collapse:collapse;font-size:14px}td{padding:6px 4px;border-top:1px solid var(--l)}td:last-child{text-align:right;font-variant-numeric:tabular-nums}
.mod{border-top:1px solid var(--l);padding:10px 0}.mod:first-of-type{border-top:0}
.mh{display:flex;align-items:center;gap:10px}.mh input{width:auto;transform:scale(1.3)}.mh b{flex:1}
.mb{margin-left:30px}.mb[hidden]{display:none}.mg{margin:16px 0 2px;font-size:12px;font-weight:700;text-transform:uppercase;letter-spacing:.04em;color:var(--m)}.mb .mh label{margin:0;font-weight:400}
.arow{display:grid;grid-template-columns:1.4fr 1.2fr 1fr auto auto auto;gap:6px;align-items:center;margin-top:6px}.arow input[type=checkbox]{width:auto}
.act{display:flex;align-items:center;gap:10px;padding:8px 0;border-top:1px solid var(--l)}.act:first-child{border-top:0}.act b{flex:1}.act input[type=range]{flex:1.4;accent-color:var(--b);padding:0;border:0}
.seg{display:inline-flex;border:1px solid var(--l);border-radius:10px;overflow:hidden}.seg button{border-radius:0;background:transparent;color:var(--t);padding:7px 12px}.seg button.on{background:var(--b);color:#fff}
@media(max-width:520px){.arow{grid-template-columns:1fr 1fr}}
.banner{background:#fef3c7;color:#78350f;border-radius:12px;padding:10px 12px;margin-top:12px}
.claim{background:#e0f2fe;color:#0c4a6e;text-align:center}.claim b{display:block;font:700 34px ui-monospace,monospace;letter-spacing:.15em;margin:6px 0}
.net{display:flex;justify-content:space-between;padding:8px 4px;border-top:1px solid var(--l);cursor:pointer}
.pw{font:700 24px ui-monospace,monospace;letter-spacing:.06em;background:var(--bg);border:1px dashed var(--l);border-radius:10px;padding:10px;text-align:center;margin:8px 0;user-select:all}
body.wz main>section:not(#wiz),body.wz #apbanner,body.wz #apsec{display:none}
#msg{position:fixed;left:50%;bottom:16px;transform:translateX(-50%);background:#0f172a;color:#fff;padding:9px 14px;border-radius:10px;display:none;max-width:92%}
</style></head><body><main>
<div class="m">machsdir Sensor · <span id="fw"></span></div>
<h1 id="title">…</h1>
<div class="chips" id="chips"></div>
<div id="apbanner" class="banner" hidden></div>
<div id="claimbox" class="banner claim" hidden></div>
<div id="apsec" class="banner" hidden></div>
<div id="fwnew" class="banner" hidden></div>
<section class="card" id="wiz" hidden></section><div id="wzhold" hidden></div>

<section class="card" id="sec-values"><h2 data-t="values"></h2><table id="vals"></table>
<div class="row"><button id="send" class="s" data-t="send"></button><span class="m" id="rep"></span></div></section>

<section class="card" id="sec-act" hidden><h2 data-t="acts"></h2><div id="alist"></div><div class="m" id="amq" style="margin-top:8px"></div>
<details style="margin-top:12px"><summary class="m" data-t="aset"></summary><div class="m" data-t="aset_h" style="margin:6px 0"></div><div id="arows"></div><div class="m" data-t="afs_info" style="margin-top:6px"></div>
<div class="row"><button class="s" type="button" id="aadd" data-t="aadd"></button></div>
<label data-t="amqtt"></label><input id="amqtt" placeholder="auto" maxlength="100"><div class="m" data-t="amqtt_h"></div>
<div class="m warn" id="aclash"></div><div class="row"><button id="asave" data-t="save"></button></div></details></section>

<section class="card" id="sec-lora" hidden><h2 data-t="lora"></h2>
<div class="chips" id="lchips"></div><div class="m" id="lrule" style="margin-top:6px"></div>
<div id="lpair" style="margin-top:10px"></div>
<div id="lpeers"></div>
<details id="lmsgbox" style="margin-top:12px"><summary class="m" id="lmsgsum"></summary><div id="lmsgs" style="margin-top:6px"></div>
<div class="row"><select id="lto" style="width:auto;flex:0 0 auto"></select><input id="ltext" maxlength="160" style="flex:1;width:auto" data-ph="lmsg_ph"><button id="lsendmsg" data-t="lsend"></button></div></details>
<div class="row"><button class="s" id="lsenddata" data-t="ldata"></button></div>
<details style="margin-top:12px"><summary class="m" data-t="lsettings"></summary>
<div class="grid"><div><label data-t="lmode"></label><select id="lmode"></select></div><div><label data-t="lregion"></label><select id="lregion"></select></div>
<div><label data-t="ldbm"></label><input id="ldbm" type="number" min="-9" max="30"></div><div><label data-t="lgain"></label><input id="lgain" type="number" min="0" max="12"></div>
<div><label data-t="lsf"></label><select id="lsf"></select></div></div>
<div class="m" data-t="llaw"></div>
<div class="banner" data-t="llegal"></div>
<div class="row"><button id="lsave" data-t="save"></button></div></details></section>

<section class="card" id="sec-lw" hidden><h2 data-t="lw"></h2>
<div class="m" data-t="lw_d"></div>
<div id="lwstat" style="margin:8px 0"></div>
<div class="grid"><div><label data-t="lw_mode"></label><select id="lwmode"></select></div><div><label data-t="lregion"></label><select id="lwregion"></select></div>
<div><label>DevEUI</label><div class="row" style="margin:0"><input id="lwdev" maxlength="16" style="flex:1;font-family:monospace"><button class="s" type="button" data-copy="lwdev" data-t="copy"></button></div></div>
<div><label>JoinEUI (AppEUI)</label><input id="lwjoin" maxlength="16" style="font-family:monospace" placeholder="0000000000000000"></div>
<div style="grid-column:1/-1"><label>AppKey</label><div class="row" style="margin:0"><input id="lwkey" maxlength="32" style="flex:1;font-family:monospace" autocomplete="off"><button class="s" type="button" id="lwgen" data-t="lw_gen"></button><button class="s" type="button" data-copy="lwkey" data-t="copy"></button></div><div class="m" data-t="lw_key_h"></div></div></div>
<label class="chk"><input type="checkbox" id="lwsleep"> <span data-t="lw_sleep"></span></label><div class="m" data-t="lw_sleep_h"></div>
<label class="chk"><input type="checkbox" id="lwadr" checked> <span data-t="lw_adr"></span></label>
<details style="margin-top:10px"><summary class="m" data-t="lw_howto_s"></summary><ol class="m" id="lwhow" style="padding-left:18px"></ol></details>
<div class="row"><button id="lwsave" data-t="save"></button><button class="s" id="lwjoinbtn" data-t="lw_join"></button><button class="s" id="lwsend" data-t="lw_send"></button><button class="s" id="lwforget" data-t="lw_forget"></button></div></section>

<section class="card" id="sec-wifi"><h2 data-t="wifi"></h2>
<div id="nets"></div><div class="row"><button class="s" id="scan" data-t="scan"></button></div>
<label data-t="ssid"></label><input id="ssid" autocomplete="off">
<label data-t="pass"></label><input id="pass" type="password" autocomplete="new-password">
<div class="row"><button id="wifisave" data-t="connect"></button><span class="m" id="wifistate"></span></div>
<details style="margin-top:12px"><summary class="m" data-t="wmore"></summary><div class="m" data-t="wmore_h" style="margin:6px 0"></div>
<div class="grid"><div><label data-t="ssid2"></label><input id="ssid2" maxlength="32" autocomplete="off"></div><div><label data-t="pass"></label><input id="pass2" type="password" autocomplete="new-password"></div>
<div><label data-t="ssid3"></label><input id="ssid3" maxlength="32" autocomplete="off"></div><div><label data-t="pass"></label><input id="pass3" type="password" autocomplete="new-password"></div></div>
<label class="chk"><input type="checkbox" id="wopen"> <span data-t="wopen"></span></label><div class="m" data-t="wopen_h"></div>
<div class="row"><button id="wsave2" data-t="save"></button></div></details></section>

<section class="card" id="sec-hw" hidden><h2 data-t="hw"></h2><div id="hwchips"></div><table id="hwtab" style="margin-top:8px"></table><div class="m" data-t="hw_h" style="margin-top:6px"></div></section>

<section class="card" id="sec-md"><h2>machsdir</h2>
<label data-t="key"></label><input id="key" type="password" autocomplete="off" placeholder="mdk_…">
<div class="m" data-t="key_h"></div>
<div class="grid"><div><label data-t="name"></label><input id="name" maxlength="24"></div>
<div><label data-t="interval"></label><input id="interval" type="number" min="30" max="86400"></div></div>
<label data-t="server"></label><input id="server">
<div id="opbox" hidden><label class="chk"><input type="checkbox" id="opmode"> <span data-t="ble_on"></span></label>
<div class="m" data-t="op_h"></div>
<div id="scanopts"><label class="chk"><input type="checkbox" id="scan_wifi"> <span data-t="sc_wifi"></span></label>
<label class="chk"><input type="checkbox" id="probes"> <span data-t="sc_probes"></span></label>
<label class="chk"><input type="checkbox" id="commands"> <span data-t="sc_cmd"></span></label></div></div>
<details id="tlsbox" hidden style="margin-top:12px"><summary class="m" data-t="tls"></summary>
<label class="chk"><input type="checkbox" id="tlschk"> <span data-t="tlschk"></span></label><div class="m" data-t="tls_h"></div><div class="m bad" id="tlserr"></div>
<label data-t="ca"></label><textarea id="ca" rows="4" spellcheck="false" autocomplete="off" placeholder="-----BEGIN CERTIFICATE-----"></textarea>
<div class="m ok" id="castate"></div><div class="m" data-t="ca_h"></div><div class="row"><button class="s" id="cadel" data-t="ca_del" hidden></button></div></details></section>

<section class="card" id="sec-mods"><h2 data-t="modules"></h2><div id="mods"></div>
<div class="grid" id="i2c"><div><label>I²C SDA</label><select id="sda"></select></div><div><label>I²C SCL</label><select id="scl"></select></div></div>
<div class="row" id="i2crow" hidden><button class="s" type="button" id="i2cscan" data-t="i2c_scan"></button></div><div class="m" id="i2cres"></div>
<div class="m warn" id="clash"></div></section>

<section class="card"><h2 data-t="device"></h2>
<div id="dispbox" hidden><div class="grid"><div><label data-t="dmode"></label><select id="dmode"><option value="0" data-t="dm0"></option><option value="1" data-t="dm1"></option><option value="2" data-t="dm2"></option></select></div>
<div><label data-t="dsec"></label><input id="dsec" type="number" min="5" max="3600"></div></div><div class="m" data-t="dm_h"></div></div>
<label data-t="uipass"></label><input id="uipass" type="password" autocomplete="new-password">
<div class="m" data-t="uipass_h"></div>
<label data-t="appass"></label><input id="appass" type="password" autocomplete="new-password" minlength="8" maxlength="63">
<div class="m" data-t="appass_h"></div>
<div class="row"><button id="save" data-t="save"></button><button class="s" id="restart" data-t="restart"></button><button class="d" id="reset" data-t="reset"></button></div></section>
<p class="m" style="text-align:center;margin-top:18px">machsdir.io</p>
</main><div id="msg"></div>
<script>
const de=(navigator.language||'').startsWith('de');
const T=de?{tls:'Sicherheit (HTTPS)',tlschk:'Zertifikat des Servers prüfen (empfohlen)',tls_h:'Schützt Geräteschlüssel und Schaltbefehle vor Mitlesern im Netz. Nur für einen eigenen Server mit selbst signiertem Zertifikat ausschalten – besser unten dessen Wurzelzertifikat eintragen. In offenen WLANs wird immer geprüft.',tls_off_q:'Ohne Prüfung kann jemand in deinem Netz den Geräteschlüssel mitlesen und Aktoren schalten. Wirklich ausschalten?',ca:'Eigenes Wurzelzertifikat (PEM, optional)',ca_h:'Nur für einen eigenen Server oder MQTT-Broker, dessen Zertifikat nicht von Let\'s Encrypt, DigiCert, Google, Sectigo oder Amazon stammt. Gilt zusätzlich zu den eingebauten. Leer lassen = unverändert.',ca_set:'Eigenes Zertifikat gespeichert.',ca_del:'Eigenes Zertifikat entfernen',ca_bad:'Das Zertifikat muss mit -----BEGIN CERTIFICATE----- beginnen (höchstens 2500 Zeichen).',tls_err:'Letzter Fehler: ',hw:'Board',hw_h:'Grün = nutzt diese Firmware, grau = vorhanden, aber nicht genutzt.',hw_chip:'Chip',hw_cpu:'Prozessor',hw_flash:'Flash',hw_psram:'PSRAM',hw_ram:'Arbeitsspeicher',hw_sdk:'Software-Basis',hw_reset:'Letzter Neustart',hw_mac:'MAC-Adresse',hw_core:'Kern',hw_cores:'Kerne',hwn:{wifi:'WLAN 2,4 GHz',wifi6:'WLAN 6',"5ghz":'WLAN 5 GHz',ble:'Bluetooth LE',bt:'Bluetooth Classic',thread:'Thread / Zigbee',usb:'USB',eth:'LAN',lora:'LoRa',lorawan:'LoRaWAN',lte:'LTE-M / NB-IoT'},hwu:{otg:'USB direkt am Chip',native:'USB direkt am Chip',jtag:'USB direkt am Chip (seriell)',uart:'USB über Wandler-Chip'},hwr:{power:'Strom eingeschaltet',pin:'Reset-Taste',software:'Neustart durch die Firmware',crash:'Absturz',watchdog:'Watchdog (hing fest)',deepsleep:'Aufwachen aus dem Tiefschlaf',brownout:'Spannungseinbruch',usb:'über USB (z. B. nach dem Flashen)',other:'anderer Grund'},lora:'Funkstrecke (LoRa)',lsend:'Senden',ldata:'Meine Werte jetzt funken',lsettings:'Einstellungen Funk',lmode:'Rolle',lregion:'Region (Funkrecht)',ldbm:'Leistung (dBm)',lgain:'Antennengewinn (dBi)',lsf:'Reichweite (Spreizfaktor)',llaw:'Frequenz, Bandbreite, höchste Leistung und Sendezeit folgen der Region – das Gerät hält die Grenzen selbst ein. Ohne Region sendet es nicht.',lmsg_ph:'Nachricht (max. 160 Zeichen)',lall:'an alle',loff:'aus',lsender:'Sender (misst und funkt)',lreceiver:'Empfänger (gibt ins WLAN weiter)',lrepeater:'Repeater (verlängert die Strecke)',lpick:'– bitte wählen –',lopen:'Netz öffnen (2 Min.)',ljoin:'Einem Netz beitreten',lforget:'Kopplung löschen',lnopair:'Noch nicht gekoppelt. Am Empfänger „Netz öffnen“, dann hier „Einem Netz beitreten“.',lpaired:'Gekoppelt · Netz ',lcode:'Vergleichscode: ',lcode_h:'Auf beiden Geräten muss derselbe Code stehen.',lopen_h:'Netz offen – jetzt am anderen Gerät „Einem Netz beitreten“ drücken. Noch ',ljoin_h:'Suche Netz … am anderen Gerät „Netz öffnen“. Noch ',lreq:'Werte anfordern',lago:'vor ',lnopeers:'Noch keine anderen Geräte gehört.',lduty:'Sendezeit',lnoregion:'Region wählen, sonst bleibt der Funk aus',lfail:'nicht gesendet',ldutyfull:'Sendezeit für diese Stunde aufgebraucht',lack:'✓ angekommen',lme:'ich',lfwd:'weitergereicht',lsf_far:'weit',lsf_fast:'schnell',lforget_q:'Kopplung wirklich löschen?',values:'Messwerte',send:'Jetzt senden',wifi:'WLAN',scan:'Netze suchen',ssid:'WLAN-Name (SSID)',pass:'WLAN-Passwort',connect:'Verbinden',key:'Geräteschlüssel von machsdir',key_h:'Zu finden in machsdir unter Schnittstellen → deine Selbstbau-Schnittstelle. Leer lassen = unverändert.',name:'Name',interval:'Intervall (Sek.)',server:'Server-Adresse',modules:'Module',device:'Gerät',uipass:'Passwort für diese Seite',uipass_h:'Optional. Benutzername: admin. Leer lassen = unverändert, ein Minus (-) entfernt es.',save:'Speichern und neu starten',restart:'Neu starten',reset:'Werkseinstellungen',none:'Noch keine Werte – Module unten einschalten.',set:'gesetzt',notset:'fehlt',saved:'Gespeichert – das Gerät startet neu …',sent:'Gesendet',err:'Fehler',ago:'vor',s:'s',never:'noch nicht gesendet',next:'nächster in',connecting:'Verbinde …',conn_ok:'Verbunden! Wechsle zurück in dein WLAN und öffne ',conn_bad:'Verbindung fehlgeschlagen – Name und Passwort prüfen.',ap:'Einrichtung: Wähle unten dein WLAN und gib das Passwort ein.',apfb:'Das gespeicherte WLAN ist nicht erreichbar. Neues WLAN eintragen oder warten.',reset_q:'Alle Einstellungen löschen (WLAN, Schlüssel, Module)?',dry:'trocken übernehmen',wet:'nass übernehmen',inv:'umkehren (Öffner)',pin:'Pin',found:'gefunden',notfound:'nicht gefunden',clash:'Achtung: Pin mehrfach belegt: ',bat:'Akku',nokey:'Geräteschlüssel fehlt',calok:'Übernommen',tare:'Tara (leer)',kg:'Gewicht übernehmen',grams:'Gramm auf der Waage',zero:'Nullpunkt (ohne Strom)',opmode:'Betriebsart',op0:'Sensor (Messwerte der Module)',op1:'Funk-Scanner (Bluetooth-Geräte in der Nähe)',op2:'Beides',op_h:'Eine Firmware für alles – hier stellst du ein, was das Gerät tut. Der Funk-Scanner meldet Bluetooth-Thermometer, Shelly BLU, RuuviTag u. a. an dieselbe Schnittstelle.',sc_wifi:'Auch WLAN-Netze in Reichweite melden',sc_probes:'Suchende Handys zählen (nur anonyme Anzahl)',sc_cmd:'Befehle der Gerätebrücke ausführen (Bluetooth lesen/schreiben)',scanner:'Scanner',ble:'Bluetooth',lheard:'Funk gehört',appass:'Passwort für das Geräte-WLAN (machsdir-XXXX)',appass_h:'Schützt das eigene WLAN des Geräts (Einrichtung und Notfall, wenn dein WLAN weg ist) – mindestens 8 Zeichen. Ohne Passwort kann sich jeder in Reichweite verbinden. Leer lassen = unverändert, ein Minus (-) entfernt es.',appass_open:'offen – bitte Passwort setzen',appass_short:'Das Passwort für das Geräte-WLAN braucht mindestens 8 Zeichen.',lmsgs:'Nachrichten werden an machsdir weitergegeben.',safe:'Scanner nach Absturz ausgeschaltet – läuft als Sensor weiter',claim_t:'Einrichtungscode',claim_h:'In machsdir unter Geräte → Gerät hinzufügen eingeben – das Gerät holt sich dann seinen Schlüssel selbst.',claim_wait:'Code wird angefordert …',via_lora:'per Funk',via_wifi:'über WLAN',e_lora:'Funk: nicht gesendet',e_pair:'Funk: noch nicht gekoppelt',e_wifi:'kein WLAN',lmsgs_h:'Kurznachrichten',llegal:'⚠️ Die Region muss dem Land entsprechen, in dem das Gerät betrieben wird. Frequenz, Leistung und Sendezeit sind gesetzlich geregelt – eine falsche Einstellung kann andere Funkdienste stören und als Ordnungswidrigkeit oder Straftat verfolgt werden. Verantwortlich für den Betrieb bist du.',lack_t:'Ich habe die Region meines Standorts gewählt und kenne die Regeln.',lack_need:'Bitte bestätige zuerst die Region (Funkrecht).',i2c_scan:'I²C-Bus durchsuchen',i2c_none:'Kein I²C-Modul an. Suchen auf den eingestellten Pins – nur wenn sie nicht anders belegt sind:',i2c_empty:'Nichts gefunden – SDA/SCL vertauscht, falsche Pins, keine 3,3 V oder Masse fehlt?',i2c_found:'Gefunden',copied:'Kopiert',lw:'LoRaWAN (TTN, ChirpStack)',lw_d:'Messwerte über ein LoRaWAN-Netz senden – ohne WLAN oder als Ersatzweg, wenn das WLAN ausfällt. Die Funkstrecke (LoRa) ist dabei aus.',lw_mode:'Betriebsart',lw_off:'Aus',lw_only:'Nur LoRaWAN (WLAN nur zur Einrichtung)',lw_fallback:'WLAN, LoRaWAN als Ersatzweg',copy:'Kopieren',lw_gen:'Neu erzeugen',lw_key_h:'Leer lassen = bisheriger Schlüssel bleibt. Nach „Neu erzeugen“ einmal kopieren und in TTN/ChirpStack eintragen.',lw_sleep:'Tiefschlaf zwischen den Messungen (Akku)',lw_sleep_h:'Nur bei „Nur LoRaWAN“. Die Weboberfläche ist dann nur 5 Min. nach dem Einschalten oder nach Drücken der Taste PRG erreichbar; Aktoren gehen nicht.',lw_adr:'Datenrate automatisch anpassen (ADR)',lw_howto_s:'So richtest du das Gerät in TTN ein',lw_join:'Jetzt anmelden',lw_send:'Messwerte senden',lw_forget:'Sitzung vergessen',lw_joined:'verbunden',lw_joining:'meldet sich an …',lw_err:'Fehler',lw_up:'gesendet',lw_down:'empfangen',lw_min:'kürzestes Intervall (Fair Use)',lw_nokey:'AppKey fehlt',lw_noregion:'Region wählen',lw_noaccept:'keine Antwort vom Netz – Gerät in TTN angelegt? Gateway in Reichweite?',lw_how:['In TTN eine Anwendung öffnen → „Register end device“ → „Enter end device specifics manually“.','Frequenzplan wie die Region hier (z. B. „Europe 863-870 MHz (SF9 for RX2)“), LoRaWAN-Version 1.0.4, Regional Parameters RP002-1.0.3.','DevEUI, JoinEUI und AppKey von hier eintragen (Kopieren-Knöpfe).','Optional: unter „Payload formatters → Uplink“ den machsdir-Formatter einfügen (machsdir.io/downloads/fw/lorawan-formatter.js).','In machsdir eine TTN-Schnittstelle anlegen und den Webhook in TTN eintragen – machsdir entschlüsselt die Werte selbst.','Hier speichern und „Jetzt anmelden“.'],fwn_t:'Firmware {v} ist verfügbar.',fwn_btn:'In machsdir aktualisieren',fwn_d:'Öffnet machsdir mit vorausgewähltem Board – Gerät per USB-Kabel an den Computer anschließen (Chrome/Edge). Einstellungen bleiben erhalten.',i2c_unknown:'Unbekannter Sensor – noch nicht unterstützt (wird an machsdir gemeldet, wenn ein I²C-Modul an ist)',i2c_disp:'Display',i2c_active:'aktiv',i2c_nochip:'Modul an, Chip aber nicht erkannt',i2c_off:'erkannt, Modul aus –',i2c_switch:'einschalten',i2c_onmsg:'Modul eingeschaltet – Pins prüfen und unten speichern.',i2c_force:'Trotzdem suchen',wz_t:'Einrichtung',wz_step:'Schritt',wz1:'Geräte-WLAN absichern',wz2:'Dein WLAN',wz3:'Mit machsdir verbinden',wz4:'Module und Funk',wz1_h:'Das eigene WLAN des Geräts (machsdir-XXXX) bekommt dieses Passwort. Notiere es oder mach ein Foto – du brauchst es, wenn dein WLAN einmal weg ist. Vergessen? Werkseinstellungen (Taste 6 s halten).',wz1_own:'Lieber ein eigenes Passwort (mind. 8 Zeichen)',wz1_ph:'leer = Vorschlag übernehmen',wz_back:'Zurück',wz_next:'Weiter',wz_done:'Fertig',wz_skip:'Überspringen',wz_fin:'Fertig eingerichtet',wz_fin_h:'Passwort des Geräte-WLANs – bitte notieren:',wz_fin_r:'Das Gerät startet jetzt neu. Danach erreichst du es über dein WLAN oder wieder über das Geräte-WLAN mit diesem Passwort.',wz_ok:'Verstanden',wz_lora:'Funkstrecke (LoRa)',aps_t:'Das eigene WLAN des Geräts ({ssid}) hat noch kein Passwort – jeder in Reichweite kann sich verbinden. (Gemeint ist nicht dein Heim-WLAN und nicht das Passwort für diese Seite.)',aps_btn:'Mit Passwort absichern',aps_done:'Neues Passwort des Geräte-WLANs (gilt nach dem Neustart):'}
:{tls:'Security (HTTPS)',tlschk:'Verify the server certificate (recommended)',tls_h:'Protects the device key and switching commands from eavesdroppers on the network. Only turn off for your own server with a self-signed certificate – better enter its root certificate below. Open Wi-Fi networks are always verified.',tls_off_q:'Without verification someone on your network can read the device key and switch actuators. Really turn it off?',ca:'Own root certificate (PEM, optional)',ca_h:'Only for your own server or MQTT broker whose certificate is not from Let\'s Encrypt, DigiCert, Google, Sectigo or Amazon. Applies in addition to the built-in ones. Leave empty = unchanged.',ca_set:'Own certificate saved.',ca_del:'Remove own certificate',ca_bad:'The certificate must start with -----BEGIN CERTIFICATE----- (max. 2500 characters).',tls_err:'Last error: ',hw:'Board',hw_h:'Green = used by this firmware, grey = available but not used.',hw_chip:'Chip',hw_cpu:'Processor',hw_flash:'Flash',hw_psram:'PSRAM',hw_ram:'Memory (RAM)',hw_sdk:'Software base',hw_reset:'Last restart',hw_mac:'MAC address',hw_core:'core',hw_cores:'cores',hwn:{wifi:'Wi-Fi 2.4 GHz',wifi6:'Wi-Fi 6',"5ghz":'Wi-Fi 5 GHz',ble:'Bluetooth LE',bt:'Bluetooth Classic',thread:'Thread / Zigbee',usb:'USB',eth:'Ethernet',lora:'LoRa',lorawan:'LoRaWAN',lte:'LTE-M / NB-IoT'},hwu:{otg:'native USB',native:'native USB',jtag:'native USB (serial)',uart:'USB via converter chip'},hwr:{power:'Power on',pin:'Reset button',software:'Restarted by firmware',crash:'Crash',watchdog:'Watchdog (got stuck)',deepsleep:'Wake from deep sleep',brownout:'Voltage drop',usb:'via USB (e.g. after flashing)',other:'Other reason'},lora:'Radio link (LoRa)',lsend:'Send',ldata:'Send my readings now',lsettings:'Radio settings',lmode:'Role',lregion:'Region (radio rules)',ldbm:'Power (dBm)',lgain:'Antenna gain (dBi)',lsf:'Range (spreading factor)',llaw:'Frequency, bandwidth, maximum power and airtime follow the region – the device keeps to the limits itself. Without a region it does not transmit.',lmsg_ph:'Message (max. 160 characters)',lall:'to all',loff:'off',lsender:'Sender (measures and transmits)',lreceiver:'Receiver (passes on to Wi-Fi)',lrepeater:'Repeater (extends the link)',lpick:'– please choose –',lopen:'Open network (2 min.)',ljoin:'Join a network',lforget:'Delete pairing',lnopair:'Not paired yet. Press “Open network” on the receiver, then “Join a network” here.',lpaired:'Paired · network ',lcode:'Comparison code: ',lcode_h:'Both devices must show the same code.',lopen_h:'Network open – now press “Join a network” on the other device. Remaining ',ljoin_h:'Looking for a network … press “Open network” on the other device. Remaining ',lreq:'Request readings',lago:'',lnopeers:'No other devices heard yet.',lduty:'Airtime',lnoregion:'Choose a region, otherwise the radio stays off',lfail:'not sent',ldutyfull:'Airtime for this hour used up',lack:'✓ delivered',lme:'me',lfwd:'forwarded',lsf_far:'far',lsf_fast:'fast',lforget_q:'Really delete the pairing?',values:'Readings',send:'Send now',wifi:'Wi-Fi',scan:'Scan networks',ssid:'Wi-Fi name (SSID)',pass:'Wi-Fi password',connect:'Connect',key:'Device key from machsdir',key_h:'Find it in machsdir under Integrations → your DIY integration. Leave empty = unchanged.',name:'Name',interval:'Interval (sec.)',server:'Server address',modules:'Modules',device:'Device',uipass:'Password for this page',uipass_h:'Optional. User name: admin. Leave empty = unchanged, a dash (-) removes it.',save:'Save and restart',restart:'Restart',reset:'Factory reset',none:'No readings yet – switch on modules below.',set:'set',notset:'missing',saved:'Saved – the device restarts …',sent:'Sent',err:'Error',ago:'',s:'s ago',never:'not sent yet',next:'next in',connecting:'Connecting …',conn_ok:'Connected! Switch back to your Wi-Fi and open ',conn_bad:'Connection failed – check name and password.',ap:'Setup: pick your Wi-Fi below and enter the password.',apfb:'The saved Wi-Fi cannot be reached. Enter a new one or wait.',reset_q:'Delete all settings (Wi-Fi, key, modules)?',dry:'take as dry',wet:'take as wet',inv:'invert (NC)',pin:'Pin',found:'found',notfound:'not found',clash:'Warning: pin used twice: ',bat:'Battery',nokey:'device key missing',calok:'Taken',tare:'Tare (empty)',kg:'Take weight',grams:'grams on the scale',zero:'Zero (no current)',opmode:'Operating mode',op0:'Sensor (module readings)',op1:'Radio scanner (Bluetooth devices nearby)',op2:'Both',op_h:'One firmware for everything – choose here what the device does. The radio scanner reports Bluetooth thermometers, Shelly BLU, RuuviTag and more to the same integration.',sc_wifi:'Also report Wi-Fi networks in range',sc_probes:'Count phones searching for Wi-Fi (anonymous count only)',sc_cmd:'Run device-bridge commands (Bluetooth read/write)',scanner:'Scanner',ble:'Bluetooth',lheard:'Radio heard',appass:'Password for the device Wi-Fi (machsdir-XXXX)',appass_h:'Protects the device\'s own Wi-Fi (setup and fallback when your Wi-Fi is gone) – at least 8 characters. Without a password anyone in range can connect. Leave empty = unchanged, a dash (-) removes it.',appass_open:'open – please set a password',appass_short:'The device Wi-Fi password needs at least 8 characters.',lmsgs:'Messages are passed on to machsdir.',safe:'Scanner switched off after a crash – running as a sensor',claim_t:'Setup code',claim_h:'Enter it in machsdir under Devices → Add device – the device then fetches its key by itself.',claim_wait:'Requesting code …',via_lora:'by radio',via_wifi:'via Wi-Fi',e_lora:'radio: not sent',e_pair:'radio: not paired yet',e_wifi:'no Wi-Fi',lmsgs_h:'Short messages',llegal:'⚠️ The region must match the country in which the device is operated. Frequency, power and airtime are regulated by law – a wrong setting can disturb other radio services and may be prosecuted as an administrative or criminal offence. You are responsible for operating the device.',lack_t:'I chose the region of my location and know the rules.',lack_need:'Please confirm the region first (radio rules).',i2c_scan:'Scan I²C bus',i2c_none:'No I²C module on. Scan on the configured pins – only if they are not used otherwise:',i2c_empty:'Nothing found – SDA/SCL swapped, wrong pins, no 3.3 V or missing ground?',i2c_found:'Found',copied:'Copied',lw:'LoRaWAN (TTN, ChirpStack)',lw_d:'Send readings over a LoRaWAN network – without Wi-Fi or as a fallback when Wi-Fi fails. The radio link (LoRa) is off meanwhile.',lw_mode:'Mode',lw_off:'Off',lw_only:'LoRaWAN only (Wi-Fi just for setup)',lw_fallback:'Wi-Fi, LoRaWAN as fallback',copy:'Copy',lw_gen:'Generate',lw_key_h:'Leave empty = keep the current key. After “Generate”, copy it once into TTN/ChirpStack.',lw_sleep:'Deep sleep between readings (battery)',lw_sleep_h:'Only with “LoRaWAN only”. The web interface is then reachable only for 5 min after power-on or after pressing PRG; actuators do not work.',lw_adr:'Adapt data rate automatically (ADR)',lw_howto_s:'How to set up the device in TTN',lw_join:'Join now',lw_send:'Send readings',lw_forget:'Forget session',lw_joined:'joined',lw_joining:'joining …',lw_err:'Error',lw_up:'sent',lw_down:'received',lw_min:'shortest interval (fair use)',lw_nokey:'AppKey missing',lw_noregion:'Choose a region',lw_noaccept:'no answer from the network – device registered in TTN? Gateway in range?',lw_how:['In TTN open an application → “Register end device” → “Enter end device specifics manually”.','Frequency plan as the region here (e.g. “Europe 863-870 MHz (SF9 for RX2)”), LoRaWAN version 1.0.4, Regional Parameters RP002-1.0.3.','Enter DevEUI, JoinEUI and AppKey from here (copy buttons).','Optional: paste the machsdir formatter under “Payload formatters → Uplink” (machsdir.io/downloads/fw/lorawan-formatter.js).','In machsdir create a TTN connection and add the webhook in TTN – machsdir decodes the readings itself.','Save here and press “Join now”.'],fwn_t:'Firmware {v} is available.',fwn_btn:'Update in machsdir',fwn_d:'Opens machsdir with the board preselected – connect the device to the computer by USB (Chrome/Edge). Settings are kept.',i2c_unknown:'Unknown sensor – not supported yet (reported to machsdir while an I²C module is on)',i2c_disp:'Display',i2c_active:'active',i2c_nochip:'module on, but chip not recognised',i2c_off:'detected, module off –',i2c_switch:'switch on',i2c_onmsg:'Module switched on – check the pins and save below.',i2c_force:'Scan anyway',wz_t:'Setup',wz_step:'Step',wz1:'Secure the device Wi-Fi',wz2:'Your Wi-Fi',wz3:'Connect to machsdir',wz4:'Modules and radio',wz1_h:'The device’s own Wi-Fi (machsdir-XXXX) gets this password. Write it down or take a photo – you need it if your Wi-Fi is ever gone. Forgotten? Factory reset (hold the button for 6 s).',wz1_own:'Rather use my own password (min. 8 characters)',wz1_ph:'empty = use the suggestion',wz_back:'Back',wz_next:'Next',wz_done:'Finish',wz_skip:'Skip',wz_fin:'Setup complete',wz_fin_h:'Password of the device Wi-Fi – please write it down:',wz_fin_r:'The device restarts now. Afterwards you reach it via your Wi-Fi or again via the device Wi-Fi with this password.',wz_ok:'Got it',wz_lora:'Radio link (LoRa)',aps_t:'The device’s own Wi-Fi ({ssid}) has no password yet – anyone in range can connect. (This is not your home Wi-Fi and not the password for this page.)',aps_btn:'Secure with a password',aps_done:'New password of the device Wi-Fi (applies after the restart):'};
Object.assign(T,de?{acts:'Ausgänge (Aktoren)',aset:'Ausgänge einrichten',aset_h:'Relais schalten an/aus, Impuls drückt kurz (z. B. Garagentor), Dimmer/PWM regelt 0–100 %. „Umgekehrt“ für Relaisplatinen, die bei LOW schalten. Nach dem Speichern erscheinen die Ausgänge in machsdir als Bausteine.',aadd:'+ Ausgang',aname:'Name (a–z, 0–9, _)',arelay:'Relais',apulse:'Impuls',apwm:'Dimmer/PWM',ainv:'umgekehrt',ams:'ms',adel:'entfernen',aon:'an',aoff:'aus',apress:'Impuls',amqtt:'MQTT-Broker',amqtt_h:'auto = wie von machsdir vorgegeben, off = nur HTTP (alle 10 s), oder eigener Broker host:port.',amq_on:'MQTT verbunden – schaltet sofort',amq_off:'HTTP – neue Befehle alle 10 s',amq_err:'MQTT nicht erreichbar (Fehler {e}) – HTTP alle 10 s',aname_bad:'Name ungültig oder doppelt: ',anone:'Noch keine Ausgänge – unten unter „Ausgänge einrichten“ anlegen.',aerr:'Ausgänge ungültig (Name, Pin doppelt oder nicht als Ausgang nutzbar).',afs:'Aus nach so vielen Minuten ohne Verbindung zu machsdir (leer = nie)',afs_ph:'Min.',atripped:'aus – Verbindung verloren',afs_info:'Sicherheitsabschaltung: Relais und Dimmer mit Minutenangabe gehen aus, wenn so lange keine Verbindung zu machsdir besteht und nicht am Gerät geschaltet wurde. Sie bleiben aus, bis ein neuer Befehl kommt.'}
:{acts:'Outputs (actuators)',aset:'Set up outputs',aset_h:'Relay switches on/off, pulse presses briefly (e.g. garage door), dimmer/PWM sets 0–100 %. “Inverted” for relay boards that switch on LOW. After saving, the outputs appear in machsdir as modules.',aadd:'+ Output',aname:'Name (a–z, 0–9, _)',arelay:'Relay',apulse:'Pulse',apwm:'Dimmer/PWM',ainv:'inverted',ams:'ms',adel:'remove',aon:'on',aoff:'off',apress:'Pulse',amqtt:'MQTT broker',amqtt_h:'auto = as provided by machsdir, off = HTTP only (every 10 s), or your own broker host:port.',amq_on:'MQTT connected – switches instantly',amq_off:'HTTP – new commands every 10 s',amq_err:'MQTT unreachable (error {e}) – HTTP every 10 s',aname_bad:'Name invalid or duplicate: ',anone:'No outputs yet – add them below under “Set up outputs”.',aerr:'Outputs invalid (name, pin duplicate or not usable as output).',afs:'Off after this many minutes without connection to machsdir (empty = never)',afs_ph:'min',atripped:'off – connection lost',afs_info:'Safety switch-off: relays and dimmers with a minute value turn off if there is no connection to machsdir for that long and nothing was switched on the device. They stay off until a new command arrives.'});
Object.assign(T,de?{wmore:'Weitere WLANs & Ausweichwege',wmore_h:'Findet das Gerät sein WLAN nicht, probiert es diese der Reihe nach. Klappt nichts, puffert es bis zu 48 Messungen und sendet sie später nach. Heltec: in der Funkstrecke die Rolle „Automatisch“ wählen – dann geht es ohne WLAN über ein anderes Gerät per Funk.',ssid2:'WLAN 2 (Name)',ssid3:'WLAN 3 (Name)',wopen:'Offene WLANs nutzen (z. B. Freifunk)',wopen_h:'Nur Netze ohne Passwort; dort prüft das Gerät das Zertifikat von machsdir. Netze mit Anmeldeseite (Hotel, Café) klappen nicht.',dmode:'Display',dm0:'Immer an',dm1:'Aus nach Anzeigedauer (Taste weckt)',dm2:'Nur bei Ereignis an',dsec:'Anzeigedauer (Sek.)',dm_h:'Ereignisse: Taste PRG, Nachricht, Kopplung, Sendefehler, Ausgang. Spart Strom im Akkubetrieb.',lauto:'Automatisch (WLAN, sonst Funk)',ble_on:'Bluetooth-Geräte in der Nähe melden (Funk-Scanner)',op_h:'Zusätzlich zu den Modulen: Bluetooth-Thermometer, Shelly BLU, RuuviTag u. a. in Reichweite erscheinen als eigene Geräte in machsdir.',nopen:'offenes WLAN',nbuf:'gepuffert',nlora:'über LoRa'}
:{wmore:'More Wi-Fi networks & fallbacks',wmore_h:'If the device cannot find its Wi-Fi, it tries these in turn. If nothing works it buffers up to 48 readings and sends them later. Heltec: choose the role "Automatic" in the radio link – then it goes over another device by radio without Wi-Fi.',ssid2:'Wi-Fi 2 (name)',ssid3:'Wi-Fi 3 (name)',wopen:'Use open Wi-Fi networks (e.g. Freifunk)',wopen_h:'Only networks without a password; there the device checks the machsdir certificate. Networks with a login page (hotel, café) do not work.',dmode:'Display',dm0:'Always on',dm1:'Off after display time (button wakes)',dm2:'On only for events',dsec:'Display time (sec.)',dm_h:'Events: PRG button, message, pairing, send error, output. Saves power on battery.',lauto:'Automatic (Wi-Fi, else radio)',ble_on:'Report Bluetooth devices nearby (radio scanner)',op_h:'In addition to the modules: Bluetooth thermometers, Shelly BLU, RuuviTag and more in range appear as their own devices in machsdir.',nopen:'open Wi-Fi',nbuf:'buffered',nlora:'via LoRa'});
const L=(d,e)=>de?d:(e||d),G=(d,e)=>['#',L(d,e)],P=(k,kind,d,e)=>[k,kind,L(d,e)];
const PIN=P('','','Pin')[2],UR=[P('uart_rx','in','RX ← TX'),P('uart_tx','dig','TX → RX')];
const MODS=[
 G('Klima & Luft','Climate & air'),
 ['ds18b20',L('Temperatur (DS18B20)','Temperature (DS18B20)'),[P('ds_pin','dig',PIN)]],
 ['dht',L('Temperatur/Feuchte (DHT22/DHT11)','Temp./humidity (DHT22/DHT11)'),[P('dht_pin','dig',PIN),P('dht_type','sel:22=DHT22|11=DHT11','Typ','Type')]],
 ['bme280',L('Klima (BME280/BMP280)','Climate (BME280/BMP280)'),[]],
 ['sht',L('Klima (SHT3x/SHT4x)','Climate (SHT3x/SHT4x)'),[]],
 ['aht20',L('Klima (AHT20/AHT10)','Climate (AHT20/AHT10)'),[]],
 ['bme680',L('Klima + Luftgüte (BME680)','Climate + air quality (BME680)'),[]],
 ['scd4x','CO₂ (SCD40/SCD41)',[]],
 ['mhz19','CO₂ (MH-Z19)',UR],
 ['sgp',L('Luftgüte (SGP30/SGP40)','Air quality (SGP30/SGP40)'),[]],
 G('Licht','Light'),
 ['bh1750',L('Helligkeit (BH1750, TSL2561, APDS-99x0, VEML7700)','Brightness (BH1750, TSL2561, APDS-99x0, VEML7700)'),[]],
 ['tsl2591',L('Helligkeit hell/dunkel (TSL2591)','Brightness wide range (TSL2591)'),[]],
 ['ldr',L('Helligkeit einfach (LDR)','Simple brightness (LDR)'),[P('ldr_pin','adc',PIN)]],
 G('Bewegung, Abstand, Gewicht','Motion, distance, weight'),
 ['pir',L('Bewegung (PIR)','Motion (PIR)'),[P('pir_pin','in',PIN)]],
 ['contact',L('Tür/Fenster, Taster','Door/window, button'),[P('contact_pin','in',PIN),P('contact_inv','chk',T.inv)]],
 ['hcsr04',L('Abstand (HC-SR04, JSN-SR04T)','Distance (HC-SR04, JSN-SR04T)'),[P('trig','dig','TRIG'),P('echo','in','ECHO')]],
 ['vl53',L('Abstand Laser (VL53L0X/L1X)','Laser distance (VL53L0X/L1X)'),[]],
 ['mpu6050',L('Neigung/Vibration (MPU6050)','Tilt/vibration (MPU6050)'),[]],
 ['hx711',L('Gewicht (HX711)','Weight (HX711)'),[P('hx_dt','in','DT'),P('hx_sck','dig','SCK')]],
 G('Energie & Wasser','Energy & water'),
 ['ina',L('Gleichstrom (INA219/INA226)','DC current (INA219/INA226)'),[P('ina_shunt','num','Shunt (mΩ)')]],
 ['acs712',L('Strom (ACS712)','Current (ACS712)'),[P('acs_pin','adc',PIN),P('acs_sens','sel:185=5 A|100=20 A|66=30 A','Modell','Model'),P('acs_ac','chk','Wechselstrom','Alternating current')]],
 ['pulse',L('Impulse (S0, Durchfluss, Regen)','Pulses (S0, flow, rain)'),[P('pulse_pin','in',PIN),P('pulse_kind',L('sel:0=Strom (S0)|1=Wasser|2=Regen|3=Zähler','sel:0=Power (S0)|1=Water|2=Rain|3=Counter'),'Art','Kind'),P('pulse_per','num','Impulse pro kWh / Liter / mm','Pulses per kWh / litre / mm')]],
 ['leak',L('Wasser-/Regenmelder','Water/rain detector'),[P('leak_pin','in',PIN),P('leak_inv','chk',T.inv)]],
 ['soil',L('Bodenfeuchte','Soil moisture'),[P('soil_pin','adc',PIN)]],
 G('Feinstaub, Gas, Hitze','Particulates, gas, heat'),
 ['sds011',L('Feinstaub (SDS011)','Particulates (SDS011)'),UR],
 ['pms5003',L('Feinstaub (PMS5003/7003)','Particulates (PMS5003/7003)'),UR],
 ['mq',L('Gas (MQ-2/MQ-135)','Gas (MQ-2/MQ-135)'),[P('mq_pin','adc',PIN)]],
 ['gps',L('GPS-Empfänger (NMEA; Heltec V4: GNSS-Buchse)','GPS receiver (NMEA; Heltec V4: GNSS socket)'),[P('gps_rx','in','RX ← TX'),P('gps_tx','dig','TX → RX')]],
 ['max6675',L('Thermoelement (MAX6675)','Thermocouple (MAX6675)'),[P('spi_sck','dig','SCK'),P('spi_miso','in','SO'),P('spi_cs','dig','CS')]],
 ['max31865','PT100/PT1000 (MAX31865)',[P('spi_sck','dig','SCK'),P('spi_miso','in','SDO'),P('spi_mosi','dig','SDI'),P('spi_cs','dig','CS'),P('rtd_r0','sel:100=PT100|1000=PT1000','Fühler','Probe'),P('rtd_ref','num','Referenz (Ω)','Reference (Ω)'),P('rtd_wires','sel:2=2|3=3|4=4','Leiter','Wires')]]];
const I2C=['bh1750','bme280','sht','aht20','bme680','scd4x','sgp','ina','vl53','mpu6050','tsl2591'];
const UNIT={temperature:'°C',humidity:'%',pressure:'hPa',illuminance:'lx',moisture:'%',raw_mv:'mV',light:'%',distance:'cm',co2:'ppm',eco2:'ppm',tvoc:'ppb',pm1:'µg/m³',pm25:'µg/m³',pm10:'µg/m³',voltage:'V',current:'A',power:'W',energy:'kWh',flow:'l/min',volume:'l',rain:'mm',rain_rate:'mm/h',per_min:'/min',weight:'kg',pitch:'°',roll:'°',vibration:'g',gas:'%',gas_resistance:'kΩ',resistance:'Ω'};
const $=id=>document.getElementById(id);
document.querySelectorAll('[data-t]').forEach(e=>e.textContent=T[e.dataset.t]);
let S=null,first=true;
function msg(t){const m=$('msg');m.textContent=t;m.style.display='block';clearTimeout(msg.h);msg.h=setTimeout(()=>m.style.display='none',4000)}
async function api(p,b){const o=b===undefined?{}:{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(b)};const r=await fetch(p,o);if(!r.ok)throw new Error(r.status);return r.json()}
function pn(kind,p){const n=S&&S.pin_names&&S.pin_names[kind];return n&&n[p]!==undefined?n[p]:'GPIO '+p}
function opts(sel,list,val,kind){sel.innerHTML='';list.forEach(p=>{const o=document.createElement('option');o.value=p;o.textContent=pn(kind,p);sel.appendChild(o)});if(!list.includes(val)){const o=document.createElement('option');o.value=val;o.textContent=pn(kind,val);sel.appendChild(o)}sel.value=val}
function buildMods(c,pins,found){const box=$('mods');box.innerHTML='';MODS.forEach(([k,n,ps])=>{if(k==='#'){box.insertAdjacentHTML('beforeend','<div class="mg">'+n+'</div>');return}
 const d=document.createElement('div');d.className='mod';let f=found[k],st='';
 if(c[k]&&f!==undefined)st=(f&&f!==0)?(' · '+(typeof f==='string'?f+' ':'')+(typeof f==='number'&&k==='ds18b20'?f+'× ':'')+T.found):(' · '+T.notfound+(found[k+'_hint']?' ('+found[k+'_hint']+')':''));
 d.innerHTML='<div class="mh"><input type="checkbox" id="m_'+k+'"'+(c[k]?' checked':'')+'><b>'+n+'</b><span class="m '+(st.includes(T.notfound)?'bad':'ok')+'">'+st+'</span></div><div class="mb"></div>';
 box.appendChild(d);const b=d.querySelector('.mb');
 ps.forEach(([pk,kind,lab])=>{let e;if(kind==='chk'){b.insertAdjacentHTML('beforeend','<div class="mh" style="margin-top:8px"><input type="checkbox" data-k="'+pk+'"'+(c[pk]?' checked':'')+'><label>'+lab+'</label></div>');return}
  const l=document.createElement('label');l.textContent=lab;b.appendChild(l);
  if(kind==='num'){e=document.createElement('input');e.type='number';e.step='any';e.value=c[pk]}
  else if(kind.startsWith('sel:')){e=document.createElement('select');kind.slice(4).split('|').forEach(o=>{const[v,t]=o.split('=');e.insertAdjacentHTML('beforeend','<option value="'+v+'">'+t+'</option>')});e.value=String(c[pk])}
  else{e=document.createElement('select');e.dataset.pin=1;opts(e,pins[kind]||[],c[pk],kind)}
  e.dataset.k=pk;e.onchange=()=>{document.querySelectorAll('[data-k="'+pk+'"]').forEach(x=>{if(x!==e)x.value=e.value});clash()};b.appendChild(e)});
 if(k==='soil')b.insertAdjacentHTML('beforeend','<div class="row"><button class="s" type="button" data-cal="dry">'+T.dry+'</button><button class="s" type="button" data-cal="wet">'+T.wet+'</button><span class="m" id="soilcal">'+c.soil_dry+' / '+c.soil_wet+' mV</span></div>');
 if(k==='hx711')b.insertAdjacentHTML('beforeend','<div class="row"><button class="s" type="button" data-cal="tare">'+T.tare+'</button><input id="grams" type="number" min="1" style="width:110px" placeholder="1000"><button class="s" type="button" data-cal="weight">'+T.kg+'</button><span class="m" id="hxcal"></span></div><div class="m">'+T.grams+'</div>');
 if(k==='acs712')b.insertAdjacentHTML('beforeend','<div class="row"><button class="s" type="button" data-cal="zero">'+T.zero+'</button><span class="m">'+(c.acs_zero||'–')+' mV</span></div>');
 const cb=d.querySelector('input');const tog=()=>{b.hidden=!cb.checked||!b.childElementCount;showI2c();clash()};cb.onchange=tog;tog()});
 box.querySelectorAll('[data-cal]').forEach(x=>x.onclick=()=>calib(x.dataset.cal));
 opts($('sda'),pins.dig,c.sda);opts($('scl'),pins.dig,c.scl);$('sda').onchange=$('scl').onchange=clash;showI2c();clash()}
function showI2c(){$('i2c').hidden=!I2C.some(k=>($('m_'+k)||{}).checked)}
function collectMods(){const m={};MODS.forEach(([k])=>{if(k!=='#')m[k]=!!($('m_'+k)||{}).checked});
 const els=[...document.querySelectorAll('#mods [data-k]')];[false,true].forEach(h=>els.forEach(e=>{const k=e.dataset.k;if(!!e.closest('.mb').hidden!==h||k in m)return;
  m[k]=e.type==='checkbox'?e.checked:(e.type==='number'?parseFloat(e.value)||0:+e.value)}));
 if($('sda').value)m.sda=+$('sda').value;if($('scl').value)m.scl=+$('scl').value;return m}
function clash(){const m=collectMods(),used={},dup=[];
 MODS.forEach(([k,,ps])=>{if(k==='#'||!m[k])return;ps.forEach(([pk,kind])=>{if(!['dig','in','adc'].includes(kind))return;const p=m[pk];if(p===undefined||isNaN(p))return;if(used[p]&&used[p]!==pk)dup.push(p);used[p]=pk})});
 if(I2C.some(k=>m[k]))[m.sda,m.scl].forEach(p=>{if(used[p])dup.push(p);used[p]='i2c'});
 const r=(S&&S.reserved)||[];Object.keys(used).forEach(p=>{if(r.includes(+p))dup.push(p)});
 $('clash').textContent=dup.length?T.clash+[...new Set(dup)].map(p=>pn('dig',p)).join(', '):''}
function aRow(a){const d=document.createElement('div');d.className='arow';
 d.innerHTML='<input data-a="key" maxlength="24" placeholder="'+T.aname+'" value="'+esc(a.key||'')+'"><select data-a="t"><option value="relay">'+T.arelay+'</option><option value="pulse">'+T.apulse+'</option><option value="pwm">'+T.apwm+'</option></select><select data-a="pin"></select>'+
 '<label class="chk" style="margin:0"><input type="checkbox" data-a="inv"'+(a.inv?' checked':'')+'> '+T.ainv+'</label><input data-a="ms" type="number" min="50" max="30000" style="width:80px" title="'+T.ams+'" value="'+(a.ms||500)+'"><input data-a="fs" type="number" min="0" max="1440" style="width:80px" title="'+T.afs+'" placeholder="'+T.afs_ph+'" value="'+(a.fs||'')+'"><button class="s" type="button" title="'+T.adel+'">✕</button>';
 d.querySelector('[data-a=t]').value=a.t||'relay';opts(d.querySelector('[data-a=pin]'),(S.pins&&S.pins.dig||[]).filter(p=>!(S.reserved||[]).includes(p)),a.pin===undefined?'':a.pin,'dig');
 const ms=d.querySelector('[data-a=ms]'),fs=d.querySelector('[data-a=fs]'),t=d.querySelector('[data-a=t]');const sh=()=>{ms.style.display=t.value==='pulse'?'':'none';fs.style.display=t.value==='pulse'?'none':''};t.onchange=sh;sh();
 d.querySelector('button').onclick=()=>{d.remove();aCheck()};d.oninput=aCheck;$('arows').appendChild(d)}
function aSpec(){const bad=[],seen={},out=[];document.querySelectorAll('#arows .arow').forEach(r=>{const g=k=>r.querySelector('[data-a='+k+']');const k=g('key').value.trim();
 if(!/^[a-z0-9_]{1,24}$/.test(k)||seen[k]){bad.push(k||'?');return}seen[k]=1;const t=g('t').value;const f=Math.max(0,Math.min(1440,parseInt(g('fs').value)||0));out.push(k+':'+t+':'+g('pin').value+':'+(g('inv').checked?1:0)+(t==='pulse'?':'+(+g('ms').value||500):(f?':0:'+f:'')))});return{spec:out.join(';'),bad}}
function aCheck(){const {bad}=aSpec(),pins={},dup=[];document.querySelectorAll('#arows [data-a=pin]').forEach(s=>{if(pins[s.value])dup.push(s.value);pins[s.value]=1});
 const m=collectMods();MODS.forEach(([k,,ps])=>{if(k==='#'||!m[k])return;ps.forEach(([pk,kind])=>{if(['dig','in','adc'].includes(kind)&&pins[m[pk]])dup.push(m[pk])})});
 if(I2C.some(k=>m[k]))[m.sda,m.scl].forEach(p=>{if(pins[p])dup.push(p)});
 $('aclash').textContent=(bad.length?T.aname_bad+bad.join(', ')+' ':'')+(dup.length?T.clash+[...new Set(dup)].map(p=>pn('dig',p)).join(', '):'')}
function renderAct(a){const sec=$('sec-act');if(!a){sec.hidden=true;return}sec.hidden=false;const box=$('alist');
 if(!(box.contains(document.activeElement)&&document.activeElement.type==='range')){box.innerHTML=a.list.length?'':'<div class="m">'+T.anone+'</div>';
 a.list.forEach(x=>{const d=document.createElement('div');d.className='act';const k=esc(x.key);
  if(x.t==='pwm')d.innerHTML='<b>'+k+'</b><input type="range" min="0" max="100" value="'+x.val+'"><span class="m" style="width:44px;text-align:right">'+x.val+' %</span>';
  else if(x.t==='pulse')d.innerHTML='<b>'+k+'</b><span class="m">'+(x.on?'●':'○')+'</span><button type="button">'+T.apress+' ('+x.ms+' ms)</button>';
  else d.innerHTML='<b>'+k+'</b><span class="seg"><button type="button" data-v="0"'+(x.on?'':' class="on"')+'>'+T.aoff+'</button><button type="button" data-v="1"'+(x.on?' class="on"':'')+'>'+T.aon+'</button></span>';
  d.querySelectorAll('button').forEach(b=>b.onclick=()=>aSet(x.key,x.t==='pulse'?true:b.dataset.v==='1'));
  const rg=d.querySelector('input[type=range]');if(rg){rg.oninput=()=>{rg.nextSibling.textContent=rg.value+' %'};rg.onchange=()=>aSet(x.key,+rg.value)}
  if(x.tripped)d.insertAdjacentHTML('beforeend','<span class="m" style="color:#b45309">'+T.atripped+'</span>');else if(x.fs)d.insertAdjacentHTML('beforeend','<span class="m" title="'+T.afs+'">⏻ '+x.fs+' min</span>');
  box.appendChild(d)})}
 $('amq').textContent=a.mqtt?T.amq_on+' ('+a.mqtt_host+')':(a.mqtt_err&&a.mqtt_host?T.amq_err.replace('{e}',a.mqtt_err):T.amq_off);
 if(!$('arows').dataset.done){$('arows').dataset.done=1;a.list.forEach(aRow);$('amqtt').value=a.mqtt_cfg==='auto'?'':a.mqtt_cfg}}
async function aSet(key,v){try{const r=await api('/api/act',{key,v});if(r.ok===false)msg(T.err);load()}catch(e){msg(T.err)}}
function fmt(v,f){if(typeof v==='boolean')return v?(de?'ja':'yes'):(de?'nein':'no');return v+' '+(UNIT[f]||'')}
function renderHw(h){const b=$('sec-hw');if(!b)return;if(!h||!h.chip){b.hidden=true;return}b.hidden=false;const on=h.on||[];
 $('hwchips').innerHTML=(h.if||[]).map(k=>'<span class="chip'+(on.includes(k)?' ok':'')+'">'+esc((T.hwn[k]||k)+(k==='usb'&&h.usb?' · '+(T.hwu[h.usb]||h.usb):''))+'</span>').join('')+on.filter(k=>!(h.if||[]).includes(k)).map(k=>'<span class="chip ok">'+esc(T.hwn[k]||k)+'</span>').join('');
 const kb=v=>v>=1024?(v/1024).toFixed(v%1024?1:0)+' MB':v+' KB',r=[];r.push([T.hw_chip,h.chip+(h.rev?' (v'+h.rev+')':'')]);if(h.mhz)r.push([T.hw_cpu,(h.cores?h.cores+' '+(h.cores===1?T.hw_core:T.hw_cores)+' · ':'')+h.mhz+' MHz']);
 if(h.flash_kb)r.push([T.hw_flash,kb(h.flash_kb)]);if(h.psram_kb)r.push([T.hw_psram,kb(h.psram_kb)]);if(h.ram_kb)r.push([T.hw_ram,kb(h.ram_kb)]);if(h.sdk)r.push([T.hw_sdk,h.sdk]);if(h.reset)r.push([T.hw_reset,T.hwr[h.reset]||h.reset]);if(h.mac)r.push([T.hw_mac,h.mac]);
 $('hwtab').innerHTML=r.map(x=>'<tr><td>'+esc(x[0])+'</td><td>'+esc(String(x[1]))+'</td></tr>').join('')}
function render(s){S=s;renderHw(s.hw);if($('tlserr'))$('tlserr').textContent=s.tls_err?T.tls_err+s.tls_err:'';renderLora(s.lora);renderLw(s);renderAct(s.act);$('title').textContent=s.name||s.node;$('fw').textContent=s.fw+' · '+s.board;document.title=(s.name||s.node)+' · machsdir';
 const ch=[];if(s.no_wifi){$('sec-wifi').hidden=true;ch.push('<span class="chip ok">'+esc(s.sta.ip)+'</span>');(s.relays||[]).forEach(r=>ch.push('<span class="chip">USB: '+esc(r)+'</span>'))}else ch.push(s.sta.ok?'<span class="chip ok">WLAN '+esc(s.sta.ssid)+' · '+s.sta.rssi+' dBm · '+s.sta.ip+'</span>':'<span class="chip bad">WLAN –</span>');
 if(s.ap.on)ch.push('<span class="chip warn">AP '+esc(s.ap.ssid)+(s.ap.locked?' 🔒':' · '+T.appass_open)+'</span>');
 ch.push('<span class="chip">'+s.host+'.local</span>');if(s.bat_mv)ch.push('<span class="chip">'+T.bat+' '+(s.bat_mv/1000).toFixed(2)+' V</span>');
 if(!s.cfg.key_set)ch.push('<span class="chip bad">'+T.nokey+'</span>');
 const nt=s.net||{};if(nt.open)ch.push('<span class="chip warn">'+T.nopen+' '+esc(nt.ssid)+'</span>');if(nt.lora)ch.push('<span class="chip warn">'+T.nlora+'</span>');if(nt.buf)ch.push('<span class="chip warn">'+nt.buf+' '+T.nbuf+'</span>');
 const sc=s.scan;if(sc&&sc.safe)ch.push('<span class="chip warn">'+T.safe+'</span>');else if(sc&&sc.available&&sc.mode>0)ch.push('<span class="chip '+(sc.code===200?'ok':sc.code?'bad':'')+'">'+T.scanner+' · '+T.ble+' '+sc.ble+(sc.ago>=0?' · '+T.ago+' '+sc.ago+T.s:'')+'</span>');$('chips').innerHTML=ch.join('');
 const cl=s.claim,cb=$('claimbox');cb.hidden=!cl;if(cl)cb.innerHTML=T.claim_t+(cl.code?'<b>'+esc(cl.code)+'</b>'+T.claim_h+(cl.left?' ('+Math.ceil(cl.left/60)+' min)':''):'<br>'+T.claim_wait);
 const ab=$('apbanner');ab.hidden=!s.ap.on;ab.textContent=s.cfg.ssid&&!s.sta.ok?T.apfb:T.ap;
 if(s.ap.on&&first&&!s.wiz){const w=$('sec-wifi');w.parentNode.insertBefore(w,$('sec-values'))}
 const rows=[];Object.entries(s.values||{}).forEach(([k,o])=>Object.entries(o).forEach(([f,v])=>rows.push('<tr><td>'+esc(k)+' · '+f+'</td><td>'+esc(fmt(v,f))+'</td></tr>')));
 $('vals').innerHTML=rows.join('')||'<tr><td class="m">'+T.none+'</td></tr>';
 const r=s.report,vl=r.via==='lora'?T.via_lora:(r.via==='wifi'?T.via_wifi:''),em={'-5':T.e_lora,'-6':T.ldutyfull,'-7':T.e_pair,'-2':T.e_wifi,'-1':T.nokey}[r.code];
 $('rep').innerHTML=r.code===0?T.never:((r.code===200?'<span class="ok">✓ '+T.sent+(vl?' '+vl:'')+'</span>':'<span class="bad">'+T.err+' '+r.code+(em?' · '+em:'')+'</span>')+' · '+T.ago+' '+r.ago+T.s+(r.msg&&!em&&r.code!==200?' · '+esc(r.msg):''))+((s.sta.ok&&s.cfg.key_set)||r.via==='lora'?' · '+T.next+' '+r.next+' s':'');
 $('i2crow').hidden=!s.i2c_scan;
 if(s.wiz&&!WZ){WZ=1;document.body.classList.add('wz');wizShow()}
 const fn=$('fwnew');if(fn){if(s.fw_new&&s.fw_new.v&&!WZ){fn.hidden=false;const k=s.fw_new.v+'|'+(s.fw_new.url||'');if(fn.dataset.k!==k){fn.dataset.k=k;fn.innerHTML=esc(T.fwn_t.replace('{v}',s.fw_new.v))+(s.fw_new.url?' <a href="'+esc(s.fw_new.url)+'" target="_blank" rel="noopener" style="display:inline-block;margin:6px 0 0;padding:6px 12px;border-radius:10px;background:#2563eb;color:#fff;text-decoration:none;font-weight:600">'+T.fwn_btn+'</a>':'')+'<div style="font-size:13px;opacity:.8;margin-top:4px">'+T.fwn_d+'</div>'}}else fn.hidden=true}
 const as=$('apsec');if(s.ap_suggest&&!WZ&&!as.dataset.done){as.hidden=false;if(!as.dataset.on){as.dataset.on=1;as.innerHTML=esc(T.aps_t.replace('{ssid}',s.ap.ssid))+' <button type="button" id="apsbtn">'+T.aps_btn+'</button>';$('apsbtn').onclick=async()=>{try{const x=await api('/api/wizard',{appass:s.ap_suggest});if(x.ok===false){msg(T.err);return}as.dataset.done=1;as.innerHTML=T.aps_done+'<div class="pw">'+esc(x.appass)+'</div><button type="button" id="apsrst">'+T.restart+'</button>';$('apsrst').onclick=()=>$('restart').click()}catch(e){msg(T.err)}}}}else if(!as.dataset.done)as.hidden=true;
 if(s.found&&s.found.hx_raw!==undefined&&$('hxcal'))$('hxcal').textContent='raw '+s.found.hx_raw;
 if(s.soil_mv!==undefined&&$('soilcal'))$('soilcal').textContent=s.cfg.mods.soil_dry+' / '+s.cfg.mods.soil_wet+' mV · '+s.soil_mv+' mV';
 if(first&&s.scan){const sc=s.scan;$('opbox').hidden=!sc.available;$('opmode').checked=sc.mode>0;$('scan_wifi').checked=sc.wifi;$('probes').checked=sc.probes;$('commands').checked=sc.commands;opShow()}
 if(first){first=false;const c=s.cfg;$('name').value=c.name;$('interval').value=c.interval;$('server').value=c.server;if(c.tlsoff!==undefined){$('tlsbox').hidden=false;$('tlschk').checked=!c.tlsoff;$('castate').textContent=c.ca_set?T.ca_set:'';$('cadel').hidden=!c.ca_set}$('ssid').value=c.ssid;
  $('key').placeholder=c.key_set?'mdk_… ('+T.set+')':'mdk_…';$('pass').placeholder=c.pass_set?'•••••• ('+T.set+')':'';$('uipass').placeholder=c.uipass_set?'•••••• ('+T.set+')':'';$('appass').placeholder=c.appass_set?'•••••• ('+T.set+')':T.appass_open;
  $('ssid2').value=c.ssid2||'';$('ssid3').value=c.ssid3||'';$('pass2').placeholder=c.pass2_set?'•••••• ('+T.set+')':'';$('pass3').placeholder=c.pass3_set?'•••••• ('+T.set+')':'';$('wopen').checked=!!c.wopen;
  $('dispbox').hidden=!s.oled;if(s.oled){$('dmode').value=c.dmode||0;$('dsec').value=c.dsec||30}buildMods(c.mods,s.pins,s.found||{})}}
function esc(t){return String(t).replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'})[c])}
async function load(){try{render(await api('/api/state'))}catch(e){}}
async function calib(w){try{const r=await api('/api/calib',{what:w,value:w==='weight'?parseFloat(($('grams')||{}).value)||0:0});msg(r.ok===false?T.err:T.calok);load()}catch(e){msg(T.err)}}
$('send').onclick=async()=>{try{const r=await api('/api/send',{});msg(r.code===200?T.sent:T.err+' '+r.code+({'-5':' · '+T.e_lora,'-6':' · '+T.ldutyfull,'-7':' · '+T.e_pair,'-2':' · '+T.e_wifi}[r.code]||''));load()}catch(e){msg(T.err)}};
const I2N={0x10:'VEML7700/VEML6075',0x23:'BH1750',0x5c:'BH1750',0x39:'TSL2561/APDS-99x0',0x49:'TSL2561',0x76:'BME280/BMP280',0x77:'BME280/BME680',0x44:'SHT3x/SHT4x',0x45:'SHT3x',0x38:'AHT20',0x62:'SCD4x',0x58:'SGP30',0x59:'SGP40',0x40:'INA219/INA226',0x41:'INA219/INA226',0x29:'TSL2591/VL53',0x68:'MPU6050',0x69:'MPU6050',0x3c:'OLED'};
const I2M={0x10:['bh1750'],0x23:['bh1750'],0x5c:['bh1750'],0x39:['bh1750'],0x49:['bh1750'],0x76:['bme280'],0x77:['bme280','bme680'],0x44:['sht'],0x45:['sht'],0x38:['aht20'],0x62:['scd4x'],0x58:['sgp'],0x59:['sgp'],0x40:['ina'],0x41:['ina'],0x29:['tsl2591','vl53'],0x68:['mpu6050'],0x69:['mpu6050'],0x3c:['#']};
function modName(k){const m=MODS.find(x=>x[0]===k);return m?m[1].replace(/ \(.*\)$/,''):k}
function i2cLine(a,hint){const h='0x'+a.toString(16).padStart(2,'0'),ms=I2M[a],nm=I2N[a]?' '+I2N[a]:'';
 if(!ms)return '<div class="warn">'+h+' · '+T.i2c_unknown+'</div>';
 if(ms[0]==='#')return '<div>'+h+nm+' · '+T.i2c_disp+'</div>';
 const on=ms.filter(k=>($('m_'+k)||{}).checked);
 if(on.length){const f=(S&&S.found)||{},bad=on.every(k=>f[k]!==undefined&&!(f[k]&&f[k]!==0));
  return '<div class="'+(bad?'warn':'ok')+'">'+h+nm+' · '+(bad?T.i2c_nochip+(hint&&hint.toLowerCase().startsWith(h+':')?' ('+hint+')':''):T.i2c_active)+'</div>'}
 return '<div>'+h+nm+' · '+T.i2c_off+' '+ms.map(k=>'<button class="s" type="button" style="padding:3px 10px;font-size:13px;margin:2px 0 2px 4px" data-on="'+k+'">'+modName(k)+' '+T.i2c_switch+'</button>').join(' ')+'</div>'}
async function i2cScan(force){$('i2cres').textContent='…';try{const r=await api('/api/i2c'+(force?'?force=1':''));const el=$('i2cres');
 if(r.ok===false){el.innerHTML=T.i2c_none+' <button class="s" type="button" id="i2cforce">'+T.i2c_force+'</button>';$('i2cforce').onclick=()=>i2cScan(true);return}
 el.innerHTML=(r.found.length?T.i2c_found+' (SDA '+r.sda+', SCL '+r.scl+'):'+r.found.map(a=>i2cLine(a,r.hint||'')).join(''):'<span class="warn">'+T.i2c_empty+'</span> · SDA '+r.sda+', SCL '+r.scl);
 el.querySelectorAll('[data-on]').forEach(x=>x.onclick=()=>{const cb=$('m_'+x.dataset.on);if(!cb)return;cb.checked=true;cb.onchange&&cb.onchange();x.disabled=true;x.textContent='✓ '+modName(x.dataset.on);msg(T.i2c_onmsg)})}catch(e){$('i2cres').textContent=T.err}}
$('i2cscan').onclick=()=>i2cScan(false);
let WZ=0,WPASS='';
function wizHold(){const h=$('wzhold');['sec-wifi','claimbox','sec-md','sec-mods'].forEach(i=>h.appendChild($(i)))}
function wizShow(){const w=$('wiz'),s=S;wizHold();w.hidden=false;const st=[T.wz1,T.wz2,T.wz3,T.wz4];
 w.innerHTML='<h2>'+T.wz_t+'</h2><div class="m">'+T.wz_step+' '+WZ+'/4 · '+st[WZ-1]+'</div><div id="wzb" style="margin-top:8px"></div><div class="row"><button class="s" type="button" id="wzback">'+T.wz_back+'</button><button type="button" id="wznext">'+(WZ<4?T.wz_next:T.wz_done)+'</button><button class="s" type="button" id="wzskip">'+T.wz_skip+'</button></div>';
 const b=$('wzb');
 if(WZ===1)b.innerHTML='<p>'+T.wz1_h+'</p><div class="pw">'+esc(s.wiz.pass)+'</div><label>'+T.wz1_own+'</label><input id="wzpass" type="text" minlength="8" maxlength="63" autocomplete="off" placeholder="'+T.wz1_ph+'" value="'+esc(WPASS)+'">';
 if(WZ===2)b.appendChild($('sec-wifi'));
 if(WZ===3){b.appendChild($('claimbox'));b.appendChild($('sec-md'))}
 if(WZ===4){b.appendChild($('sec-mods'));if(s.lora){const l=s.lora;b.insertAdjacentHTML('beforeend','<div class="card"><h2>'+T.wz_lora+'</h2><div class="grid"><div><label>'+T.lmode+'</label><select id="wzlmode">'+['off','sender','receiver','repeater','auto'].map((m,i)=>'<option value="'+i+'"'+(m===l.mode?' selected':'')+'>'+T['l'+m]+'</option>').join('')+'</select></div><div><label>'+T.lregion+'</label><select id="wzlregion"><option value="">'+T.lpick+'</option>'+(l.regions||[]).map(r=>'<option'+(r===l.region?' selected':'')+'>'+r+'</option>').join('')+'</select></div></div><div class="banner">'+T.llegal+'</div></div>')}}
 $('wzback').disabled=WZ===1;$('wzback').onclick=()=>{WZ--;wizShow()};$('wzskip').onclick=()=>wizDone(true);
 $('wznext').onclick=()=>{if(WZ===1){const p=$('wzpass').value.trim();if(p&&p.length<8){msg(T.appass_short);return}WPASS=p}if(WZ<4){WZ++;wizShow()}else wizDone(false)}}
async function wizDone(skip){const b={appass:WPASS};
 if(!skip&&S.lora&&$('wzlregion')){const rg=$('wzlregion').value;b.lmode=+$('wzlmode').value;b.lregion=rg}
 const cb=skip?null:cfgBody();if(!skip&&!cb)return;
 try{const r=await api('/api/wizard',b);if(r.ok===false){msg(T.appass_short);return}
  if(cb){const x=await api('/api/config',cb);if(x.ok===false){msg(T.err+': '+(x.error||''));return}}
  wizHold();const w=$('wiz');w.innerHTML='<h2>'+T.wz_fin+'</h2><p>'+T.wz_fin_h+'</p><div class="pw">'+esc(r.appass)+'</div><p class="m">'+(cb?T.wz_fin_r:'')+'</p><div class="row"><button type="button" id="wzok">'+T.wz_ok+'</button></div>';
  $('wzok').onclick=()=>{if(cb)setTimeout(()=>location.reload(),300);else location.reload()}}catch(e){msg(T.err)}}
$('scan').onclick=async()=>{$('nets').textContent='…';try{const n=await api('/api/wifi/scan');$('nets').innerHTML='';n.forEach(x=>{const d=document.createElement('div');d.className='net';d.innerHTML='<span>'+(x.lock?'🔒 ':'')+esc(x.ssid)+'</span><span class="m">'+x.rssi+' dBm</span>';d.onclick=()=>{$('ssid').value=x.ssid;$('pass').focus()};$('nets').appendChild(d)})}catch(e){$('nets').textContent=T.err}};
$('wifisave').onclick=async()=>{const ssid=$('ssid').value.trim();if(!ssid)return;$('wifistate').textContent=T.connecting;
 try{await api('/api/wifi',{ssid,pass:$('pass').value});const t0=Date.now();const poll=async()=>{const s=await api('/api/state').catch(()=>null);
  if(s&&s.sta.ok&&s.sta.ssid===ssid){$('wifistate').innerHTML='<span class="ok">'+T.conn_ok+'http://'+s.sta.ip+' (http://'+s.host+'.local)</span>';render(s);return}
  if(s&&s.wifi_fail||Date.now()-t0>30000){$('wifistate').innerHTML='<span class="bad">'+T.conn_bad+'</span>';return}setTimeout(poll,1500)};setTimeout(poll,2000)}catch(e){$('wifistate').textContent=T.err}};
function opShow(){$('scanopts').hidden=!$('opmode').checked}
$('opmode').onchange=opShow;
function cfgBody(){const b={name:$('name').value.trim(),interval:+$('interval').value||300,server:$('server').value.trim(),mods:collectMods()};
 if(S&&S.oled){b.dmode=+$('dmode').value;b.dsec=+$('dsec').value||30}
 if(S&&S.scan&&S.scan.available){b.opmode=$('opmode').checked?2:0;b.scan_wifi=$('scan_wifi').checked;b.probes=$('probes').checked;b.commands=$('commands').checked}
 if(!$('tlsbox').hidden){b.tlsoff=!$('tlschk').checked;const ca=$('ca').value.trim();if(ca){if(!ca.startsWith('-----BEGIN CERTIFICATE-----')||ca.length>2500){msg(T.ca_bad);return null}b.ca=ca}}
 if($('key').value.trim())b.key=$('key').value.trim();if($('uipass').value)b.uipass=$('uipass').value;const ap=$('appass').value;if(ap){if(ap!=='-'&&ap.length<8){msg(T.appass_short);return null}b.appass=ap}
 return b}
$('save').onclick=async()=>{const b=cfgBody();if(!b)return;
 try{const r=await api('/api/config',b);if(r.ok===false){msg(r.error==='appass'?T.appass_short:r.error==='ca'?T.ca_bad:T.err+': '+(r.error||''));return}msg(T.saved);setTimeout(()=>location.reload(),7000)}catch(e){msg(T.err)}};
$('tlschk').onchange=()=>{if(!$('tlschk').checked&&!confirm(T.tls_off_q))$('tlschk').checked=true};
$('cadel').onclick=async()=>{try{const r=await api('/api/config',{ca:'-'});if(r.ok===false){msg(T.err);return}msg(T.saved);setTimeout(()=>location.reload(),7000)}catch(e){msg(T.err)}};
$('aadd').onclick=()=>{aRow({t:'relay'});aCheck()};
$('asave').onclick=async()=>{const {spec,bad}=aSpec();if(bad.length){msg(T.aname_bad+bad.join(', '));return}
 try{const r=await api('/api/config',{acts:spec,mqtt:$('amqtt').value.trim()||'auto'});if(r.ok===false){msg(r.error==='acts'?T.aerr:T.err+': '+(r.error||''));return}msg(T.saved);setTimeout(()=>location.reload(),7000)}catch(e){msg(T.err)}};
$('wsave2').onclick=async()=>{const b={ssid2:$('ssid2').value.trim(),ssid3:$('ssid3').value.trim(),wopen:$('wopen').checked};if($('pass2').value)b.pass2=$('pass2').value;if($('pass3').value)b.pass3=$('pass3').value;
 try{const r=await api('/api/config',b);if(r.ok===false){msg(T.err);return}msg(T.saved);setTimeout(()=>location.reload(),7000)}catch(e){msg(T.err)}};
$('restart').onclick=async()=>{try{await api('/api/restart',{})}catch(e){}msg(T.saved);setTimeout(()=>location.reload(),7000)};
$('reset').onclick=async()=>{if(!confirm(T.reset_q))return;try{await api('/api/reset',{})}catch(e){}msg(T.saved)};
let LF=true;
function lid(p){return esc(p.name||p.id)}
let LWF=true,LWAt=0;
async function renderLw(s){const sec=$('sec-lw');if(!sec)return;if(!s.lorawan_ok){sec.hidden=true;return}sec.hidden=false;
 if(Date.now()-LWAt<3500)return;LWAt=Date.now();let w;try{w=await api('/api/lorawan')}catch(e){return}
 const st=w.mode==='off'?'':(w.joined?'<span class="ok">● '+T.lw_joined+'</span>':(w.err==='key'?'<span class="warn">'+T.lw_nokey+'</span>':w.err==='region'?'<span class="warn">'+T.lw_noregion+'</span>':w.err==='no_accept'?'<span class="warn">'+T.lw_noaccept+'</span>':w.err?'<span class="warn">'+T.lw_err+': '+esc(w.err)+'</span>':T.lw_joining));
 $('lwstat').innerHTML=st+(w.mode!=='off'?' <span class="m">· '+T.lw_up+' '+(w.up||0)+(w.up_ago!==undefined?' ('+T.lago+w.up_ago+' s)':'')+' · '+T.lw_down+' '+(w.down||0)+(w.rssi!==undefined?' · '+w.rssi+' dBm · SNR '+w.snr:'')+(w.fcnt!==undefined?' · FCnt '+w.fcnt:'')+(w.min_interval?' · '+T.lw_min+' '+Math.round(w.min_interval/60)+' min':'')+'</span>':'');
 if(LWF){LWF=false;$('lwmode').innerHTML=['off','only','fallback'].map(m=>'<option value="'+m+'">'+T['lw_'+m]+'</option>').join('');$('lwmode').value=w.mode||'off';
  const rg=(s.lora&&s.lora.regions)||['EU868','UK868','US915','CA915','AU915','IN865'];$('lwregion').innerHTML='<option value="">'+T.lpick+'</option>'+rg.map(r=>'<option>'+r+'</option>').join('');$('lwregion').value=w.region||'';
  $('lwdev').value=w.dev_eui||'';$('lwjoin').value=w.join_eui&&w.join_eui!=='0000000000000000'?w.join_eui:'';$('lwkey').placeholder=w.key_set?'••••••••••••••••••••••••••••••••':'';
  $('lwsleep').checked=!!w.sleep;$('lwadr').checked=w.adr!==0;$('lwhow').innerHTML=T.lw_how.map(x=>'<li>'+esc(x)+'</li>').join('')}
 if(w.mode!=='off'&&$('sec-lora'))$('sec-lora').hidden=true;  // ein Funkmodul: Funkstrecke ist aus
 const on=w.mode!=='off';['lwjoinbtn','lwsend','lwforget'].forEach(i=>$(i).disabled=!on);$('lwsleep').disabled=$('lwmode').value!=='only'}
document.addEventListener('click',e=>{const b=e.target.closest('[data-copy]');if(!b)return;const i=$(b.dataset.copy);const v=i.value||i.placeholder;if(!v||v.startsWith('•'))return;(navigator.clipboard?navigator.clipboard.writeText(v):Promise.reject()).then(()=>msg(T.copied||'OK'),()=>{i.select();document.execCommand('copy');msg(T.copied||'OK')})});
function renderLora(l){const sec=$('sec-lora');if(!l){sec.hidden=true;return}sec.hidden=false;
 const ch=[];ch.push(l.ok?'<span class="chip ok">'+T['l'+l.mode]+(l.mhz?' · '+l.mhz+' MHz · '+l.dbm+' dBm':'')+'</span>':'<span class="chip '+(l.mode==='off'?'':'bad')+'">'+(l.mode==='off'?T.loff:(l.err==='region'?T.lnoregion:'LoRa: '+esc(l.err)))+'</span>');
 if(l.duty_max_s)ch.push('<span class="chip">'+T.lduty+' '+l.duty_used_s+' / '+l.duty_max_s+' s</span>');
 if(l.ok)ch.push('<span class="chip">↑'+l.tx+' ↓'+l.rx+(l.fwd?' · '+l.fwd+' '+T.lfwd:'')+'</span>');
 if(l.ok)ch.push('<span class="chip">'+T.lheard+' '+(l.heard||0)+(l.heard?' · '+l.heard_rssi+' dBm':'')+'</span>');
 if(l.id)ch.push('<span class="chip">ID '+l.id+'</span>');$('lchips').innerHTML=ch.join('');$('lrule').textContent=l.rule||'';
 let pr='';if(l.code)pr='<div class="banner"><b>'+T.lcode+l.code+'</b> '+(l.code_peer?'('+esc(l.code_peer)+')':'')+'<br>'+T.lcode_h+'</div>';
 if(l.pair==='open')pr+='<div class="banner">'+T.lopen_h+l.pair_left+' s</div>';else if(l.pair==='join')pr+='<div class="banner">'+T.ljoin_h+l.pair_left+' s</div>';
 if(l.ok){pr+='<div class="m">'+(l.paired?T.lpaired+esc(l.net):T.lnopair)+'</div><div class="row">'+(l.mode!=='sender'||l.paired?'<button class="s" data-pair="open">'+T.lopen+'</button>':'')+'<button class="s" data-pair="join">'+T.ljoin+'</button>'+(l.paired?'<button class="s" data-pair="forget">'+T.lforget+'</button>':'')+'</div>'}
 $('lpair').innerHTML=pr;$('lpair').querySelectorAll('[data-pair]').forEach(b=>b.onclick=async()=>{if(b.dataset.pair==='forget'&&!confirm(T.lforget_q))return;try{await api('/api/lora/pair',{action:b.dataset.pair});load()}catch(e){msg(T.err)}});
 const ps=l.peers||[];$('lpeers').innerHTML=ps.length?'<table>'+ps.map(p=>{const v=[];Object.entries(p.values||{}).forEach(([k,o])=>Object.entries(o).forEach(([f,x])=>v.push(esc(fmt(x,f)))));
  return '<tr><td><b>'+lid(p)+'</b> <span class="m">'+esc((T['l'+p.mode]||p.mode).split(' (')[0])+' · '+p.rssi+' dBm · SNR '+p.snr+(p.hops?' · '+p.hops+'× R':'')+' · '+T.lago+p.ago+' s</span><br>'+v.join(' · ')+'</td><td><button class="s" data-req="'+p.id+'">'+T.lreq+'</button></td></tr>'}).join('')+'</table>':'<div class="m">'+(l.ok&&l.paired?T.lnopeers:'')+'</div>';
 $('lpeers').querySelectorAll('[data-req]').forEach(b=>b.onclick=()=>lpost('/api/lora/req',{to:b.dataset.req}));
 const name=id=>{const p=ps.find(x=>x.id===id);return p?lid(p):id};
 $('lmsgsum').textContent=T.lmsgs_h+((l.msgs||[]).length?' ('+(l.msgs||[]).length+')':'');$('lmsgs').innerHTML=(l.msgs||[]).slice(0,12).map(m=>'<div style="padding:6px 0;border-top:1px solid var(--l)"><span class="m">'+(m.mine?T.lme+' → '+(m.to==='*'?T.lall:name(m.to)):name(m.from)+(m.to!=='*'?' → '+T.lme:''))+' · '+T.lago+m.ago+' s'+(m.mine&&m.acked?' · <span class="ok">'+T.lack+'</span>':'')+'</span><br>'+esc(m.text)+'</div>').join('');
 const to=$('lto'),cur=to.value;to.innerHTML='<option value="*">'+T.lall+'</option>'+ps.map(p=>'<option value="'+p.id+'">'+lid(p)+'</option>').join('');to.value=cur||'*';if(!to.value)to.value='*';
 const can=l.ok&&l.paired;['lsendmsg','lsenddata','ltext','lto'].forEach(i=>$(i).disabled=!can);
 if(LF){LF=false;$('lmode').innerHTML=['off','sender','receiver','repeater','auto'].map(m=>'<option value="'+m+'">'+T['l'+m]+'</option>').join('');$('lmode').value=l.mode;
  $('lregion').innerHTML='<option value="">'+T.lpick+'</option>'+(l.regions||[]).map(r=>'<option>'+r+'</option>').join('');$('lregion').value=l.region||'';
  $('lsf').innerHTML=[7,8,9,10,11,12].map(x=>'<option value="'+x+'">SF'+x+(x===7?' · '+T.lsf_fast:x===12?' · '+T.lsf_far:'')+'</option>').join('');$('lsf').value=l.sf;$('ldbm').value=l.want_dbm;$('lgain').value=l.gain}}
async function lpost(p,b){try{const r=await api(p,b);msg(r.ok===false?(r.code===-1?T.ldutyfull:T.lfail):T.sent);load()}catch(e){msg(T.err)}}
$('lsendmsg').onclick=()=>{const t=$('ltext').value.trim();if(!t)return;lpost('/api/lora/msg',{to:$('lto').value,text:t}).then(()=>{$('ltext').value=''})};
$('ltext').onkeydown=e=>{if(e.key==='Enter')$('lsendmsg').click()};
$('lsenddata').onclick=()=>lpost('/api/lora/send',{});
$('lwmode').onchange=()=>{$('lwsleep').disabled=$('lwmode').value!=='only'};
$('lwgen').onclick=async()=>{if(!confirm(T.lw_gen+'?'))return;try{const r=await api('/api/lorawan',{action:'genkey'});$('lwkey').value=r.key;msg(T.saved);if(r.restart)setTimeout(()=>location.reload(),7000)}catch(e){msg(T.err)}};
$('lwsave').onclick=async()=>{try{await api('/api/lorawan',{mode:$('lwmode').value,region:$('lwregion').value,dev_eui:$('lwdev').value.trim(),join_eui:$('lwjoin').value.trim(),key:$('lwkey').value.trim(),sleep:$('lwsleep').checked,adr:$('lwadr').checked});msg(T.saved);setTimeout(()=>location.reload(),7000)}catch(e){msg(T.err+' (Hex?)')}};
['join','send','forget'].forEach(a=>$('lw'+(a==='join'?'joinbtn':a)).onclick=async()=>{try{const r=await api('/api/lorawan',{action:a});msg(r.ok?T.sent:(T.lw_err+': '+(r.err||'')));LWAt=0}catch(e){msg(T.err)}});
$('lsave').onclick=async()=>{try{await api('/api/lora',{mode:$('lmode').value,region:$('lregion').value,dbm:+$('ldbm').value,gain:+$('lgain').value,sf:+$('lsf').value});msg(T.saved);setTimeout(()=>location.reload(),7000)}catch(e){msg(T.err)}};
document.querySelectorAll('[data-ph]').forEach(e=>e.placeholder=T[e.dataset.ph]);
load();setInterval(load,4000);
</script></body></html>)HTML";
