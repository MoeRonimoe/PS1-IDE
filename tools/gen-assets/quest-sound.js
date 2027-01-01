// Music and sounds of the RPG template BRUECKENSCHLAG:
//   assets/titel.ogg   the title: a folk ballad in G major (flute, harp, bass), 3/4
//   assets/dorf.ogg    Lindenau and Birkenfeld: a cheerful Laendler in D major (clarinet, oom-pah-pah)
//   assets/wald.ogg    the Eichwald: A dorian, harp and flute, birds now and then
//   assets/moor.ogg    the moor: E minor, slow, a drone, bells and dripping water
//   assets/kampf.ogg   the battles: driving D minor with bass, chords, lead and drums
//   assets/boss.ogg    the Borkenfuerst and the Moorwicht: C minor with an ostinato and big drums
//   assets/fest.ogg    the new bridge: a fast jig in G major (fiddle, accordion, drums)
//   assets/*.wav       menu_move, menu_select, menu_back, deny, text (typewriter), truhe, taler,
//                      tuer, hammer, hieb, schuss, biss, zauber, heilung, gift, wurzel, feuer,
//                      tod, ko, sieg, stufe, flucht, angriff (a fight begins), quest, bellen, platsch
//   node tools/gen-assets/quest-sound.js <template-dir> [--wav] [--ffmpeg <path>]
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
  [43, [67, 71, 74], [[74, 6], [72, 3], [71, 3]]],
  [48, [64, 67, 72], [[72, 6], [71, 3], [69, 3]]],
  [43, [67, 71, 74], [[71, 3], [74, 3], [79, 6]]],
  [50, [66, 69, 74], [[78, 9], [_, 3]]],
  [40, [64, 67, 71], [[76, 6], [74, 3], [71, 3]]],
  [48, [64, 67, 72], [[72, 6], [74, 3], [76, 3]]],
  [50, [66, 69, 74], [[74, 6], [72, 3], [69, 3]]],
  [43, [67, 71, 74], [[67, 9], [_, 3]]],
  [48, [64, 67, 72], [[76, 6], [79, 3], [76, 3]]],
  [43, [67, 71, 74], [[74, 6], [71, 3], [67, 3]]],
  [45, [64, 69, 72], [[72, 3], [74, 3], [76, 3], [72, 3]]],
  [50, [66, 69, 74], [[74, 9], [_, 3]]],
  [40, [64, 67, 71], [[79, 6], [78, 3], [76, 3]]],
  [48, [64, 67, 72], [[76, 6], [74, 3], [72, 3]]],
  [50, [66, 69, 74], [[71, 3], [72, 3], [74, 3], [78, 3]]],
  [43, [67, 71, 74], [[79, 9], [_, 3]]],
];

const DORF = [
  [50, [66, 69, 74], [[74, 3], [78, 3], [81, 3], [78, 3]]],
  [45, [64, 69, 73], [[76, 6], [73, 3], [69, 3]]],
  [45, [64, 67, 73], [[73, 3], [76, 3], [79, 3], [76, 3]]],
  [50, [66, 69, 74], [[74, 6], [78, 6]]],
  [55, [67, 71, 74], [[79, 3], [78, 3], [76, 3], [74, 3]]],
  [50, [66, 69, 74], [[78, 3], [76, 3], [74, 3], [73, 3]]],
  [45, [64, 69, 73], [[71, 3], [73, 3], [76, 3], [73, 3]]],
  [50, [66, 69, 74], [[74, 9], [_, 3]]],
  [55, [67, 71, 74], [[71, 3], [74, 3], [79, 6]]],
  [50, [66, 69, 74], [[78, 3], [74, 3], [69, 6]]],
  [52, [64, 67, 71], [[67, 3], [71, 3], [76, 3], [74, 3]]],
  [45, [64, 69, 73], [[73, 9], [_, 3]]],
  [55, [67, 71, 74], [[83, 3], [81, 3], [79, 3], [78, 3]]],
  [50, [66, 69, 74], [[76, 3], [78, 3], [81, 6]]],
  [45, [64, 67, 73], [[79, 3], [76, 3], [73, 3], [69, 3]]],
  [50, [66, 69, 74], [[74, 6], [_, 6]]],
];

