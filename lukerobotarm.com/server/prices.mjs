/**
 * GET /api/catalog — prices + connect-page joint limits.
 * Database Luke on LUKE_MONGO_URL (same host style as towersgame: AiDatabases).
 * Collections: prices (_id shop), control (_id joints).
 * No URL, or Mongo down: seed in price-math.mjs. First successful connect inserts
 * the seed only when the doc is missing; later edits in Mongo win over the file.
 * A database that is slow, hangs or is gone holds up nobody for more than LOOK_MS, and after that nobody for 30s: the
 * last prices (or the seed) are answered until the next look.
 * Ceiling: 30s in-process cache. Upgrade: drop it when there is an admin write route.
 */
import { MongoClient } from 'mongodb';
import { readFileSync, renameSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { SEED, normalizeJoints, normalizePrices, selfCheck } from './price-math.mjs';

const TTL_MS = 30_000;
const LOOK_MS = 2_000;
let client;
let cached = null;
let lookedAt = -Infinity;
let looking = null;

function loadDotEnv() {
  const files = [
    join(dirname(fileURLToPath(import.meta.url)), '../.env'),
    join(process.cwd(), '.env'),
  ];
  for (const file of files) {
    let text;
    try {
      text = readFileSync(file, 'utf8');
    } catch {
      continue;
    }
    if (text.charCodeAt(0) === 0xfeff) text = text.slice(1);
    for (const line of text.split(/\r?\n/)) {
      const t = line.trim();
      if (!t || t.startsWith('#')) continue;
      const body = t.startsWith('export ') ? t.slice(7).trim() : t;
      const i = body.indexOf('=');
      if (i < 1) continue;
      const k = body.slice(0, i).trim();
      let v = body.slice(i + 1).trim();
      if ((v.startsWith('"') && v.endsWith('"')) || (v.startsWith("'") && v.endsWith("'"))) v = v.slice(1, -1);
      if (!process.env[k]) process.env[k] = v;
    }
  }
}

async function mongoCatalog() {
  const url = process.env.LUKE_MONGO_URL;
  if (!url) return null;
  if (!client) client = new MongoClient(url, { serverSelectionTimeoutMS: 800 });
  await client.connect();
  const db = client.db();
  const pricesCol = db.collection('prices');
  const controlCol = db.collection('control');
  await pricesCol.updateOne(
    { _id: 'shop' },
    { $setOnInsert: { models: SEED.prices.models, addons: SEED.prices.addons } },
    { upsert: true },
  );
  await controlCol.updateOne(
    { _id: 'joints' },
    { $setOnInsert: { joints: SEED.control.joints } },
    { upsert: true },
  );
  const [priceDoc, controlDoc] = await Promise.all([
    pricesCol.findOne({ _id: 'shop' }),
    controlCol.findOne({ _id: 'joints' }),
  ]);
  const prices = normalizePrices(priceDoc) || SEED.prices;
  const joints = normalizeJoints(controlDoc?.joints) || SEED.control.joints;
  return { prices, control: { joints } };
}

// The driver has no limit for a database that greets and then says nothing.
async function look() {
  let timer;
  const late = new Promise((_, fail) => { timer = setTimeout(() => fail(new Error(`no answer within ${LOOK_MS} ms`)), LOOK_MS); });
  try {
    cached = (await Promise.race([mongoCatalog(), late])) ?? cached;
  } catch (err) {
    console.error('[catalog]', err instanceof Error ? err.message : err);
    client?.close().catch(() => {});
    client = undefined;
  }
  clearTimeout(timer);
  lookedAt = performance.now();
  looking = null;
}

export async function readCatalog() {
  if (performance.now() - lookedAt >= TTL_MS) await (looking ??= look());
  return cached ? { catalog: cached, source: 'mongo' } : { catalog: SEED, source: 'seed' };
}

export function isCatalogApi(url) {
  const path = (url || '/').split('?')[0];
  return path === '/api/catalog' || path.endsWith('/api/catalog');
}

export async function handleCatalogRequest(req) {
  if (req?.method === 'OPTIONS') return { status: 204, json: null };
  if (req?.method && req.method !== 'GET') return { status: 405, json: { error: 'GET only' } };
  const body = await readCatalog();
  return { status: 200, json: body };
}

const direct = process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href;

if (direct && process.argv.includes('--self-check')) {
  selfCheck();
  console.log('prices self-check ok');
  process.exit(0);
}

if (direct && process.argv.includes('--catalog-json')) {
  loadDotEnv();
  const out = await readCatalog();
  process.stdout.write(`${JSON.stringify(out)}\n`);
  if (client) await client.close();
  process.exit(0);
}

// For LukeChat.exe, which does not wait for this program: the file is there whole or not at all, and then it is done.
if (direct && process.argv.includes('--catalog-file')) {
  loadDotEnv();
  const file = process.argv[process.argv.indexOf('--catalog-file') + 1];
  const out = await readCatalog();
  writeFileSync(`${file}.part`, JSON.stringify(out));
  renameSync(`${file}.part`, file);
  if (client) await client.close();
  process.exit(0);
}

if (direct && process.argv.includes('--seed')) {
  loadDotEnv();
  const { catalog, source } = await readCatalog();
  const m = catalog.prices.models;
  console.log(`catalog source=${source} mini=${m.mini} standard=${m.standard} pro=${m.pro} joints=${catalog.control.joints.length}`);
  if (client) await client.close();
  process.exit(source === 'mongo' || !process.env.LUKE_MONGO_URL ? 0 : 1);
}
