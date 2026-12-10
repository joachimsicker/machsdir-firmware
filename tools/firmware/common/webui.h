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
input,select{width:100%;padding:9px 10px;border:1px solid var(--l);border-radius:10px;background:var(--bg);color:var(--t);font:inherit}
button{border:0;border-radius:10px;padding:9px 14px;font:inherit;font-weight:600;background:var(--b);color:#fff;cursor:pointer}
button.s{background:transparent;color:var(--t);border:1px solid var(--l)}button.d{background:var(--r)}
.row{display:flex;gap:8px;flex-wrap:wrap;align-items:center;margin-top:10px}
.grid{display:grid;grid-template-columns:1fr 1fr;gap:0 10px}
table{width:100%;border-collapse:collapse;font-size:14px}td{padding:6px 4px;border-top:1px solid var(--l)}td:last-child{text-align:right;font-variant-numeric:tabular-nums}
.mod{border-top:1px solid var(--l);padding:10px 0}.mod:first-of-type{border-top:0}
.mh{display:flex;align-items:center;gap:10px}.mh input{width:auto;transform:scale(1.3)}.mh b{flex:1}
.mb{margin-left:30px}.mb[hidden]{display:none}.mg{margin:16px 0 2px;font-size:12px;font-weight:700;text-transform:uppercase;letter-spacing:.04em;color:var(--m)}.mb .mh label{margin:0;font-weight:400}
.banner{background:#fef3c7;color:#78350f;border-radius:12px;padding:10px 12px;margin-top:12px}
.net{display:flex;justify-content:space-between;padding:8px 4px;border-top:1px solid var(--l);cursor:pointer}
#msg{position:fixed;left:50%;bottom:16px;transform:translateX(-50%);background:#0f172a;color:#fff;padding:9px 14px;border-radius:10px;display:none;max-width:92%}
</style></head><body><main>
<div class="m">machsdir Sensor · <span id="fw"></span></div>
<h1 id="title">…</h1>
<div class="chips" id="chips"></div>
<div id="apbanner" class="banner" hidden></div>

<section class="card" id="sec-values"><h2 data-t="values"></h2><table id="vals"></table>
<div class="row"><button id="send" class="s" data-t="send"></button><span class="m" id="rep"></span></div></section>

<section class="card" id="sec-lora" hidden><h2 data-t="lora"></h2>
<div class="chips" id="lchips"></div><div class="m" id="lrule" style="margin-top:6px"></div>
<div id="lpair" style="margin-top:10px"></div>
<div id="lpeers"></div>
<div id="lmsgs" style="margin-top:10px"></div>
<div class="row"><select id="lto" style="width:auto;flex:0 0 auto"></select><input id="ltext" maxlength="160" style="flex:1;width:auto" data-ph="lmsg_ph"><button id="lsendmsg" data-t="lsend"></button></div>
<div class="row"><button class="s" id="lsenddata" data-t="ldata"></button></div>
<details style="margin-top:12px"><summary class="m" data-t="lsettings"></summary>
<div class="grid"><div><label data-t="lmode"></label><select id="lmode"></select></div><div><label data-t="lregion"></label><select id="lregion"></select></div>
<div><label data-t="ldbm"></label><input id="ldbm" type="number" min="-9" max="30"></div><div><label data-t="lgain"></label><input id="lgain" type="number" min="0" max="12"></div>
<div><label data-t="lsf"></label><select id="lsf"></select></div></div>
<div class="m" data-t="llaw"></div>
<div class="row"><button id="lsave" data-t="save"></button></div></details></section>

<section class="card" id="sec-wifi"><h2 data-t="wifi"></h2>
<div id="nets"></div><div class="row"><button class="s" id="scan" data-t="scan"></button></div>
<label data-t="ssid"></label><input id="ssid" autocomplete="off">
<label data-t="pass"></label><input id="pass" type="password" autocomplete="new-password">
<div class="row"><button id="wifisave" data-t="connect"></button><span class="m" id="wifistate"></span></div></section>

<section class="card" id="sec-md"><h2>machsdir</h2>
<label data-t="key"></label><input id="key" type="password" autocomplete="off" placeholder="mdk_…">
<div class="m" data-t="key_h"></div>
<div class="grid"><div><label data-t="name"></label><input id="name" maxlength="24"></div>
<div><label data-t="interval"></label><input id="interval" type="number" min="30" max="86400"></div></div>
<label data-t="server"></label><input id="server">
<div id="opbox" hidden><label data-t="opmode"></label><select id="opmode"><option value="0" data-t="op0"></option><option value="1" data-t="op1"></option><option value="2" data-t="op2"></option></select>
<div class="m" data-t="op_h"></div>
<div id="scanopts"><label class="chk"><input type="checkbox" id="scan_wifi"> <span data-t="sc_wifi"></span></label>
<label class="chk"><input type="checkbox" id="probes"> <span data-t="sc_probes"></span></label>
<label class="chk"><input type="checkbox" id="commands"> <span data-t="sc_cmd"></span></label></div></div></section>

<section class="card" id="sec-mods"><h2 data-t="modules"></h2><div id="mods"></div>
<div class="grid" id="i2c"><div><label>I²C SDA</label><select id="sda"></select></div><div><label>I²C SCL</label><select id="scl"></select></div></div>
<div class="m warn" id="clash"></div></section>

<section class="card"><h2 data-t="device"></h2>
<label data-t="uipass"></label><input id="uipass" type="password" autocomplete="new-password">
<div class="m" data-t="uipass_h"></div>
<label data-t="appass"></label><input id="appass" type="password" autocomplete="new-password" minlength="8" maxlength="63">
<div class="m" data-t="appass_h"></div>
<div class="row"><button id="save" data-t="save"></button><button class="s" id="restart" data-t="restart"></button><button class="d" id="reset" data-t="reset"></button></div></section>
<p class="m" style="text-align:center;margin-top:18px">machsdir.io</p>
</main><div id="msg"></div>
<script>
const de=(navigator.language||'').startsWith('de');
const T=de?{lora:'Funkstrecke (LoRa)',lsend:'Senden',ldata:'Meine Werte jetzt funken',lsettings:'Einstellungen Funk',lmode:'Rolle',lregion:'Region (Funkrecht)',ldbm:'Leistung (dBm)',lgain:'Antennengewinn (dBi)',lsf:'Reichweite (Spreizfaktor)',llaw:'Frequenz, Bandbreite, höchste Leistung und Sendezeit folgen der Region – das Gerät hält die Grenzen selbst ein. Ohne Region sendet es nicht.',lmsg_ph:'Nachricht (max. 160 Zeichen)',lall:'an alle',loff:'aus',lsender:'Sender (misst und funkt)',lreceiver:'Empfänger (gibt ins WLAN weiter)',lrepeater:'Repeater (verlängert die Strecke)',lpick:'– bitte wählen –',lopen:'Netz öffnen (2 Min.)',ljoin:'Einem Netz beitreten',lforget:'Kopplung löschen',lnopair:'Noch nicht gekoppelt. Am Empfänger „Netz öffnen“, dann hier „Einem Netz beitreten“.',lpaired:'Gekoppelt · Netz ',lcode:'Vergleichscode: ',lcode_h:'Auf beiden Geräten muss derselbe Code stehen.',lopen_h:'Netz offen – jetzt am anderen Gerät „Einem Netz beitreten“ drücken. Noch ',ljoin_h:'Suche Netz … am anderen Gerät „Netz öffnen“. Noch ',lreq:'Werte anfordern',lago:'vor ',lnopeers:'Noch keine anderen Geräte gehört.',lduty:'Sendezeit',lnoregion:'Region wählen, sonst bleibt der Funk aus',lfail:'nicht gesendet',ldutyfull:'Sendezeit für diese Stunde aufgebraucht',lack:'✓ angekommen',lme:'ich',lfwd:'weitergereicht',lsf_far:'weit',lsf_fast:'schnell',lforget_q:'Kopplung wirklich löschen?',values:'Messwerte',send:'Jetzt senden',wifi:'WLAN',scan:'Netze suchen',ssid:'WLAN-Name (SSID)',pass:'WLAN-Passwort',connect:'Verbinden',key:'Geräteschlüssel von machsdir',key_h:'Zu finden in machsdir unter Schnittstellen → deine Selbstbau-Schnittstelle. Leer lassen = unverändert.',name:'Name',interval:'Intervall (Sek.)',server:'Server-Adresse',modules:'Module',device:'Gerät',uipass:'Passwort für diese Seite',uipass_h:'Optional. Benutzername: admin. Leer lassen = unverändert, ein Minus (-) entfernt es.',save:'Speichern und neu starten',restart:'Neu starten',reset:'Werkseinstellungen',none:'Noch keine Werte – Module unten einschalten.',set:'gesetzt',notset:'fehlt',saved:'Gespeichert – das Gerät startet neu …',sent:'Gesendet',err:'Fehler',ago:'vor',s:'s',never:'noch nicht gesendet',next:'nächster in',connecting:'Verbinde …',conn_ok:'Verbunden! Wechsle zurück in dein WLAN und öffne ',conn_bad:'Verbindung fehlgeschlagen – Name und Passwort prüfen.',ap:'Einrichtung: Wähle unten dein WLAN und gib das Passwort ein.',apfb:'Das gespeicherte WLAN ist nicht erreichbar. Neues WLAN eintragen oder warten.',reset_q:'Alle Einstellungen löschen (WLAN, Schlüssel, Module)?',dry:'trocken übernehmen',wet:'nass übernehmen',inv:'umkehren (Öffner)',pin:'Pin',found:'gefunden',notfound:'nicht gefunden',clash:'Achtung: Pin mehrfach belegt: ',bat:'Akku',nokey:'Geräteschlüssel fehlt',calok:'Übernommen',tare:'Tara (leer)',kg:'Gewicht übernehmen',grams:'Gramm auf der Waage',zero:'Nullpunkt (ohne Strom)',opmode:'Betriebsart',op0:'Sensor (Messwerte der Module)',op1:'Funk-Scanner (Bluetooth-Geräte in der Nähe)',op2:'Beides',op_h:'Eine Firmware für alles – hier stellst du ein, was das Gerät tut. Der Funk-Scanner meldet Bluetooth-Thermometer, Shelly BLU, RuuviTag u. a. an dieselbe Schnittstelle.',sc_wifi:'Auch WLAN-Netze in Reichweite melden',sc_probes:'Suchende Handys zählen (nur anonyme Anzahl)',sc_cmd:'Befehle der Gerätebrücke ausführen (Bluetooth lesen/schreiben)',scanner:'Scanner',ble:'Bluetooth',lheard:'Funk gehört',appass:'Passwort für das Geräte-WLAN (machsdir-XXXX)',appass_h:'Schützt das eigene WLAN des Geräts (Einrichtung und Notfall, wenn dein WLAN weg ist) – mindestens 8 Zeichen. Ohne Passwort kann sich jeder in Reichweite verbinden. Leer lassen = unverändert, ein Minus (-) entfernt es.',appass_open:'offen – bitte Passwort setzen',appass_short:'Das Passwort für das Geräte-WLAN braucht mindestens 8 Zeichen.',lmsgs:'Nachrichten werden an machsdir weitergegeben.',safe:'Scanner nach Absturz ausgeschaltet – läuft als Sensor weiter'}
:{lora:'Radio link (LoRa)',lsend:'Send',ldata:'Send my readings now',lsettings:'Radio settings',lmode:'Role',lregion:'Region (radio rules)',ldbm:'Power (dBm)',lgain:'Antenna gain (dBi)',lsf:'Range (spreading factor)',llaw:'Frequency, bandwidth, maximum power and airtime follow the region – the device keeps to the limits itself. Without a region it does not transmit.',lmsg_ph:'Message (max. 160 characters)',lall:'to all',loff:'off',lsender:'Sender (measures and transmits)',lreceiver:'Receiver (passes on to Wi-Fi)',lrepeater:'Repeater (extends the link)',lpick:'– please choose –',lopen:'Open network (2 min.)',ljoin:'Join a network',lforget:'Delete pairing',lnopair:'Not paired yet. Press “Open network” on the receiver, then “Join a network” here.',lpaired:'Paired · network ',lcode:'Comparison code: ',lcode_h:'Both devices must show the same code.',lopen_h:'Network open – now press “Join a network” on the other device. Remaining ',ljoin_h:'Looking for a network … press “Open network” on the other device. Remaining ',lreq:'Request readings',lago:'',lnopeers:'No other devices heard yet.',lduty:'Airtime',lnoregion:'Choose a region, otherwise the radio stays off',lfail:'not sent',ldutyfull:'Airtime for this hour used up',lack:'✓ delivered',lme:'me',lfwd:'forwarded',lsf_far:'far',lsf_fast:'fast',lforget_q:'Really delete the pairing?',values:'Readings',send:'Send now',wifi:'Wi-Fi',scan:'Scan networks',ssid:'Wi-Fi name (SSID)',pass:'Wi-Fi password',connect:'Connect',key:'Device key from machsdir',key_h:'Find it in machsdir under Integrations → your DIY integration. Leave empty = unchanged.',name:'Name',interval:'Interval (sec.)',server:'Server address',modules:'Modules',device:'Device',uipass:'Password for this page',uipass_h:'Optional. User name: admin. Leave empty = unchanged, a dash (-) removes it.',save:'Save and restart',restart:'Restart',reset:'Factory reset',none:'No readings yet – switch on modules below.',set:'set',notset:'missing',saved:'Saved – the device restarts …',sent:'Sent',err:'Error',ago:'',s:'s ago',never:'not sent yet',next:'next in',connecting:'Connecting …',conn_ok:'Connected! Switch back to your Wi-Fi and open ',conn_bad:'Connection failed – check name and password.',ap:'Setup: pick your Wi-Fi below and enter the password.',apfb:'The saved Wi-Fi cannot be reached. Enter a new one or wait.',reset_q:'Delete all settings (Wi-Fi, key, modules)?',dry:'take as dry',wet:'take as wet',inv:'invert (NC)',pin:'Pin',found:'found',notfound:'not found',clash:'Warning: pin used twice: ',bat:'Battery',nokey:'device key missing',calok:'Taken',tare:'Tare (empty)',kg:'Take weight',grams:'grams on the scale',zero:'Zero (no current)',opmode:'Operating mode',op0:'Sensor (module readings)',op1:'Radio scanner (Bluetooth devices nearby)',op2:'Both',op_h:'One firmware for everything – choose here what the device does. The radio scanner reports Bluetooth thermometers, Shelly BLU, RuuviTag and more to the same integration.',sc_wifi:'Also report Wi-Fi networks in range',sc_probes:'Count phones searching for Wi-Fi (anonymous count only)',sc_cmd:'Run device-bridge commands (Bluetooth read/write)',scanner:'Scanner',ble:'Bluetooth',lheard:'Radio heard',appass:'Password for the device Wi-Fi (machsdir-XXXX)',appass_h:'Protects the device\'s own Wi-Fi (setup and fallback when your Wi-Fi is gone) – at least 8 characters. Without a password anyone in range can connect. Leave empty = unchanged, a dash (-) removes it.',appass_open:'open – please set a password',appass_short:'The device Wi-Fi password needs at least 8 characters.',lmsgs:'Messages are passed on to machsdir.',safe:'Scanner switched off after a crash – running as a sensor'};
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
 ['bh1750',L('Helligkeit (BH1750)','Brightness (BH1750)'),[]],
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
 if(c[k]&&f!==undefined)st=(f&&f!==0)?(' · '+(typeof f==='string'?f+' ':'')+(typeof f==='number'&&k==='ds18b20'?f+'× ':'')+T.found):(' · '+T.notfound);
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
function fmt(v,f){if(typeof v==='boolean')return v?(de?'ja':'yes'):(de?'nein':'no');return v+' '+(UNIT[f]||'')}
function render(s){S=s;renderLora(s.lora);$('title').textContent=s.name||s.node;$('fw').textContent=s.fw+' · '+s.board;document.title=(s.name||s.node)+' · machsdir';
 const ch=[];if(s.no_wifi){$('sec-wifi').hidden=true;ch.push('<span class="chip ok">'+esc(s.sta.ip)+'</span>');(s.relays||[]).forEach(r=>ch.push('<span class="chip">USB: '+esc(r)+'</span>'))}else ch.push(s.sta.ok?'<span class="chip ok">WLAN '+esc(s.sta.ssid)+' · '+s.sta.rssi+' dBm · '+s.sta.ip+'</span>':'<span class="chip bad">WLAN –</span>');
 if(s.ap.on)ch.push('<span class="chip warn">AP '+esc(s.ap.ssid)+(s.ap.locked?' 🔒':' · '+T.appass_open)+'</span>');
 ch.push('<span class="chip">'+s.host+'.local</span>');if(s.bat_mv)ch.push('<span class="chip">'+T.bat+' '+(s.bat_mv/1000).toFixed(2)+' V</span>');
 if(!s.cfg.key_set)ch.push('<span class="chip bad">'+T.nokey+'</span>');
 const sc=s.scan;if(sc&&sc.safe)ch.push('<span class="chip warn">'+T.safe+'</span>');else if(sc&&sc.available&&sc.mode>0)ch.push('<span class="chip '+(sc.code===200?'ok':sc.code?'bad':'')+'">'+T.scanner+' · '+T.ble+' '+sc.ble+(sc.ago>=0?' · '+T.ago+' '+sc.ago+T.s:'')+'</span>');$('chips').innerHTML=ch.join('');
 const ab=$('apbanner');ab.hidden=!s.ap.on;ab.textContent=s.cfg.ssid&&!s.sta.ok?T.apfb:T.ap;
 if(s.ap.on&&first){const w=$('sec-wifi');w.parentNode.insertBefore(w,$('sec-values'))}
 const rows=[];Object.entries(s.values||{}).forEach(([k,o])=>Object.entries(o).forEach(([f,v])=>rows.push('<tr><td>'+esc(k)+' · '+f+'</td><td>'+esc(fmt(v,f))+'</td></tr>')));
 $('vals').innerHTML=rows.join('')||'<tr><td class="m">'+T.none+'</td></tr>';
 const r=s.report;$('rep').innerHTML=r.code===0?T.never:((r.code===200?'<span class="ok">✓ '+T.sent+'</span>':'<span class="bad">'+T.err+' '+r.code+'</span>')+' · '+T.ago+' '+r.ago+T.s+(r.msg?' · '+esc(r.msg):''))+(s.sta.ok&&s.cfg.key_set?' · '+T.next+' '+r.next+' s':'');
 if(s.found&&s.found.hx_raw!==undefined&&$('hxcal'))$('hxcal').textContent='raw '+s.found.hx_raw;
 if(s.soil_mv!==undefined&&$('soilcal'))$('soilcal').textContent=s.cfg.mods.soil_dry+' / '+s.cfg.mods.soil_wet+' mV · '+s.soil_mv+' mV';
 if(first&&s.scan){const sc=s.scan;$('opbox').hidden=!sc.available;$('opmode').value=sc.mode;$('scan_wifi').checked=sc.wifi;$('probes').checked=sc.probes;$('commands').checked=sc.commands;opShow()}
 if(first){first=false;const c=s.cfg;$('name').value=c.name;$('interval').value=c.interval;$('server').value=c.server;$('ssid').value=c.ssid;
  $('key').placeholder=c.key_set?'mdk_… ('+T.set+')':'mdk_…';$('pass').placeholder=c.pass_set?'•••••• ('+T.set+')':'';$('uipass').placeholder=c.uipass_set?'•••••• ('+T.set+')':'';$('appass').placeholder=c.appass_set?'•••••• ('+T.set+')':T.appass_open;buildMods(c.mods,s.pins,s.found||{})}}
function esc(t){return String(t).replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'})[c])}
async function load(){try{render(await api('/api/state'))}catch(e){}}
async function calib(w){try{const r=await api('/api/calib',{what:w,value:w==='weight'?parseFloat(($('grams')||{}).value)||0:0});msg(r.ok===false?T.err:T.calok);load()}catch(e){msg(T.err)}}
$('send').onclick=async()=>{try{const r=await api('/api/send',{});msg(r.code===200?T.sent:T.err+' '+r.code);load()}catch(e){msg(T.err)}};
$('scan').onclick=async()=>{$('nets').textContent='…';try{const n=await api('/api/wifi/scan');$('nets').innerHTML='';n.forEach(x=>{const d=document.createElement('div');d.className='net';d.innerHTML='<span>'+(x.lock?'🔒 ':'')+esc(x.ssid)+'</span><span class="m">'+x.rssi+' dBm</span>';d.onclick=()=>{$('ssid').value=x.ssid;$('pass').focus()};$('nets').appendChild(d)})}catch(e){$('nets').textContent=T.err}};
$('wifisave').onclick=async()=>{const ssid=$('ssid').value.trim();if(!ssid)return;$('wifistate').textContent=T.connecting;
 try{await api('/api/wifi',{ssid,pass:$('pass').value});const t0=Date.now();const poll=async()=>{const s=await api('/api/state').catch(()=>null);
  if(s&&s.sta.ok&&s.sta.ssid===ssid){$('wifistate').innerHTML='<span class="ok">'+T.conn_ok+'http://'+s.sta.ip+' (http://'+s.host+'.local)</span>';render(s);return}
  if(s&&s.wifi_fail||Date.now()-t0>30000){$('wifistate').innerHTML='<span class="bad">'+T.conn_bad+'</span>';return}setTimeout(poll,1500)};setTimeout(poll,2000)}catch(e){$('wifistate').textContent=T.err}};
function opShow(){const m=+$('opmode').value;$('scanopts').hidden=m===0;$('sec-mods').style.opacity=m===1?'.5':''}
$('opmode').onchange=opShow;
$('save').onclick=async()=>{const b={name:$('name').value.trim(),interval:+$('interval').value||300,server:$('server').value.trim(),mods:collectMods()};
 if(S&&S.scan&&S.scan.available){b.opmode=+$('opmode').value;b.scan_wifi=$('scan_wifi').checked;b.probes=$('probes').checked;b.commands=$('commands').checked}
 if($('key').value.trim())b.key=$('key').value.trim();if($('uipass').value)b.uipass=$('uipass').value;const ap=$('appass').value;if(ap){if(ap!=='-'&&ap.length<8){msg(T.appass_short);return}b.appass=ap}
 try{const r=await api('/api/config',b);if(r.ok===false){msg(r.error==='appass'?T.appass_short:T.err+': '+(r.error||''));return}msg(T.saved);setTimeout(()=>location.reload(),7000)}catch(e){msg(T.err)}};
$('restart').onclick=async()=>{try{await api('/api/restart',{})}catch(e){}msg(T.saved);setTimeout(()=>location.reload(),7000)};
$('reset').onclick=async()=>{if(!confirm(T.reset_q))return;try{await api('/api/reset',{})}catch(e){}msg(T.saved)};
let LF=true;
function lid(p){return esc(p.name||p.id)}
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
 $('lmsgs').innerHTML=(l.msgs||[]).slice(0,12).map(m=>'<div style="padding:6px 0;border-top:1px solid var(--l)"><span class="m">'+(m.mine?T.lme+' → '+(m.to==='*'?T.lall:name(m.to)):name(m.from)+(m.to!=='*'?' → '+T.lme:''))+' · '+T.lago+m.ago+' s'+(m.mine&&m.acked?' · <span class="ok">'+T.lack+'</span>':'')+'</span><br>'+esc(m.text)+'</div>').join('');
 const to=$('lto'),cur=to.value;to.innerHTML='<option value="*">'+T.lall+'</option>'+ps.map(p=>'<option value="'+p.id+'">'+lid(p)+'</option>').join('');to.value=cur||'*';if(!to.value)to.value='*';
 const can=l.ok&&l.paired;['lsendmsg','lsenddata','ltext','lto'].forEach(i=>$(i).disabled=!can);
 if(LF){LF=false;$('lmode').innerHTML=['off','sender','receiver','repeater'].map(m=>'<option value="'+m+'">'+T['l'+m]+'</option>').join('');$('lmode').value=l.mode;
  $('lregion').innerHTML='<option value="">'+T.lpick+'</option>'+(l.regions||[]).map(r=>'<option>'+r+'</option>').join('');$('lregion').value=l.region||'';
  $('lsf').innerHTML=[7,8,9,10,11,12].map(x=>'<option value="'+x+'">SF'+x+(x===7?' · '+T.lsf_fast:x===12?' · '+T.lsf_far:'')+'</option>').join('');$('lsf').value=l.sf;$('ldbm').value=l.want_dbm;$('lgain').value=l.gain}}
async function lpost(p,b){try{const r=await api(p,b);msg(r.ok===false?(r.code===-1?T.ldutyfull:T.lfail):T.sent);load()}catch(e){msg(T.err)}}
$('lsendmsg').onclick=()=>{const t=$('ltext').value.trim();if(!t)return;lpost('/api/lora/msg',{to:$('lto').value,text:t}).then(()=>{$('ltext').value=''})};
$('ltext').onkeydown=e=>{if(e.key==='Enter')$('lsendmsg').click()};
$('lsenddata').onclick=()=>lpost('/api/lora/send',{});
$('lsave').onclick=async()=>{try{await api('/api/lora',{mode:$('lmode').value,region:$('lregion').value,dbm:+$('ldbm').value,gain:+$('lgain').value,sf:+$('lsf').value});msg(T.saved);setTimeout(()=>location.reload(),7000)}catch(e){msg(T.err)}};
document.querySelectorAll('[data-ph]').forEach(e=>e.placeholder=T[e.dataset.ph]);
load();setInterval(load,4000);
</script></body></html>)HTML";
