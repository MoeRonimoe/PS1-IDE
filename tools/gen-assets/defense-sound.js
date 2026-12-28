// Music and sounds of the tower defense template KERNWACHT (a mining station on an asteroid):
//   assets/titel.ogg      the title: slow arpeggios in A minor with bells and a soft pad
//   assets/kampf.ogg      the waves: a driving piece in E minor (saw bass, pulse lead, drums)
//   assets/endkampf.ogg   the last wave and the boss: faster, D minor, with big drums
//   assets/*.wav          laser, moerser (launch), explosion, kryo, blitz, zerfall (a beetle falls
//                         apart), kern (the core is hit), bauen, aufruesten, verkaufen, welle (a wave
//                         starts), geld (bonus), boss, sieg, niederlage, menu_move, menu_select,
//                         menu_back, deny
//   node tools/gen-assets/defense-sound.js <template-dir> [--wav] [--ffmpeg <path>]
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

// a bar: [root, [chord], melody [[note or null, length in 16ths], ...]]
const TITEL = [
  [45, [57, 60, 64], [[76, 8], [72, 4], [74, 4]]],
  [41, [57, 60, 65], [[72, 8], [69, 8]]],
  [48, [55, 60, 64], [[67, 4], [72, 4], [76, 8]]],
  [43, [55, 59, 62], [[74, 12], [_, 4]]],
  [45, [57, 60, 64], [[76, 4], [79, 4], [81, 8]]],
  [41, [57, 60, 65], [[79, 6], [77, 2], [76, 8]]],
  [38, [57, 62, 65], [[74, 8], [77, 8]]],
  [40, [56, 59, 64], [[76, 12], [_, 4]]],
  [41, [57, 60, 65], [[72, 4], [74, 4], [76, 8]]],
  [43, [55, 59, 62], [[79, 8], [74, 8]]],
  [40, [55, 59, 64], [[71, 8], [76, 8]]],
  [45, [57, 60, 64], [[69, 12], [_, 4]]],
  [38, [57, 62, 65], [[77, 4], [76, 4], [74, 8]]],
  [41, [57, 60, 65], [[72, 4], [74, 4], [77, 8]]],
  [40, [56, 59, 64], [[76, 8], [80, 8]]],
  [45, [57, 60, 64], [[81, 12], [_, 4]]],
];

const KAMPF = [
  [40, [64, 67, 71], [[76, 2], [_, 2], [76, 2], [79, 2], [78, 4], [76, 4]]],
  [40, [64, 67, 71], [[74, 4], [71, 4], [67, 4], [71, 4]]],
  [36, [64, 67, 72], [[72, 2], [_, 2], [72, 2], [76, 2], [74, 4], [72, 4]]],
  [38, [62, 66, 69], [[71, 8], [69, 8]]],
  [40, [64, 67, 71], [[76, 2], [_, 2], [76, 2], [79, 2], [83, 4], [81, 4]]],
  [40, [64, 67, 71], [[79, 4], [78, 4], [76, 4], [74, 4]]],
  [36, [64, 67, 72], [[76, 4], [79, 4], [84, 4], [83, 4]]],
  [35, [63, 66, 71], [[78, 12], [_, 4]]],
  [45, [64, 69, 72], [[81, 4], [79, 2], [76, 2], [72, 4], [76, 4]]],
  [48, [64, 67, 72], [[79, 4], [76, 2], [72, 2], [67, 4], [72, 4]]],
  [40, [64, 67, 71], [[71, 4], [74, 2], [76, 2], [79, 4], [76, 4]]],
  [38, [62, 66, 69], [[78, 8], [74, 8]]],
  [36, [64, 67, 72], [[76, 4], [72, 4], [79, 4], [76, 4]]],
  [38, [62, 66, 69], [[74, 4], [78, 4], [81, 4], [78, 4]]],
  [35, [63, 66, 71], [[79, 4], [78, 4], [75, 8]]],
  [40, [64, 67, 71], [[76, 12], [_, 4]]],
];

