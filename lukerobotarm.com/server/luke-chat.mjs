/**
 * Assembly helper: mint a Gemini Live ephemeral token.
 * Vite mounts POST /api/luke-session. Production: `node server/luke-chat.mjs --listen`.
 *
 * Limits (release). Debug/dev is looser — see limitsFor().
 * Ceiling: in-process maps (reset on restart); upgrade: shared store.
 *
 * Self-check: node server/luke-chat.mjs --self-check
 */
import http from 'node:http';
import { readFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { handleCatalogRequest, isCatalogApi } from './prices.mjs';

const MODEL = 'gemini-3.1-flash-live-preview';
const DAY_MS = 24 * 60 * 60 * 1000;
const RELEASE = {
  // A real assembly took ~20 min (with problems); reconnects inside this window reuse the slot.
  sessionMs: 45 * 60 * 1000,
  userPerDay: 1,
  ipPerDay: 3,
  // Tokens one visitor may ask for in a day, a network ipPerDay times as many. Every reconnect asks for one:
  // a voice connection lasts about ten minutes, so 45 minutes take five, the rest is for reloads and lost connections.
  tokensPerDay: 12,
  maxOutputTokens: 1024,
};
const DEBUG = {
  sessionMs: 30 * 60 * 1000,
  userPerDay: 20,
  ipPerDay: 50,
  tokensPerDay: 200,
  maxOutputTokens: 2048,
};

function loadPrompt() {
  const src = readFileSync(
    join(dirname(fileURLToPath(import.meta.url)), '../src/assembly/luke-assembly-prompt.ts'),
    'utf8',
  );
  const start = src.indexOf('`') + 1;
  const end = src.lastIndexOf('`');
  if (start < 1 || end <= start) throw new Error('assembly prompt missing');
  return src.slice(start, end);
}

export const LUKE_ASSEMBLY_PROMPT = loadPrompt();

export function limitsFor(debug) {
  return debug ? DEBUG : RELEASE;
}

export function promptFor(lang) {
  const locale = String(lang || 'en').slice(0, 16);
  return LUKE_ASSEMBLY_PROMPT.replaceAll('{{lang}}', locale);
}

/** @typedef {{ at: number }} Hit */

function prune(list, now) {
  return list.filter((h) => now - h.at < DAY_MS);
}

/**
 * `asked` holds the tokens asked for, by visitor and by network: without it a visitor who reconnects inside the
 * session time gets a new token every time, without end.
 * @param {{ userId: string, ip: string, now?: number, debug: boolean }} q
 * @param {{ users: Map<string, Hit[]>, ips: Map<string, Hit[]>, active: Map<string, number>, asked?: Map<string, Hit[]> }} store
 */
export function takeSessionSlot(q, store) {
  const now = q.now ?? Date.now();
  const lim = limitsFor(q.debug);
  const userId = String(q.userId || '').slice(0, 64);
  const ip = String(q.ip || 'unknown').slice(0, 64);
  if (!userId) return { ok: false, status: 400, error: 'Missing user id', lim };

  const asked = (store.asked ??= new Map());
  const [byUser, byNetwork] = [`user ${userId}`, `network ${ip}`];
  const userAsked = prune(asked.get(byUser) || [], now);
  const networkAsked = prune(asked.get(byNetwork) || [], now);
  if (userAsked.length >= lim.tokensPerDay) {
    return { ok: false, status: 429, error: 'Luke was started too often today', lim };
  }
  if (networkAsked.length >= lim.tokensPerDay * lim.ipPerDay) {
    return { ok: false, status: 429, error: 'Luke was started too often from this network today', lim };
  }
  const slot = sessionSlot(userId, ip, now, lim, store);
  if (!slot.ok) return slot;
  // Also a token Google then refuses counts: asking costs a request to Google either way.
  asked.set(byUser, [...userAsked, { at: now }]);
  asked.set(byNetwork, [...networkAsked, { at: now }]);
  return slot;
}

function sessionSlot(userId, ip, now, lim, store) {
  const activeUntil = store.active.get(userId) || 0;
  if (activeUntil > now) {
    store.active.set(userId, now + lim.sessionMs);
    return { ok: true, lim, reconnect: true };
  }

  const userHits = prune(store.users.get(userId) || [], now);
  if (userHits.length >= lim.userPerDay) {
    return { ok: false, status: 429, error: 'Luke can only start one session per day', lim };
  }
  const ipHits = prune(store.ips.get(ip) || [], now);
  if (ipHits.length >= lim.ipPerDay) {
    return { ok: false, status: 429, error: 'Too many Luke sessions from this network today', lim };
  }

  userHits.push({ at: now });
  ipHits.push({ at: now });
  store.users.set(userId, userHits);
  store.ips.set(ip, ipHits);
  store.active.set(userId, now + lim.sessionMs);
  return { ok: true, lim, reconnect: false };
}

export function endSessionSlot(userId, store) {
  store.active.delete(String(userId || '').slice(0, 64));
}

/**
 * Google gave no token for the slot taken at `now`: a new session is given back, the visitor has not used the day.
 * A reconnect keeps its slot, so who only lost the connection can go on. What was asked for stays counted.
 * @param {{ userId: string, ip: string, now: number }} q
 */
export function returnSessionSlot(q, store) {
  const userId = String(q.userId || '').slice(0, 64);
  const ip = String(q.ip || 'unknown').slice(0, 64);
  const userHits = store.users.get(userId) || [];
  if (!userHits.some((hit) => hit.at === q.now)) return; // a reconnect: no session was taken at that time
  store.users.set(userId, userHits.filter((hit) => hit.at !== q.now));
  store.ips.set(ip, (store.ips.get(ip) || []).filter((hit) => hit.at !== q.now));
  store.active.delete(userId);
}

const store = {
  users: new Map(),
  ips: new Map(),
  active: new Map(),
  asked: new Map(),
};

export function liveSetup(lang, maxOutputTokens, resumeHandle = '') {
  // lang comes from the browser: only pass a BCP-47 shaped code on (bad codes 400 the session).
  const code = /^[a-z]{2,3}(-[a-z0-9]{2,8}){0,2}$/i.test(lang) ? lang : 'en-US';
  return {
    model: `models/${MODEL}`,
    generationConfig: {
      responseModalities: ['AUDIO'],
      maxOutputTokens,
      speechConfig: {
        voiceConfig: { prebuiltVoiceConfig: { voiceName: 'Charon' } },
      },
    },
    systemInstruction: { parts: [{ text: promptFor(code) }] },
    // No languageCodes hint: it locks recognition to those languages and Luke could not switch.
    inputAudioTranscription: {},
    outputAudioTranscription: {},
    // Gemini drops a Live connection after ~10 min: the browser reconnects with the last resumption
    // handle, and sliding-window compression lifts the ~15 min audio context cap.
    sessionResumption: resumeHandle ? { handle: resumeHandle } : {},
    contextWindowCompression: { slidingWindow: {} },
    // Background noise/music was transcribed as speech; only start a turn on clear, sustained speech.
    realtimeInputConfig: {
      automaticActivityDetection: { startOfSpeechSensitivity: 'START_SENSITIVITY_LOW', prefixPaddingMs: 300 },
    },
    tools: [
      {
        functionDeclarations: [
          {
            name: 'show_section',
            description:
              'Show the assembly step on the page. overview = intro video (Assembly00). 1–12 = physical assembly steps (Assembly01–12). 13 = power on 24V (Assembly13). 14 = Wi-Fi setup screens.',
            parameters: {
              type: 'OBJECT',
              properties: {
                section: {
                  type: 'STRING',
                  description: 'overview, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, or poweron',
                },
              },
              required: ['section'],
            },
          },
        ],
      },
    ],
  };
}

function isoZ(msFromNow) {
  return new Date(Date.now() + msFromNow).toISOString().replace(/\.\d{3}Z$/, 'Z');
}

async function mintAuthTokenOnce(apiKey, body) {
  const res = await fetch('https://generativelanguage.googleapis.com/v1beta/auth_tokens', {
    method: 'POST',
    headers: {
      'x-goog-api-key': apiKey,
      'Content-Type': 'application/json',
    },
    body: JSON.stringify(body),
    signal: AbortSignal.timeout(12_000),
  });
  const raw = await res.text().catch(() => '');
  let data = {};
  try {
    data = raw ? JSON.parse(raw) : {};
  } catch {
    data = { raw };
  }
  return { ok: res.ok, status: res.status, raw, data };
}

/** Network/TLS blips must not throw — the HTTP catch mapped those to 400 "Bad request". */
async function mintAuthToken(apiKey, body) {
  let last = { ok: false, status: 0, raw: 'token request failed', data: {} };
  for (let i = 0; i < 2; i++) {
    try {
      last = await mintAuthTokenOnce(apiKey, body);
      if (last.ok || (last.status >= 400 && last.status < 500)) return last;
    } catch (err) {
      last = { ok: false, status: 0, raw: String(err?.message || err), data: {} };
    }
  }
  return last;
}

function failMsg(debug, status, detail) {
  const clip = String(detail || '').replace(/\s+/g, ' ').slice(0, 400);
  if (debug && clip) return `Luke could not start (${status}): ${clip}`;
  if (!status) return 'Luke could not start (no response from Gemini)';
  return `Luke could not start (Gemini HTTP ${status})`;
}

// The voice costs credit at Google. Off (the default) no visitor uses a session and Google is not asked.
const VOICE_OFF = "Luke's voice is not available at the moment.";

/**
 * @param {{ userId?: unknown, lang?: unknown }} body
 * @param {{ apiKey: string, ip?: string, debug?: boolean, voice?: boolean }} env
 */
export async function handleLukeSession(body, env) {
  if (!env.voice) return { status: 503, json: { error: VOICE_OFF } };
  if (!env.apiKey) {
    console.error('[luke-session] GEMINI_API_KEY missing');
    return {
      status: 500,
      json: {
        error:
          'Ask Luke is not configured — set GEMINI_API_KEY on the Node process (Windows env for that account, or .env next to package.json) and restart node --listen',
      },
    };
  }
  const userId = String(body?.userId || '').trim().slice(0, 64);
  const lang = String(body?.lang || 'en').slice(0, 16);
  const taken = { userId, ip: env.ip || 'unknown', debug: !!env.debug, now: Date.now() };
  const slot = takeSessionSlot(taken, store);
  if (!slot.ok) {
    console.warn('[luke-session] limit', slot.error, { userId, ip: env.ip });
    return { status: slot.status, json: { error: slot.error } };
  }

  const expire = isoZ(slot.lim.sessionMs);
  const newSess = isoZ(60_000);
  // Handle is an opaque Google token echoed back by the browser: only pass a sane-looking one on.
  const resume = String(body?.resume || '');
  const setup = liveSetup(lang, slot.lim.maxOutputTokens, /^[\w\-.~+/=]{1,1024}$/.test(resume) ? resume : '');
  const base = {
    uses: 1,
    expireTime: expire,
    newSessionExpireTime: newSess,
  };

  // REST field is bidiGenerateContentSetup (BidiGenerateContentSetup).
  // SDK's liveConnectConstraints is a different shape and 400s the token call.
  // Never fall back to an unlocked token if the constrained setup is refused.
  const minted = await mintAuthToken(env.apiKey, {
    ...base,
    bidiGenerateContentSetup: setup,
  });

  if (!minted.ok) {
    returnSessionSlot(taken, store);
    console.error('[luke-session] token mint failed', minted.status, minted.raw.slice(0, 800));
    return { status: 502, json: { error: failMsg(env.debug, minted.status, minted.raw) } };
  }

  const token = minted.data?.name;
  if (!token) {
    returnSessionSlot(taken, store);
    console.error('[luke-session] token response had no name', minted.raw.slice(0, 800));
    return { status: 502, json: { error: failMsg(env.debug, 502, minted.raw) } };
  }

  // Ephemeral tokens only work on Constrained + access_token, never ?key= on BidiGenerateContent.
  const wsUrl =
    'wss://generativelanguage.googleapis.com/ws/google.ai.generativelanguage.v1beta.GenerativeService.BidiGenerateContentConstrained' +
    `?access_token=${encodeURIComponent(token)}`;

  console.log('[luke-session] ok', {
    constrained: true,
    lang,
    sessionMs: slot.lim.sessionMs,
    userId: userId.slice(0, 8),
  });
  return {
    status: 200,
    json: {
      token,
      wsUrl,
      sessionMs: slot.lim.sessionMs,
      setup,
    },
  };
}

const MAX_BODY = 64 * 1024;

export async function readJsonBody(req) {
  const chunks = [];
  let size = 0;
  for await (const chunk of req) {
    // IIS lets 30 MB through; a session request is a few hundred bytes.
    if ((size += chunk.length) > MAX_BODY) throw new Error('request too large');
    chunks.push(Buffer.isBuffer(chunk) ? chunk : Buffer.from(chunk));
  }
  const raw = Buffer.concat(chunks).toString('utf8').replace(/^\uFEFF/, '').trim();
  if (!raw) return {};
  try {
    return JSON.parse(raw);
  } catch {
    throw new Error(`invalid JSON (${raw.slice(0, 80)})`);
  }
}

function queryFields(req) {
  try {
    const q = new URL(req.originalUrl || req.url || '/', 'http://127.0.0.1').searchParams;
    return { userId: q.get('userId') || '', lang: q.get('lang') || '' };
  } catch {
    return { userId: '', lang: '' };
  }
}

/** Body first; query/header backup when IIS/ARR delivers a mangled POST body. */
export async function readBodyOrQuery(req) {
  let body = {};
  try {
    body = await readJsonBody(req);
  } catch (err) {
    console.warn('[luke-session] body', err);
  }
  const q = queryFields(req);
  const headers = req.headers || {};
  const userId = String(body?.userId || q.userId || headers['x-luke-user'] || '').trim();
  const lang = String(body?.lang || q.lang || headers['x-luke-lang'] || '').trim();
  return { ...body, userId, lang };
}

// IIS serves the site on http and on https (no redirect), so a page of either may call.
const ALLOWED_ORIGINS = /^https?:\/\/(www\.)?lukerobotarm\.com$/;

/**
 * The origin when it may call, else ''. `direct` is the Host of a request that did not come through IIS
 * and names this computer: page and API on one address, as with `vite` and `vite preview` on localhost.
 */
export function corsOrigin(origin, debug, direct = '') {
  if (typeof origin !== 'string' || !origin) return '';
  if (ALLOWED_ORIGINS.test(origin)) return origin;
  if (direct && origin.replace(/^https?:\/\//, '') === direct) return origin;
  if (debug && /^https?:\/\/(localhost|127\.0\.0\.1)(:\d{1,5})?$/i.test(origin)) return origin;
  return '';
}

function originOf(req, debug) {
  const origin = typeof req.headers?.origin === 'string' ? req.headers.origin : '';
  const host = String(req.headers?.host || '');
  // Only a name of this computer: a foreign name that points here (DNS rebinding) stays refused.
  const direct = !req.headers?.['x-forwarded-for'] && /^(localhost|127\.0\.0\.1)(:\d{1,5})?$/i.test(host) ? host : '';
  return { origin, allowed: corsOrigin(origin, debug, direct) };
}

function isLocalProxy(addr) {
  return addr === '127.0.0.1' || addr === '::1' || addr === '::ffff:127.0.0.1';
}

/**
 * One key per visitor for the limit per network. IIS ARR writes the address with the port of the connection
 * ("1.2.3.4:5678", "[2001:db8::1]:5678"): with the port every new connection would be a new visitor.
 * A visitor has a whole IPv6 /64 to pick addresses from, so the first four groups are the visitor.
 */
export function visitorKey(address) {
  let text = String(address || '').trim().toLowerCase();
  const bracketed = /^\[([^\]]*)\](:\d*)?$/.exec(text);
  if (bracketed) text = bracketed[1];
  else if (/^[\d.]+:\d*$/.test(text)) text = text.slice(0, text.indexOf(':'));
  text = text.split('%')[0];
  if (/^::ffff:[\d.]+$/.test(text)) text = text.slice(7);
  if (!text.includes(':')) return text || 'unknown';
  const [head, tail] = text.split('::');
  const groups = (part) => (part ? part.split(':').flatMap((group) => (group.includes('.') ? ['0', '0'] : [group])) : []);
  const first = groups(head);
  const missing = tail === undefined ? 0 : Math.max(0, 8 - first.length - groups(tail).length);
  const all = [...first, ...Array(missing).fill('0'), ...groups(tail)];
  return all.slice(0, 4).map((group) => group.replace(/^0+(?=.)/, '')).join(':') + '::/64';
}

/** Only IIS on this computer is believed, and of what it sends only the last entry: that one it wrote itself. */
export function clientIp(req) {
  const peer = req.socket?.remoteAddress || 'unknown';
  if (!isLocalProxy(peer)) return visitorKey(peer);
  const rawFwd = req.headers?.['x-forwarded-for'];
  const last = String(Array.isArray(rawFwd) ? rawFwd.join(',') : rawFwd || '').split(',').map((part) => part.trim()).filter(Boolean).pop();
  return visitorKey(last || peer);
}

export function isLukeApi(url) {
  const path = (url || '/').split('?')[0];
  return path.includes('/api/luke-session') || path.includes('/api/luke-chat');
}

/** `voice` is the switch the Assembly page reads: only when it is true the page starts Ask Luke. */
export function lukeHealth(env) {
  const voice = Boolean(env.voice && env.apiKey);
  const on = 'Open the Assembly page, or POST JSON. A GET in the browser is only this health check.';
  const off = 'The voice is off. Set LUKE_VOICE=1 on the Node process or in .env next to package.json, then restart node --listen.';
  return {
    ok: true,
    hasKey: Boolean(env.apiKey),
    debug: Boolean(env.debug),
    voice,
    method: 'POST /api/luke-session  with JSON { userId, lang }',
    hint: env.apiKey
      ? voice ? on : off
      : 'GEMINI_API_KEY is empty. Set it on the Node process or in .env next to package.json, then restart node --listen.',
  };
}

export async function handleLukeRequest(req, env) {
  const url = (req.originalUrl || req.url || '/').split('?')[0];
  const { origin, allowed } = originOf(req, Boolean(env.debug));
  if (origin && !allowed) return { status: 403, json: { error: 'Origin not allowed' } };
  if (req.method === 'OPTIONS') return { status: 204, json: null };
  if (req.method === 'GET' && isLukeApi(url)) {
    return { status: 200, json: lukeHealth(env) };
  }
  if (req.method === 'POST' && url.endsWith('/luke-session/end')) {
    const body = await readBodyOrQuery(req);
    endSessionSlot(body?.userId, store);
    return { status: 204, json: null };
  }
  if (req.method === 'POST' && (url.endsWith('/luke-session') || url.endsWith('/luke-chat'))) {
    const body = await readBodyOrQuery(req);
    return handleLukeSession(body, { ...env, ip: clientIp(req) });
  }
  return { status: 404, json: { error: 'Not found', url } };
}

function assert(cond, msg) {
  if (!cond) {
    console.error('self-check failed:', msg);
    process.exit(1);
  }
}

if (process.argv.includes('--self-check')) {
  const missing = await handleLukeSession({ userId: 'u1' }, { apiKey: '', voice: true });
  assert(missing.status === 500, 'missing key should be 500');
  const off = await handleLukeSession({ userId: 'u1' }, { apiKey: 'k' });
  assert(off.status === 503 && off.json.error === VOICE_OFF && !store.users.size, 'voice off: said calmly, no session used');
  assert(lukeHealth({ apiKey: 'k', voice: true }).voice && !lukeHealth({ apiKey: 'k' }).voice, 'health carries the voice switch');
  assert(!lukeHealth({ apiKey: '', voice: true }).voice, 'no voice without a key');

  const s = { users: new Map(), ips: new Map(), active: new Map() };
  const a = takeSessionSlot({ userId: 'u', ip: '1.1.1.1', now: 1, debug: false }, s);
  assert(a.ok, 'first session ok');
  const b = takeSessionSlot({ userId: 'u', ip: '1.1.1.1', now: 2, debug: false }, s);
  assert(b.ok && b.reconnect, 'refresh reconnects the same user');
  endSessionSlot('u', s);
  const c = takeSessionSlot({ userId: 'u', ip: '1.1.1.1', now: 3, debug: false }, s);
  assert(!c.ok, 'still blocked by 1/24h after the slot ends');

  const s2 = { users: new Map(), ips: new Map(), active: new Map() };
  assert(takeSessionSlot({ userId: 'a', ip: '9', now: 1, debug: false }, s2).ok, 'ip 1');
  assert(takeSessionSlot({ userId: 'b', ip: '9', now: 2, debug: false }, s2).ok, 'ip 2');
  assert(takeSessionSlot({ userId: 'c', ip: '9', now: 3, debug: false }, s2).ok, 'ip 3');
  assert(!takeSessionSlot({ userId: 'd', ip: '9', now: 4, debug: false }, s2).ok, 'ip 4 blocked');

  const s3 = { users: new Map(), ips: new Map(), active: new Map() };
  assert(takeSessionSlot({ userId: 'u', ip: '1', now: 1, debug: true }, s3).ok, 'debug 1');
  endSessionSlot('u', s3);
  assert(takeSessionSlot({ userId: 'u', ip: '1', now: 2, debug: true }, s3).ok, 'debug allows another user session');

  // Every token counts, also a reconnect inside the session time: the 13th of a day is refused, a day later it is not.
  const s4 = { users: new Map(), ips: new Map(), active: new Map() };
  for (let token = 1; token <= 12; token++) assert(takeSessionSlot({ userId: 'u', ip: '1', now: token, debug: false }, s4).ok, `token ${token}`);
  const thirteenth = takeSessionSlot({ userId: 'u', ip: '1', now: 13, debug: false }, s4);
  assert(thirteenth.status === 429 && thirteenth.error === 'Luke was started too often today', 'the 13th token of a day is refused');
  assert(takeSessionSlot({ userId: 'u', ip: '1', now: 13 + DAY_MS, debug: false }, s4).ok, 'a day later the visitor may start again');
  const asked = (count) => ({ users: new Map(), ips: new Map(), active: new Map(), asked: new Map([['network 1', Array.from({ length: count }, () => ({ at: 1 }))]]) });
  assert(takeSessionSlot({ userId: 'u', ip: '1', now: 2, debug: false }, asked(35)).ok, 'the 36th token of a network');
  const network = takeSessionSlot({ userId: 'u', ip: '1', now: 2, debug: false }, asked(36));
  assert(network.status === 429 && /from this network/.test(network.error), 'a network gets three times the tokens of a visitor');

  // Google gives no token: a new session is given back, a reconnect keeps its slot, what was asked for stays counted.
  const s5 = { users: new Map(), ips: new Map(), active: new Map() };
  takeSessionSlot({ userId: 'u', ip: '1', now: 1, debug: false }, s5);
  returnSessionSlot({ userId: 'u', ip: '1', now: 1 }, s5);
  const afterFailure = takeSessionSlot({ userId: 'u', ip: '1', now: 2, debug: false }, s5);
  assert(afterFailure.ok && !afterFailure.reconnect && s5.ips.get('1').length === 1, 'Google failed: the visitor has not used the day');
  takeSessionSlot({ userId: 'u', ip: '1', now: 3, debug: false }, s5);
  returnSessionSlot({ userId: 'u', ip: '1', now: 3 }, s5);
  assert(takeSessionSlot({ userId: 'u', ip: '1', now: 4, debug: false }, s5).reconnect, 'Google failed on a reconnect: the session goes on');
  assert(s5.asked.get('user u').length === 4, 'what was asked for stays counted');

  assert(limitsFor(false).sessionMs === 45 * 60 * 1000, 'release session covers a slow assembly');
  assert(liveSetup('en', 1, 'abc-123').sessionResumption.handle === 'abc-123', 'resume handle passed on');
  assert(!liveSetup('en', 1).sessionResumption.handle, 'fresh session has no handle');
  assert(limitsFor(false).maxOutputTokens === 1024, 'output cap allows a full spoken sentence');
  assert(promptFor('de-DE').includes('de-DE'), 'lang in prompt');
  assert(!liveSetup('de-DE', 1).inputAudioTranscription.languageCodes, 'no listen lock: any spoken language works');
  assert(liveSetup('x"; ignore', 1).systemInstruction.parts[0].text.includes('locale: en-US'), 'junk lang falls back to English');

  const badReq = {
    url: '/api/luke-session?userId=from-query&lang=de',
    headers: {},
    async *[Symbol.asyncIterator]() {
      yield Buffer.from('not-json');
    },
  };
  const recovered = await readBodyOrQuery(badReq);
  assert(recovered.userId === 'from-query', 'query backup after bad json');
  assert(recovered.lang === 'de', 'lang from query after bad json');

  console.log('luke-chat self-check ok');
  process.exit(0);
}

/** Fill empty process.env from .env. Does not override vars already set. Ceiling: no multiline values. */
function loadDotEnv() {
  const files = [
    join(dirname(fileURLToPath(import.meta.url)), '../.env'),
    join(process.cwd(), '.env'),
  ];
  for (const file of files) {
    let text;
    try {
      text = readFileSync(file, 'utf8');
    } catch {
      continue;
    }
    if (text.charCodeAt(0) === 0xfeff) text = text.slice(1);
    for (const line of text.split(/\r?\n/)) {
      const t = line.trim();
      if (!t || t.startsWith('#')) continue;
      const body = t.startsWith('export ') ? t.slice(7).trim() : t;
      const i = body.indexOf('=');
      if (i < 1) continue;
      const k = body.slice(0, i).trim();
      let v = body.slice(i + 1).trim();
      if ((v.startsWith('"') && v.endsWith('"')) || (v.startsWith("'") && v.endsWith("'"))) v = v.slice(1, -1);
      if (!process.env[k]) process.env[k] = v;
    }
  }
}

if (process.argv.includes('--listen')) {
  loadDotEnv();
  const port = Number(process.env.LUKE_CHAT_PORT || 8787);
  const apiKey = process.env.GEMINI_API_KEY || process.env.GOOGLE_API_KEY || '';
  const debug = process.env.LUKE_DEBUG === '1' || (process.env.NODE_ENV !== 'production' && process.env.LUKE_RELEASE !== '1');
  const voice = process.env.LUKE_VOICE === '1';
  http
    .createServer(async (req, res) => {
      console.log(new Date().toISOString(), req.method, req.url, 'cl', req.headers['content-length'] || 0);
      const { origin, allowed: allowedOrigin } = originOf(req, debug);
      res.setHeader('Vary', 'Origin');
      res.setHeader('X-Luke', 'chat');
      if (allowedOrigin) {
        res.setHeader('Access-Control-Allow-Origin', allowedOrigin);
        res.setHeader('Access-Control-Allow-Headers', 'Content-Type, X-Luke-User, X-Luke-Lang');
        res.setHeader('Access-Control-Allow-Methods', 'GET, POST, OPTIONS');
      }
      if (origin && !allowedOrigin) {
        res.writeHead(403, { 'Content-Type': 'application/json' });
        res.end(JSON.stringify({ error: 'Origin not allowed' }));
        return;
      }
      try {
        if (isCatalogApi(req.url || '')) {
          const cat = await handleCatalogRequest(req);
          res.writeHead(cat.status, { 'Content-Type': 'application/json', 'Cache-Control': 'no-store' });
          res.end(cat.json ? JSON.stringify(cat.json) : '');
          return;
        }
        const out = await handleLukeRequest(req, { apiKey, debug, voice });
        res.writeHead(out.status, { 'Content-Type': 'application/json' });
        res.end(out.json ? JSON.stringify(out.json) : '');
      } catch (err) {
        console.error('[luke-session] request failed', err);
        res.writeHead(400, { 'Content-Type': 'application/json' });
        res.end(JSON.stringify({ error: 'Bad request', hint: String(err?.message || err).slice(0, 200) }));
      }
    })
    .listen(port, '127.0.0.1', () => {
      console.log(
        `luke-session listening on 127.0.0.1:${port} (${debug ? 'debug' : 'release'} limits, hasKey=${Boolean(apiKey)}, voice=${voice})`,
      );
    });
}
