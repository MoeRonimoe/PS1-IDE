// Music and sounds of the RPG battle template MONDKLINGE:
//   assets/titel.ogg    the title: a calm ballad in D minor (harp, flute, bass)
//   assets/kampf.ogg    the battles: driving A minor with bass, chords, lead and drums
//   assets/boss.ogg     the shadow knight: E minor with an ostinato, big drums and a dark lead
//   assets/lager.ogg    the camp between the battles: a waltz in G major (lute, flute)
//   assets/*.wav        hieb, schlag, biss, stampf (hits), feuer, frost, blitz, zauber (spells),
//                       heilung, schutz, gift, schlaf, trank (support), tod (a monster vanishes),
//                       ko (a hero falls), sieg, stufe (level up), niederlage, menu_move,
//                       menu_select, menu_back, deny
//   node tools/gen-assets/battle-sound.js <template-dir> [--wav] [--ffmpeg <path>]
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
  [38, [62, 65, 69], [[69, 6], [67, 2], [65, 4], [64, 4]]],
  [46, [62, 65, 70], [[65, 8], [62, 8]]],
  [41, [60, 65, 69], [[60, 4], [65, 4], [69, 4], [72, 4]]],
  [48, [60, 64, 67], [[72, 6], [70, 2], [69, 8]]],
  [38, [62, 65, 69], [[69, 6], [70, 2], [72, 4], [74, 4]]],
  [43, [62, 67, 70], [[74, 6], [72, 2], [70, 4], [69, 4]]],
  [45, [61, 64, 69], [[67, 4], [69, 4], [73, 4], [76, 4]]],
  [38, [62, 65, 69], [[74, 12], [_, 4]]],
  [46, [62, 65, 70], [[77, 6], [76, 2], [74, 4], [72, 4]]],
  [41, [60, 65, 69], [[72, 6], [70, 2], [69, 8]]],
  [43, [62, 67, 70], [[70, 4], [72, 4], [74, 4], [70, 4]]],
  [45, [61, 64, 69], [[69, 8], [73, 8]]],
  [38, [62, 65, 69], [[74, 4], [72, 4], [70, 4], [69, 4]]],
  [46, [62, 65, 70], [[70, 4], [69, 4], [67, 4], [65, 4]]],
  [45, [61, 64, 69], [[64, 6], [65, 2], [67, 4], [73, 4]]],
  [38, [62, 65, 69], [[74, 12], [_, 4]]],
];

const KAMPF = [
  [45, [69, 72, 76], [[76, 2], [_, 2], [76, 2], [77, 2], [79, 4], [76, 4]]],
  [41, [65, 69, 72], [[77, 4], [76, 2], [74, 2], [72, 8]]],
  [43, [67, 71, 74], [[74, 2], [_, 2], [74, 2], [76, 2], [77, 4], [74, 4]]],
  [40, [64, 68, 71], [[76, 6], [71, 2], [68, 8]]],
  [45, [69, 72, 76], [[69, 2], [72, 2], [76, 2], [81, 2], [79, 4], [76, 4]]],
  [41, [65, 69, 72], [[77, 2], [76, 2], [77, 2], [79, 2], [81, 8]]],
  [38, [62, 65, 69], [[81, 4], [79, 4], [77, 4], [74, 4]]],
  [40, [64, 68, 71], [[71, 4], [74, 4], [76, 8]]],
  [48, [64, 67, 72], [[72, 4], [76, 4], [79, 6], [77, 2]]],
  [43, [67, 71, 74], [[79, 4], [74, 4], [71, 8]]],
  [45, [69, 72, 76], [[72, 4], [76, 4], [81, 6], [79, 2]]],
  [40, [64, 67, 71], [[79, 4], [76, 4], [71, 8]]],
  [41, [65, 69, 72], [[77, 4], [81, 4], [84, 4], [81, 4]]],
  [43, [67, 71, 74], [[83, 4], [79, 4], [74, 4], [79, 4]]],
  [40, [64, 68, 71], [[80, 8], [83, 8]]],
  [40, [64, 68, 71], [[76, 4], [_, 4], [76, 2], [76, 2], [_, 4]]],
];

