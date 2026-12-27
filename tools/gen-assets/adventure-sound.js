// Music and sounds of the action adventure template WURZELTEMPEL:
//   assets/titel.ogg    title and the clearing in front of the temple: E minor, harp, flute, a drone
//   assets/tempel.ogg   inside the temple: A minor, a walking bass, plucked chords, a bell melody
//   assets/boss.ogg     the Dornwurz: D minor, fast bass, big drums, a sharp lead
//   assets/ende.ogg     the spring flows again: C major, warm and wide
//   assets/*.wav        schwert, treffer, klirr, rolle, feuer, zuenden, brennen, autsch, sturz, scherben,
//                       rascheln, schieben, klick, rumpeln, knarren, fund, aufheben, schloss, puff, schrei,
//                       raetsel, menu_move, menu_select, menu_back, deny, text
//   node tools/gen-assets/adventure-sound.js <template-dir> [--wav] [--ffmpeg <path>]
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
  [40, [64, 67, 71], [[71, 8], [69, 4], [67, 4]]],
  [36, [64, 67, 72], [[72, 6], [71, 2], [69, 8]]],
  [38, [62, 66, 69], [[66, 4], [69, 4], [74, 6], [72, 2]]],
  [35, [63, 66, 71], [[71, 12], [_, 4]]],
  [40, [64, 67, 71], [[67, 4], [71, 4], [76, 6], [74, 2]]],
  [36, [64, 67, 72], [[72, 4], [74, 4], [76, 8]]],
  [33, [64, 69, 72], [[72, 6], [71, 2], [69, 4], [67, 4]]],
  [35, [63, 66, 71], [[66, 12], [_, 4]]],
  [36, [64, 67, 72], [[79, 8], [76, 4], [74, 4]]],
  [38, [62, 66, 69], [[74, 6], [76, 2], [78, 8]]],
  [40, [64, 67, 71], [[79, 4], [78, 4], [76, 4], [71, 4]]],
  [33, [64, 69, 72], [[72, 8], [69, 8]]],
  [36, [64, 67, 72], [[67, 4], [72, 4], [76, 4], [74, 4]]],
  [38, [62, 66, 69], [[72, 4], [71, 4], [69, 8]]],
  [35, [63, 66, 71], [[71, 6], [69, 2], [66, 4], [63, 4]]],
  [40, [64, 67, 71], [[64, 12], [_, 4]]],
];

const TEMPEL = [
  [45, [69, 72, 76], [[76, 6], [74, 2], [72, 4], [71, 4]]],
  [45, [69, 72, 76], [[72, 12], [_, 4]]],
  [41, [65, 69, 72], [[69, 6], [72, 2], [77, 4], [76, 4]]],
  [40, [64, 68, 71], [[76, 8], [71, 8]]],
  [45, [69, 72, 76], [[81, 6], [79, 2], [77, 4], [76, 4]]],
  [43, [67, 71, 74], [[74, 6], [76, 2], [77, 8]]],
  [41, [65, 69, 72], [[76, 4], [74, 4], [72, 4], [69, 4]]],
  [40, [64, 68, 71], [[68, 12], [_, 4]]],
  [38, [65, 69, 74], [[74, 6], [72, 2], [74, 4], [77, 4]]],
  [40, [64, 68, 71], [[76, 6], [74, 2], [71, 8]]],
  [45, [69, 72, 76], [[72, 4], [76, 4], [81, 4], [79, 4]]],
  [41, [65, 69, 72], [[77, 8], [76, 8]]],
  [38, [65, 69, 74], [[74, 4], [77, 4], [81, 6], [79, 2]]],
  [43, [67, 71, 74], [[79, 4], [77, 4], [74, 8]]],
  [40, [64, 68, 71], [[71, 4], [74, 4], [76, 4], [80, 4]]],
  [45, [69, 72, 76], [[81, 12], [_, 4]]],
];

