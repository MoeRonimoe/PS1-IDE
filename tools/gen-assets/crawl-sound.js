// Music and sounds of the dungeon crawler template SCHICHTWECHSEL (a silver mine in 1897):
//   assets/titel.ogg   the title and the end: a slow chorale for a miners' brass band in B flat
//   assets/sohle.ogg   the levels: a low drone, dripping water, a sparse tune in D dorian
//   assets/boss.ogg    the two bosses: taiko drums, a bass ostinato in C minor, brass stabs
//   assets/*.wav       schritt, hacke, treffer, schleuder, klick, barte, lunte, explosion, einsturz,
//                      knarren (door), klack (lever), rasseln (grate), stampfen (pump),
//                      verpuffung (firedamp), fiepen (rat), klackern (isopod), kichern (kobold),
//                      zischen (wisp), seufzen (the old ones), kreischen (queen), grollen (monk),
//                      autsch, ohnmacht, verbinden, aufheben, glueckauf, signal (shaft bell),
//                      menu_move, menu_select, oel, rollen (cart), seite (page)
//   node tools/gen-assets/crawl-sound.js <template-dir> [--wav] [--ffmpeg <path>]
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

// brass-like tone: a bright pulse softened by a lower octave, the horn a little rounder
const brass = (ph) => pulse(0.3)(ph) * 0.45 + saw0(ph) * 0.25 + Math.sin(2 * Math.PI * ph) * 0.3;
const horn = (ph) => tri(ph) * 0.6 + pulse(0.4)(ph) * 0.2 + Math.sin(4 * Math.PI * ph) * 0.2;

// a bar: [root, [chord], melody [[note or null, length in 16ths], ...]]
const TITEL = [
  [34, [58, 62, 65], [[70, 8], [72, 4], [74, 4]]],
  [39, [58, 63, 67], [[75, 8], [74, 4], [72, 4]]],
  [34, [58, 62, 65], [[74, 6], [72, 2], [70, 8]]],
  [41, [57, 60, 65], [[72, 12], [_, 4]]],
  [43, [58, 62, 67], [[74, 8], [75, 4], [77, 4]]],
  [39, [58, 63, 67], [[79, 8], [77, 4], [75, 4]]],
  [41, [57, 60, 65], [[74, 4], [72, 4], [69, 4], [72, 4]]],
  [34, [58, 62, 65], [[70, 12], [_, 4]]],
];

const SOHLE = [
  [38, [57, 62, 65], [[_, 4], [69, 6], [67, 2], [65, 4]]],
  [38, [57, 62, 65], [[67, 8], [_, 8]]],
  [36, [55, 60, 64], [[_, 4], [64, 6], [65, 2], [67, 4]]],
  [43, [59, 62, 67], [[69, 4], [71, 4], [69, 8]]],
  [38, [57, 62, 65], [[_, 4], [74, 6], [72, 2], [69, 4]]],
  [41, [57, 60, 65], [[72, 8], [_, 8]]],
  [43, [59, 62, 67], [[71, 4], [69, 4], [67, 4], [64, 4]]],
  [38, [57, 62, 65], [[62, 12], [_, 4]]],
];

const BOSS = [
  [36, [60, 63, 67], [[72, 4], [_, 2], [72, 2], [75, 4], [74, 4]]],
  [36, [60, 63, 67], [[72, 6], [70, 2], [67, 8]]],
  [32, [56, 60, 63], [[68, 4], [_, 2], [68, 2], [72, 4], [70, 4]]],
  [35, [59, 62, 66], [[71, 12], [_, 4]]],
  [36, [60, 63, 67], [[79, 4], [_, 2], [78, 2], [75, 4], [72, 4]]],
  [41, [60, 65, 68], [[77, 6], [75, 2], [72, 8]]],
  [37, [61, 65, 68], [[73, 4], [72, 4], [70, 4], [68, 4]]],
  [36, [60, 63, 67], [[67, 12], [_, 4]]],
];

