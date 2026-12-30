/**
 * The logic of ../LukeWeb (Strict) as WASM: one line of JSON in, one line out. `callStrict` throws instead of
 * returning a wrong value, and nothing a visitor needs in a hurry waits for it: the stop in robotHttp.ts never asks it.
 */
type Runtime = (line: string) => string;

const LOAD_MS = 30000;
let runtime: Runtime | null = null;
let loading: Promise<void> | null = null;

export function isStrictReady(): boolean {
  return runtime !== null;
}

export function callStrict<T = unknown>(request: Record<string, unknown>): T {
  if (!runtime) throw new Error('The Strict logic (LukeWeb.wasm) is not loaded');
  const asked = runtime;
  let answer: any;
  try {
    answer = JSON.parse(asked(JSON.stringify(request)));
  } catch (error) {
    // A missing or cut answer would come out as the answer to the next question, so this runtime is not asked again.
    if (runtime === asked) runtime = null;
    throw new Error(`The Strict logic gave no answer to ${request.op}: ${(error as Error).message}`);
  }
  if (answer && typeof answer.error === 'string' && !('ok' in answer)) throw new Error(`Strict ${request.op}: ${answer.error}`);
  return answer as T;
}

/** Loads once. A failed load stays failed until the page is loaded again: the script can not run twice in one page. */
export function initStrict(): Promise<void> {
  loading ??= (typeof window !== 'undefined' ? loadInBrowser() : loadInNode()).then((loaded) => {
    runtime = loaded;
  });
  return loading;
}

/** Checks only: another runtime in place of the WASM, or none as before it has loaded. Returns the one it replaces. */
export function swapStrict(next: Runtime | null): Runtime | null {
  const before = runtime;
  runtime = next;
  return before;
}

/** The program waits for a line, answers it with everything it prints and waits again. */
function lineRuntime(module: { strictInput: (line: string) => void }, printed: string[]): Runtime {
  return (line) => {
    printed.length = 0;
    module.strictInput(line);
    return printed.join('\n');
  };
}

async function loadInBrowser(): Promise<Runtime> {
  const printed: string[] = [];
  const page = window as unknown as Record<string, any>;
  await new Promise<void>((resolve, reject) => {
    const fail = (reason: unknown) => reject(new Error(`The Strict logic did not load: ${reason}`));
    setTimeout(() => fail(`no start within ${LOAD_MS / 1000} seconds`), LOAD_MS);
    page.Module = {
      locateFile: (file: string) => `/strict/${file}`,
      print: (text: string) => printed.push(text),
      printErr: (text: string) => console.error('[strict]', text),
      onRuntimeInitialized: () => resolve(),
      onAbort: fail,
    };
    const script = document.createElement('script');
    script.src = '/strict/LukeWeb.js';
    script.async = true;
    script.onerror = () => fail('/strict/LukeWeb.js is missing');
    document.head.appendChild(script);
  });
  // The program starts after the runtime and has to reach its first wait for a line.
  await new Promise((resolve) => setTimeout(resolve, 0));
  return lineRuntime(page.Module, printed);
}

async function loadInNode(): Promise<Runtime> {
  const load = (name: string) => import(/* @vite-ignore */ name);
  const [{ existsSync, readFileSync }, path, { fileURLToPath }, vm] = await Promise.all([
    load('node:fs'),
    load('node:path'),
    load('node:url'),
    load('node:vm'),
  ]);
  const dir = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../../LukeWeb/Release/Web');
  const jsFile = path.join(dir, 'LukeWeb.js');
  if (!existsSync(jsFile)) throw new Error(`Missing Strict web build: ${jsFile}, build it with: strict build LukeWeb/LukeWeb.strict web`);
  const printed: string[] = [];
  let onReady!: () => void;
  const ready = new Promise<void>((resolve) => { onReady = resolve; });
  const sandbox: Record<string, unknown> = {
    setTimeout, clearTimeout, setInterval, clearInterval, Response, TransformStream, AbortController,
    WebAssembly, TextDecoder, TextEncoder, URL, Blob, performance, crypto, navigator,
    console: { log: (text: string) => printed.push(text), error: (text: string) => printed.push(text), warn: () => {} },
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
    fetch: async (url: string) => {
      const file = path.join(dir, String(url));
      return new Response(readFileSync(file), {
        headers: { 'Content-Type': file.endsWith('.wasm') ? 'application/wasm' : 'text/javascript' },
      });
    },
    Module: {
      wasmBinary: readFileSync(path.join(dir, 'LukeWeb.wasm')),
      print: (text: string) => printed.push(text),
      printErr: (text: string) => printed.push(text),
      onRuntimeInitialized: () => onReady(),
    },
  };
  sandbox.window = sandbox.self = sandbox;
  vm.createContext(sandbox);
  vm.runInContext(readFileSync(jsFile, 'utf8'), sandbox);
  await ready;
  await Promise.resolve();
  return lineRuntime(sandbox.Module as { strictInput: (line: string) => void }, printed);
}

if (typeof window === 'undefined') initStrict().catch(() => {});
