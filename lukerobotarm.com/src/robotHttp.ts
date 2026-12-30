/** Browser HTTP transport for the robot's API 4.0.0 to 5.0.0. Logic lives in ../LukeWeb. Only used with `vite --mode fake`. */
import { callStrict, initStrict, isStrictReady } from './strictBridge.ts';

type Position = {
  cartesian_mm: { x: number; y: number; z: number };
  column_height_mm: number;
  motors: { name: string; angle?: number; percent?: number }[];
  current_motion?: unknown;
  pending_motions?: unknown[];
};
type Command = Record<string, unknown>;
type Motion = { mode?: string; description?: string; commands?: Command[] };
type Range = { min: number; max: number };
/** What the page shows about the robot. `limits` in degrees by slider of the page, null when the robot does not send them. */
export type Arm = { needsRelease: boolean; text: string; limits: Record<string, Range> | null };
export const NO_ARM: Arm = { needsRelease: false, text: '', limits: null };
/** What the simulator page draws: j1, j2, column, j3 to j5 and the gripper, and the values of /parameters. */
export type Seen = { pose?: number[]; isMoving?: boolean; parameters?: unknown };
type Events = {
  up: () => void; down: () => void; log: (line: string) => void; arm: (arm: Arm) => void; seen?: (seen: Seen) => void;
};

const BASE = '/robot';
const POLL_MS = 1000;
const MOVING_POLL_MS = 200;
const TIMEOUT_MS = 3000;
const STOP_MS = 15000;
const RETRY_MS = 100;
const TOKEN_KEY = 'luke-robot-token';
// The arm halts when this page gives no sign of life for so long. Two lost answers in a row take 8 seconds.
const HALT_AFTER_S = 10;

class Refused extends Error {
  status: number;
  constructor(message: string, status: number) {
    super(message);
    this.status = status;
  }
}
const wait = (ms: number) => new Promise((resolve) => setTimeout(resolve, ms));

/** Given to one client at a time by POST /connect. Kept for a reload of this tab, never written to the log. */
let token = globalThis.sessionStorage?.getItem(TOKEN_KEY) ?? '';
function keepToken(next: string) {
  token = next;
  globalThis.sessionStorage?.setItem(TOKEN_KEY, next);
}

function leave() {
  if (token) ask('/disconnect', undefined, 'POST').catch(() => {});
  keepToken('');
}

async function ask(path: string, body?: unknown, method = body ? 'POST' : 'GET', isMine = true): Promise<any> {
  const response = await fetch(BASE + path, {
    method,
    headers: { ...(body ? { 'Content-Type': 'application/json' } : {}), ...(token && isMine ? { Authorization: `Bearer ${token}` } : {}) },
    body: body ? JSON.stringify(body) : undefined,
    cache: 'no-store',
    signal: AbortSignal.timeout(TIMEOUT_MS),
  });
  const text = await response.text();
  if (response.status >= 500) throw new Error(`No answer (${response.status})`);
  if (!response.ok) throw new Refused(text.startsWith('{') ? JSON.parse(text).error : `Refused (${response.status})`, response.status);
  return text ? JSON.parse(text) : {};
}

/** A phone that turns its screen off stops this page, and then the arm would halt in the middle of a movement. */
let screen: Promise<WakeLockSentinel | undefined> | undefined;
function keepScreenOn(isMoving: boolean) {
  if (!isMoving) {
    screen?.then((lock) => lock?.release()).catch(() => {});
    screen = undefined;
  } else {
    screen ??= globalThis.navigator?.wakeLock?.request('screen').catch(() => undefined);
  }
}

async function toMotion(payload: any): Promise<Motion> {
  if (!isStrictReady()) await initStrict();
  if (payload.commands || payload.mode) return payload;
  let position: Position | undefined;
  let parameters: unknown;
  if (payload.command === 'set_joints') parameters = await ask('/parameters');
  else if (payload.command === 'home' || payload.command === 'reset') {
    [position, parameters] = await Promise.all([ask('/position'), ask('/parameters')]);
  } else if (payload.command === 'move') position = await ask('/position');
  const res = callStrict<{ ok: boolean; motion?: Motion; error?: string }>({
    op: 'toMotion',
    payload,
    position: position ?? {},
    parameters: parameters ?? {},
  });
  if (!res.ok) throw new Error(res.error || 'The HTTP API has no such command');
  return res.motion!;
}

const isStop = (payload: any) =>
  isStrictReady()
    ? callStrict<boolean>({ op: 'isStop', payload })
    : payload.command === 'stop' || (payload.command === 'move' && payload.direction === 'stop');