function titel() {
  const bars = TITEL;
  const { note, drum, render } = createSynth({ bpm: 64, steps: bars.length * 16 * 2, seed: 81 });
  for (let pass = 0; pass < 2; pass++)
    bars.forEach((bar, b0) => {
      const base = (pass * bars.length + b0) * 16;
      const [root, chord] = bar;
      // tuba on the beats, horns holding the chord, the tune on the cornet
      for (const k of [0, 8]) note(base + k, 7, midi(root - 12 + (k ? 7 : 0)), horn, 0.16, { attack: 0.03, release: 0.2 });
      for (const n of chord) note(base, 16, midi(n), horn, 0.028, { attack: 0.25, release: 0.5 });
      melody(base, bar, (pos, len, n) => {
        note(pos, len, midi(n), brass, 0.06, { vibrato: 0.005, attack: 0.04, release: 0.25 });
        if (pass === 1) note(pos, len, midi(n - 12), horn, 0.03, { attack: 0.05, release: 0.25 });
      });
      if (b0 % 4 === 0) drum(base, 'taiko');
      if (pass === 1 && b0 === bars.length - 1) note(base, 16, midi(82), bell, 0.04, { release: 1.2 });
    });
  return render(0.8);
}

function sohle() {
  const bars = SOHLE;
  const { note, drum, render, noise } = createSynth({ bpm: 70, steps: bars.length * 16 * 2, seed: 82 });
  for (let pass = 0; pass < 2; pass++)
    bars.forEach((bar, b0) => {
      const base = (pass * bars.length + b0) * 16;
      const [root, chord] = bar;
      note(base, 16, midi(38 - 12), saw0, 0.03, { attack: 0.4, release: 0.5 });     // the drone on D
      note(base, 16, midi(root), tri, 0.09, { attack: 0.3, release: 0.4 });
      for (const n of chord) note(base, 16, midi(n), horn, 0.012, { attack: 0.8, release: 0.8 });
      melody(base, bar, (pos, len, n) => note(pos, len, midi(n), tri, 0.06, { vibrato: 0.006, attack: 0.06, release: 0.3 }));
      // water dripping somewhere: high bell drops at uneven places
      for (const k of [3, 11]) if ((noise() + 1) * 2 > 1.4) note(base + k + (b0 & 1), 2, midi(86 + ((b0 * 5 + k) % 7)), bell, 0.03, { release: 0.25 });
      // far off: a pick on the rock
      if (b0 % 4 === 2) for (const k of [8, 11, 14]) drum(base + k, 'rim');
      if (b0 % 2 === 0) drum(base, 'taiko');
    });
  return render(0.8);
}

function boss() {
  const bars = BOSS;
  const { note, drum, render } = createSynth({ bpm: 128, steps: bars.length * 16 * 3, seed: 83 });
  for (let pass = 0; pass < 3; pass++)
    bars.forEach((bar, b0) => {
      const base = (pass * bars.length + b0) * 16;
      const [root, chord] = bar;
      for (let k = 0; k < 16; k++) note(base + k, 1, midi(root - 12 + (k % 8 === 3 ? 6 : k % 8 === 6 ? 12 : 0)), saw0, 0.07, { release: 0.02 });
      for (const k of [0, 6, 10]) for (const n of chord) note(base + k, 2, midi(n), brass, 0.016, { release: 0.05 });
      melody(base, bar, (pos, len, n) => {
        note(pos, len, midi(n), brass, 0.05, { vibrato: 0.004, attack: 0.008, release: 0.06 });
        if (pass > 0) note(pos, len, midi(n - 12), horn, 0.03, { attack: 0.01, release: 0.05 });
      });
      for (const k of [0, 7, 8, 14]) drum(base + k, 'taiko');
      for (const k of [3, 11]) drum(base + k, 'taikoHi');
      for (const k of [4, 12]) drum(base + k, 'snare');
      if (pass === 2) for (let k = 0; k < 16; k += 2) drum(base + k + 1, 'hat');
      if (b0 === 0) drum(base, 'crash');
    });
  return render(0.84);
}

