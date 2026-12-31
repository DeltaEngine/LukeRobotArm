import './style.css';
import './install';
import { loadCatalog } from './catalog';
import { initStrict } from './strictBridge';
import { connect, getHost, isConnected, onStatus, sendCommand } from './robot';
import Overview from './pages/Overview';
import Control from './pages/Control';
import Voice from './pages/Voice';
import Camera from './pages/Camera';
import Modules from './pages/Modules';
import Assembly from './pages/Assembly';
import Shop from './pages/Shop';
import Simulator from './pages/Simulator';
import { isAssemblyAnchor, showLukeSection } from './assembly/lukeChat';

const content = document.querySelector('.content');
let activeCleanup: (() => void) | null = null;
let currentPage = 'overview';

const pageMap: Record<string, () => HTMLElement> = {
  overview: Overview,
  assembly: Assembly,
  guides: Assembly,
  connect: Control,
  shop: Shop,
  voice: Voice,
  camera: Camera,
  modules: Modules,
};

// Arm in 3D of ../LukeControl, #simulator only on `npm run dev`: never in a menu or in dist/.
if (import.meta.env.DEV) pageMap.simulator = Simulator;

const hashAliases: Record<string, string> = { control: 'connect', guides: 'assembly' };

const menuButtons = [
  'overviewBtn',
  'assemblyBtn',
  'connectBtn',
  'shopBtn',
];

function resolvePage(raw: string): string {
  const key = hashAliases[raw] ?? raw;
  if (pageMap[key]) return key;
  return isAssemblyAnchor(raw) ? 'assembly' : '';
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

/** Stops the robot in use, or else the one this browser talked to last. Nothing here asks the WASM. */
function stopRobot(note: HTMLElement) {
  if (!isConnected()) connect(getHost());
  if (sendCommand('stop')) return void (note.textContent = 'Stop sent.');
  // A WebSocket takes it once it is open.
  let off = () => {};
  off = onStatus((status) => {
    if (status === 'connecting') return;
    queueMicrotask(off);
    note.textContent = status === 'connected' && sendCommand('stop') ? 'Stop sent.' : `The robot at ${getHost()} does not answer.`;
  });
}

/**
 * The pages are built with the logic in the WASM. When it is missing or fails, say so: never an empty page.
 * The page with the Stop button is gone then, so a robot in use or asked for (`wanted`) gets a Stop here.
 */
function showFailure(error: unknown, wanted = '') {
  if (!content) return;
  console.error(error);
  content.innerHTML = `<section class="content-section"><h2>This page did not load completely</h2>
    <p class="lead">A part of the site could not be loaded. Please check your connection and load the page again.</p>
    <p><button type="button" class="btn-primary" id="reloadBtn">Load again</button></p>
    <p id="stopRow"><button type="button" class="btn-stop" id="stopRobotBtn">■ Stop the robot</button> <span id="stopNote"></span></p>
    <p id="failureDetail"></p></section>`;
  content.querySelector('#reloadBtn')?.addEventListener('click', () => location.reload());
  content.querySelector<HTMLElement>('#stopRow')!.hidden = !isConnected() && (hashAliases[wanted] ?? wanted) !== 'connect';
  content.querySelector('#stopRobotBtn')?.addEventListener('click', () => stopRobot(content.querySelector('#stopNote')!));
  content.querySelector('#failureDetail')!.textContent = error instanceof Error ? error.message : String(error);
}

function showPage(raw: string) {
  try {
    buildPage(raw);
  } catch (error) {
    showFailure(error, raw);
  }
}

function buildPage(raw: string) {
  if (!content) return;
  const page = resolvePage(raw);
  if (!page) return;
  currentPage = page;
  if (activeCleanup) {
    try {
      activeCleanup();
    } catch {
      /* ignore */
    }
    activeCleanup = null;
  }
  content.innerHTML = '';
  const el = pageMap[page]();
  content.appendChild(el);
  activeCleanup = (el as any)._cleanup ?? null;
  setActiveButton(page);
  content.scrollTop = 0;
  window.scrollTo(0, 0);

  const fragment = location.hash.replace('#', '').toLowerCase();
  if (!isAssemblyAnchor(fragment) && fragment !== page) {
    history.replaceState(null, '', `#${page}`);
  }
  if (page === 'assembly' && isAssemblyAnchor(fragment)) {
    requestAnimationFrame(() => showLukeSection(fragment));
  }
}

menuButtons.forEach((btnId) => {
  document.getElementById(btnId)?.addEventListener('click', () => {
    const page = btnId.replace('Btn', '').toLowerCase();
    void initStrict().then(() => showPage(page), (error) => showFailure(error, page));
  });
});

/** Without the WASM the overview, which then shows the failure. */
function initialPage(): string {
  const hash = location.hash.replace('#', '').toLowerCase();
  try {
    return resolvePage(hash) || 'overview';
  } catch {
    return 'overview';
  }
}

window.addEventListener('DOMContentLoaded', () => {
  // A menu tap before the catalog arrives already showed a page: rendering again would remount it
  // (Assembly would open a second Luke session).
  let shown = false;
  menuButtons.forEach((id) => document.getElementById(id)?.addEventListener('click', () => (shown = true)));
  void Promise.all([loadCatalog(), initStrict()]).catch(() => {}).finally(() => {
    if (!shown) showPage(initialPage());
  });
});

window.addEventListener('hashchange', () => {
  const raw = location.hash.replace('#', '').toLowerCase();
  try {
    const page = resolvePage(raw);
    if (!page) return;
    if (page === currentPage) {
      if (isAssemblyAnchor(raw)) showLukeSection(raw);
      return;
    }
  } catch (error) {
    showFailure(error, raw);
    return;
  }
  showPage(raw);
});

// Live-reload page HTML/TS while on `npm run dev` (not `vite preview`, which only serves dist/)
if (import.meta.hot) {
  const hmrPages = [
    { path: './pages/Overview', key: 'overview' },
    { path: './pages/Assembly', key: 'assembly' },
    { path: './pages/Control', key: 'connect' },
    { path: './pages/Shop', key: 'shop' },
    { path: './pages/Voice', key: 'voice' },
    { path: './pages/Camera', key: 'camera' },
    { path: './pages/Modules', key: 'modules' },
  ] as const;

  import.meta.hot.accept(
    hmrPages.map((p) => p.path),
    (mods) => {
      mods?.forEach((mod, i) => {
        if (mod?.default) pageMap[hmrPages[i].key] = mod.default;
      });
      showPage(currentPage);
    },
  );
}
