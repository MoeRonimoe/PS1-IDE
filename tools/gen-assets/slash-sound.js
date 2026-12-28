// Music and sounds of the hack'n'slash template MORGENGRAUEN (Nebelfurt, one cursed night):
//   assets/titel.ogg   the title and the end: a slow chorale in D minor, organ pad, bells
//   assets/nacht.ogg   the streets: a low drone, a sad melody in A minor, sparse drums
//   assets/kampf.ogg   the boss fights: driving drums, organ stabs, E minor with a lowered second
//   assets/*.wav       swing, wucht (heavy swing), treffer, treffer_schwer, block, parade, rolle,
//                      autsch (Wendel is hit), sturz (Wendel falls), stoehnen, kreischen, bellen,
//                      flattern, bruellen, schlachter_ruf, speier_ruf, aufschlag, flamme, trinken,
//                      aufheben, brunnen_klang, glocke, tor_auf, holz, nebel, menu_move,
//                      menu_select
//   node tools/gen-assets/slash-sound.js <template-dir> [--wav] [--ffmpeg <path>]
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

// organ-like tone: a few octaves of a soft pulse
const organ = (ph) => pulse(0.5)(ph) * 0.5 + pulse(0.5)(ph * 2) * 0.3 + Math.sin(2 * Math.PI * ph * 4) * 0.2;

// a bar: [root, [chord], melody [[note or null, length in 16ths], ...]]
const TITEL = [
  [38, [62, 65, 69], [[74, 8], [72, 4], [70, 4]]],
  [34, [62, 65, 70], [[69, 12], [_, 4]]],
  [36, [60, 64, 67], [[67, 8], [69, 4], [70, 4]]],
  [33, [61, 64, 69], [[69, 12], [_, 4]]],
  [38, [62, 65, 69], [[77, 8], [76, 4], [74, 4]]],
  [31, [62, 67, 70], [[74, 8], [70, 8]]],
  [33, [61, 64, 69], [[73, 8], [76, 8]]],
  [38, [62, 65, 69], [[74, 12], [_, 4]]],
];

const NACHT = [
  [33, [57, 60, 64], [[69, 6], [71, 2], [72, 8]]],
  [33, [57, 60, 64], [[71, 4], [69, 4], [68, 8]]],
  [29, [57, 60, 65], [[65, 6], [67, 2], [69, 8]]],
  [28, [56, 59, 64], [[68, 12], [_, 4]]],
  [33, [57, 60, 64], [[76, 6], [74, 2], [72, 8]]],
  [26, [57, 62, 65], [[74, 4], [72, 4], [71, 8]]],
  [28, [56, 59, 64], [[71, 6], [72, 2], [74, 4], [68, 4]]],
  [33, [57, 60, 64], [[69, 12], [_, 4]]],
  [29, [57, 60, 65], [[72, 8], [_, 4], [72, 4]]],
  [31, [55, 59, 62], [[74, 6], [72, 2], [71, 8]]],
  [28, [56, 59, 64], [[71, 4], [72, 4], [74, 4], [76, 4]]],
  [33, [57, 60, 64], [[77, 8], [76, 8]]],
  [26, [57, 62, 65], [[74, 6], [72, 2], [71, 4], [69, 4]]],
  [28, [56, 59, 64], [[68, 4], [69, 4], [71, 8]]],
  [28, [56, 59, 64], [[64, 8], [68, 8]]],
  [33, [57, 60, 64], [[69, 12], [_, 4]]],
];

const KAMPF = [
  [40, [64, 67, 71], [[76, 2], [77, 2], [76, 4], [74, 4], [71, 4]]],
  [41, [65, 69, 72], [[72, 6], [71, 2], [69, 8]]],
  [40, [64, 67, 71], [[76, 2], [77, 2], [79, 4], [77, 4], [76, 4]]],
  [38, [62, 66, 69], [[74, 12], [_, 4]]],
  [36, [64, 67, 72], [[79, 4], [_, 2], [79, 2], [77, 4], [76, 4]]],
  [41, [65, 69, 72], [[77, 6], [76, 2], [72, 8]]],
  [35, [63, 66, 71], [[75, 4], [76, 4], [78, 4], [79, 4]]],
  [40, [64, 67, 71], [[76, 12], [_, 4]]],
];

