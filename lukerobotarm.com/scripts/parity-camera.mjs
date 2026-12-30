// 1,200+ side-by-side parity checks: old TS post-camera detection math vs Strict LukeWeb WASM.
import assert from 'node:assert/strict';
import { callStrict, initStrict } from '../src/strictBridge.ts';

function oldTagSizePx(corners) {
  const edge1 = Math.hypot(corners[1].x - corners[0].x, corners[1].y - corners[0].y);
  const edge2 = Math.hypot(corners[2].x - corners[1].x, corners[2].y - corners[1].y);
  return (edge1 + edge2) / 2;
}

function oldEstimateDistanceMm(pixelSize) {
  return (80 * 500) / pixelSize;
}

function oldAsHit(raw, width, height) {
  const corners = raw?.corners;
  if (!corners || corners.length < 4) return null;
  const pts = corners.map((c) => ({ x: c.x, y: c.y }));
  const center = raw.center ?? {
    x: (pts[0].x + pts[1].x + pts[2].x + pts[3].x) / 4,
    y: (pts[0].y + pts[1].y + pts[2].y + pts[3].y) / 4,
  };
  const poseZ = raw.pose?.t?.[2];
  const distanceMm = typeof poseZ === 'number' ? Math.abs(poseZ) * 1000 : oldEstimateDistanceMm(oldTagSizePx(pts));
  const mm = Math.round(distanceMm);
  const cm = Math.round(mm / 10);
  const offsetX = Math.round(center.x - width / 2);
  const offsetY = Math.round(height / 2 - center.y);
  return {
    id: raw.id ?? 0,
    corners: pts,
    center,
    distanceMm,
    mm,
    cm,
    offsetX,
    offsetY,
  };
}

await initStrict();
let count = 0;
function near(a, b, label) {
  assert.ok(Math.abs(a - b) < 1e-6, `${label}: ${a} vs ${b}`);
  count++;
}

for (let i = 0; i < 1200; i++) {
  const width = i % 2 === 0 ? 640 : 1280;
  const height = i % 2 === 0 ? 480 : 720;
  const x0 = 50 + (i * 13) % 400;
  const y0 = 40 + (i * 17) % 300;
  const size = 20 + (i % 150);
  const skew = (i % 11) - 5;
  const corners = [
    { x: x0, y: y0 },
    { x: x0 + size, y: y0 + skew },
    { x: x0 + size + skew, y: y0 + size },
    { x: x0 - skew, y: y0 + size - skew },
  ];
  const raw = i % 15 === 0
    ? { id: i, corners: corners.slice(0, 3) }
    : i % 15 === 1
      ? null
      : {
          ...(i % 7 === 0 ? {} : { id: i % 32 }),
          corners,
          ...(i % 3 === 0 ? { center: { x: x0 + size * 0.5, y: y0 + size * 0.5 } } : {}),
          ...(i % 4 === 0 ? { pose: { t: [0.1, -0.2, ((i % 20) - 10) * 0.15 || 0.35] } } : {}),
        };
  const exp = oldAsHit(raw, width, height);
  const got = callStrict({ op: 'tagHit', raw, width, height });
  if (exp === null) {
    assert.equal(got, null, `null hit ${i}`);
    count++;
    continue;
  }
  assert.equal(got.id, exp.id, `id ${i}`);
  assert.equal(got.mm, exp.mm, `mm ${i}`);
  assert.equal(got.cm, exp.cm, `cm ${i}`);
  assert.equal(got.offsetX, exp.offsetX, `ox ${i}`);
  assert.equal(got.offsetY, exp.offsetY, `oy ${i}`);
  near(got.distanceMm, exp.distanceMm, `dist ${i}`);
  near(got.center.x, exp.center.x, `cx ${i}`);
  near(got.center.y, exp.center.y, `cy ${i}`);
  assert.deepEqual(got.corners, exp.corners, `corners ${i}`);
  count++;
}

console.log(`camera parity ok (${count} comparisons)`);
