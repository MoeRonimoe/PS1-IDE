// Music and sounds of the beat'em up template FAUSTREGEL (Moewenhafen, summer 1986):
//   assets/titel.ogg      title and ending: a big synth anthem in A minor
//   assets/kai.ogg        stage 1, the quay: a driving bass in E minor, snare on 2 and 4
//   assets/markt.ogg      stage 2, the market hall: funky bass and clav stabs in G minor
//   assets/rummel.ogg     stage 3, the fair: a calliope over oom-pah in A minor
//   assets/boss.ogg       the bosses: fast, hard, C minor
//   assets/*.wav          schlag, tritt (whoosh of a punch and a kick), treffer, treffer_schwer,
//                         block, sturz (a body hits the ground), sprung, landung, griff, wurf,
//                         holz (a crate breaks), fass (an oil drum), glas (a bottle breaks), essen,
//                         muenze, leben (an extra life), los (the horn: go on), aua (hurt), ko,
//                         boss_ruf, stampfen (shockwave), kraechzen (a crow), spezial, menu_move,
//                         menu_select
//   node tools/gen-assets/brawl-sound.js <template-dir> [--wav] [--ffmpeg <path>]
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

// a fat lead (two detuned pulses), brass stabs, a clavinet, a calliope pipe
const lead = (ph) => pulse(0.25)(ph) * 0.5 + pulse(0.25)(ph * 1.006) * 0.5;
const brass = (ph) => pulse(0.3)(ph) * 0.45 + saw0(ph) * 0.25 + Math.sin(2 * Math.PI * ph) * 0.3;
const clav = (ph) => pulse(0.12)(ph) * 0.7 + saw0(ph * 2) * 0.3;
const pipe = (ph) => Math.sin(2 * Math.PI * ph) * 0.7 + Math.sin(4 * Math.PI * ph) * 0.2 + tri(ph * 3) * 0.1;

// a bar: [root, [chord], melody [[note or null, length in 16ths], ...]]
const TITEL = [
  [45, [57, 60, 64], [[69, 4], [72, 4], [76, 6], [74, 2]]],
  [41, [53, 57, 60], [[72, 4], [69, 4], [65, 8]]],
  [43, [55, 59, 62], [[67, 4], [71, 4], [74, 6], [72, 2]]],
  [40, [52, 56, 59], [[71, 12], [_, 4]]],
  [45, [57, 60, 64], [[76, 2], [_, 2], [76, 2], [77, 2], [79, 4], [77, 2], [76, 2]]],
  [41, [53, 57, 60], [[74, 4], [72, 4], [69, 8]]],
  [38, [50, 53, 57], [[69, 4], [72, 4], [74, 4], [77, 4]]],
  [40, [52, 56, 59], [[76, 12], [_, 4]]],
];

const HAFEN = [
  [40, [52, 55, 59], [[64, 2], [_, 2], [67, 2], [_, 2], [69, 4], [67, 2], [64, 2]]],
  [40, [52, 55, 59], [[62, 4], [64, 8], [_, 4]]],
  [36, [52, 55, 60], [[64, 2], [_, 2], [67, 2], [_, 2], [72, 4], [71, 2], [67, 2]]],
  [38, [50, 54, 57], [[69, 8], [_, 4], [66, 4]]],
  [40, [52, 55, 59], [[71, 2], [_, 2], [71, 2], [72, 2], [74, 4], [72, 2], [71, 2]]],
  [36, [52, 55, 60], [[69, 4], [67, 4], [64, 8]]],
  [33, [52, 57, 60], [[64, 4], [67, 4], [69, 4], [72, 4]]],
  [35, [51, 54, 59], [[71, 12], [_, 4]]],
];

const HALLE = [
  [43, [55, 58, 62], [[_, 4], [70, 2], [_, 2], [67, 2], [70, 2], [72, 4]]],
  [43, [55, 58, 62], [[_, 8], [74, 2], [72, 2], [70, 4]]],
  [36, [55, 60, 63], [[_, 4], [72, 2], [_, 2], [70, 2], [72, 2], [75, 4]]],
  [38, [54, 57, 62], [[74, 8], [_, 8]]],
  [39, [55, 58, 63], [[_, 4], [70, 2], [72, 2], [74, 4], [75, 4]]],
  [38, [54, 57, 62], [[74, 4], [72, 4], [69, 8]]],
  [43, [55, 58, 62], [[67, 2], [70, 2], [72, 2], [74, 2], [77, 4], [74, 4]]],
  [38, [54, 57, 62], [[74, 12], [_, 4]]],
];

