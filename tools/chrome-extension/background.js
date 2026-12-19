// Copyright (c) 2026 Joachim Sicker – machsdir.io · MIT-Lizenz (siehe LICENSE) · Hinweis auf machsdir.io bei Weitergabe bitte erhalten
// machsdir.io – Hintergrund: Benachrichtigungen, Kontextmenü „An machsdir.io senden“, Gerätebrücke (HTTP-Geräte im LAN)
import { api, cfg, save, webBase, L } from './api.js';

const NOTIF_MIN = 1;    // Benachrichtigungen jede Minute prüfen
const BRIDGE_MIN = 0.5; // Gerätebrücke alle 30 s (kürzeste Zeit für chrome.alarms)

// ---------------- Einrichtung ----------------

async function setup() {
  const c = await cfg();
  await chrome.alarms.clearAll();
  if (c.key && c.notify) chrome.alarms.create('notif', { periodInMinutes: NOTIF_MIN, delayInMinutes: 0.1 });
  if (c.key && c.bridge) chrome.alarms.create('bridge', { periodInMinutes: BRIDGE_MIN, delayInMinutes: 0.1 });
  if (!c.notify) chrome.action.setBadgeText({ text: '' });
  await buildMenu(c);
}

chrome.runtime.onInstalled.addListener(async (d) => {
  await setup();
  const c = await cfg();
  if (d.reason === 'install' && !c.key) chrome.runtime.openOptionsPage();
});
chrome.runtime.onStartup.addListener(setup);
chrome.storage.onChanged.addListener((ch) => {
  if (['key', 'url', 'notify', 'bridge', 'targets'].some((k) => k in ch)) setup();
});
chrome.runtime.onMessage.addListener((msg, _s, reply) => {
  if (msg && msg.type === 'bridge-now') { bridgeTick().then((r) => reply(r)).catch((e) => reply({ error: e.message })); return true; }
  if (msg && msg.type === 'notif-now') { notifTick().then(() => reply({ ok: true })).catch((e) => reply({ error: e.message })); return true; }
  return false;
});

chrome.alarms.onAlarm.addListener((a) => {
  if (a.name === 'notif') notifTick().catch(() => {});
  if (a.name === 'bridge') bridgeTick().catch(() => {});
});

// ---------------- Benachrichtigungen ----------------

const links = new Map(); // Benachrichtigungs-ID → Link

async function notifTick() {
  const c = await cfg();
  if (!c.key || !c.notify) return;
  const j = await api('GET', '/notifications?limit=20' + (c.lastNotif ? '&after=' + c.lastNotif : ''), null, c);
  const list = j.data.notifications || [];
  chrome.action.setBadgeBackgroundColor({ color: '#0071e3' });
  chrome.action.setBadgeText({ text: j.data.unread ? String(Math.min(99, j.data.unread)) : '' });
  if (!list.length) return;
  const maxId = Math.max(...list.map((n) => n.id));
  // Beim ersten Mal nur merken, damit nicht alle alten Meldungen aufpoppen
  if (c.lastNotif) {
    for (const n of list.filter((x) => !x.read).sort((a, b) => a.id - b.id).slice(-5)) {
      const id = 'machsdir-' + n.id;
      links.set(id, { link: n.link, nid: n.id });
      chrome.notifications.create(id, {
        type: 'basic', iconUrl: 'icons/128.png', title: n.title, message: n.body || '', contextMessage: 'machsdir',
        priority: n.level === 'error' || n.level === 'warn' || n.level === 'danger' ? 2 : 0,
      });
    }
  }
  await save({ lastNotif: maxId });
}

chrome.notifications.onClicked.addListener(async (id) => {
  const c = await cfg();
  // Nach einem Neustart des Hintergrunds ist die Zuordnung weg – Link dann aus der ID bauen
  const l = links.get(id) || (/^machsdir-\d+$/.test(id) ? { nid: parseInt(id.slice(9), 10), link: webBase(c.url) + '/account/notifications/' + id.slice(9) + '/open' } : null);
  if (l) {
    chrome.tabs.create({ url: l.link });
    api('POST', '/notifications/read', { ids: [l.nid] }, c).catch(() => {});
  } else if (id.startsWith('machsdir-sent-')) {
    chrome.tabs.create({ url: webBase(c.url) + '/i/' + id.slice('machsdir-sent-'.length).split('|')[0] });
  }
  chrome.notifications.clear(id);
});

// ---------------- Kontextmenü ----------------

