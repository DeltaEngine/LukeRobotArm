// The Strict chat server (../LukeChat) under attack and beside server/luke-chat.mjs: `npm run chat-server-check`.
// It runs on port 8788 with a memory limit, the token service of Google is one in this script. Port 8787 is never used.
// The database is a stand-in too: it answers, answers slowly or hangs while 60 others ask, on 8788, 8789 and 8791 at once.
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { existsSync } from 'node:fs';
import http from 'node:http';
import net from 'node:net';
import { resolve } from 'node:path';
import { handleLukeRequest } from '../server/luke-chat.mjs';
import { startMongo } from './mongo-stand-in.mjs';

const PORT = 8788;
const KEY = 'CHECK-KEY-0123456789-0123456789-01234';
// The Strict repository lies beside the folder of this one.
const MEMORY_LIMIT = resolve(import.meta.dirname, '../../../../strict-lang/DeltaEngine/Platform/MemoryLimit.py');
const exe = resolve(import.meta.dirname, '../../LukeChat/LukeChat.exe');
assert.ok(existsSync(exe), `Missing ${exe}, build it with: strict build LukeChat/LukeChat.strict`);
assert.ok(existsSync(MEMORY_LIMIT), `Missing ${MEMORY_LIMIT}`);
const wait = (ms) => new Promise((done) => setTimeout(done, ms));

// The token service: answers what `plan` says call by call, else a new token. Keeps what it was asked.
const plan = [];
const asked = [];
let tokens = 0;
let tokenDelayMs = 0;
const google = http.createServer((request, response) => {
  let body = '';
  request.on('data', (chunk) => { body += chunk; });
  request.on('end', () => {
    asked.push({ key: request.headers['x-goog-api-key'], type: request.headers['content-type'], body: JSON.parse(body) });
    const [status, text] = plan.shift() ?? [200, JSON.stringify({ name: `auth_tokens/token-${++tokens}`, more: 'ä"\\' })];
    const send = () => {
      response.writeHead(status, { 'Content-Type': 'application/json' });
      response.end(text);
    };
    if (tokenDelayMs > 0) setTimeout(send, tokenDelayMs);
    else send();
  });
});
await new Promise((done) => google.listen(0, '127.0.0.1', done));
const tokenUrl = `http://127.0.0.1:${google.address().port}/v1beta/auth_tokens`;
const realFetch = globalThis.fetch;
globalThis.fetch = (url, options) => realFetch(String(url).includes('/auth_tokens') ? tokenUrl : url, options);

let log = '';
let exitCode = null;
// A quarter of a GB for the server and all it starts: Windows ends it at the limit, and then this check fails.
// Leave LUKE_CHAT_PORT unset on purpose to verify the default port is 8788 (never 8787 while 8787 is live).
const server = spawn('python', [MEMORY_LIMIT, '0.25', exe], {
  cwd: resolve(import.meta.dirname, '../..'),
  env: { ...process.env, LUKE_CHAT_PORT: '', LUKE_CHAT_TOKEN_URL: tokenUrl, GEMINI_API_KEY: KEY, GOOGLE_API_KEY: '', LUKE_PARITY: '', LUKE_RELEASE: '1', LUKE_DEBUG: '', LUKE_VOICE: '1' },
  stdio: ['ignore', 'pipe', 'pipe'],
});
server.stdout.on('data', (chunk) => { log += chunk; });
server.stderr.on('data', (chunk) => { log += chunk; });
server.on('exit', (code) => { exitCode = code; });
// Starting a program takes seconds on a busy computer.
for (let tries = 0; tries < 300 && !log.includes(`127.0.0.1:${PORT}`); tries++) await wait(100);
assert.ok(log.includes(`127.0.0.1:${PORT}`), `The server did not start: ${log}`);

