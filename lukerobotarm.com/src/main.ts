import './style.css';
import './install';
import { connect, getHost, isConnected, onStatus, sendCommand } from './robot';
import Overview from './pages/Overview';
import Modules from './pages/Modules';

const content = document.querySelector('.content');
let activeCleanup: (() => void) | null = null;
let currentPage = 'overview';
let navToken = 0;
let wasmReady = false;
let wasmError: unknown = null;

type PageFactory = () => HTMLElement;
type PageLoader = () => Promise<PageFactory>;

const PAGE_TITLES: Record<string, string> = {
  assembly: 'Assembly',
  guides: 'Assembly',
  connect: 'Control',
  shop: 'Shop',
  voice: 'Voice Control',
  camera: 'Camera',
};

const wasmPages = new Set(['assembly', 'guides', 'connect', 'shop', 'voice', 'camera']);
// The pages that connect a robot. While one of them is not there, the place it would be in has a Stop.
const robotPages = new Set(['connect', 'voice']);
const catalogPages = new Set(['connect', 'shop']);

const pageMap: Record<string, PageLoader> = {
  overview: async () => Overview,
  modules: async () => Modules,
  assembly: () => import('./pages/Assembly').then((m) => m.default),
  guides: () => import('./pages/Assembly').then((m) => m.default),
  connect: () => import('./pages/Control').then((m) => m.default),
  shop: () => import('./pages/Shop').then((m) => m.default),
  voice: () => import('./pages/Voice').then((m) => m.default),
  camera: () => import('./pages/Camera').then((m) => m.default),
};

// Arm in 3D of ../LukeControl, #simulator only on `npm run dev`: never in a menu or in dist/.
if (import.meta.env.DEV) {
  pageMap.simulator = () => import('./pages/Simulator').then((m) => m.default);
}

const hashAliases: Record<string, string> = { control: 'connect', guides: 'assembly' };

const menuButtons = ['overviewBtn', 'assemblyBtn', 'connectBtn', 'shopBtn'];

