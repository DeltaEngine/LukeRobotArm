// Side by side: the old TS control and HTTP logic against the Strict LukeWeb WASM, with the values a robot and a page
// really send (1 to 4) and with missing, wrong and extreme ones (5). The stop itself is in stop-check.mjs.
import assert from 'node:assert/strict';
import { existsSync, readFileSync } from 'node:fs';
import path from 'node:path';
import vm from 'node:vm';

const STEP_MM = 30;
const JOINTS = {
  Base: 'j1', Arm: 'j2',
  'Hand rotation': 'j3', 'Hand pitch': 'j4', 'Gripper rotation': 'j5',
  'Wrist roll': 'j3', 'Wrist pitch': 'j4', 'Wrist yaw': 'j5',
};
const DIRECTIONS = {
  forward: [1, 0, 0], back: [-1, 0, 0], left: [0, 1, 0], right: [0, -1, 0], up: [0, 0, 1], down: [0, 0, -1],
};

function oldMeasuredPose(position) {
  const pose = { type: 'joints', p: position.column_height_mm };
  for (const motor of position.motors) if (JOINTS[motor.name]) pose[JOINTS[motor.name]] = motor.angle;
  return pose;
}
function oldDrawnPose(position) {
  const pose = oldMeasuredPose(position);
  const grip = position.motors.find((m) => m.name === 'Gripper')?.percent;
  return [pose.j1, pose.j2, pose.p, pose.j3, pose.j4, pose.j5, grip].map((v) => Number(v ?? 0));
}
function oldStops(last) {
  const pose = last ? oldMeasuredPose(last) : {};
  const hand = ['j3', 'j4', 'j5'].find((j) => pose[j] !== undefined);
  const percent = last?.motors.find((m) => m.name === 'Gripper')?.percent;
  const commands = [{ type: 'joints', [hand ?? 'j3']: hand ? pose[hand] : 0 }];
  if (percent !== undefined) commands.push({ type: 'grip', percent });
  return commands.map((command) => ({ mode: 'replace', description: 'Stop', commands: [command] }));
}
function oldReadLimits(parameters) {
  const limits = parameters?.jointLimits;
  return limits ? Object.fromEntries([['j1', limits.j1], ['j2', limits.j2], ['j4', limits.j3]].filter(([, r]) => r)) : null;
}
function oldHome(position, parameters) {
  const pose = oldMeasuredPose(position);
  for (const joint of Object.keys(pose)) if (joint !== 'type') pose[joint] = 0;
  pose.p = parameters.movableZDistance / 2;
  return { mode: 'replace', description: 'Home', commands: [pose, { type: 'grip', percent: 10 }] };
}
function oldPose(joints, parameters) {
  return {
    description: 'Joint pose',
    commands: [
      { type: 'joints', j1: joints.j1, j2: joints.j2, p: (joints.j3 / 100) * parameters.movableZDistance, j3: joints.j4 },
      { type: 'grip', percent: joints.j5 },
    ],
  };
}
function oldStep(direction, position) {
  const [x, y, z] = DIRECTIONS[direction];
  const at = position.cartesian_mm;
  return {
    mode: 'replace',
    description: `Move ${direction}`,
    commands: [{ type: 'move', x: at.x + x * STEP_MM, y: at.y + y * STEP_MM, z: at.z + z * STEP_MM }],
  };
}
function oldToMotion(payload, position, parameters) {
  if (payload.commands || payload.mode) return { ok: true, motion: payload };
  switch (payload.command) {
    case 'set_joints': return { ok: true, motion: oldPose(payload.joints, parameters) };
    case 'home': case 'reset': return { ok: true, motion: oldHome(position, parameters) };
    case 'gripper': return { ok: true, motion: { description: 'Gripper', commands: [{ type: 'grip', percent: payload.open ? 100 : 0 }] } };
    case 'move': if (DIRECTIONS[payload.direction]) return { ok: true, motion: oldStep(payload.direction, position) }; break;
    case 'play': if (payload.sequence) return { ok: true, motion: Array.isArray(payload.sequence) ? { commands: payload.sequence } : payload.sequence };
  }
  return { ok: false, error: 'The HTTP API has no such command' };
}
const oldIsStop = (payload) => Boolean(payload.command === 'stop' || (payload.command === 'move' && payload.direction === 'stop'));
function oldInterpretPosition(position, hasToken, hasSeen) {
  const active = Boolean(position.current_motion || position.pending_motions?.length);
  return { isMoving: Boolean(hasToken && active), isWatched: Boolean(hasSeen && active), pose: oldDrawnPose(position) };
}
function oldInterpretStatus(status, refusal, hasToken, givenToken) {
  const clearToken = Boolean(givenToken && status.yours === false);
  const isReady = status.status === 'Ready';
  const needsRelease = Boolean(status.release_needed ?? status.stopped);
  const inUse = status.connected && !status.yours && !hasToken ? 'Somebody else controls the robot. You can watch and stop it.' : '';
  const lines = [...(status.errors ?? []), refusal || inUse].filter(Boolean);
  if (needsRelease && !lines.length) lines.push('Stopped. Look at the robot, then press Release.');
  return { clearToken, isReady, needsRelease, text: lines.join('\n') };
}