/** Raw bytes to the server. Resolves when it closes the connection or after `limit` ms. */
function raw(data, { limit = 8000, pieces, apart = 0, port = PORT } = {}) {
  return new Promise((done) => {
    const started = performance.now();
    const socket = net.connect(port, '127.0.0.1');
    let text = '';
    const end = (how) => { clearTimeout(timer); socket.destroy(); done({ text, how, ms: performance.now() - started, status: Number(text.match(/^HTTP\/1\.1 (\d+)/)?.[1] ?? 0) }); };
    const timer = setTimeout(() => end('no answer'), limit);
    socket.on('connect', async () => {
      for (const piece of pieces ?? [data]) { if (piece) socket.write(piece); await wait(apart); }
    });
    socket.on('data', (chunk) => { text += chunk.toString('utf8'); });
    socket.on('close', () => end('closed'));
    socket.on('error', () => {});
  });
}
async function call(method, url, body, headers = {}, limit = 8000, port = PORT) {
  const text = body === undefined ? '' : typeof body === 'string' ? body : JSON.stringify(body);
  const lines = [`${method} ${url} HTTP/1.1`, 'Host: check', ...Object.entries(headers).map(([name, value]) => `${name}: ${value}`)];
  if (text) lines.push('Content-Type: application/json', `Content-Length: ${Buffer.byteLength(text)}`);
  const answer = await raw(`${lines.join('\r\n')}\r\n\r\n${text}`, { limit, port });
  const json = answer.text.split('\r\n\r\n').slice(1).join('\r\n\r\n');
  return { ...answer, json: json ? JSON.parse(json) : null };
}
/** The same request to luke-chat.mjs, in this process. */
async function callOld(method, url, body, headers = {}, voice = true) {
  const text = body === undefined ? '' : typeof body === 'string' ? body : JSON.stringify(body);
  const lower = Object.fromEntries(Object.entries(headers).map(([name, value]) => [name.toLowerCase(), value]));
  const request = { method, url, headers: { 'content-type': 'application/json', ...lower }, socket: { remoteAddress: '127.0.0.1' }, async *[Symbol.asyncIterator]() { if (text) yield Buffer.from(text); } };
  const { status, json } = await handleLukeRequest(request, { apiKey: KEY, debug: false, voice });
  return { status, json: json ?? null };
}
const from = (address) => ({ 'X-Forwarded-For': address });

