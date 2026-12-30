// 1,200+ side-by-side parity checks: old TS Voice transcript logic vs Strict LukeWeb WASM.
import assert from 'node:assert/strict';
import { callStrict, initStrict } from '../src/strictBridge.ts';

function oldParseVoiceResults(results, resultIndex = 0) {
  let interim = '';
  let finalText = '';
  for (let i = resultIndex; i < results.length; i++) {
    const piece = results[i][0].transcript;
    if (results[i].isFinal) finalText += piece;
    else interim += piece;
  }
  const hasInterim = Boolean(interim);
  const hasFinal = Boolean(finalText);
  const command = hasFinal ? finalText.trim().toLowerCase() : '';
  return { interim, hasInterim, command, hasFinal };
}

await initStrict();

const samples = [
  'home',
  'HOME',
  '  Home  ',
  'Reset Arm',
  'OPEN GRIPPER',
  'close gripper ',
  'Stop',
  'STOP NOW',
  'Move Left 45',
  'move RIGHT 90',
  'Up 10mm',
  'DOWN 20',
  'Forward',
  'Back',
  '  ',
  '',
  'Hello Luke',
  'Angle 123',
  'Wrist Rotate -15',
  '\tTab Home\n',
];

let count = 0;
for (let i = 0; i < 1200; i++) {
  const len = (i % 6) + 1;
  const resultIndex = i % (len + 1);
  const results = [];
  for (let j = 0; j < len; j++) {
    const transcript = samples[(i * 7 + j * 13) % samples.length];
    const isFinal = ((i + j) % 3) === 0;
    const item = [{ transcript }];
    item.isFinal = isFinal;
    results.push(item);
  }
  const items = results.slice(resultIndex).map((r) => ({
    transcript: r[0].transcript,
    isFinal: Boolean(r.isFinal),
  }));
  const exp = oldParseVoiceResults(results, resultIndex);
  const got = callStrict({ op: 'voiceCommand', results: items });
  assert.equal(got.hasInterim, exp.hasInterim, `hasInterim ${i}`);
  assert.equal(got.interim, exp.interim, `interim ${i}`);
  assert.equal(got.hasFinal, exp.hasFinal, `hasFinal ${i}`);
  assert.equal(got.command, exp.command, `command ${i}`);
  count += 4;
}

console.log(`voice parity ok (${count} comparisons)`);
