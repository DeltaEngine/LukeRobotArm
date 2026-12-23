// A stop always wins: `npm run stop-check`. A robot in memory with slow and lost answers, no network.
import assert from 'node:assert/strict';

const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
const isStop = (motion) => motion.description === 'Stop';
const { openHttp } = await import(new URL(process.argv[2] ?? '../src/robotHttp.ts', import.meta.url));

/** `delays` in ms per path, `lost` drops requests, `refuse` answers 400. Commands take effect when they arrive. */
async function robot({ delays = {}, arrives = 0, refuse = () => false }, use) {
  const taken = [];
  const state = { lost: false, delays };
  globalThis.fetch = async (url, { body, signal }) => {
    const path = url.replace('/robot', '');
    const motion = body ? JSON.parse(body) : null;
    const answer = (status, value) => new Response(JSON.stringify(value), { status });
    if (state.lost) throw new TypeError('lost');
    if (motion) {
      if (!isStop(motion)) await wait(arrives);
      if (refuse(motion)) return answer(400, { error: 'refused' });
      taken.push({ motion, at: performance.now() });
    }
    await wait(state.delays[path] ?? 0);
    signal?.throwIfAborted();
    if (path === '/parameters') return answer(200, { movableZDistance: 420 });
    return answer(200, motion ? { motions: 1, description: '' } : {
      cartesian_mm: { x: 300, y: 0, z: 100 }, column_height_mm: 185,
      motors: [{ name: 'Base', angle: 20 }, { name: 'Hand rotation', angle: 5 }, { name: 'Gripper', percent: 40 }],
    });
  };
  const lines = [];
  const http = openHttp({ up() {}, down() {}, log: (line) => lines.push(line) });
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
};
let failed = 0;
for (const [name, check] of Object.entries(checks)) {
  try { await check(); console.log(`ok    ${name}`); } catch (error) { failed++; console.log(`FAILS ${name}: ${error.message.split('\n')[0]}`); }
}
process.exit(failed ? 1 : 0);
