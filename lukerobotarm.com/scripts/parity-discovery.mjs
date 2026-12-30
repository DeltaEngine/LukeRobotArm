// 1,400 side-by-side parity checks: old TS discovery validation vs Strict LukeWeb WASM.
import assert from 'node:assert/strict';
import { callStrict, initStrict } from '../src/strictBridge.ts';

const oldIsLukeHostname = (host) => /^Luke-[0-9a-f]{6}\.local$/i.test(host);

function oldIsPrivateIP(value) {
  const parts = value.split('.');
  if (parts.length !== 4 || parts.some((part) => !/^(0|[1-9]\d{0,2})$/.test(part) || Number(part) > 255)) return false;
  const [a, b] = parts.map(Number);
  return a === 10 || (a === 172 && b >= 16 && b <= 31) || (a === 192 && b === 168);
}

function oldCandidateHosts(savedHost = '') {
  return [...new Set([savedHost, 'luke.local'])].filter(
    (host) => host === 'luke.local' || oldIsLukeHostname(host) || oldIsPrivateIP(host),
  );
}

function oldValidateIdentity(robot, host) {
  if (!robot || typeof robot !== 'object' || Array.isArray(robot)) return false;
  if (robot.type !== 'luke-robot' || robot.version !== 1) return false;
  if (typeof robot.id !== 'string' || !/^Luke-[0-9a-f]{6}$/i.test(robot.id)) return false;
  if (typeof robot.host !== 'string' || robot.host.toLowerCase() !== `${robot.id}.local`.toLowerCase()) return false;
  if (typeof robot.ip !== 'string' || !oldIsPrivateIP(robot.ip) || typeof robot.ready !== 'boolean') return false;
  if (oldIsLukeHostname(host) && host.toLowerCase() !== robot.host.toLowerCase()) return false;
  return true;
}

await initStrict();
const call = (req) => callStrict(req);
let count = 0;
function eq(a, b, label) {
  assert.deepEqual(a, b, label);
  count++;
}

const hex = '0123456789abcdefABCDEF';
const hostSamples = ['', 'luke.local', '127.0.0.1:8080', '8.8.8.8', 'evil.test', 'Luke-A1B2C3.local.evil.test', 'Luke-A1B2C3.local:80'];
for (let i = 0; i < 400; i++) {
  const id = `Luke-${hex[i % 22]}${hex[(i * 3) % 22]}${hex[(i * 5) % 22]}${hex[(i * 7) % 22]}${hex[(i * 11) % 22]}${hex[(i * 13) % 22]}`;
  const goodHost = i % 2 === 0 ? `${id}.local` : `${id.toLowerCase()}.LOCAL`;
  const badHost = i % 3 === 0 ? `${id}.local.evil` : i % 3 === 1 ? `Luke-ZZZZZZ.local` : hostSamples[i % hostSamples.length];
  const h = i % 5 === 0 ? badHost : goodHost;
  eq(call({ op: 'isLukeHost', host: h }), oldIsLukeHostname(h), `isLukeHost ${i} ${h}`);

  const ip = i % 4 === 0 ? `192.168.${i % 256}.${(i * 7) % 256}`
    : i % 4 === 1 ? `10.${i % 256}.${(i * 3) % 256}.${(i * 9) % 256}`
    : i % 4 === 2 ? `172.${16 + (i % 20)}.${i % 256}.1`
    : `${i % 300}.${(i * 2) % 260}.1.0${i % 2 === 0 ? '1' : ''}`;
  const saved = i % 3 === 0 ? ip : h;
  eq(call({ op: 'discoveryHosts', savedHost: saved }), oldCandidateHosts(saved), `hosts ${i} ${saved}`);
}

for (let i = 0; i < 600; i++) {
  const id = `Luke-${hex[i % 16]}${hex[(i + 1) % 16]}${hex[(i + 2) % 16]}${hex[(i + 3) % 16]}${hex[(i + 4) % 16]}${hex[(i + 5) % 16]}`;
  const validIp = i % 3 === 0 ? `10.0.${i % 255}.${(i * 3) % 255}`
    : i % 3 === 1 ? `172.${16 + (i % 16)}.1.${(i * 5) % 255}`
    : `192.168.${i % 255}.${(i * 7) % 255}`;
  let robot = {
    type: 'luke-robot',
    version: 1,
    id,
    host: `${id}.local`,
    ip: validIp,
    ready: i % 2 === 0,
  };
  let qHost = i % 4 === 0 ? 'luke.local' : `${id.toLowerCase()}.local`;
  const mutation = i % 15;
  if (mutation === 1) robot = null;
  else if (mutation === 2) robot = {};
  else if (mutation === 3) robot.type = 'router';
  else if (mutation === 4) robot.version = 2;
  else if (mutation === 5) robot.version = '1';
  else if (mutation === 6) robot.id = 'Luke-12345';
  else if (mutation === 7) robot.id = '<script>';
  else if (mutation === 8) robot.host = 'evil.test';
  else if (mutation === 9) robot.ip = '192.168.1.999';
  else if (mutation === 10) robot.ip = '8.8.8.8';
  else if (mutation === 11) robot.ip = '192.168.01.1';
  else if (mutation === 12) robot.ip = '172.32.0.1';
  else if (mutation === 13) robot.ready = 'true';
  else if (mutation === 14) qHost = 'Luke-FFFFFF.local';

  eq(call({ op: 'validateIdentity', robot, host: qHost }), oldValidateIdentity(robot, qHost), `identity ${i}`);
}