const WALD = [
  [45, [64, 69, 72], [[76, 8], [74, 4], [72, 4]]],
  [43, [62, 67, 71], [[71, 8], [67, 8]]],
  [41, [60, 65, 69], [[69, 6], [71, 2], [72, 4], [74, 4]]],
  [45, [64, 69, 72], [[76, 12], [_, 4]]],
  [45, [64, 69, 72], [[81, 6], [79, 2], [76, 4], [74, 4]]],
  [50, [62, 66, 69], [[74, 8], [78, 8]]],
  [41, [60, 65, 69], [[77, 6], [76, 2], [74, 4], [72, 4]]],
  [40, [64, 68, 71], [[71, 12], [_, 4]]],
];

const MOOR = [
  [40, [64, 67, 71], [[71, 8], [_, 8]]],
  [40, [64, 67, 71], [[72, 6], [71, 2], [67, 8]]],
  [36, [64, 67, 72], [[64, 8], [_, 4], [67, 4]]],
  [35, [63, 66, 71], [[66, 12], [_, 4]]],
  [40, [64, 67, 71], [[76, 8], [74, 4], [71, 4]]],
  [45, [64, 69, 72], [[72, 8], [69, 8]]],
  [36, [64, 67, 72], [[71, 6], [72, 2], [74, 8]]],
  [35, [63, 66, 71], [[71, 12], [_, 4]]],
];

const KAMPF = [
  [38, [62, 65, 69], [[74, 2], [_, 2], [74, 2], [76, 2], [77, 4], [74, 4]]],
  [46, [62, 65, 70], [[77, 4], [79, 2], [77, 2], [74, 8]]],
  [48, [64, 67, 72], [[76, 2], [_, 2], [76, 2], [77, 2], [79, 4], [76, 4]]],
  [45, [64, 69, 73], [[73, 6], [76, 2], [81, 8]]],
  [38, [62, 65, 69], [[81, 2], [79, 2], [77, 2], [76, 2], [74, 4], [77, 4]]],
  [43, [62, 67, 70], [[79, 4], [77, 4], [74, 4], [70, 4]]],
  [45, [64, 69, 73], [[73, 4], [76, 4], [79, 4], [76, 4]]],
  [45, [64, 69, 73], [[81, 8], [_, 4], [69, 2], [73, 2]]],
];

const BOSS = [
  [36, [63, 67, 72], [[72, 8], [74, 8]]],
  [36, [63, 67, 72], [[75, 8], [74, 4], [72, 4]]],
  [32, [63, 68, 72], [[68, 8], [72, 8]]],
  [31, [62, 67, 71], [[71, 12], [_, 4]]],
  [36, [63, 67, 72], [[79, 4], [80, 4], [79, 4], [75, 4]]],
  [41, [65, 68, 72], [[77, 8], [72, 8]]],
  [32, [63, 68, 72], [[75, 4], [77, 4], [80, 8]]],
  [31, [62, 67, 71], [[79, 8], [74, 8]]],
];

