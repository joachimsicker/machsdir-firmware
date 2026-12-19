// machsdir.io – Popup: eigene Bausteine, Werte ansehen, schnell etwas eintragen oder auslösen
import { api, cfg, save, webBase, summarize, L } from './api.js';

const $ = (s) => document.querySelector(s);
const el = (tag, props = {}, ...kids) => {
  const e = Object.assign(document.createElement(tag), props);
  for (const k of kids) e.append(k);
  return e;
};

let C;
let all = [];
let view = 'fav';
const schemas = new Map();

$('#q').placeholder = L('Bausteine suchen …', 'Search blocks …');
$('#tab-fav').textContent = L('Favoriten', 'Favourites');
$('#tab-all').textContent = L('Alle', 'All');
$('#bell').title = L('Benachrichtigungen', 'Notifications');
$('#opts').title = L('Einstellungen', 'Options');
$('#hint').textContent = L('Lesen/Eintragen zählt wie ein API-Aufruf', 'Reading/writing counts as an API call');
$('#open').textContent = L('machsdir.io öffnen', 'Open machsdir.io');
$('#opts').addEventListener('click', () => chrome.runtime.openOptionsPage());

function message(text, cls = 'muted') {
  $('#list').replaceChildren(el('div', { className: 'empty ' + cls, textContent: text }));
}

function setTab(v) {
  view = v;
  $('#tab-fav').setAttribute('aria-selected', String(v === 'fav'));
  $('#tab-all').setAttribute('aria-selected', String(v === 'all'));
  render();
}
$('#tab-fav').addEventListener('click', () => setTab('fav'));
$('#tab-all').addEventListener('click', () => setTab('all'));
$('#q').addEventListener('input', () => render());

function render() {
  const q = $('#q').value.trim().toLowerCase();
  let rows = all;
  if (view === 'fav' && !q) rows = all.filter((i) => C.favorites.includes(i.uuid));
  if (q) rows = all.filter((i) => (i.title + ' ' + i.module).toLowerCase().includes(q));
  if (!rows.length) {
    message(view === 'fav' && !q ? L('Noch keine Favoriten – unter „Alle“ den Stern setzen.', 'No favourites yet – star blocks under “All”.') : L('Nichts gefunden.', 'Nothing found.'));
    return;
  }
  $('#list').replaceChildren(...rows.slice(0, 200).map((i) => {
    const fav = C.favorites.includes(i.uuid);
    const star = el('button', { className: 'star' + (fav ? ' on' : ''), textContent: '★', title: L('Favorit', 'Favourite') });
    star.addEventListener('click', async (e) => {
      e.stopPropagation();
      C.favorites = fav ? C.favorites.filter((u) => u !== i.uuid) : [...C.favorites, i.uuid];
      await save({ favorites: C.favorites });
      render();
    });
    const row = el('div', { className: 'row', tabIndex: 0 }, star,
      el('div', { className: 't' }, el('div', { textContent: i.title || i.uuid }), el('div', { className: 'small muted', textContent: i.module })));
    row.addEventListener('click', () => open(i));
    row.addEventListener('keydown', (e) => { if (e.key === 'Enter') open(i); });
    return row;
  }));
}

async function schema(module) {
  if (!schemas.has(module)) schemas.set(module, api('GET', '/modules/' + encodeURIComponent(module), null, C).then((j) => j.data).catch(() => null));
  return schemas.get(module);
}

