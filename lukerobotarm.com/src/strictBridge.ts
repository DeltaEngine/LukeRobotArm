type StrictHandler = (req: Record<string, unknown>) => unknown;

let readyPromise: Promise<void> | null = null;
let invoke: StrictHandler | null = null;

export function isStrictReady(): boolean {
  return invoke !== null;
}

export function callStrict<T = unknown>(req: Record<string, unknown>): T {
  if (!invoke) throw new Error('Strict runtime is not initialized yet');
  return invoke(req) as T;
}

export function initStrict(): Promise<void> {
  if (invoke) return Promise.resolve();
  if (readyPromise) return readyPromise;
  readyPromise = typeof window !== 'undefined' ? initBrowser() : initNode();
  return readyPromise;
}

async function initBrowser(): Promise<void> {
  const out: string[] = [];
  let onReady!: () => void;
  const ready = new Promise<void>((resolve) => { onReady = resolve; });
  const win = window as unknown as Record<string, unknown>;
  win.Module = {
    locateFile: (file: string) => `/strict/${file}`,
    print: (text: string) => out.push(text),
    printErr: (text: string) => console.error('[strict]', text),
    onRuntimeInitialized: () => onReady(),
  };
  await new Promise<void>((resolve, reject) => {
    const script = document.createElement('script');
    script.src = '/strict/LukeWeb.js';
    script.async = true;
    script.onload = () => resolve();
    script.onerror = () => reject(new Error('Failed to load /strict/LukeWeb.js'));
    document.head.appendChild(script);
  });
  await ready;
  await new Promise((r) => setTimeout(r, 0));
  const mod = win.Module as { strictInput: (line: string) => void };
  invoke = (req) => {
    const start = out.length;
    mod.strictInput(JSON.stringify(req));
    return JSON.parse(out.slice(start).join('\n'));
  };
}

async function initNode(): Promise<void> {
  const load = (name: string) => import(/* @vite-ignore */ name);
  const [{ existsSync, readFileSync }, path, { fileURLToPath }, vm] = await Promise.all([
    load('node:fs'),
    load('node:path'),
    load('node:url'),
    load('node:vm'),
  ]);
  const dir = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../../LukeWeb/Release/Web');
  const jsFile = path.join(dir, 'LukeWeb.js');
  if (!existsSync(jsFile)) throw new Error(`Missing Strict web build: ${jsFile}`);
  const out: string[] = [];
  let onReady!: () => void;
  const ready = new Promise<void>((resolve) => { onReady = resolve; });
  const sandbox: Record<string, unknown> = {
    setTimeout, clearTimeout, setInterval, clearInterval, Response, TransformStream, AbortController,
    WebAssembly, TextDecoder, TextEncoder, URL, Blob, performance, crypto, navigator,
    console: { log: (s: string) => out.push(s), error: (s: string) => out.push(s), warn: () => {} },
    document: {
      body: { append() {} },
      getElementById: () => ({ id: '', style: {}, classList: { toggle() {} }, addEventListener() {}, focus() {}, getContext: () => null }),
      addEventListener() {},
      createElement: () => ({ style: {} }),
      querySelector: () => null,
    },
    location: { pathname: '/LukeWeb.html', protocol: 'https:', href: 'https://a.b/LukeWeb.html' },
    addEventListener() {},
    removeEventListener() {},
    fetch: async (u: string) => {
      const f = path.join(dir, String(u));
      return new Response(readFileSync(f), {
        headers: { 'Content-Type': f.endsWith('.wasm') ? 'application/wasm' : 'text/javascript' },
      });
    },
    Module: {
      wasmBinary: readFileSync(path.join(dir, 'LukeWeb.wasm')),
      print: (s: string) => out.push(s),
      printErr: (s: string) => { throw new Error(s); },
      onRuntimeInitialized: () => onReady(),
    },
  };
  sandbox.window = sandbox.self = sandbox;
  vm.createContext(sandbox);
  vm.runInContext(readFileSync(jsFile, 'utf8'), sandbox);
  await ready;
  await Promise.resolve();
  const mod = sandbox.Module as { strictInput: (line: string) => void };
  invoke = (req) => {
    const start = out.length;
    mod.strictInput(JSON.stringify(req));
    return JSON.parse(out.slice(start).join('\n'));
  };
}

if (typeof window === 'undefined') void initStrict();
