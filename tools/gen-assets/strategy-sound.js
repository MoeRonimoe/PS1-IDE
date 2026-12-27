// Music and sounds of the strategy template ZINNFELD (toy soldiers on a board):
//   assets/titel.ogg      the title: a calm minuet-like tune in G major (fife, harpsichord, bass)
//   assets/schlacht.ogg   the battle: a march in D major with fife, horns, snare and bass drum
//   assets/*.wav          klack (a figure lands), hieb (melee), sehne (crossbow), knall (cannon),
//                         umfallen (a figure falls), trommel (drum roll), sieg, niederlage,
//                         menu_move, menu_select, menu_back, deny
//   node tools/gen-assets/strategy-sound.js <template-dir> [--wav] [--ffmpeg <path>]
// OGG needs ffmpeg (--ffmpeg, the environment variable FFMPEG or ffmpeg in PATH); with --wav the
// music is written as WAV. The IDE turns the files into XA and VAG when building.
'use strict';
const fs = require('fs');
const path = require('path');
const { spawnSync } = require('child_process');
const { RATE, midi, pulse, tri, saw0, bell, createSynth, wav } = require('./synth');

const _ = null; // rest

// a bar: [root, [chord notes], melody [[note or null, length in 16ths], ...]]
const TITEL = {
  bpm: 96,
  bars: [
    [43, [67, 71, 74], [[74, 4], [71, 2], [72, 2], [74, 4], [79, 4]]],
    [50, [66, 69, 74], [[78, 4], [76, 2], [74, 2], [76, 8]]],
    [52, [64, 67, 71], [[71, 4], [72, 2], [74, 2], [76, 4], [74, 4]]],
    [48, [64, 67, 72], [[72, 6], [71, 2], [69, 8]]],
    [43, [67, 71, 74], [[74, 4], [79, 4], [78, 2], [76, 2], [74, 4]]],
    [45, [64, 69, 72], [[72, 4], [76, 4], [74, 4], [72, 4]]],
    [50, [66, 69, 72], [[71, 4], [69, 4], [66, 4], [69, 4]]],
    [43, [67, 71, 74], [[67, 12], [_, 4]]],
  ],
};

const SCHLACHT = {
  bpm: 116,
  bars: [
    [38, [62, 66, 69], [[74, 3], [74, 1], [74, 4], [78, 4], [74, 4]]],
    [45, [61, 64, 69], [[76, 3], [76, 1], [76, 4], [73, 4], [69, 4]]],
    [47, [62, 66, 71], [[71, 4], [74, 4], [78, 6], [76, 2]]],
    [45, [61, 64, 69], [[76, 8], [73, 4], [69, 4]]],
    [43, [62, 67, 71], [[71, 3], [71, 1], [74, 4], [79, 4], [78, 4]]],
    [38, [62, 66, 69], [[78, 4], [76, 4], [74, 4], [69, 4]]],
    [40, [64, 67, 71], [[71, 4], [73, 4], [76, 4], [73, 4]]],
    [38, [62, 66, 69], [[74, 8], [_, 4], [69, 2], [69, 2]]],
    [47, [62, 66, 71], [[78, 3], [78, 1], [78, 4], [74, 4], [71, 4]]],
    [42, [61, 66, 69], [[73, 3], [73, 1], [73, 4], [69, 4], [66, 4]]],
    [43, [62, 67, 71], [[71, 4], [74, 4], [79, 4], [78, 4]]],
    [45, [61, 64, 69], [[76, 8], [_, 4], [76, 2], [78, 2]]],
    [38, [62, 66, 69], [[81, 4], [78, 4], [74, 4], [78, 4]]],
    [43, [62, 67, 71], [[79, 4], [76, 4], [71, 4], [74, 4]]],
    [45, [61, 64, 69], [[73, 4], [76, 4], [78, 2], [76, 2], [73, 4]]],
    [38, [62, 66, 69], [[74, 12], [_, 4]]],
  ],
};

function melody(base, bar, fn) {
  let pos = base;
  for (const [n, len] of bar[2]) {
    if (n !== null) fn(pos, len, n);
    pos += len;
  }
}

function titel() {
  const bars = [...TITEL.bars, ...TITEL.bars];
  const steps = bars.length * 16;
  const { note, drum, flute, render } = createSynth({ bpm: TITEL.bpm, steps, seed: 81 });
  bars.forEach((bar, b) => {
    const base = b * 16;
    const [root, chord] = bar;
    const second = b >= 8;
    // harpsichord: broken chord in 8ths (bright pulse, quick decay)
    const order = [0, 1, 2, 1, 0, 1, 2, 1];
    for (let k = 0; k < 8; k++) note(base + k * 2, 2, midi(chord[order[k]] - 12), pulse(0.18), 0.045, { release: 0.08 });
    // bass: half notes, root and fifth
    note(base, 8, midi(root), tri, 0.2, { release: 0.15 });
    note(base + 8, 8, midi(root + 7), tri, 0.14, { release: 0.15 });
    // fife: the tune; the second time with a music box an octave higher
    melody(base, bar, (pos, len, n) => {
      note(pos, len, midi(n), flute, 0.15, { vibrato: 0.007, attack: 0.03, release: 0.06 });
      if (second) note(pos, len, midi(n + 12), bell, 0.05, { release: 0.25 });
    });
    if (second) {
      drum(base, 'kick');
      drum(base + 8, 'rim');
      drum(base + 12, 'rim');
    }
  });
  return render(0.8);
}

