// machsdir.io – Einstellungen: Verbindung, Benachrichtigungen, Kontextmenü-Ziele, Gerätebrücke
import { api, cfg, save, L } from './api.js';

const T = {
  title: L('machsdir.io für Chrome', 'machsdir.io for Chrome'),
  lead: L('Deine Bausteine im Browser, markierten Text speichern, Benachrichtigungen und eine Gerätebrücke im Hintergrund.',
    'Your blocks in the browser, save selected text, notifications and a background device bridge.'),
  conn: L('Verbindung', 'Connection'),
  key: L('API-Schlüssel', 'API key'),
  key_hint: L('In machsdir.io unter Zugriff & KI → API-Benutzer anlegen. Lesen reicht für Popup und Benachrichtigungen; für Eintragen, Kontextmenü und Gerätebrücke braucht er Schreibrecht (Gerätebrücke: auf alle Bausteine).',
    'Create one in machsdir.io under Access & AI → API users. Read is enough for the popup and notifications; writing, the context menu and the device bridge need write access (device bridge: all blocks).'),
  url: L('API-Adresse', 'API address'),
  save: L('Speichern', 'Save'),
  test: L('Verbindung testen', 'Test connection'),
  notif_h: L('Benachrichtigungen', 'Notifications'),
  notif: L('Hinweise aus machsdir.io als Chrome-Benachrichtigung', 'Show machsdir.io notices as Chrome notifications'),
  notif_hint: L('Monitor ausgefallen, Automation, Credits knapp … – geprüft wird jede Minute, die Zahl am Symbol zeigt Ungelesenes. Kostenlos.',
    'Monitor down, automation, low credits … – checked every minute, the badge shows unread ones. Free.'),
  menu_h: L('Rechtsklick „An machsdir.io senden“', 'Right-click “Send to machsdir.io”'),
  menu_hint: L('Markierten Text, Link oder Seitenadresse an einen Baustein schicken, z. B. eine Notiz- oder Listenbaustein. Bis zu 8 Ziele.',
    'Send selected text, a link or the page address to a block, e.g. a note or list block. Up to 8 targets.'),
  add: L('+ Ziel hinzufügen', '+ Add target'),
  bridge_h: L('Gerätebrücke im Hintergrund', 'Background device bridge'),
  bridge: L('Befehle für HTTP-Geräte im lokalen Netz ausführen, auch ohne offenen Tab', 'Run commands for HTTP devices on the local network, even without an open tab'),
  bridge_hint: L('Chrome prüft alle 30 Sekunden, ob Aufträge anstehen. Serielle und Bluetooth-Geräte gehen hier nicht – dafür die Gerätebrücke im Browser-Tab, den ESP32 oder „machsdir bridge“ auf einem Raspberry Pi nutzen. Braucht die Erlaubnis, Adressen im lokalen Netz aufzurufen.',
    'Chrome checks every 30 seconds for jobs. Serial and Bluetooth devices are not possible here – use the bridge tab, the ESP32 or “machsdir bridge” on a Raspberry Pi. Needs permission to access local network addresses.'),
  bname: L('Name dieser Gerätebrücke', 'Name of this bridge'),
};
document.querySelectorAll('[data-t]').forEach((n) => { n.textContent = T[n.dataset.t] || n.textContent; });
document.title = T.title;

const $ = (s) => document.querySelector(s);
const el = (tag, props = {}, ...kids) => { const e = Object.assign(document.createElement(tag), props); for (const k of kids) e.append(k); return e; };
let C;
let instances = [];
const schemas = new Map();

function status(box, text, cls = 'muted') { box.className = 'status small ' + cls; box.textContent = text; }

/** Erlaubnis für eigene Server-Adresse bzw. lokale Geräte (muss aus einem Klick heraus kommen). */
async function ensureHost(origins) {
  const need = [];
  for (const o of origins) {
    if (!(await chrome.permissions.contains({ origins: [o] }))) need.push(o);
  }
  return !need.length || chrome.permissions.request({ origins: need });
}

function originPattern(u) {
  try { const x = new URL(u); return x.protocol + '//' + x.hostname + '/*'; } catch (e) { return null; }
}

async function loadInstances() {
  if (!C.key) return;
  try {
    instances = (await api('GET', '/instances', null, C)).data.instances || [];
  } catch (e) { instances = []; }
}

async function schema(module) {
  if (!schemas.has(module)) schemas.set(module, api('GET', '/modules/' + encodeURIComponent(module), null, C).then((j) => j.data).catch(() => null));
  return schemas.get(module);
}

