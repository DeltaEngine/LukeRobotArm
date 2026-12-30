import { callStrict, initStrict } from './strictBridge.ts';

export type Model = 'mini' | 'standard' | 'pro';
export type AddonKey =
  | 'customColor'
  | 'camera'
  | 'gamepad'
  | 'secondGripper'
  | 'rotate'
  | 'dof4'
  | 'kit'
  | 'reach'
  | 'column700'
  | 'column1000'
  | 'conveyor';
export type Prices = { models: Record<Model, number>; addons: Record<AddonKey, number> };
export type JointDef = { id: string; label: string; min: number; max: number; value: number };
export type Catalog = { prices: Prices; control: { joints: JointDef[] } };
export type PriceState = {
  model: Model;
  custom: boolean;
  camera: boolean;
  gamepad: boolean;
  finger2: boolean;
  finger3: boolean;
  dof: 'simple' | 'rotate' | '4dof';
  chess: boolean;
  ludo: boolean;
  educational: boolean;
  conveyor: boolean;
  reach: boolean;
  height: 500 | 700 | 1000;
};
export type PriceQuote = { n: number; lines: string[]; free: '' | 'chess' | 'ludo' | 'educational' };

let current: Catalog | null = null;
let pending: Promise<Catalog> | null = null;

export function catalog(): Catalog {
  return (current ??= callStrict<Catalog>({ op: 'catalogSeed' }));
}

export function money(amount: number): string {
  return callStrict<string>({ op: 'money', amount });
}

export function affordableBand(cat: Catalog): string {
  return callStrict<string>({ op: 'affordableBand', catalog: cat });
}

export function priceOf(state: PriceState, prices: Prices = catalog().prices): PriceQuote {
  return callStrict<PriceQuote>({ op: 'priceOf', state, prices });
}

/** One fetch per page load. Mongo down or slow: keep the seed. */
export function loadCatalog(): Promise<Catalog> {
  if (!pending) {
    pending = (async () => {
      // Both at once: the prices do not wait for the WASM to arrive, only for it to check them.
      const asked = fetch('/api/catalog', { signal: AbortSignal.timeout(1200) }).then((res) => (res.ok ? res.json() : null), () => null);
      await initStrict();
      current ??= callStrict<Catalog>({ op: 'catalogSeed' });
      try {
        const body = (await asked) as { catalog?: unknown } | null;
        if (!body) return current;
        const next = callStrict<Catalog | null>({ op: 'normalizeCatalog', raw: body.catalog ?? null });
        if (next) current = next;
      } catch {
        /* seed already in current */
      }
      return current;
    })();
  }
  return pending;
}