async function loadStrictWeb() {
  const dir = path.resolve(import.meta.dirname, '../../LukeWeb/Release/Web');
  const jsFile = path.join(dir, 'LukeWeb.js');
  if (!existsSync(jsFile)) throw new Error(`Missing Strict web build: ${jsFile}`);
  const out = [];
  let readyResolve;
  const ready = new Promise((r) => { readyResolve = r; });
  const sandbox = {
    setTimeout, clearTimeout, setInterval, clearInterval, Response, TransformStream, AbortController,
    WebAssembly, TextDecoder, TextEncoder, URL, Blob, performance, crypto, navigator,
    console: { log: (s) => out.push(s), error: (s) => out.push(s), warn: () => {} },
    document: { body: { append() {} }, getElementById: () => ({ id: '', style: {}, classList: { toggle() {} }, addEventListener() {}, focus() {}, getContext: () => null }), addEventListener() {}, createElement: () => ({ style: {} }), querySelector: () => null },
    location: { pathname: '/LukeWeb.html', protocol: 'https:', href: 'https://a.b/LukeWeb.html' },
    addEventListener() {}, removeEventListener() {},
    fetch: async (u) => {
      const f = path.join(dir, String(u));
      return new Response(readFileSync(f), { headers: { 'Content-Type': f.endsWith('.wasm') ? 'application/wasm' : 'text/javascript' } });
    },
    Module: {
      print: (s) => out.push(s),
      printErr: (s) => { throw new Error(s); },
      onRuntimeInitialized: () => readyResolve(),
    },
  };
  sandbox.window = sandbox.self = sandbox;
  vm.createContext(sandbox);
  vm.runInContext(readFileSync(jsFile, 'utf8'), sandbox);
  await ready;
  await new Promise((r) => setTimeout(r, 10));
  return (req) => {
    const start = out.length;
    sandbox.Module.strictInput(JSON.stringify(req));
    return JSON.parse(out.slice(start).join('\n'));
  };
}

const call = await loadStrictWeb();
let count = 0;
function eq(a, b, label) {
  assert.deepEqual(a, b, label);
  count++;
}
function nearArray(a, b, label) {
  assert.equal(a.length, b.length, label);
  for (let i = 0; i < a.length; i++) assert.ok(Math.abs(a[i] - b[i]) < 1e-6, `${label}[${i}]: ${a[i]} vs ${b[i]}`);
  count++;
}

// 1. Positions, stops, drawnPose, interpretPosition (320 cases)
const motorSets = [
  ['Base', 'Arm', 'Hand rotation', 'Hand pitch', 'Gripper rotation'],
  ['Base', 'Arm', 'Wrist roll', 'Wrist pitch', 'Wrist yaw'],
  ['Base', 'Wrist pitch'],
  ['Wrist yaw'],
  [],
];
for (let i = 0; i < 320; i++) {
  const names = motorSets[i % motorSets.length];
  const motors = names.map((name, k) => ({ name, angle: ((i * 17 + k * 31) % 360) - 180 }));
  if (i % 3 !== 0) motors.push({ name: 'Gripper', percent: (i * 13) % 101 });
  const pos = {
    column_height_mm: (i * 7) % 450,
    cartesian_mm: { x: 150 + (i % 200), y: ((i * 11) % 240) - 120, z: (i * 5) % 350 },
    motors,
    current_motion: i % 4 === 0 ? { description: 'Run' } : null,
    pending_motions: i % 5 === 0 ? [{ description: 'Next' }] : [],
  };
  const hasToken = (i % 2) === 0;
  const hasSeen = (i % 3) === 0;
  eq(call({ op: 'position', position: pos, hasToken, hasSeen }), oldInterpretPosition(pos, hasToken, hasSeen), `pos ${i}`);
  eq(call({ op: 'stops', position: i % 11 === 0 ? null : pos }), oldStops(i % 11 === 0 ? null : pos), `stops ${i}`);
}