// ---- sounds ------------------------------------------------------------------------------------

let seed = 7373;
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

/** mixes a finished WAV into out at the time at (seconds), with gain g */
function mixIn(out, wavBuf, at, g = 1) {
  const s = new Int16Array(wavBuf.buffer, wavBuf.byteOffset + 44, (wavBuf.length - 44) / 2);
  const o = Math.round(at * RATE);
  for (let i = 0; i < s.length && o + i < out.length; i++) out[o + i] += (s[i] / 32768) * g;
}

const env = (attack, decay) => (t) => Math.min(1, t / attack) * Math.exp(-Math.max(0, t - attack) * decay);
const swell = (len) => (t) => Math.sin(Math.PI * Math.min(1, t / len));

function schritt() {
  // a boot on gravel: two short crunches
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

function hacke() {
  // the pick bites into the rock: a hard click, ringing iron and falling grit
  const out = buffer(0.5);
  mixIn(out, metal(0.4, [[1650, 0.5, 26], [2470, 0.35, 30], [3900, 0.2, 40]], 1, 0.8), 0, 0.7);
  let lp = 0;
  for (let i = Math.round(0.03 * RATE); i < out.length; i++) {
    const t = i / RATE - 0.03;
    lp += (noise() - lp) * 0.4;
    const grit = noise() > 0.96 ? noise() : 0;
    out[i] += (lp * 0.5 * Math.exp(-t * 20) + grit * 0.5 * Math.exp(-t * 6));
  }
  return normalize(out, 0.85);
}

function schleuder() {
  // the rubber snaps, the stone hums away
  const out = buffer(0.3);
  let ph = 0;
  for (let i = 0; i < out.length; i++) {
    const t = i / RATE;
    ph += (180 + 120 * Math.exp(-t * 40)) / RATE;
    out[i] = Math.sin(2 * Math.PI * ph) * Math.exp(-t * 28) * 0.8 + noise() * Math.exp(-t * 60) * 0.5;
  }
  mixIn(out, whoosh(0.22, (t) => 0.1 + 0.3 * t, swell(0.22), 1), 0.04, 0.4);
  return normalize(out, 0.7);
}

function lunte() {
  // the fuse burns: a hissing, crackling noise
  const out = buffer(0.9);
  let lp = 0;
  for (let i = 0; i < out.length; i++) {
    const t = i / RATE;
    lp += (noise() - lp) * 0.7;
    const crack = noise() > 0.985 ? noise() * 1.5 : 0;
    out[i] = ((noise() - lp) * 0.5 + crack) * Math.min(1, t / 0.02) * Math.min(1, (0.9 - t) / 0.1);
  }
  return normalize(out, 0.55);
}

function explosion() {
  // a big low boom, the air shaking, then stones falling
  const out = buffer(1.6);
  let ph = 0, lp = 0, lp2 = 0;
  for (let i = 0; i < out.length; i++) {
    const t = i / RATE;
    ph += (32 + 80 * Math.exp(-t * 14)) / RATE;
    lp += (noise() - lp) * 0.06;
    lp2 += (noise() - lp2) * 0.3;
    const rubble = (noise() > 0.97 ? 1 : 0) * Math.exp(-t * 2.5) * (t > 0.2 ? 1 : 0);
    out[i] = Math.sin(2 * Math.PI * ph) * Math.exp(-t * 3.5) + lp * 2.2 * Math.exp(-t * 4) + lp2 * rubble * 1.2;
  }
  return normalize(out, 0.95);
}

function einsturz() {
  // rock breaking away and rolling down
  const out = buffer(1.1);
  let ph = 0, lp = 0;
  for (let i = 0; i < out.length; i++) {
    const t = i / RATE;
    ph += (50 + 40 * Math.exp(-t * 10)) / RATE;
    lp += (noise() - lp) * 0.2;
    const chunks = Math.max(0, Math.sin(t * 120 + Math.sin(t * 23) * 5)) ** 2;
    out[i] = Math.sin(2 * Math.PI * ph) * Math.exp(-t * 5) * 0.8 + lp * chunks * Math.exp(-t * 2.2) * 1.4;
  }
  return normalize(out, 0.9);
}

function knarren() {
  // a door on dry hinges: a creak that wavers, then the bump of the leaf
  const out = buffer(0.9);
  mixIn(out, voice(0.7, (t) => 140 + Math.sin(t * 13) * 40 + t * 60, swell(0.7), { f1: 900, f2: 2100, rasp: 0.2, duty: 0.08 }, 1), 0, 0.6);
  mixIn(out, thud(0.2, 160, 70, 20, 0.4, 1), 0.66, 0.6);
  return normalize(out, 0.7);
}

function rasseln() {
  // chains and an iron grate grinding upwards
  const out = buffer(1.3);
  let ph = 0, lp = 0;
  for (let i = 0; i < out.length; i++) {
    const t = i / RATE;
    ph += (64 + t * 26) / RATE;
    lp += (noise() - lp) * 0.22;
    const rattle = Math.max(0, Math.sin(2 * Math.PI * t * 19)) ** 4;
    out[i] = (pulse(0.2)(ph) * 0.3 + lp * rattle * 1.2) * Math.min(1, t / 0.05) * Math.min(1, (1.3 - t) / 0.2);
  }
  return normalize(out, 0.7);
}

function stampfen() {
  // the pump starts: four heavy strokes with a gurgle
  const out = buffer(1.6);
  for (let k = 0; k < 4; k++) {
    mixIn(out, thud(0.3, 120, 50, 12, 0.5, 1), 0.06 + k * 0.38, 0.8);
    let ph = 0;
    const s = Math.round((0.2 + k * 0.38) * RATE);
    for (let i = 0; i < 0.14 * RATE && s + i < out.length; i++) {
      const t = i / RATE;
      ph += (220 + 300 * t * 6 + Math.sin(t * 300) * 40) / RATE;
      out[s + i] += Math.sin(2 * Math.PI * ph) * Math.sin(Math.PI * t / 0.14) * 0.3;
    }
  }
  return normalize(out, 0.8);
}

function verpuffung() {
  // firedamp catching fire: a rushing flame front and a deep thump
  const out = buffer(1.6);
  mixIn(out, whoosh(1.4, (t) => 0.03 + 0.35 * Math.min(1, t * 2) * Math.exp(-t * 1.2), (t) => Math.min(1, t / 0.08) * Math.exp(-t * 1.6), 1), 0, 0.9);
  mixIn(out, thud(0.8, 90, 30, 4, 1.2, 1), 0.05, 0.8);
  return normalize(out, 0.95);
}

function kichern() {
  // the kobold giggles: four short high bursts
  const out = buffer(0.6);
  for (let k = 0; k < 4; k++) mixIn(out, voice(0.09, (t) => 520 + k * 30 - t * 900, env(0.005, 30), { f1: 1300, f2: 2600, rasp: 0.3, duty: 0.3 }, 1), k * 0.12, 0.8 - k * 0.12);
  return normalize(out, 0.65);
}

function klackern() {
  // the isopod's legs: a quick dry clatter
  const out = buffer(0.42);
  for (let k = 0; k < 9; k++) {
    const at = k * 0.04 + (k % 2) * 0.008;
    let ph = 0;
    const s = Math.round(at * RATE);
    for (let i = 0; i < 0.025 * RATE && s + i < out.length; i++) {
      const t = i / RATE;
      ph += (2200 - k * 60) / RATE;
      out[s + i] += (Math.sin(2 * Math.PI * ph) * 0.5 + noise() * 0.4) * Math.exp(-t * 180);
    }
  }
  return normalize(out, 0.6);
}

function seufzen() {
  // one of the old ones: a long breathy sigh falling away
  const out = buffer(1.3);
  mixIn(out, whoosh(1.2, (t) => 0.06 + 0.04 * Math.sin(t * 5), swell(1.2), 1), 0, 0.6);
  mixIn(out, voice(1.2, (t) => 150 - t * 50 + Math.sin(t * 7) * 6, swell(1.2), { f1: 500, f2: 900, rasp: 0.9, duty: 0.1 }, 1), 0, 0.5);
  return normalize(out, 0.7);
}

function ohnmacht() {
  // a groan and the body going down
  const out = buffer(0.9);
  mixIn(out, voice(0.5, (t) => 170 - t * 130, env(0.02, 4), { f1: 480, f2: 1000, rasp: 0.5 }, 1), 0, 0.8);
  mixIn(out, thud(0.35, 120, 45, 10, 0.8, 1), 0.5, 0.8);
  return normalize(out, 0.8);
}

function verbinden() {
  // cloth torn and wrapped
  const out = buffer(0.7);
  mixIn(out, whoosh(0.18, (t) => 0.5, env(0.005, 14), 1), 0, 0.8);
  for (let k = 0; k < 3; k++) mixIn(out, whoosh(0.14, (t) => 0.15, swell(0.14), 1), 0.22 + k * 0.14, 0.4);
  return normalize(out, 0.55);
}

function aufheben() {
  const out = buffer(0.36);
  [[698, 0], [1047, 0.06], [1397, 0.12]].forEach(([f, at]) => {
    let ph = 0;
    for (let i = Math.round(at * RATE); i < out.length; i++) {
      const t = i / RATE - at;
      ph += f / RATE;
      out[i] += bell(ph) * Math.exp(-t * 9) * 0.5;
    }
  });
  return normalize(out, 0.6);
}

function glueckauf() {
  // a rescued miner: a short brass call, up a fourth and a fifth
  const out = buffer(1.3);
  [[58, 0, 0.22], [63, 0.22, 0.22], [65, 0.44, 0.22], [70, 0.66, 0.6]].forEach(([n, at, len]) => {
    let ph = 0;
    const f = midi(n);
    for (let i = 0; i < len * RATE; i++) {
      const t = i / RATE, j = Math.round(at * RATE) + i;
      if (j >= out.length) break;
      ph += f * (1 + 0.004 * Math.sin(t * 30)) / RATE;
      out[j] += brass(ph) * Math.min(1, t / 0.02) * Math.min(1, (len - t) / 0.06) * 0.5;
    }
  });
  return normalize(out, 0.7);
}

function oel() {
  // oil glugging into the lamp
  const out = buffer(0.6);
  for (let g = 0; g < 4; g++) {
    let ph = 0;
    const s = Math.round((0.02 + g * 0.13) * RATE);
    for (let i = 0; i < 0.09 * RATE && s + i < out.length; i++) {
      const t = i / RATE;
      ph += (140 + 340 * t * 8) / RATE;
      out[s + i] += Math.sin(2 * Math.PI * ph) * Math.sin(Math.PI * t / 0.09) * 0.8;
    }
  }
  return normalize(out, 0.55);
}

function rollen() {
  // the cart on the rails: a rumble with the clack of the rail joints
  const out = buffer(1.2);
  let lp = 0, ph = 0;
  for (let i = 0; i < out.length; i++) {
    const t = i / RATE;
    lp += (noise() - lp) * 0.08;
    ph += 58 / RATE;
    const clack = (t % 0.28) < 0.02 ? noise() * Math.exp(-(t % 0.28) * 120) : 0;
    out[i] = (lp * 1.4 + Math.sin(2 * Math.PI * ph) * 0.25 + clack * 0.8) * Math.min(1, t / 0.1) * Math.min(1, (1.2 - t) / 0.3);
  }
  return normalize(out, 0.75);
}

function seite() {
  // a page turned
  return whoosh(0.28, (t) => 0.3 + 0.4 * Math.sin(Math.PI * Math.min(1, t / 0.28)), (t) => Math.min(1, t / 0.03) * Math.exp(-t * 9), 0.45);
}

const SOUNDS = {
  schritt,
  hacke,
  treffer: () => thud(0.22, 210, 70, 18, 0.9, 0.9),
  schleuder,
  klick: () => metal(0.18, [[1900, 0.4, 50], [2700, 0.3, 60]], 0.6, 0.9),
  barte: () => whoosh(0.26, (t) => 0.05 + 0.4 * Math.sin(Math.PI * Math.min(1, t / 0.26)), swell(0.26), 0.6),
  lunte,
  explosion,
  einsturz,
  knarren,
  klack: () => metal(0.25, [[980, 0.5, 30], [1530, 0.4, 36], [2600, 0.2, 50]], 0.7, 0.6),
  rasseln,
  stampfen,
  verpuffung,
  fiepen: () => voice(0.22, (t) => 2400 + Math.sin(t * 140) * 300 - t * 2000, env(0.005, 12), { f1: 2600, f2: 4200, rasp: 0.1, duty: 0.4 }, 0.55),
  klackern,
  kichern,
  zischen: () => whoosh(0.6, (t) => 0.55 + 0.2 * Math.sin(t * 40), swell(0.6), 0.5),
  seufzen,
  kreischen: () => voice(0.9, (t) => 260 + Math.sin(t * 26) * 40 + t * 90, swell(0.9), { f1: 950, f2: 2400, rasp: 0.8, duty: 0.25 }, 0.8),
  grollen: () => voice(1.3, (t) => 52 + Math.sin(t * 17) * 6 + 30 * Math.exp(-t * 2.5), env(0.15, 1.6), { f1: 300, f2: 650, rasp: 1.4, duty: 0.15 }, 0.9),
  autsch: () => voice(0.26, (t) => 190 - t * 160, env(0.01, 8), { f1: 520, f2: 1100, rasp: 0.35, duty: 0.2 }, 0.75),
  ohnmacht,
  verbinden,
  aufheben,
  glueckauf,
  signal: () => {
    const out = buffer(1.4);
    const one = metal(0.8, [[1180, 0.6, 4], [1770, 0.4, 5], [2950, 0.25, 7]], 1, 0.3);
    mixIn(out, one, 0, 0.7);
    mixIn(out, one, 0.45, 0.7);
    return normalize(out, 0.7);
  },
  menu_move: () => blip([880], 0.05, tri, 1),
  menu_select: () => blip([523, 784], 0.08, bell, 1),
  oel,
  rollen,
  seite,
};

function encode(wavBuf, out, ffmpeg) {
  if (out.endsWith('.wav')) return fs.writeFileSync(out, wavBuf);
  const res = spawnSync(ffmpeg, ['-y', '-loglevel', 'error', '-f', 'wav', '-i', 'pipe:0', '-c:a', 'libvorbis', '-q:a', '4', out], { input: wavBuf });
  if (res.status !== 0) throw new Error('ffmpeg ist fehlgeschlagen' + (res.error ? ': ' + res.error.message : ': ' + res.stderr));
}

const args = process.argv.slice(2);
const dir = args.find((a, i) => !a.startsWith('--') && args[i - 1] !== '--ffmpeg');
if (!dir) {
  console.error('Aufruf: node tools/gen-assets/crawl-sound.js <Vorlagen-Ordner> [--wav] [--ffmpeg <Pfad>]');
  process.exit(1);
}
const fi = args.indexOf('--ffmpeg');
const ffmpeg = fi >= 0 ? args[fi + 1] : process.env.FFMPEG || 'ffmpeg';
const ext = args.includes('--wav') ? '.wav' : '.ogg';
const assets = path.join(dir, 'assets');
fs.mkdirSync(assets, { recursive: true });
for (const [name, fn] of [['titel', titel], ['sohle', sohle], ['boss', boss]]) {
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
