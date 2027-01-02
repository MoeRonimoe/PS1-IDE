// Music and sounds of the skateboard template BRETTSPIEL (Kesselheim, summer 1989):
//   assets/titel.ogg      menus: fast punk rock in E minor, power chords and a shouting lead
//   assets/freibad.ogg    the empty outdoor pool: surf rock in A minor with a twangy, picked lead
//   assets/bahnhof.ogg    the freight yard: heavy, driving rock in D minor
//   assets/markt.ogg      the market square in the evening: a laid-back groove in F major
//   assets/rollen.wav     urethane wheels on concrete (loop, the game pitches it with the speed)
//   assets/grind.wav      metal trucks scraping along a pipe or edge (loop)
//   assets/*.wav          ollie (the tail pops), landung, sturz (a fall), wand (the board hits a wall),
//                         kante (the trucks lock onto an edge), flip (the board spins),
//                         buchstabe, aufkleber, dusche (a shower is turned on), paket (a parcel is
//                         picked up), tauben (pigeons fly off), luecke (a gap),
//                         ziel (a goal is done), pfiff (the lifeguard's whistle: time is up),
//                         menu_move, menu_select
// The loops are exact multiples of 28 samples (one VAG block), so they run without a click.
//   node tools/gen-assets/skate-sound.js <template-dir> [--wav] [--ffmpeg <path>]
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

const fuzz = (ph) => Math.tanh((pulse(0.4)(ph) * 0.5 + saw0(ph * 1.006) * 0.5 + saw0(ph * 0.994) * 0.4) * 2.2) * 0.8;
const twang = (ph) => pulse(0.22)(ph) * 0.4 + saw0(ph) * 0.3 + Math.sin(2 * Math.PI * ph) * 0.3;
const epiano = (ph) => Math.sin(2 * Math.PI * ph) * 0.7 + Math.sin(4 * Math.PI * ph) * 0.2 + Math.sin(14 * Math.PI * ph) * 0.06;
const organ = (ph) => Math.sin(2 * Math.PI * ph) * 0.5 + Math.sin(4 * Math.PI * ph) * 0.3 + Math.sin(6 * Math.PI * ph) * 0.2;

