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
input,select{width:100%;padding:9px 10px;border:1px solid var(--l);border-radius:10px;background:var(--bg);color:var(--t);font:inherit}
button{border:0;border-radius:10px;padding:9px 14px;font:inherit;font-weight:600;background:var(--b);color:#fff;cursor:pointer}
button.s{background:transparent;color:var(--t);border:1px solid var(--l)}button.d{background:var(--r)}
.row{display:flex;gap:8px;flex-wrap:wrap;align-items:center;margin-top:10px}
.grid{display:grid;grid-template-columns:1fr 1fr;gap:0 10px}
table{width:100%;border-collapse:collapse;font-size:14px}td{padding:6px 4px;border-top:1px solid var(--l)}td:last-child{text-align:right;font-variant-numeric:tabular-nums}
.mod{border-top:1px solid var(--l);padding:10px 0}.mod:first-of-type{border-top:0}
.mh{display:flex;align-items:center;gap:10px}.mh input{width:auto;transform:scale(1.3)}.mh b{flex:1}
.mb{margin-left:30px}.mb[hidden]{display:none}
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
<label data-t="server"></label><input id="server"></section>

<section class="card" id="sec-mods"><h2 data-t="modules"></h2><div id="mods"></div>
<div class="grid" id="i2c"><div><label>I²C SDA</label><select id="sda"></select></div><div><label>I²C SCL</label><select id="scl"></select></div></div>
<div class="m warn" id="clash"></div></section>

<section class="card"><h2 data-t="device"></h2>
<label data-t="uipass"></label><input id="uipass" type="password" autocomplete="new-password">
<div class="m" data-t="uipass_h"></div>
<div class="row"><button id="save" data-t="save"></button><button class="s" id="restart" data-t="restart"></button><button class="d" id="reset" data-t="reset"></button></div></section>
<p class="m" style="text-align:center;margin-top:18px">machsdir.io</p>
</main><div id="msg"></div>
<script>
const de=(navigator.language||'').startsWith('de');
const T=de?{values:'Messwerte',send:'Jetzt senden',wifi:'WLAN',scan:'Netze suchen',ssid:'WLAN-Name (SSID)',pass:'WLAN-Passwort',connect:'Verbinden',key:'Geräteschlüssel von machsdir',key_h:'Zu finden in machsdir unter Schnittstellen → deine Selbstbau-Schnittstelle. Leer lassen = unverändert.',name:'Name',interval:'Intervall (Sek.)',server:'Server-Adresse',modules:'Module',device:'Gerät',uipass:'Passwort für diese Seite',uipass_h:'Optional. Benutzername: admin. Leer lassen = unverändert, ein Minus (-) entfernt es.',save:'Speichern und neu starten',restart:'Neu starten',reset:'Werkseinstellungen',none:'Noch keine Werte – Module unten einschalten.',set:'gesetzt',notset:'fehlt',saved:'Gespeichert – das Gerät startet neu …',sent:'Gesendet',err:'Fehler',ago:'vor',s:'s',never:'noch nicht gesendet',next:'nächster in',connecting:'Verbinde …',conn_ok:'Verbunden! Wechsle zurück in dein WLAN und öffne ',conn_bad:'Verbindung fehlgeschlagen – Name und Passwort prüfen.',ap:'Einrichtung: Wähle unten dein WLAN und gib das Passwort ein.',apfb:'Das gespeicherte WLAN ist nicht erreichbar. Neues WLAN eintragen oder warten.',reset_q:'Alle Einstellungen löschen (WLAN, Schlüssel, Module)?',dry:'trocken übernehmen',wet:'nass übernehmen',inv:'umkehren (Öffner)',pin:'Pin',found:'gefunden',notfound:'nicht gefunden',clash:'Achtung: Pin mehrfach belegt: ',bat:'Akku',nokey:'Geräteschlüssel fehlt',calok:'Übernommen'}
:{values:'Readings',send:'Send now',wifi:'Wi-Fi',scan:'Scan networks',ssid:'Wi-Fi name (SSID)',pass:'Wi-Fi password',connect:'Connect',key:'Device key from machsdir',key_h:'Find it in machsdir under Integrations → your DIY integration. Leave empty = unchanged.',name:'Name',interval:'Interval (sec.)',server:'Server address',modules:'Modules',device:'Device',uipass:'Password for this page',uipass_h:'Optional. User name: admin. Leave empty = unchanged, a dash (-) removes it.',save:'Save and restart',restart:'Restart',reset:'Factory reset',none:'No readings yet – switch on modules below.',set:'set',notset:'missing',saved:'Saved – the device restarts …',sent:'Sent',err:'Error',ago:'',s:'s ago',never:'not sent yet',next:'next in',connecting:'Connecting …',conn_ok:'Connected! Switch back to your Wi-Fi and open ',conn_bad:'Connection failed – check name and password.',ap:'Setup: pick your Wi-Fi below and enter the password.',apfb:'The saved Wi-Fi cannot be reached. Enter a new one or wait.',reset_q:'Delete all settings (Wi-Fi, key, modules)?',dry:'take as dry',wet:'take as wet',inv:'invert (NC)',pin:'Pin',found:'found',notfound:'not found',clash:'Warning: pin used twice: ',bat:'Battery',nokey:'device key missing',calok:'Taken'};
const MODS=[
 ['ds18b20',de?'Temperatur (DS18B20)':'Temperature (DS18B20)',[['ds_pin','dig']]],
 ['bh1750',de?'Helligkeit (BH1750)':'Brightness (BH1750)',[]],
 ['bme280',de?'Klima (BME280/BMP280)':'Climate (BME280/BMP280)',[]],
 ['pir',de?'Bewegung (PIR)':'Motion (PIR)',[['pir_pin','in']]],
 ['contact',de?'Tür/Fenster (Reed)':'Door/window (reed)',[['contact_pin','in']]],
 ['soil',de?'Bodenfeuchte':'Soil moisture',[['soil_pin','adc']]],
 ['ldr',de?'Helligkeit einfach (LDR)':'Simple brightness (LDR)',[['ldr_pin','adc']]],
 ['hcsr04',de?'Abstand (HC-SR04)':'Distance (HC-SR04)',[['trig','dig'],['echo','in']]]];
const UNIT={temperature:'°C',humidity:'%',pressure:'hPa',illuminance:'lx',moisture:'%',raw_mv:'mV',light:'%',distance:'cm'};
const $=id=>document.getElementById(id);
document.querySelectorAll('[data-t]').forEach(e=>e.textContent=T[e.dataset.t]);
let S=null,first=true;
function msg(t){const m=$('msg');m.textContent=t;m.style.display='block';clearTimeout(msg.h);msg.h=setTimeout(()=>m.style.display='none',4000)}
async function api(p,b){const o=b===undefined?{}:{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(b)};const r=await fetch(p,o);if(!r.ok)throw new Error(r.status);return r.json()}
function pn(kind,p){const n=S&&S.pin_names&&S.pin_names[kind];return n&&n[p]!==undefined?n[p]:'GPIO '+p}
function opts(sel,list,val,kind){sel.innerHTML='';list.forEach(p=>{const o=document.createElement('option');o.value=p;o.textContent=pn(kind,p);sel.appendChild(o)});if(!list.includes(val)){const o=document.createElement('option');o.value=val;o.textContent=pn(kind,val);sel.appendChild(o)}sel.value=val}
function buildMods(c,pins,found){const box=$('mods');box.innerHTML='';MODS.forEach(([k,n,ps])=>{const d=document.createElement('div');d.className='mod';
 let f=found[k];let st='';if(c[k]&&f!==undefined)st=(f&&f!==0)?(' · '+(typeof f==='number'&&k==='ds18b20'?f+'× ':'')+T.found):(' · '+T.notfound);
 d.innerHTML='<div class="mh"><input type="checkbox" id="m_'+k+'"'+(c[k]?' checked':'')+'><b>'+n+'</b><span class="m '+(st.includes(T.notfound)?'bad':'ok')+'">'+st+'</span></div><div class="mb" id="mb_'+k+'"></div>';
 box.appendChild(d);const b=d.querySelector('.mb');
 ps.forEach(([pk,kind])=>{const l=document.createElement('label');l.textContent=(pk==='trig'?'TRIG ':pk==='echo'?'ECHO ':'')+T.pin;const s=document.createElement('select');s.id='p_'+pk;s.onchange=clash;b.appendChild(l);b.appendChild(s);opts(s,pins[kind],c[pk],kind)});
 if(k==='contact')b.insertAdjacentHTML('beforeend','<div class="mh" style="margin-top:8px"><input type="checkbox" id="contact_inv"'+(c.contact_inv?' checked':'')+'><span>'+T.inv+'</span></div>');
 if(k==='soil')b.insertAdjacentHTML('beforeend','<div class="row"><button class="s" type="button" id="cdry">'+T.dry+'</button><button class="s" type="button" id="cwet">'+T.wet+'</button><span class="m" id="soilcal">'+c.soil_dry+' / '+c.soil_wet+' mV</span></div>');
 const cb=d.querySelector('input');const tog=()=>{b.hidden=!cb.checked||!b.childElementCount;showI2c();clash()};cb.onchange=tog;tog()});
 if($('cdry')){$('cdry').onclick=()=>calib('dry');$('cwet').onclick=()=>calib('wet')}
 opts($('sda'),pins.dig,c.sda);opts($('scl'),pins.dig,c.scl);$('sda').onchange=$('scl').onchange=clash;showI2c();clash()}
function showI2c(){$('i2c').hidden=!(($('m_bh1750')||{}).checked||($('m_bme280')||{}).checked)}
function collectMods(){const m={},c=id=>!!($(id)||{}).checked;MODS.forEach(([k,,ps])=>{m[k]=c('m_'+k);ps.forEach(([pk])=>{if($('p_'+pk))m[pk]=+$('p_'+pk).value})});m.contact_inv=c('contact_inv');if($('sda').value)m.sda=+$('sda').value;if($('scl').value)m.scl=+$('scl').value;return m}
function clash(){const m=collectMods(),used={},dup=[];const use=(p,on)=>{if(!on||p===undefined||isNaN(p))return;if(used[p])dup.push(p);used[p]=1};
 use(m.sda,m.bh1750||m.bme280);use(m.scl,m.bh1750||m.bme280);use(m.ds_pin,m.ds18b20);use(m.pir_pin,m.pir);use(m.contact_pin,m.contact);use(m.soil_pin,m.soil);use(m.ldr_pin,m.ldr);use(m.trig,m.hcsr04);use(m.echo,m.hcsr04);
 const r=(S&&S.reserved)||[];Object.keys(used).forEach(p=>{if(r.includes(+p))dup.push(p)});
 $('clash').textContent=dup.length?T.clash+[...new Set(dup)].map(p=>'GPIO '+p).join(', '):''}
function fmt(v,f){if(typeof v==='boolean')return v?(de?'ja':'yes'):(de?'nein':'no');return v+' '+(UNIT[f]||'')}
function render(s){S=s;$('title').textContent=s.name||s.node;$('fw').textContent=s.fw+' · '+s.board;document.title=(s.name||s.node)+' · machsdir';
 const ch=[];if(s.no_wifi){$('sec-wifi').hidden=true;ch.push('<span class="chip ok">'+esc(s.sta.ip)+'</span>');(s.relays||[]).forEach(r=>ch.push('<span class="chip">USB: '+esc(r)+'</span>'))}else ch.push(s.sta.ok?'<span class="chip ok">WLAN '+esc(s.sta.ssid)+' · '+s.sta.rssi+' dBm · '+s.sta.ip+'</span>':'<span class="chip bad">WLAN –</span>');
 if(s.ap.on)ch.push('<span class="chip warn">AP '+esc(s.ap.ssid)+'</span>');
 ch.push('<span class="chip">'+s.host+'.local</span>');if(s.bat_mv)ch.push('<span class="chip">'+T.bat+' '+(s.bat_mv/1000).toFixed(2)+' V</span>');
 if(!s.cfg.key_set)ch.push('<span class="chip bad">'+T.nokey+'</span>');$('chips').innerHTML=ch.join('');
 const ab=$('apbanner');ab.hidden=!s.ap.on;ab.textContent=s.cfg.ssid&&!s.sta.ok?T.apfb:T.ap;
 if(s.ap.on&&first){const w=$('sec-wifi');w.parentNode.insertBefore(w,$('sec-values'))}
 const rows=[];Object.entries(s.values||{}).forEach(([k,o])=>Object.entries(o).forEach(([f,v])=>rows.push('<tr><td>'+esc(k)+' · '+f+'</td><td>'+esc(fmt(v,f))+'</td></tr>')));
 $('vals').innerHTML=rows.join('')||'<tr><td class="m">'+T.none+'</td></tr>';
 const r=s.report;$('rep').innerHTML=r.code===0?T.never:((r.code===200?'<span class="ok">✓ '+T.sent+'</span>':'<span class="bad">'+T.err+' '+r.code+'</span>')+' · '+T.ago+' '+r.ago+T.s+(r.msg?' · '+esc(r.msg):''))+(s.sta.ok&&s.cfg.key_set?' · '+T.next+' '+r.next+' s':'');
 if(s.soil_mv!==undefined&&$('soilcal'))$('soilcal').textContent=s.cfg.mods.soil_dry+' / '+s.cfg.mods.soil_wet+' mV · '+s.soil_mv+' mV';
 if(first){first=false;const c=s.cfg;$('name').value=c.name;$('interval').value=c.interval;$('server').value=c.server;$('ssid').value=c.ssid;
  $('key').placeholder=c.key_set?'mdk_… ('+T.set+')':'mdk_…';$('pass').placeholder=c.pass_set?'•••••• ('+T.set+')':'';$('uipass').placeholder=c.uipass_set?'•••••• ('+T.set+')':'';buildMods(c.mods,s.pins,s.found||{})}}
function esc(t){return String(t).replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'})[c])}
async function load(){try{render(await api('/api/state'))}catch(e){}}
async function calib(w){try{await api('/api/calib',{what:w});msg(T.calok);first=false;load()}catch(e){msg(T.err)}}
$('send').onclick=async()=>{try{const r=await api('/api/send',{});msg(r.code===200?T.sent:T.err+' '+r.code);load()}catch(e){msg(T.err)}};
$('scan').onclick=async()=>{$('nets').textContent='…';try{const n=await api('/api/wifi/scan');$('nets').innerHTML='';n.forEach(x=>{const d=document.createElement('div');d.className='net';d.innerHTML='<span>'+(x.lock?'🔒 ':'')+esc(x.ssid)+'</span><span class="m">'+x.rssi+' dBm</span>';d.onclick=()=>{$('ssid').value=x.ssid;$('pass').focus()};$('nets').appendChild(d)})}catch(e){$('nets').textContent=T.err}};
$('wifisave').onclick=async()=>{const ssid=$('ssid').value.trim();if(!ssid)return;$('wifistate').textContent=T.connecting;
 try{await api('/api/wifi',{ssid,pass:$('pass').value});const t0=Date.now();const poll=async()=>{const s=await api('/api/state').catch(()=>null);
  if(s&&s.sta.ok&&s.sta.ssid===ssid){$('wifistate').innerHTML='<span class="ok">'+T.conn_ok+'http://'+s.sta.ip+' (http://'+s.host+'.local)</span>';render(s);return}
  if(s&&s.wifi_fail||Date.now()-t0>30000){$('wifistate').innerHTML='<span class="bad">'+T.conn_bad+'</span>';return}setTimeout(poll,1500)};setTimeout(poll,2000)}catch(e){$('wifistate').textContent=T.err}};
$('save').onclick=async()=>{const b={name:$('name').value.trim(),interval:+$('interval').value||300,server:$('server').value.trim(),mods:collectMods()};
 if($('key').value.trim())b.key=$('key').value.trim();if($('uipass').value)b.uipass=$('uipass').value;
 try{const r=await api('/api/config',b);if(r.ok===false){msg(T.err+': '+(r.error||''));return}msg(T.saved);setTimeout(()=>location.reload(),7000)}catch(e){msg(T.err)}};
$('restart').onclick=async()=>{try{await api('/api/restart',{})}catch(e){}msg(T.saved);setTimeout(()=>location.reload(),7000)};
$('reset').onclick=async()=>{if(!confirm(T.reset_q))return;try{await api('/api/reset',{})}catch(e){}msg(T.saved)};
load();setInterval(load,4000);
</script></body></html>)HTML";
