import './style.css';
import './install';
import { loadCatalog } from './catalog';
import Overview from './pages/Overview';
import Control from './pages/Control';
import Voice from './pages/Voice';
import Camera from './pages/Camera';
import Modules from './pages/Modules';
import Assembly from './pages/Assembly';
import Shop from './pages/Shop';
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

// Simulated arm of ../LukeControl in its own frame, #simulator only on `npm run dev`: never in a menu or in dist/.
// Leaving the page removes the frame, that ends the app and frees its canvas and memory.
if (import.meta.env.DEV) {
  pageMap.simulator = () => {
    const frame = document.createElement('iframe');
    frame.src = `/simulator/LukeControl.html${import.meta.env.MODE === 'fake' ? '?robot=/robot' : ''}`;
    frame.title = 'Simulated Luke robot arm';
    frame.style.cssText = 'display:block;width:100%;height:100%;min-height:80dvh;border:0';
    return frame;
  };
}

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

function showPage(raw: string) {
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
    showPage(btnId.replace('Btn', '').toLowerCase());
  });
});

function initialPage(): string {
  const hash = location.hash.replace('#', '').toLowerCase();
  return resolvePage(hash) || 'overview';
}

window.addEventListener('DOMContentLoaded', () => {
  // A menu tap before the catalog arrives already showed a page: rendering again would remount it
  // (Assembly would open a second Luke session).
  let shown = false;
  menuButtons.forEach((id) => document.getElementById(id)?.addEventListener('click', () => (shown = true)));
  void loadCatalog().finally(() => {
    if (!shown) showPage(initialPage());
  });
});

window.addEventListener('hashchange', () => {
  const raw = location.hash.replace('#', '').toLowerCase();
  const page = resolvePage(raw);
  if (!page) return;
  if (page === currentPage) {
    if (isAssemblyAnchor(raw)) showLukeSection(raw);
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