// 1. The same answers and the same limits per visitor as luke-chat.mjs, and the same requests to the token service.
const server500 = [500, '{"error":{"message":"backend"}}'];
const steps = [
  { name: 'first session', request: ['POST', '/api/luke-session', { userId: 'anna-0001', lang: 'de-DE' }, from('203.0.113.1')] },
  { name: 'the same visitor again while it runs', request: ['POST', '/api/luke-session', { userId: 'anna-0001' }, from('203.0.113.1')] },
  { name: 'end', request: ['POST', '/api/luke-session/end', { userId: 'anna-0001' }, from('203.0.113.1')] },
  { name: 'a second one on the same day', request: ['POST', '/api/luke-session', { userId: 'anna-0001' }, from('203.0.113.1')] },
  { name: 'second visitor of the address', request: ['POST', '/api/luke-session', { userId: 'bert-0002' }, from('203.0.113.1')] },
  { name: 'third visitor of the address', request: ['POST', '/api/luke-chat', { userId: 'cleo-0003' }, from('203.0.113.1')] },
  { name: 'fourth visitor of the address', request: ['POST', '/api/luke-session', { userId: 'dora-0004' }, from('203.0.113.1')] },
  { name: 'the fourth from another address', request: ['POST', '/api/luke-session', { userId: 'dora-0004' }, from('203.0.113.2')] },
  { name: 'the address in front is spoofed, IIS last counts', request: ['POST', '/api/luke-session', { userId: 'emil-0005' }, from('203.0.113.9, 203.0.113.1')] },
  { name: 'third allowed? no, blocked because last entry is 203.0.113.1', request: ['POST', '/api/luke-session', { userId: 'evan-0005' }, from('203.0.113.9')] },
  { name: 'no visitor', request: ['POST', '/api/luke-session', {}, from('203.0.113.3')] },
  { name: 'a visitor of blanks', request: ['POST', '/api/luke-session', { userId: '   ' }, from('203.0.113.3')] },
  { name: 'a long visitor name', request: ['POST', '/api/luke-session', { userId: 'x'.repeat(80) }, from('203.0.113.4')] },
  { name: 'the same first 64 letters', request: ['POST', '/api/luke-session', { userId: `${'x'.repeat(64)}other` }, from('203.0.113.5')] },
  { name: 'a language that is none, a handle to resume', request: ['POST', '/api/luke-chat', { userId: 'fred-0006', lang: 'invalid!"; drop', resume: 'abc-123_XYZ==' }, from('203.0.113.6')] },
  { name: 'a handle that is none', request: ['POST', '/api/luke-session', { userId: 'gina-0007', lang: 'pt-BR', resume: 'bad handle "}' }, from('203.0.113.6')] },
  { name: 'visitor in the address line', request: ['POST', '/api/luke-session?userId=hugo-0008&lang=fr', undefined, from('203.0.113.7')] },
  { name: 'body broken, visitor in the header', request: ['POST', '/api/luke-session', '{bad json', { ...from('203.0.113.8'), 'X-Luke-User': 'ines-0009', 'X-Luke-Lang': 'es' }] },
  { name: 'health', request: ['GET', '/api/luke-session'] },
  { name: 'options', request: ['OPTIONS', '/api/luke-session'] },
  { name: 'cors disallowed', request: ['OPTIONS', '/api/luke-session', undefined, { Origin: 'https://evil.example' }] },
  { name: 'cors allowed', request: ['OPTIONS', '/api/luke-session', undefined, { Origin: 'https://lukerobotarm.com' }] },
  { name: 'unknown path', request: ['GET', '/api/other'] },
  { name: 'unknown method', request: ['DELETE', '/api/luke-session'] },
  { name: 'the token service fails, then works', plan: [server500], request: ['POST', '/api/luke-session', { userId: 'jana-0010' }, from('203.0.113.10')] },
  { name: 'locked setup refused -> 502, never unlocked', plan: [[400, '{"error":{"message":"bad setup"}}']], request: ['POST', '/api/luke-session', { userId: 'karl-0011' }, from('203.0.113.11')] },
  { name: 'it fails every time', plan: [server500, server500], request: ['POST', '/api/luke-session', { userId: 'lena-0012' }, from('203.0.113.12')] },
  { name: 'after the failure the visitor has not used the day', request: ['POST', '/api/luke-session', { userId: 'lena-0012' }, from('203.0.113.12')] },
  { name: 'it refuses the key', plan: [[403, '{"error":{"message":"API key not valid"}}']], request: ['POST', '/api/luke-session', { userId: 'mona-0013' }, from('203.0.113.13')] },
  { name: 'an answer without a token', plan: [[200, '{}']], request: ['POST', '/api/luke-session', { userId: 'nico-0014' }, from('203.0.113.14')] },
  { name: 'an answer that is no JSON', plan: [[200, '<html>busy</html>']], request: ['POST', '/api/luke-session', { userId: 'olga-0015' }, from('203.0.113.15')] },
  { name: 'half an answer', plan: [[200, '{"name":']], request: ['POST', '/api/luke-session', { userId: 'paul-0016' }, from('203.0.113.16')] },
  // IIS writes address:port, and an IPv6 visitor has a whole network of addresses: neither makes a new visitor.
  ...['203.0.113.20:50001', '203.0.113.20:50002', '203.0.113.20:50003', '203.0.113.20:50004', '[2001:db8:1:2::9]:50001', '[2001:db8:1:2:a:b:c:d]:50002', '2001:DB8:1:2::1', '[2001:db8:1:2:1:1:1:1]:50003', '[2001:db8:1:3::9]:50001']
    .map((address, index) => ({ name: `visitor ${index} from ${address}`, request: ['POST', '/api/luke-session', { userId: `port-00${20 + index}` }, from(address)] })),
  // Who only lost the connection keeps the session when the token service fails, and every token counts: 12 a day.
  { name: 'a session to reconnect', request: ['POST', '/api/luke-session', { userId: 'tess-0040' }, from('203.0.113.40')] },
  { name: 'the reconnect fails at the token service', plan: [server500, server500], request: ['POST', '/api/luke-session', { userId: 'tess-0040' }, from('203.0.113.40')] },
  ...Array.from({ length: 10 }, (_, index) => ({ name: `reconnect ${index + 1} after the failure`, request: ['POST', '/api/luke-session', { userId: 'tess-0040' }, from('203.0.113.40')] })),
  { name: 'the 13th token of the day', request: ['POST', '/api/luke-session', { userId: 'tess-0040' }, from('203.0.113.40')] },
  // New visitor names do not help while the token service refuses: a network gets 36 tokens a day.
  ...Array.from({ length: 36 }, (_, index) => ({ name: `refused token ${index + 1} of a network`, plan: [[400, '{"error":{"message":"bad setup"}}']], request: ['POST', '/api/luke-session', { userId: `name-${index}` }, from('203.0.113.41')] })),
  { name: 'the 37th token of a network', request: ['POST', '/api/luke-session', { userId: 'name-36' }, from('203.0.113.41')] },
];
async function run(caller) {
  plan.length = asked.length = tokens = 0;
  const answers = [];
  for (const step of steps) {
    plan.push(...(step.plan ?? []));
    const { status, json } = await caller(...step.request);
    assert.equal(plan.length, 0, `${step.name}: the token service was asked less often than planned`);
    answers.push({ name: step.name, status, json });
  }
  return { answers, asked: asked.splice(0) };
}
const strict = await run(call);
// luke-chat.mjs writes every session to the console.
const consoles = { log: console.log, warn: console.warn, error: console.error };
console.log = console.warn = console.error = () => {};
const old = await run(callOld);
Object.assign(console, consoles);
const soon = (text, ms) => /^\d{4}-\d\d-\d\dT\d\d:\d\d:\d\dZ$/.test(text) && Math.abs(Date.parse(text) - Date.now() - ms) < 60_000;
for (const side of [strict, old]) {
  for (const { key, type, body } of side.asked) {
    assert.deepEqual([key, type], [KEY, 'application/json']);
    assert.ok(soon(body.expireTime, 45 * 60_000) && soon(body.newSessionExpireTime, 60_000), JSON.stringify(body).slice(0, 200));
    delete body.expireTime;
    delete body.newSessionExpireTime;
  }
}
// On Windows the prompt file has line ends of two characters: luke-chat.mjs keeps them, Strict reads lines.
const sameLines = (value) => JSON.parse(JSON.stringify(value).replaceAll('\\r\\n', '\\n'));
/** The first place where two values differ, a whole prompt is too long to read. */
function same(actual, expected, name) {
  const [left, right] = [JSON.stringify(sameLines(actual)), JSON.stringify(sameLines(expected))];
  const at = [...left].findIndex((letter, index) => letter !== right[index]);
  assert.ok(left === right, `${name}: Strict ${left.slice(Math.max(at - 60, 0), at + 100)} but luke-chat.mjs ${right.slice(Math.max(at - 60, 0), at + 100)}`);
}
for (const [index, answer] of strict.answers.entries()) same(answer, old.answers[index], answer.name);
same(strict.asked, old.asked, 'what the token service was asked');
assert.deepEqual(strict.answers.map(({ status }) => status), [200, 200, 204, 429, 200, 200, 429, 200, 429, 200, 400, 400, 200, 200, 200, 200, 200, 200, 200, 204, 403, 204, 404, 404, 200, 502, 502, 200, 502, 502, 502, 502, 200, 200, 200, 429, 200, 200, 200, 429, 200,
  200, 502, ...Array(10).fill(200), 429, ...Array(36).fill(502), 429]);