// Edges: names and addresses that only look right. A wrong "yes" here lets the page talk to a stranger.
const names = ['Luke-a1b2c3.local', 'LUKE-A1B2C3.LOCAL', 'luke-A1b2C3.Local', 'Luke-a1b2c3.local.', ' Luke-a1b2c3.local', 'Luke-a1b2c3.local ', 'Luke-a1b2c3.local\n',
  '\nLuke-a1b2c3.local', 'Luke-a1b2c3.local\u0000', 'Luke-a1b2c.local', 'Luke-a1b2c3d.local', 'Luke-a1b2cg.local', 'Luke-a1b2c3.locale', 'Luke-a1b2c3-local',
  'Luke-a1b2c3xlocal', 'Luke_a1b2c3.local', 'Luke-a1b2c3.local:80', 'Luke-a1b2c3.local/x', 'user@Luke-a1b2c3.local', 'http://Luke-a1b2c3.local', 'Luke-a1b2c3.local#',
  'Luke-a1b2c3.local?x', 'Lu\u212Ae-a1b2c3.local', 'Luke-\uFF411b2c3.local', 'Luke-a1b2c3.loca\u0131', 'Luke-a1b2c3.\u0130ocal', 'Lu\u017Fe-a1b2c3.local', `Luke-a1b2c3.local${'x'.repeat(1000)}`,
  'Luke-a1b2c3.local\r', 'Luke-a1b2c3.local\t', 'Luke-ａ１ｂ２ｃ３.local', 'Luke-a1b2c3。local', 'luke.local', 'LUKE.LOCAL', 'luke.local.', ' luke.local', '', ' ', '.', 'local', 'null', 'undefined'];
const addresses = ['10.0.0.1', '10.0.0.0', '10.255.255.255', '10.0.0.256', '10.0.0', '10.0.0.1.1', '10.0.0.', '.10.0.0.1', '10..0.1', '010.0.0.1', '10.00.0.1', '10.0.0.01',
  '10.0.0.1 ', ' 10.0.0.1', '10.0.0.+1', '10.0.0.-1', '10.0.0.1e0', '10.0.0.0x1', '10.0.0.\u0661', '\uFF11\uFF10.0.0.1', '172.15.0.1', '172.16.0.1', '172.31.255.255', '172.32.0.1',
  '192.168.0.1', '192.169.0.1', '192.167.1.1', '11.0.0.1', '9.0.0.1', '127.0.0.1', '169.254.1.1', '0.0.0.0', '255.255.255.255', '192.168.1.1:80', '192.168.1.1/24', '[::1]',
  '::ffff:10.0.0.1', '10.0.0.1000', '1e1.0.0.1', '10.0.0.1\n', '192.168.1', '3232235777', '0xC0.0xA8.1.1', '192.168.1.1.', '192.168.1.1,10.0.0.1', '10.0.0.1\u0000', '10.0.0.999', '10.0.0.0255'];
for (const host of [...names, ...addresses]) {
  eq(call({ op: 'isLukeHost', host }), oldIsLukeHostname(host), `isLukeHost ${JSON.stringify(host)}`);
  eq(call({ op: 'discoveryHosts', savedHost: host }), oldCandidateHosts(host), `hosts ${JSON.stringify(host)}`);
}
const robot = { type: 'luke-robot', version: 1, id: 'Luke-a1b2c3', host: 'Luke-a1b2c3.local', ip: '192.168.1.20', ready: true };
const robots = [robot, { ...robot, extra: { deep: [1] } }, [robot], 'luke-robot', 7, true, { ...robot, type: 'Luke-Robot' }, { ...robot, type: null }, { ...robot, version: 1.5 },
  { ...robot, version: true }, { ...robot, version: null }, { ...robot, version: [1] }, { ...robot, id: 'LUKE-A1B2C3' }, { ...robot, id: 'Luke-a1b2c3 ' }, { ...robot, id: null },
  { ...robot, id: ['Luke-a1b2c3'] }, { ...robot, id: 'Luke-a1b2c3', host: 'LUKE-A1B2C3.LOCAL' }, { ...robot, host: 'Luke-a1b2c3.local.' }, { ...robot, host: 'Luke-a1b2c4.local' },
  { ...robot, host: null }, { ...robot, host: 7 }, { ...robot, ready: false }, { ...robot, ready: 0 }, { ...robot, ready: 1 }, { ...robot, ready: null }, { ...robot, ready: 'false' },
  ...addresses.map((ip) => ({ ...robot, ip })), { ...robot, ip: null }, { ...robot, ip: 3232235777 }, { ...robot, ip: ['10.0.0.1'] },
  ...['type', 'version', 'id', 'host', 'ip', 'ready'].map((field) => { const { [field]: left, ...rest } = robot; return rest; })];
for (const answer of robots) {
  for (const host of ['luke.local', 'Luke-a1b2c3.local', 'LUKE-A1B2C3.LOCAL', 'Luke-ffffff.local', '192.168.1.20', '', 'evil.test']) {
    eq(call({ op: 'validateIdentity', robot: answer, host }), oldValidateIdentity(answer, host), `identity ${JSON.stringify(answer)} asked at ${host}`);
  }
}

console.log(`discovery parity ok (${count} comparisons)`);
