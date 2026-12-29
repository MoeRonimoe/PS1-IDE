// Music and sounds of the stealth template KATZENSPRUNG (a villa on a lake, autumn 1928):
//   assets/titel.ogg     title and end: a slow night tune for muted trumpet, piano and brushes in D minor
//   assets/schleichen.ogg the levels: a pizzicato bass that creeps, a clarinet now and then, E minor
//   assets/alarm.ogg     when the house is awake: fast bass, snare, brass stabs in C minor
//   assets/*.wav         schritt (parquet, stone), kies (gravel), knarren (floorboard), tuerklinke, klick (switch),
//                        schloss (a pin sets), dietrich (the pick slips), zahlenrad (dial click),
//                        tresor_auf, aufheben, aethertuch (the cloth), schnarchen, hm (a guard wonders),
//                        he (a guard has seen her), pfeife (the whistle), bellen, wurf, aufprall (the
//                        pebble lands), platsch, erwischt, uhr (the clock strikes), klingel (alarm bell),
//                        seite, menu_move, menu_select
//   node tools/gen-assets/sneak-sound.js <template-dir> [--wav] [--ffmpeg <path>]
// OGG needs ffmpeg (--ffmpeg, the environment variable FFMPEG or ffmpeg in PATH); with --wav the
// music is written as WAV. The IDE turns the files into XA and VAG when building.
'use strict';
const fs = require('fs');
const path = require('path');
const { spawnSync } = require('child_process');
const { RATE, midi, pulse, tri, saw0, bell, createSynth, wav } = require('./synth');

const _ = null; // rest

function melody(base, bar, fn) {
  let pos = base;
  for (const [n, len] of bar[2]) {
    if (n !== null) fn(pos, len, n);
    pos += len;
  }
}

// a muted trumpet: a narrow pulse with a soft fundamental; the clarinet: odd harmonics
const mute = (ph) => pulse(0.18)(ph) * 0.35 + Math.sin(2 * Math.PI * ph) * 0.45 + Math.sin(6 * Math.PI * ph) * 0.2;
const clarinet = (ph) => Math.sin(2 * Math.PI * ph) * 0.6 + Math.sin(6 * Math.PI * ph) * 0.28 + Math.sin(10 * Math.PI * ph) * 0.12;
const brass = (ph) => pulse(0.3)(ph) * 0.45 + saw0(ph) * 0.25 + Math.sin(2 * Math.PI * ph) * 0.3;
const piano = (ph) => bell(ph) * 0.7 + tri(ph * 2) * 0.15;

// a bar: [root, [chord], melody [[note or null, length in 16ths], ...]]
const TITEL = [
  [38, [62, 65, 69, 72], [[_, 2], [69, 2], [72, 4], [74, 6], [72, 2]]],
  [43, [62, 65, 67, 71], [[71, 4], [69, 4], [67, 8]]],
  [36, [60, 64, 67, 71], [[_, 2], [67, 2], [71, 4], [72, 6], [74, 2]]],
  [45, [61, 64, 67, 69], [[73, 12], [_, 4]]],
  [38, [62, 65, 69, 72], [[_, 2], [77, 2], [76, 4], [74, 4], [72, 4]]],
  [34, [62, 65, 69, 70], [[74, 6], [70, 2], [69, 8]]],
  [40, [62, 64, 67, 70], [[67, 4], [69, 4], [70, 4], [73, 4]]],
  [45, [61, 64, 67, 69], [[74, 12], [_, 4]]],
];

const SCHLEICHEN = [
  [40, [59, 64, 67], [[_, 8], [71, 2], [72, 2], [71, 4]]],
  [40, [59, 64, 67], [[_, 16]]],
  [36, [60, 64, 67], [[_, 8], [72, 2], [74, 2], [72, 4]]],
  [35, [59, 63, 66], [[71, 8], [_, 8]]],
  [40, [59, 64, 67], [[_, 4], [76, 2], [_, 2], [74, 2], [72, 2], [71, 4]]],
  [33, [60, 64, 69], [[_, 16]]],
  [36, [60, 64, 67], [[69, 4], [71, 4], [72, 4], [74, 4]]],
  [35, [59, 63, 66], [[75, 12], [_, 4]]],
];