const BOSS = [
  [38, [62, 65, 69], [[74, 4], [_, 2], [74, 2], [77, 4], [74, 4]]],
  [38, [62, 65, 69], [[81, 6], [79, 2], [77, 8]]],
  [34, [62, 65, 70], [[74, 4], [_, 2], [74, 2], [79, 4], [77, 4]]],
  [33, [61, 64, 69], [[76, 6], [73, 2], [69, 8]]],
  [38, [62, 65, 69], [[74, 2], [77, 2], [81, 2], [86, 2], [84, 4], [81, 4]]],
  [36, [60, 64, 67], [[79, 6], [76, 2], [72, 8]]],
  [34, [62, 65, 70], [[77, 4], [79, 4], [82, 4], [81, 4]]],
  [33, [61, 64, 69], [[81, 8], [76, 8]]],
  [31, [62, 67, 70], [[79, 4], [82, 4], [86, 6], [84, 2]]],
  [33, [61, 64, 69], [[85, 4], [81, 4], [76, 8]]],
  [38, [62, 65, 69], [[86, 4], [84, 4], [81, 4], [77, 4]]],
  [34, [62, 65, 70], [[82, 8], [79, 8]]],
  [31, [62, 67, 70], [[79, 4], [77, 4], [74, 4], [79, 4]]],
  [33, [61, 64, 69], [[81, 4], [85, 4], [88, 8]]],
  [38, [62, 65, 69], [[86, 6], [84, 2], [81, 4], [77, 4]]],
  [33, [61, 64, 69], [[76, 4], [_, 4], [69, 2], [69, 2], [_, 4]]],
];

const ENDE = [
  [48, [64, 67, 72], [[72, 6], [74, 2], [76, 8]]],
  [41, [65, 69, 72], [[77, 6], [76, 2], [74, 8]]],
  [45, [64, 69, 72], [[72, 4], [76, 4], [81, 6], [79, 2]]],
  [43, [62, 67, 71], [[79, 12], [_, 4]]],
  [48, [64, 67, 72], [[76, 6], [77, 2], [79, 8]]],
  [41, [65, 69, 72], [[81, 6], [79, 2], [77, 4], [76, 4]]],
  [38, [62, 65, 69], [[74, 4], [77, 4], [76, 4], [74, 4]]],
  [43, [62, 67, 71], [[71, 8], [74, 8]]],
  [41, [65, 69, 72], [[77, 6], [79, 2], [81, 8]]],
  [43, [62, 67, 71], [[83, 6], [81, 2], [79, 8]]],
  [40, [64, 67, 71], [[79, 4], [76, 4], [72, 4], [76, 4]]],
  [45, [64, 69, 72], [[81, 12], [_, 4]]],
  [41, [65, 69, 72], [[77, 4], [81, 4], [84, 6], [83, 2]]],
  [43, [62, 67, 71], [[81, 4], [79, 4], [74, 8]]],
  [43, [62, 65, 71], [[77, 6], [76, 2], [74, 8]]],
  [48, [64, 67, 72], [[72, 12], [_, 4]]],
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
  const { note, drum, flute, render } = createSynth({ bpm: 76, steps: bars.length * 16, seed: 41 });
  bars.forEach((bar, b) => {
    const base = b * 16;
    const [root, chord] = bar;
    const late = b >= 8;
    // harp: up and down through the chord
    const order = [0, 1, 2, 3, 4, 3, 2, 1];
    const tones = [chord[0] - 12, chord[1] - 12, chord[2] - 12, chord[0], chord[2]];
    for (let k = 0; k < 16; k += 2) note(base + k, 4, midi(tones[order[(k / 2) % 8]]), bell, 0.06, { release: 0.3 });
    // a low drone on the root and the fifth
    note(base, 16, midi(root), tri, 0.16, { attack: 0.2, release: 0.4 });
    note(base, 16, midi(root + 7), tri, 0.05, { attack: 0.3, release: 0.4 });
    melody(base, bar, (pos, len, n) => {
      note(pos, len, midi(n), flute, 0.14, { vibrato: 0.01, attack: 0.07, release: 0.15 });
      if (late) note(pos, len, midi(n - 12), bell, 0.03, { release: 0.25 });
    });
    if (late && b % 2 === 0) drum(base, 'taiko');
  });
  return render(0.78);
}

