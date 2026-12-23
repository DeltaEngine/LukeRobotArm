// The page and the robot keep the same contract: `npm run contract-check`. Plays Contract/Robot.json to the page, no network.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';

const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
const contract = JSON.parse(readFileSync(new URL('../../Contract/Robot.json', import.meta.url), 'utf8'));
const { openHttp } = await import(new URL('../src/robotHttp.ts', import.meta.url));
const { discoverRobot } = await import(new URL('../src/discovery.ts', import.meta.url));
const state = (given) => contract.states.find((one) => one.given === given).exchanges;
const all = contract.states.flatMap((one) => one.exchanges);
const same = (a, b) => { try { assert.deepEqual(a, b); return true; } catch { return false; } };
const answerOf = (given, path, isFine = true) => state(given).find((one) => one.path === path && (one.status < 400) === isFine).answer;

/** The page in one state of the robot. What this state does not name is answered like a robot that is ready. */
async function page(given, use) {
  const asked = [], strange = [], shown = {};
  let token = '';
  globalThis.fetch = async (url, { method, body, headers }) => {
    const path = url.replace('/robot', '');
    if (method === 'POST' && path !== '/connect' && path !== '/stop') assert.equal(headers.Authorization, `Bearer ${token}`);
    const sent = body && JSON.parse(body);
    const fits = (one) => one.method === method && one.path === path && (method === 'GET' || same(one.body, sent));
    const refusal = method === 'POST' && state(given).find((one) => one.path === path && one.status >= 400 && given !== 'ready');
    const found = refusal || state(given).find(fits) || state('ready').find(fits) || all.find(fits);
    if (path === '/connect') token = found.answer.token;
    else if (method === 'POST' && path !== '/disconnect') asked.push(sent ?? path);
    if (!found) strange.push(`${method} ${path} ${body ?? ''}`);
    return new Response(JSON.stringify(found?.answer ?? { error: 'Not in the contract' }), { status: found?.status ?? 404 });
  };
  const http = openHttp({ up() { shown.isUp = true; }, down() {}, log() {}, arm: (arm) => { shown.arm = arm; } });
  await wait(50);
  try { await use({ shown, asked, send: async (payload) => { http.send(payload); await wait(30); } }); } finally { http.close(); }
  assert.deepEqual(strange, [], 'the page asks for something the contract does not have');
}

const checks = {
  'the robot is found by its identity': async () => {
    const identity = answerOf('ready', '/.well-known/luke');
    globalThis.fetch = async (url) => {
      assert.equal(new URL(url).pathname, '/.well-known/luke');
      return new Response(JSON.stringify(identity));
    };
    assert.deepEqual(await discoverRobot(new AbortController().signal), identity);
    assert.equal(identity.api, contract.api);
  },
  'every command of the page is in the contract, and the page sends all of them': () => page('ready', async ({ shown, asked, send }) => {
    assert.ok(shown.isUp && !shown.arm.needsRelease && !shown.arm.text);
    const { j1, j2, j3 } = answerOf('ready', '/parameters').jointLimits;
    assert.deepEqual(shown.arm.limits, { j1, j2, j4: j3 });
    await send({ command: 'set_joints', joints: { j1: 20, j2: 10, j3: 50, j4: 5, j5: 40 } });
    await send({ command: 'gripper', open: true });
    await send({ command: 'gripper', open: false });
    await send({ command: 'home' });
    for (const direction of ['forward', 'back', 'left', 'right', 'up', 'down']) await send({ command: 'move', direction });
    assert.deepEqual(asked, state('ready').filter((one) => one.method === 'POST' && one.status === 200).map((one) => one.body));
    await send({ command: 'stop' });
    await send({ command: 'release' });
    assert.deepEqual(asked.slice(-2), ['/stop', '/release']);
  }),
  'while it starts there is nothing to release': () => page('starting', async ({ shown }) =>
    assert.deepEqual(shown.arm, { needsRelease: false, text: '', limits: null })),
  'somebody else is connected: it is shown, and no command goes out': () => page('nobody is connected', async ({ shown, asked, send }) => {
    await send({ command: 'gripper', open: true });
    const { error } = answerOf('nobody is connected', '/connect', false);
    assert.deepEqual([shown.arm.text, asked], [error, []]);
    await send({ command: 'stop' });
    assert.deepEqual(asked, ['/stop']);
  }),
  'stopped: release is offered, a refusal is shown': () => page('stopped', async ({ shown, send }) => {
    assert.ok(shown.arm.needsRelease && shown.arm.text);
    await send({ command: 'home' });
    assert.equal(shown.arm.text, answerOf('stopped', '/move', false).error);
  }),
};
for (const given of ['waiting after a restart', 'column stalled'])
  checks[`${given}: what the robot asks for is shown`] = () => page(given, async ({ shown }) =>
    assert.deepEqual([shown.arm.needsRelease, shown.arm.text], [true, answerOf(given, '/status').errors.join('\n')]));

let failed = 0;
for (const [name, check] of Object.entries(checks)) {
  try { await check(); console.log(`ok    ${name}`); } catch (error) { failed++; console.log(`FAILS ${name}: ${error.message}`); }
}
process.exit(failed ? 1 : 0);