const ALARM = [
  [36, [60, 63, 67], [[72, 2], [_, 2], [72, 2], [75, 2], [_, 2], [74, 2], [72, 4]]],
  [36, [60, 63, 67], [[70, 4], [67, 4], [_, 8]]],
  [32, [56, 60, 63], [[68, 2], [_, 2], [68, 2], [72, 2], [_, 2], [70, 2], [68, 4]]],
  [31, [55, 59, 62], [[67, 8], [_, 8]]],
  [36, [60, 63, 67], [[79, 2], [_, 2], [79, 2], [78, 2], [_, 2], [75, 2], [72, 4]]],
  [41, [60, 65, 68], [[77, 4], [75, 4], [72, 8]]],
  [32, [56, 60, 63], [[68, 4], [70, 4], [71, 4], [74, 4]]],
  [31, [55, 59, 62], [[71, 12], [_, 4]]],
];

function titel() {
  const bars = TITEL;
  const { note, drum, render } = createSynth({ bpm: 76, steps: bars.length * 16 * 2, seed: 91 });
  for (let pass = 0; pass < 2; pass++)
    bars.forEach((bar, b0) => {
      const base = (pass * bars.length + b0) * 16;
      const [root, chord] = bar;
      // a walking bass on the beats, the piano on 1 and the "and" of 2, brushes, the trumpet
      [0, 4, 8, 12].forEach((k, i) => note(base + k, 3, midi(root - 12 + [0, 7, 12, 10][i]), tri, 0.15, { attack: 0.01, release: 0.12 }));
      for (const k of [0, 6]) for (const n of chord) note(base + k, 5, midi(n), piano, 0.022, { release: 0.4 });
      for (let k = 0; k < 16; k += 4) drum(base + k + 2, 'hat');
      melody(base, bar, (pos, len, n) => note(pos, len, midi(n), mute, 0.06, { vibrato: 0.007, attack: 0.05, release: 0.25 }));
      if (pass === 1 && b0 === bars.length - 1) note(base, 16, midi(86), bell, 0.03, { release: 1.4 });
    });
  return render(0.8);
}

function schleichen() {
  const bars = SCHLEICHEN;
  const { note, drum, render } = createSynth({ bpm: 92, steps: bars.length * 16 * 2, seed: 92 });
  for (let pass = 0; pass < 2; pass++)
    bars.forEach((bar, b0) => {
      const base = (pass * bars.length + b0) * 16;
      const [root, chord] = bar;
      // tiptoe: plucked bass on 1, the "and" of 2 and on 4, a soft pad, a clarinet that peeks out
      for (const [k, d] of [[0, 0], [6, 7], [12, 12], [14, 10]]) note(base + k, 1, midi(root - 12 + d), tri, 0.17, { attack: 0.004, release: 0.06 });
      for (const n of chord) note(base, 16, midi(n - 12), clarinet, 0.008, { attack: 0.9, release: 0.9 });
      melody(base, bar, (pos, len, n) => note(pos, len, midi(n), clarinet, 0.045, { vibrato: 0.006, attack: 0.04, release: 0.2 }));
      for (const k of [4, 12]) drum(base + k, 'rim');
      if (pass === 1) for (let k = 2; k < 16; k += 4) drum(base + k, 'hat');
    });
  return render(0.8);
}

function alarm() {
  const bars = ALARM;
  const { note, drum, render } = createSynth({ bpm: 150, steps: bars.length * 16 * 2, seed: 93 });
  for (let pass = 0; pass < 2; pass++)
    bars.forEach((bar, b0) => {
      const base = (pass * bars.length + b0) * 16;
      const [root, chord] = bar;
      for (let k = 0; k < 16; k += 2) note(base + k, 1, midi(root - 12 + (k % 8 === 6 ? 7 : 0)), saw0, 0.07, { release: 0.03 });
      for (const k of [0, 3, 10]) for (const n of chord) note(base + k, 2, midi(n), brass, 0.018, { release: 0.05 });
      melody(base, bar, (pos, len, n) => note(pos, len, midi(n), mute, 0.055, { vibrato: 0.004, attack: 0.01, release: 0.06 }));
      for (const k of [0, 8, 10]) drum(base + k, 'kick');
      for (const k of [4, 12]) drum(base + k, 'snare');
      for (let k = 0; k < 16; k += 2) drum(base + k + 1, 'hat');
      if (b0 === 0) drum(base, 'crash');
    });
  return render(0.84);
}

// ---- sounds ------------------------------------------------------------------------------------

let seed = 9191;
const noise = () => ((seed = (seed * 1103515245 + 12345) & 0x7fffffff) / 0x3fffffff) - 1;
const buffer = (seconds) => new Float32Array(Math.round(seconds * RATE));

function normalize(out, level = 0.9) {
  let peak = 0;
  for (const v of out) peak = Math.max(peak, Math.abs(v));
  return wav(out, level / (peak || 1));
}