// a bar: [root, [chord], melody [[note or null, length in 16ths], ...]]
const TITEL = [
  [40, [52, 59], [[76, 2], [76, 2], [_, 2], [74, 2], [76, 4], [79, 4]]],
  [36, [48, 55], [[79, 2], [78, 2], [76, 4], [74, 4], [71, 4]]],
  [43, [55, 62], [[74, 2], [74, 2], [_, 2], [76, 2], [79, 4], [83, 4]]],
  [38, [50, 57], [[81, 8], [79, 4], [78, 4]]],
  [40, [52, 59], [[76, 2], [76, 2], [_, 2], [74, 2], [76, 4], [79, 4]]],
  [36, [48, 55], [[79, 2], [81, 2], [83, 4], [81, 4], [79, 4]]],
  [38, [50, 57], [[78, 4], [74, 4], [78, 4], [81, 4]]],
  [35, [47, 54], [[83, 8], [78, 4], [_, 4]]],
];
const FREIBAD = [
  [45, [57, 60, 64], [[69, 1], [72, 1], [76, 2], [76, 2], [74, 2], [72, 2], [74, 2], [76, 4]]],
  [43, [55, 59, 62], [[74, 1], [76, 1], [79, 2], [79, 2], [77, 2], [76, 2], [74, 2], [71, 4]]],
  [41, [53, 57, 60], [[72, 2], [_, 2], [72, 2], [74, 2], [76, 4], [72, 4]]],
  [40, [52, 56, 59], [[71, 6], [68, 2], [64, 8]]],
  [45, [57, 60, 64], [[69, 1], [72, 1], [76, 2], [76, 2], [74, 2], [72, 2], [74, 2], [76, 4]]],
  [43, [55, 59, 62], [[79, 2], [_, 2], [79, 2], [81, 2], [83, 4], [79, 4]]],
  [41, [53, 57, 60], [[77, 4], [76, 4], [74, 4], [72, 4]]],
  [40, [52, 56, 59], [[71, 4], [76, 4], [69, 8]]],
];
const BAHNHOF = [
  [38, [50, 57], [[62, 2], [_, 2], [62, 2], [65, 2], [67, 2], [_, 2], [69, 4]]],
  [38, [50, 57], [[72, 2], [69, 2], [67, 2], [65, 2], [62, 8]]],
  [34, [46, 53], [[65, 2], [_, 2], [65, 2], [67, 2], [69, 2], [_, 2], [70, 4]]],
  [36, [48, 55], [[72, 4], [70, 4], [69, 4], [67, 4]]],
  [38, [50, 57], [[74, 2], [_, 2], [74, 2], [72, 2], [74, 2], [_, 2], [77, 4]]],
  [41, [53, 60], [[77, 2], [76, 2], [74, 2], [72, 2], [69, 8]]],
  [34, [46, 53], [[70, 4], [72, 4], [74, 4], [70, 4]]],
  [33, [45, 52], [[69, 8], [_, 8]]],
];
const MARKT = [
  [41, [57, 60, 64], [[72, 3], [69, 1], [_, 2], [72, 2], [74, 3], [72, 1], [69, 4]]],
  [38, [57, 60, 65], [[69, 3], [67, 1], [_, 4], [65, 4], [67, 4]]],
  [46, [58, 62, 65], [[70, 3], [69, 1], [_, 2], [70, 2], [72, 3], [74, 1], [77, 4]]],
  [36, [55, 58, 64], [[76, 6], [74, 2], [72, 8]]],
  [41, [57, 60, 64], [[72, 3], [69, 1], [_, 2], [72, 2], [74, 3], [72, 1], [69, 4]]],
  [38, [57, 60, 65], [[74, 3], [72, 1], [_, 4], [77, 4], [76, 4]]],
  [46, [58, 62, 65], [[74, 4], [72, 4], [70, 4], [67, 4]]],
  [36, [55, 58, 64], [[65, 8], [_, 8]]],
];
function song(bars, bpm, seed, fn, level = 0.82) {
  const sy = createSynth({ bpm, steps: bars.length * 16 * 2, seed });
  for (let pass = 0; pass < 2; pass++) bars.forEach((bar, b0) => fn(sy, (pass * bars.length + b0) * 16, bar, pass, b0));
  return sy.render(level);
}

