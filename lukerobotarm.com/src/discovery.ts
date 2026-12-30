import { callStrict, initStrict } from './strictBridge.ts';

export type LukeIdentity = { type: 'luke-robot'; version: 1; id: string; host: string; ip: string; ready: boolean };

let discovered: LukeIdentity | null = null;
export const getDiscoveredRobot = () => discovered;
export const isLukeHostname = (host: string): boolean => callStrict<boolean>({ op: 'isLukeHost', host });

export async function discoverRobot(signal: AbortSignal, savedHost = ''): Promise<LukeIdentity | null> {
  await initStrict();
  // ponytail: bootstrap one powered Luke via mDNS, then use its unique hostname.
  // Multiple new robots need explicit pairing; browsers cannot enumerate mDNS services.
  const hosts = callStrict<string[]>({ op: 'discoveryHosts', savedHost });
  for (const host of hosts) {
    if (signal.aborted) return null;
    const request = new AbortController();
    const abort = () => request.abort();
    signal.addEventListener('abort', abort, { once: true });
    const timeout = setTimeout(abort, 4000);
    try {
      const response = await fetch(`http://${host}/.well-known/luke`, {
        signal: request.signal, cache: 'no-store', credentials: 'omit', redirect: 'error',
      });
      if (!response.ok) continue;
      const robot = await response.json();
      if (!callStrict<boolean>({ op: 'validateIdentity', robot, host })) continue;
      if (signal.aborted || request.signal.aborted) return null;
      discovered = robot;
      return robot;
    } catch {
      // Offline, permission denied, mixed-content blocking or another device: keep setup open.
    } finally {
      clearTimeout(timeout);
      signal.removeEventListener('abort', abort);
    }
  }
  return null;
}