function schlacht() {
  const bars = SCHLACHT.bars;
  const steps = bars.length * 16;
  const { note, drum, flute, render } = createSynth({ bpm: SCHLACHT.bpm, steps, seed: 82 });
  bars.forEach((bar, b) => {
    const base = b * 16;
    const [root, chord] = bar;
    // bass: march steps on every beat (root, fifth)
    for (let k = 0; k < 4; k++) note(base + k * 4, 3, midi(root + (k % 2 ? 7 : 0)), tri, 0.21, { release: 0.04 });
    // horns: chord on the off-beats
    for (const k of [2, 6, 10, 14]) for (const n of chord) note(base + k, 2, midi(n - 12), pulse(0.25), 0.03, { release: 0.05 });
    // fife (an octave up in the second half) and a lower horn line
    const high = b >= 8;
    melody(base, bar, (pos, len, n) => {
      note(pos, len, midi(n + (high ? 12 : 0)), flute, 0.14, { vibrato: 0.006, attack: 0.015, release: 0.04 });
      note(pos, len, midi(n - 12), saw0, 0.04, { attack: 0.02, release: 0.05 });
    });
    // drums: bass drum on 1 and 3, snare on 2 and 4 with a flam, a roll at the end of every 4th bar
    drum(base, 'kick');
    drum(base + 8, 'kick');
    drum(base + 4, 'snare');
    drum(base + 12, 'snare');
    drum(base + 11, 'rim');
    if (b % 4 === 3) for (let k = 12; k < 16; k++) drum(base + k, 'snare');
    else drum(base + 14, 'rim');
    if (b === 0 || b === 8) drum(base, 'crash');
  });
  return render(0.82);
}

// ---- sounds ------------------------------------------------------------------------------------

let seed = 4711;
const noise = () => ((seed = (seed * 1103515245 + 12345) & 0x7fffffff) / 0x3fffffff) - 1;

function buffer(seconds) {
  return new Float32Array(Math.round(seconds * RATE));
}

function normalize(out, level = 0.9) {
  let peak = 0;
  for (const v of out) peak = Math.max(peak, Math.abs(v));
  return wav(out, level / (peak || 1));
}

/** Wooden click: a short resonant knock (a figure is put down on the board). */
function knock(out, at, f, gain) {
  const start = Math.round(at * RATE);
  let lp = 0;
  for (let i = 0; start + i < out.length && i < 0.08 * RATE; i++) {
    const t = i / RATE;
    lp += (noise() - lp) * 0.35;
    out[start + i] += (Math.sin(2 * Math.PI * f * t) * 0.7 + Math.sin(2 * Math.PI * f * 2.7 * t) * 0.25 + lp * 0.4) * Math.exp(-t * 70) * gain;
  }
}

function klack() {
  const out = buffer(0.1);
  knock(out, 0, 1150, 1);
  return normalize(out, 0.8);
}

function umfallen() {
  // a figure tips over: a scrape, then it clatters down and bounces twice
  const out = buffer(0.55);
  let lp = 0;
  for (let i = 0; i < 0.12 * RATE; i++) {
    lp += (noise() - lp) * 0.1;
    out[i] += lp * 0.25 * (i / (0.12 * RATE));
  }
  knock(out, 0.12, 820, 1);
  knock(out, 0.27, 900, 0.5);
  knock(out, 0.37, 960, 0.25);
  return normalize(out, 0.85);
}

function hieb() {
  // clash of blades: inharmonic metal partials and a dull thud
  const out = buffer(0.42);
  for (let i = 0; i < out.length; i++) {
    const t = i / RATE;
    const metal = [1030, 1580, 2390, 3110].reduce((s, f, k) => s + Math.sin(2 * Math.PI * f * t + k) * Math.exp(-t * (9 + k * 4)), 0);
    const thud = Math.sin(2 * Math.PI * (110 - 60 * t) * t) * Math.exp(-t * 25);
    out[i] = metal * 0.22 + thud * 0.6 + noise() * 0.3 * Math.exp(-t * 60);
  }
  return normalize(out, 0.85);
}