function tempel() {
  const bars = TEMPEL;
  const { note, drum, render } = createSynth({ bpm: 100, steps: bars.length * 16, seed: 42 });
  const walk = [0, 7, 12, 7, 0, 7, 10, 7];
  bars.forEach((bar, b) => {
    const base = b * 16;
    const [root, chord] = bar;
    // walking bass in eighths
    for (let k = 0; k < 8; k++) note(base + k * 2, 2, midi(root + walk[k] - 12), tri, 0.2, { release: 0.05 });
    // plucked chords on the off-beats
    for (const k of [2, 6, 10, 14]) for (const n of chord) note(base + k, 2, midi(n - 12), pulse(0.25), 0.022, { release: 0.06 });
    melody(base, bar, (pos, len, n) => {
      note(pos, len, midi(n), bell, 0.1, { release: 0.2 });
      note(pos, len, midi(n - 12), pulse(0.5), 0.02, { attack: 0.03, release: 0.1 });
    });
    for (const k of [0, 8]) drum(base + k, 'taikoHi');
    for (let k = 2; k < 16; k += 4) drum(base + k, 'rim');
    if (b % 4 === 3) drum(base + 14, 'taikoHi');
  });
  return render(0.8);
}

function boss() {
  const bars = BOSS;
  const { note, drum, render } = createSynth({ bpm: 156, steps: bars.length * 16, seed: 43 });
  const run = [0, 0, 12, 0, 0, 12, 1, 0, 0, 0, 12, 0, 3, 1, 0, -2];
  bars.forEach((bar, b) => {
    const base = b * 16;
    const [root, chord] = bar;
    for (let k = 0; k < 16; k++) note(base + k, 1, midi(root + run[k] - 12), saw0, 0.1, { release: 0.02 });
    for (const n of chord) note(base, 16, midi(n - 12), pulse(0.5), 0.02, { attack: 0.15, release: 0.2 });
    melody(base, bar, (pos, len, n) => {
      note(pos, len, midi(n), pulse(0.25), 0.065, { vibrato: 0.008, attack: 0.01, release: 0.05 });
      note(pos, len, midi(n - 12), saw0, 0.035, { attack: 0.02, release: 0.06 });
    });
    for (const k of [0, 6, 8]) drum(base + k, 'taiko');
    drum(base + 4, 'snare');
    drum(base + 12, 'snare');
    for (let k = 0; k < 16; k += 2) drum(base + k + 1, 'hat');
    if (b % 4 === 3) { drum(base + 14, 'snare'); drum(base + 15, 'snare'); }
    if (b === 0 || b === 8) drum(base, 'crash');
  });
  return render(0.84);
}

function ende() {
  const bars = ENDE;
  const { note, drum, flute, render } = createSynth({ bpm: 88, steps: bars.length * 16, seed: 44 });
  bars.forEach((bar, b) => {
    const base = b * 16;
    const [root, chord] = bar;
    const late = b >= 8;
    const tones = [chord[0] - 12, chord[1] - 12, chord[2] - 12, chord[0], chord[1], chord[2]];
    for (let k = 0; k < 16; k++) note(base + k, 2, midi(tones[[0, 1, 2, 3, 4, 5, 4, 3][k % 8]]), bell, 0.045, { release: 0.2 });
    note(base, 8, midi(root), tri, 0.18, { attack: 0.05, release: 0.3 });
    note(base + 8, 8, midi(root + 7), tri, 0.12, { attack: 0.05, release: 0.3 });
    melody(base, bar, (pos, len, n) => {
      note(pos, len, midi(n), flute, 0.14, { vibrato: 0.008, attack: 0.04, release: 0.12 });
      if (late) note(pos, len, midi(n - 12), pulse(0.5), 0.03, { attack: 0.05, release: 0.12 });
    });
    if (late) {
      drum(base, 'taiko');
      drum(base + 8, 'taikoHi');
    }
    if (b === 8) drum(base, 'crash');
  });
  return render(0.8);
}

// ---- sounds ------------------------------------------------------------------------------------

let seed = 7001;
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

