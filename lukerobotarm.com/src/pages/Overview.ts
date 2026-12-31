import html from './Overview.html?raw';
import { bindNavLinks, loadPage } from './loadPage';
import { bindInstallButton } from '../install';

function formatBand(mini: number, pro: number): string {
  return `$${Math.round(mini).toLocaleString('en-US')}\u2013$${Math.round(pro).toLocaleString('en-US')}`;
}

export default function Overview() {
  const container = loadPage(html, 'page overview-page');
  const band = container.querySelector('#priceBand');
  if (band) {
    band.textContent = formatBand(249, 849);
    void fetch('/api/catalog', { signal: AbortSignal.timeout(1200) })
      .then((res) => (res.ok ? res.json() : null), () => null)
      .then((body: { catalog?: { prices?: { models?: { mini?: unknown; pro?: unknown } } } } | null) => {
        const models = body?.catalog?.prices?.models;
        const mini = typeof models?.mini === 'number' && models.mini > 0 ? models.mini : 0;
        const pro = typeof models?.pro === 'number' && models.pro > 0 ? models.pro : 0;
        if (mini > 0 && pro > 0 && container.isConnected) band.textContent = formatBand(mini, pro);
      })
      .catch(() => {});
  }
  bindNavLinks(container);
  (container as HTMLElement & { _cleanup: () => void })._cleanup = bindInstallButton(container);
  return container;
}