const ENDKAMPF = [
  [38, [62, 65, 69], [[74, 4], [_, 2], [74, 2], [77, 4], [76, 2], [74, 2]]],
  [34, [62, 65, 70], [[70, 6], [72, 2], [74, 8]]],
  [36, [60, 64, 67], [[72, 4], [_, 2], [72, 2], [76, 4], [74, 2], [72, 2]]],
  [33, [61, 64, 69], [[73, 12], [_, 4]]],
  [38, [62, 65, 69], [[81, 4], [_, 2], [81, 2], [79, 4], [77, 2], [76, 2]]],
  [34, [62, 65, 70], [[77, 6], [74, 2], [70, 8]]],
  [31, [62, 67, 70], [[74, 4], [77, 4], [79, 4], [82, 4]]],
  [33, [61, 64, 69], [[81, 8], [76, 8]]],
];

function titel() {
  const bars = TITEL;
  const { note, drum, render } = createSynth({ bpm: 84, steps: bars.length * 16 * 2, seed: 61 });
  for (let pass = 0; pass < 2; pass++)
    bars.forEach((bar, b0) => {
      const base = (pass * bars.length + b0) * 16;
      const [root, chord] = bar;
      // low bass and a soft pad for the whole bar
      note(base, 16, midi(root - 12), tri, 0.18, { attack: 0.08, release: 0.3 });
      for (const n of chord) note(base, 16, midi(n), pulse(0.5), 0.012, { attack: 0.4, release: 0.4 });
      // arpeggio of glassy bells in sixteenths
      const order = [0, 1, 2, 1];
      for (let k = 0; k < 16; k++) note(base + k, 1, midi(chord[order[k % 4]] + 12 + (k >= 8 && k % 4 === 2 ? 12 : 0)), bell, 0.03, { release: 0.25 });
      melody(base, bar, (pos, len, n) => {
        note(pos, len, midi(n), tri, 0.1, { vibrato: 0.006, attack: 0.06, release: 0.2 });
        if (pass === 1) note(pos, Math.min(len, 6), midi(n + 12), bell, 0.04, { release: 0.4 });
      });
      if (pass === 1) {
        drum(base, 'kick');
        drum(base + 8, 'kick');
        for (const k of [4, 12]) drum(base + k, 'rim');
        for (let k = 2; k < 16; k += 4) drum(base + k, 'hat');
      }
    });
  return render(0.8);
}

function kampf() {
  const bars = KAMPF;
  const { note, drum, render } = createSynth({ bpm: 124, steps: bars.length * 16 * 2, seed: 62 });
  for (let pass = 0; pass < 2; pass++)
    bars.forEach((bar, b0) => {
      const base = (pass * bars.length + b0) * 16;
      const [root, chord] = bar;
      // driving saw bass in eighths, the octave on the off-beat
      for (let k = 0; k < 16; k += 2) note(base + k, 2, midi(root - 12 + (k % 4 === 2 ? 12 : 0)), saw0, 0.1, { release: 0.03 });
      for (const k of [2, 6, 10, 14]) for (const n of chord) note(base + k, 1, midi(n), pulse(0.25), 0.016, { release: 0.04 });
      melody(base, bar, (pos, len, n) => {
        note(pos, len, midi(n), pulse(0.25), 0.065, { vibrato: 0.005, attack: 0.008, release: 0.06 });
        if (pass === 1) note(pos, len, midi(n - 12), tri, 0.05, { attack: 0.01, release: 0.06 });
      });
      for (let k = 0; k < 16; k += 2) drum(base + k + 1, 'hat');
      for (const k of [0, 8, 10]) drum(base + k, 'kick');
      for (const k of [4, 12]) drum(base + k, 'snare');
      if (b0 % 4 === 3) { drum(base + 14, 'snare'); drum(base + 15, 'snare'); }
      if (b0 === 0 || b0 === 8) drum(base, 'crash');
    });
  return render(0.82);
}