const JAHRMARKT = [
  [45, [57, 60, 64], [[76, 2], [75, 2], [76, 2], [72, 2], [69, 4], [72, 4]]],
  [40, [56, 59, 64], [[71, 2], [70, 2], [71, 2], [68, 2], [64, 8]]],
  [45, [57, 60, 64], [[69, 2], [71, 2], [72, 2], [74, 2], [76, 4], [81, 4]]],
  [40, [56, 59, 64], [[80, 8], [_, 4], [76, 4]]],
  [38, [57, 62, 65], [[77, 2], [76, 2], [77, 2], [74, 2], [69, 4], [74, 4]]],
  [45, [57, 60, 64], [[76, 2], [75, 2], [76, 2], [72, 2], [69, 8]]],
  [40, [56, 59, 64], [[71, 2], [72, 2], [74, 2], [76, 2], [77, 2], [76, 2], [74, 2], [71, 2]]],
  [45, [57, 60, 64], [[69, 12], [_, 4]]],
];

const BOSS = [
  [36, [48, 51, 55], [[72, 2], [_, 2], [72, 2], [_, 2], [75, 2], [74, 2], [72, 4]]],
  [32, [48, 51, 56], [[68, 4], [67, 4], [_, 8]]],
  [34, [50, 53, 58], [[70, 2], [_, 2], [70, 2], [_, 2], [74, 2], [72, 2], [70, 4]]],
  [31, [50, 55, 59], [[71, 8], [_, 8]]],
  [36, [48, 51, 55], [[79, 2], [_, 2], [79, 2], [78, 2], [79, 2], [75, 2], [72, 4]]],
  [41, [53, 56, 60], [[77, 4], [75, 4], [72, 8]]],
  [32, [48, 51, 56], [[68, 2], [70, 2], [72, 2], [75, 2], [77, 4], [79, 4]]],
  [31, [50, 55, 59], [[79, 12], [_, 4]]],
];

function song(bars, bpm, seed, fn, level = 0.82) {
  const sy = createSynth({ bpm, steps: bars.length * 16 * 2, seed });
  for (let pass = 0; pass < 2; pass++) bars.forEach((bar, b0) => fn(sy, (pass * bars.length + b0) * 16, bar, pass, b0));
  return sy.render(level);
}

function titel() {
  return song(TITEL, 128, 71, ({ note, drum }, base, bar, pass, b0) => {
    const [root, chord] = bar;
    // pumping eighths in the bass, long pads, a fat lead, gated snare on 2 and 4
    for (let k = 0; k < 16; k += 2) note(base + k, 2, midi(root - 12 + (k % 4 === 2 ? 12 : 0)), saw0, 0.08, { release: 0.04 });
    for (const n of chord) note(base, 16, midi(n), brass, 0.016, { attack: 0.08, release: 0.3 });
    melody(base, bar, (pos, len, n) => note(pos, len, midi(n), lead, pass ? 0.05 : 0.04, { vibrato: 0.006, attack: 0.01, release: 0.12 }));
    for (const k of [0, 8, 10]) drum(base + k, 'kick');
    for (const k of [4, 12]) drum(base + k, pass ? 'clap' : 'snare');
    for (let k = 0; k < 16; k += 2) drum(base + k + 1, 'hat');
    if (b0 === 0) drum(base, 'crash');
  });
}

function hafen() {
  return song(HAFEN, 136, 72, ({ note, drum }, base, bar, pass, b0) => {
    const [root, chord] = bar;
    // octave bass in eighths, offbeat stabs, the lead comes in on the second pass doubled
    for (let k = 0; k < 16; k += 2) note(base + k, 1, midi(root - 12 + (k % 4 ? 12 : 0)), pulse(0.4), 0.07, { release: 0.03 });
    for (const k of [2, 6, 10, 14]) for (const n of chord) note(base + k, 1, midi(n), clav, 0.012, { release: 0.03 });
    melody(base, bar, (pos, len, n) => {
      note(pos, len, midi(n), lead, 0.045, { vibrato: 0.005, attack: 0.01, release: 0.08 });
      if (pass) note(pos, len, midi(n - 12), brass, 0.02, { release: 0.08 });
    });
    for (const k of [0, 6, 8]) drum(base + k, 'kick');
    for (const k of [4, 12]) drum(base + k, 'snare');
    for (let k = 0; k < 16; k += 2) drum(base + k, 'hat');
    if (b0 === 0 && pass === 0) drum(base, 'crash');
  });
}

