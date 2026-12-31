// The built site in Chrome: `npm run build`, then `npm run site-check` (another build: `npm run site-check -- <folder>`).
// One Chrome, headless and without the GPU, never Edge. Every page at desktop and phone width: it shows something,
// nothing sticks out sideways, no error in the console, the camera and voice pages cope without a device, and a
// LukeWeb.wasm or LukeWeb.js that does not load gives a message with a button, never an empty page.
// Wherever a robot can be connected there is a Stop that reaches it, also while the WASM is still on its way.
// While the chat server says the voice is off, Ask Luke says so from the start and asks for no session; its switch turns
// it on. A voice service that closes every session at once is asked once and the visitor is told, not asked for ever.
// The voice page says from the start when the browser has no speech recognition or the device no microphone.
// SHOTS=<folder> keeps a picture of every page.
import { spawn } from 'node:child_process';
import { createHash } from 'node:crypto';
import { existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, statSync, writeFileSync } from 'node:fs';
import http from 'node:http';
import { tmpdir } from 'node:os';
import { extname, join, resolve } from 'node:path';
import { gzipSync } from 'node:zlib';
import { SEED } from '../server/price-math.mjs';

const dist = resolve(process.argv[2] ?? join(import.meta.dirname, '../dist'));
const chromePath = process.env.CHROME ?? 'C:/Program Files/Google/Chrome/Application/chrome.exe';
if (!existsSync(join(dist, 'index.html'))) throw new Error(`No built site in ${dist}: npm run build`);
if (/edge/i.test(chromePath) || !existsSync(chromePath)) throw new Error(`Chrome is needed, not ${chromePath}`);
const hasStrict = existsSync(join(dist, 'strict/LukeWeb.wasm'));
const wait = (ms) => new Promise((done) => setTimeout(done, ms));
const TYPES = {
  '.html': 'text/html', '.js': 'text/javascript', '.css': 'text/css', '.wasm': 'application/wasm', '.json': 'application/json',
  '.webmanifest': 'application/manifest+json', '.svg': 'image/svg+xml', '.png': 'image/png', '.jpg': 'image/jpeg', '.webp': 'image/webp',
  '.mp4': 'video/mp4', '.webm': 'video/webm', '.ico': 'image/x-icon', '.txt': 'text/plain',
};

// A slow line: so many ms the WASM takes.
let wasmWaits = 0;
// The switch of the chat server, as its health answer says it. On, it gives a session and closes its socket at once.
let voice = false;
let sessionsAsked = 0;
// The site as IIS serves it with a chat server that has the voice off: the catalog is the seed, a session is refused.
const site = http.createServer((request, response) => {
  const path = decodeURIComponent(new URL(request.url, 'http://site').pathname);
  const send = (status, type, body) => { response.writeHead(status, { 'Content-Type': type }); response.end(body); };
  if (path === '/api/catalog') return send(200, 'application/json', JSON.stringify({ catalog: SEED, source: 'seed' }));
  if (path === '/api/luke-session' && request.method === 'GET') return send(200, 'application/json', JSON.stringify({ ok: true, voice }));
  if (path === '/api/luke-session' && request.method === 'POST') {
    sessionsAsked++;
    if (voice) return send(200, 'application/json', JSON.stringify({ token: 'none', wsUrl: `ws://127.0.0.1:${site.address().port}/voice`, sessionMs: 60_000, setup: {} }));
  }
  if (path.startsWith('/api/')) return send(500, 'application/json', JSON.stringify({ error: 'No chat in this check' }));
  const file = join(dist, path === '/' ? 'index.html' : path);
  if (!file.startsWith(dist) || !existsSync(file) || !statSync(file).isFile()) return send(404, 'text/plain', 'Not found');
  setTimeout(() => send(200, TYPES[extname(file)] ?? 'application/octet-stream', readFileSync(file)), path.endsWith('/LukeWeb.wasm') ? wasmWaits : 0);
});
// As the voice service does without credit: it takes the connection and closes it with 1011 and its reason.
site.on('upgrade', (request, socket) => {
  const accept = createHash('sha1').update(`${request.headers['sec-websocket-key']}258EAFA5-E914-47DA-95CA-C5AB0DC85B11`).digest('base64');
  socket.write(`HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ${accept}\r\n\r\n`);
  const reason = Buffer.from('Your credits are depleted');
  socket.end(Buffer.concat([Buffer.from([0x88, 2 + reason.length, 1011 >> 8, 1011 & 255]), reason]));
});
await new Promise((done) => site.listen(0, '127.0.0.1', done));
const origin = `http://127.0.0.1:${site.address().port}`;