/** Bell notes one after another. */
function chimes(notes, gap, decay, extra = 0) {
  const out = buffer(notes.length * gap + extra);
  notes.forEach((n, k) => {
    const f = midi(n);
    fill(out, (t) => (Math.sin(2 * Math.PI * f * t) * 0.6 + Math.sin(2 * Math.PI * f * 2 * t) * 0.2 + Math.sin(2 * Math.PI * f * 3 * t) * 0.08) * Math.exp(-t * decay), k * gap);
  });
  return out;
}

function schwert() {
  // the sword: a swish of noise sweeping up and down
  const out = buffer(0.2);
  let lp = 0;
  fill(out, (t) => {
    const w = noise();
    lp += (w - lp) * (0.08 + 0.6 * Math.sin((Math.PI * t) / 0.2));
    return (w - lp) * Math.sin((Math.PI * t) / 0.2) ** 1.5;
  });
  return normalize(out, 0.7);
}

function treffer() {
  // an enemy is hit: a short thud and a crunch
  const out = buffer(0.2);
  let lp = 0;
  fill(out, (t) => {
    lp += (noise() - lp) * 0.3;
    return Math.sin(2 * Math.PI * (160 - 300 * t) * t) * Math.exp(-t * 22) + lp * 0.9 * Math.exp(-t * 40);
  });
  return normalize(out, 0.85);
}

function klirr() {
  // the blade glances off armour: metal rings
  const out = buffer(0.32);
  fill(out, (t) => [1840, 2710, 3390, 4120].reduce((s, f, k) => s + Math.sin(2 * Math.PI * f * t + k) * Math.exp(-t * (12 + k * 5)), 0) * 0.3 + noise() * 0.6 * Math.exp(-t * 80));
  return normalize(out, 0.75);
}

function rolle() {
  // the roll: cloth rustles, a soft thump at the end
  const out = buffer(0.28);
  let lp = 0;
  fill(out, (t) => {
    lp += (noise() - lp) * 0.12;
    const thump = t > 0.18 ? Math.sin(2 * Math.PI * 90 * (t - 0.18)) * Math.exp(-(t - 0.18) * 30) * 0.6 : 0;
    return lp * Math.sin((Math.PI * Math.min(t, 0.2)) / 0.2) * 1.4 + thump;
  });
  return normalize(out, 0.7);
}

function feuer() {
  // the fire rod: a whoosh that opens up, with a few crackles
  const out = buffer(0.42);
  let lp = 0;
  fill(out, (t) => {
    lp += (noise() - lp) * (0.05 + 0.4 * Math.min(1, t / 0.12));
    const env = Math.min(1, t / 0.04) * Math.exp(-t * 6);
    return lp * env * 1.3 + (noise() > 0.985 ? noise() * env : 0) + Math.sin(2 * Math.PI * (200 + 400 * t) * t) * 0.2 * env;
  });
  return normalize(out, 0.8);
}

function zuenden() {
  // a torch catches fire: a soft whoomp and crackling
  const out = buffer(0.5);
  let lp = 0;
  fill(out, (t) => {
    lp += (noise() - lp) * 0.08;
    const whoomp = Math.sin(2 * Math.PI * (70 + 60 * Math.exp(-t * 10)) * t) * Math.exp(-t * 9);
    return whoomp * 0.7 + lp * 1.6 * Math.exp(-t * 4) * Math.min(1, t / 0.03) + (noise() > 0.99 ? noise() * 0.5 * Math.exp(-t * 3) : 0);
  });
  return normalize(out, 0.8);
}

function brennen() {
  // roots burn away: a long crackle that dies down
  const out = buffer(0.9);
  let lp = 0;
  fill(out, (t) => {
    lp += (noise() - lp) * 0.1;
    const env = Math.min(1, t / 0.1) * Math.exp(-t * 2.4);
    return lp * env * 1.2 + (noise() > 0.975 ? noise() * env * 1.4 : 0);
  });
  return normalize(out, 0.8);
}

function autsch() {
  // the hero is hit: a dull blow and a falling blip
  const out = buffer(0.26);
  let ph = 0;
  fill(out, (t) => {
    ph += (620 * Math.exp(-t * 6)) / RATE;
    return Math.sin(2 * Math.PI * (110 - 100 * t) * t) * Math.exp(-t * 20) * 0.9 + pulse(0.5)(ph) * 0.14 * Math.exp(-t * 7);
  });
  return normalize(out, 0.8);
}