async function buildMenu(c) {
  await chrome.contextMenus.removeAll();
  if (!c.key) return;
  const targets = (c.targets || []).filter((t) => t && t.uuid && t.action);
  if (!targets.length) {
    chrome.contextMenus.create({ id: 'setup', title: L('An machsdir.io senden – Ziel einrichten …', 'Send to machsdir.io – set up a target …'), contexts: ['selection', 'link'] });
    return;
  }
  chrome.contextMenus.create({ id: 'root', title: L('An machsdir.io senden', 'Send to machsdir.io'), contexts: ['selection', 'link', 'page'] });
  targets.slice(0, 8).forEach((t, i) => {
    chrome.contextMenus.create({ id: 't' + i, parentId: 'root', title: t.title + ' → ' + t.action, contexts: ['selection', 'link', 'page'] });
  });
}

chrome.contextMenus.onClicked.addListener(async (info, tab) => {
  if (info.menuItemId === 'setup') { chrome.runtime.openOptionsPage(); return; }
  const c = await cfg();
  const t = (c.targets || [])[parseInt(String(info.menuItemId).slice(1), 10)];
  if (!t) return;
  const text = (info.selectionText || info.linkUrl || (tab && tab.url) || '').trim().slice(0, 4000);
  const body = t.param ? { [t.param]: text } : {};
  try {
    await api('POST', '/i/' + t.uuid + '/' + encodeURIComponent(t.action), body, c);
    chrome.notifications.create('machsdir-sent-' + t.uuid + '|' + Date.now(), {
      type: 'basic', iconUrl: 'icons/128.png', title: L('Gespeichert in „', 'Saved to “') + t.title + L('“', '”'),
      message: text.length > 120 ? text.slice(0, 120) + '…' : text, contextMessage: 'machsdir',
    });
  } catch (e) {
    chrome.notifications.create('machsdir-err-' + Date.now(), { type: 'basic', iconUrl: 'icons/128.png', title: L('Nicht gespeichert', 'Not saved'), message: e.message });
  }
});

// ---------------- Gerätebrücke ----------------

let running = false;

async function stationId(c) {
  if (c.station && c.station.length >= 16) return c.station;
  const b = crypto.getRandomValues(new Uint8Array(16));
  const s = Array.from(b, (x) => x.toString(16).padStart(2, '0')).join('');
  await save({ station: s });
  return s;
}

/** HTTP-Befehl wie in der Gerätebrücke im Browser (ohne CORS-Grenzen dank Host-Berechtigung). */
async function runHttp(d, x) {
  const path = x.path || '';
  const url = /^https?:\/\//i.test(path) ? path : d.config.base_url + (path && !path.startsWith('/') ? '/' : '') + path;
  const ctl = new AbortController();
  const timer = setTimeout(() => ctl.abort(), d.config.timeout_ms || 8000);
  const headers = Object.assign({}, Array.isArray(d.config.headers) ? {} : d.config.headers || {});
  const method = x.method || 'GET';
  const hasBody = x.body && !['GET', 'DELETE'].includes(method);
  if (hasBody && !Object.keys(headers).some((k) => k.toLowerCase() === 'content-type')) headers['Content-Type'] = x.content_type || 'application/json';
  try {
    const res = await fetch(url, { method, headers, body: hasBody ? x.body : undefined, signal: ctl.signal });
    const text = await res.text();
    if (!res.ok) throw new Error('HTTP ' + res.status + ': ' + text.slice(0, 200));
    return text;
  } catch (e) {
    if (e.name === 'AbortError') throw new Error(L('Zeitüberschreitung', 'Timeout'));
    throw e;
  } finally {
    clearTimeout(timer);
  }
}

async function bridgeTick() {
  if (running) return { busy: true };
  running = true;
  let done = 0;
  try {
    const c = await cfg();
    if (!c.key || !c.bridge) return { off: true };
    const station = await stationId(c);
    const name = c.bridgeName || 'Chrome';
    let serving = [];
    for (let round = 0; round < 6; round++) {
      const j = await api('POST', '/bridge/poll', { station, name, serving, max: 5 }, c);
      const next = (j.data.devices || []).filter((d) => d.kind === 'http').map((d) => d.id).sort((a, b) => a - b);
      const changed = JSON.stringify(next) !== JSON.stringify(serving);
      serving = next;
      for (const job of j.data.jobs || []) {
        let ok = true; let raw = ''; let error = '';
        try { raw = await runHttp(job.device, job.exec || {}); } catch (e) { ok = false; error = e.message; }
        await api('POST', '/bridge/result', { station: j.data.station, job: job.id, ok, raw, error }, c).catch(() => {});
        done++;
      }
      if (!(j.data.jobs || []).length && !changed) break; // nichts mehr zu tun
    }
    await save({ bridgeLast: Date.now(), bridgeServing: serving.length, bridgeDone: done });
    return { ok: true, serving: serving.length, done };
  } finally {
    running = false;
  }
}
