// Music and sounds of the mini golf template SOMMERBAHN:
//   assets/titel.ogg    title: C major, a lazy summer afternoon, bells, flute and a soft shuffle
//   assets/park.ogg     on the course: G major, plucked bass, off-beat chords and a bell tune
//   assets/sieger.ogg   the award after the last hole: D major, a short march with brass
//   assets/*.wav        putt, schlag, bande, boing, loch, rand, platsch, jubel, landen, sand,
//                       menu_move, menu_select, menu_back, deny
//   node tools/gen-assets/golf-sound.js <template-dir> [--wav] [--ffmpeg <path>]
// OGG needs ffmpeg (--ffmpeg, the environment variable FFMPEG or ffmpeg in PATH); with --wav the
// music is written as WAV. The IDE turns the files into XA and VAG when building.
'use strict';
const fs = require('fs');
const path = require('path');
const { spawnSync } = require('child_process');
const { RATE, midi, pulse, tri, saw0, bell, createSynth, wav } = require('./synth');

const _ = null; // rest

// a bar: [root, [chord notes], melody [[note or null, length in 16ths], ...]]
const TITEL = [
  [48, [64, 67, 72], [[76, 6], [74, 2], [72, 4], [67, 4]]],
  [45, [64, 69, 72], [[69, 6], [72, 2], [76, 8]]],
  [41, [65, 69, 72], [[77, 4], [76, 4], [74, 4], [72, 4]]],
  [43, [62, 67, 71], [[74, 12], [_, 4]]],
  [48, [64, 67, 72], [[76, 6], [79, 2], [81, 4], [79, 4]]],
  [40, [64, 67, 71], [[76, 6], [74, 2], [71, 8]]],
  [41, [65, 69, 72], [[72, 4], [74, 4], [77, 4], [76, 4]]],
  [43, [62, 65, 71], [[74, 8], [71, 4], [_, 4]]],
  [41, [65, 69, 72], [[81, 6], [79, 2], [77, 4], [76, 4]]],
  [40, [64, 67, 71], [[79, 6], [77, 2], [76, 8]]],
  [38, [62, 65, 69], [[74, 4], [77, 4], [81, 4], [79, 4]]],
  [43, [62, 67, 71], [[79, 8], [74, 8]]],
  [48, [64, 67, 72], [[76, 4], [79, 4], [84, 6], [83, 2]]],
  [45, [64, 69, 72], [[81, 4], [79, 4], [76, 8]]],
  [43, [62, 65, 71], [[77, 6], [76, 2], [74, 4], [71, 4]]],
  [48, [64, 67, 72], [[72, 12], [_, 4]]],
];

const PARK = [
  [43, [62, 67, 71], [[74, 4], [_, 2], [74, 2], [76, 4], [74, 4]]],
  [40, [64, 67, 71], [[71, 6], [67, 2], [71, 8]]],
  [36, [64, 67, 72], [[72, 4], [_, 2], [72, 2], [74, 4], [72, 4]]],
  [38, [62, 66, 69], [[69, 12], [_, 4]]],
  [43, [62, 67, 71], [[74, 4], [_, 2], [74, 2], [79, 4], [78, 4]]],
  [40, [64, 67, 71], [[76, 6], [74, 2], [71, 8]]],
  [36, [64, 67, 72], [[72, 4], [76, 4], [74, 4], [72, 4]]],
  [38, [62, 66, 69], [[74, 8], [_, 8]]],
  [36, [64, 67, 72], [[76, 4], [_, 2], [76, 2], [79, 4], [76, 4]]],
  [35, [62, 67, 71], [[74, 6], [71, 2], [67, 8]]],
  [33, [64, 69, 72], [[72, 4], [_, 2], [72, 2], [76, 4], [72, 4]]],
  [38, [62, 66, 69], [[69, 6], [71, 2], [72, 4], [74, 4]]],
  [36, [64, 67, 72], [[76, 4], [79, 4], [81, 4], [79, 4]]],
  [43, [62, 67, 71], [[78, 6], [76, 2], [74, 8]]],
  [38, [62, 66, 72], [[72, 4], [74, 4], [76, 4], [78, 4]]],
  [43, [62, 67, 71], [[79, 8], [_, 8]]],
];