// 2. Limits & set_joints (260 cases)
for (let i = 0; i < 260; i++) {
  const movableZDistance = 200 + (i % 5) * 80;
  const jointLimits = i % 7 === 0 ? undefined : i % 7 === 1 ? {} : {
    j1: { min: -180 + (i % 20), max: 180 - (i % 15) },
    ...(i % 2 === 0 ? { j2: { min: -90, max: 90 } } : {}),
    ...(i % 3 === 0 ? { j3: { min: -170, max: 170 } } : {}),
  };
  const params = { movableZDistance, ...(jointLimits !== undefined ? { jointLimits } : {}) };
  eq(call({ op: 'limits', parameters: params }), oldReadLimits(params), `limits ${i}`);
  const joints = {
    j1: ((i * 19) % 360) - 180,
    j2: ((i * 13) % 180) - 90,
    j3: i % 101,
    j4: ((i * 23) % 360) - 180,
    j5: (i * 29) % 101,
  };
  const got = call({ op: 'toMotion', payload: { command: 'set_joints', joints }, parameters: params });
  const exp = oldToMotion({ command: 'set_joints', joints }, {}, params);
  eq(got.ok, exp.ok, `pose ok ${i}`);
  nearArray([got.motion.commands[0].j1, got.motion.commands[0].j2, got.motion.commands[0].p, got.motion.commands[0].j3, got.motion.commands[1].percent],
    [exp.motion.commands[0].j1, exp.motion.commands[0].j2, exp.motion.commands[0].p, exp.motion.commands[0].j3, exp.motion.commands[1].percent], `pose ${i}`);
}

// 3. toMotion & isStop (320 cases)
const dirs = ['forward', 'back', 'left', 'right', 'up', 'down', 'stop', 'sideways'];
for (let i = 0; i < 320; i++) {
  const pos = {
    column_height_mm: 100 + (i % 200),
    cartesian_mm: { x: 200 + (i % 100), y: -50 + (i % 100), z: 50 + (i % 200) },
    motors: i % 2 === 0
      ? [{ name: 'Base', angle: i % 90 }, { name: 'Arm', angle: 10 }, { name: 'Wrist roll', angle: 5 }]
      : [{ name: 'Base', angle: 0 }, { name: 'Hand rotation', angle: 2 }, { name: 'Gripper', percent: 40 }],
  };
  const params = { movableZDistance: 350 + (i % 3) * 35 };
  let payload;
  const kind = i % 8;
  if (kind === 0) payload = { command: 'home' };
  else if (kind === 1) payload = { command: 'reset' };
  else if (kind === 2) payload = { command: 'gripper', open: (i % 2) === 0 };
  else if (kind === 3) payload = { command: 'move', direction: dirs[i % dirs.length] };
  else if (kind === 4) payload = { command: 'play', sequence: [{ type: 'grip', percent: i % 101 }] };
  else if (kind === 5) payload = { command: 'play', sequence: { description: 'Seq', commands: [{ type: 'grip', percent: 50 }] } };
  else if (kind === 6) payload = { commands: [{ type: 'grip', percent: i % 101 }] };
  else if (kind === 7) payload = i % 16 === 7 ? { command: 'stop' } : { command: 'unknown_' + i };
  eq(call({ op: 'isStop', payload }), oldIsStop(payload), `isStop ${i}`);
  if (!oldIsStop(payload)) {
    eq(call({ op: 'toMotion', payload, position: pos, parameters: params }), oldToMotion(payload, pos, params), `toMotion ${i}`);
  }
}

// 4. interpretStatus (300 cases)
for (let i = 0; i < 300; i++) {
  const status = {
    status: i % 3 === 0 ? 'Initializing' : 'Ready',
    ...(i % 4 === 0 ? {} : { stopped: (i % 2) === 0 }),
    ...(i % 5 === 0 ? {} : { release_needed: (i % 6) === 0 }),
    connected: (i % 2) === 1,
    yours: i % 3 === 0 ? false : i % 3 === 1 ? true : undefined,
    errors: i % 4 === 0 ? [] : i % 4 === 1 ? ['E1'] : ['E1', 'E2'],
  };
  const refusal = i % 7 === 0 ? 'Refused' : '';
  const hasToken = (i % 2) === 0;
  const givenToken = (i % 3) === 0;
  eq(call({ op: 'status', status, refusal, hasToken, givenToken }), oldInterpretStatus(status, refusal, hasToken, givenToken), `status ${i}`);
}