function halle() {
  return song(HALLE, 116, 73, ({ note, drum }, base, bar, pass, b0) => {
    const [root, chord] = bar;
    // a slap bass that answers itself, clav on the offbeats, a dry lead
    for (const [k, d, l] of [[0, 0, 2], [3, 12, 1], [6, 0, 1], [8, 10, 2], [11, 12, 1], [14, 7, 2]]) note(base + k, l, midi(root - 12 + d), pulse(0.3), 0.085, { attack: 0.003, release: 0.03 });
    for (const k of [2, 5, 10, 13]) for (const n of chord) note(base + k, 1, midi(n), clav, 0.013, { release: 0.02 });
    melody(base, bar, (pos, len, n) => note(pos, len, midi(n), lead, 0.04, { vibrato: 0.004, attack: 0.005, release: 0.05 }));
    for (const k of [0, 7, 10]) drum(base + k, 'kick');
    for (const k of [4, 12]) drum(base + k, 'snare');
    for (let k = 0; k < 16; k++) if (k % 4 !== 0) drum(base + k, 'hat');
    if (pass && b0 % 2 === 1) drum(base + 15, 'rim');
  });
}

function jahrmarkt() {
  return song(JAHRMARKT, 144, 74, ({ note, drum }, base, bar, pass) => {
    const [root, chord] = bar;
    // oom-pah: bass on 1 and 3, the chord between, a calliope with bells on top
    for (const [k, d] of [[0, 0], [8, 7]]) note(base + k, 3, midi(root - 12 + d), tri, 0.16, { release: 0.06 });
    for (const k of [4, 12]) for (const n of chord) note(base + k, 3, midi(n), pipe, 0.02, { release: 0.05 });
    melody(base, bar, (pos, len, n) => {
      note(pos, len, midi(n), pipe, 0.055, { vibrato: 0.012, attack: 0.01, release: 0.06 });
      if (pass) note(pos, Math.min(len, 2), midi(n + 12), bell, 0.018, { release: 0.2 });
    });
    for (const k of [0, 8]) drum(base + k, 'kick');
    for (const k of [4, 12]) drum(base + k, 'rim');
    if (pass) for (const k of [4, 12]) drum(base + k, 'snare');
  });
}

function boss() {
  return song(BOSS, 152, 75, ({ note, drum }, base, bar, pass, b0) => {
    const [root, chord] = bar;
    for (let k = 0; k < 16; k++) note(base + k, 1, midi(root - 12 + (k % 8 === 7 ? 12 : 0)), saw0, 0.065, { release: 0.02 });
    for (const k of [0, 3, 6, 10]) for (const n of chord) note(base + k, 2, midi(n), brass, 0.02, { release: 0.04 });
    melody(base, bar, (pos, len, n) => note(pos, len, midi(n), lead, 0.05, { vibrato: 0.004, attack: 0.005, release: 0.06 }));
    for (const k of [0, 3, 8, 11]) drum(base + k, 'kick');
    for (const k of [4, 12]) drum(base + k, 'snare');
    for (let k = 0; k < 16; k += 2) drum(base + k + 1, 'hat');
    if (b0 % 4 === 0) drum(base, 'crash');
    if (pass && b0 === 7) for (const k of [12, 13, 14, 15]) drum(base + k, 'snare');
  });
}

// ---- sounds ------------------------------------------------------------------------------------

let seed = 8686;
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

function crackle(seconds, density, decay, tone, level = 0.8) {
  // many short clicks (splintering wood, glass)
  const out = buffer(seconds);
  for (let i = 0; i < out.length; i++) {
    const t = i / RATE;
    if (((noise() + 1) / 2) < density * Math.exp(-t * decay)) {
      const f = tone * (0.7 + (noise() + 1) * 0.3);
      for (let j = 0; j < 180 && i + j < out.length; j++) out[i + j] += Math.sin(2 * Math.PI * f * j / RATE) * Math.exp(-j / 40) * (noise() * 0.5 + 0.5);
    }
  }
  return normalize(out, level);
}

function notes(seq, wave, gain) {
  // [[Hz, start s, length s], ...]
  const end = Math.max(...seq.map(([, at, len]) => at + len));
  const out = buffer(end + 0.05);
  for (const [f, at, len] of seq) {
    let ph = 0;
    for (let i = 0; i < len * RATE; i++) {
      const t = i / RATE, j = Math.round(at * RATE) + i;
      if (j >= out.length) break;
      ph += f / RATE;
      out[j] += wave(ph) * Math.min(1, t / 0.004) * Math.exp(-t * (3 / len)) * gain;
    }
  }
  return normalize(out, 0.6);
}