const SIEGER = [
  [50, [62, 66, 69], [[74, 3], [74, 1], [74, 4], [78, 4], [81, 4]]],
  [43, [62, 67, 71], [[83, 6], [81, 2], [79, 8]]],
  [45, [64, 69, 73], [[76, 3], [76, 1], [76, 4], [79, 4], [81, 4]]],
  [50, [62, 66, 69], [[78, 12], [_, 4]]],
  [43, [62, 67, 71], [[79, 3], [79, 1], [79, 4], [83, 4], [86, 4]]],
  [50, [62, 66, 69], [[86, 6], [83, 2], [81, 8]]],
  [45, [64, 69, 73], [[79, 4], [78, 4], [76, 4], [73, 4]]],
  [50, [62, 66, 69], [[74, 12], [_, 4]]],
];

function melody(base, bar, fn) {
  let pos = base;
  for (const [n, len] of bar[2]) {
    if (n !== null) fn(pos, len, n);
    pos += len;
  }
}

function titel() {
  const bars = TITEL;
  const { note, drum, flute, render } = createSynth({ bpm: 104, steps: bars.length * 16, seed: 61 });
  bars.forEach((bar, b) => {
    const base = b * 16;
    const [root, chord] = bar;
    const late = b >= 8;
    // bells walk up the chord, a soft bass on one and the "and" of two
    const tones = [chord[0] - 12, chord[1] - 12, chord[2] - 12, chord[0], chord[1], chord[2], chord[1], chord[0]];
    for (let k = 0; k < 16; k += 2) note(base + k, 3, midi(tones[(k / 2) % 8]), bell, 0.05, { release: 0.25 });
    note(base, 6, midi(root - 12), tri, 0.2, { release: 0.15 });
    note(base + 6, 2, midi(root - 5), tri, 0.14, { release: 0.1 });
    note(base + 8, 8, midi(root - 12), tri, 0.18, { release: 0.2 });
    melody(base, bar, (pos, len, n) => {
      note(pos, len, midi(n), flute, 0.13, { vibrato: 0.01, attack: 0.05, release: 0.14 });
      if (late) note(pos, len, midi(n - 12), bell, 0.03, { release: 0.2 });
    });
    drum(base, 'kick');
    drum(base + 8, 'kick');
    for (const k of [4, 12]) drum(base + k, 'rim');
    for (let k = 2; k < 16; k += 4) drum(base + k, 'hat');
  });
  return render(0.8);
}

function park() {
  const bars = PARK;
  const { note, drum, render } = createSynth({ bpm: 96, steps: bars.length * 16 * 2, seed: 62 });
  // twice through, the second time with a counter line
  for (let pass = 0; pass < 2; pass++)
    bars.forEach((bar, b0) => {
      const b = pass * bars.length + b0;
      const base = b * 16;
      const [root, chord] = bar;
      // plucked bass: root, fifth, octave
      for (const [k, d] of [[0, 0], [6, 7], [8, 12], [14, 7]]) note(base + k, 2, midi(root + d - 12), tri, 0.2, { release: 0.06 });
      // chords on the off-beats
      for (const k of [2, 6, 10, 14]) for (const n of chord) note(base + k, 2, midi(n - 12), pulse(0.25), 0.02, { release: 0.05 });
      melody(base, bar, (pos, len, n) => {
        note(pos, len, midi(n), bell, 0.11, { release: 0.18 });
        note(pos, len, midi(n + 12), bell, 0.025, { release: 0.15 });
      });
      if (pass === 1) for (let k = 0; k < 16; k += 4) note(base + k, 3, midi(chord[(k / 4) % 3] + 12), pulse(0.5), 0.018, { attack: 0.02, release: 0.1 });
      drum(base, 'kick');
      drum(base + 10, 'kick');
      drum(base + 4, 'rim');
      drum(base + 12, 'rim');
      for (let k = 0; k < 16; k += 2) drum(base + k + 1, 'hat');
    });
  return render(0.8);
}

function sieger() {
  const bars = SIEGER;
  const { note, drum, render } = createSynth({ bpm: 118, steps: bars.length * 16 + 8, seed: 63 });
  bars.forEach((bar, b) => {
    const base = b * 16;
    const [root, chord] = bar;
    for (const k of [0, 4, 8, 12]) note(base + k, 3, midi(root - 12 + (k % 8 ? 7 : 0)), tri, 0.22, { release: 0.08 });
    for (const k of [2, 6, 10, 14]) for (const n of chord) note(base + k, 2, midi(n - 12), pulse(0.5), 0.022, { release: 0.06 });
    melody(base, bar, (pos, len, n) => {
      note(pos, len, midi(n), pulse(0.25), 0.075, { vibrato: 0.006, attack: 0.02, release: 0.1 });
      note(pos, len, midi(n - 12), saw0, 0.03, { attack: 0.03, release: 0.1 });
    });
    for (const k of [0, 8]) drum(base + k, 'kick');
    for (const k of [4, 12]) drum(base + k, 'snare');
    if (b % 2 === 1) { drum(base + 14, 'snare'); drum(base + 15, 'snare'); }
    if (b === 0 || b === 4) drum(base, 'crash');
  });
  const end = bars.length * 16;
  for (const n of [62, 66, 69, 74]) note(end, 8, midi(n), pulse(0.25), 0.06, { attack: 0.02, release: 0.4 });
  drum(end, 'crash');
  return render(0.84);
}