export function openHttp({ up, down, log, arm, seen }: Events) {
  let isOpen = true;
  let isUp = false;
  let lost = 0;
  let timer: ReturnType<typeof setTimeout>;
  let issuedStops = 0;
  let isSending = false;
  let last: Position | null = null;
  let hasStop: boolean | undefined;
  let hasLimits = false;
  let limits: Arm['limits'] = null;
  let refusal = '';
  let needsToken = true;
  let isMoving = false;
  let isWatched = false;
  let lastSign = 0;
  let work: Promise<void> = Promise.resolve();

  function report(isAnswering: boolean) {
    if (!isOpen || isUp === isAnswering) return;
    isUp = isAnswering;
    (isUp ? up : down)();
  }

  /** Older robots have no /connect. They need no token. */
  async function connect() {
    if (token || !needsToken) return;
    try {
      keepToken((await ask('/connect', { halt_after: HALT_AFTER_S })).token);
      if (!isOpen) leave();
    } catch (error) {
      if (!(error instanceof Refused) || error.status !== 404) throw error;
      needsToken = false;
    }
  }

  /** Undefined when a stop came in between. A robot that has started again or was free for a while wants a new token. */
  async function change(path: string, body: unknown, issued: number) {
    for (let isRetry = false; ; isRetry = true) {
      await connect();
      if (!isOpen || issued !== issuedStops) return;
      try {
        isSending = true;
        return await ask(path, body, 'POST');
      } catch (error) {
        if (isRetry || !(error instanceof Refused) || error.status !== 401) throw error;
        keepToken('');
      } finally {
        isSending = false;
      }
    }
  }

  /** Every call with the token is a sign of life. A page nobody looks at gives none, so that the robot becomes free. */
  const isUsing = () => isMoving || !globalThis.document?.hidden;

  function follow(position: Position) {
    const info = callStrict<{ isMoving: boolean; isWatched: boolean; pose: number[] }>({
      op: 'position',
      position,
      hasToken: Boolean(token),
      hasSeen: Boolean(seen),
    });
    const wasMoving = isMoving;
    isMoving = info.isMoving;
    if (wasMoving && !isMoving && Date.now() - lastSign > HALT_AFTER_S * 1000) {
      refusal = `This page had no connection for more than ${HALT_AFTER_S} seconds, so the arm was halted.`;
    }
    lastSign = Date.now();
    keepScreenOn(isMoving);
    last = position;
    isWatched = info.isWatched;
    if (isOpen) seen?.({ pose: info.pose, isMoving: isWatched });
  }

  async function look() {
    const given = isUsing() && token;
    const status = await ask('/status', undefined, 'GET', isUsing());
    const first = callStrict<{ clearToken: boolean; hasStop: boolean; isReady: boolean; needsRelease: boolean; text: string }>({
      op: 'status',
      status,
      refusal,
      hasToken: Boolean(token),
      givenToken: Boolean(given && given === token),
    });
    if (first.clearToken) keepToken('');
    hasStop = first.hasStop;
    if (!first.isReady) hasLimits = false;
    else if (!hasLimits) {
      const parameters = await ask('/parameters');
      limits = callStrict<Arm['limits']>({ op: 'limits', parameters });
      seen?.({ parameters });
      hasLimits = true;
    }
    const view = first.clearToken
      ? callStrict<{ needsRelease: boolean; text: string }>({
          op: 'status',
          status,
          refusal,
          hasToken: Boolean(token),
          givenToken: false,
        })
      : first;
    if (isOpen) arm({ needsRelease: view.needsRelease, text: view.text, limits });
  }

  async function poll() {
    try {
      const position = isStrictReady()
        ? await ask('/position', undefined, 'GET', isUsing())
        : (await Promise.all([ask('/position', undefined, 'GET', isUsing()), initStrict()]))[0];
      follow(position);
      await look();
      lost = 0;
      report(true);
    } catch {
      // A real robot sometimes takes seconds for one answer, so a single lost one means nothing.
      if (++lost > 1 || !isUp) {
        hasLimits = false;
        report(false);
      }
    }
    if (isOpen) timer = setTimeout(poll, isWatched ? MOVING_POLL_MS : POLL_MS);
  }
  void poll();

  async function run(payload: any, issued: number) {
    try {
      if (!isStrictReady()) await initStrict();
      if (issued !== issuedStops) return;
      const isRelease = payload.command === 'release';
      const motion = isRelease ? undefined : await toMotion(payload);
      const answer = await change(isRelease ? '/release' : '/move', motion, issued);
      if (!answer) return;
      log(`📥 ${JSON.stringify(answer)}`);
      refusal = '';
    } catch (error) {
      refusal = error instanceof Refused ? error.message : '';
      log(`⚠️ ${(error as Error).message}`);
    }
    look().catch(() => {});
  }

  /** Repeats until the robot answers. A refused stop is tried with the next way: /stop only exists in newer robots. */
  async function stop(issued: number) {
    if (!isStrictReady()) await initStrict();
    const stopMotions = callStrict<Motion[]>({ op: 'stops', position: last });
    const ways: [string, Motion?][] = stopMotions.map((motion) => ['/move', motion]);
    ways.splice(hasStop === false ? ways.length : 0, 0, ['/stop']);
    for (const end = Date.now() + STOP_MS; Date.now() < end && issued === issuedStops;) {
      const [path, motion] = ways[0];
      try {
        log(`📥 ${JSON.stringify(await ask(path, motion, 'POST'))}`);
        refusal = '';
        look().catch(() => {});
        return;
      } catch (error) {
        log(`⚠️ Stop: ${(error as Error).message}`);
        if (error instanceof Refused) ways.shift();
        if (!ways.length) break;
        await wait(RETRY_MS);
      }
    }
    if (issued === issuedStops) log('❌ No answer to the stop');
  }

  return {
    isUp: () => isUp,
    /** A stop is also tried when the robot seems lost. */
    takes: (payload: any) => isUp || isStop(payload),
    send(payload: any) {
      if (payload.command === 'get_status') {
        ask('/status').then((status) => log(`📥 ${JSON.stringify(status)}`), (error) => log(`⚠️ ${error.message}`));
      } else if (isStop(payload)) {
        // Waiting commands are dropped. One already on its way could arrive after the stop, so stop again behind it.
        const issued = ++issuedStops;
        const underway = isSending ? work : null;
        const stopping = stop(issued);
        work = underway ? Promise.all([stopping, underway]).then(() => stop(issued)) : stopping;
      } else {
        const issued = issuedStops;
        work = work.then(() => run(payload, issued));
      }
    },
    /** The robot halts a running movement and is free for the next one. */
    close() {
      isOpen = false;
      clearTimeout(timer);
      keepScreenOn(false);
      leave();
    },
  };
}