function endkampf() {
  const bars = ENDKAMPF;
  const { note, drum, render } = createSynth({ bpm: 140, steps: bars.length * 16 * 3, seed: 63 });
  for (let pass = 0; pass < 3; pass++)
    bars.forEach((bar, b0) => {
      const base = (pass * bars.length + b0) * 16;
      const [root, chord] = bar;
      // bass ostinato in sixteenths: root, root, fifth, root
      for (let k = 0; k < 16; k++) note(base + k, 1, midi(root - 12 + (k % 4 === 2 ? 7 : 0) + (k % 8 === 7 ? 12 : 0)), saw0, 0.08, { release: 0.02 });
      for (const k of [0, 6, 12]) for (const n of chord) note(base + k, 2, midi(n), pulse(0.5), 0.016, { release: 0.04 });
      melody(base, bar, (pos, len, n) => {
        note(pos, len, midi(n), pulse(0.125), 0.06, { attack: 0.005, release: 0.05 });
        note(pos, len, midi(n - 12), saw0, 0.03, { attack: 0.01, release: 0.05 });
        if (pass === 2) note(pos, len, midi(n + 12), bell, 0.025, { release: 0.1 });
      });
      for (const k of [0, 8]) drum(base + k, 'taiko');
      for (const k of [3, 6, 11, 14]) drum(base + k, 'taikoHi');
      for (const k of [4, 12]) drum(base + k, 'snare');
      for (let k = 0; k < 16; k += 2) drum(base + k + 1, 'hat');
      if (b0 === 0) drum(base, 'crash');
    });
  return render(0.84);
}

// ---- sounds ------------------------------------------------------------------------------------

let seed = 5150;
const noise = () => ((seed = (seed * 1103515245 + 12345) & 0x7fffffff) / 0x3fffffff) - 1;
const buffer = (seconds) => new Float32Array(Math.round(seconds * RATE));

function normalize(out, level = 0.9) {
  let peak = 0;
  for (const v of out) peak = Math.max(peak, Math.abs(v));
  return wav(out, level / (peak || 1));
}

function laser() {
  // pew: a pulse wave falling fast, a little hiss
  const out = buffer(0.16);
  let ph = 0;
  for (let i = 0; i < out.length; i++) {
    const t = i / RATE;
    ph += (300 + 1700 * Math.exp(-t * 28)) / RATE;
    out[i] = (pulse(0.3)(ph) * 0.6 + noise() * 0.1) * Math.exp(-t * 16);
  }
  return normalize(out, 0.7);
}

function moerser() {
  // launch: a hollow thump and a short puff of air
  const out = buffer(0.3);
  let ph = 0;
  let lp = 0;
  for (let i = 0; i < out.length; i++) {
    const t = i / RATE;
    ph += (55 + 110 * Math.exp(-t * 30)) / RATE;
    lp += (noise() - lp) * 0.12;
    out[i] = Math.sin(2 * Math.PI * ph) * 0.9 * Math.exp(-t * 14) + lp * 1.4 * Math.exp(-t * 22);
  }
  return normalize(out, 0.85);
}

function explosion() {
  const out = buffer(0.8);
  let ph = 0;
  let lp1 = 0;
  let lp2 = 0;
  for (let i = 0; i < out.length; i++) {
    const t = i / RATE;
    const w = noise();
    lp1 += (w - lp1) * 0.12;
    lp2 += (lp1 - lp2) * 0.14;
    ph += (40 + 80 * Math.exp(-t * 16)) / RATE;
    const crack = t < 0.03 ? w * (1 - t / 0.03) : 0;
    out[i] = crack * 0.5 + Math.sin(2 * Math.PI * ph) * 0.7 * Math.exp(-t * 7) + lp2 * 5 * Math.exp(-t * 4.5);
  }
  return normalize(out, 0.9);
}