function titel() {
  return song(TITEL, 172, 89, ({ note, drum }, base, bar, pass, b0) => {
    const [root, chord] = bar;
    // eighths in the bass, power chords in eighths, the lead doubled an octave lower on pass 2
    for (let k = 0; k < 16; k += 2) note(base + k, 2, midi(root - 12), saw0, 0.1, { release: 0.02 });
    for (let k = 0; k < 16; k += 2) for (const n of chord) note(base + k, 2, midi(n), fuzz, 0.02, { release: 0.03 });
    melody(base, bar, (pos, len, n) => {
      note(pos, len, midi(n), fuzz, 0.04, { vibrato: 0.006, attack: 0.004, release: 0.06 });
      if (pass) note(pos, len, midi(n - 12), fuzz, 0.02, { release: 0.06 });
    });
    for (const k of [0, 6, 8, 10]) drum(base + k, 'kick');
    for (const k of [4, 12]) drum(base + k, 'snare');
    for (let k = 0; k < 16; k += 2) drum(base + k, 'hat');
    if (b0 === 0 || b0 === 4) drum(base, 'crash');
  });
}
function freibad() {
  return song(FREIBAD, 152, 90, ({ note, drum }, base, bar, pass, b0) => {
    const [root, chord] = bar;
    // surf: a walking bass, the chords picked in sixteenths, the lead with quick repeated notes
    for (const [k, d] of [[0, 0], [4, 7], [8, 12], [12, 7]]) note(base + k, 4, midi(root - 12 + d), tri, 0.14, { release: 0.05 });
    for (let k = 0; k < 16; k += 2) note(base + k, 1, midi(chord[k / 2 % 3]), twang, 0.018, { release: 0.02 });
    melody(base, bar, (pos, len, n) => {
      for (let s = 0; s < len; s++) note(pos + s, 1, midi(n), twang, s ? 0.03 : 0.045, { vibrato: 0.004, release: 0.02 });
      if (pass) note(pos, len, midi(n + 12), bell, 0.008, { release: 0.15 });
    });
    for (const k of [0, 8]) drum(base + k, 'kick');
    for (const k of [4, 12]) drum(base + k, 'snare');
    for (let k = 0; k < 16; k += 2) drum(base + k, 'hat');
    if (b0 % 4 === 0) drum(base, 'crash');
  });
}
function bahnhof() {
  return song(BAHNHOF, 132, 91, ({ note, drum }, base, bar, pass, b0) => {
    const [root, chord] = bar;
    // heavy: the bass chugs in sixteenths, power chords on the beats, the lead like a train horn
    for (let k = 0; k < 16; k++) if (k % 4 !== 3) note(base + k, 1, midi(root - 12), saw0, 0.09, { release: 0.01 });
    for (const k of [0, 3, 6, 8, 11, 14]) for (const n of chord) note(base + k, 2, midi(n), fuzz, 0.022, { release: 0.04 });
    melody(base, bar, (pos, len, n) => {
      note(pos, len, midi(n), fuzz, 0.04, { vibrato: 0.008, attack: 0.01, release: 0.08 });
      if (pass) note(pos, len, midi(n + 7), fuzz, 0.014, { release: 0.08 });
    });
    for (const k of [0, 3, 8, 11]) drum(base + k, 'kick');
    for (const k of [4, 12]) drum(base + k, 'snare');
    for (let k = 0; k < 16; k += 2) drum(base + k, k % 4 ? 'hat' : 'rim');
    if (b0 % 4 === 0) drum(base, 'crash');
  });
}
function markt() {
  return song(MARKT, 94, 92, ({ note, drum }, base, bar, pass, b0) => {
    const [root, chord] = bar;
    // evening: a round bass with a swing, electric piano chords on the offbeats, a soft organ lead
    for (const [k, d, l] of [[0, 0, 3], [3, 12, 1], [6, 7, 2], [10, 0, 2], [14, 10, 2]]) note(base + k, l, midi(root - 12 + d), tri, 0.16, { release: 0.04 });
    for (const k of [2, 6, 10, 14]) for (const n of chord) note(base + k, 2, midi(n), epiano, 0.02, { release: 0.1 });
    melody(base, bar, (pos, len, n) => {
      note(pos, len, midi(n), pass ? organ : epiano, 0.05, { vibrato: 0.005, attack: 0.01, release: 0.12 });
    });
    for (const k of [0, 7, 10]) drum(base + k, 'kick');
    for (const k of [4, 12]) drum(base + k, 'clap');
    for (let k = 0; k < 16; k += 2) drum(base + k + (k % 4 ? 0.3 : 0), 'hat');
    if (b0 === 0) drum(base, 'crash');
  });
}

// ---- sounds ------------------------------------------------------------------------------------

let seed = 1989;
const noise = () => ((seed = (seed * 1103515245 + 12345) & 0x7fffffff) / 0x3fffffff) - 1;
const buffer = (seconds) => new Float32Array(Math.round(seconds * RATE));
const blocks = (n) => new Float32Array(n * 28);                 // a loop of n VAG blocks
function normalize(out, level = 0.9) {
  let peak = 0;
  for (const v of out) peak = Math.max(peak, Math.abs(v));
  return wav(out, level / (peak || 1));
}
const env = (attack, decay) => (t) => Math.min(1, t / attack) * Math.exp(-Math.max(0, t - attack) * decay);