function mixIn(out, wavBuf, at, g = 1) {
  const s = new Int16Array(wavBuf.buffer, wavBuf.byteOffset + 44, (wavBuf.length - 44) / 2);
  const o = Math.round(at * RATE);
  for (let i = 0; i < s.length && o + i < out.length; i++) out[o + i] += (s[i] / 32768) * g;
}

const env = (attack, decay) => (t) => Math.min(1, t / attack) * Math.exp(-Math.max(0, t - attack) * decay);
const swell = (len) => (t) => Math.sin(Math.PI * Math.min(1, t / len));

function treffer(heavy) {
  // the punch lands: a low thump and a slap; heavy ones crunch and ring a little longer
  const out = buffer(heavy ? 0.34 : 0.2);
  mixIn(out, thud(heavy ? 0.3 : 0.16, heavy ? 150 : 200, heavy ? 50 : 80, heavy ? 14 : 24, heavy ? 0.9 : 0.5, 1), 0, 0.9);
  mixIn(out, whoosh(0.06, () => 0.9, env(0.001, 60), 1), 0, heavy ? 0.5 : 0.7);
  return normalize(out, heavy ? 0.9 : 0.8);
}

function sturz() {
  // a body hits the ground and slides a bit
  const out = buffer(0.42);
  mixIn(out, thud(0.3, 120, 45, 12, 0.8, 1), 0, 0.9);
  mixIn(out, whoosh(0.3, () => 0.25, env(0.02, 8), 1), 0.06, 0.35);
  return normalize(out, 0.8);
}

function holz() {
  const out = buffer(0.5);
  mixIn(out, thud(0.2, 240, 90, 20, 0.6, 1), 0, 0.7);
  mixIn(out, crackle(0.45, 0.025, 7, 900, 1), 0.01, 0.6);
  return normalize(out, 0.8);
}

function glas() {
  const out = buffer(0.5);
  mixIn(out, metal(0.08, [[2600, 0.4, 60], [3900, 0.3, 70]], 1, 0.8), 0, 0.6);
  mixIn(out, crackle(0.45, 0.04, 9, 4200, 1), 0.01, 0.7);
  return normalize(out, 0.7);
}

function essen() {
  // two bites, then a happy little arpeggio
  const out = buffer(0.62);
  for (const at of [0, 0.11]) mixIn(out, whoosh(0.07, () => 0.5, env(0.002, 40), 1), at, 0.5);
  mixIn(out, notes([[784, 0.24, 0.12], [988, 0.3, 0.12], [1175, 0.36, 0.2]], tri, 0.5), 0, 0.6);
  return normalize(out, 0.6);
}

function los() {
  // the horn of an old harbour truck: honk honk
  const out = buffer(0.7);
  for (const at of [0, 0.3]) {
    let ph = 0, ph2 = 0;
    for (let i = 0; i < 0.24 * RATE; i++) {
      const t = i / RATE, j = Math.round(at * RATE) + i;
      ph += 370 / RATE; ph2 += 466 / RATE;
      out[j] += (pulse(0.35)(ph) + pulse(0.35)(ph2)) * 0.4 * Math.min(1, t / 0.01) * Math.min(1, (0.24 - t) / 0.03);
    }
  }
  return normalize(out, 0.65);
}

function stampfen() {
  // a huge boot hits the planks: a boom, the rumble runs out
  const out = buffer(0.8);
  mixIn(out, thud(0.7, 90, 32, 5, 1.0, 1), 0, 1);
  mixIn(out, whoosh(0.6, () => 0.06, env(0.01, 5), 1), 0, 0.5);
  return normalize(out, 0.9);
}

function kraechzen() {
  // a crow: two rough caws
  const out = buffer(0.55);
  for (const at of [0, 0.24]) mixIn(out, voice(0.2, (t) => 520 - t * 500, swell(0.2), { f1: 1100, f2: 2300, rasp: 1.2, duty: 0.3 }, 1), at, 0.8);
  return normalize(out, 0.6);
}