function whoosh(seconds, k, env, level = 0.8) {
  const out = buffer(seconds);
  let lp = 0;
  let bp = 0;
  for (let i = 0; i < out.length; i++) {
    const t = i / RATE;
    const a = k(t);
    lp += (noise() - lp) * a;
    bp += (lp - bp) * a * 0.5;
    out[i] = (lp - bp) * env(t);
  }
  return normalize(out, level);
}

function voice(seconds, pitch, env, { f1 = 600, f2 = 1200, rasp = 0.3, duty = 0.15 } = {}, level = 0.8) {
  const out = buffer(seconds);
  let ph = 0;
  let a1 = 0, b1 = 0, a2 = 0, b2 = 0;
  const c1 = 2 * Math.sin(Math.PI * f1 / RATE);
  const c2 = 2 * Math.sin(Math.PI * f2 / RATE);
  for (let i = 0; i < out.length; i++) {
    const t = i / RATE;
    ph += pitch(t) / RATE;
    const src = pulse(duty)(ph) + noise() * rasp;
    a1 += c1 * b1; b1 += c1 * (src - a1 - b1 * 0.4);
    a2 += c2 * b2; b2 += c2 * (src - a2 - b2 * 0.5);
    out[i] = (b1 * 0.7 + b2 * 0.4) * env(t);
  }
  return normalize(out, level);
}

function metal(seconds, partials, level = 0.8, click = 0.3) {
  const out = buffer(seconds);
  for (const [f, g, d] of partials) {
    let ph = 0;
    for (let i = 0; i < out.length; i++) {
      const t = i / RATE;
      ph += f / RATE;
      out[i] += Math.sin(2 * Math.PI * ph) * g * Math.exp(-t * d) * Math.min(1, t / 0.002);
    }
  }
  for (let i = 0; i < Math.min(out.length, 400); i++) out[i] += noise() * click * (1 - i / 400);
  return normalize(out, level);
}

function thud(seconds, f0, f1, decay, crunch, level = 0.9) {
  const out = buffer(seconds);
  let ph = 0;
  let lp = 0;
  for (let i = 0; i < out.length; i++) {
    const t = i / RATE;
    ph += (f1 + (f0 - f1) * Math.exp(-t * 30)) / RATE;
    lp += (noise() - lp) * 0.3;
    out[i] = Math.sin(2 * Math.PI * ph) * Math.exp(-t * decay) + lp * crunch * Math.exp(-t * decay * 2.5);
  }
  return normalize(out, level);
}