const BOSS = [
  [40, [64, 67, 71], [[64, 8], [65, 8]]],
  [40, [64, 67, 71], [[67, 8], [65, 4], [64, 4]]],
  [36, [64, 67, 72], [[64, 8], [67, 8]]],
  [35, [63, 66, 71], [[66, 8], [63, 8]]],
  [40, [64, 67, 71], [[76, 4], [77, 4], [79, 4], [77, 4]]],
  [40, [64, 67, 71], [[76, 8], [71, 8]]],
  [45, [64, 69, 72], [[72, 4], [71, 4], [69, 4], [72, 4]]],
  [35, [63, 66, 71], [[71, 12], [_, 4]]],
  [36, [64, 67, 72], [[76, 4], [79, 4], [84, 8]]],
  [38, [62, 66, 69], [[81, 4], [78, 4], [74, 8]]],
  [40, [64, 67, 71], [[79, 4], [77, 4], [76, 8]]],
  [35, [63, 66, 71], [[75, 8], [78, 8]]],
  [40, [64, 67, 71], [[83, 4], [82, 4], [79, 4], [76, 4]]],
  [36, [64, 67, 72], [[84, 8], [83, 8]]],
  [45, [64, 69, 72], [[81, 4], [79, 4], [77, 4], [76, 4]]],
  [35, [63, 66, 71], [[75, 8], [71, 8]]],
];

// 3/4: 12 sixteenths per bar
const LAGER = [
  [43, [67, 71, 74], [[74, 6], [71, 3], [72, 3]]],
  [48, [64, 67, 72], [[76, 6], [74, 6]]],
  [43, [67, 71, 74], [[71, 6], [67, 3], [69, 3]]],
  [50, [62, 66, 69], [[69, 12]]],
  [40, [64, 67, 71], [[71, 6], [72, 3], [74, 3]]],
  [48, [64, 67, 72], [[76, 6], [79, 3], [76, 3]]],
  [50, [62, 66, 69], [[74, 6], [72, 3], [69, 3]]],
  [43, [67, 71, 74], [[67, 12]]],
  [48, [64, 67, 72], [[72, 6], [74, 3], [76, 3]]],
  [43, [67, 71, 74], [[74, 6], [71, 6]]],
  [50, [62, 66, 69], [[72, 6], [69, 3], [66, 3]]],
  [43, [67, 71, 74], [[67, 9], [_, 3]]],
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
  const { note, drum, flute, render } = createSynth({ bpm: 80, steps: bars.length * 16, seed: 31 });
  bars.forEach((bar, b) => {
    const base = b * 16;
    const [root, chord] = bar;
    const late = b >= 8;
    // harp: the chord broken in 16ths over two octaves
    const order = [0, 1, 2, 3, 4, 3, 2, 1];
    const tones = [chord[0] - 12, chord[1] - 12, chord[2] - 12, chord[0], chord[1]];
    for (let k = 0; k < 16; k++) note(base + k, 3, midi(tones[order[k % 8]]), bell, 0.05, { release: 0.2 });
    note(base, 16, midi(root), tri, 0.18, { attack: 0.05, release: 0.3 });
    melody(base, bar, (pos, len, n) => {
      note(pos, len, midi(n), flute, 0.14, { vibrato: 0.008, attack: 0.05, release: 0.12 });
      if (late) note(pos, len, midi(n - 12), pulse(0.5), 0.025, { attack: 0.06, release: 0.12 });
    });
    if (late) {
      drum(base, 'taiko');
      if (b % 2) drum(base + 12, 'taikoHi');
    }
    if (b === 8) drum(base, 'crash');
  });
  return render(0.8);
}