// ---- sounds ------------------------------------------------------------------------------------

let seed = 9001;
const noise = () => ((seed = (seed * 1103515245 + 12345) & 0x7fffffff) / 0x3fffffff) - 1;
const buffer = (seconds) => new Float32Array(Math.round(seconds * RATE));

function normalize(out, level = 0.9) {
  let peak = 0;
  for (const v of out) peak = Math.max(peak, Math.abs(v));
  return wav(out, level / (peak || 1));
}

/** Adds fn(t, i) to out[] from t = 0. */
function fill(out, fn, from = 0) {
  for (let i = Math.round(from * RATE); i < out.length; i++) out[i] += fn(i / RATE - from, i);
  return out;
}

/** a hollow click: the putter hits the ball (f = pitch, hard = more crack) */
function tock(f, hard, len = 0.16) {
  const out = buffer(len);
  let lp = 0;
  fill(out, (t) => {
    lp += (noise() - lp) * 0.5;
    return Math.sin(2 * Math.PI * f * t) * Math.exp(-t * 55) + Math.sin(2 * Math.PI * f * 2.7 * t) * 0.3 * Math.exp(-t * 90) + lp * hard * Math.exp(-t * 160);
  });
  return out;
}

const putt = () => normalize(tock(880, 0.5), 0.7);
const schlag = () => normalize(tock(1040, 1.4, 0.2), 0.85);

function bande() {
  // the ball hits the rail: a wooden knock
  const out = buffer(0.14);
  fill(out, (t) => Math.sin(2 * Math.PI * 420 * t) * Math.exp(-t * 45) + Math.sin(2 * Math.PI * 1130 * t) * 0.25 * Math.exp(-t * 80) + noise() * 0.3 * Math.exp(-t * 200));
  return normalize(out, 0.75);
}

function boing() {
  // a bumper post: a spring that wobbles down in pitch
  const out = buffer(0.45);
  let ph = 0;
  fill(out, (t) => {
    ph += (300 + 220 * Math.exp(-t * 8) + 40 * Math.sin(t * 70) * Math.exp(-t * 4)) / RATE;
    return Math.sin(2 * Math.PI * ph) * Math.exp(-t * 7) + noise() * 0.2 * Math.exp(-t * 120);
  });
  return normalize(out, 0.7);
}

function loch() {
  // into the hole: it rattles down the cup and lands with a hollow plop
  const out = buffer(0.5);
  for (const [at, f, g] of [[0, 1500, 0.4], [0.06, 1320, 0.35], [0.1, 1180, 0.3], [0.13, 1050, 0.25]]) {
    fill(out, (t) => (t < 0.05 ? Math.sin(2 * Math.PI * f * t) * Math.exp(-t * 90) * g : 0), at);
  }
  fill(out, (t) => Math.sin(2 * Math.PI * (210 - 90 * t) * t) * Math.exp(-t * 14) * 0.9 + Math.sin(2 * Math.PI * 520 * t) * Math.exp(-t * 30) * 0.2, 0.17);
  return normalize(out, 0.8);
}

function rand() {
  // the ball runs round the lip and out
  const out = buffer(0.3);
  for (let k = 0; k < 5; k++) fill(out, (t) => (t < 0.04 ? Math.sin(2 * Math.PI * (1800 - k * 90) * t) * Math.exp(-t * 110) * (0.5 - k * 0.07) : 0), k * 0.045);
  return normalize(out, 0.6);
}

function platsch() {
  // into the water: a splash and a bloop
  const out = buffer(0.6);
  let lp = 0;
  let ph = 0;
  fill(out, (t) => {
    lp += (noise() - lp) * (0.5 * Math.exp(-t * 7) + 0.05);
    ph += (240 + 500 * Math.exp(-t * 20)) / RATE;
    return lp * 1.4 * Math.min(1, t / 0.01) * Math.exp(-t * 5) + Math.sin(2 * Math.PI * ph) * 0.4 * Math.exp(-t * 12);
  });
  return normalize(out, 0.8);
}

