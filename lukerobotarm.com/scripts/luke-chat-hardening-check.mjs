// `npm run hardening-check`: server/luke-chat.mjs on port 8789 and server/iis-luke-proxy.ps1 as text. Port 8787 is never asked.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { spawn } from 'node:child_process';
import { resolve } from 'node:path';
import { clientIp, handleLukeSession, handleLukeRequest, readJsonBody, visitorKey } from '../server/luke-chat.mjs';
import { handleCatalogRequest } from '../server/prices.mjs';
import { startMongo } from './mongo-stand-in.mjs';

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

// IIS ARR writes the port of the connection behind the address. With it every new connection was a new visitor.
const viaIis = (forwarded) => clientIp({ headers: { 'x-forwarded-for': forwarded }, socket: { remoteAddress: '127.0.0.1' } });
assert.equal(viaIis('198.51.100.7:50001'), viaIis('198.51.100.7:50002'), 'another port is the same visitor');
assert.equal(viaIis('198.51.100.7:50001'), '198.51.100.7');
assert.equal(viaIis('[2001:db8:1:2::9]:50001'), viaIis('[2001:db8:1:2:aaaa:bbbb:cccc:dddd]:50002'), 'another address of one IPv6 /64 is the same visitor');
assert.equal(viaIis('2001:DB8:1:2::9'), '2001:db8:1:2::/64');
assert.notEqual(viaIis('[2001:db8:1:2::9]:1'), viaIis('[2001:db8:1:3::9]:1'), 'another /64 is another visitor');
assert.equal(viaIis('::ffff:198.51.100.7'), '198.51.100.7', 'IPv4 inside IPv6 is that IPv4 visitor');
assert.equal(viaIis('1.1.1.1, 2.2.2.2:7, 198.51.100.7:9'), '198.51.100.7', 'what the caller wrote in front does not count');
assert.equal(clientIp({ headers: { 'x-forwarded-for': ['1.1.1.1', '198.51.100.7:9'] }, socket: { remoteAddress: '127.0.0.1' } }), '198.51.100.7', 'several header lines: the last entry');
assert.equal(clientIp({ headers: {}, socket: { remoteAddress: '127.0.0.1' } }), '127.0.0.1', 'a call on this computer without the header');
assert.deepEqual(['', 'unknown', '1.2.3.4:', '[::1]'].map(visitorKey), ['unknown', 'unknown', '1.2.3.4', '0:0:0:0::/64']);

const realFetch = globalThis.fetch;
// The limit per network holds over ports, addresses of one /64 and made-up user ids: the fourth session is refused.
globalThis.fetch = async () => new Response(JSON.stringify({ name: 'auth_tokens/test' }), { status: 200 });
try {
  const ask = (userId, forwarded) => handleLukeRequest({
    method: 'POST', url: '/api/luke-session', headers: { 'x-forwarded-for': forwarded }, socket: { remoteAddress: '127.0.0.1' },
    async *[Symbol.asyncIterator]() { yield Buffer.from(JSON.stringify({ userId })); },
  }, { apiKey: 'test-key', debug: false, voice: true });
  const v4 = [];
  for (let visit = 0; visit < 5; visit++) v4.push((await ask(`port-user-${visit}`, `6.6.6.6, 203.0.113.77:${40000 + visit}`)).status);
  assert.deepEqual(v4, [200, 200, 200, 429, 429], 'IPv4 with a new port and a new user id each time');
  const v6 = [];
  for (let visit = 0; visit < 5; visit++) v6.push((await ask(`v6-user-${visit}`, `[2001:db8:77:1::${visit + 1}]:${40000 + visit}`)).status);
  assert.deepEqual(v6, [200, 200, 200, 429, 429], 'IPv6 with a new address of the same /64 each time');
} finally {
  globalThis.fetch = realFetch;
}

// A body above 64 KB is not read to its end.
let read = 0;
await assert.rejects(readJsonBody({ async *[Symbol.asyncIterator]() { for (; read < 1000; read++) yield Buffer.alloc(16 * 1024, 0x20); } }), /too large/);
assert.ok(read <= 5, `read ${read} parts of 16 KB`);

// 2. Never fall back to an unlocked token when locked setup is refused.
const seenBodies = [];
globalThis.fetch = async (_url, opts) => {
  seenBodies.push(JSON.parse(opts.body));
  return new Response(JSON.stringify({ error: { message: 'bad setup' } }), { status: 400 });
};
try {
  const res = await handleLukeSession({ userId: 'lock-test-user', lang: 'en' }, { apiKey: 'test-key', ip: '203.0.113.50', debug: false, voice: true });
  assert.equal(res.status, 502, 'refused locked setup must return 502, not unlocked token');
  assert.equal(seenBodies.length, 1, 'must not retry without bidiGenerateContentSetup');
  assert.ok(seenBodies[0].bidiGenerateContentSetup, 'only locked setup request is sent');
} finally {
  globalThis.fetch = realFetch;
}