function sturz() {
  // falling into a pit: a long whistle falling in pitch
  const out = buffer(0.75);
  let ph = 0;
  fill(out, (t) => {
    ph += (1400 * Math.exp(-t * 2.6)) / RATE;
    return Math.sin(2 * Math.PI * ph) * 0.5 * Math.min(1, t / 0.02) * Math.min(1, (0.75 - t) / 0.2);
  });
  return normalize(out, 0.6);
}

function krug() {
  // a jar shatters: a crack and clinking shards
  const out = buffer(0.36);
  fill(out, (t) => noise() * Math.exp(-t * 45) * 0.9 + Math.sin(2 * Math.PI * 260 * t) * Math.exp(-t * 30) * 0.4);
  for (let k = 0; k < 6; k++) {
    const at = 0.04 + k * 0.045 + (k % 2) * 0.012;
    const f = 2200 + ((k * 731) % 1600);
    fill(out, (t) => (t < 0.06 ? Math.sin(2 * Math.PI * f * t) * Math.exp(-t * 60) * 0.35 : 0), at);
  }
  return normalize(out, 0.75);
}

function gras() {
  // grass is cut: a short bright rustle
  const out = buffer(0.14);
  let prev = 0;
  fill(out, (t) => {
    const w = noise();
    const hp = w - prev;
    prev = w;
    return hp * Math.sin((Math.PI * t) / 0.14);
  });
  return normalize(out, 0.55);
}

function schieben() {
  // a stone block slides: a low grinding scrape
  const out = buffer(0.5);
  let lp = 0;
  let lp2 = 0;
  fill(out, (t) => {
    lp += (noise() - lp) * 0.06;
    lp2 += (lp - lp2) * 0.2;
    return lp2 * 6 * (0.7 + 0.3 * Math.sin(t * 90)) * Math.min(1, t / 0.05) * Math.min(1, (0.5 - t) / 0.08);
  });
  return normalize(out, 0.75);
}

function klick() {
  // a pressure plate clicks down
  const out = buffer(0.14);
  fill(out, (t) => Math.sin(2 * Math.PI * 520 * t) * Math.exp(-t * 60) + noise() * Math.exp(-t * 120) * 0.5 + Math.sin(2 * Math.PI * 140 * t) * Math.exp(-t * 30) * 0.6);
  return normalize(out, 0.75);
}

function tuer() {
  // a door or bars open: a rumble and a clunk at the end
  const out = buffer(0.75);
  let lp = 0;
  let lp2 = 0;
  fill(out, (t) => {
    lp += (noise() - lp) * 0.05;
    lp2 += (lp - lp2) * 0.1;
    const rumble = lp2 * 9 * Math.min(1, t / 0.1) * Math.min(1, Math.max(0, 0.6 - t) / 0.15);
    const c = t - 0.6;
    const clunk = c > 0 ? Math.sin(2 * Math.PI * 80 * c) * Math.exp(-c * 25) + noise() * Math.exp(-c * 70) * 0.4 : 0;
    return rumble + clunk;
  });
  return normalize(out, 0.85);
}

function truhe() {
  // a chest opens: a wooden creak rising in pitch
  const out = buffer(0.42);
  let ph = 0;
  fill(out, (t) => {
    ph += (180 + 260 * (t / 0.42)) / RATE;
    const grain = 0.6 + 0.4 * Math.sin(t * 280) * Math.sin(t * 61);
    return saw0(ph) * 0.3 * grain * Math.min(1, t / 0.03) * Math.min(1, (0.42 - t) / 0.08);
  });
  return normalize(out, 0.65);
}

function fanfare(notes, bpm) {
  const steps = notes.reduce((s, [, l]) => s + l, 0) + 2;
  const { note, drum, render } = createSynth({ bpm, steps, seed: 97 });
  let pos = 0;
  let last = 0;
  for (const [n, l] of notes) {
    last = pos;
    for (const m of Array.isArray(n) ? n : [n]) {
      note(pos, l, midi(m), pulse(0.25), 0.1, { vibrato: 0.006, attack: 0.02, release: 0.1 });
      note(pos, l, midi(m - 12), tri, 0.08, { attack: 0.02, release: 0.1 });
    }
    pos += l;
  }
  drum(last, 'taiko');
  return render(0.8);
}