function titel() {
  const bars = TITEL;
  const { note, drum, render } = createSynth({ bpm: 66, steps: bars.length * 16 * 2, seed: 71 });
  for (let pass = 0; pass < 2; pass++)
    bars.forEach((bar, b0) => {
      const base = (pass * bars.length + b0) * 16;
      const [root, chord] = bar;
      note(base, 16, midi(root - 12), tri, 0.2, { attack: 0.2, release: 0.5 });
      for (const n of chord) note(base, 16, midi(n), organ, 0.022, { attack: 0.5, release: 0.6 });
      melody(base, bar, (pos, len, n) => {
        note(pos, len, midi(n), organ, 0.05, { vibrato: 0.004, attack: 0.08, release: 0.3 });
        note(pos, Math.min(len, 4), midi(n + 12), bell, 0.03, { release: 0.8 });
      });
      if (b0 % 2 === 0) drum(base, 'taiko');
      if (pass === 1 && b0 % 4 === 3) drum(base + 12, 'taikoHi');
    });
  return render(0.8);
}

function nacht() {
  const bars = NACHT;
  const { note, drum, render } = createSynth({ bpm: 76, steps: bars.length * 16 * 2, seed: 72 });
  for (let pass = 0; pass < 2; pass++)
    bars.forEach((bar, b0) => {
      const base = (pass * bars.length + b0) * 16;
      const [root, chord] = bar;
      // drone on A, the root of the bar above it, and a slow arpeggio in eighths
      note(base, 16, midi(33 - 12), saw0, 0.035, { attack: 0.3, release: 0.4 });
      note(base, 16, midi(root), tri, 0.12, { attack: 0.1, release: 0.3 });
      const order = [0, 1, 2, 1, 0, 2, 1, 2];
      for (let k = 0; k < 16; k += 2) note(base + k, 2, midi(chord[order[k >> 1]]), pulse(0.25), 0.012, { release: 0.12 });
      melody(base, bar, (pos, len, n) => {
        note(pos, len, midi(n), tri, 0.075, { vibrato: 0.007, attack: 0.05, release: 0.25 });
        if (pass === 1) note(pos, len, midi(n - 12), organ, 0.018, { attack: 0.06, release: 0.2 });
      });
      drum(base, 'taiko');
      if (b0 % 2 === 1) drum(base + 10, 'taikoHi');
      if (pass === 1) for (const k of [4, 12]) drum(base + k, 'rim');
    });
  return render(0.82);
}

function kampf() {
  const bars = KAMPF;
  const { note, drum, render } = createSynth({ bpm: 136, steps: bars.length * 16 * 3, seed: 73 });
  for (let pass = 0; pass < 3; pass++)
    bars.forEach((bar, b0) => {
      const base = (pass * bars.length + b0) * 16;
      const [root, chord] = bar;
      for (let k = 0; k < 16; k++) note(base + k, 1, midi(root - 12 + (k % 8 === 6 ? 12 : k % 4 === 3 ? 7 : 0)), saw0, 0.075, { release: 0.02 });
      for (const k of [0, 3, 6, 10]) for (const n of chord) note(base + k, 2, midi(n), organ, 0.02, { release: 0.05 });
      melody(base, bar, (pos, len, n) => {
        note(pos, len, midi(n), pulse(0.25), 0.055, { vibrato: 0.004, attack: 0.006, release: 0.05 });
        note(pos, len, midi(n - 12), organ, 0.03, { attack: 0.01, release: 0.05 });
        if (pass === 2) note(pos, len, midi(n + 12), bell, 0.022, { release: 0.1 });
      });
      for (const k of [0, 6, 8, 14]) drum(base + k, 'taiko');
      for (const k of [3, 11]) drum(base + k, 'taikoHi');
      for (const k of [4, 12]) drum(base + k, 'snare');
      if (pass > 0) for (let k = 0; k < 16; k += 2) drum(base + k + 1, 'hat');
      if (b0 === 0) drum(base, 'crash');
    });
  return render(0.84);
}

// ---- sounds ------------------------------------------------------------------------------------

let seed = 6262;
const noise = () => ((seed = (seed * 1103515245 + 12345) & 0x7fffffff) / 0x3fffffff) - 1;
const buffer = (seconds) => new Float32Array(Math.round(seconds * RATE));

function normalize(out, level = 0.9) {
  let peak = 0;
  for (const v of out) peak = Math.max(peak, Math.abs(v));
  return wav(out, level / (peak || 1));
}

/** noise through a moving low/band filter: k(t) is the filter amount 0..1, env(t) the volume */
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

/** voice-like tone: a buzzing pulse with a falling or wavering pitch through two formant bands */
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
    // two state-variable band passes (formants)
    a1 += c1 * b1; b1 += c1 * (src - a1 - b1 * 0.4);
    a2 += c2 * b2; b2 += c2 * (src - a2 - b2 * 0.5);
    out[i] = (b1 * 0.7 + b2 * 0.4) * env(t);
  }
  return normalize(out, level);
}

/** struck metal: partials with their own decay */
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

const env = (attack, decay) => (t) => Math.min(1, t / attack) * Math.exp(-Math.max(0, t - attack) * decay);
const swell = (len) => (t) => Math.sin(Math.PI * Math.min(1, t / len));