// 6/8: 12 sixteenths per bar in two groups of three eighths
const FEST = [
  [43, [67, 71, 74], [[67, 2], [71, 2], [74, 2], [79, 2], [74, 2], [71, 2]]],
  [48, [64, 67, 72], [[72, 2], [76, 2], [79, 2], [76, 2], [72, 2], [69, 2]]],
  [43, [67, 71, 74], [[71, 2], [74, 2], [79, 2], [83, 4], [81, 2]]],
  [50, [66, 69, 74], [[81, 2], [78, 2], [74, 2], [69, 6]]],
  [43, [67, 71, 74], [[79, 2], [78, 2], [76, 2], [74, 2], [72, 2], [71, 2]]],
  [48, [64, 67, 72], [[72, 2], [74, 2], [76, 2], [79, 4], [76, 2]]],
  [50, [66, 69, 74], [[74, 2], [78, 2], [81, 2], [78, 2], [76, 2], [73, 2]]],
  [43, [67, 71, 74], [[79, 6], [67, 6]]],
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
  const { note, drum, flute, render } = createSynth({ bpm: 92, steps: bars.length * 12, seed: 41 });
  bars.forEach((bar, b) => {
    const base = b * 12;
    const [root, chord] = bar;
    const late = b >= 8;
    // harp: the chord broken in eighths
    const tones = [chord[0] - 12, chord[1] - 12, chord[2] - 12, chord[0], chord[2] - 12, chord[1] - 12];
    for (let k = 0; k < 6; k++) note(base + k * 2, 4, midi(tones[k]), bell, 0.05, { release: 0.3 });
    note(base, 12, midi(root - 12), tri, 0.17, { attack: 0.04, release: 0.3 });
    melody(base, bar, (pos, len, n) => {
      note(pos, len, midi(n), flute, 0.14, { vibrato: 0.008, attack: 0.05, release: 0.12 });
      if (late) note(pos, len, midi(n - 12), pulse(0.5), 0.022, { attack: 0.06, release: 0.12 });
    });
    if (late) drum(base, 'taiko');
    if (b === 8) drum(base, 'crash');
  });
  return render(0.8);
}

function dorf() {
  const bars = DORF;
  const { note, drum, render } = createSynth({ bpm: 120, steps: bars.length * 12, seed: 42 });
  bars.forEach((bar, b) => {
    const base = b * 12;
    const [root, chord] = bar;
    // oom-pah-pah: bass on 1 (root, then the fifth every other bar), the chord on 2 and 3
    note(base, 3, midi(root - 12 + (b % 2 ? 7 : 0)), tri, 0.2, { release: 0.05 });
    for (const k of [4, 8]) for (const n of chord) note(base + k, 2, midi(n - 12), pulse(0.5), 0.026, { release: 0.04 });
    melody(base, bar, (pos, len, n) => {
      note(pos, len, midi(n), pulse(0.25), 0.065, { vibrato: 0.005, attack: 0.01, release: 0.05 });
      note(pos, len, midi(n - 12), tri, 0.05, { attack: 0.01, release: 0.05 });
    });
    drum(base, 'kick');
    drum(base + 4, 'hat');
    drum(base + 8, 'hat');
    if (b % 4 === 3) drum(base + 10, 'snare');
  });
  return render(0.8);
}

function wald() {
  const bars = [...WALD, ...WALD];
  const { note, flute, noise, render } = createSynth({ bpm: 84, steps: bars.length * 16, seed: 43 });
  bars.forEach((bar, b) => {
    const base = b * 16;
    const [root, chord] = bar;
    const second = b >= WALD.length;
    const order = [0, 1, 2, 1, 0, 1, 2, 3];
    const tones = [chord[0] - 12, chord[1] - 12, chord[2] - 12, chord[0]];
    for (let k = 0; k < 8; k++) note(base + k * 2, 3, midi(tones[order[k]]), bell, 0.045, { release: 0.25 });
    note(base, 16, midi(root - 12), tri, 0.15, { attack: 0.1, release: 0.4 });
    melody(base, bar, (pos, len, n) => {
      note(pos, len, midi(second ? n + 12 : n), flute, second ? 0.09 : 0.12, { vibrato: 0.01, attack: 0.06, release: 0.15 });
    });
    // a bird: two quick high notes, now and then
    if (b % 3 === 1) {
      const at = base + 10 + Math.round(noise() * 2);
      note(at, 1, midi(96), bell, 0.03, { release: 0.02 });
      note(at + 1, 1, midi(100), bell, 0.025, { release: 0.02 });
    }
  });
  return render(0.78);
}