function kampf() {
  const bars = KAMPF;
  const { note, drum, render } = createSynth({ bpm: 144, steps: bars.length * 16, seed: 32 });
  const bassRun = [0, 0, 12, 0, 0, 12, 10, 7];
  bars.forEach((bar, b) => {
    const base = b * 16;
    const [root, chord] = bar;
    for (let k = 0; k < 8; k++) note(base + k * 2, 2, midi(root + bassRun[k] - 12), saw0, 0.12, { release: 0.03 });
    for (let k = 0; k < 8; k++) note(base + k * 2, 1, midi(root), tri, 0.12, { release: 0.02 });
    for (const k of [2, 6, 10, 14]) for (const n of chord) note(base + k, 1, midi(n - 12), pulse(0.25), 0.028, { release: 0.03 });
    melody(base, bar, (pos, len, n) => {
      note(pos, len, midi(n), pulse(0.125), 0.07, { vibrato: 0.005, attack: 0.01, release: 0.04 });
      note(pos, len, midi(n - 12), saw0, 0.035, { attack: 0.01, release: 0.04 });
    });
    drum(base, 'kick');
    drum(base + 6, 'kick');
    drum(base + 8, 'kick');
    drum(base + 4, 'snare');
    drum(base + 12, 'snare');
    for (let k = 0; k < 16; k += 2) drum(base + k + 1, 'hat');
    if (b % 4 === 3) { drum(base + 14, 'snare'); drum(base + 15, 'snare'); }
    if (b === 0 || b === 8) drum(base, 'crash');
  });
  return render(0.82);
}

function boss() {
  const bars = BOSS;
  const { note, drum, render } = createSynth({ bpm: 152, steps: bars.length * 16, seed: 33 });
  const run = [0, 0, 12, 0, 0, 12, 1, 0, 0, 0, 12, 0, 3, 1, 0, -1];
  bars.forEach((bar, b) => {
    const base = b * 16;
    const [root, chord] = bar;
    for (let k = 0; k < 16; k++) note(base + k, 1, midi(root + run[k] - 12), saw0, 0.1, { release: 0.02 });
    for (const n of chord) note(base, 16, midi(n - 12), pulse(0.5), 0.022, { attack: 0.2, release: 0.2 });
    melody(base, bar, (pos, len, n) => {
      note(pos, len, midi(n), saw0, 0.06, { vibrato: 0.01, attack: 0.03, release: 0.08 });
      note(pos, len, midi(n + 12), pulse(0.25), 0.025, { attack: 0.03, release: 0.08 });
    });
    for (const k of [0, 3, 6]) drum(base + k, 'taiko');
    for (const k of [10, 12, 14]) drum(base + k, 'taikoHi');
    drum(base + 4, 'snare');
    drum(base + 12, 'snare');
    for (let k = 0; k < 16; k += 2) drum(base + k + 1, 'rim');
    if (b === 0 || b === 8) drum(base, 'crash');
  });
  return render(0.84);
}