// 5. Edges. The old code threw on a missing value or built a command with NaN, null or nothing in a place: Strict
// must refuse all of these. `true` behind a case: the old code guessed (a text as a number, 1 as "open", any value
// as a sequence), Strict refuses on purpose. Everything else must be the same, also the digits of each number.
const REFUSAL = { ok: false, error: 'The HTTP API has no such command' };
const isSound = (value) => (typeof value === 'number' ? Number.isFinite(value)
  : value !== undefined && value !== null && (typeof value !== 'object' || Object.values(value).every(isSound)));
function oldOrRefusal(payload, position, parameters) {
  try {
    const built = oldToMotion(payload, position, parameters);
    return built.motion === payload || (built.ok && isSound(built.motion)) ? built : REFUSAL;
  } catch { return REFUSAL; }
}
const at = { column_height_mm: 185.5, cartesian_mm: { x: 300.25, y: -60, z: 0.1 }, motors: [{ name: 'Base', angle: -1 }, { name: 'Wrist yaw', angle: 0.30000000000000004 }, { name: 'Gripper', percent: 0 }] };
const travel = { movableZDistance: 420 };
const joints = (changed) => ({ command: 'set_joints', joints: { j1: 1, j2: 2, j3: 3, j4: 4, j5: 5, ...changed } });
const edges = [
  [joints({})], [joints({ j1: -0, j2: 0.1 + 0.2, j3: 100, j4: -179.999999, j5: 1e-7 })], [joints({ j1: 1e21, j2: -1e21, j3: 2 ** 53, j4: 5e-324 })],
  [joints({ extra: 1 })], [joints({ j3: 33.3 }), at, { movableZDistance: 0 }], [joints({}), at, { movableZDistance: -420.5 }], [joints({}), at, { movableZDistance: 1e308 }],
  [joints({ j1: undefined })], [joints({ j1: null })], [joints({ j5: null })], [joints({ j3: NaN })], [joints({ j4: Infinity })], [{ command: 'set_joints' }],
  [{ command: 'set_joints', joints: null }], [{ command: 'set_joints', joints: [1, 2, 3, 4, 5] }], [joints({}), at, {}], [joints({}), at, { movableZDistance: null }, true],
  [joints({ j1: '1' }), at, travel, true], [joints({ j3: '50' }), at, travel, true], [joints({ j2: true }), at, travel, true], [joints({ j4: [4] }), at, travel, true],
  [joints({}), at, { movableZDistance: '420' }, true], [joints({ j3: '' }), at, travel, true],
  [{ command: 'home' }], [{ command: 'reset' }], [{ command: 'home' }, { ...at, motors: [] }], [{ command: 'home' }, {}], [{ command: 'home' }, { motors: null }],
  [{ command: 'home' }, at, {}], [{ command: 'home' }, at, { movableZDistance: null }, true], [{ command: 'home' }, at, { movableZDistance: '420' }, true],
  [{ command: 'home' }, { motors: [{ name: 'Base' }, { name: 'Arm', angle: null }, { name: 'Gripper', percent: 5 }] }],
  [{ command: 'gripper', open: true }], [{ command: 'gripper', open: false }], [{ command: 'gripper' }, at, travel, true], [{ command: 'gripper', open: null }, at, travel, true],
  [{ command: 'gripper', open: 1 }, at, travel, true], [{ command: 'gripper', open: 0 }, at, travel, true], [{ command: 'gripper', open: 'false' }, at, travel, true],
  [{ command: 'gripper', open: 'true' }, at, travel, true], [{ command: 'gripper', open: {} }, at, travel, true],
  ...['forward', 'back', 'left', 'right', 'up', 'down', 'UP', ' up', '', 'sideways', 'constructor', '__proto__', 'toString'].map((direction) => [{ command: 'move', direction }]),
  [{ command: 'move' }], [{ command: 'move', direction: null }], [{ command: 'move', direction: 7 }], [{ command: 'move', direction: ['up'] }, at, travel, true],
  [{ command: 'move', direction: 'up' }, {}], [{ command: 'move', direction: 'up' }, { cartesian_mm: null }], [{ command: 'move', direction: 'up' }, { cartesian_mm: { x: 1, y: 2 } }],
  [{ command: 'move', direction: 'up' }, { cartesian_mm: { x: 1, y: null, z: 3 } }, travel, true], [{ command: 'move', direction: 'up' }, { cartesian_mm: { x: '1', y: 2, z: 3 } }, travel, true],
  [{ command: 'move', direction: 'down' }, { cartesian_mm: { x: -0.1, y: 1e21, z: 29.999999999999996 } }],
  [{ command: 'play' }], [{ command: 'play', sequence: null }], [{ command: 'play', sequence: 0 }], [{ command: 'play', sequence: '' }], [{ command: 'play', sequence: false }],
  [{ command: 'play', sequence: [] }], [{ command: 'play', sequence: {} }], [{ command: 'play', sequence: [{ type: 'grip', percent: 1 }, { type: 'move', x: 1.5, y: -2, z: 0 }] }],
  [{ command: 'play', sequence: { mode: 'wait', description: 'Grüße "🤖" \\ \u2028 \n', commands: [] } }], [{ command: 'play', sequence: 'abc' }, at, travel, true],
  [{ command: 'play', sequence: 7 }, at, travel, true], [{ command: 'play', sequence: true }, at, travel, true], [{ command: 'play', sequence: '[1]' }, at, travel, true],
  [{ commands: [] }], [{ commands: [{ type: 'grip', percent: null }], description: 'Ünïcödé "quoted" \\ 🤖' }], [{ mode: 'replace' }], [{ mode: 'wait', command: 'home' }],
  [{ commands: null, command: 'gripper', open: true }], [{ commands: 0, mode: '', command: 'home' }], [{ commands: false, command: 'play', sequence: [1] }], [{ commands: '', mode: null }],
  [{}], [{ command: null }], [{ command: '' }], [{ command: 'HOME' }], [{ command: ' home' }], [{ command: 7 }], [{ command: ['home'] }], [{ command: 'release' }], [{ command: 'get_status' }], [{ voice: 'stop' }],
];
for (const [payload, position = at, parameters = travel, isRefusedOnPurpose] of edges) {
  const expected = isRefusedOnPurpose ? REFUSAL : oldOrRefusal(payload, position, parameters);
  const label = `edge ${JSON.stringify({ payload, position, parameters })}`;
  if (isRefusedOnPurpose) assert.ok(oldOrRefusal(payload, position, parameters).ok, `the old code refused as well, no ${label}`);
  eq(call({ op: 'toMotion', payload, position, parameters }), JSON.parse(JSON.stringify(expected)), label);
}
// What the robot may leave out or send as null. Other kinds than the API names (1 for true, a text for a list) are not compared.
const statuses = [{}, { status: null }, { status: 'ready' }, { stopped: null }, { stopped: true, release_needed: null }, { stopped: false, release_needed: true },
  { stopped: true, release_needed: false }, { release_needed: true }, { connected: true }, { connected: true, yours: null }, { connected: null, yours: false },
  { errors: null }, { errors: [] }, { errors: [''] }, { errors: ['Zeile "eins"', 'Ünïcödé 🤖 \\'] }, { status: 'Ready', stopped: true, errors: ['E'] }];
