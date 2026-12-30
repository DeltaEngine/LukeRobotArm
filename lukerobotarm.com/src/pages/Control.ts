import { catalog } from '../catalog';
import { getDiscoveredRobot, isLukeHostname } from '../discovery';
import html from './Control.html?raw';
import {
  connect,
  connectVirtual,
  disconnect,
  getHost,
  isConnected,
  isVirtual,
  onArm,
  onStatus,
  send,
  sendCommand,
  setHost,
} from '../robot';
import { loadPage } from './loadPage';

type RobotChoice = { id: string; label: string; virtual?: boolean };

const VIRTUAL_ROBOT: RobotChoice = { id: 'virtual', label: 'Virtual Luke', virtual: true };
const SEARCH_MS = 2500; // last host / AP only; upgrade: mDNS

export default function Connect() {
  const container = loadPage(html, 'page connect-page');
  const statusEl = container.querySelector('#robotSearchStatus') as HTMLElement;
  const listEl = container.querySelector('#robotList') as HTMLElement;
  let selectedId = '';
  let searchTimer = 0;

  function renderRobots(robots: RobotChoice[]) {
    listEl.innerHTML = '';
    robots.forEach((r) => {
      const btn = document.createElement('button');
      btn.type = 'button';
      btn.className = 'robot-card' + (r.id === selectedId ? ' active' : '');
      btn.textContent = r.label;
      btn.addEventListener('click', () => {
        selectedId = r.id;
        if (r.virtual) {
          connectVirtual();
          statusEl.textContent = 'Using a virtual Luke.';
        } else {
          connect(getHost());
        }
        renderRobots(robots);
      });
      listEl.appendChild(btn);
    });
  }

  function showFound() {
    window.clearTimeout(searchTimer);
    selectedId = 'luke';
    statusEl.textContent = 'Found a Luke robot on your local Wi-Fi.';
    renderRobots([{ id: 'luke', label: 'Luke' }]);
  }

  function showVirtual() {
    selectedId = '';
    statusEl.textContent = 'No Luke found on your local Wi-Fi.';
    renderRobots([VIRTUAL_ROBOT]);
  }

  const unsubStatus = onStatus((s) => {
    if (s === 'connected' && !isVirtual()) showFound();
  });

  const discovered = getDiscoveredRobot();
  const url = new URL(location.href);
  const returnedHost = url.searchParams.get('luke') || '';
  const selectedHost = isLukeHostname(returnedHost) ? returnedHost
    : discovered?.ready ? discovered.host : isLukeHostname(getHost()) ? getHost() : '';
  if (url.searchParams.has('luke')) {
    url.searchParams.delete('luke');
    history.replaceState(null, '', url);
  }
  if (selectedHost) {
    disconnect(false);
    setHost(selectedHost);
    selectedId = 'luke';
    renderRobots([{ id: 'luke', label: selectedHost.replace(/\.local$/i, '') }]);
    statusEl.textContent = `${selectedHost} selected. Robot control is not connected yet.`;
    // Discovery uses the firmware's HTTP API. Do not silently replace it with a virtual robot
    // or send the unfinished WebSocket command protocol to this device.
  } else if (isVirtual()) {
    selectedId = 'virtual';
    statusEl.textContent = 'No Luke found on your local Wi-Fi.';
    renderRobots([VIRTUAL_ROBOT]);
  } else if (isConnected()) {
    showFound();
  } else {
    statusEl.textContent = 'Searching for Luke on your local Wi-Fi…';
    connect(getHost());
    searchTimer = window.setTimeout(() => {
      if (!isConnected()) {
        disconnect(false);
        showVirtual();
      }
    }, SEARCH_MS);
  }

  const jointTable = container.querySelector('#jointTable') as HTMLElement;
  const jointState: Record<string, number> = {};

  // Limits come from the catalog (Mongo `control` collection). Firmware still has to clamp.
  catalog().control.joints.forEach((j) => {
    jointState[j.id] = j.value;
    const row = document.createElement('div');
    row.className = 'joint-row';
    row.innerHTML = `
      <span class="joint-label">${j.label}</span>
      <input type="range" class="slider" id="slider-${j.id}"
        min="${j.min}" max="${j.max}" value="${j.value}" />
      <span class="joint-value" id="val-${j.id}">${j.value}</span>
    `;
    jointTable.appendChild(row);
    const slider = row.querySelector(`#slider-${j.id}`) as HTMLInputElement;
    const val = row.querySelector(`#val-${j.id}`) as HTMLElement;
    slider.addEventListener('input', () => {
      jointState[j.id] = Number(slider.value);
      val.textContent = slider.value;
    });
  });

  const releaseBtn = container.querySelector('#releaseBtn') as HTMLButtonElement;
  const armText = container.querySelector('#armText') as HTMLElement;
  const unsubArm = onArm(({ needsRelease, text, limits }) => {
    releaseBtn.hidden = !needsRelease;
    if (armText.textContent !== text) armText.textContent = text;
    catalog().control.joints.forEach((j) => {
      const slider = container.querySelector(`#slider-${j.id}`) as HTMLInputElement;
      const range = limits?.[j.id] ?? j;
      slider.min = String(Math.ceil(range.min));
      slider.max = String(Math.floor(range.max));
      jointState[j.id] = Number(slider.value);
      (container.querySelector(`#val-${j.id}`) as HTMLElement).textContent = slider.value;
    });
  });

  container.querySelector('#stopBtn')?.addEventListener('click', () => {
    sendCommand('stop');
  });

  releaseBtn.addEventListener('click', () => {
    sendCommand('release');
  });

  container.querySelector('#sendJointsBtn')?.addEventListener('click', () => {
    send({ command: 'set_joints', joints: { ...jointState } });
  });

  container.querySelector('#homeBtn')?.addEventListener('click', () => {
    sendCommand('home');
  });

  container.querySelector('#openGripBtn')?.addEventListener('click', () => {
    sendCommand('gripper', { open: true });
  });

  container.querySelector('#closeGripBtn')?.addEventListener('click', () => {
    sendCommand('gripper', { open: false });
  });

  container.querySelectorAll<HTMLButtonElement>('[data-move]').forEach((btn) => {
    btn.addEventListener('click', () => {
      sendCommand('move', { direction: btn.dataset.move });
    });
  });

  container.querySelector('#sendBtn')?.addEventListener('click', () => {
    const input = container.querySelector('#commandInput') as HTMLInputElement;
    // Plain TypeScript: a stop typed here must not need the WASM.
    const cmd = input.value.trim();
    if (!cmd) return;
    let parsed: unknown;
    try {
      parsed = cmd.startsWith('{') ? JSON.parse(cmd) : null;
    } catch {
      parsed = null;
    }
    if (parsed) send(parsed);
    else sendCommand(cmd);
  });

  container.querySelector('#playerResetBtn')?.addEventListener('click', () => {
    sendCommand('reset');
  });

  let loadedSequence: unknown = null;

  container.querySelector('#moveFile')?.addEventListener('change', async (e) => {
    const file = (e.target as HTMLInputElement).files?.[0];
    const preview = container.querySelector('#movePreview') as HTMLPreElement;
    if (!file) return;
    const text = await file.text();
    try {
      loadedSequence = JSON.parse(text);
      preview.textContent = JSON.stringify(loadedSequence, null, 2).slice(0, 4000);
    } catch {
      loadedSequence = { raw: text };
      preview.textContent = text.slice(0, 4000);
    }
  });

  container.querySelector('#playMoveBtn')?.addEventListener('click', () => {
    if (!loadedSequence) {
      sendCommand('play');
      return;
    }
    send({ command: 'play', sequence: loadedSequence });
  });

  container.querySelector('#stopMoveBtn')?.addEventListener('click', () => {
    sendCommand('stop');
  });

  if (selectedHost) {
    container.querySelectorAll<HTMLButtonElement | HTMLInputElement>('button, input').forEach(el => { el.disabled = true; });
  }

  (container as any)._cleanup = () => {
    window.clearTimeout(searchTimer);
    unsubStatus();
    unsubArm();
  };
  return container;
}
