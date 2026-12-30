// 2,500+ side-by-side parity checks: old TS Assembly / LukeLive / prompt / PCM logic vs Strict LukeWeb WASM.
import assert from 'node:assert/strict';
import { callStrict, initStrict } from '../src/strictBridge.ts';
import { LUKE_ASSEMBLY_PROMPT } from '../src/assembly/luke-assembly-prompt.ts';

const STEPS = [
  { id: 'luke-overview', name: 'Overview', label: 'Overview' },
  { id: 'luke-step-1', name: 'Lead Screw', label: 'Step 1: Lead Screw' },
  { id: 'luke-step-2', name: 'Fasten Screws', label: 'Step 2: Fasten Screws' },
  { id: 'luke-step-3', name: 'First Rod', label: 'Step 3: First Rod' },
  { id: 'luke-step-4', name: 'Slide Arm', label: 'Step 4: Slide Arm' },
  { id: 'luke-step-5', name: 'Cable Chain', label: 'Step 5: Cable Chain' },
  { id: 'luke-step-6', name: 'Carbon Rods', label: 'Step 6: Carbon Rods' },
  { id: 'luke-step-7', name: 'Top Plate', label: 'Step 7: Top Plate' },
  { id: 'luke-step-8', name: 'Top Bearing', label: 'Step 8: Top Bearing' },
  { id: 'luke-step-9', name: 'E-Ring', label: 'Step 9: E-Ring' },
  { id: 'luke-step-10', name: 'Top Cover', label: 'Step 10: Top Cover' },
  { id: 'luke-step-11', name: 'Gripper', label: 'Step 11: Gripper' },
  { id: 'luke-step-12', name: 'Column Cover', label: 'Step 12: Column Cover' },
  { id: 'luke-step-13', name: 'Power on', label: 'Step 13: Power on' },
  { id: 'luke-step-14', name: 'Wi-Fi Setup', label: 'Step 14: Wi-Fi Setup' },
];

const GREETING_NUDGE =
  'Greet me now with the localized equivalent of: Hi, I am Luke, I can guide you through the assembly of the robot arm. Do not scroll or change the picture. Stay at the top. Do not name parts or steps yet.';