function blip(freqs, len, wave, gain) {
  const n = Math.round(len * RATE);
  const out = new Float32Array(n * freqs.length);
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

function mixIn(out, wavBuf, at, g = 1) {
  const s = new Int16Array(wavBuf.buffer, wavBuf.byteOffset + 44, (wavBuf.length - 44) / 2);
  const o = Math.round(at * RATE);
  for (let i = 0; i < s.length && o + i < out.length; i++) out[o + i] += (s[i] / 32768) * g;
}

const env = (attack, decay) => (t) => Math.min(1, t / attack) * Math.exp(-Math.max(0, t - attack) * decay);
const swell = (len) => (t) => Math.sin(Math.PI * Math.min(1, t / len));

function schritt() {
  // a soft sole on parquet: a muffled tap with a little heel
  const out = buffer(0.14);
  mixIn(out, thud(0.12, 180, 90, 40, 0.35, 1), 0, 0.7);
  mixIn(out, thud(0.08, 260, 120, 55, 0.2, 1), 0.035, 0.35);
  return normalize(out, 0.4);
}

function kies() {
  // a shoe on gravel: two crunches
  const out = buffer(0.24);
  for (const [at, g] of [[0, 1], [0.05, 0.6]]) {
    let lp = 0;
    for (let i = 0; i < 0.12 * RATE; i++) {
      const t = i / RATE, j = Math.round(at * RATE) + i;
      if (j >= out.length) break;
      lp += (noise() - lp) * 0.35;
      const grit = noise() > 0.9 ? noise() * 0.8 : 0;
      out[j] += (lp * 0.8 + grit) * Math.exp(-t * 34) * g;
    }
  }
  return normalize(out, 0.55);
}

function tuer() {
  // the latch, then a short creak of the hinges
  const out = buffer(0.6);
  mixIn(out, metal(0.12, [[1500, 0.5, 60], [2300, 0.3, 70]], 1, 0.6), 0, 0.5);
  mixIn(out, voice(0.42, (t) => 180 + Math.sin(t * 15) * 35 + t * 80, swell(0.42), { f1: 950, f2: 2200, rasp: 0.2, duty: 0.08 }, 1), 0.08, 0.45);
  return normalize(out, 0.6);
}

function dietrich() {
  // the pick slips: a short metal scrape
  const out = buffer(0.3);
  let ph = 0;
  for (let i = 0; i < out.length; i++) {
    const t = i / RATE;
    ph += (2600 - t * 4000 + Math.sin(t * 900) * 200) / RATE;
    out[i] = (Math.sin(2 * Math.PI * ph) * 0.4 + noise() * 0.4) * Math.sin(Math.PI * Math.min(1, t / 0.3)) * (0.6 + 0.4 * Math.sin(t * 300));
  }
  return normalize(out, 0.5);
}

function tresorAuf() {
  // the bolts draw back, the heavy door swings
  const out = buffer(1.1);
  for (let k = 0; k < 3; k++) mixIn(out, metal(0.2, [[700 + k * 90, 0.5, 30], [1240, 0.3, 40]], 1, 0.5), k * 0.12, 0.6);
  mixIn(out, voice(0.6, (t) => 90 + Math.sin(t * 9) * 12, swell(0.6), { f1: 500, f2: 1400, rasp: 0.25, duty: 0.06 }, 1), 0.42, 0.5);
  mixIn(out, thud(0.3, 110, 50, 12, 0.3, 1), 0.85, 0.6);
  return normalize(out, 0.75);
}

function aufheben() {
  const out = buffer(0.36);
  [[784, 0], [1175, 0.06], [1568, 0.12]].forEach(([f, at]) => {
    let ph = 0;
    for (let i = Math.round(at * RATE); i < out.length; i++) {
      const t = i / RATE - at;
      ph += f / RATE;
      out[i] += bell(ph) * Math.exp(-t * 9) * 0.5;
    }
  });
  return normalize(out, 0.55);
}

function aether() {
  // a scuffle, a muffled groan, the body sinks down
  const out = buffer(1.0);
  mixIn(out, whoosh(0.2, () => 0.4, env(0.005, 12), 1), 0, 0.6);
  mixIn(out, voice(0.45, (t) => 150 - t * 70, env(0.03, 4), { f1: 420, f2: 800, rasp: 0.7, duty: 0.12 }, 1), 0.12, 0.6);
  mixIn(out, thud(0.35, 120, 45, 10, 0.7, 1), 0.66, 0.7);
  return normalize(out, 0.7);
}

function schnarchen() {
  // a long snore in and a whistle out
  const out = buffer(1.6);
  mixIn(out, voice(0.8, (t) => 60 + Math.sin(t * 8) * 6, swell(0.8), { f1: 380, f2: 700, rasp: 1.2, duty: 0.1 }, 1), 0, 0.6);
  mixIn(out, whoosh(0.6, () => 0.08, swell(0.6), 1), 0.9, 0.3);
  return normalize(out, 0.45);
}

function pfeife() {
  // the watchman's whistle: a shrill trill
  const out = buffer(0.9);
  let ph = 0;
  for (let i = 0; i < out.length; i++) {
    const t = i / RATE;
    const f = 2900 + (Math.sin(t * 2 * Math.PI * 28) > 0 ? 160 : 0);
    ph += f / RATE;
    out[i] = (Math.sin(2 * Math.PI * ph) + noise() * 0.15) * Math.min(1, t / 0.02) * Math.min(1, (0.9 - t) / 0.08);
  }
  return normalize(out, 0.55);
}

function bellen() {
  // two barks of a shepherd dog
  const out = buffer(0.7);
  for (const at of [0, 0.3]) mixIn(out, voice(0.2, (t) => 380 - t * 600, env(0.008, 14), { f1: 700, f2: 1500, rasp: 0.9, duty: 0.3 }, 1), at, 0.8);
  return normalize(out, 0.75);
}

function kiesel() {
  // the pebble lands: a click and two little bounces
  const out = buffer(0.4);
  [[0, 1], [0.11, 0.5], [0.19, 0.25]].forEach(([at, g]) => mixIn(out, metal(0.08, [[3100, 0.4, 90], [4600, 0.3, 110]], 1, 0.9), at, g));
  return normalize(out, 0.65);
}

function platsch() {
  return whoosh(0.5, (t) => 0.5 * Math.exp(-t * 6) + 0.05, (t) => Math.min(1, t / 0.005) * Math.exp(-t * 7), 0.6);
}

function erwischt() {
  // caught: a low brass chord falling a semitone
  const out = buffer(1.4);
  for (const n of [48, 51, 55]) {
    let ph = 0;
    for (let i = 0; i < out.length; i++) {
      const t = i / RATE;
      ph += midi(n - (t > 0.35 ? 1 : 0)) / RATE;
      out[i] += brass(ph) * Math.min(1, t / 0.02) * Math.exp(-Math.max(0, t - 0.35) * 2.6) * 0.3;
    }
  }
  return normalize(out, 0.8);
}

function uhr() {
  // the grandfather clock strikes once: a deep gong with a long tail
  return metal(2.0, [[220, 0.7, 1.6], [440, 0.35, 2.4], [663, 0.25, 3], [1117, 0.12, 4.5]], 0.75, 0.2);
}

function klingel() {
  // the alarm bell: a clapper on a small bell, very fast
  const out = buffer(1.6);
  const one = metal(0.06, [[2150, 0.6, 30], [3300, 0.4, 40], [5200, 0.2, 60]], 1, 0.4);
  for (let t = 0; t < 1.5; t += 0.05) mixIn(out, one, t, 0.7);
  return normalize(out, 0.7);
}

const SOUNDS = {
  schritt,
  kies,
  knarren: () => voice(0.36, (t) => 110 + Math.sin(t * 22) * 30 + t * 140, swell(0.36), { f1: 800, f2: 1900, rasp: 0.25, duty: 0.07 }, 0.6),
  tuerklinke: tuer,
  klick: () => metal(0.1, [[2100, 0.5, 70], [3200, 0.3, 80]], 0.55, 1),
  schloss: () => metal(0.14, [[2600, 0.5, 50], [4100, 0.3, 60]], 0.55, 0.7),
  dietrich,
  zahlenrad: () => metal(0.06, [[1800, 0.4, 90], [2900, 0.3, 110]], 0.45, 1),
  tresor_auf: tresorAuf,
  aufheben,
  aethertuch: aether,
  schnarchen,
  hm: () => voice(0.4, (t) => 130 + t * 90, env(0.03, 4), { f1: 500, f2: 900, rasp: 0.2, duty: 0.18 }, 0.6),
  he: () => voice(0.3, (t) => 220 + 60 * Math.exp(-t * 10), env(0.01, 6), { f1: 700, f2: 1300, rasp: 0.3, duty: 0.25 }, 0.8),
  pfeife,
  bellen,
  wurf: () => whoosh(0.3, (t) => 0.05 + 0.4 * Math.sin(Math.PI * Math.min(1, t / 0.3)), swell(0.3), 0.5),
  aufprall: kiesel,
  platsch,
  erwischt,
  uhr,
  klingel,
  seite: () => whoosh(0.28, (t) => 0.3 + 0.4 * Math.sin(Math.PI * Math.min(1, t / 0.28)), (t) => Math.min(1, t / 0.03) * Math.exp(-t * 9), 0.45),
  menu_move: () => blip([880], 0.05, tri, 1),
  menu_select: () => blip([587, 880], 0.08, bell, 1),
};

function encode(wavBuf, out, ffmpeg) {
  if (out.endsWith('.wav')) return fs.writeFileSync(out, wavBuf);
  const res = spawnSync(ffmpeg, ['-y', '-loglevel', 'error', '-f', 'wav', '-i', 'pipe:0', '-c:a', 'libvorbis', '-q:a', '4', out], { input: wavBuf });
  if (res.status !== 0) throw new Error('ffmpeg ist fehlgeschlagen' + (res.error ? ': ' + res.error.message : ': ' + res.stderr));
}

const args = process.argv.slice(2);
const dir = args.find((a, i) => !a.startsWith('--') && args[i - 1] !== '--ffmpeg');
if (!dir) {
  console.error('Aufruf: node tools/gen-assets/sneak-sound.js <Vorlagen-Ordner> [--wav] [--ffmpeg <Pfad>]');
  process.exit(1);
}
const fi = args.indexOf('--ffmpeg');
const ffmpeg = fi >= 0 ? args[fi + 1] : process.env.FFMPEG || 'ffmpeg';
const ext = args.includes('--wav') ? '.wav' : '.ogg';
const assets = path.join(dir, 'assets');
fs.mkdirSync(assets, { recursive: true });
for (const [name, fn] of [['titel', titel], ['schleichen', schleichen], ['alarm', alarm]]) {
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
console.log(`Geraeusche zusammen: ${total.toFixed(1)} s (etwa ${Math.round((total * RATE * 16) / 28 / 1024)} KB im Soundspeicher)`);