assert.ok(strict.asked.every(({ body }) => Boolean(body.bidiGenerateContentSetup)), 'never mint unlocked token');
assert.deepEqual(strict.answers.filter(({ status }) => status === 429).slice(-2).map(({ json }) => json.error), ['Luke was started too often today', 'Luke was started too often from this network today']);
let comparisons = strict.answers.length + strict.asked.length;

// 2. No request ends the server, none gets more than 64 KB into its memory, none makes the others wait.
const alive = async () => exitCode === null && (await call('GET', '/api/luke-session')).status === 200;
const deep = `{"userId":${'['.repeat(5000)}${']'.repeat(5000)}}`;
const broken = [
  ['an empty line', '\r\n\r\n', 404], ['bytes that are no text', Buffer.from([0xff, 0xfe, 0x00, 0x80, 0xc3, 0x28, 0x0d, 0x0a, 0x0d, 0x0a]), 404],
  ['a path that is no text', Buffer.concat([Buffer.from('GET /api/'), Buffer.from([0xff, 0xfe]), Buffer.from(' HTTP/1.1\r\n\r\n')]), 404],
  ['a body that is no text', Buffer.concat([Buffer.from('POST /api/luke-session/end HTTP/1.1\r\nContent-Length: 6\r\n\r\n{"'), Buffer.from([0xc3, 0x28, 0xff, 0x7d])]), 204],
  ['JSON nested 5000 deep', `POST /api/luke-session/end HTTP/1.1\r\nContent-Length: ${deep.length}\r\n\r\n${deep}`, 400],
  ['the same to start a session', `POST /api/luke-session HTTP/1.1\r\nContent-Length: ${deep.length}\r\n\r\n${deep}`, 400],
  ['a visitor that is an object', 'POST /api/luke-session/end HTTP/1.1\r\nContent-Length: 18\r\n\r\n{"userId":{"a":1}}', 204],
  ['a list as body', 'POST /api/luke-session/end HTTP/1.1\r\nContent-Length: 5\r\n\r\n[1,2]', 204],
  ['percent signs', 'POST /api/luke-session/end?userId=%zz%&lang=% HTTP/1.1\r\n\r\n', 204],
  ['a length below zero', 'POST /api/luke-session/end HTTP/1.1\r\nContent-Length: -5\r\n\r\n{}', 204],
  ['a length that is no number', 'POST /api/luke-session/end HTTP/1.1\r\nContent-Length: 1e99\r\n\r\n{}', 204],
  ['only a method', 'GET\r\n\r\n', 404], ['an address line of 100 KB', `GET /api/catalog?${'a'.repeat(100_000)} HTTP/1.1\r\n\r\n`, 413],
  ['a header without end of 200 KB', `GET /api/catalog HTTP/1.1\r\n${'X: y\r\n'.repeat(33_000)}`, 413],
  ['a body of 64 MB', Buffer.concat([Buffer.from(`POST /api/luke-session HTTP/1.1\r\nContent-Length: ${64 * 2 ** 20}\r\n\r\n`), Buffer.alloc(64 * 2 ** 20, 0x61)]), 413],
];
for (const [name, bytes, expected] of broken) {
  const answer = await raw(bytes, { limit: 30_000 });
  // The server closes while such a sender still writes, then Windows may drop the answer on the way back.
  assert.ok(answer.status === expected || (expected === 413 && answer.status === 0), `${name}: status ${answer.status} (${answer.how}), not ${expected}`);
  assert.ok(await alive(), `${name} ended the server: ${log.slice(-600)}`);
  comparisons++;
}
const silent = Array.from({ length: 20 }, () => raw('', { limit: 10_000 }));
const slow = [raw('GET /api/catalog HTTP/1.1\r\nHost'), raw('POST /api/luke-session HTTP/1.1\r\nContent-Length: 500\r\n\r\n{"userId":"u1"'), raw('POST /api/luke-session HTTP/1.1\r\nContent-Length: 99999999999\r\n\r\n{}')];
await wait(100);
const beside = await Promise.all(Array.from({ length: 40 }, () => call('GET', '/api/catalog')));
assert.ok(beside.every(({ status, ms }) => status === 200 && ms < 500), `behind 23 silent and slow senders the slowest of 40 took ${Math.max(...beside.map(({ ms }) => ms)).toFixed(0)} ms`);
for (const answer of await Promise.all([...silent, ...slow])) assert.ok(answer.status === 408 && answer.ms < 3000, `a silent sender got ${answer.status} after ${answer.ms.toFixed(0)} ms`);
const pieces = await raw(null, { pieces: ['GET /api/cat', 'alog HTTP/1.1\r\nHo', 'st: x\r\n', '\r\n'], apart: 200 });
assert.equal(pieces.status, 200, 'a request in four pieces');
// The end of the head and the body are found over the pieces, and letters of two bytes count as two.
const half = await raw(null, { pieces: ['POST /api/luke-session/end HTTP/1.1\r\nContent-Length: 15\r\n\r', '\n{"userId":"\u00e4', '"}'], apart: 200 });
assert.ok(half.status === 204 && half.ms >= 400, `a head and a body in three pieces: ${half.status} after ${half.ms.toFixed(0)} ms`);
// Callers that hold back the last byte of 60 KB: they are read once, not again in every turn (that was 0.25 GB in a second).
const held = Array.from({ length: 20 }, () => raw(`POST /api/luke-session/end HTTP/1.1\r\nContent-Length: 60000\r\n\r\n${'{'.repeat(59_999)}`, { limit: 10_000 }));
await wait(300);
const besideHeld = await Promise.all(Array.from({ length: 40 }, () => call('GET', '/api/catalog')));
assert.ok(besideHeld.every(({ status, ms }) => status === 200 && ms < 500), `behind 20 callers that hold back a byte the slowest of 40 took ${Math.max(...besideHeld.map(({ ms }) => ms)).toFixed(0)} ms`);
for (const answer of await Promise.all(held)) assert.equal(answer.status, 408, 'a caller that holds back a byte');
assert.ok(await alive(), `callers that hold back a byte ended the server: ${log.slice(-600)}`);
comparisons += 6;

