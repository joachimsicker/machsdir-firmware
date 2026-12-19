// machsdir.io – gemeinsame Hilfen für Popup, Optionen und Hintergrund (Chrome-Erweiterung, Manifest V3)

export const DEFAULTS = {
  url: 'https://api.machsdir.io/v1',
  key: '',
  notify: true,
  bridge: false,
  bridgeName: '',
  favorites: [],
  targets: [],      // Kontextmenü: [{ uuid, title, action, param }]
  lastNotif: 0,
  station: '',
};

export const de = (navigator.language || 'de').toLowerCase().startsWith('de');
export const L = (deText, enText) => (de ? deText : enText);

export async function cfg() {
  const c = await chrome.storage.local.get(Object.keys(DEFAULTS));
  return { ...DEFAULTS, ...c };
}

export async function save(patch) {
  await chrome.storage.local.set(patch);
}

/** Weboberfläche zur API-Adresse: https://api.machsdir.io/v1 → https://machsdir.io, https://x.de/api/v1 → https://x.de */
export function webBase(api) {
  try {
    const u = new URL(api);
    u.hostname = u.hostname.replace(/^api\./, '');
    return u.origin;
  } catch (e) {
    return 'https://machsdir.io';
  }
}

export class ApiError extends Error {
  constructor(status, message, code) {
    super(message);
    this.status = status;
    this.code = code;
  }
}

/** Aufruf der machsdir.io-API mit dem gespeicherten Schlüssel. */
export async function api(method, path, body, c) {
  c = c || (await cfg());
  if (!c.key) throw new ApiError(0, L('Kein API-Schlüssel – bitte in den Einstellungen eintragen.', 'No API key – please set it in the options.'), 'no_key');
  const res = await fetch(c.url.replace(/\/+$/, '') + path, {
    method,
    headers: { Authorization: 'Bearer ' + c.key, Accept: 'application/json', ...(body ? { 'Content-Type': 'application/json' } : {}) },
    body: body ? JSON.stringify(body) : undefined,
  });
  let j = null;
  try { j = await res.json(); } catch (e) { /* keine JSON-Antwort */ }
  if (!res.ok || !j || j.ok === false) {
    const msg = (j && j.error && (j.error.message || j.error.code)) || 'HTTP ' + res.status;
    throw new ApiError(res.status, msg, j && j.error && j.error.code);
  }
  return j;
}

/** Kurze Darstellung eines gelesenen Werts. */
export function summarize(data) {
  if (data === null || data === undefined) return '–';
  if (typeof data !== 'object') return String(data);
  for (const k of ['value', 'count', 'text', 'state', 'status', 'current', 'total']) {
    if (k in data && (typeof data[k] !== 'object' || data[k] === null)) return String(data[k]);
  }
  const s = JSON.stringify(data);
  return s.length > 80 ? s.slice(0, 80) + '…' : s;
}