function kryo() {
  // ice: glassy tinkles over a cold, bright whoosh
  const out = buffer(0.55);
  let lp = 0;
  for (let i = 0; i < out.length; i++) {
    const t = i / RATE;
    lp += (noise() - lp) * 0.5;
    out[i] = (noise() - lp) * 0.22 * Math.sin(Math.PI * Math.min(1, t / 0.55));
  }
  [[0, 2637], [0.05, 3520], [0.11, 2960], [0.18, 3951], [0.26, 3136]].forEach(([at, f]) => {
    const s = Math.round(at * RATE);
    for (let i = 0; s + i < out.length; i++) {
      const t = i / RATE;
      out[s + i] += (Math.sin(2 * Math.PI * f * t) + Math.sin(2 * Math.PI * f * 2.76 * t) * 0.3) * 0.3 * Math.exp(-t * 14);
    }
  });
  return normalize(out, 0.7);
}

function blitz() {
  // electric crackle: a 100 Hz buzz and noise in random bursts
  const out = buffer(0.36);
  let ph = 0;
  let gate = 1;
  for (let i = 0; i < out.length; i++) {
    const t = i / RATE;
    if (i % 220 === 0) gate = noise() > -0.2 ? 1 : 0.15;
    ph += 100 / RATE;
    out[i] = (saw0(ph) * 0.35 + noise() * 0.6 * gate) * Math.exp(-t * 7);
  }
  return normalize(out, 0.75);
}

function zerfall() {
  // a beetle falls apart: metal partials, rattling pieces
  const out = buffer(0.36);
  for (let i = 0; i < out.length; i++) {
    const t = i / RATE;
    const metal = [740, 1130, 1710, 2290].reduce((s, f, k) => s + Math.sin(2 * Math.PI * f * t + k) * Math.exp(-t * (18 + k * 6)), 0);
    out[i] = metal * 0.25 + noise() * 0.35 * Math.exp(-t * 30);
  }
  for (const at of [0.08, 0.15, 0.2, 0.27]) {
    const s = Math.round(at * RATE);
    for (let i = 0; s + i < out.length && i < 0.03 * RATE; i++) out[s + i] += noise() * 0.35 * Math.exp(-(i / RATE) * 120);
  }
  return normalize(out, 0.7);
}

function kern() {
  // the core is hit: two-tone alarm, three times
  const out = buffer(0.5);
  let ph = 0;
  for (let i = 0; i < out.length; i++) {
    const t = i / RATE;
    const f = Math.floor(t / 0.083) % 2 ? 660 : 880;
    ph += f / RATE;
    out[i] = pulse(0.5)(ph) * 0.5 * Math.min(1, (0.5 - t) / 0.05);
  }
  return normalize(out, 0.6);
}

function bauen() {
  // ratchet clicks, then a heavy clunk when the tower sits down
  const out = buffer(0.45);
  for (let k = 0; k < 5; k++) {
    const s = Math.round(k * 0.045 * RATE);
    for (let i = 0; i < 0.02 * RATE; i++) {
      const t = i / RATE;
      out[s + i] += (Math.sin(2 * Math.PI * 2100 * t) * 0.4 + noise() * 0.3) * Math.exp(-t * 200);
    }
  }
  const s = Math.round(0.26 * RATE);
  let ph = 0;
  for (let i = 0; s + i < out.length; i++) {
    const t = i / RATE;
    ph += (70 + 90 * Math.exp(-t * 40)) / RATE;
    out[s + i] += (Math.sin(2 * Math.PI * ph) * 0.9 + noise() * 0.2 * Math.exp(-t * 50)) * Math.exp(-t * 16);
  }
  return normalize(out, 0.8);
}

function arpeggio(notes, step, len, wave, gain = 1) {
  const out = buffer(step * notes.length + len);
  notes.forEach((n, k) => {
    const s = Math.round(k * step * RATE);
    const f = midi(n);
    let ph = 0;
    for (let i = 0; s + i < out.length && i < len * RATE; i++) {
      const t = i / RATE;
      ph += f / RATE;
      out[s + i] += wave(ph) * gain * Math.min(1, t / 0.004) * Math.exp(-t * (3 / len));
    }
  });
  return out;
}