function lager() {
  const bars = [...LAGER, ...LAGER];
  const { note, flute, render } = createSynth({ bpm: 84, steps: bars.length * 12, seed: 34 });
  bars.forEach((bar, b) => {
    const base = b * 12;
    const [root, chord] = bar;
    const second = b >= LAGER.length;
    // lute: bass on 1, the chord plucked on 2 and 3
    note(base, 4, midi(root), pulse(0.3), 0.09, { release: 0.15 });
    for (const k of [4, 8]) for (const n of chord) note(base + k, 3, midi(n - 12), pulse(0.3), 0.03, { release: 0.12 });
    for (const k of [6, 10]) note(base + k, 2, midi(chord[2]), pulse(0.3), 0.025, { release: 0.1 });
    melody(base, bar, (pos, len, n) => {
      note(pos, len, midi(n), flute, 0.13, { vibrato: 0.008, attack: 0.05, release: 0.12 });
      if (second) note(pos, len, midi(n + 12), bell, 0.04, { release: 0.3 });
    });
  });
  return render(0.78);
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

/** Fills out[] from t = 0 with fn(t, i). */
function fill(out, fn) {
  for (let i = 0; i < out.length; i++) out[i] += fn(i / RATE, i);
  return out;
}

function hieb() {
  // sword: a swish (noise sweeping up), then a metallic hit with a thud
  const out = buffer(0.42);
  let lp = 0;
  fill(out, (t) => {
    const w = noise();
    lp += (w - lp) * (0.05 + 0.5 * Math.min(1, t / 0.12));
    const swish = t < 0.14 ? (w - lp) * Math.sin((Math.PI * t) / 0.14) * 0.5 : 0;
    const h = t - 0.12;
    if (h < 0) return swish;
    const metal = [1250, 1870, 2730].reduce((s, f, k) => s + Math.sin(2 * Math.PI * f * h + k) * Math.exp(-h * (14 + k * 6)), 0);
    return swish + metal * 0.25 + Math.sin(2 * Math.PI * (120 - 70 * h) * h) * 0.7 * Math.exp(-h * 22) + w * 0.35 * Math.exp(-h * 50);
  });
  return normalize(out, 0.85);
}

function schlag() {
  // blunt blow: a deep thud and a short crunch
  const out = buffer(0.3);
  let lp = 0;
  fill(out, (t) => {
    const w = noise();
    lp += (w - lp) * 0.25;
    return Math.sin(2 * Math.PI * (95 - 55 * t) * t) * Math.exp(-t * 16) + lp * 0.9 * Math.exp(-t * 35);
  });
  return normalize(out, 0.9);
}

function biss() {
  // snarl (a rough low saw) and the snap of teeth
  const out = buffer(0.36);
  let ph = 0;
  fill(out, (t) => {
    ph += (150 + 40 * Math.sin(t * 70)) / RATE;
    const snarl = t < 0.22 ? saw0(ph) * 0.35 * Math.sin((Math.PI * t) / 0.22) * (0.7 + 0.3 * noise()) : 0;
    const c = t - 0.2;
    const snap = c > 0 ? noise() * Math.exp(-c * 45) + Math.sin(2 * Math.PI * 900 * c) * 0.3 * Math.exp(-c * 60) : 0;
    return snarl + snap * 0.8;
  });
  return normalize(out, 0.85);
}

function stampf() {
  // the golem stamps: a heavy boom and rumbling stones
  const out = buffer(0.8);
  let lp1 = 0;
  let lp2 = 0;
  let ph = 0;
  fill(out, (t) => {
    const w = noise();
    lp1 += (w - lp1) * 0.06;
    lp2 += (lp1 - lp2) * 0.08;
    ph += (34 + 60 * Math.exp(-t * 12)) / RATE;
    return Math.sin(2 * Math.PI * ph) * Math.exp(-t * 5) + lp2 * 8 * Math.exp(-t * 4) + (t < 0.03 ? w * 0.5 : 0);
  });
  return normalize(out, 0.92);
}

function feuer() {
  // fire: a rushing roar that opens up, with crackles
  const out = buffer(0.85);
  let lp = 0;
  fill(out, (t) => {
    const w = noise();
    const k = 0.04 + 0.35 * Math.min(1, t / 0.25);
    lp += (w - lp) * k;
    const env = Math.min(1, t / 0.08) * Math.exp(-Math.max(0, t - 0.3) * 5);
    const crackle = noise() > 0.992 ? noise() * 2 : 0;
    return lp * env * 1.2 + crackle * env;
  });
  return normalize(out, 0.85);
}

function frost() {
  // ice: glassy tones falling, a cold shimmer
  const out = buffer(0.75);
  const tones = [3520, 2960, 2637, 2217, 1975];
  tones.forEach((f, k) => {
    const at = k * 0.07;
    for (let i = Math.round(at * RATE); i < out.length; i++) {
      const t = i / RATE - at;
      out[i] += Math.sin(2 * Math.PI * f * t) * 0.3 * Math.exp(-t * 9) + Math.sin(2 * Math.PI * f * 1.5 * t) * 0.1 * Math.exp(-t * 14);
    }
  });
  let prev = 0;
  fill(out, (t) => {
    const w = noise();
    const hp = w - prev;
    prev = w;
    return hp * 0.12 * Math.exp(-t * 4);
  });
  return normalize(out, 0.75);
}

function blitz() {
  // lightning: a zap falling in pitch, the crack, a long rumble
  const out = buffer(1.0);
  let ph = 0;
  let lp1 = 0;
  let lp2 = 0;
  fill(out, (t) => {
    const w = noise();
    ph += (2400 * Math.exp(-t * 18) + 80) / RATE;
    lp1 += (w - lp1) * 0.05;
    lp2 += (lp1 - lp2) * 0.07;
    const zap = saw0(ph) * 0.4 * Math.exp(-t * 12);
    const crack = t < 0.06 ? w * (1 - t / 0.06) : 0;
    return zap + crack * 0.9 + lp2 * 9 * Math.exp(-t * 3) * Math.min(1, t / 0.05);
  });
  return normalize(out, 0.92);
}

function zauber() {
  // a spell is gathered: a rising tone with a breath of noise
  const out = buffer(0.5);
  let ph = 0;
  let lp = 0;
  fill(out, (t) => {
    ph += (300 + 900 * (t / 0.5) ** 2) / RATE;
    lp += (noise() - lp) * 0.2;
    const env = Math.min(1, t / 0.1) * Math.min(1, (0.5 - t) / 0.08);
    return (tri(ph) * 0.3 + Math.sin(2 * Math.PI * ph * 2) * 0.12 + lp * 0.2) * env;
  });
  return normalize(out, 0.7);
}

/** Bell notes one after another (healing, level up). */
function chimes(notes, gap, decay, extra = 0) {
  const out = buffer(notes.length * gap + extra);
  notes.forEach((n, k) => {
    const f = midi(n);
    const at = Math.round(k * gap * RATE);
    for (let i = at; i < out.length; i++) {
      const t = (i - at) / RATE;
      out[i] += (Math.sin(2 * Math.PI * f * t) * 0.6 + Math.sin(2 * Math.PI * f * 2 * t) * 0.2 + Math.sin(2 * Math.PI * f * 3 * t) * 0.08) * Math.exp(-t * decay);
    }
  });
  return out;
}

function heilung() {
  const out = chimes([72, 76, 79, 84, 88], 0.09, 5, 0.5);
  fill(out, (t) => noise() * 0.04 * Math.exp(-t * 3) * Math.abs(Math.sin(t * 60)));
  return normalize(out, 0.7);
}

function schutz() {
  // protection: a bright chord swelling up and shimmering
  const out = buffer(0.75);
  const ph = [0, 0, 0];
  const fr = [69, 73, 76].map(midi);
  fill(out, (t) => {
    let s = 0;
    for (let k = 0; k < 3; k++) {
      ph[k] += fr[k] / RATE;
      s += pulse(0.5)(ph[k]) * 0.15 + Math.sin(2 * Math.PI * ph[k] * 2) * 0.1;
    }
    return s * Math.min(1, t / 0.2) * Math.min(1, (0.75 - t) / 0.3) * (0.75 + 0.25 * Math.sin(t * 50));
  });
  return normalize(out, 0.65);
}

function gift() {
  // poison: bubbles
  const out = buffer(0.6);
  for (let k = 0; k < 7; k++) {
    const at = k * 0.075 + (k % 2) * 0.02;
    const f0 = 260 + (k * 37) % 180;
    for (let i = Math.round(at * RATE); i < out.length && i < Math.round((at + 0.07) * RATE); i++) {
      const t = i / RATE - at;
      out[i] += Math.sin(2 * Math.PI * (f0 + 2200 * t) * t) * Math.sin((Math.PI * t) / 0.07) * 0.6;
    }
  }
  return normalize(out, 0.75);
}

function schlaf() {
  // sleep: a soft tone gliding down, wavering
  const out = buffer(0.85);
  let ph = 0;
  fill(out, (t) => {
    ph += (880 * Math.exp(-t * 1.4)) / RATE;
    return Math.sin(2 * Math.PI * ph) * 0.4 * Math.min(1, t / 0.05) * Math.min(1, (0.85 - t) / 0.3) * (0.7 + 0.3 * Math.sin(t * 38));
  });
  return normalize(out, 0.6);
}

function trank() {
  // item: two gulps and a little chime
  const out = buffer(0.55);
  for (const at of [0, 0.12]) {
    for (let i = Math.round(at * RATE); i < Math.round((at + 0.1) * RATE); i++) {
      const t = i / RATE - at;
      out[i] += Math.sin(2 * Math.PI * (180 + 500 * t) * t) * Math.sin((Math.PI * t) / 0.1) * 0.7;
    }
  }
  const ch = chimes([84, 91], 0.06, 9, 0.2);
  const at = Math.round(0.25 * RATE);
  for (let i = 0; i < ch.length && at + i < out.length; i++) out[at + i] += ch[i] * 0.5;
  return normalize(out, 0.75);
}

function tod() {
  // a monster vanishes: a falling sweep through dark noise
  const out = buffer(0.65);
  let ph = 0;
  let lp = 0;
  fill(out, (t) => {
    ph += (500 * Math.exp(-t * 4) + 60) / RATE;
    lp += (noise() - lp) * (0.3 * Math.exp(-t * 3) + 0.02);
    return (tri(ph) * 0.35 + lp * 0.8) * Math.min(1, t / 0.02) * Math.exp(-t * 3.5);
  });
  return normalize(out, 0.8);
}

function ko() {
  // a hero goes down: a thud and a sinking tone
  const out = buffer(0.55);
  let ph = 0;
  fill(out, (t) => {
    ph += (330 * Math.exp(-t * 3)) / RATE;
    const thud = Math.sin(2 * Math.PI * (90 - 50 * t) * t) * Math.exp(-t * 18);
    return thud * 0.8 + pulse(0.5)(ph) * 0.12 * Math.exp(-t * 4);
  });
  return normalize(out, 0.8);
}

function fanfare(notes, bpm, minor) {
  const steps = notes.reduce((s, [, l]) => s + l, 0) + 4;
  const { note, drum, render } = createSynth({ bpm, steps, seed: minor ? 95 : 96 });
  let pos = 0;
  let last = 0;
  for (const [n, l] of notes) {
    last = pos;
    for (const m of Array.isArray(n) ? n : [n]) {
      note(pos, l, midi(m), pulse(0.25), 0.11, { vibrato: 0.006, attack: 0.02, release: 0.08 });
      note(pos, l, midi(m - 12), saw0, 0.05, { attack: 0.02, release: 0.08 });
    }
    pos += l;
  }
  if (!minor) { drum(0, 'snare'); drum(last, 'kick'); drum(last, 'crash'); } else drum(last, 'taiko');
  return render(0.8);
}

const sieg = () => fanfare([[69, 1], [69, 1], [69, 1], [69, 3], [65, 3], [67, 3], [69, 2], [67, 1], [[64, 69, 73], 8]], 150, false);
const niederlage = () => fanfare([[69, 3], [68, 3], [67, 3], [[57, 62, 65], 6]], 104, true);
const stufe = () => normalize(chimes([69, 73, 76, 81, 85, 88], 0.06, 6, 0.6), 0.7);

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
  hieb,
  schlag,
  biss,
  stampf,
  feuer,
  frost,
  blitz,
  zauber,
  heilung,
  schutz,
  gift,
  schlaf,
  trank,
  tod,
  ko,
  sieg,
  stufe,
  niederlage,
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
  console.error('Aufruf: node tools/gen-assets/battle-sound.js <Vorlagen-Ordner> [--wav] [--ffmpeg <Pfad>]');
  process.exit(1);
}
const fi = args.indexOf('--ffmpeg');
const ffmpeg = fi >= 0 ? args[fi + 1] : process.env.FFMPEG || 'ffmpeg';
const ext = args.includes('--wav') ? '.wav' : '.ogg';
const assets = path.join(dir, 'assets');
fs.mkdirSync(assets, { recursive: true });
for (const [name, fn] of [['titel', titel], ['kampf', kampf], ['boss', boss], ['lager', lager]]) {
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