const START_RE = /^\s*(start|let'?s go|begin|los)\b/i;

function oldIsHiddenNudge(s) {
  return (
    s.startsWith('Greet me now') ||
    s.startsWith('Speak ONLY this') ||
    s.startsWith('Describe the overview') ||
    s.startsWith('Continue immediately with') ||
    GREETING_NUDGE.startsWith(s)
  );
}

function oldVoiceCloseNote(ev) {
  if (ev.code === 1000 || ev.code === 1001 || ev.code === 1002) return '';
  const why = (ev.reason || '').trim();
  if (why) return `Voice service disconnected (${ev.code}): ${why}`;
  if (ev.code === 1006) {
    return 'Voice service disconnected — the browser blocked the socket, or the session was rejected.';
  }
  if (ev.code === 1008) return 'Voice service disconnected: session rejected.';
  if (ev.code === 1011) return 'Voice service disconnected: server error.';
  return `Voice service disconnected (WebSocket ${ev.code}).`;
}

function oldSectionId(raw) {
  const s = String(raw || '').trim().toLowerCase().replace(/^#/, '');
  if (s === 'overview' || s === '0' || s === '00' || s === 'luke-overview') return 'luke-overview';
  if (s === 'poweron' || s === 'power-on' || s === 'power' || s === '13' || s === 'luke-step-13') return 'luke-step-13';
  if (s === 'wifi' || s === 'wi-fi' || s === 'connect' || s === '14' || s === 'luke-step-14') return 'luke-step-14';
  const n = s.match(/(\d{1,2})/);
  const num = n ? Number(n[1]) : 0;
  if (num >= 1 && num <= 14) return `luke-step-${num}`;
  if (num === 16) return 'luke-step-13';
  if (num === 17) return 'luke-step-14';
  return 'luke-overview';
}

function oldIsAssemblyAnchor(raw) {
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

function oldFindStepIndex(target) {
  if (typeof target === 'number') {
    return Math.max(0, Math.min(STEPS.length - 1, target));
  }
  const id = oldSectionId(target);
  const idx = STEPS.findIndex((s) => s.id === id);
  return idx >= 0 ? idx : 0;
}

function oldTidySpeech(s) {
  return s
    .replace(/java\s*\.\s*lang\s*\.\s*String@[0-9a-fA-F]+/gi, '')
    .replace(/\bString@[0-9a-fA-F]+\b/g, '')
    .replace(/([.,!?;:])(?=[A-Za-zÀ-ÖØ-öø-ÿ])/g, '$1 ')
    .replace(/\s+([.,!?;:])/g, '$1')
    .replace(/\s{2,}/g, ' ')
    .trim();
}

function oldJoinTranscript(prev, chunk) {
  if (!chunk) return prev;
  if (!prev) return oldTidySpeech(chunk);
  if (chunk.startsWith(prev)) return oldTidySpeech(chunk);
  if (prev.endsWith(chunk.trim()) && chunk.trim().length < prev.length) return oldTidySpeech(prev);
  const first = chunk[0] ?? '';
  const last = prev.slice(-1);
  if (/[.,!?;:)'"]/.test(first)) return oldTidySpeech(prev.replace(/\s+$/, '') + chunk.replace(/^\s+/, ''));
  if (/\s/.test(last) || /\s/.test(first)) {
    return oldTidySpeech(prev.replace(/\s+$/, '') + ' ' + chunk.replace(/^\s+/, ''));
  }
  return oldTidySpeech(prev + ' ' + chunk.replace(/^\s+/, ''));
}

const STEP_HINTS = {
  de: {
    step13:
      'Stecken Sie das mitgelieferte 24V-Netzteil in eine Steckdose und verbinden Sie dann den DC-Stecker mit der Rückseite der Basis unter dem weißen Aufkleber.',
    step14:
      'Öffnen Sie die WLAN-Einstellungen Ihres Geräts und wählen Sie das Netzwerk Luke-<id> aus. Dadurch wird automatisch http://4.3.2.1 geöffnet, um Ihr WLAN zu konfigurieren.',
  },
  es: {
    step13:
      'Enchufe la fuente de alimentación de 24V incluida a una toma de corriente y luego conecte el conector de CC en la parte posterior de la base debajo de la pegatina blanca.',
    step14:
      'Abra la configuración de Wi-Fi de su dispositivo y seleccione la red Luke-<id>, que abrirá automáticamente http://4.3.2.1 para configurar su Wi-Fi.',
  },
  fr: {
    step13:
      "Branchez le bloc d'alimentation 24V fourni sur une prise murale, puis connectez la prise CC à l'arrière de la base sous l'autocollant blanc.",
    step14:
      'Ouvrez les paramètres Wi-Fi de votre appareil et sélectionnez le réseau Luke-<id>, ce qui ouvrira automatiquement http://4.3.2.1 pour configurer votre Wi-Fi.',
  },
  en: {
    step13:
      'Plug the included 24V power brick into a wall socket, then connect the DC plug into the back of the base under the white sticker.',
    step14:
      'Open your device Wi-Fi setting and select the Luke-<id> network, which will open http://4.3.2.1 automatically to configure your Wi-Fi.',
  },
};

function oldGetStepHint(step, locale) {
  const lang = (locale || 'en').slice(0, 2).toLowerCase();
  const dict = STEP_HINTS[lang] || STEP_HINTS.en;
  return step === 13 ? dict.step13 : dict.step14;
}

function oldGetStepScript(step, locale) {
  const k = String(step).toLowerCase().replace(/^luke-step-|^step-|^#/, '');
  const target = k === '0' || k === 'luke-overview' || k === 'overview' ? 'overview' : k;
  const lang = (locale || 'en').slice(0, 2).toLowerCase();
  if (target === '13' && lang !== 'en') return oldGetStepHint(13, lang);
  if (target === '14' && lang !== 'en') return oldGetStepHint(14, lang);
  const regex = new RegExp('^-\\s*' + target + '\\s*\\/[^:]+:\\s*(.+)$', 'm');
  const match = LUKE_ASSEMBLY_PROMPT.match(regex);
  return match ? match[1].replace(' Check: ', ' ').trim() : '';
}

function oldHandleTools(toolCall) {
  const sections = [];
  const replies = [];
  for (const fc of toolCall.functionCalls || []) {
    let args = fc.args;
    if (typeof args === 'string') {
      try {
        args = JSON.parse(args);
      } catch {
        args = {};
      }
    }
    const section = args?.section || '';
    let id = '';
    if (fc.name === 'show_section') {
      id = oldSectionId(section);
      sections.push(id);
    }
    replies.push({
      name: fc.name || 'show_section',
      id: fc.id,
      response: { result: id || 'ok' },
    });
  }
  return { sections, replies };
}

function oldDownsample(input, fromRate, toRate) {
  if (fromRate === toRate) return Array.from(input);
  const ratio = fromRate / toRate;
  const out = new Float32Array(Math.floor(input.length / ratio));
  for (let i = 0; i < out.length; i++) out[i] = input[Math.floor(i * ratio)] ?? 0;
  return Array.from(out);
}

function oldFloatToPcm16(input) {
  const out = new Uint8Array(input.length * 2);
  const view = new DataView(out.buffer);
  for (let i = 0; i < input.length; i++) {
    const s = Math.max(-1, Math.min(1, input[i] ?? 0));
    view.setInt16(i * 2, s < 0 ? s * 0x8000 : s * 0x7fff, true);
  }
  return Array.from(out);
}

function oldResampleLinear(input, fromRate, toRate) {
  if (fromRate === toRate) return Array.from(input);
  const ratio = fromRate / toRate;
  const out = new Float32Array(Math.max(1, Math.floor(input.length / ratio)));
  for (let i = 0; i < out.length; i++) {
    const x = i * ratio;
    const i0 = Math.floor(x);
    const i1 = Math.min(i0 + 1, input.length - 1);
    const f = x - i0;
    out[i] = (input[i0] ?? 0) * (1 - f) + (input[i1] ?? 0) * f;
  }
  return Array.from(out);
}

await initStrict();
let count = 0;

// 1. sectionId + isAssemblyAnchor (400 comparisons)
const rawSections = [
  'overview', '0', '00', 'luke-overview', '#overview', ' poweron ', 'power-on', 'power',
  'wifi', 'wi-fi', 'connect', '#wifi', '#poweron', '1', '2', '3', '4', '5', '6', '7',
  '8', '9', '10', '11', '12', '13', '14', '15', '16', '17', '99', 'luke-step-1',
  'luke-step-12', 'luke-step-14', 'luke-step-0', 'step-4', 'step-13', 'step-15',
  'control', 'home', '', '   ', '#luke-step-9', 'STEP-7', 'Step 11', '01', '007',
  'assembly', 'setup', 'bad99x', 'step-0', 'step-05', '1abc', 'a14b', 'foo18bar',
];
for (let i = 0; i < 200; i++) {
  const raw = rawSections[i % rawSections.length];
  assert.equal(callStrict({ op: 'sectionId', raw }), oldSectionId(raw), `sectionId ${raw}`);
  assert.equal(callStrict({ op: 'isAssemblyAnchor', raw }), oldIsAssemblyAnchor(raw), `anchor ${raw}`);
  count += 2;
}

// 2. voiceCloseNote (200 comparisons)
const closeCases = [
  [1000, ''], [1000, 'ok'], [1001, 'going away'], [1002, ''], [1002, 'idle'],
  [1006, ''], [1006, '  blocked  '], [1008, ''], [1008, 'policy'], [1011, ''],
  [1011, 'crash'], [4000, ''], [4001, 'quota exceeded'], [1005, '   '],
];
for (let i = 0; i < 200; i++) {
  const [code, reason] = closeCases[i % closeCases.length];
  assert.equal(callStrict({ op: 'voiceCloseNote', code, reason }), oldVoiceCloseNote({ code, reason }), `close ${i}`);
  count++;
}

// 3. tidySpeech & joinTranscript (400 comparisons)
const speechPrev = [
  '', 'Hello', 'Hello world', 'Step 1:', 'Insert rod ', 'Is it flush?',
  'Check ', 'java.lang.String@1a2b3c', 'Hi,', 'Open Wi-Fi',
];
const speechChunk = [
  '', 'Hello world today', '!', '.', ', next step', '  fasten screws.Check now ',
  'java . lang . String@deadBEEF hello', 'String@cafebabe world', 'world', '  please',
  'hello!world;test:ok?yes', '   lots   of   spaces  ', 'Übernahme,fertig',
];
for (let i = 0; i < 200; i++) {
  const prev = speechPrev[i % speechPrev.length];
  const chunk = speechChunk[(i * 3) % speechChunk.length];
  assert.equal(callStrict({ op: 'tidySpeech', text: chunk }), oldTidySpeech(chunk), `tidy ${i}`);
  assert.equal(callStrict({ op: 'joinTranscript', prev, chunk }), oldJoinTranscript(prev, chunk), `join ${i}`);
  count += 2;
}

// 4. classifySpeech (200 comparisons)
const utterances = [
  'start', '  Start now', "let's go", 'lets go', 'BEGIN', 'los gehts',
  'starting later', 'Greet me now with the localized equivalent of: Hi',
  'Greet me now', 'Speak ONLY this sentence', 'Describe the overview now',
  'Continue immediately with step 4.', 'Greet me', 'Yes it is flush', '', '   ',
];
for (let i = 0; i < 200; i++) {
  const text = utterances[i % utterances.length];
  const got = callStrict({ op: 'classifySpeech', text });
  assert.equal(got.isStart, START_RE.test(text), `isStart ${i}`);
  assert.equal(got.isHidden, oldIsHiddenNudge(text), `isHidden ${i}`);
  count += 2;
}

// 5. findStepIndex, stepHint, stepScript (450 comparisons)
const targets = [-5, 0, 1, 7, 13, 14, 99, 'overview', 'luke-overview', '1', '12', 'poweron', 'wifi', '16', 'bad'];
const locales = ['en', 'de', 'es', 'fr', 'de-DE', 'es-ES', 'fr-CA', 'ja', '', undefined];
for (let i = 0; i < 150; i++) {
  const target = targets[i % targets.length];
  const stepNum = i % 2 === 0 ? 13 : 14;
  const locale = locales[i % locales.length];
  const scriptKey = targets[3 + (i % (targets.length - 3))];
  assert.equal(callStrict({ op: 'findStepIndex', target }), oldFindStepIndex(target), `stepIdx ${i}`);
  assert.equal(callStrict({ op: 'stepHint', step: stepNum, locale: locale ?? '' }), oldGetStepHint(stepNum, locale), `hint ${i}`);
  assert.equal(callStrict({ op: 'stepScript', step: scriptKey, locale: locale ?? '' }), oldGetStepScript(scriptKey, locale), `script ${i}`);
  count += 3;
}

// 6. handleLiveTools (100 comparisons)
for (let i = 0; i < 100; i++) {
  const sec = rawSections[i % rawSections.length];
  const toolCall = {
    functionCalls: [
      {
        name: i % 5 === 0 ? 'other_tool' : 'show_section',
        id: `fc_${i}`,
        args: i % 3 === 0 ? JSON.stringify({ section: sec }) : i % 4 === 0 ? '{bad' : { section: sec },
      },
    ],
  };
  assert.deepEqual(callStrict({ op: 'handleLiveTools', toolCall }), oldHandleTools(toolCall), `tools ${i}`);
  count++;
}

// 7. Audio DSP: downsample, floatToPcm16, resampleLinear (600+ comparisons)
for (let i = 0; i < 100; i++) {
  const len = 8 + (i % 16);
  const samples = Array.from({ length: len }, (_, k) => Math.sin(k * 0.4 + i) * (i % 3 === 0 ? 1.4 : 0.7));
  const fromRate = i % 2 === 0 ? 48000 : 44100;
  const toRate = i % 3 === 0 ? 16000 : 24000;

  const gotDown = callStrict({ op: 'downsample', samples, fromRate, toRate });
  const expDown = oldDownsample(samples, fromRate, toRate);
  assert.equal(gotDown.length, expDown.length, `down len ${i}`);
  for (let k = 0; k < expDown.length; k++) {
    assert.ok(Math.abs(gotDown[k] - expDown[k]) < 1e-5, `down ${i}:${k}`);
    count++;
  }

  const gotPcm = callStrict({ op: 'floatToPcm16', samples });
  const expPcm = oldFloatToPcm16(samples);
  assert.deepEqual(gotPcm, expPcm, `pcm ${i}`);
  count += expPcm.length;

  const gotRes = callStrict({ op: 'resampleLinear', samples, fromRate: 24000, toRate: fromRate });
  const expRes = oldResampleLinear(samples, 24000, fromRate);
  assert.equal(gotRes.length, expRes.length, `res len ${i}`);
  for (let k = 0; k < expRes.length; k++) {
    assert.ok(Math.abs(gotRes[k] - expRes[k]) < 1e-5, `res ${i}:${k}`);
    count++;
  }
}

console.log(`assembly parity ok (${count} comparisons)`);