// 2b. A slow token request holds up nobody else.
tokenDelayMs = 1200;
const slowTokenReq = call('POST', '/api/luke-session', { userId: 'slow-0018' }, from('203.0.113.18'));
await wait(60);
const concurrentCatalog = await call('GET', '/api/catalog');
const concurrentHealth = await call('GET', '/api/luke-session');
assert.equal(concurrentCatalog.status, 200);
assert.equal(concurrentHealth.status, 200);
assert.ok(concurrentCatalog.ms < 350, `catalog waited ${concurrentCatalog.ms.toFixed(0)} ms behind slow token request`);
assert.ok(concurrentHealth.ms < 350, `health waited ${concurrentHealth.ms.toFixed(0)} ms behind slow token request`);
const slowTokenRes = await slowTokenReq;
assert.equal(slowTokenRes.status, 200);
tokenDelayMs = 0;

// 3. A token service that is not there: an answer, no end of the server, catalog still fast.
plan.length = 0;
await new Promise((done) => google.close(done));
const waiting = wait(100).then(() => call('GET', '/api/catalog', undefined, {}, 60_000));
const refused = await call('POST', '/api/luke-session', { userId: 'quin-0017' }, from('203.0.113.17'), 60_000);
assert.deepEqual([refused.status, refused.json], [502, { error: 'Luke could not start (no response from Gemini)' }]);
const behind = await waiting;
assert.equal(behind.status, 200);
assert.ok(behind.ms < 400, `catalog waited ${behind.ms.toFixed(0)} ms when token service was down`);
console.log(`token service gone: answer after ${(refused.ms / 1000).toFixed(1)} s, a price request beside it waited ${behind.ms.toFixed(0)} ms`);
assert.ok(await alive(), `a token service that is gone ended the server: ${log.slice(-600)}`);
comparisons++;