const profile = mkdtempSync(join(tmpdir(), 'luke-site-check-'));
const chrome = spawn(chromePath, ['--headless=new', '--disable-gpu', '--no-first-run', '--no-default-browser-check', '--disable-extensions',
  '--mute-audio', `--user-data-dir=${profile}`, '--remote-debugging-port=0', 'about:blank'], { stdio: 'ignore' });
const failures = [];
try {
  const portFile = join(profile, 'DevToolsActivePort');
  for (let tries = 0; tries < 100 && !existsSync(portFile); tries++) await wait(100);
  const debugPort = readFileSync(portFile, 'utf8').split('\n')[0];
  const targets = await (await fetch(`http://127.0.0.1:${debugPort}/json/list`)).json();
  const socket = new WebSocket(targets.find(({ type }) => type === 'page').webSocketDebuggerUrl);
  await new Promise((done, fail) => { socket.onopen = done; socket.onerror = fail; });
  let lastId = 0;
  const pending = new Map();
  const problems = [];
  const loaded = new Map();
  socket.onmessage = ({ data }) => {
    const { id, result, error, method, params } = JSON.parse(data);
    if (id) return pending.get(id)?.(error ? Promise.reject(new Error(error.message)) : result);
    if (method === 'Runtime.exceptionThrown') problems.push(`exception: ${params.exceptionDetails.exception?.description ?? params.exceptionDetails.text}`);
    if (method === 'Runtime.consoleAPICalled' && params.type === 'error') problems.push(`console.error: ${params.args.map(({ value, description }) => value ?? description).join(' ')}`);
    // A session is refused on purpose, there is no chat behind this check.
    if (method === 'Log.entryAdded' && params.entry.level === 'error' && !params.entry.url?.includes('/api/luke-')) problems.push(`${params.entry.text} ${params.entry.url ?? ''}`);
    if (method === 'Network.responseReceived') loaded.set(params.requestId, { url: params.response.url, bytes: 0 });
    if (method === 'Network.loadingFinished' && loaded.has(params.requestId)) loaded.get(params.requestId).bytes = params.encodedDataLength;
  };
  const send = (method, params = {}) => new Promise((done) => { pending.set(++lastId, done); socket.send(JSON.stringify({ id: lastId, method, params })); });
  const page = async (expression) => (await send('Runtime.evaluate', { expression, returnByValue: true, awaitPromise: true })).result?.value;
  for (const domain of ['Page', 'Runtime', 'Network', 'Log']) await send(`${domain}.enable`);
  // The service worker of the site would answer the second visit from its store: every visit is a first one.
  await send('Network.setBypassServiceWorker', { bypass: true });
  await send('Network.setCacheDisabled', { cacheDisabled: true });
  await send('Page.addScriptToEvaluateOnNewDocument', { source: `new MutationObserver((changes, watcher) => {
    if (document.querySelector('.content')?.children.length) { window.shownAfter = performance.now(); watcher.disconnect(); }
  }).observe(document, { childList: true, subtree: true });` });

  /** A whole new load of one page of the site. Resolves with what the page shows. */
  async function visit(hash, { width, height, isPhone }, patience = 20_000) {
    await send('Emulation.setDeviceMetricsOverride', { width, height, deviceScaleFactor: isPhone ? 3 : 1, mobile: isPhone });
    await send('Page.navigate', { url: 'about:blank' });
    problems.length = 0;
    loaded.clear();
    await send('Page.navigate', { url: `${origin}/#${hash}` });
    for (const end = Date.now() + patience; Date.now() < end && !(await page('window.shownAfter > 0'));) await wait(50);
    const first = { requests: loaded.size, bytes: [...loaded.values()].reduce((sum, { bytes }) => sum + bytes, 0), files: [...loaded.values()].map(({ url }) => new URL(url).pathname) };
    await wait(700);
    for (const end = Date.now() + 3000; Date.now() < end && (await page(`/Loading…/.test(document.querySelector('.content')?.innerText ?? '')`));) await wait(50);
    const allFiles = [...loaded.values()].map(({ url }) => new URL(url).pathname);
    return { first, allFiles, ...(await page(`({ shownAfter: window.shownAfter ?? -1, letters: document.querySelector('.content')?.innerText.trim().length ?? 0,
      strictStarts: performance.getEntriesByType('resource').filter((e) => e.name.includes('/strict/LukeWeb.')).map((e) => ({ name: new URL(e.name).pathname, startTime: e.startTime })),
      wide: document.documentElement.scrollWidth, text: document.querySelector('.content')?.innerText.slice(0, 2000) ?? '' })`)) };
  }
  const shots = process.env.SHOTS && resolve(process.env.SHOTS);
  if (shots) mkdirSync(shots, { recursive: true });
  async function keepPicture(name) {
    if (shots) writeFileSync(join(shots, `${name}.png`), Buffer.from((await send('Page.captureScreenshot', { format: 'png' })).data, 'base64'));
  }

  /** What Ask Luke shows: the note that the voice is off with its links, and whether there is a row to ask in. */
  const askLuke = () => page(`(() => {
    const [note, row] = [document.querySelector('#askLukeOff'), document.querySelector('#askLukeForm')];
    return { note: !note || note.hidden ? '' : note.innerText, links: [...(note?.querySelectorAll('a') ?? [])].map((a) => a.getAttribute('href')).join(' '), row: getComputedStyle(row).display };
  })()`);
  const screens = { desktop: { width: 1280, height: 800, isPhone: false }, phone: { width: 390, height: 844, isPhone: true } };
  const rows = [];
  for (const [screen, size] of Object.entries(screens)) {
    for (const hash of ['overview', 'assembly', 'connect', 'shop', 'voice', 'camera', 'modules']) {
      const seen = await visit(hash, size);
      let device = '';
      if (hash === 'camera') {
        await page(`document.querySelector('#startCamera')?.click()`);
        await wait(1500);
        device = await page(`document.querySelector('#tagStatus')?.innerText ?? ''`);
        if (!device || /Starting camera/.test(device)) failures.push(`${screen} #camera: without a camera it still says "${device}"`);
      }
      if (hash === 'assembly') {
        const luke = await askLuke();
        if (!/not available at the moment/.test(luke.note) || !luke.links.includes('#connect') || luke.row !== 'none' || sessionsAsked) {
          failures.push(`${screen} #assembly with the voice off: note "${luke.note.slice(0, 80)}", links ${luke.links}, the row to ask is ${luke.row}, ${sessionsAsked} sessions asked for`);
        }
      }
      if (hash === 'voice') {
        await page(`document.querySelector('#startVoiceBtn')?.click()`);
        await wait(1500);
        device = await page(`document.querySelector('#voiceStatus')?.innerText ?? ''`);
        await page(`document.querySelector('#stopVoiceBtn')?.click()`);
        if (!device) failures.push(`${screen} #voice: no status after Start listening`);
      }
      await keepPicture(`${screen}-${hash}`);
      if (seen.shownAfter < 0 || seen.letters < 20) failures.push(`${screen} #${hash}: nothing shown (${seen.letters} letters)`);
      if (/did not load completely/.test(seen.text)) failures.push(`${screen} #${hash}: shows the failure message`);
      if (seen.wide > size.width + 1) failures.push(`${screen} #${hash}: ${seen.wide} px wide on a screen of ${size.width}`);
      for (const problem of new Set(problems)) failures.push(`${screen} #${hash}: ${problem.slice(0, 300)}`);
      rows.push({ screen, page: hash, 'shown after ms': Math.round(seen.shownAfter), requests: seen.first.requests, 'KB until shown': Math.round(seen.first.bytes / 1024), device: device.replace(/\s+/g, ' ').slice(0, 60) });
      if (screen === 'desktop' && hash === 'overview') {
        const files = [...new Set(seen.allFiles)].filter((path) => existsSync(join(dist, path === '/' ? 'index.html' : path)) && !/\.(mp4|webm)$/.test(path));
        const sizes = files.map((path) => readFileSync(join(dist, path === '/' ? 'index.html' : path)));
        const kb = Math.round(sizes.reduce((sum, file) => sum + file.length, 0) / 1024);
        console.log(`first page without videos: ${files.length} files, ${kb} KB, ${Math.round(sizes.reduce((sum, file) => sum + gzipSync(file).length, 0) / 1024)} KB with gzip`);
        if (kb > 270) failures.push(`first page too large: ${kb} KB > 270 KB`);
        if (seen.allFiles.some((p) => p.includes('/strict/LukeWeb.'))) failures.push(`#overview loaded Strict WASM: ${seen.allFiles.filter((p) => p.includes('/strict/')).join(', ')}`);
      }
      if (hash === 'overview' && seen.allFiles.filter((p) => p === '/api/catalog').length !== 1) failures.push(`${screen} #overview asked for the prices ${seen.allFiles.filter((p) => p === '/api/catalog').length} times`);
      if (hash === 'modules' && seen.allFiles.some((p) => p.includes('/strict/LukeWeb.'))) {
        failures.push(`${screen} #modules loaded Strict WASM`);
      }
      if (['assembly', 'connect', 'shop', 'voice', 'camera'].includes(hash)) {
        const early = seen.strictStarts.filter((s) => s.startTime < seen.shownAfter);
        if (early.length) {
          failures.push(`${screen} #${hash}: Strict WASM/loader started before page shown (${early.map((s) => `${s.name}@${Math.round(s.startTime)}<${Math.round(seen.shownAfter)}`).join(', ')})`);
        }
        if (hasStrict && !seen.allFiles.some((p) => p.includes('/strict/LukeWeb.wasm'))) {
          failures.push(`${screen} #${hash}: Strict WASM did not load after the page was shown`);
        }
        if (/^\s*Loading…/.test(seen.text)) failures.push(`${screen} #${hash}: still stuck on Loading shell`);
      }
    }
  }
  console.table(rows);

  if (hasStrict) {
    const before = failures.length;
    // The switch on: the Assembly page starts Luke by itself. One session, and no other one until the visitor asks.
    voice = true;
    await visit('assembly', screens.phone);
    await wait(3000);
    const told = await page(`document.querySelector('#askLukeError')?.innerText ?? ''`);
    if (sessionsAsked !== 1 || !/not available/.test(told)) failures.push(`a voice service that closes every session: ${sessionsAsked} sessions asked for, the page says "${told.slice(0, 120)}"`);
    const luke = await askLuke();
    if (luke.note || luke.row === 'none') failures.push(`with the voice on Ask Luke shows the note "${luke.note.slice(0, 60)}" and its row to ask is ${luke.row}`);
    await page(`(() => { document.querySelector('#askLukeInput').value = 'Hello'; document.querySelector('#askLukeSend').click(); })()`);
    await wait(2000);
    if (sessionsAsked !== 2) failures.push(`a question after the refusal asked for ${sessionsAsked - 1} sessions, not one`);
    await keepPicture('voice-service-refuses');
    voice = false;
    // The voice page: a browser without speech recognition and a device without a microphone say so before any press.
    const voiceWith = async (standIn) => {
      const { identifier } = await send('Page.addScriptToEvaluateOnNewDocument', { source: standIn });
      await visit('voice', screens.phone);
      await send('Page.removeScriptToEvaluateOnNewDocument', { identifier });
      return page(`({ status: document.querySelector('#voiceStatus').innerText, ways: document.querySelector('#voiceOff:not([hidden])')?.innerText ?? '',
        start: !document.querySelector('#startVoiceBtn').disabled })`);
    };
    const microphones = (list) => `navigator.mediaDevices.enumerateDevices = async () => ${JSON.stringify(list)};`;
    const deaf = await voiceWith(`for (const name of ['webkitSpeechRecognition', 'SpeechRecognition']) Object.defineProperty(window, name, { value: undefined });`);
    if (!/not available at the moment/.test(deaf.status) || !/Control/.test(deaf.ways) || deaf.start) failures.push(`#voice without speech recognition: ${JSON.stringify(deaf)}`);
    const mute = await voiceWith(microphones([{ kind: 'videoinput' }]));
    if (!/not available at the moment.*microphone/.test(mute.status) || !/Control/.test(mute.ways)) failures.push(`#voice without a microphone: ${JSON.stringify(mute)}`);
    const fine = await voiceWith(microphones([{ kind: 'audioinput' }]));
    if (fine.status !== 'Idle' || fine.ways || !fine.start) failures.push(`#voice with a microphone: ${JSON.stringify(fine)}`);
    // A robot that takes every connection and keeps what it is sent: the Stop of the failure message has to reach it.
    await send('Page.addScriptToEvaluateOnNewDocument', { source: `window.sentToRobot = [];
      window.WebSocket = class {
        static OPEN = 1;
        readyState = 0;
        constructor() { setTimeout(() => { this.readyState = 1; this.onopen?.(); }, 50); }
        send(data) { window.sentToRobot.push(data); }
        close() { this.readyState = 3; this.onclose?.(); }
      };` });
    const stopsSent = async () => (await page(`window.sentToRobot.filter((data) => data === '{"command":"stop"}').length`));
    const pressStop = async () => { await page(`document.querySelector('#stopRobotBtn')?.click()`); await wait(400); };
    const has = (selector) => page(`Boolean(document.querySelector('${selector}'))`);
    // The voice page moves the arm too, so it has a Stop of its own.
    await visit('voice', screens.phone);
    await page(`document.querySelector('#robotConnectBtn')?.click()`);
    await wait(300);
    await pressStop();
    if ((await stopsSent()) !== 1) failures.push(`the Stop of #voice sent ${await page('JSON.stringify(window.sentToRobot)')}`);
    // A WASM that takes its time: the Stop is there while the page waits for it, then the page comes.
    wasmWaits = 3000;
    for (const [hash, arrived] of [['connect', '#stopBtn'], ['shop', '#shopFrame']]) {
      await send('Page.navigate', { url: 'about:blank' });
      await send('Page.navigate', { url: `${origin}/#${hash}` });
      for (const end = Date.now() + 2500; Date.now() < end && !(await has('#stopRow'));) await wait(50);
      const waiting = await page(`document.querySelector('.content')?.innerText ?? ''`);
      if (!/Loading…/.test(waiting)) failures.push(`with a slow WASM #${hash} shows "${waiting.slice(0, 60)}" instead of Loading`);
      if (hash === 'connect') {
        await pressStop();
        if ((await stopsSent()) !== 1) failures.push(`while the WASM loads the Stop on #connect sent ${await page('JSON.stringify(window.sentToRobot)')}`);
      } else if ((await page(`document.querySelector('#stopRow')?.hidden`)) !== true) failures.push(`while the WASM loads #${hash} offers to stop a robot nobody asked for`);
      for (const end = Date.now() + 15_000; Date.now() < end && (await has('#stopRow'));) await wait(100);
      if ((await has('#stopRow')) || !(await has(arrived))) failures.push(`after a slow WASM the page #${hash} did not come`);
    }
    wasmWaits = 0;
    for (const lost of ['LukeWeb.wasm', 'LukeWeb.js']) {
      await send('Network.setBlockedURLs', { urls: [`*/strict/${lost}`] });
      const overviewSeen = await visit('overview', screens.phone, 40_000);
      if (/did not load completely/.test(overviewSeen.text) || !/Meet your Luke Robot Arm/.test(overviewSeen.text)) {
        failures.push(`without ${lost} #overview should still work without WASM, got "${overviewSeen.text.slice(0, 80)}"`);
      }
      for (const hash of ['shop', 'connect', 'luke-step-3']) {
        const seen = await visit(hash, screens.phone, 40_000);
        if (!/did not load completely/.test(seen.text)) failures.push(`without ${lost} #${hash} shows "${seen.text.slice(0, 80)}" after ${seen.shownAfter} ms, not the message`);
        if (!(await page(`Boolean(document.querySelector('#reloadBtn'))`))) failures.push(`without ${lost} #${hash} has no button to load again`);
        if (seen.shownAfter > 10_000) failures.push(`without ${lost} #${hash} said so only after ${seen.shownAfter} ms`);
        if (hash !== 'connect' && (await page(`document.querySelector('#stopRow')?.hidden`)) !== true) failures.push(`without ${lost} #${hash} offers to stop a robot nobody asked for`);
      }
      await keepPicture(`without-${lost}`);
      // The menu must not die with it.
      await page(`document.querySelector('#shopBtn')?.click()`);
      await wait(300);
      if (!(await page(`document.querySelector('.content')?.innerText.includes('did not load completely')`))) failures.push(`without ${lost} a tap on Shop does not show the message`);
      // The page with the Stop button is gone, so the message has one: it connects to the last robot, then to the open connection.
      await visit('connect', screens.phone, 40_000);
      await pressStop();
      if ((await stopsSent()) !== 1) failures.push(`without ${lost} the Stop on #connect sent ${await page('JSON.stringify(window.sentToRobot)')}`);
      await pressStop();
      if ((await stopsSent()) !== 2) failures.push(`without ${lost} a second Stop on #connect was not sent at once`);
      await page(`document.querySelector('#shopBtn')?.click()`);
      await wait(300);
      await pressStop();
      if ((await stopsSent()) !== 3) failures.push(`without ${lost} and a robot connected, the message on Shop has no working Stop`);
      await keepPicture(`without-${lost}-stop`);
    }
    await send('Network.setBlockedURLs', { urls: [] });
    if (failures.length === before) console.log('without LukeWeb.wasm or LukeWeb.js: message, button to load again and a Stop that reaches the robot');
  }
  socket.close();
} finally {
  chrome.kill();
  site.close();
  await wait(500);
  try { rmSync(profile, { recursive: true, force: true }); } catch { /* Chrome may still hold a file, the folder is in the temp folder */ }
}
for (const failure of failures) console.log(`FAILS ${failure}`);
console.log(failures.length ? `${failures.length} failures` : `site check ok (${dist})`);
process.exit(failures.length ? 1 : 0);