// an item is found: a short rising call that ends on an open chord
const fund = () => fanfare([[64, 2], [67, 2], [71, 2], [76, 4], [74, 2], [76, 2], [[67, 71, 76, 79], 6]], 176);
const raetsel = () => normalize(chimes([76, 79, 83, 88, 86, 91], 0.09, 4.5, 0.6), 0.7);
const aufheben = () => normalize(chimes([84, 91], 0.05, 14, 0.12), 0.6);
const schluessel = () => normalize(chimes([81, 88, 93], 0.07, 8, 0.3), 0.65);

function puff() {
  // an enemy vanishes: a soft poof that sinks
  const out = buffer(0.36);
  let ph = 0;
  let lp = 0;
  fill(out, (t) => {
    ph += (420 * Math.exp(-t * 6) + 80) / RATE;
    lp += (noise() - lp) * (0.35 * Math.exp(-t * 6) + 0.03);
    return (tri(ph) * 0.3 + lp) * Math.min(1, t / 0.01) * Math.exp(-t * 7);
  });
  return normalize(out, 0.8);
}

function schrei() {
  // the Dornwurz roars: a rough low growl with a rising hiss
  const out = buffer(0.95);
  let ph = 0;
  let lp = 0;
  fill(out, (t) => {
    ph += (70 + 30 * Math.sin(t * 9) + 40 * t) / RATE;
    lp += (noise() - lp) * 0.3;
    const env = Math.min(1, t / 0.12) * Math.min(1, (0.95 - t) / 0.3);
    return (saw0(ph) * 0.5 * (0.7 + 0.3 * noise()) + saw0(ph * 1.5) * 0.2 + lp * 0.3 * t) * env;
  });
  return normalize(out, 0.9);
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
  schwert,
  treffer,
  klirr,
  rolle,
  feuer,
  zuenden,
  brennen,
  autsch,
  sturz,
  scherben: krug,
  rascheln: gras,
  schieben,
  klick,
  rumpeln: tuer,
  knarren: truhe,
  fund,
  aufheben,
  schloss: schluessel,
  puff,
  schrei,
  raetsel,
  menu_move: () => blip([1319], 0.045, tri, 1),
  menu_select: () => blip([880, 1319], 0.07, pulse(0.5), 1),
  menu_back: () => blip([988, 659], 0.07, pulse(0.5), 1),
  deny: () => blip([156, 147], 0.09, pulse(0.5), 1),
  text: () => blip([1760], 0.025, pulse(0.5), 0.7),
};

function encode(wavBuf, out, ffmpeg) {
  if (out.endsWith('.wav')) return fs.writeFileSync(out, wavBuf);
  const res = spawnSync(ffmpeg, ['-y', '-loglevel', 'error', '-f', 'wav', '-i', 'pipe:0', '-c:a', 'libvorbis', '-q:a', '4', out], { input: wavBuf });
  if (res.status !== 0) throw new Error('ffmpeg ist fehlgeschlagen' + (res.error ? ': ' + res.error.message : ': ' + res.stderr));
}

const args = process.argv.slice(2);
const dir = args.find((a, i) => !a.startsWith('--') && args[i - 1] !== '--ffmpeg');
if (!dir) {
  console.error('Aufruf: node tools/gen-assets/adventure-sound.js <Vorlagen-Ordner> [--wav] [--ffmpeg <Pfad>]');
  process.exit(1);
}
const fi = args.indexOf('--ffmpeg');
const ffmpeg = fi >= 0 ? args[fi + 1] : process.env.FFMPEG || 'ffmpeg';
const ext = args.includes('--wav') ? '.wav' : '.ogg';
const assets = path.join(dir, 'assets');
fs.mkdirSync(assets, { recursive: true });
for (const [name, fn] of [['titel', titel], ['tempel', tempel], ['boss', boss], ['ende', ende]]) {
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