function jubel() {
  // a few people clap and a little tune goes up
  const out = buffer(1.6);
  let s = 77;
  const r = () => ((s = (s * 1103515245 + 12345) & 0x7fffffff) / 0x7fffffff);
  for (let k = 0; k < 70; k++) {
    const at = r() * 1.3;
    const g = (0.5 + r() * 0.5) * (1 - at / 1.6);
    let lp = 0;
    fill(out, (t) => {
      if (t > 0.03) return 0;
      lp += (noise() - lp) * 0.6;
      return lp * g * Math.exp(-t * 140);
    }, at);
  }
  [72, 76, 79, 84].forEach((n, k) => {
    const f = midi(n);
    fill(out, (t) => (Math.sin(2 * Math.PI * f * t) * 0.6 + Math.sin(2 * Math.PI * f * 2 * t) * 0.15) * Math.exp(-t * 4) * 0.5, k * 0.09);
  });
  return normalize(out, 0.8);
}

function landen() {
  // the ball lands on the carpet after a jump: a soft thud
  const out = buffer(0.16);
  let lp = 0;
  fill(out, (t) => {
    lp += (noise() - lp) * 0.2;
    return Math.sin(2 * Math.PI * (130 - 200 * t) * t) * Math.exp(-t * 30) + lp * 0.6 * Math.exp(-t * 50);
  });
  return normalize(out, 0.75);
}

function sand() {
  // the ball runs into the sand: a dry scrunch
  const out = buffer(0.28);
  let prev = 0;
  let lp = 0;
  fill(out, (t) => {
    const w = noise();
    const hp = w - prev;
    prev = w;
    lp += (hp - lp) * 0.35;
    return lp * (0.6 + 0.4 * Math.sin(t * 160)) * Math.min(1, t / 0.02) * Math.exp(-t * 9);
  });
  return normalize(out, 0.6);
}

function blip(freqs, len, wave, gain) {
  const out = buffer(len * freqs.length);
  const n = Math.round(len * RATE);
  freqs.forEach((f, k) => {
    let ph = 0;
    for (let i = 0; i < n; i++) {
      const t = i / RATE;
      ph += f / RATE;
      out[k * n + i] += wave(ph) * Math.min(1, t / 0.003) * Math.exp(-t * (4 / len)) * gain;
    }
  });
  return normalize(out, 0.6);
}

const SOUNDS = {
  putt,
  schlag,
  bande,
  boing,
  loch,
  rand,
  platsch,
  jubel,
  landen,
  sand,
  menu_move: () => blip([1319], 0.045, tri, 1),
  menu_select: () => blip([880, 1319], 0.07, pulse(0.5), 1),
  menu_back: () => blip([988, 659], 0.07, pulse(0.5), 1),
  deny: () => blip([156, 147], 0.09, pulse(0.5), 1),
};

function encode(wavBuf, out, ffmpeg) {
  if (out.endsWith('.wav')) return fs.writeFileSync(out, wavBuf);
  const res = spawnSync(ffmpeg, ['-y', '-loglevel', 'error', '-f', 'wav', '-i', 'pipe:0', '-c:a', 'libvorbis', '-q:a', '4', out], { input: wavBuf });
  if (res.status !== 0) throw new Error('ffmpeg ist fehlgeschlagen' + (res.error ? ': ' + res.error.message : ': ' + res.stderr));
}

const args = process.argv.slice(2);
const dir = args.find((a, i) => !a.startsWith('--') && args[i - 1] !== '--ffmpeg');
if (!dir) {
  console.error('Aufruf: node tools/gen-assets/golf-sound.js <Vorlagen-Ordner> [--wav] [--ffmpeg <Pfad>]');
  process.exit(1);
}
const fi = args.indexOf('--ffmpeg');
const ffmpeg = fi >= 0 ? args[fi + 1] : process.env.FFMPEG || 'ffmpeg';
const ext = args.includes('--wav') ? '.wav' : '.ogg';
const assets = path.join(dir, 'assets');
fs.mkdirSync(assets, { recursive: true });
for (const [name, fn] of [['titel', titel], ['park', park], ['sieger', sieger]]) {
  const data = fn();
  encode(data, path.join(assets, name + ext), ffmpeg);
  console.log(`${name}${ext}: ${((data.length - 44) / 2 / RATE).toFixed(1)} s`);
}
let total = 0;
for (const [name, fn] of Object.entries(SOUNDS)) {
  const data = fn();
  fs.writeFileSync(path.join(assets, name + '.wav'), data);
  total += (data.length - 44) / 2 / RATE;
  console.log(`${name}.wav: ${((data.length - 44) / 2 / RATE).toFixed(2)} s`);
}
console.log(`Sounds zusammen: ${total.toFixed(1)} s (VAG etwa ${Math.round((total * RATE * 16) / 28 / 1024)} KB)`);