// 3. CORS: only lukerobotarm.com, the same address without IIS, and loopback in debug may call; never '*'.
const testPort = 8789;
const proc = spawn(process.execPath, [resolve(import.meta.dirname, '../server/luke-chat.mjs'), '--listen'], {
  env: { ...process.env, LUKE_CHAT_PORT: String(testPort), LUKE_RELEASE: '1', LUKE_DEBUG: '', LUKE_VOICE: '1', GEMINI_API_KEY: '', GOOGLE_API_KEY: '' },
  stdio: ['ignore', 'pipe', 'pipe'],
});
try {
  await new Promise((ok, fail) => {
    let out = '';
    // Starting a program takes seconds on a busy computer, that is not what is checked here.
    const t = setTimeout(() => fail(new Error(`luke-chat.mjs timed out: ${out}`)), 30_000);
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

  // IIS serves the site on http too, without a redirect: a page loaded that way must still reach Luke.
  const post = (headers) => fetch(base, { method: 'POST', headers: { 'Content-Type': 'application/json', ...headers }, body: '{"userId":"origin-check"}' });
  for (const origin of ['http://lukerobotarm.com', 'https://lukerobotarm.com', 'http://www.lukerobotarm.com']) {
    const answer = await post({ Origin: origin, 'X-Forwarded-For': '203.0.113.9:1234' });
    assert.equal(answer.status, 500, `${origin}: with no key the answer is "not configured", not a refusal`);
    assert.equal(answer.headers.get('access-control-allow-origin'), origin);
  }
  for (const origin of ['https://lukerobotarm.com.evil.example', 'https://evil-lukerobotarm.com', 'https://lukerobotarm.com:8443', 'null', 'https://LUKEROBOTARM.com.']) {
    assert.equal((await post({ Origin: origin, 'X-Forwarded-For': '203.0.113.9:1234' })).status, 403, `${origin} must be refused`);
  }
  // Page and API on one address without IIS in between (the preview on localhost) is our own page. Through IIS it never is.
  assert.equal((await post({ Origin: `http://127.0.0.1:${testPort}` })).status, 500, 'a direct call from the same address');
  assert.equal((await post({ Origin: `http://127.0.0.1:${testPort}`, 'X-Forwarded-For': '203.0.113.9:1234' })).status, 403, 'the same origin through IIS');
  assert.equal((await post({ Origin: 'http://127.0.0.1:9' })).status, 403, 'a direct call from another address');
  // A foreign name that points at this computer is not this computer.
  const foreign = { method: 'POST', url: '/api/luke-session', headers: { origin: 'http://evil.example:8789', host: 'evil.example:8789' }, socket: { remoteAddress: '127.0.0.1' } };
  assert.equal((await handleLukeRequest(foreign, { apiKey: '', debug: false })).status, 403, 'a foreign name for this computer');
} finally {
  proc.kill();
}

// 4. iis-luke-proxy.ps1 must not enable Detailed errors for remote visitors.
const ps1 = readFileSync(resolve(import.meta.dirname, '../server/iis-luke-proxy.ps1'), 'utf8');
assert.ok(!/errorMode['"],\s*['"]Detailed['"]/.test(ps1), 'iis-luke-proxy.ps1 must not set errorMode=Detailed');
assert.ok(/errorMode['"],\s*['"](DetailedLocalOnly|Custom)['"]/.test(ps1), 'iis-luke-proxy.ps1 must restrict detailed errors');

// 5. The database hangs, comes back, hangs again and is gone: who asks for prices waits once for 2 seconds at most, and
// after that nobody waits for half a minute (this clock goes ahead instead). The last prices stay, the seed is 249.
const mongo = await startMongo();
process.env.LUKE_MONGO_URL = mongo.url;
const clock = performance.now.bind(performance);
let ahead = 0;
performance.now = () => clock() + ahead;
const consoleError = console.error;
const said = [];
console.error = (...words) => { said.push(words.join(' ')); };
async function prices(expected, least, most, name) {
  const begun = clock();
  const { json } = await handleCatalogRequest({ method: 'GET' });
  const ms = clock() - begun;
  assert.equal(`${json.source} ${json.catalog.prices.models.mini}`, expected, name);
  assert.ok(ms >= least && ms < most, `${name}: the answer came after ${ms.toFixed(0)} ms`);
}
const many = (count, ...expected) => Promise.all(Array.from({ length: count }, () => prices(...expected)));
try {
  mongo.hangs = true;
  await many(60, 'seed 249', 1900, 3000, 'hangs from the start');
  await many(60, 'seed 249', 0, 200, 'the next ones do not wait');
  assert.deepEqual(said, ['[catalog] no answer within 2000 ms'], 'one look for all 120');
  mongo.hangs = false;
  await prices('seed 249', 0, 200, 'it is back, the next look is not due yet');
  ahead += 30_000;
  await many(60, 'mongo 299', 0, 1500, 'the next look finds the prices');
  assert.equal(mongo.finds, 1, 'one look for all 60');
  mongo.hangs = true;
  mongo.mini = 301;
  ahead += 30_000;
  await many(60, 'mongo 299', 1900, 3000, 'hangs later: the last prices');
  await many(60, 'mongo 299', 0, 200, 'and then at once');
  await new Promise((done) => setTimeout(done, 200));
  assert.equal(mongo.connections(), 0, 'no connection to a hanging database is left');
  mongo.hangs = false;
  ahead += 30_000;
  await prices('mongo 301', 0, 1500, 'a new price after half a minute');
  mongo.stop();
  ahead += 30_000;
  await many(60, 'mongo 301', 0, 2500, 'the database is gone: the last prices');
  await many(60, 'mongo 301', 0, 200, 'and nobody waits for it again');
} finally {
  performance.now = clock;
  console.error = consoleError;
}

console.log('luke-chat hardening check ok');
