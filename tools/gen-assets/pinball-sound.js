// Music and sounds of the pinball template UHRWERK:
//   assets/titel.ogg        title: A minor, a music box waltz over the ticking of the clockwork
//   assets/spiel.ogg        while playing: D minor, plucked bass, ticking hats and a pulse tune
//   assets/mitternacht.ogg  the midnight multiball: faster, driving, with bells on every bar
//   assets/*.wav            flipper, bumper, schleuder, kontakt, fallziel, glocke, unruh, mulde,
//                           auswurf, kuckuck, rampe, abschuss, aus, tilt, jackpot, extraball,
//                           gong, gerettet, bonus, menu_move, menu_select, menu_back, deny
//   node tools/gen-assets/pinball-sound.js <template-dir> [--wav] [--ffmpeg <path>]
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

// a waltz bar has 12 sixteenths: [root, [chord], melody]
const TITEL = [
  [45, [60, 64, 69], [[76, 4], [72, 2], [74, 2], [76, 4]]],
  [40, [59, 64, 68], [[71, 8], [_, 4]]],
  [45, [60, 64, 69], [[72, 4], [76, 2], [79, 2], [81, 4]]],
  [43, [59, 62, 67], [[79, 8], [74, 4]]],
  [41, [60, 65, 69], [[77, 4], [76, 2], [74, 2], [72, 4]]],
  [43, [59, 62, 67], [[74, 4], [71, 4], [67, 4]]],
  [40, [59, 64, 68], [[68, 4], [71, 4], [76, 4]]],
  [45, [60, 64, 69], [[69, 8], [_, 4]]],
  [41, [60, 65, 69], [[81, 4], [79, 2], [77, 2], [76, 4]]],
  [38, [62, 65, 69], [[74, 6], [72, 2], [74, 4]]],
  [43, [59, 62, 67], [[79, 4], [77, 2], [76, 2], [74, 4]]],
  [36, [60, 64, 67], [[72, 8], [76, 4]]],
  [41, [60, 65, 69], [[77, 4], [81, 4], [84, 4]]],
  [40, [59, 64, 68], [[83, 4], [80, 4], [76, 4]]],
  [40, [59, 62, 68], [[74, 4], [71, 4], [68, 4]]],
  [45, [60, 64, 69], [[69, 12]]],
];

// 4/4, 16 sixteenths
const SPIEL = [
  [38, [62, 65, 69], [[74, 3], [_, 1], [74, 2], [77, 2], [76, 4], [74, 4]]],
  [34, [62, 65, 70], [[70, 6], [72, 2], [74, 8]]],
  [36, [60, 64, 67], [[72, 3], [_, 1], [72, 2], [76, 2], [74, 4], [72, 4]]],
  [33, [61, 64, 69], [[69, 12], [_, 4]]],
  [38, [62, 65, 69], [[74, 3], [_, 1], [74, 2], [81, 2], [79, 4], [77, 4]]],
  [34, [62, 65, 70], [[77, 6], [76, 2], [74, 8]]],
  [31, [62, 67, 70], [[70, 4], [74, 4], [79, 4], [77, 4]]],
  [33, [61, 64, 69], [[76, 8], [73, 8]]],
  [34, [62, 65, 70], [[77, 4], [_, 2], [77, 2], [79, 4], [77, 4]]],
  [36, [60, 64, 67], [[76, 6], [72, 2], [67, 8]]],
  [38, [62, 65, 69], [[74, 4], [_, 2], [74, 2], [77, 4], [81, 4]]],
  [33, [61, 64, 69], [[79, 6], [77, 2], [76, 8]]],
  [34, [62, 65, 70], [[74, 4], [77, 4], [82, 4], [81, 4]]],
  [36, [60, 64, 67], [[79, 4], [76, 4], [72, 4], [76, 4]]],
  [33, [61, 64, 69], [[73, 4], [76, 4], [81, 4], [79, 4]]],
  [38, [62, 65, 69], [[74, 12], [_, 4]]],
];

const MITTERNACHT = [
  [40, [64, 67, 71], [[76, 2], [79, 2], [83, 2], [79, 2], [76, 2], [79, 2], [83, 4]]],
  [36, [64, 67, 72], [[84, 6], [83, 2], [79, 8]]],
  [38, [62, 66, 69], [[74, 2], [78, 2], [81, 2], [78, 2], [74, 2], [78, 2], [81, 4]]],
  [35, [63, 66, 71], [[83, 6], [81, 2], [78, 8]]],
  [40, [64, 67, 71], [[76, 2], [79, 2], [83, 2], [88, 2], [86, 4], [83, 4]]],
  [36, [64, 67, 72], [[84, 4], [83, 4], [79, 4], [76, 4]]],
  [33, [64, 69, 72], [[81, 4], [79, 4], [76, 4], [72, 4]]],
  [35, [63, 66, 71], [[71, 8], [75, 8]]],
];