function moor() {
  const bars = [...MOOR, ...MOOR];
  const { note, flute, drum, render } = createSynth({ bpm: 66, steps: bars.length * 16, seed: 44 });
  bars.forEach((bar, b) => {
    const base = b * 16;
    const [root, chord] = bar;
    // drone: the root and its fifth, slowly swelling
    note(base, 16, midi(root - 12), saw0, 0.05, { attack: 0.6, release: 0.6 });
    note(base, 16, midi(root - 5), tri, 0.06, { attack: 0.6, release: 0.6 });
    for (const k of [0, 6, 12]) note(base + k, 4, midi(chord[(k / 6) % 3]), bell, 0.04, { release: 0.6 });
    melody(base, bar, (pos, len, n) => note(pos, len, midi(n - 12), flute, 0.13, { vibrato: 0.012, attack: 0.12, release: 0.3 }));
    // dripping water
    note(base + 9, 1, midi(91 + (b % 3) * 2), bell, 0.03, { release: 0.05 });
    if (b % 2) drum(base + 8, 'taikoHi');
    if (b >= MOOR.length) drum(base, 'taiko');
  });
  return render(0.78);
}

function kampf() {
  const bars = [...KAMPF, ...KAMPF];
  const { note, drum, render } = createSynth({ bpm: 150, steps: bars.length * 16, seed: 45 });
  const bassRun = [0, 0, 12, 0, 0, 12, 10, 7];
  bars.forEach((bar, b) => {
    const base = b * 16;
    const [root, chord] = bar;
    const second = b >= KAMPF.length;
    for (let k = 0; k < 8; k++) note(base + k * 2, 2, midi(root + bassRun[k] - 12), saw0, 0.12, { release: 0.03 });
    for (const k of [2, 6, 10, 14]) for (const n of chord) note(base + k, 1, midi(n - 12), pulse(0.25), 0.028, { release: 0.03 });
    melody(base, bar, (pos, len, n) => {
      note(pos, len, midi(n), pulse(0.125), 0.07, { vibrato: 0.005, attack: 0.01, release: 0.04 });
      note(pos, len, midi(second ? n + 12 : n - 12), second ? pulse(0.5) : saw0, second ? 0.025 : 0.035, { attack: 0.01, release: 0.04 });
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
  const bars = [...BOSS, ...BOSS];
  const { note, drum, render } = createSynth({ bpm: 156, steps: bars.length * 16, seed: 46 });
  const run = [0, 0, 12, 0, 0, 12, 1, 0, 0, 0, 12, 0, 3, 1, 0, -1];
  bars.forEach((bar, b) => {
    const base = b * 16;
    const [root, chord] = bar;
    const second = b >= BOSS.length;
    for (let k = 0; k < 16; k++) note(base + k, 1, midi(root + run[k] - 12), saw0, 0.1, { release: 0.02 });
    for (const n of chord) note(base, 16, midi(n - 12), pulse(0.5), 0.022, { attack: 0.2, release: 0.2 });
    melody(base, bar, (pos, len, n) => {
      note(pos, len, midi(second ? n + 12 : n), saw0, 0.06, { vibrato: 0.01, attack: 0.03, release: 0.08 });
      note(pos, len, midi(second ? n : n + 12), pulse(0.25), 0.025, { attack: 0.03, release: 0.08 });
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

function fest() {
  const bars = [...FEST, ...FEST];
  const { note, drum, render } = createSynth({ bpm: 150, steps: bars.length * 12, seed: 47 });
  bars.forEach((bar, b) => {
    const base = b * 12;
    const [root, chord] = bar;
    const second = b >= FEST.length;
    // accordion: bass on each group, the chord after it
    for (const g of [0, 6]) {
      note(base + g, 2, midi(root - 12 + (g ? 7 : 0)), tri, 0.18, { release: 0.04 });
      for (const k of [2, 4]) for (const n of chord) note(base + g + k, 2, midi(n - 12), pulse(0.5), 0.02, { release: 0.03 });
    }
    // fiddle
    melody(base, bar, (pos, len, n) => {
      note(pos, len, midi(n), saw0, 0.06, { vibrato: 0.007, attack: 0.01, release: 0.04 });
      if (second) note(pos, len, midi(n + 12), pulse(0.25), 0.025, { attack: 0.01, release: 0.04 });
    });
    drum(base, 'kick');
    drum(base + 6, 'kick');
    drum(base + 3, 'clap');
    drum(base + 9, 'clap');
    for (const k of [1, 2, 4, 5, 7, 8, 10, 11]) drum(base + k, 'hat');
    if (b === 0 || b === FEST.length) drum(base, 'crash');
  });
  return render(0.82);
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

function fill(out, fn) {
  for (let i = 0; i < out.length; i++) out[i] += fn(i / RATE, i);
  return out;
}

/** Adds a sound generated by fn(t) at the time `at`. */
function add(out, at, len, fn) {
  const s = Math.round(at * RATE);
  for (let i = 0; i < Math.round(len * RATE) && s + i < out.length; i++) out[s + i] += fn(i / RATE);
}

/** Bell notes one after another. */
function chimes(notes, gap, decay, extra = 0) {
  const out = buffer(notes.length * gap + extra);
  notes.forEach((n, k) => {
    const f = midi(n);
    add(out, k * gap, notes.length * gap + extra, (t) =>
      (Math.sin(2 * Math.PI * f * t) * 0.6 + Math.sin(2 * Math.PI * f * 2 * t) * 0.2 + Math.sin(2 * Math.PI * f * 3 * t) * 0.08) * Math.exp(-t * decay));
  });
  return out;
}

/** A knock of wood: a short resonant tone with a noisy attack. */
function knock(out, at, f, level, decay = 30) {
  let lp = 0;
  add(out, at, 0.25, (t) => {
    const w = noise();
    lp += (w - lp) * 0.4;
    return (Math.sin(2 * Math.PI * f * t) * 0.8 + Math.sin(2 * Math.PI * f * 2.7 * t) * 0.3) * Math.exp(-t * decay) * level + lp * level * 0.6 * Math.exp(-t * 80);
  });
}

function hammer() {
  // the carpenter's hammer on a beam: a bright knock and a short ring of the nail
  const out = buffer(0.35);
  knock(out, 0, 310, 1, 26);
  add(out, 0, 0.3, (t) => Math.sin(2 * Math.PI * 2350 * t) * 0.12 * Math.exp(-t * 20));
  return normalize(out, 0.85);
}

function hieb() {
  // a blow with hammer, staff or paw: a short swish, then a dull thud
  const out = buffer(0.36);
  let lp = 0;
  fill(out, (t) => {
    const w = noise();
    lp += (w - lp) * (0.05 + 0.5 * Math.min(1, t / 0.1));
    return t < 0.11 ? (w - lp) * Math.sin((Math.PI * t) / 0.11) * 0.5 : 0;
  });
  add(out, 0.1, 0.26, (t) => Math.sin(2 * Math.PI * (110 - 60 * t) * t) * Math.exp(-t * 18) + noise() * 0.4 * Math.exp(-t * 45));
  return normalize(out, 0.88);
}

function schuss() {
  // the sling: a whirl, a snap and the pebble whistling away
  const out = buffer(0.4);
  let lp = 0;
  fill(out, (t) => {
    const w = noise();
    lp += (w - lp) * 0.3;
    const whirl = t < 0.16 ? lp * (0.5 + 0.5 * Math.sin(t * 160)) * 0.5 : 0;
    const snap = t > 0.15 && t < 0.18 ? w * 0.9 : 0;
    const f = 1800 - 2200 * Math.max(0, t - 0.17);
    const whistle = t > 0.17 ? Math.sin(2 * Math.PI * f * (t - 0.17)) * 0.18 * Math.exp(-(t - 0.17) * 9) : 0;
    return whirl + snap + whistle;
  });
  return normalize(out, 0.8);
}

function biss() {
  // a grunt or a caw and the snap of teeth or beak
  const out = buffer(0.34);
  let ph = 0;
  fill(out, (t) => {
    ph += (170 + 50 * Math.sin(t * 60)) / RATE;
    const grunt = t < 0.2 ? saw0(ph) * 0.35 * Math.sin((Math.PI * t) / 0.2) * (0.7 + 0.3 * noise()) : 0;
    const c = t - 0.19;
    const snap = c > 0 ? noise() * Math.exp(-c * 45) + Math.sin(2 * Math.PI * 900 * c) * 0.3 * Math.exp(-c * 60) : 0;
    return grunt + snap * 0.8;
  });
  return normalize(out, 0.85);
}

function zauber() {
  // herbs are gathered: a rising, airy tone with a rustle
  const out = buffer(0.5);
  let ph = 0;
  let lp = 0;
  fill(out, (t) => {
    ph += (330 + 800 * (t / 0.5) ** 2) / RATE;
    lp += (noise() - lp) * 0.25;
    const env = Math.min(1, t / 0.1) * Math.min(1, (0.5 - t) / 0.08);
    return (tri(ph) * 0.28 + Math.sin(2 * Math.PI * ph * 2) * 0.12 + lp * 0.22) * env;
  });
  return normalize(out, 0.7);
}

function heilung() {
  const out = chimes([74, 79, 83, 86, 91], 0.085, 5, 0.5);
  fill(out, (t) => noise() * 0.04 * Math.exp(-t * 3) * Math.abs(Math.sin(t * 60)));
  return normalize(out, 0.7);
}

function gift() {
  // poison and mud: bubbles
  const out = buffer(0.6);
  for (let k = 0; k < 7; k++) {
    const at = k * 0.075 + (k % 2) * 0.02;
    const f0 = 240 + (k * 41) % 170;
    add(out, at, 0.07, (t) => Math.sin(2 * Math.PI * (f0 + 2000 * t) * t) * Math.sin((Math.PI * t) / 0.07) * 0.6);
  }
  return normalize(out, 0.75);
}

function wurzel() {
  // roots and nettles: creaking wood and rustling leaves
  const out = buffer(0.7);
  let lp = 0;
  let ph = 0;
  fill(out, (t) => {
    const w = noise();
    lp += (w - lp) * 0.15;
    ph += (70 + 30 * Math.sin(t * 9)) / RATE;
    const creak = saw0(ph) * (0.5 + 0.5 * Math.sin(t * 240)) * 0.3 * Math.min(1, t / 0.1) * Math.exp(-t * 2.5);
    const rustle = (w - lp) * 0.35 * Math.abs(Math.sin(t * 23)) * Math.exp(-t * 2);
    return creak + rustle;
  });
  return normalize(out, 0.8);
}

function feuer() {
  // the glowing pebble: a whoosh that opens up, with crackles
  const out = buffer(0.75);
  let lp = 0;
  fill(out, (t) => {
    const w = noise();
    lp += (w - lp) * (0.04 + 0.35 * Math.min(1, t / 0.2));
    const env = Math.min(1, t / 0.06) * Math.exp(-Math.max(0, t - 0.25) * 5);
    const crackle = noise() > 0.992 ? noise() * 2 : 0;
    return lp * env * 1.2 + crackle * env;
  });
  return normalize(out, 0.85);
}

function tod() {
  // a monster vanishes: a falling sweep in a puff of noise
  const out = buffer(0.6);
  let ph = 0;
  let lp = 0;
  fill(out, (t) => {
    ph += (520 * Math.exp(-t * 4) + 70) / RATE;
    lp += (noise() - lp) * (0.3 * Math.exp(-t * 3) + 0.02);
    return (tri(ph) * 0.35 + lp * 0.8) * Math.min(1, t / 0.02) * Math.exp(-t * 3.6);
  });
  return normalize(out, 0.8);
}

function ko() {
  // someone of the group goes down: a thud and a sinking tone
  const out = buffer(0.55);
  let ph = 0;
  fill(out, (t) => {
    ph += (330 * Math.exp(-t * 3)) / RATE;
    const thud = Math.sin(2 * Math.PI * (90 - 50 * t) * t) * Math.exp(-t * 18);
    return thud * 0.8 + pulse(0.5)(ph) * 0.12 * Math.exp(-t * 4);
  });
  return normalize(out, 0.8);
}

function fanfare(notes, bpm) {
  const steps = notes.reduce((s, [, l]) => s + l, 0) + 4;
  const { note, drum, render } = createSynth({ bpm, steps, seed: 97 });
  let pos = 0;
  let last = 0;
  for (const [n, l] of notes) {
    last = pos;
    for (const m of Array.isArray(n) ? n : [n]) {
      note(pos, l, midi(m), pulse(0.25), 0.11, { vibrato: 0.006, attack: 0.02, release: 0.08 });
      note(pos, l, midi(m - 12), tri, 0.08, { attack: 0.02, release: 0.08 });
    }
    pos += l;
  }
  drum(0, 'snare');
  drum(last, 'kick');
  drum(last, 'crash');
  return render(0.8);
}

const sieg = () => fanfare([[67, 1], [71, 1], [74, 1], [79, 3], [76, 2], [79, 1], [[71, 74, 79], 8]], 150);
const stufe = () => normalize(chimes([67, 71, 74, 79, 83, 86], 0.06, 6, 0.6), 0.7);
const quest = () => normalize(chimes([79, 84, 88], 0.11, 4, 0.6), 0.7);

function truhe() {
  // a chest: the lid creaks open, then a little chime
  const out = buffer(0.8);
  let ph = 0;
  add(out, 0, 0.32, (t) => {
    ph += (240 + 180 * t) / RATE;
    return saw0(ph) * (0.5 + 0.5 * Math.sin(t * 310)) * 0.25 * Math.sin((Math.PI * t) / 0.32);
  });
  knock(out, 0.3, 180, 0.5, 40);
  const ch = chimes([84, 88, 91], 0.07, 7, 0.3);
  for (let i = 0; i < ch.length && i + Math.round(0.34 * RATE) < out.length; i++) out[i + Math.round(0.34 * RATE)] += ch[i] * 0.6;
  return normalize(out, 0.75);
}

function taler() {
  // coins: two bright clinks
  const out = buffer(0.4);
  for (const [at, f] of [[0, 2637], [0.07, 3136]]) {
    add(out, at, 0.33, (t) => (Math.sin(2 * Math.PI * f * t) * 0.5 + Math.sin(2 * Math.PI * f * 1.51 * t) * 0.25) * Math.exp(-t * 11));
  }
  return normalize(out, 0.7);
}

function tuer() {
  // a door: a short creak and the latch
  const out = buffer(0.5);
  let ph = 0;
  add(out, 0, 0.3, (t) => {
    ph += (180 + 120 * Math.sin(t * 12)) / RATE;
    return saw0(ph) * (0.5 + 0.5 * Math.sin(t * 260)) * 0.25 * Math.sin((Math.PI * t) / 0.3);
  });
  knock(out, 0.3, 140, 0.9, 35);
  return normalize(out, 0.8);
}

function flucht() {
  // running away: quick footsteps and a whoosh
  const out = buffer(0.6);
  for (let k = 0; k < 6; k++) knock(out, k * 0.08, 95 + (k % 2) * 20, 0.6 - k * 0.06, 45);
  let lp = 0;
  fill(out, (t) => {
    const w = noise();
    lp += (w - lp) * 0.2;
    return (w - lp) * 0.18 * Math.sin(Math.min(1, t / 0.6) * Math.PI);
  });
  return normalize(out, 0.8);
}

function angriff() {
  // a fight begins: a rising sweep and a drum hit
  const out = buffer(0.7);
  let ph = 0;
  let lp = 0;
  fill(out, (t) => {
    const w = noise();
    lp += (w - lp) * (0.05 + 0.5 * Math.min(1, t / 0.35));
    ph += (200 + 1600 * Math.min(1, t / 0.35)) / RATE;
    return t < 0.35 ? ((w - lp) * 0.4 + saw0(ph) * 0.12) * (t / 0.35) : 0;
  });
  add(out, 0.34, 0.36, (t) => Math.sin(2 * Math.PI * (70 + 80 * Math.exp(-t * 20)) * t) * Math.exp(-t * 7) + noise() * 0.4 * Math.exp(-t * 30));
  return normalize(out, 0.9);
}

function bellen() {
  // Strolch barks twice
  const out = buffer(0.55);
  for (const at of [0, 0.24]) {
    let ph = 0;
    add(out, at, 0.16, (t) => {
      ph += (420 - 700 * t) / RATE;
      const env = Math.min(1, t / 0.01) * Math.exp(-t * 14);
      return (saw0(ph) * 0.5 + Math.sin(2 * Math.PI * ph * 2) * 0.3 + noise() * 0.2) * env;
    });
  }
  return normalize(out, 0.8);
}

function platsch() {
  // a splash: a burst of noise and water drops
  const out = buffer(0.65);
  let lp = 0;
  fill(out, (t) => {
    const w = noise();
    lp += (w - lp) * 0.3;
    return lp * Math.exp(-t * 7) * Math.min(1, t / 0.01);
  });
  for (let k = 0; k < 5; k++) {
    const f0 = 700 + k * 190;
    add(out, 0.12 + k * 0.08, 0.06, (t) => Math.sin(2 * Math.PI * (f0 + 3000 * t) * t) * Math.sin((Math.PI * t) / 0.06) * 0.35);
  }
  return normalize(out, 0.8);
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
  menu_move: () => blip([1319], 0.045, tri, 1),
  menu_select: () => blip([880, 1319], 0.07, pulse(0.5), 1),
  menu_back: () => blip([988, 659], 0.07, pulse(0.5), 1),
  deny: () => blip([156, 147], 0.09, pulse(0.5), 1),
  text: () => blip([1760], 0.025, tri, 1),
  truhe,
  taler,
  tuer,
  hammer,
  hieb,
  schuss,
  biss,
  zauber,
  heilung,
  gift,
  wurzel,
  feuer,
  tod,
  ko,
  sieg,
  stufe,
  flucht,
  angriff,
  quest,
  bellen,
  platsch,
};

function encode(wavBuf, out, ffmpeg) {
  if (out.endsWith('.wav')) return fs.writeFileSync(out, wavBuf);
  const res = spawnSync(ffmpeg, ['-y', '-loglevel', 'error', '-f', 'wav', '-i', 'pipe:0', '-c:a', 'libvorbis', '-q:a', '4', out], { input: wavBuf });
  if (res.status !== 0) throw new Error('ffmpeg ist fehlgeschlagen' + (res.error ? ': ' + res.error.message : ': ' + res.stderr));
}

const args = process.argv.slice(2);
const dir = args.find((a, i) => !a.startsWith('--') && args[i - 1] !== '--ffmpeg');
if (!dir) {
  console.error('Aufruf: node tools/gen-assets/quest-sound.js <Vorlagen-Ordner> [--wav] [--ffmpeg <Pfad>]');
  process.exit(1);
}
const fi = args.indexOf('--ffmpeg');
const ffmpeg = fi >= 0 ? args[fi + 1] : process.env.FFMPEG || 'ffmpeg';
const ext = args.includes('--wav') ? '.wav' : '.ogg';
const assets = path.join(dir, 'assets');
fs.mkdirSync(assets, { recursive: true });
for (const [name, fn] of [['titel', titel], ['dorf', dorf], ['wald', wald], ['moor', moor], ['kampf', kampf], ['boss', boss], ['fest', fest]]) {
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