function trinken() {
  // three gulps: short low bubbles
  const out = buffer(0.55);
  for (let g = 0; g < 3; g++) {
    let ph = 0;
    const s = Math.round((0.04 + g * 0.16) * RATE);
    for (let i = 0; i < 0.11 * RATE && s + i < out.length; i++) {
      const t = i / RATE;
      ph += (180 + 260 * t * 8) / RATE;
      out[s + i] += Math.sin(2 * Math.PI * ph) * Math.sin(Math.PI * t / 0.11) * 0.8;
    }
  }
  return normalize(out, 0.6);
}

function flattern() {
  // wing beats and a high squeak
  const out = buffer(0.42);
  let lp = 0;
  let ph = 0;
  for (let i = 0; i < out.length; i++) {
    const t = i / RATE;
    lp += (noise() - lp) * 0.25;
    const beat = Math.max(0, Math.sin(2 * Math.PI * t * 14)) ** 3;
    ph += (3200 + Math.sin(t * 90) * 400) / RATE;
    out[i] = lp * beat * 0.8 + (t > 0.2 && t < 0.32 ? Math.sin(2 * Math.PI * ph) * 0.35 * Math.sin(Math.PI * (t - 0.2) / 0.12) : 0);
  }
  return normalize(out, 0.6);
}

function bellen() {
  const out = buffer(0.42);
  const one = voice(0.16, (t) => 420 - t * 1200, env(0.008, 22), { f1: 700, f2: 1500, rasp: 0.6, duty: 0.3 }, 1);
  const s = new Int16Array(one.buffer, one.byteOffset + 44, (one.length - 44) / 2);
  for (const at of [0, 0.2]) {
    const o = Math.round(at * RATE);
    for (let i = 0; i < s.length && o + i < out.length; i++) out[o + i] += s[i] / 32768;
  }
  return normalize(out, 0.75);
}

function aufschlag() {
  // boom and falling rubble
  const out = buffer(0.75);
  let ph = 0;
  let lp = 0;
  let lp2 = 0;
  for (let i = 0; i < out.length; i++) {
    const t = i / RATE;
    ph += (38 + 70 * Math.exp(-t * 20)) / RATE;
    lp += (noise() - lp) * 0.08;
    lp2 += (noise() - lp2) * 0.4;
    const rubble = Math.max(0, Math.sin(t * 160 + Math.sin(t * 37) * 4)) * Math.exp(-t * 5);
    out[i] = Math.sin(2 * Math.PI * ph) * Math.exp(-t * 6) + lp * 1.5 * Math.exp(-t * 9) + lp2 * rubble * 0.4;
  }
  return normalize(out, 0.95);
}

function flamme() {
  // whoosh of the flame, then crackling
  const out = buffer(0.55);
  let lp = 0;
  for (let i = 0; i < out.length; i++) {
    const t = i / RATE;
    lp += (noise() - lp) * (0.05 + 0.3 * Math.min(1, t * 6));
    const crack = noise() > 0.995 ? noise() * 2 : 0;
    out[i] = lp * Math.sin(Math.PI * Math.min(1, t / 0.5)) + crack * Math.exp(-t * 2);
  }
  return normalize(out, 0.7);
}

function holz() {
  // a dry crack and splinters
  const out = buffer(0.36);
  let ph = 0;
  for (let i = 0; i < out.length; i++) {
    const t = i / RATE;
    ph += (260 + 900 * Math.exp(-t * 60)) / RATE;
    const sn = noise() > 0.97 ? noise() : 0;
    out[i] = Math.sin(2 * Math.PI * ph) * Math.exp(-t * 26) * 0.7 + noise() * Math.exp(-t * 40) * 0.6 + sn * Math.exp(-t * 7) * 0.8;
  }
  return normalize(out, 0.8);
}

function torAuf() {
  // chains rattling, the iron grinding upwards
  const out = buffer(1.1);
  let ph = 0;
  let lp = 0;
  for (let i = 0; i < out.length; i++) {
    const t = i / RATE;
    ph += (70 + t * 30) / RATE;
    lp += (noise() - lp) * 0.2;
    const rattle = Math.max(0, Math.sin(2 * Math.PI * t * 23)) ** 4;
    out[i] = (pulse(0.2)(ph) * 0.3 + lp * rattle * 1.2) * Math.min(1, t / 0.05) * Math.min(1, (1.1 - t) / 0.2);
  }
  return normalize(out, 0.7);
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
  return normalize(out, 0.6);
}