function titel() {
  const bars = TITEL;
  const SB = 12;
  const { note, drum, render } = createSynth({ bpm: 132, steps: bars.length * SB * 2, seed: 71 });
  for (let pass = 0; pass < 2; pass++)
    bars.forEach((bar, b0) => {
      const base = (pass * bars.length + b0) * SB;
      const [root, chord] = bar;
      // waltz: bass on one, chord on two and three (soft bells)
      note(base, 4, midi(root - 12), tri, 0.2, { release: 0.15 });
      for (const k of [4, 8]) for (const n of chord) note(base + k, 3, midi(n), bell, 0.022, { release: 0.2 });
      // the music box: high bells, the second time an octave higher with a harmony
      melody(base, bar, (pos, len, n) => {
        note(pos, Math.min(len, 6), midi(n + 12), bell, 0.09, { release: 0.35 });
        if (pass === 1) note(pos, Math.min(len, 6), midi(n + 7), bell, 0.03, { release: 0.3 });
      });
      // tick-tock of the clockwork on every beat
      for (const k of [0, 4, 8]) drum(base + k + 2, 'rim');
      if (pass === 1) drum(base, 'hat');
    });
  return render(0.8);
}

function spiel() {
  const bars = SPIEL;
  const { note, drum, render } = createSynth({ bpm: 118, steps: bars.length * 16 * 2, seed: 72 });
  for (let pass = 0; pass < 2; pass++)
    bars.forEach((bar, b0) => {
      const b = pass * bars.length + b0;
      const base = b * 16;
      const [root, chord] = bar;
      // plucked bass in eighths with an octave jump
      for (let k = 0; k < 16; k += 2) note(base + k, 2, midi(root - 12 + (k % 8 === 6 ? 12 : 0)), tri, 0.2, { release: 0.05 });
      for (const k of [2, 10]) for (const n of chord) note(base + k, 3, midi(n - 12), pulse(0.25), 0.018, { release: 0.06 });
      melody(base, bar, (pos, len, n) => {
        note(pos, len, midi(n), pulse(0.25), 0.07, { vibrato: 0.006, attack: 0.01, release: 0.08 });
        if (pass === 1) note(pos, len, midi(n - 12), saw0, 0.025, { attack: 0.02, release: 0.08 });
      });
      // clockwork: a tick on every sixteenth, kick and snare
      for (let k = 0; k < 16; k++) if (k % 2 === 1) drum(base + k, 'hat');
      for (const k of [0, 6, 10]) drum(base + k, 'kick');
      for (const k of [4, 12]) drum(base + k, 'snare');
      for (const k of [0, 8]) drum(base + k, 'rim');
      if (b0 === 0) drum(base, 'crash');
    });
  return render(0.82);
}

function mitternacht() {
  const bars = MITTERNACHT;
  const { note, drum, render } = createSynth({ bpm: 146, steps: bars.length * 16 * 3, seed: 73 });
  for (let pass = 0; pass < 3; pass++)
    bars.forEach((bar, b0) => {
      const base = (pass * bars.length + b0) * 16;
      const [root, chord] = bar;
      for (let k = 0; k < 16; k += 2) note(base + k, 2, midi(root - 12 + (k % 4 === 2 ? 7 : 0)), saw0, 0.09, { release: 0.04 });
      for (let k = 0; k < 16; k += 4) for (const n of chord) note(base + k + 2, 2, midi(n), pulse(0.5), 0.014, { release: 0.04 });
      melody(base, bar, (pos, len, n) => {
        note(pos, len, midi(n), pulse(0.125), 0.06, { attack: 0.005, release: 0.05 });
        if (pass > 0) note(pos, len, midi(n + 12), bell, 0.025, { release: 0.1 });
      });
      // a church bell on every bar
      note(base, 8, midi(root + 24), bell, 0.05, { release: 0.6 });
      for (const k of [0, 4, 8, 12]) drum(base + k, 'kick');
      for (const k of [4, 12]) drum(base + k, 'snare');
      for (let k = 0; k < 16; k++) drum(base + k, k % 2 ? 'hat' : 'rim');
      if (b0 === 0) drum(base, 'crash');
    });
  return render(0.84);
}

// ---- sounds ------------------------------------------------------------------------------------

let seed = 4711;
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