function mixIn(out, wavBuf, at, g = 1) {
  const s = new Int16Array(wavBuf.buffer, wavBuf.byteOffset + 44, (wavBuf.length - 44) / 2);
  const o = Math.round(at * RATE);
  for (let i = 0; i < s.length && o + i < out.length; i++) out[o + i] += (s[i] / 32768) * g;
}

function whoosh(seconds, k, e, level = 0.8) {
  const out = buffer(seconds);
  let lp = 0, bp = 0;
  for (let i = 0; i < out.length; i++) {
    const t = i / RATE, a = k(t);
    lp += (noise() - lp) * a;
    bp += (lp - bp) * a * 0.5;
    out[i] = (lp - bp) * e(t);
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
/** wood: a short knock (the deck), pitch f, with some noise of the grip tape */
function knock(seconds, f, decay, level = 0.9) {
  const out = buffer(seconds);
  let ph = 0, ph2 = 0, lp = 0;
  for (let i = 0; i < out.length; i++) {
    const t = i / RATE;
    ph += f * (1 + 0.5 * Math.exp(-t * 80)) / RATE;
    ph2 += f * 2.7 / RATE;
    lp += (noise() - lp) * 0.55;
    out[i] = (Math.sin(2 * Math.PI * ph) * 0.8 + Math.sin(2 * Math.PI * ph2) * 0.3) * Math.exp(-t * decay) + lp * 0.7 * Math.exp(-t * decay * 3);
  }
  return normalize(out, level);
}
function thud(seconds, f0, f1, decay, crunch, level = 0.9) {
  const out = buffer(seconds);
  let ph = 0, lp = 0;
  for (let i = 0; i < out.length; i++) {
    const t = i / RATE;
    ph += (f1 + (f0 - f1) * Math.exp(-t * 30)) / RATE;
    lp += (noise() - lp) * 0.3;
    out[i] = Math.sin(2 * Math.PI * ph) * Math.exp(-t * decay) + lp * crunch * Math.exp(-t * decay * 2.5);
  }
  return normalize(out, level);
}
function notes(seq, wave, gain) {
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

/** wheels on concrete: a low rumble with the grain of the surface, 0.5 s loop */
function rollen() {
  const out = blocks(394);
  let lp = 0, lp2 = 0, ph = 0;
  for (let i = 0; i < out.length; i++) {
    const t = i / out.length;
    lp += (noise() - lp) * 0.08;
    lp2 += (lp - lp2) * 0.12;
    ph += 14 / out.length;                             // 14 bumps of the bearings per loop
    out[i] = lp2 * 2.2 + lp * 0.5 + Math.sin(2 * Math.PI * ph) * 0.05 + Math.sin(2 * Math.PI * t * 56) * 0.04;
  }
  for (let k = 0; k < 24; k++) {                        // little stones under the wheels
    const at = Math.floor(((noise() + 1) / 2) * (out.length - 200)), g = 0.1 + ((noise() + 1) / 2) * 0.2;
    for (let j = 0; j < 180; j++) out[at + j] += noise() * Math.exp(-j / 30) * g;
  }
  return normalize(out, 0.7);
}
/** grinding: scraping metal, a bright band of noise with shrill partials that waver, 0.4 s loop */
function grind() {
  const out = blocks(315);
  let lp = 0, hp = 0;
  const parts = [[1830, 0.16], [2710, 0.12], [3950, 0.08], [5200, 0.05]];
  const ph = parts.map(() => 0);
  for (let i = 0; i < out.length; i++) {
    const t = i / out.length;
    lp += (noise() - lp) * 0.7;
    hp = lp - hp * 0.6;
    let v = hp * 0.5 * (0.7 + 0.3 * Math.sin(2 * Math.PI * t * 9));
    parts.forEach(([f, g], k) => {
      ph[k] += (f * (1 + 0.015 * Math.sin(2 * Math.PI * t * (4 + k)))) / RATE;
      v += Math.sin(2 * Math.PI * ph[k]) * g;
    });
    out[i] = v;
  }
  return normalize(out, 0.6);
}

function ollie() {
  // the tail hits the ground (a sharp clack), the grip tape scrapes, the wheels leave
  const out = buffer(0.3);
  mixIn(out, knock(0.12, 620, 60, 1), 0, 0.9);
  mixIn(out, whoosh(0.2, () => 0.9, env(0.01, 18), 1), 0.02, 0.35);
  return normalize(out, 0.8);
}
function landung() {
  const out = buffer(0.45);
  mixIn(out, knock(0.2, 240, 30, 1), 0, 0.8);
  mixIn(out, thud(0.4, 130, 55, 12, 0.6, 1), 0.005, 0.7);
  mixIn(out, knock(0.1, 410, 50, 1), 0.03, 0.4);
  return normalize(out, 0.85);
}
function sturz() {
  // the body hits the ground, the board clatters away
  const out = buffer(0.9);
  mixIn(out, thud(0.5, 100, 40, 8, 1.1, 1), 0, 0.9);
  for (const [at, f, g] of [[0.08, 520, 0.6], [0.22, 470, 0.45], [0.33, 540, 0.35], [0.45, 500, 0.25], [0.54, 530, 0.15]]) mixIn(out, knock(0.12, f, 45, 1), at, g);
  mixIn(out, whoosh(0.6, () => 0.6, env(0.02, 6), 1), 0.05, 0.3);
  return normalize(out, 0.9);
}
const SOUNDS = {
  rollen,
  grind,
  ollie,
  landung,
  sturz,
  wand: () => {
    const out = buffer(0.3);
    mixIn(out, knock(0.2, 330, 35, 1), 0, 0.8);
    mixIn(out, thud(0.2, 160, 80, 20, 0.4, 1), 0, 0.5);
    return normalize(out, 0.8);
  },
  kante: () => {
    const out = buffer(0.3);
    mixIn(out, metal(0.25, [[980, 0.5, 18], [2230, 0.35, 24], [3410, 0.2, 30]], 1, 0.5), 0, 0.8);
    mixIn(out, knock(0.1, 300, 50, 1), 0, 0.5);
    return normalize(out, 0.8);
  },
  flip: () => whoosh(0.22, (t) => 0.15 + t * 2.5, (t) => Math.sin(Math.PI * Math.min(1, t / 0.2)), 0.55),
  buchstabe: () => notes([[1047, 0, 0.08], [1319, 0.06, 0.08], [1568, 0.12, 0.08], [2093, 0.18, 0.2]], bell, 1),
  aufkleber: () => notes([[784, 0, 0.1], [988, 0.09, 0.1], [1175, 0.18, 0.1], [1568, 0.27, 0.35], [1976, 0.27, 0.35]], bell, 0.8),
  dusche: () => {
    // the tap squeaks, then water sprays on the tiles
    const out = buffer(0.8);
    let ph = 0;
    for (let i = 0; i < 0.12 * RATE; i++) {
      const t = i / RATE;
      ph += (1400 + 900 * t / 0.12) / RATE;
      out[i] += pulse(0.3)(ph) * 0.15 * Math.sin(Math.PI * t / 0.12);
    }
    mixIn(out, whoosh(0.65, () => 0.85, (t) => Math.min(1, t / 0.05) * Math.exp(-t * 2.5), 1), 0.1, 0.8);
    return normalize(out, 0.7);
  },
  paket: () => {
    // a cardboard parcel: a dull thump, the paper rustles, a short chime
    const out = buffer(0.5);
    mixIn(out, thud(0.25, 210, 110, 22, 1.2, 1), 0, 0.8);
    mixIn(out, whoosh(0.2, () => 0.7, env(0.005, 14), 1), 0.02, 0.25);
    mixIn(out, notes([[988, 0.08, 0.08], [1319, 0.15, 0.2]], bell, 1), 0, 0.45);
    return normalize(out, 0.75);
  },
  tauben: () => {
    // a flock of pigeons takes off: quick wing beats of a few birds that fade away
    const out = buffer(0.95);
    let lp = 0;
    for (const [start, beat, n] of [[0, 0.031, 24], [0.012, 0.037, 20], [0.05, 0.027, 22]]) {
      for (let k = 0; k < n; k++) {
        const at = start + k * beat + 0.004 * noise(), g = (1 - k / (n + 4)) * (0.75 + 0.25 * noise());
        for (let i = 0; i < 0.024 * RATE; i++) {
          const t = i / RATE, j = Math.round(at * RATE) + i;
          if (j < 0 || j >= out.length) continue;
          lp += (noise() - lp) * 0.4;
          out[j] += lp * Math.sin(Math.PI * t / 0.024) * g;
        }
      }
    }
    return normalize(out, 0.7);
  },
  luecke: () => notes([[1319, 0, 0.09], [1760, 0.08, 0.16]], tri, 1),
  ziel: () => {
    const out = buffer(1.0);
    mixIn(out, notes([[523, 0, 0.12], [659, 0.11, 0.12], [784, 0.22, 0.12], [1047, 0.33, 0.55]], pulse(0.3), 1), 0, 0.6);
    mixIn(out, notes([[262, 0, 0.3], [392, 0.33, 0.55]], saw0, 1), 0, 0.3);
    return normalize(out, 0.75);
  },
  pfiff: () => {
    // the lifeguard's whistle: a shrill tone trilled by the pea inside, twice
    const out = buffer(0.9);
    let ph = 0;
    for (const [at, len] of [[0, 0.22], [0.3, 0.5]]) {
      for (let i = 0; i < len * RATE; i++) {
        const t = i / RATE, j = Math.round(at * RATE) + i;
        ph += (2900 + 160 * Math.sin(2 * Math.PI * 38 * t)) / RATE;
        out[j] += (Math.sin(2 * Math.PI * ph) * 0.8 + noise() * 0.1) * (0.75 + 0.25 * Math.sin(2 * Math.PI * 38 * t)) * Math.min(1, t / 0.01, (len - t) / 0.03);
      }
    }
    return normalize(out, 0.6);
  },
  menu_move: () => knock(0.08, 700, 60, 0.5),
  menu_select: () => {
    const out = buffer(0.3);
    mixIn(out, knock(0.12, 620, 60, 1), 0, 0.7);
    mixIn(out, notes([[880, 0.02, 0.12], [1319, 0.1, 0.14]], bell, 1), 0, 0.5);
    return normalize(out, 0.6);
  },
};

function encode(wavBuf, out, ffmpeg) {
  if (out.endsWith('.wav')) return fs.writeFileSync(out, wavBuf);
  const res = spawnSync(ffmpeg, ['-y', '-loglevel', 'error', '-f', 'wav', '-i', 'pipe:0', '-c:a', 'libvorbis', '-q:a', '4', out], { input: wavBuf });
  if (res.status !== 0) throw new Error('ffmpeg ist fehlgeschlagen' + (res.error ? ': ' + res.error.message : ': ' + res.stderr));
}

const args = process.argv.slice(2);
const dir = args.find((a, i) => !a.startsWith('--') && args[i - 1] !== '--ffmpeg');
if (!dir) {
  console.error('Aufruf: node tools/gen-assets/skate-sound.js <Vorlagen-Ordner> [--wav] [--ffmpeg <Pfad>]');
  process.exit(1);
}
const fi = args.indexOf('--ffmpeg');
const ffmpeg = fi >= 0 ? args[fi + 1] : process.env.FFMPEG || 'ffmpeg';
const ext = args.includes('--wav') ? '.wav' : '.ogg';
const assets = path.join(dir, 'assets');
fs.mkdirSync(assets, { recursive: true });
for (const [name, fn] of [['titel', titel], ['freibad', freibad], ['bahnhof', bahnhof], ['markt', markt]]) {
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
