import { connect, disconnect, onArm, onSeen, onStatus, send } from '../robot';

/**
 * The arm in 3D of ../LukeControl in its own frame. Leaving the page removes the frame, that ends the app and frees its
 * canvas and memory. With `vite --mode fake` it shows and moves the fake robot, else a simulated arm without any robot.
 */
export default function Simulator(): HTMLElement {
  const frame = document.createElement('iframe');
  frame.src = '/simulator/LukeControl.html';
  frame.title = 'Simulated Luke robot arm';
  frame.style.cssText = 'display:block;width:100%;height:100%;min-height:80dvh;border:0';
  if (import.meta.env.MODE !== 'fake') return frame;

  const tell = (message: object) => frame.contentWindow?.postMessage(message, location.origin);
  const hear = ({ source, origin, data }: MessageEvent) => {
    if (source !== frame.contentWindow || origin !== location.origin) return;
    if (data.isReady) start();
    else send(data);
  };
  let stops: (() => void)[] = [];
  function start() {
    end();
    stops = [onSeen(tell), onArm((arm) => tell({ arm }))];
    connect();
    stops.push(onStatus((status) => tell({ status })));
  }
  function end() {
    stops.forEach((stop) => stop());
    stops = [];
  }
  window.addEventListener('message', hear);
  (frame as any)._cleanup = () => {
    window.removeEventListener('message', hear);
    end();
    disconnect(false);
  };
  return frame;
}
