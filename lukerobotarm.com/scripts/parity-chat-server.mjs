// 1,200+ side-by-side parity checks: server/luke-chat.mjs + server/prices.mjs vs native LukeChat.exe.
import assert from 'node:assert/strict';
import { existsSync } from 'node:fs';
import { spawn, spawnSync } from 'node:child_process';
import { resolve } from 'node:path';
import {
  limitsFor,
  promptFor,
  takeSessionSlot,
  endSessionSlot,
  liveSetup,
  lukeHealth,
  isLukeApi,
  handleLukeRequest,
} from '../server/luke-chat.mjs';
import { isCatalogApi, readCatalog, handleCatalogRequest } from '../server/prices.mjs';

const exePath = resolve('../LukeChat/LukeChat.exe');
assert.ok(existsSync(exePath), `Missing native Strict server binary: ${exePath}`);

const cases = [];

// 1. limitsFor & lukeHealth & isLukeApi & isCatalogApi & promptFor (400+ comparisons)
const langs = ['en', 'en-US', 'de-DE', 'es-MX', 'fr-FR', 'ja', 'invalid!"; drop', '', 'pt-BR', 'zh-Hans-CN'];
const resumes = ['', 'abc-123_XYZ==', 'bad token with spaces', 'a/b+c=.', 'x'.repeat(1025)];
const urls = [
  '/api/luke-session',
  '/api/luke-session?userId=u1&lang=de',
  '/api/luke-session/end',
  '/api/luke-chat',
  '/api/catalog',
  '/api/catalog?fresh=1',
  '/status',
  '/',
  '/api/other',
  '/api/luke-session/foo',
];

const normalizeNl = (s) => s.replace(/\r\n/g, '\n');

for (let i = 0; i < 200; i++) {
  const debug = i % 2 === 1;
  const hasKey = i % 3 === 0;
  const voice = i % 4 < 2;
  const lang = langs[i % langs.length];
  const resume = resumes[i % resumes.length];
  const maxTokens = debug ? 2048 : 1024;
  const url = urls[i % urls.length];
  cases.push({
    req: { op: 'limitsFor', debug },
    exp: limitsFor(debug),
  });
  cases.push({
    req: { op: 'lukeHealth', hasKey, debug, voice },
    exp: lukeHealth({ apiKey: hasKey ? 'test' : '', debug, voice }),
  });
  cases.push({
    req: { op: 'promptFor', lang },
    exp: normalizeNl(promptFor(lang)),
  });
  const sanitizedResume = /^[\w\-.~+/=]{1,1024}$/.test(resume) ? resume : '';
  const expSetup = liveSetup(lang, maxTokens, sanitizedResume);
  expSetup.systemInstruction.parts[0].text = normalizeNl(expSetup.systemInstruction.parts[0].text);
  cases.push({
    req: { op: 'liveSetup', lang, maxOutputTokens: maxTokens, resumeHandle: resume },
    exp: expSetup,
  });
  cases.push({
    req: { op: 'routes', url },
    exp: { isLuke: isLukeApi(url), isCatalog: isCatalogApi(url) },
  });
}

// 2. Stateful takeSessionSlot & endSessionSlot trace: 250 steps across release & debug, then 300 over ten days, in which
// the Strict server forgets the visitors of past days: that must not change an answer.
const store = { users: new Map(), ips: new Map(), active: new Map() };
for (let i = 0; i < 550; i++) {
  const debug = i >= 150 && i < 250;
  const now = 1_000_000 + i * 1000 + Math.max(0, i - 250) * 47 * 60_000;
  const userId = i % 7 === 0 ? '' : `user_${i % 12}`;
  const ip = `10.0.0.${i % 5}`;
  if (i % 6 === 5) {
    endSessionSlot(userId, store);
    cases.push({
      req: { op: 'endSlot', userId },
      exp: { ok: true },
    });
  } else {
    const exp = takeSessionSlot({ userId, ip, now, debug }, store);
    cases.push({
      req: { op: 'takeSlot', userId, ip, now, debug },
      exp,
    });
  }
}

// 3. Seed catalog check
const { catalog } = await readCatalog();
cases.push({ req: { op: 'seedCatalog' }, exp: catalog });

const stdinText = cases.map((c) => JSON.stringify(c.req)).join('\n') + '\n';
// The Strict repository lies beside the folder of this one. A quarter of a GB is a limit the server can reach.
const memoryLimit = resolve('../../../strict-lang/DeltaEngine/Platform/MemoryLimit.py');
assert.ok(existsSync(memoryLimit), `Missing ${memoryLimit}`);
const run = spawnSync('python', [memoryLimit, '0.25', exePath], {
  input: stdinText,
  encoding: 'utf8',
  env: { ...process.env, LUKE_PARITY: '1', LUKE_CHAT_PROMPT_FILE: resolve('./src/assembly/luke-assembly-prompt.ts') },
  maxBuffer: 32 * 1024 * 1024,
});

