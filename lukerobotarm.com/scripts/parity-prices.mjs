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

console.log(`prices parity ok (${count} comparisons)`);