function isAssemblyAnchorRoute(raw: string): boolean {
  const id = String(raw || '').replace(/^#/, '').toLowerCase();
  return (
    id === 'poweron' ||
    id === 'wifi' ||
    id === 'luke-overview' ||
    id === 'overview' ||
    /^luke-step-\d{1,2}$/.test(id) ||
    /^(step-)?([1-9]|1[0-4])$/.test(id)
  );
}

function resolvePage(raw: string): string {
  const key = hashAliases[raw] ?? raw;
  if (pageMap[key]) return key;
  return isAssemblyAnchorRoute(raw) ? 'assembly' : '';
}

function setActiveButton(page: string) {
  menuButtons.forEach((btnId) => {
    const btn = document.getElementById(btnId);
    if (!btn) return;
    const isActive = btnId === `${page}Btn`;
    btn.classList.toggle('active', isActive);
    btn.setAttribute('aria-current', isActive ? 'page' : 'false');
  });
}

function clearActivePage() {
  if (!activeCleanup) return;
  try {
    activeCleanup();
  } catch {
    /* ignore */
  }
  activeCleanup = null;
}

/** Stops the robot in use, or else the one this browser talked to last. Nothing here asks the WASM. */
function stopRobot(note: HTMLElement) {
  if (!isConnected()) connect(getHost());
  if (sendCommand('stop')) return void (note.textContent = 'Stop sent.');
  // A WebSocket takes it once it is open.
  let off = () => {};
  off = onStatus((status) => {
    if (status === 'connecting') return;
    queueMicrotask(off);
    note.textContent =
      status === 'connected' && sendCommand('stop') ? 'Stop sent.' : `The robot at ${getHost()} does not answer.`;
  });
}

const STOP_ROW = `<p id="stopRow"><button type="button" class="btn-stop" id="stopRobotBtn">■ Stop the robot</button> <span id="stopNote"></span></p>`;

/** The Stop of a page that is not there: for a robot in use, or when a page that connects one was asked for. */
function wireStopRow(wanted: string) {
  content!.querySelector<HTMLElement>('#stopRow')!.hidden = !isConnected() && !robotPages.has(hashAliases[wanted] ?? wanted);
  content!.querySelector('#stopRobotBtn')?.addEventListener('click', () => stopRobot(content!.querySelector('#stopNote')!));
}

/**
 * Some pages need LukeWeb.wasm after the page is shown. When it is missing or fails, say so: never an empty page.
 * The page with the Stop button is gone then, so a robot in use or asked for (`wanted`) gets a Stop here.
 */
function showFailure(error: unknown, wanted = '') {
  if (!content) return;
  console.error(error);
  clearActivePage();
  content.innerHTML = `<section class="content-section"><h2>This page did not load completely</h2>
    <p class="lead">A part of the site could not be loaded. Please check your connection and load the page again.</p>
    <p><button type="button" class="btn-primary" id="reloadBtn">Load again</button></p>
    ${STOP_ROW}
    <p id="failureDetail"></p></section>`;
  content.querySelector('#reloadBtn')?.addEventListener('click', () => location.reload());
  wireStopRow(wanted);
  content.querySelector('#failureDetail')!.textContent = error instanceof Error ? error.message : String(error);
}

/** On a slow line the WASM takes up to 30 seconds: a robot that moves must not wait that long for its Stop. */
function showLoadingShell(page: string) {
  if (!content) return;
  clearActivePage();
  const title = PAGE_TITLES[page] || 'Luke';
  content.innerHTML = `<section class="content-section"><h2>${title}</h2><p class="lead">Loading…</p>${STOP_ROW}</section>`;
  wireStopRow(page);
  setActiveButton(page);
  content.scrollTop = 0;
  window.scrollTo(0, 0);
}

function afterPaint(): Promise<void> {
  return new Promise((resolve) => setTimeout(resolve, 0));
}

function mountBuiltPage(page: string, build: PageFactory, fragment: string) {
  if (!content) return;
  clearActivePage();
  content.innerHTML = '';
  const el = build();
  content.appendChild(el);
  activeCleanup = (el as any)._cleanup ?? null;
  setActiveButton(page);
  content.scrollTop = 0;
  window.scrollTo(0, 0);

  if (!isAssemblyAnchorRoute(fragment) && fragment !== page) {
    history.replaceState(null, '', `#${page}`);
  }
  if (page === 'assembly' && isAssemblyAnchorRoute(fragment)) {
    requestAnimationFrame(() => {
      void import('./assembly/lukeChat').then((m) => m.showLukeSection(fragment));
    });
  }
}

function showPage(raw: string) {
  if (!content) return;
  const page = resolvePage(raw);
  if (!page) return;
  const token = ++navToken;
  currentPage = page;
  const fragment = location.hash.replace('#', '').toLowerCase();

  if (!wasmPages.has(page)) {
    void pageMap[page]().then((factory) => {
      if (token === navToken) mountBuiltPage(page, factory, fragment);
    }, (error) => {
      if (token === navToken) showFailure(error, raw);
    });
    return;
  }

  void loadWasmPage(page, raw, fragment, token);
}

async function loadWasmPage(page: string, raw: string, fragment: string, token: number) {
  try {
    if (wasmError !== null) {
      showFailure(wasmError, raw);
      return;
    }
    if (!wasmReady) {
      showLoadingShell(page);
      await afterPaint();
      if (token !== navToken) return;
    }

    const needsCatalog = catalogPages.has(page);
    const [{ initStrict, isStrictReady }, catalogMod, factory] = await Promise.all([
      import('./strictBridge'),
      needsCatalog ? import('./catalog') : Promise.resolve(null),
      pageMap[page](),
    ]);
    await Promise.all([catalogMod ? catalogMod.loadCatalog().catch(() => {}) : Promise.resolve(), initStrict()]);
    wasmReady = isStrictReady();
    if (token !== navToken) return;
    mountBuiltPage(page, factory, fragment);
  } catch (error) {
    wasmError = error;
    if (token === navToken) showFailure(error, raw);
  }
}

menuButtons.forEach((btnId) => {
  document.getElementById(btnId)?.addEventListener('click', () => {
    const page = btnId.replace('Btn', '').toLowerCase();
    void showPage(page);
  });
});

function initialPage(): string {
  const hash = location.hash.replace('#', '').toLowerCase();
  return resolvePage(hash) || 'overview';
}

window.addEventListener('DOMContentLoaded', () => {
  void showPage(initialPage());
});

window.addEventListener('hashchange', () => {
  const raw = location.hash.replace('#', '').toLowerCase();
  const page = resolvePage(raw);
  if (!page) return;
  if (page === currentPage) {
    if (isAssemblyAnchorRoute(raw)) {
      void import('./assembly/lukeChat').then((m) => m.showLukeSection(raw));
    }
    return;
  }
  void showPage(raw);
});