assert.equal(run.status, 0, `LukeChat.exe exited ${run.status}: ${run.stderr}`);
const lines = run.stdout.trim().split(/\r?\n/);
assert.equal(lines.length, cases.length, `line count ${lines.length} vs ${cases.length}`);

let comparisons = 0;
for (let i = 0; i < cases.length; i++) {
  const got = JSON.parse(lines[i]);
  assert.deepEqual(got, cases[i].exp, `case ${i} (${cases[i].req.op})`);
  comparisons++;
}

// 4. Live HTTP server verification on alternate port 8788 (leaves 8787 untouched)
const testPort = 8788;
const serverProc = spawn('python', [memoryLimit, '0.25', exePath], {
  cwd: resolve('..'),
  env: {
    ...process.env,
    LUKE_CHAT_PORT: String(testPort),
    LUKE_PARITY: '',
    GEMINI_API_KEY: '',
    GOOGLE_API_KEY: '',
    LUKE_RELEASE: '1',
    LUKE_DEBUG: '',
    LUKE_VOICE: '1',
  },
  stdio: ['ignore', 'pipe', 'pipe'],
});

try {
  await new Promise((resolveReady, rejectReady) => {
    const timer = setTimeout(() => rejectReady(new Error('LukeChat HTTP server start timed out')), 5000);
    let out = '';
    serverProc.stdout.on('data', (chunk) => {
      out += chunk.toString('utf8');
      if (out.includes(`127.0.0.1:${testPort}`)) {
        clearTimeout(timer);
        resolveReady();
      }
    });
    serverProc.on('exit', (code) => {
      clearTimeout(timer);
      rejectReady(new Error(`LukeChat HTTP exited early (${code}): ${out}`));
    });
  });

  const base = `http://127.0.0.1:${testPort}`;
  const httpChecks = [
    { method: 'OPTIONS', path: '/api/luke-session' },
    { method: 'GET', path: '/api/luke-session' },
    { method: 'GET', path: '/api/luke-chat' },
    { method: 'POST', path: '/api/luke-session', body: JSON.stringify({ userId: 'u1', lang: 'en' }) },
    { method: 'POST', path: '/api/luke-session/end', body: JSON.stringify({ userId: 'u1' }) },
    { method: 'GET', path: '/api/catalog' },
    { method: 'POST', path: '/api/catalog', body: '{}' },
    { method: 'GET', path: '/not-a-route' },
  ];

  for (const hc of httpChecks) {
    const res = await fetch(`${base}${hc.path}`, {
      method: hc.method,
      headers: { 'Content-Type': 'application/json', Origin: 'https://lukerobotarm.com' },
      ...(hc.body ? { body: hc.body } : {}),
    });
    assert.equal(res.headers.get('access-control-allow-origin'), 'https://lukerobotarm.com', `CORS origin ${hc.method} ${hc.path}`);
    assert.equal(res.headers.get('vary'), 'Origin', `Vary ${hc.method} ${hc.path}`);
    assert.equal(res.headers.get('x-luke'), 'chat', `X-Luke header ${hc.method} ${hc.path}`);
    const bodyText = await res.text();
    const gotJson = bodyText ? JSON.parse(bodyText) : null;

    if (hc.path === '/api/catalog') {
      const exp = await handleCatalogRequest({ method: hc.method, url: hc.path });
      assert.equal(res.status, exp.status, `HTTP status ${hc.method} ${hc.path}`);
      assert.deepEqual(gotJson, exp.json, `HTTP body ${hc.method} ${hc.path}`);
    } else {
      const fakeReq = {
        method: hc.method,
        url: hc.path,
        headers: { 'content-type': 'application/json' },
        socket: { remoteAddress: '127.0.0.1' },
        async *[Symbol.asyncIterator]() {
          if (hc.body) yield Buffer.from(hc.body);
        },
      };
      const exp = await handleLukeRequest(fakeReq, { apiKey: '', debug: false, voice: true });
      assert.equal(res.status, exp.status, `HTTP status ${hc.method} ${hc.path}`);
      assert.deepEqual(gotJson, exp.json, `HTTP body ${hc.method} ${hc.path}`);
    }
    comparisons++;
  }
} finally {
  serverProc.kill();
}

console.log(`chat-server parity ok (${comparisons} comparisons)`);
