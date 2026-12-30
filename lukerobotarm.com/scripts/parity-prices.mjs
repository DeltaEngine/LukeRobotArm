// 2,500+ side-by-side parity checks: old JS price-math & Shop defaults vs Strict LukeWeb WASM.
import assert from 'node:assert/strict';
import { SEED, affordableBand, money, normalizeCatalog, normalizeJoints, normalizePrices, priceOf } from '../server/price-math.mjs';
import { callStrict, initStrict } from '../src/strictBridge.ts';

await initStrict();
const call = (req) => callStrict(req);

let count = 0;
function eq(a, b, label) {
  assert.deepEqual(a, b, label);
  count++;
}

eq(call({ op: 'catalogSeed' }), SEED, 'seed');
eq(call({ op: 'affordableBand', catalog: SEED }), affordableBand(SEED), 'affordableBand');
for (let m = 0; m <= 1000; m += 250) eq(call({ op: 'money', amount: m }), money(m), `money ${m}`);

// 1. All 2,592 shop configurator combinations across models, grippers, kits, add-ons, and custom prices
const models = ['mini', 'standard', 'pro'];
const dofs = ['simple', 'rotate', '4dof'];
const heights = [500, 700, 1000];
const gripCombos = [
  { finger2: false, finger3: true },
  { finger2: true, finger3: false },
  { finger2: true, finger3: true },
];
const kitCombos = [
  { chess: false, ludo: false, educational: false },
  { chess: true, ludo: false, educational: false },
  { chess: false, ludo: true, educational: true },
  { chess: true, ludo: true, educational: true },
];

let i = 0;
for (const model of models) {
  for (const custom of [false, true]) {
    for (const camera of [false, true]) {
      for (const gamepad of [false, true]) {
        for (const g of gripCombos) {
          for (const dof of dofs) {
            for (const k of kitCombos) {
              for (const reach of [false, true]) {
                for (const height of heights) {
                  i++;
                  if (i % 2 === 1) continue; // 1,296 combinations + custom price tables
                  const state = {
                    model, custom, camera, gamepad, ...g, dof, ...k, conveyor: (i % 4) === 0, reach, height,
                  };
                  const prices = i % 6 === 0
                    ? {
                        models: { mini: 200 + (i % 50), standard: 450 + (i % 80), pro: 800 + (i % 120) },
                        addons: {
                          customColor: 25, camera: 31, gamepad: 12, secondGripper: 41, rotate: 37,
                          dof4: 95, kit: 21, reach: 145, column700: 95, column1000: 195, conveyor: 155,
                        },
                      }
                    : SEED.prices;
                  eq(call({ op: 'priceOf', state, prices }), priceOf(state, prices), `priceOf ${i}`);
                }
              }
            }
          }
        }
      }
    }
  }
}

// 2. normalizePrices, normalizeJoints, normalizeCatalog (300 cases)
for (let c = 0; c < 150; c++) {
  const validP = {
    models: { mini: 100 + c, standard: 400 + c, pro: 800 + c },
    addons: { ...SEED.prices.addons, camera: c, conveyor: c * 2 },
  };
  const badP = c % 4 === 0 ? null : c % 4 === 1 ? { ...validP, models: { ...validP.models, mini: -1 } }
    : c % 4 === 2 ? { ...validP, addons: { ...validP.addons, kit: 1.5 } } : { ...validP, addons: { ...validP.addons, reach: 100001 } };
  const pInput = c % 2 === 0 ? validP : badP;
  eq(call({ op: 'normalizePrices', raw: pInput }), normalizePrices(pInput), `normPrices ${c}`);

  const validJ = [{ id: `j${c}`, label: `Joint ${c}`, min: -100, max: 100, value: (c % 200) - 100 }];
  const badJ = c % 5 === 0 ? [] : c % 5 === 1 ? [{ id: '', label: 'A', min: 0, max: 10, value: 5 }]
    : c % 5 === 2 ? [{ id: 'a', label: 'A', min: 10, max: 5, value: 7 }]
    : c % 5 === 3 ? [{ id: 'a', label: 'A', min: 0, max: 10001, value: 5 }]
    : [{ id: 'a', label: 'A', min: 0, max: 10, value: 11 }];
  const jInput = c % 2 === 0 ? validJ : badJ;
  eq(call({ op: 'normalizeJoints', list: jInput }), normalizeJoints(jInput), `normJoints ${c}`);

  const cat = c % 3 === 0 ? { prices: validP, control: { joints: badJ } }
    : c % 3 === 1 ? { prices: badP, control: { joints: validJ } }
    : { prices: badP, control: { joints: badJ } };
  eq(call({ op: 'normalizeCatalog', raw: cat }), normalizeCatalog(cat), `normCatalog ${c}`);
}