async function targetRow(t, idx) {
  const inst = el('select', { className: 'in' });
  inst.append(el('option', { value: '', textContent: L('– Baustein wählen –', '– choose block –') }));
  for (const i of instances) inst.append(el('option', { value: i.uuid, textContent: (i.title || i.uuid) + ' (' + i.module + ')', selected: i.uuid === t.uuid }));
  const act = el('select', { className: 'in' });
  const par = el('select', { className: 'in' });
  const del = el('button', { className: 'btn', textContent: '✕', title: L('Entfernen', 'Remove') });
  const fill = async (keep) => {
    const i = instances.find((x) => x.uuid === inst.value);
    act.replaceChildren(); par.replaceChildren();
    if (!i) return;
    const s = await schema(i.module);
    const writes = (s && s.actions ? s.actions : []).filter((a) => a.method !== 'GET' && !['delete', 'reset', 'reset-data', 'clear'].includes(a.action));
    for (const a of writes) act.append(el('option', { value: a.action, textContent: a.action, selected: keep && a.action === t.action }));
    const fillPar = () => {
      par.replaceChildren(el('option', { value: '', textContent: L('(ohne Wert)', '(no value)') }));
      const a = writes.find((x) => x.action === act.value);
      for (const p of (a ? a.params : []).filter((x) => x.name !== 'time')) {
        par.append(el('option', { value: p.name, textContent: p.name + (p.required ? ' *' : ''), selected: keep ? p.name === t.param : p.required }));
      }
      // Ohne Pflichtfeld: ein Textfeld nehmen, wenn es eins gibt – sonst ohne Wert (z. B. Zähler +1)
      if (!keep && a && !a.params.some((p) => p.required)) {
        const txt = a.params.find((p) => ['value', 'text', 'note', 'item', 'entry', 'content', 'url', 'message', 'name'].includes(p.name));
        par.value = txt ? txt.name : '';
      }
    };
    fillPar();
    act.onchange = () => { keep = false; fillPar(); };
  };
  inst.onchange = () => fill(false);
  await fill(true);
  const row = el('div', { className: 'trow' }, inst, act, par, del);
  row.dataset.idx = String(idx);
  del.onclick = () => row.remove();
  return row;
}

function collectTargets() {
  return Array.from(document.querySelectorAll('#targets .trow')).map((r) => {
    const [inst, act, par] = r.querySelectorAll('select');
    const i = instances.find((x) => x.uuid === inst.value);
    return i && act.value ? { uuid: i.uuid, title: i.title || i.module, action: act.value, param: par.value } : null;
  }).filter(Boolean).slice(0, 8);
}

async function renderTargets() {
  const box = $('#targets');
  box.replaceChildren();
  if (!C.key) { box.append(el('p', { className: 'small muted', textContent: L('Erst den API-Schlüssel speichern.', 'Save the API key first.') })); return; }
  const list = C.targets.length ? C.targets : [];
  for (const [k, t] of list.entries()) box.append(await targetRow(t, k));
}

async function saveAll() {
  const st = $('#st');
  const url = $('#url').value.trim() || 'https://api.machsdir.io/v1';
  const o = originPattern(url);
  if (!o) { status(st, L('Ungültige Adresse.', 'Invalid address.'), 'err'); return; }
  if (!o.startsWith('https://api.machsdir.io') && !(await ensureHost([o]))) { status(st, L('Ohne Erlaubnis für diese Adresse geht es nicht.', 'Permission for this address is required.'), 'err'); return; }
  const bridge = $('#bridge').checked;
  if (bridge && !(await ensureHost(['http://*/*', 'https://*/*']))) {
    $('#bridge').checked = false;
    status($('#bst'), L('Ohne Erlaubnis für lokale Adressen kann die Gerätebrücke keine Geräte erreichen.', 'Without permission for local addresses the bridge cannot reach devices.'), 'err');
    return;
  }
  const keyChanged = $('#key').value.trim() !== C.key || url !== C.url;
  await save({ key: $('#key').value.trim(), url, notify: $('#notify').checked, bridge, bridgeName: $('#bname').value.trim(),
    targets: keyChanged ? [] : collectTargets(), ...(keyChanged ? { lastNotif: 0, favorites: [] } : {}) });
  C = await cfg();
  status(st, '✓ ' + L('Gespeichert.', 'Saved.'), 'okc');
  if (keyChanged) { await loadInstances(); await renderTargets(); }
  if (bridge) chrome.runtime.sendMessage({ type: 'bridge-now' }, (r) => {
    if (r && r.ok) status($('#bst'), L('Gerätebrücke aktiv – bedient ', 'Bridge active – serving ') + r.serving + L(' HTTP-Geräte.', ' HTTP devices.'), 'okc');
    else if (r && r.error) status($('#bst'), r.error, 'err');
  });
}

async function test() {
  const st = $('#st');
  status(st, '…');
  try {
    const tmp = { ...C, key: $('#key').value.trim(), url: $('#url').value.trim() || C.url };
    const me = await api('GET', '/me', null, tmp);
    const perm = me.data.api_user ? me.data.api_user.permission : 'manage';
    status(st, '✓ ' + me.data.email + ' · ' + new Intl.NumberFormat().format(me.data.credits) + ' Credits · ' + L('Recht: ', 'permission: ') + perm, 'okc');
  } catch (e) {
    status(st, e.message, 'err');
  }
}

async function init() {
  C = await cfg();
  $('#key').value = C.key;
  $('#url').value = C.url;
  $('#notify').checked = C.notify;
  $('#bridge').checked = C.bridge;
  $('#bname').value = C.bridgeName;
  $('#save').onclick = saveAll;
  $('#test').onclick = test;
  $('#add').onclick = async () => {
    if (!C.key) { status($('#st'), L('Erst den API-Schlüssel speichern.', 'Save the API key first.'), 'err'); return; }
    if (document.querySelectorAll('#targets .trow').length >= 8) return;
    $('#targets').append(await targetRow({}, Date.now()));
  };
  const b = await chrome.storage.local.get(['bridgeLast', 'bridgeServing', 'bridgeDone']);
  if (C.bridge && b.bridgeLast) status($('#bst'), L('Zuletzt geprüft: ', 'Last check: ') + new Date(b.bridgeLast).toLocaleTimeString() + ' · ' + b.bridgeServing + L(' HTTP-Geräte', ' HTTP devices'));
  await loadInstances();
  await renderTargets();
}
init();
