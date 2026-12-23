// A stop always wins: `npm run stop-check`. A robot in memory with slow and lost answers, no network.
import assert from 'node:assert/strict';

const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
const isStop = (motion) => motion.description === 'Stop';
const { openHttp } = await import(new URL(process.argv[2] ?? '../src/robotHttp.ts', import.meta.url));

/** `delays` in ms per path, `lost` drops requests, `refuse` answers 400, `next` knows /stop and /connect. Commands take effect when they arrive. */
async function robot({ delays = {}, arrives = 0, refuse = () => false, next = false }, use) {
  const taken = [];
  const state = { downs: 0, lost: false, delays, stopped: false, errors: [], paths: [], token: '', given: 0, isTaken: false, tokens: [] };
  globalThis.fetch = async (url, { body, signal, method, headers }) => {
    const path = url.replace('/robot', '');
    const motion = body ? JSON.parse(body) : null;
    const answer = (status, value) => new Response(JSON.stringify(value), { status });
    if (state.lost) throw new TypeError('lost');
    if (method === 'POST') state.paths.push(path);
    const isMine = state.token !== '' && headers.Authorization === `Bearer ${state.token}`;
    state.tokens.push(`${path} ${isMine}`);
    if (isMine) state.signs?.push(performance.now());
    if (next && method === 'POST' && path !== '/connect' && path !== '/stop' && !isMine) return answer(401, { error: 'Connect first' });
    if (['/stop', '/release', '/connect', '/disconnect'].includes(path)) {
      if (!next) return answer(404, { error: 'Endpoint not found; see /swagger' });
      if (path === '/connect' && state.isTaken) return answer(409, { error: 'In use for 1 minute' });
      if (path === '/connect') await wait(state.delays[path] ?? 0);
      if (path === '/connect') state.haltAfter = motion?.halt_after;
      if (path === '/connect') return answer(200, { token: state.token = `secret${++state.given}`, expires_after_seconds: 300 });
      if (path === '/disconnect') { state.token = ''; return answer(200, { message: '' }); }
      await wait(path === '/release' ? arrives : 0);
      state.stopped = path === '/stop';
      return answer(200, { message: '' });
    }
    if (path === '/status') return answer(200, { status: 'Ready', errors: state.errors, ...(next && { stopped: state.stopped, release_needed: state.stopped, connected: state.isTaken || state.token !== '', yours: isMine }) });
    if (motion && state.stopped) return answer(409, { error: 'Stopped; POST /release before moving' });
    if (motion) {
      if (!isStop(motion)) await wait(arrives);
      if (refuse(motion)) return answer(400, { error: 'refused' });
      taken.push({ motion, at: performance.now() });
    }
    await wait(state.delays[path] ?? 0);
    signal?.throwIfAborted();
    if (path === '/parameters') return answer(200, { movableZDistance: 420, ...(next && { jointLimits: { j1: { min: -170, max: 160 }, j3: { min: -90, max: 80 } } }) });
    return answer(200, motion ? { motions: 1, description: '' } : {
      current_motion: state.isMoving ? {} : null, pending_motions: [],
      cartesian_mm: { x: 300, y: 0, z: 100 }, column_height_mm: 185,
      motors: [{ name: 'Base', angle: 20 }, { name: 'Hand rotation', angle: 5 }, { name: 'Gripper', percent: 40 }],
    });
  };
  const lines = [];
  const http = openHttp({ up() {}, down() { state.downs++; }, log: (line) => lines.push(line), arm: (next) => { state.arm = next; } });
  await wait(30);
  try { await use({ http, taken, state, lines }); } finally { http.close(); }
}
const last = (taken) => taken.at(-1)?.motion;