function flipper() {
  // the coil pulls the flipper up: a dull thump with a hard click
  const out = buffer(0.12);
  let lp = 0;
  fill(out, (t) => {
    lp += (noise() - lp) * 0.3;
    return Math.sin(2 * Math.PI * (160 - 400 * t) * t) * Math.exp(-t * 40) * 0.9 + lp * Math.exp(-t * 90) * 0.8 + noise() * 0.4 * Math.exp(-t * 400);
  });
  return normalize(out, 0.7);
}

function bumper() {
  // pop bumper: a hard pop and a short metallic ring
  const out = buffer(0.32);
  let lp = 0;
  fill(out, (t) => {
    lp += (noise() - lp) * 0.5;
    return Math.sin(2 * Math.PI * (210 - 300 * t) * t) * Math.exp(-t * 30) + lp * 0.8 * Math.exp(-t * 120)
      + (Math.sin(2 * Math.PI * 930 * t) * 0.3 + Math.sin(2 * Math.PI * 1420 * t) * 0.18) * Math.exp(-t * 14);
  });
  return normalize(out, 0.85);
}

function schleuder() {
  // slingshot: a snap of rubber and coil
  const out = buffer(0.16);
  let prev = 0;
  fill(out, (t) => {
    const w = noise();
    const hp = w - prev;
    prev = w;
    return hp * 0.8 * Math.exp(-t * 60) + Math.sin(2 * Math.PI * (320 - 900 * t) * t) * Math.exp(-t * 35) * 0.7;
  });
  return normalize(out, 0.8);
}

function kontakt() {
  // a rollover switch under the playfield
  const out = buffer(0.06);
  fill(out, (t) => Math.sin(2 * Math.PI * 2400 * t) * Math.exp(-t * 120) * 0.6 + noise() * 0.3 * Math.exp(-t * 300));
  return normalize(out, 0.5);
}

function fallziel() {
  // a drop target falls: a hollow knock and a rattle
  const out = buffer(0.22);
  fill(out, (t) => Math.sin(2 * Math.PI * 330 * t) * Math.exp(-t * 30) + Math.sin(2 * Math.PI * 760 * t) * 0.3 * Math.exp(-t * 50) + noise() * 0.25 * Math.exp(-t * 40));
  return normalize(out, 0.8);
}

function glocke() {
  // the standup rings a small bell
  const out = buffer(0.9);
  const f = 1320;
  fill(out, (t) => (Math.sin(2 * Math.PI * f * t) + Math.sin(2 * Math.PI * f * 2.76 * t) * 0.35 + Math.sin(2 * Math.PI * f * 5.4 * t) * 0.12 * Math.exp(-t * 8)) * Math.exp(-t * 4.5) + noise() * 0.3 * Math.exp(-t * 300));
  return normalize(out, 0.7);
}

function unruh() {
  // one turn of the spinner
  const out = buffer(0.035);
  fill(out, (t) => (Math.sin(2 * Math.PI * 1800 * t) * 0.5 + noise() * 0.5) * Math.exp(-t * 160));
  return normalize(out, 0.45);
}

function mulde() {
  // the ball drops into the saucer
  const out = buffer(0.25);
  let lp = 0;
  fill(out, (t) => {
    lp += (noise() - lp) * 0.15;
    return Math.sin(2 * Math.PI * (120 - 120 * t) * t) * Math.exp(-t * 18) + lp * 0.6 * Math.exp(-t * 40);
  });
  return normalize(out, 0.8);
}

function auswurf() {
  // the saucer kicks the ball out
  const out = buffer(0.2);
  let lp = 0;
  fill(out, (t) => {
    lp += (noise() - lp) * 0.4;
    return lp * Math.exp(-t * 50) + Math.sin(2 * Math.PI * (240 - 500 * t) * t) * Math.exp(-t * 30) * 0.8;
  });
  return normalize(out, 0.85);
}

function kuckuck() {
  // the bird calls twice: a falling minor third on a soft whistle
  const out = buffer(1.1);
  for (const [at, f0, f1] of [[0, midi(79), midi(76)], [0.5, midi(79), midi(76)]]) {
    let ph = 0;
    fill(out, (t) => {
      if (t > 0.42) return 0;
      const f = t < 0.16 ? f0 : f1;
      ph += f / RATE;
      const env = Math.min(1, t / 0.02) * (t < 0.16 ? 1 : Math.exp(-(t - 0.16) * 6)) * (t < 0.14 || t > 0.18 ? 1 : 0.3);
      return (Math.sin(2 * Math.PI * ph) + Math.sin(4 * Math.PI * ph) * 0.12) * env * 0.8;
    }, at);
  }
  return normalize(out, 0.75);
}