function brunnenKlang() {
  // soft chord of bells over running water
  const out = buffer(1.2);
  let lp = 0;
  [[523, 0], [659, 0.1], [784, 0.2], [1047, 0.3]].forEach(([f, at]) => {
    let ph = 0;
    for (let i = Math.round(at * RATE); i < out.length; i++) {
      const t = i / RATE - at;
      ph += f / RATE;
      out[i] += bell(ph) * Math.exp(-t * 3) * 0.35;
    }
  });
  for (let i = 0; i < out.length; i++) {
    const t = i / RATE;
    lp += (noise() - lp) * 0.5;
    out[i] += lp * 0.12 * Math.sin(Math.PI * t / 1.2) * (0.6 + 0.4 * Math.sin(t * 40));
  }
  return normalize(out, 0.6);
}

const SOUNDS = {
  swing: () => whoosh(0.24, (t) => 0.05 + 0.4 * Math.sin(Math.PI * Math.min(1, t / 0.24)), swell(0.24), 0.6),
  wucht: () => whoosh(0.34, (t) => 0.03 + 0.22 * Math.sin(Math.PI * Math.min(1, t / 0.34)), swell(0.34), 0.75),
  treffer: () => thud(0.22, 220, 70, 18, 0.9, 0.9),
  treffer_schwer: () => thud(0.34, 160, 45, 10, 1.1, 0.95),
  block: () => metal(0.4, [[840, 0.6, 12], [1290, 0.4, 16], [2210, 0.3, 22], [3100, 0.15, 30]], 0.75, 0.5),
  parade: () => metal(0.7, [[1320, 0.6, 5], [1980, 0.45, 6], [2970, 0.3, 8], [4100, 0.15, 10]], 0.8, 0.3),
  rolle: () => whoosh(0.26, (t) => 0.04 + 0.08 * Math.min(1, t * 8), env(0.03, 9), 0.55),
  autsch: () => voice(0.26, (t) => 190 - t * 160, env(0.01, 8), { f1: 520, f2: 1100, rasp: 0.35, duty: 0.2 }, 0.75),
  sturz: () => voice(0.6, (t) => 170 - t * 120, (t) => (t < 0.3 ? env(0.01, 5)(t) : 0) + (t > 0.36 ? Math.exp(-(t - 0.36) * 18) * 0.6 * Math.abs(noise()) : 0), { f1: 480, f2: 1000, rasp: 0.5 }, 0.8),
  stoehnen: () => voice(0.95, (t) => 92 + Math.sin(t * 9) * 8 - t * 20, swell(0.95), { f1: 420, f2: 850, rasp: 0.55, duty: 0.12 }, 0.75),
  kreischen: () => voice(0.65, (t) => 300 + Math.sin(t * 22) * 30 + t * 80, swell(0.65), { f1: 900, f2: 2300, rasp: 0.6, duty: 0.25 }, 0.7),
  bellen,
  flattern,
  bruellen: () => voice(0.95, (t) => 70 + Math.sin(t * 31) * 10 + 40 * Math.exp(-t * 4), env(0.08, 2.4), { f1: 380, f2: 760, rasp: 1.1, duty: 0.2 }, 0.85),
  schlachter_ruf: () => voice(1.25, (t) => 58 + Math.sin(t * 27) * 8 + 50 * Math.exp(-t * 3), env(0.1, 1.8), { f1: 330, f2: 700, rasp: 1.3, duty: 0.18 }, 0.9),
  speier_ruf: () => voice(1.05, (t) => 520 + 380 * Math.sin(Math.PI * Math.min(1, t / 1.05)) + Math.sin(t * 60) * 40, env(0.05, 2.2), { f1: 1300, f2: 2900, rasp: 1.0, duty: 0.3 }, 0.8),
  aufschlag,
  flamme,
  trinken,
  aufheben,
  brunnen_klang: brunnenKlang,
  glocke: () => metal(2.8, [[98, 0.5, 0.9], [196, 0.6, 1.2], [233, 0.4, 1.6], [294, 0.35, 2], [392, 0.4, 2.4], [523, 0.2, 3.2], [784, 0.12, 4]], 0.95, 0.2),
  tor_auf: torAuf,
  holz,
  nebel: () => whoosh(0.85, (t) => 0.02 + 0.06 * Math.sin(Math.PI * Math.min(1, t / 0.85)), swell(0.85), 0.5),
  menu_move: () => blip([988], 0.05, tri, 1),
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
  console.error('Aufruf: node tools/gen-assets/slash-sound.js <Vorlagen-Ordner> [--wav] [--ffmpeg <Pfad>]');
  process.exit(1);
}
const fi = args.indexOf('--ffmpeg');
const ffmpeg = fi >= 0 ? args[fi + 1] : process.env.FFMPEG || 'ffmpeg';
const ext = args.includes('--wav') ? '.wav' : '.ogg';
const assets = path.join(dir, 'assets');
fs.mkdirSync(assets, { recursive: true });
for (const [name, fn] of [['titel', titel], ['nacht', nacht], ['kampf', kampf]]) {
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