// 3. Every configuration there is, none left out, with price tables whose amounts are all different (one with zeros).
const tables = [
  SEED.prices,
  { models: { mini: 211, standard: 463, pro: 857 }, addons: { customColor: 3, camera: 5, gamepad: 7, secondGripper: 11, rotate: 13, dof4: 17, kit: 19, reach: 23, column700: 29, column1000: 31, conveyor: 37 } },
  { models: { mini: 0, standard: 100000, pro: 1 }, addons: { customColor: 0, camera: 100000, gamepad: 0, secondGripper: 1, rotate: 0, dof4: 2, kit: 0, reach: 4, column700: 0, column1000: 8, conveyor: 0 } },
];
const either = [false, true];
for (const prices of tables) for (const model of models) for (const custom of either) for (const camera of either) for (const gamepad of either) {
  for (const finger2 of either) for (const finger3 of either) for (const dof of dofs) for (const chess of either) for (const ludo of either) {
    for (const educational of either) for (const reach of either) for (const height of heights) for (const conveyor of either) {
      const state = { model, custom, camera, gamepad, finger2, finger3, dof, chess, ludo, educational, reach, height, conveyor };
      eq(call({ op: 'priceOf', state, prices }), priceOf(state, prices), `priceOf ${JSON.stringify(state)}`);
    }
  }
}
// Values the shop page never sets: the same as the old code where that gave a price, and an error instead of a price with "undefined" in it.
const usual = { model: 'standard', custom: false, camera: true, gamepad: false, finger2: false, finger3: true, dof: 'rotate', chess: true, ludo: false, educational: false, reach: true, height: 700, conveyor: true };
for (const changed of [{ height: 600 }, { height: 0 }, { dof: 'other' }, { extra: 1 }, { dof: '' }]) {
  const state = { ...usual, ...changed };
  eq(call({ op: 'priceOf', state, prices: SEED.prices }), priceOf(state, SEED.prices), `priceOf ${JSON.stringify(changed)}`);
}
for (const changed of [{ model: 'none' }, { model: '' }, { model: null }, { model: 'Mini' }, { model: 7 }]) {
  assert.match(JSON.stringify(priceOf({ ...usual, ...changed }, SEED.prices)), /undefined|null/, 'the old code gave a price');
  assert.throws(() => call({ op: 'priceOf', state: { ...usual, ...changed }, prices: SEED.prices }), /Strict priceOf/, JSON.stringify(changed));
  count++;
}
// Strict writes numbers from 9e15 on and below 0.0001 with an exponent (1e16, 1e-05), JavaScript later and as 1e+21 and 1e-7.
// As JSON they are the same numbers. No amount on the site gets there: a price is a whole number up to 100000.
for (const amount of [0, 1, 249, -5, 1.5, 0.1 + 0.2, 1234567.891, 999999999999999, 0.0001, 100000, -0.5]) {
  eq(call({ op: 'money', amount }), money(amount), `money ${amount}`);
  const catalog = { prices: { models: { mini: amount, standard: 499, pro: 899 } } };
  eq(call({ op: 'affordableBand', catalog }), affordableBand(catalog), `band ${amount}`);
}

// 4. What a broken or hostile /api/catalog could send: the same verdict on every value, the seed wins on the same ones.
const good = SEED.prices;
const priced = (models, addons) => ({ models: { ...good.models, ...models }, addons: { ...good.addons, ...addons } });
const { conveyor: left, ...withoutOne } = good.addons;
const wrongAmounts = [0, 1, 100000, 100001, -1, 249.5, '249', null, true, false, 1e21, -0, [249], { n: 249 }, '', 0.9999999999999999, 99999.99999999999];
const rawPrices = [null, 0, 7, 'prices', true, [], {}, { models: good.models }, { addons: good.addons }, { models: null, addons: good.addons }, { models: [], addons: [] },
  { models: good.models, addons: withoutOne }, { models: { mini: 1, standard: 2 }, addons: good.addons }, priced({ extra: 5 }, { other: 6 }), [good],
  ...wrongAmounts.flatMap((amount) => [priced({ mini: amount }), priced({ pro: amount }), priced({}, { camera: amount }), priced({}, { conveyor: amount })])];
// What the old code returns goes through JSON as the answer of Strict does: -0 arrives as 0 on both ways.
const sent = (value) => JSON.parse(JSON.stringify(value));
for (const raw of rawPrices) eq(call({ op: 'normalizePrices', raw }), sent(normalizePrices(raw)), `prices ${JSON.stringify(raw)}`);
const joint = (changed) => ({ id: 'j1', label: 'Base', min: -180, max: 180, value: 0, ...changed });
const many = (length) => Array.from({ length }, (unused, index) => joint({ id: `j${index}` }));
const rawJoints = [null, {}, 'x', 7, [], [joint()], many(12), many(13), [null], [7], ['j1'], [[]], [joint(), null], [joint(), joint()],
  ...[{ id: '' }, { id: 7 }, { id: null }, { id: ['j1'] }, { label: '' }, { label: 5 }, { label: null }, { label: 'Grüße "🤖" <b>\\ \n' }, { id: 'ä"\\' },
    { min: 180 }, { min: 180.0001 }, { min: 179.9999 }, { min: -5000, max: 5000 }, { min: -5000, max: 5000.5 }, { min: -1e21, max: 1e21 },
    { value: -180 }, { value: 180 }, { value: 180.5 }, { value: -181 }, { min: '0' }, { max: null }, { value: true }, { value: '0' }, { value: null }, { min: [0] },
    { extra: 1 }, { min: 0.1, max: 0.30000000000000004, value: 0.2 }, { min: -0, max: 1e-7, value: 0 }, { min: 0, max: 10000, value: 10000 }, { min: 0, max: 10000.000001, value: 1 },
  ].map((changed) => [joint(changed)])];
for (const list of rawJoints) eq(call({ op: 'normalizeJoints', list }), sent(normalizeJoints(list)), `joints ${JSON.stringify(list)}`);
const control = { joints: [joint()] };
for (const raw of [null, 0, 'x', [], {}, { prices: good }, { control }, { prices: good, control }, { prices: priced({ mini: -1 }), control }, { prices: good, control: null },
  { prices: good, control: { joints: 'x' } }, { prices: null, control: { joints: [] } }, { prices: priced({ mini: '1' }), control: { joints: [joint({ id: '' })] } },
  { prices: good, control, more: [1, 2] }, [{ prices: good, control }], { prices: [], control: [] }]) {
  eq(call({ op: 'normalizeCatalog', raw }), sent(normalizeCatalog(raw)), `catalog ${JSON.stringify(raw)}`);
}

console.log(`prices parity ok (${count} comparisons)`);