function rampe() {
  // the ball rolls over the wires: a rattle that rises and falls
  const out = buffer(0.9);
  let lp = 0;
  fill(out, (t) => {
    lp += (noise() - lp) * 0.25;
    const rattle = 0.55 + 0.45 * Math.sin(2 * Math.PI * 38 * t);
    return lp * rattle * Math.min(1, t / 0.05) * Math.min(1, (0.9 - t) / 0.3) + Math.sin(2 * Math.PI * 95 * t) * 0.15 * Math.min(1, (0.9 - t) / 0.3);
  });
  return normalize(out, 0.6);
}

function abschuss() {
  // the plunger is let go: a spring and a whoosh
  const out = buffer(0.35);
  let ph = 0;
  let lp = 0;
  fill(out, (t) => {
    ph += (180 + 140 * Math.sin(t * 90) * Math.exp(-t * 10)) / RATE;
    lp += (noise() - lp) * 0.08;
    return Math.sin(2 * Math.PI * ph) * Math.exp(-t * 9) * 0.6 + lp * 1.6 * Math.exp(-t * 7) + noise() * 0.4 * Math.exp(-t * 200);
  });
  return normalize(out, 0.75);
}

function aus() {
  // the ball is lost: a falling, sad blip
  const out = buffer(0.9);
  let ph = 0;
  fill(out, (t) => {
    ph += (330 * Math.pow(0.35, t / 0.9)) / RATE;
    return (pulse(0.5)(ph) * 0.4 + Math.sin(2 * Math.PI * ph) * 0.6) * Math.min(1, t / 0.01) * Math.exp(-t * 2.4);
  });
  return normalize(out, 0.7);
}

function tilt() {
  // warning buzzer
  const out = buffer(0.45);
  let ph = 0;
  fill(out, (t) => {
    ph += 110 / RATE;
    return saw0(ph) * (Math.floor(t / 0.075) % 2 ? 0.3 : 1) * Math.min(1, (0.45 - t) / 0.05);
  });
  return normalize(out, 0.6);
}

function arpeggio(notes, step, len, wave, gain = 1) {
  const out = buffer(step * notes.length + len);
  notes.forEach((n, k) => {
    const f = midi(n);
    let ph = 0;
    fill(out, (t) => {
      if (t > len) return 0;
      ph += f / RATE;
      return wave(ph) * Math.min(1, t / 0.005) * Math.exp(-t * (3 / len)) * gain;
    }, k * step);
  });
  return out;
}

const jackpot = () => {
  const out = arpeggio([62, 66, 69, 74, 78, 81, 86], 0.07, 0.5, pulse(0.25));
  const b = arpeggio([74, 78, 81, 86], 0.07, 0.6, bell, 0.6);
  for (let i = 0; i < b.length && i < out.length; i++) out[i] += b[i];
  return normalize(out, 0.8);
};
const extraball = () => normalize(arpeggio([72, 76, 79, 84, 88, 91, 96], 0.05, 0.35, bell), 0.75);
const gerettet = () => normalize(arpeggio([79, 84, 88], 0.06, 0.25, pulse(0.5)), 0.6);
const bonus = () => normalize(arpeggio([96], 0.03, 0.05, pulse(0.5)), 0.45);

function gong() {
  // midnight: a deep clock bell
  const out = buffer(2.2);
  const f = 110;
  fill(out, (t) => (Math.sin(2 * Math.PI * f * t) + Math.sin(2 * Math.PI * f * 2.02 * t) * 0.6 + Math.sin(2 * Math.PI * f * 3.01 * t) * 0.35 + Math.sin(2 * Math.PI * f * 4.17 * t) * 0.25 * Math.exp(-t * 2)) * Math.exp(-t * 1.6) * Math.min(1, t / 0.005) + noise() * 0.2 * Math.exp(-t * 80));
  return normalize(out, 0.85);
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
  flipper,
  bumper,
  schleuder,
  kontakt,
  fallziel,
  glocke,
  unruh,
  mulde,
  auswurf,
  kuckuck,
  rampe,
  abschuss,
  aus,
  tilt,
  jackpot,
  extraball,
  gong,
  gerettet,
  bonus,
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
  console.error('Aufruf: node tools/gen-assets/pinball-sound.js <Vorlagen-Ordner> [--wav] [--ffmpeg <Pfad>]');
  process.exit(1);
}
const fi = args.indexOf('--ffmpeg');
const ffmpeg = fi >= 0 ? args[fi + 1] : process.env.FFMPEG || 'ffmpeg';
const ext = args.includes('--wav') ? '.wav' : '.ogg';
const assets = path.join(dir, 'assets');
fs.mkdirSync(assets, { recursive: true });
for (const [name, fn] of [['titel', titel], ['spiel', spiel], ['mitternacht', mitternacht]]) {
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