const checks = {
  'the stop does not wait for the position': () => robot({}, async ({ http, taken, state }) => {
    state.delays['/position'] = 1000;
    const clicked = performance.now();
    http.send({ command: 'stop' });
    await wait(150);
    assert.ok(isStop(last(taken) ?? {}), 'no stop after 150 ms');
    assert.ok(taken.at(-1).at - clicked < 50);
    assert.deepEqual(last(taken).commands, [{ type: 'joints', j3: 5 }]);
  }),
  'a command on its way is stopped behind it': () => robot({ arrives: 200 }, async ({ http, taken }) => {
    http.send({ commands: [{ type: 'grip', percent: 1 }] });
    await wait(50);
    http.send({ command: 'move', direction: 'stop' });
    await wait(400);
    assert.deepEqual(taken.map(({ motion }) => isStop(motion)), [true, false, true]);
  }),
  'waiting commands are dropped, later ones are not': () => robot({ delays: { '/parameters': 100 } }, async ({ http, taken }) => {
    http.send({ command: 'home' });
    http.send({ commands: [{ type: 'grip', percent: 1 }] });
    http.send({ command: 'stop' });
    http.send({ commands: [{ type: 'grip', percent: 2 }] });
    await wait(300);
    assert.deepEqual(taken.map(({ motion }) => motion.commands[0].percent), [undefined, 2]);
  }),
  'a lost connection: the stop is repeated': () => robot({}, async ({ http, taken, state }) => {
    state.lost = true;
    assert.ok(http.takes({ command: 'stop' }));
    http.send({ command: 'stop' });
    await wait(300);
    state.lost = false;
    await wait(200);
    assert.equal(taken.length, 1);
    assert.ok(isStop(last(taken)));
  }),
  'one lost answer is no lost robot, two are': () => robot({}, async ({ http, state }) => {
    state.lost = true;
    await wait(1100);
    assert.ok(http.isUp() && !state.downs);
    await wait(1000);
    assert.ok(!http.isUp() && state.downs === 1);
  }),
  'home is half the travel the robot names': () => robot({}, async ({ http, taken }) => {
    http.send({ command: 'home' });
    await wait(100);
    assert.equal(last(taken)?.commands[0].p, 210);
  }),
  'a refused stop is tried with the gripper': () => robot({ refuse: (motion) => motion.commands[0].type === 'joints' }, async ({ http, taken }) => {
    http.send({ command: 'stop' });
    await wait(300);
    assert.deepEqual(last(taken)?.commands, [{ type: 'grip', percent: 40 }]);
  }),
  'a robot with /stop gets it and shows the release': () => robot({ next: true }, async ({ http, state }) => {
    http.send({ command: 'stop' });
    await wait(50);
    assert.deepEqual(state.paths, ['/stop']);
    assert.ok(state.arm.needsRelease);
    http.send({ command: 'home' });
    await wait(50);
    assert.match(state.arm.text, /POST \/release before moving/);
    http.send({ command: 'release' });
    await wait(50);
    assert.ok(!state.arm.needsRelease && !state.arm.text);
    http.send({ command: 'home' });
    await wait(50);
    assert.deepEqual(state.paths, ['/stop', '/connect', '/move', '/release', '/move']);
  }),
  'a stop before the first status finds the right way': () => robot({ next: true, delays: { '/status': 200 } }, async ({ http, state }) => {
    http.send({ command: 'stop' });
    await wait(50);
    assert.ok(state.stopped);
  }),
  'a stop after a release on its way wins': () => robot({ next: true, arrives: 100 }, async ({ http, state }) => {
    http.send({ command: 'stop' });
    await wait(50);
    http.send({ command: 'release' });
    await wait(20);
    http.send({ command: 'stop' });
    await wait(300);
    assert.ok(state.stopped);
  }),
  'what the robot asks for is shown': () => robot({ next: true }, async ({ state }) => {
    state.stopped = true;
    state.errors = ['Clear the area, then /release'];
    await wait(1100);
    assert.deepEqual([state.arm.needsRelease, state.arm.text], [true, 'Clear the area, then /release']);
  }),
  'one connection for all commands, it ends with the page and stays out of the log': async () => {
    let kept;
    await robot({ next: true }, async ({ http, state, lines }) => {
      kept = state;
      assert.deepEqual(state.paths, [], 'looking needs no connection');
      http.send({ command: 'home' });
      http.send({ command: 'gripper', open: true });
      http.send({ command: 'get_status' });
      await wait(100);
      assert.deepEqual(state.paths, ['/connect', '/move', '/move']);
      assert.ok(!lines.join().includes('secret'));
    });
    await wait(20);
    assert.deepEqual([kept.paths.at(-1), kept.token], ['/disconnect', '']);
  },
  'closed while it connects: the robot is free again': async () => {
    let kept;
    await robot({ next: true, delays: { '/connect': 100 } }, async ({ http, state }) => {
      kept = state;
      http.send({ command: 'gripper', open: true });
      await wait(50);
    });
    await wait(150);
    assert.deepEqual([kept.paths, kept.token], [['/connect', '/disconnect'], '']);
  },
  'after a restart of the robot the next command connects again': () => robot({ next: true }, async ({ http, taken, state }) => {
    http.send({ command: 'home' });
    await wait(50);
    state.token = 'lost with the restart';
    http.send({ command: 'gripper', open: true });
    await wait(50);
    assert.deepEqual([taken.length, state.paths], [2, ['/connect', '/move', '/move', '/connect', '/move']]);
  }),
  'somebody else is connected: watching and stopping still work': () => robot({ next: true }, async ({ http, taken, state }) => {
    state.isTaken = true;
    await wait(1100);
    assert.match(state.arm.text, /Somebody else/);
    http.send({ command: 'home' });
    await wait(50);
    assert.deepEqual([taken.length, state.arm.text], [0, 'In use for 1 minute']);
    http.send({ command: 'stop' });
    await wait(50);
    assert.ok(state.stopped);
  }),
  'a stop while it connects wins': () => robot({ next: true, delays: { '/position': 100 } }, async ({ http, taken, state }) => {
    http.send({ command: 'move', direction: 'up' });
    await wait(20);
    http.send({ command: 'stop' });
    await wait(300);
    assert.deepEqual([taken.length, state.stopped], [0, true]);
  }),
  'a page nobody looks at does not keep the connection': () => robot({ next: true }, async ({ http, state }) => {
    http.send({ command: 'home' });
    await wait(50);
    globalThis.document = { hidden: true };
    state.tokens.length = 0;
    await wait(1100);
    delete globalThis.document;
    assert.ok(state.tokens.length && state.tokens.every((one) => one.endsWith('false')));
    http.send({ command: 'gripper', open: true });
    await wait(50);
    assert.equal(state.given, 1, 'the token is still there');
  }),
  'while the arm moves the page gives signs, also when nobody looks and answers are slow or lost': () => robot({ next: true }, async ({ http, state }) => {
    http.send({ command: 'home' });
    await wait(50);
    assert.equal(state.haltAfter, 10);
    state.isMoving = true;
    await wait(1100);
    globalThis.document = { hidden: true };
    state.signs = [];
    state.delays['/position'] = 2400;
    await wait(5000);
    state.lost = true;
    await wait(2500);
    state.lost = false;
    state.delays['/position'] = 0;
    await wait(2100);
    delete globalThis.document;
    const gaps = state.signs.slice(1).map((at, index) => at - state.signs[index]);
    assert.ok(gaps.length > 4 && Math.max(...gaps) < 5000, `longest silence ${Math.round(Math.max(...gaps))} ms`);
  }),
  'a page that was asleep says why the arm stands': () => robot({ next: true }, async ({ http, state }) => {
    http.send({ command: 'home' });
    state.isMoving = true;
    await wait(1100);
    const now = Date.now;
    Date.now = () => now() + 11000;
    state.isMoving = false;
    await wait(1100);
    Date.now = now;
    assert.match(state.arm.text, /no connection for more than 10 seconds/);
  }),
  'the screen stays on during a movement': async () => {
    const locks = [];
    Object.defineProperty(globalThis, 'navigator', { configurable: true, value: { wakeLock: { request: async () => { const lock = { isOn: true, release() { this.isOn = false; } }; locks.push(lock); return lock; } } } });
    await robot({ next: true }, async ({ http, state }) => {
      http.send({ command: 'home' });
      state.isMoving = true;
      await wait(1100);
      assert.deepEqual(locks.map(({ isOn }) => isOn), [true]);
      state.isMoving = false;
      await wait(1000);
      assert.deepEqual(locks.map(({ isOn }) => isOn), [false]);
    });
    delete globalThis.navigator;
  },
  'limits come from the robot, if it has them': async () => {
    await robot({ next: true }, async ({ state }) => assert.deepEqual(state.arm.limits, { j1: { min: -170, max: 160 }, j4: { min: -90, max: 80 } }));
    await robot({}, async ({ state }) => assert.deepEqual([state.arm.limits, state.arm.needsRelease], [null, false]));
  },
};
let failed = 0;
for (const [name, check] of Object.entries(checks)) {
  try { await check(); console.log(`ok    ${name}`); } catch (error) { failed++; console.log(`FAILS ${name}: ${error.message.split('\n')[0]}`); }
}
process.exit(failed ? 1 : 0);