const SOUNDS = {
  schlag: () => whoosh(0.16, (t) => 0.2 + 0.5 * Math.sin(Math.PI * Math.min(1, t / 0.16)), swell(0.16), 0.55),
  tritt: () => whoosh(0.22, (t) => 0.12 + 0.35 * Math.sin(Math.PI * Math.min(1, t / 0.22)), swell(0.22), 0.6),
  treffer: () => treffer(false),
  treffer_schwer: () => treffer(true),
  block: () => {
    const out = buffer(0.18);
    mixIn(out, thud(0.14, 260, 140, 30, 0.3, 1), 0, 0.6);
    mixIn(out, metal(0.06, [[1400, 0.3, 80]], 1, 0.5), 0, 0.3);
    return normalize(out, 0.6);
  },
  sturz,
  sprung: () => whoosh(0.16, (t) => 0.08 + t * 2.5, env(0.01, 14), 0.4),
  landung: () => thud(0.12, 160, 80, 30, 0.5, 0.55),
  griff: () => whoosh(0.14, () => 0.3, (t) => Math.min(1, t / 0.01) * Math.exp(-t * 20) * (1 + 0.5 * Math.sin(t * 300)), 0.5),
  wurf: () => {
    const out = buffer(0.5);
    mixIn(out, voice(0.22, (t) => 200 + 60 * Math.exp(-t * 8), env(0.01, 7), { f1: 650, f2: 1250, rasp: 0.4, duty: 0.25 }, 1), 0, 0.6);
    mixIn(out, whoosh(0.32, (t) => 0.1 + 0.4 * Math.sin(Math.PI * Math.min(1, t / 0.32)), swell(0.32), 1), 0.1, 0.6);
    return normalize(out, 0.7);
  },
  holz,
  fass: () => metal(0.55, [[180, 0.6, 6], [410, 0.35, 8], [720, 0.2, 12], [1130, 0.1, 18]], 0.75, 0.4),
  glas,
  essen,
  muenze: () => notes([[1319, 0, 0.1], [1760, 0.08, 0.28]], (ph) => bell(ph) * 0.8 + pulse(0.5)(ph) * 0.2, 0.5),
  leben: () => notes([[523, 0, 0.12], [659, 0.1, 0.12], [784, 0.2, 0.12], [1047, 0.3, 0.2], [784, 0.46, 0.1], [1047, 0.54, 0.34]], pulse(0.25), 0.4),
  los,
  aua: () => voice(0.3, (t) => 240 - t * 200, env(0.01, 7), { f1: 700, f2: 1400, rasp: 0.5, duty: 0.2 }, 0.75),
  ko: () => voice(0.6, (t) => 170 - t * 110, env(0.02, 3.2), { f1: 480, f2: 900, rasp: 0.7, duty: 0.14 }, 0.75),
  boss_ruf: () => voice(0.5, (t) => 110 + 30 * Math.exp(-t * 6), env(0.02, 3), { f1: 520, f2: 1000, rasp: 0.6, duty: 0.2 }, 0.85),
  stampfen,
  kraechzen,
  spezial: () => {
    const out = buffer(0.45);
    mixIn(out, whoosh(0.4, (t) => 0.1 + t * 1.5, swell(0.4), 1), 0, 0.7);
    let ph = 0;
    for (let i = 0; i < 0.4 * RATE; i++) {
      const t = i / RATE;
      ph += (300 + t * 1400) / RATE;
      out[i] += pulse(0.5)(ph) * 0.12 * Math.sin(Math.PI * t / 0.4);
    }
    return normalize(out, 0.7);
  },
  menu_move: () => notes([[880, 0, 0.05]], tri, 1),
  menu_select: () => notes([[587, 0, 0.08], [880, 0.08, 0.1]], bell, 1),
};

function encode(wavBuf, out, ffmpeg) {
  if (out.endsWith('.wav')) return fs.writeFileSync(out, wavBuf);
  const res = spawnSync(ffmpeg, ['-y', '-loglevel', 'error', '-f', 'wav', '-i', 'pipe:0', '-c:a', 'libvorbis', '-q:a', '4', out], { input: wavBuf });
  if (res.status !== 0) throw new Error('ffmpeg ist fehlgeschlagen' + (res.error ? ': ' + res.error.message : ': ' + res.stderr));
}

const args = process.argv.slice(2);
const dir = args.find((a, i) => !a.startsWith('--') && args[i - 1] !== '--ffmpeg');
if (!dir) {
  console.error('Aufruf: node tools/gen-assets/brawl-sound.js <Vorlagen-Ordner> [--wav] [--ffmpeg <Pfad>]');
  process.exit(1);
}
const fi = args.indexOf('--ffmpeg');
const ffmpeg = fi >= 0 ? args[fi + 1] : process.env.FFMPEG || 'ffmpeg';
const ext = args.includes('--wav') ? '.wav' : '.ogg';
const assets = path.join(dir, 'assets');
fs.mkdirSync(assets, { recursive: true });
for (const [name, fn] of [['titel', titel], ['kai', hafen], ['markt', halle], ['rummel', jahrmarkt], ['boss', boss]]) {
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