async function open(i) {
  const d = $('#detail');
  d.hidden = false;
  const valBox = el('div', { className: 'val', textContent: '…' });
  const raw = el('pre', { className: 'json', hidden: true });
  const acts = el('div', { className: 'acts' });
  const form = el('div');
  const status = el('div', { className: 'small status' });
  const link = el('a', { href: webBase(C.url) + '/i/' + i.uuid, target: '_blank', textContent: L('In machsdir.io öffnen', 'Open in machsdir.io') });
  d.replaceChildren(el('div', { className: 'small muted' }, (i.title || i.uuid) + ' · ' + i.module + ' · ', link), valBox, raw, acts, form, status);

  const read = async () => {
    try {
      const j = await api('GET', '/i/' + i.uuid, null, C);
      const v = j.data && typeof j.data === 'object' && 'state' in j.data ? j.data.state : j.data; // Lesen liefert Baustein + Zustand
      valBox.textContent = summarize(v);
      raw.textContent = JSON.stringify(v, null, 2);
      raw.hidden = typeof v !== 'object' || v === null;
    } catch (e) {
      valBox.textContent = '–';
      status.className = 'small status err';
      status.textContent = e.message;
    }
  };
  read();

  const s = await schema(i.module);
  const writes = (s && s.actions ? s.actions : []).filter((a) => a.method !== 'GET' && !['delete', 'reset-data'].includes(a.action)).slice(0, 8);
  for (const a of writes) {
    const b = el('button', { className: 'btn', textContent: a.action, title: a.description || '' });
    b.addEventListener('click', () => {
      const params = (a.params || []).filter((p) => p.name !== 'time');
      if (!params.length) { run(a, {}); return; }
      // Eingabefelder für die Parameter (Pflichtfelder zuerst)
      const inputs = params.slice(0, 3).map((p) => el('input', { className: 'in', placeholder: p.name + (p.required ? ' *' : ''), title: p.description || '' }));
      const go = el('button', { className: 'btn btn-p', textContent: L('Senden', 'Send') });
      const send = () => {
        const body = {};
        params.slice(0, 3).forEach((p, k) => {
          const v = inputs[k].value;
          if (v === '') return;
          body[p.name] = ['int', 'uint', 'float', 'number'].includes(p.type) && v.trim() !== '' && !isNaN(v.replace(',', '.')) ? Number(v.replace(',', '.')) : v;
        });
        run(a, body);
      };
      go.addEventListener('click', send);
      inputs.forEach((inp) => inp.addEventListener('keydown', (e) => { if (e.key === 'Enter') send(); }));
      form.replaceChildren(el('div', { className: 'small muted', textContent: a.description || a.action }), el('div', { className: 'act-form' }, ...inputs, go));
      inputs[0].focus();
    });
    acts.append(b);
  }
  if (!writes.length) acts.append(el('span', { className: 'small muted', textContent: L('Nur lesen.', 'Read only.') }));

  async function run(a, body) {
    status.className = 'small status muted';
    status.textContent = '…';
    try {
      const j = await api('POST', '/i/' + i.uuid + '/' + encodeURIComponent(a.action), body, C);
      status.className = 'small status okc';
      status.textContent = '✓ ' + a.action + (j.data !== undefined ? ' → ' + summarize(j.data) : '');
      form.replaceChildren();
      read();
    } catch (e) {
      status.className = 'small status err';
      status.textContent = e.message;
    }
  }
}

async function init() {
  C = await cfg();
  $('#open').href = webBase(C.url) + '/account';
  $('#bell').addEventListener('click', () => chrome.tabs.create({ url: webBase(C.url) + '/account/notifications' }));
  if (!C.key) {
    $('#who').textContent = L('nicht verbunden', 'not connected');
    const b = el('button', { className: 'btn btn-p', textContent: L('API-Schlüssel eintragen', 'Enter API key') });
    b.addEventListener('click', () => chrome.runtime.openOptionsPage());
    $('#list').replaceChildren(el('div', { className: 'empty' }, el('p', { textContent: L('Verbinde die Erweiterung mit deinem machsdir.io-Konto.', 'Connect the extension to your machsdir.io account.') }), b));
    return;
  }
  message(L('Lade …', 'Loading …'));
  try {
    const [me, list] = await Promise.all([api('GET', '/me', null, C), api('GET', '/instances', null, C)]);
    $('#who').textContent = me.data.email + ' · ' + new Intl.NumberFormat().format(me.data.credits) + ' Credits';
    all = list.data.instances || [];
    setTab(C.favorites.length ? 'fav' : 'all');
  } catch (e) {
    $('#who').textContent = L('Fehler', 'Error');
    message(e.message, 'err');
  }
  if (C.notify) {
    api('GET', '/notifications?limit=1', null, C).then((j) => {
      const n = j.data.unread;
      $('#unread').hidden = !n;
      $('#unread').textContent = n > 99 ? '99+' : String(n);
    }).catch(() => {});
  }
}
init();