// 4. One log line per request, key and visitor address in no answer and no line of the log, and within memory limit.
const everything = JSON.stringify([strict.answers, refused.json]);
assert.ok(!everything.includes(KEY), 'the key is in an answer');
assert.ok(await alive(), `the server is gone at the end: ${log.slice(-600)}`);
server.kill();
const logLines = log.trim().split('\n');
assert.ok(logLines.length >= strict.answers.length + 50, `expected >= 1 log line per request, got ${logLines.length}`);
assert.ok(!log.includes(KEY) && !log.includes(KEY.slice(0, 12)), `the key is in the log: ${log.replaceAll(KEY, '<key>').slice(0, 800)}`);
assert.ok(!log.includes('203.0.113.'), 'visitor IP address leaked into log');
assert.ok(!/ENDED AT THE LIMIT/.test(log), log.slice(-300));
comparisons += 3;

// 5. Prices from MongoDB: `node server/prices.mjs --listen` runs beside the server and is asked over a connection.
await new Promise((done) => server.on('exit', done));
// The servers without LUKE_VOICE=1 have the voice off: this token service must never be asked.
let askedWhileOff = 0;
const quiet = http.createServer((request, response) => { askedWhileOff++; response.end('{}'); });
await new Promise((done) => quiet.listen(0, '127.0.0.1', done));
await new Promise((done) => google.listen(0, '127.0.0.1', done));
const withVoice = { LUKE_VOICE: '1', LUKE_CHAT_TOKEN_URL: `http://127.0.0.1:${google.address().port}/v1beta/auth_tokens` };
async function withDatabase(port, mongo, test, { limited = true, voice = {} } = {}) {
  const proc = spawn(limited ? 'python' : exe, limited ? [MEMORY_LIMIT, '0.25', exe] : [], {
    cwd: resolve(import.meta.dirname, '../..'),
    env: { ...process.env, LUKE_CHAT_PORT: String(port), LUKE_MONGO_URL: mongo.url, LUKE_PARITY: '', LUKE_RELEASE: '1', LUKE_DEBUG: '', LUKE_VOICE: '', GEMINI_API_KEY: KEY, GOOGLE_API_KEY: '',
      LUKE_CHAT_TOKEN_URL: `http://127.0.0.1:${quiet.address().port}/v1beta/auth_tokens`, ...voice },
    stdio: ['ignore', 'pipe', 'pipe'],
  });
  let mongoLog = '';
  proc.stdout.on('data', (d) => { mongoLog += d; });
  proc.stderr.on('data', (d) => { mongoLog += d; });
  const gone = new Promise((done) => proc.on('exit', done));
  try {
    for (let tries = 0; tries < 300 && !mongoLog.includes(`127.0.0.1:${port}`); tries++) await wait(100);
    assert.ok(mongoLog.includes(`127.0.0.1:${port}`) && mongoLog.includes('prices of the database'), `the server with a database did not start: ${mongoLog}`);
    await test((method, url, body, headers) => call(method, url, body, headers, 20_000, port));
  } finally {
    proc.kill();
    await gone;
  }
}
const seen = ({ status, json }) => `${status} ${json?.source} ${json?.catalog.prices.models.mini}`;
const slowest = (answers) => Math.max(...answers.map(({ ms }) => ms));
/** Asks for the prices once a second until they are as expected, at most `seconds` long. Every answer has to come at once. */
async function pricesBecome(ask, expected, seconds) {
  const answers = [];
  for (let asks = 0; asks < seconds && seen(answers.at(-1) ?? {}) !== expected; asks++, await wait(1000)) answers.push(await ask('GET', '/api/catalog'));
  assert.equal(seen(answers.at(-1)), expected, `after ${seconds} s`);
  assert.ok(slowest(answers) < 500, `a price request waited ${slowest(answers).toFixed(0)} ms while the next look ran`);
  return answers;
}
async function databaseAnswers() {
  const mongo = await startMongo();
  await withDatabase(8788, mongo, async (ask) => {
    const { status, json } = await ask('GET', '/api/catalog');
    assert.deepEqual([status, json.source, json.catalog.prices.models.mini, json.catalog.control.joints[0].max], [200, 'mongo', 299, 90]);
    // 5b. The voice is off: the health answer says so, a session is refused calmly and costs the visitor nothing.
    const whileOff = [['GET', '/api/luke-session', undefined, {}], ['POST', '/api/luke-session', { userId: 'rosa-0030' }, from('203.0.113.30')]];
    for (const request of whileOff) {
      const answer = await ask(...request);
      same({ status: answer.status, json: answer.json }, await callOld(...request, false), `voice off, ${request[0]}`);
      assert.deepEqual([answer.status, answer.json.voice ?? answer.json.error], request[0] === 'GET' ? [200, false] : [503, "Luke's voice is not available at the moment."]);
    }
    assert.equal(askedWhileOff, 0, 'with the voice off the token service was asked');
    // A new price is there half a minute later, from the same program: no start of a program while the server serves.
    const connections = mongo.accepted;
    mongo.mini = 301;
    const answers = await pricesBecome(ask, '200 mongo 301', 40);
    assert.equal(mongo.accepted, connections, 'another program asked the database');
    console.log(`database answers: a new price after ${answers.length} s, ${answers.length} price requests in at most ${slowest(answers).toFixed(0)} ms`);
  }, { limited: false });
  // Without a memory limit nothing but itself ends the program for the prices when the server is gone.
  for (let tries = 0; tries < 200 && mongo.connections() > 0; tries++) await wait(100);
  assert.equal(mongo.connections(), 0, 'the program for the prices still runs 20 s after its server ended');
  comparisons += 6;
}
// 6. The server does not wait for the database, it only holds who asked for prices. 60 others beside one who asks:
// 20 want health, 20 start a session, 20 ask for prices as well.
async function besideOnePriceRequest(ask, visitor) {
  const first = ask('GET', '/api/catalog');
  await wait(300);
  const others = await Promise.all(Array.from({ length: 60 }, (_, index) => index % 3 === 0 ? ask('GET', '/api/luke-session')
    : index % 3 === 1 ? ask('POST', '/api/luke-session', { userId: `${visitor}-${index}` }, from(`198.51.100.${index}`))
    : ask('GET', '/api/catalog')));
  const priced = [await first, ...others.filter((_, index) => index % 3 === 2)];
  const quick = others.filter((_, index) => index % 3 !== 2);
  assert.ok(quick.every(({ status }) => status === 200), `beside a price request: ${quick.map(({ status }) => status)}`);
  assert.ok(slowest(quick) < 500, `beside a price request the slowest of 40 others took ${slowest(quick).toFixed(0)} ms`);
  assert.ok(priced[0].ms > 300 + slowest(quick) && priced[0].ms < 8000, `the first prices came after ${priced[0].ms.toFixed(0)} ms, not while the others asked`);
  return { priced, quick };
}
// A slow database: who asks for prices waits for them and gets them, nobody else waits.
async function databaseIsSlow() {
  const mongo = await startMongo();
  mongo.waitsMs = 1500;
  await withDatabase(8789, mongo, async (ask) => {
    const { priced, quick } = await besideOnePriceRequest(ask, 'slow');
    assert.deepEqual([...new Set(priced.map(seen))], ['200 mongo 299']);
    console.log(`database slow (1.5 s for an answer): 40 others answered in at most ${slowest(quick).toFixed(0)} ms, the 21 who asked for prices got those of the database after ${(priced[0].ms / 1000).toFixed(1)} s`);
  }, { voice: withVoice });
  mongo.stop();
  comparisons += 4;
}
// A database that greets and then hangs: who asks for prices waits once, up to the time limit, for the prices of the
// file. After that nobody waits for this database again, the next looks run beside the answers.
async function databaseHangs() {
  const mongo = await startMongo();
  mongo.hangs = true;
  await withDatabase(8791, mongo, async (ask) => {
    const { priced, quick } = await besideOnePriceRequest(ask, 'hang');
    assert.deepEqual([...new Set(priced.map(seen))], ['200 seed 249']);
    const looks = mongo.accepted;
    const later = [];
    for (let asks = 0; asks < 35; asks++, await wait(1000)) later.push(await ask('GET', '/api/catalog'));
    assert.ok(mongo.accepted > looks, 'no second look at the database within 35 s');
    assert.deepEqual([...new Set(later.map(seen))], ['200 seed 249']);
    assert.ok(slowest(later) < 500, `a price request waited ${slowest(later).toFixed(0)} ms for a database that hangs`);
    mongo.hangs = false;
    const back = await pricesBecome(ask, '200 mongo 299', 40);
    console.log(`database hangs: 40 others answered in at most ${slowest(quick).toFixed(0)} ms, the 21 who asked for prices got those of the file after ${(priced[0].ms / 1000).toFixed(1)} s, the next ${later.length + back.length} price requests in at most ${slowest([...later, ...back]).toFixed(0)} ms, its prices ${back.length} s after it was back`);
  }, { voice: withVoice });
  mongo.stop();
  comparisons += 7;
}
await Promise.all([databaseAnswers(), databaseIsSlow(), databaseHangs()]);

console.log(`chat server check ok (${comparisons} comparisons, ${logLines.length} lines in the log)`);
process.exit(0);
