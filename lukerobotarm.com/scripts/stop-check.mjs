// A stop always wins: `npm run stop-check`. A robot in memory with slow and lost answers, no network.
import assert from 'node:assert/strict';

const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
const isStop = (motion) => motion.description === 'Stop';
const { openHttp, stops, isStop: isStopCommand, needsRelease } = await import(new URL(process.argv[2] ?? '../src/robotHttp.ts', import.meta.url));
const { initStrict, swapStrict, callStrict } = await import(new URL('../src/strictBridge.ts', import.meta.url));
await initStrict();

/** Runs `use` with another runtime in place of the WASM, null is none. `use` gets the real one. */
async function withStrict(runtime, use) {
  const real = swapStrict(runtime);
  try { return await use(real); } finally { swapStrict(real); }
}
/** The real WASM, only the answer to `toMotion` is `answer`. */
const wrongMotion = (real, answer) => (line) => (JSON.parse(line).op === 'toMotion' ? answer : real(line));
const COMMANDS = [
  { command: 'home' }, { command: 'reset' }, { command: 'gripper', open: true }, { command: 'move', direction: 'up' },
  { command: 'set_joints', joints: { j1: 1, j2: 2, j3: 3, j4: 4, j5: 5 } }, { command: 'play', sequence: [{ type: 'grip', percent: 1 }] },
];
const HAND_STOP = [{ type: 'joints', j3: 5 }];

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
  'without the WASM the stop goes out with the last angles, and no command does': () => withStrict(null, () => robot({}, async ({ http, taken, lines }) => {
    assert.ok(http.isUp() && http.takes({ command: 'stop' }), 'a robot that answers counts as lost, a Stop from the failure message would wait forever');
    for (const command of COMMANDS) http.send(command);
    await wait(100);
    assert.equal(taken.length, 0, `sent without the WASM: ${JSON.stringify(last(taken))}`);
    assert.equal(lines.filter((line) => line.includes('is not loaded')).length, 1 + COMMANDS.length, lines.join('\n'));
    const clicked = performance.now();
    http.send({ command: 'stop' });
    await wait(100);
    assert.deepEqual(taken.map(({ motion }) => motion.commands), [HAND_STOP]);
    assert.ok(taken[0].at - clicked < 50);
  })),
  'without the WASM a robot with /stop gets it, and the release works': () => withStrict(null, () => robot({ next: true }, async ({ http, state }) => {
    http.send({ command: 'stop' });
    await wait(50);
    assert.ok(state.stopped);
    http.send({ command: 'release' });
    await wait(50);
    assert.deepEqual([state.stopped, state.paths], [false, ['/stop', '/connect', '/release']]);
  })),
  'a WASM that throws or answers nothing: the stop goes out, no command does': async () => {
    const broken = [() => { throw new Error('unreachable'); }, () => '', () => 'Error: InvalidNumber', () => '{"cut', () => '{"error":"KeyNotFound"}'];
    for (const runtime of broken) {
      await withStrict(runtime, () => robot({}, async ({ http, taken }) => {
        for (const command of COMMANDS) http.send(command);
        await wait(100);
        assert.equal(taken.length, 0, `${runtime}: sent ${JSON.stringify(last(taken))}`);
        http.send({ command: 'stop' });
        await wait(100);
        assert.deepEqual(taken.map(({ motion }) => motion.commands), [HAND_STOP], String(runtime));
      }));
    }
  },
  'a WASM that fails while the arm moves: the stop goes out at once, never asking it': () => robot({ next: true }, async ({ http, state }) => {
    http.send({ command: 'home' });
    state.isMoving = true;
    await wait(1100);
    let asked = 0;
    await withStrict(() => { asked++; throw new Error('unreachable'); }, async () => {
      http.send({ command: 'stop' });
      const before = asked;
      await wait(20);
      assert.ok(state.stopped, 'no stop within 20 ms');
      assert.equal(before, 0, 'the stop asked the WASM before it was sent');
    });
  }),
  'a WASM that fails during use: the robot is not called lost, Stop and Release are taken and offered': () => robot({ next: true }, async ({ http, state, taken }) => {
    assert.ok(http.isUp(), 'not connected');
    await withStrict(() => { throw new Error('unreachable'); }, async () => {
      await wait(2300);
      assert.equal(state.downs, 0, 'the robot answers, yet the page calls it lost');
      assert.ok(http.takes({ command: 'stop' }) && http.takes({ command: 'release' }), 'Stop or Release is not taken');
      http.send({ command: 'stop' });
      await wait(1200);
      assert.ok(state.stopped, 'no stop');
      assert.equal(state.arm.needsRelease, true, 'Release is not offered');
      assert.match(state.arm.text, /only Stop and Release work/);
      http.send({ command: 'release' });
      await wait(1200);
      assert.deepEqual([state.stopped, state.arm.needsRelease], [false, false], 'the release did not arrive or is still offered');
      for (const command of COMMANDS) http.send(command);
      await wait(100);
      assert.equal(taken.length, 0, `sent with a failed WASM: ${JSON.stringify(last(taken))}`);
    });
  }),
  'a wrong answer of the WASM never becomes a command': async () => {
    const wrong = ['', 'null', '7', '"home"', '[]', '{}', '{"ok":true}', '{"ok":true,"motion":null}', '{"ok":true,"motion":0}',
      '{"ok":true,"motion":"abc"}', '{"ok":true,"motion":[]}', '{"ok":true,"motion":{}}', '{"ok":true,"motion":{"commands":null}}',
      '{"ok":"yes","motion":{"commands":[]}}', '{"ok":false,"motion":{"commands":[{"type":"grip","percent":1}]}}'];
    for (const answer of wrong) {
      await initStrict();
      await withStrict(null, (real) => withStrict(wrongMotion(real, answer), () => robot({}, async ({ http, taken, lines }) => {
        assert.ok(http.isUp(), 'the robot is not up');
        for (const command of COMMANDS) http.send(command);
        await wait(100);
        assert.equal(taken.length, 0, `${answer}: sent ${JSON.stringify(last(taken))}`);
        assert.equal(lines.filter((line) => line.startsWith('⚠️')).length, COMMANDS.length, `${answer}: ${lines.join('\n')}`);
      })));
    }
  },
  'a command from before the WASM was there does not run when it arrives': async () => {
    const real = swapStrict(null);
    try {
      await robot({}, async ({ http, taken }) => {
        http.send({ command: 'home' });
        http.send({ command: 'gripper', open: true });
        await wait(50);
        swapStrict(real);
        await wait(1200);
        assert.ok(http.isUp(), 'the robot is not up with the WASM');
        assert.equal(taken.length, 0, `ran late: ${JSON.stringify(last(taken))}`);
        http.send({ command: 'gripper', open: true });
        await wait(100);
        assert.deepEqual(taken.map(({ motion }) => motion.commands), [[{ type: 'grip', percent: 100 }]]);
      });
    } finally { swapStrict(real); }
  },
  'values that are missing or of the wrong kind never become a command': () => robot({}, async ({ http, taken, lines }) => {
    const wrong = [null, 7, 'stop it', [], {}, { command: null }, { command: 'gripper' }, { command: 'gripper', open: 1 }, { command: 'gripper', open: 'false' },
      { command: 'set_joints' }, { command: 'set_joints', joints: {} }, { command: 'set_joints', joints: { j1: 1, j2: 2, j3: 3, j4: 4 } },
      { command: 'set_joints', joints: { j1: null, j2: 2, j3: 3, j4: 4, j5: 5 } }, { command: 'set_joints', joints: { j1: '1', j2: 2, j3: 3, j4: 4, j5: 5 } },
      { command: 'set_joints', joints: { j1: NaN, j2: Infinity, j3: 3, j4: 4, j5: 5 } }, { command: 'move' }, { command: 'move', direction: 'sideways' },
      { command: 'move', direction: null }, { command: 'play' }, { command: 'play', sequence: null }, { command: 'play', sequence: 0 },
      { command: 'play', sequence: 'abc' }, { command: 'play', sequence: {} }, { command: 'fly' }, { commands: null, mode: '' }];
    for (const payload of wrong) http.send(payload);
    await wait(300);
    assert.equal(taken.length, 0, `sent ${JSON.stringify(last(taken))}`);
    assert.equal(lines.filter((line) => line.startsWith('⚠️')).length, wrong.length, lines.join('\n'));
  }),
  'an answer of the robot without numbers never becomes a command': async () => {
    const answers = { '/parameters': [{}, { movableZDistance: null }, { movableZDistance: '420' }], '/position': [{}, { motors: [] }, { cartesian_mm: { x: 1, y: null, z: 3 } }] };
    for (const [path, list] of Object.entries(answers)) {
      for (const value of list) {
        await robot({}, async ({ http, taken }) => {
          const fetching = globalThis.fetch;
          globalThis.fetch = async (url, options) => (url.endsWith(path) ? new Response(JSON.stringify(value)) : fetching(url, options));
          for (const command of COMMANDS.slice(0, 5)) if (command.command !== 'gripper') http.send(command);
          await wait(100);
          const needs = path === '/parameters' ? ['Home', 'Joint pose'] : ['Home', 'Move up'];
          const sent = taken.map(({ motion }) => motion.description).filter((description) => needs.includes(description));
          // A robot that names no motors has none to turn home: only the column goes to the middle.
          assert.deepEqual(sent, path === '/position' && value.motors ? ['Home', 'Home'] : [], `${path} ${JSON.stringify(value)}`);
        });
      }
    }
  },
  'the stop of the page and the one in Strict are the same': () => {
    const motors = (...list) => ({ motors: list });
    const positions = [null, {}, { motors: null }, { motors: 'none' }, { motors: {} }, motors(), motors(null, 7, 'Base', []),
      motors({ name: 'Base', angle: 20 }), motors({ name: 'Hand rotation', angle: 5 }), motors({ name: 'Wrist roll', angle: -7.25 }),
      motors({ name: 'Hand pitch', angle: 1 }, { name: 'Gripper rotation', angle: 2 }), motors({ name: 'Wrist yaw', angle: 3 }, { name: 'Wrist pitch', angle: 4 }),
      motors({ name: 'Hand rotation', angle: 1 }, { name: 'Wrist roll', angle: 2 }), motors({ name: 'Hand rotation' }, { name: 'Hand pitch', angle: 0 }),
      motors({ name: 'Hand rotation', angle: null }), motors({ name: 'Hand rotation', angle: '5' }), motors({ name: 'Hand rotation', angle: true }),
      motors({ name: 'Hand rotation', angle: [5] }), motors({ name: 'hand rotation', angle: 5 }), motors({ name: 'Gripper', percent: 0 }),
      motors({ name: 'Gripper', percent: 100 }, { name: 'Gripper', percent: 1 }), motors({ name: 'Gripper' }, { name: 'Gripper', percent: 1 }),
      motors({ name: 'Gripper', percent: null }), motors({ name: 'Gripper', percent: '40' }), motors({ name: 'Gripper', angle: 3 }),
      motors({ name: 'Wrist yaw', angle: -1 }, { name: 'Gripper', percent: -1 }), motors({ name: 'Hand pitch', angle: 0 }, { name: 'Gripper', percent: 0 }),
      motors({ name: 'Hand rotation', angle: 1e21 }, { name: 'Gripper', percent: 1e-7 }), motors({ name: 'Hand rotation', angle: -0.1 }, { name: 'Gripper', percent: 33.3 })];
    for (const position of positions) {
      const page = stops(position);
      assert.deepEqual(callStrict({ op: 'stops', position }), page, JSON.stringify(position));
      assert.ok(page.length && page.every(({ mode, commands }) => mode === 'replace' && commands.length === 1), JSON.stringify(position));
      assert.ok(Object.values(page[0].commands[0]).slice(1).every(Number.isFinite), JSON.stringify(page));
    }
    const payloads = [{ command: 'stop' }, { command: 'move', direction: 'stop' }, { command: 'STOP' }, { command: ' stop' }, { command: ['stop'] },
      { command: 'move' }, { command: 'move', direction: null }, { command: 'home', direction: 'stop' }, { direction: 'stop' }, {}, { command: null }];
    for (const payload of payloads) assert.equal(callStrict({ op: 'isStop', payload }), isStopCommand(payload), JSON.stringify(payload));
    assert.ok(!isStopCommand(null) && !isStopCommand('stop') && isStopCommand({ command: 'stop', extra: 1 }));
    const statuses = [{}, { stopped: true }, { stopped: false }, { release_needed: true }, { release_needed: false, stopped: true },
      { release_needed: true, stopped: false }, { release_needed: null, stopped: true }, { release_needed: 'false', stopped: true },
      { stopped: 'true' }, { stopped: 1 }, { stopped: null }, { release_needed: 'true' }, { release_needed: 1 }, { release_needed: 0, stopped: true }];
    for (const status of statuses) {
      const strict = callStrict({ op: 'status', status, refusal: '', hasToken: false, givenToken: false }).needsRelease;
      assert.equal(needsRelease(status), strict, JSON.stringify(status));
    }
    assert.ok(needsRelease({ stopped: true }) && !needsRelease({}) && !needsRelease(null));
  },
  'limits come from the robot, if it has them': async () => {
    await robot({ next: true }, async ({ state }) => assert.deepEqual(state.arm.limits, { j1: { min: -170, max: 160 }, j4: { min: -90, max: 80 } }));
    await robot({}, async ({ state }) => assert.deepEqual([state.arm.limits, state.arm.needsRelease], [null, false]));
  },
};
let failed = 0;
// CHECK=<part of a name> runs only those and shows the whole failure.
const only = process.env.CHECK;
for (const [name, check] of Object.entries(checks)) {
  if (only && !name.includes(only)) continue;
  try { await check(); console.log(`ok    ${name}`); } catch (error) { failed++; console.log(`FAILS ${name}: ${only ? error.message : error.message.split('\n')[0]}`); }
}
process.exit(failed ? 1 : 0);
