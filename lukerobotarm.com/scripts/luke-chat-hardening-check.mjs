// Hardening checks for Item 2: server/luke-chat.mjs & server/iis-luke-proxy.ps1 (port 8787 untouched).
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { spawn } from 'node:child_process';
import { resolve } from 'node:path';
import { clientIp, handleLukeSession, handleLukeRequest } from '../server/luke-chat.mjs';

// 1. Spoofed X-Forwarded-For cannot bypass IP limit; trust only local IIS and take the entry IIS wrote.
assert.equal(
  clientIp({ headers: { 'x-forwarded-for': '1.2.3.4' }, socket: { remoteAddress: '203.0.113.5' } }),
  '203.0.113.5',
  'ignore X-Forwarded-For from non-loopback peer',
);
assert.equal(
  clientIp({ headers: { 'x-forwarded-for': '9.9.9.9, 198.51.100.7' }, socket: { remoteAddress: '127.0.0.1' } }),
  '198.51.100.7',
  'take last entry appended by local IIS',
);
assert.equal(
  clientIp({ headers: { 'x-forwarded-for': '198.51.100.8' }, socket: { remoteAddress: '::1' } }),
  '198.51.100.8',
  'trust ::1 local IIS',
);
assert.equal(
  clientIp({ headers: { 'x-forwarded-for': '8.8.8.8, 198.51.100.9' }, socket: { remoteAddress: '::ffff:127.0.0.1' } }),
  '198.51.100.9',
  'trust ::ffff:127.0.0.1 local IIS',
);

// 2. Never fall back to an unlocked token when locked setup is refused.
const realFetch = globalThis.fetch;
const seenBodies = [];
globalThis.fetch = async (_url, opts) => {
  seenBodies.push(JSON.parse(opts.body));
  return new Response(JSON.stringify({ error: { message: 'bad setup' } }), { status: 400 });
};
try {
  const res = await handleLukeSession({ userId: 'lock-test-user', lang: 'en' }, { apiKey: 'test-key', ip: '203.0.113.50', debug: false });
  assert.equal(res.status, 502, 'refused locked setup must return 502, not unlocked token');
  assert.equal(seenBodies.length, 1, 'must not retry without bidiGenerateContentSetup');
  assert.ok(seenBodies[0].bidiGenerateContentSetup, 'only locked setup request is sent');
} finally {
  globalThis.fetch = realFetch;
}

// 3. CORS: only lukerobotarm.com (and loopback in debug) may call; never wildcard '*'.
const testPort = 8789;
const proc = spawn(process.execPath, [resolve(import.meta.dirname, '../server/luke-chat.mjs'), '--listen'], {
  env: { ...process.env, LUKE_CHAT_PORT: String(testPort), LUKE_RELEASE: '1', LUKE_DEBUG: '', GEMINI_API_KEY: '' },
  stdio: ['ignore', 'pipe', 'pipe'],
});
try {
  await new Promise((ok, fail) => {
    let out = '';
    const t = setTimeout(() => fail(new Error(`luke-chat.mjs timed out: ${out}`)), 5000);
    proc.stdout.on('data', (d) => {
      out += d.toString('utf8');
      if (out.includes(`127.0.0.1:${testPort}`)) {
        clearTimeout(t);
        ok();
      }
    });
    proc.on('exit', (code) => {
      clearTimeout(t);
      fail(new Error(`exited ${code}: ${out}`));
    });
  });

  const base = `http://127.0.0.1:${testPort}/api/luke-session`;
  const evilPreflight = await fetch(base, { method: 'OPTIONS', headers: { Origin: 'https://evil.example' } });
  assert.equal(evilPreflight.headers.get('access-control-allow-origin'), null, 'evil origin must not get ACAO');
  assert.equal(evilPreflight.status, 403, 'disallowed Origin preflight refused');

  const evilPost = await fetch(base, {
    method: 'POST',
    headers: { Origin: 'https://evil.example', 'Content-Type': 'application/json' },
    body: JSON.stringify({ userId: 'u1' }),
  });
  assert.equal(evilPost.headers.get('access-control-allow-origin'), null, 'evil POST must not get ACAO');
  assert.equal(evilPost.status, 403, 'disallowed Origin POST refused');

  const goodSite = await fetch(base, { method: 'OPTIONS', headers: { Origin: 'https://lukerobotarm.com' } });
  assert.equal(goodSite.headers.get('access-control-allow-origin'), 'https://lukerobotarm.com', 'site origin allowed');
  assert.equal(goodSite.status, 204);

  const wwwSite = await fetch(base, { method: 'GET', headers: { Origin: 'https://www.lukerobotarm.com' } });
  assert.equal(wwwSite.headers.get('access-control-allow-origin'), 'https://www.lukerobotarm.com', 'www origin allowed');
  assert.equal(wwwSite.status, 200);
} finally {
  proc.kill();
}

// 4. iis-luke-proxy.ps1 must not enable Detailed errors for remote visitors.
const ps1 = readFileSync(resolve(import.meta.dirname, '../server/iis-luke-proxy.ps1'), 'utf8');
assert.ok(!/errorMode['"],\s*['"]Detailed['"]/.test(ps1), 'iis-luke-proxy.ps1 must not set errorMode=Detailed');
assert.ok(/errorMode['"],\s*['"](DetailedLocalOnly|Custom)['"]/.test(ps1), 'iis-luke-proxy.ps1 must restrict detailed errors');

console.log('luke-chat hardening check ok');