function sehne() {
  // crossbow: the string snaps (falling pitch), the bolt whooshes away
  const out = buffer(0.32);
  let ph = 0;
  let lp = 0;
  for (let i = 0; i < out.length; i++) {
    const t = i / RATE;
    ph += (420 * Math.exp(-t * 9) + 140) / RATE;
    lp += (noise() - lp) * (0.15 + 0.4 * Math.exp(-t * 8));
    out[i] = tri(ph) * 0.5 * Math.exp(-t * 18) + lp * 0.35 * Math.sin(Math.PI * Math.min(1, t / 0.32));
  }
  return normalize(out, 0.8);
}

function knall() {
  // cannon: a sharp crack, a low boom with a falling pitch and a rumbling tail
  const out = buffer(1.3);
  let ph = 0;
  let lp1 = 0;
  let lp2 = 0;
  for (let i = 0; i < out.length; i++) {
    const t = i / RATE;
    const w = noise();
    lp1 += (w - lp1) * 0.08;
    lp2 += (lp1 - lp2) * 0.1;
    ph += (38 + 70 * Math.exp(-t * 14)) / RATE;
    const crack = t < 0.04 ? w * (1 - t / 0.04) : 0;
    out[i] = crack * 0.6 + Math.sin(2 * Math.PI * ph) * 0.8 * Math.exp(-t * 5) + lp2 * 7 * Math.exp(-t * 2.6);
  }
  return normalize(out, 0.92);
}

function trommel() {
  // snare roll getting louder, then one hit
  const len = 0.85;
  const out = buffer(len + 0.25);
  let lp = 0;
  for (let i = 0; i < out.length; i++) {
    const t = i / RATE;
    const w = noise();
    lp += (w - lp) * 0.5;
    let env;
    if (t < len) env = (0.25 + 0.75 * (t / len)) * (0.55 + 0.45 * Math.abs(Math.sin(Math.PI * t * 22)));
    else env = 1.6 * Math.exp(-(t - len) * 18);
    const body = Math.sin(2 * Math.PI * 190 * t) * (t >= len ? Math.exp(-(t - len) * 30) : 0);
    out[i] = (w - lp) * 0.5 * env + body * 0.5;
  }
  return normalize(out, 0.75);
}

function fanfare(notes, bpm, minor) {
  // brass: a pulse wave plus a softer saw, with a final chord
  const steps = notes.reduce((s, [, l]) => s + l, 0) + 4;
  const { note, drum, render } = createSynth({ bpm, steps, seed: minor ? 91 : 92 });
  let pos = 0;
  let last = 0;
  for (const [n, l] of notes) {
    last = pos;
    const ns = Array.isArray(n) ? n : [n];
    for (const m of ns) {
      note(pos, l, midi(m), pulse(0.25), 0.11, { vibrato: 0.006, attack: 0.02, release: 0.08 });
      note(pos, l, midi(m - 12), saw0, 0.05, { attack: 0.02, release: 0.08 });
    }
    pos += l;
  }
  if (!minor) { drum(0, 'snare'); drum(last, 'kick'); drum(last, 'crash'); } else drum(last, 'kick');
  return render(0.8);
}

const sieg = () => fanfare([[67, 1], [72, 1], [76, 1], [79, 3], [76, 1], [79, 4], [[72, 76, 79, 84], 8]], 132, false);
const niederlage = () => fanfare([[67, 2], [63, 2], [62, 2], [60, 3], [59, 1], [[55, 60, 63], 8]], 92, true);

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
  klack,
  umfallen,
  hieb,
  sehne,
  knall,
  trommel,
  sieg,
  niederlage,
  menu_move: () => blip([1175], 0.045, tri, 1),
  menu_select: () => blip([784, 1175], 0.07, pulse(0.5), 1),
  menu_back: () => blip([880, 587], 0.07, pulse(0.5), 1),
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
  console.error('Aufruf: node tools/gen-assets/strategy-sound.js <Vorlagen-Ordner> [--wav] [--ffmpeg <Pfad>]');
  process.exit(1);
}
const fi = args.indexOf('--ffmpeg');
const ffmpeg = fi >= 0 ? args[fi + 1] : process.env.FFMPEG || 'ffmpeg';
const ext = args.includes('--wav') ? '.wav' : '.ogg';
const assets = path.join(dir, 'assets');
fs.mkdirSync(assets, { recursive: true });
for (const [name, fn] of [['titel', titel], ['schlacht', schlacht]]) {
  const data = fn();
  encode(data, path.join(assets, name + ext), ffmpeg);
  console.log(`${name}${ext}: ${((data.length - 44) / 2 / RATE).toFixed(1)} s`);
}
for (const [name, fn] of Object.entries(SOUNDS)) {
  const data = fn();
  fs.writeFileSync(path.join(assets, name + '.wav'), data);
  console.log(`${name}.wav: ${((data.length - 44) / 2 / RATE).toFixed(2)} s`);
}