for (const status of statuses) {
  for (const [refusal, hasToken, givenToken] of [['', false, false], ['', true, true], ['Nein "so" nicht', false, true], ['R', true, false]]) {
    eq(call({ op: 'status', status, refusal, hasToken, givenToken }), oldInterpretStatus(status, refusal, hasToken, givenToken), `status ${JSON.stringify(status)}`);
  }
}
const moving = [{}, { current_motion: null }, { current_motion: {} }, { current_motion: { description: 'Run' } }, { pending_motions: null }, { pending_motions: [] }, { pending_motions: [{}] }];
const turned = [[], [{ name: 'Base' }], [{ name: 'Base', angle: null }], [{ name: 'Base', angle: -1 }, { name: 'Gripper', percent: -1 }], [{ name: 'Unknown', angle: 5 }],
  [{ name: 'Wrist roll', angle: 1 }, { name: 'Hand rotation', angle: 2 }], [{ name: 'Gripper' }, { name: 'Gripper', percent: 7 }], [{ name: 'Arm', angle: 0.1 + 0.2 }, { name: 'Gripper', percent: 100 }]];
for (const motion of moving) {
  for (const motors of turned) {
    const position = { column_height_mm: 0.5, motors, ...motion };
    eq(call({ op: 'position', position, hasToken: true, hasSeen: true }), oldInterpretPosition(position, true, true), `pos ${JSON.stringify(position)}`);
  }
}
for (const parameters of [null, {}, { jointLimits: null }, { jointLimits: {} }, { jointLimits: [] }, { jointLimits: { j1: null, j2: { min: -1.5, max: 1e3 } } },
  { jointLimits: { j3: { min: -90, max: 80, unit: 'Grad "°"' }, j4: { min: 0, max: 1 }, j9: {} } }]) {
  eq(call({ op: 'limits', parameters }), oldReadLimits(parameters), `limits ${JSON.stringify(parameters)}`);
}

console.log(`control parity ok (${count} comparisons)`);