const aufruesten = () => normalize(arpeggio([72, 76, 79, 84, 88], 0.05, 0.2, pulse(0.25)), 0.6);
const verkaufen = () => normalize(arpeggio([88, 84, 91], 0.07, 0.25, bell), 0.65);
const geld = () => normalize(arpeggio([84, 88, 91, 96], 0.04, 0.2, bell), 0.6);

function welle() {
  // a wave starts: a horn that rises twice
  const out = buffer(1.0);
  let ph = 0;
  for (let i = 0; i < out.length; i++) {
    const t = i / RATE;
    const u = t % 0.5;
    const f = 190 + 230 * Math.min(1, u / 0.35);
    ph += f / RATE;
    const env = Math.min(1, u / 0.03) * Math.min(1, (0.5 - u) / 0.08);
    out[i] = (saw0(ph) * 0.5 + pulse(0.5)(ph * 0.5) * 0.25) * env;
  }
  return normalize(out, 0.6);
}

function boss() {
  // the boss comes out: a low growl with a slow tremolo
  const out = buffer(1.4);
  let ph = 0;
  let lp = 0;
  for (let i = 0; i < out.length; i++) {
    const t = i / RATE;
    ph += (48 + 6 * Math.sin(t * 9)) / RATE;
    lp += (noise() - lp) * 0.05;
    const env = Math.min(1, t / 0.2) * Math.min(1, (1.4 - t) / 0.4);
    out[i] = (saw0(ph) * 0.6 + lp * 2) * env * (0.7 + 0.3 * Math.sin(t * 30));
  }
  return normalize(out, 0.85);
}

function fanfare(notes, bpm, minor) {
  const steps = notes.reduce((s, [, l]) => s + l, 0) + 4;
  const { note, drum, render } = createSynth({ bpm, steps, seed: minor ? 64 : 65 });
  let pos = 0;
  let last = 0;
  for (const [n, l] of notes) {
    last = pos;
    for (const m of Array.isArray(n) ? n : [n]) {
      note(pos, l, midi(m), pulse(0.25), 0.1, { vibrato: 0.006, attack: 0.02, release: 0.08 });
      note(pos, l, midi(m - 12), saw0, 0.05, { attack: 0.02, release: 0.08 });
    }
    pos += l;
  }
  if (!minor) { drum(0, 'snare'); drum(last, 'kick'); drum(last, 'crash'); } else drum(last, 'kick');
  return render(0.8);
}

const sieg = () => fanfare([[69, 1], [72, 1], [76, 1], [81, 3], [79, 1], [81, 4], [[69, 73, 76, 81], 8]], 128, false);
const niederlage = () => fanfare([[64, 2], [63, 2], [62, 2], [61, 3], [57, 1], [[52, 57, 60], 8]], 88, true);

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
  laser,
  moerser,
  explosion,
  kryo,
  blitz,
  zerfall,
  kern,
  bauen,
  aufruesten,
  verkaufen,
  geld,
  welle,
  boss,
  sieg,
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
  console.error('Aufruf: node tools/gen-assets/defense-sound.js <Vorlagen-Ordner> [--wav] [--ffmpeg <Pfad>]');
  process.exit(1);
}
const fi = args.indexOf('--ffmpeg');
const ffmpeg = fi >= 0 ? args[fi + 1] : process.env.FFMPEG || 'ffmpeg';
const ext = args.includes('--wav') ? '.wav' : '.ogg';
const assets = path.join(dir, 'assets');
fs.mkdirSync(assets, { recursive: true });
for (const [name, fn] of [['titel', titel], ['kampf', kampf], ['endkampf', endkampf]]) {
  const data = fn();
  encode(data, path.join(assets, name + ext), ffmpeg);
  console.log(`${name}${ext}: ${((data.length - 44) / 2 / RATE).toFixed(1)} s`);
}
for (const [name, fn] of Object.entries(SOUNDS)) {
  const data = fn();
  fs.writeFileSync(path.join(assets, name + '.wav'), data);
  console.log(`${name}.wav: ${((data.length - 44) / 2 / RATE).toFixed(2)} s`);
}
