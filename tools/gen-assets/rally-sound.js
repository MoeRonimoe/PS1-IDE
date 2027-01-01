// Music and sounds of the rally template HOEHENRAUSCH (Rallye Wolfsgrat, October 1985):
//   assets/titel.ogg      menus: driving synth rock in D major, guitar-like lead over pumping bass
//   assets/ziel.ogg       results and standings: a broad, proud tune in G major
//   assets/motor.wav      the engine, a loop at about 3800/min (the game pitches it with the revs)
//   assets/kies.wav       gravel and snow crunching under the tyres (loop)
//   assets/rutschen.wav   tyres squealing on tarmac (loop)
//   assets/*.wav          piep and los (the start lights), schalten, landung, krach (a hit),
//                         planke (the guard rail), platsch (the ford), pfosten (a post falls),
//                         jubel (spectators), ansage (a new call of the co-driver), zielhupe,
//                         menu_move, menu_select
// The loops are exact multiples of 28 samples (one VAG block), so they run without a click.
//   node tools/gen-assets/rally-sound.js <template-dir> [--wav] [--ffmpeg <path>]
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

const lead = (ph) => pulse(0.3)(ph) * 0.45 + saw0(ph * 1.004) * 0.35 + saw0(ph * 0.996) * 0.2;   // like an overdriven guitar
const brass = (ph) => pulse(0.3)(ph) * 0.45 + saw0(ph) * 0.25 + Math.sin(2 * Math.PI * ph) * 0.3;
const organ = (ph) => Math.sin(2 * Math.PI * ph) * 0.5 + Math.sin(4 * Math.PI * ph) * 0.3 + Math.sin(6 * Math.PI * ph) * 0.2;

// a bar: [root, [chord], melody [[note or null, length in 16ths], ...]]
const TITEL = [
  [38, [50, 54, 57], [[74, 2], [_, 2], [74, 2], [76, 2], [78, 4], [76, 2], [74, 2]]],
  [43, [55, 59, 62], [[79, 6], [78, 2], [76, 8]]],
  [35, [47, 50, 54], [[71, 2], [_, 2], [74, 2], [76, 2], [78, 4], [81, 4]]],
  [45, [57, 61, 64], [[81, 8], [79, 4], [76, 4]]],
  [38, [50, 54, 57], [[74, 2], [_, 2], [74, 2], [76, 2], [78, 4], [81, 2], [83, 2]]],
  [43, [55, 59, 62], [[83, 6], [81, 2], [79, 4], [78, 4]]],
  [40, [52, 55, 59], [[76, 4], [78, 4], [79, 4], [81, 4]]],
  [45, [57, 61, 64], [[81, 12], [_, 4]]],
];
const ZIEL = [
  [43, [55, 59, 62], [[67, 6], [71, 2], [74, 8]]],
  [36, [52, 55, 60], [[72, 4], [71, 4], [69, 8]]],
  [38, [50, 54, 57], [[66, 4], [69, 4], [74, 6], [72, 2]]],
  [43, [55, 59, 62], [[71, 12], [_, 4]]],
  [40, [52, 55, 59], [[71, 6], [74, 2], [79, 8]]],
  [36, [52, 55, 60], [[76, 4], [74, 4], [72, 4], [71, 4]]],
  [38, [50, 54, 57], [[69, 4], [74, 4], [78, 4], [81, 4]]],
  [43, [55, 59, 62], [[79, 12], [_, 4]]],
];
function song(bars, bpm, seed, fn, level = 0.82) {
  const sy = createSynth({ bpm, steps: bars.length * 16 * 2, seed });
  for (let pass = 0; pass < 2; pass++) bars.forEach((bar, b0) => fn(sy, (pass * bars.length + b0) * 16, bar, pass, b0));
  return sy.render(level);
}
function titel() {
  return song(TITEL, 138, 81, ({ note, drum }, base, bar, pass, b0) => {
    const [root, chord] = bar;
    // eighths in the bass like a rock band, power chords on the beat, the lead doubled on pass 2
    for (let k = 0; k < 16; k += 2) note(base + k, 2, midi(root - 12), saw0, 0.09, { release: 0.03 });
    for (const k of [0, 6, 8, 14]) for (const n of [chord[0], chord[0] + 7]) note(base + k, 2, midi(n), brass, 0.018, { release: 0.05 });
    melody(base, bar, (pos, len, n) => {
      note(pos, len, midi(n), lead, 0.045, { vibrato: 0.007, attack: 0.008, release: 0.1 });
      if (pass) note(pos, len, midi(n - 12), lead, 0.02, { release: 0.1 });
    });
    for (const k of [0, 8, 10]) drum(base + k, 'kick');
    for (const k of [4, 12]) drum(base + k, 'snare');
    for (let k = 0; k < 16; k += 2) drum(base + k, 'hat');
    if (b0 === 0 || (pass && b0 === 4)) drum(base, 'crash');
  });
}
function ziel() {
  return song(ZIEL, 104, 82, ({ note, drum }, base, bar, pass, b0) => {
    const [root, chord] = bar;
    // broad: the bass on 1 and 3, organ chords held, the lead like a horn section
    for (const [k, d] of [[0, 0], [8, 7]]) note(base + k, 6, midi(root - 12 + d), tri, 0.15, { release: 0.1 });
    for (const n of chord) note(base, 16, midi(n), organ, 0.02, { attack: 0.06, release: 0.3 });
    melody(base, bar, (pos, len, n) => {
      note(pos, len, midi(n), brass, 0.042, { vibrato: 0.005, attack: 0.02, release: 0.14 });
      if (pass) note(pos, len, midi(n + 12), bell, 0.012, { release: 0.2 });
    });
    for (const k of [0, 8]) drum(base + k, 'kick');
    for (const k of [4, 12]) drum(base + k, pass ? 'snare' : 'rim');
    if (b0 % 4 === 0) drum(base, 'crash');
  });
}

// ---- sounds ------------------------------------------------------------------------------------

let seed = 1985;
const noise = () => ((seed = (seed * 1103515245 + 12345) & 0x7fffffff) / 0x3fffffff) - 1;
const buffer = (seconds) => new Float32Array(Math.round(seconds * RATE));
const blocks = (n) => new Float32Array(n * 28);                 // a loop of n VAG blocks
function normalize(out, level = 0.9) {
  let peak = 0;
  for (const v of out) peak = Math.max(peak, Math.abs(v));
  return wav(out, level / (peak || 1));
}
const env = (attack, decay) => (t) => Math.min(1, t / attack) * Math.exp(-Math.max(0, t - attack) * decay);
const swell = (len) => (t) => Math.sin(Math.PI * Math.min(1, t / len));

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

/** the engine: a four-cylinder at the firing frequency with a rough exhaust, exactly 28 periods */
function motor() {
  const period = 174;                                  // 22050 / 174 = 126.7 Hz = 3800/min, 4 cylinders
  const out = blocks(period);                          // 174 * 28 samples = 28 periods
  let lp = 0, lp2 = 0;
  const f = 1 / period;
  // noise that repeats with the loop (it is a loop) but changes from period to period
  for (let i = 0; i < out.length; i++) {
    const ph = i * f, cyl = Math.floor(ph) % 4;
    const fire = Math.exp(-(ph % 1) * 5.5) * (1 + [0.12, -0.08, 0.05, -0.1][cyl]);     // four slightly different bangs
    const body = Math.sin(2 * Math.PI * ph) * 0.5 + Math.sin(4 * Math.PI * ph + 0.4) * 0.3 + Math.sin(2 * Math.PI * ph * 0.5) * 0.25;
    lp += (noise() - lp) * 0.22;
    lp2 += (lp - lp2) * 0.3;
    out[i] = fire * 0.9 + body * 0.45 + lp2 * 0.6 * (0.4 + fire);
  }
  // a gentle low-pass for warmth
  let s = out[out.length - 1];
  for (let pass = 0; pass < 2; pass++) for (let i = 0; i < out.length; i++) { s += (out[i] - s) * 0.45; out[i] = s; }
  return normalize(out, 0.8);
}

/** gravel crunch: rustling noise and single stones, 0.5 s loop */
function kies() {
  const out = blocks(394);
  let lp = 0, hp = 0;
  for (let i = 0; i < out.length; i++) {
    lp += (noise() - lp) * 0.5;
    hp = lp - hp * 0.2;
    out[i] = hp * (0.35 + 0.25 * Math.sin(i / out.length * Math.PI * 14) ** 2);
  }
  for (let k = 0; k < 90; k++) {                        // stones hitting the floor pan
    const at = Math.floor(((noise() + 1) / 2) * (out.length - 300)), f = 900 + ((noise() + 1) / 2) * 2400, g = 0.3 + ((noise() + 1) / 2) * 0.6;
    for (let j = 0; j < 260; j++) out[at + j] += Math.sin(2 * Math.PI * f * j / RATE) * Math.exp(-j / 45) * g;
  }
  return normalize(out, 0.75);
}

/** tyre squeal: a wavering tone with rubber noise, 0.4 s loop (whole periods of the waver) */
function rutschen() {
  const out = blocks(315);
  let ph = 0, lp = 0;
  for (let i = 0; i < out.length; i++) {
    const t = i / out.length;
    const f = 980 + 60 * Math.sin(2 * Math.PI * t * 3) + 25 * Math.sin(2 * Math.PI * t * 11);
    ph += f / RATE;
    lp += (noise() - lp) * 0.6;
    out[i] = (Math.sin(2 * Math.PI * ph) * 0.6 + pulse(0.5)(ph * 2) * 0.12 + lp * 0.35) * (0.8 + 0.2 * Math.sin(2 * Math.PI * t * 5));
  }
  return normalize(out, 0.7);
}

function krach() {
  // crash: crunching sheet metal and a deep bang
  const out = buffer(0.7);
  mixIn(out, thud(0.5, 110, 40, 7, 1.2, 1), 0, 0.9);
  mixIn(out, metal(0.6, [[310, 0.4, 9], [540, 0.3, 11], [870, 0.25, 14], [1460, 0.15, 18]], 1, 0.6), 0.01, 0.6);
  mixIn(out, whoosh(0.5, () => 0.7, env(0.002, 9), 1), 0, 0.5);
  return normalize(out, 0.9);
}
function planke() {
  // the car touches the guard rail: a metallic clang, then scraping
  const out = buffer(0.55);
  mixIn(out, metal(0.5, [[420, 0.5, 7], [1130, 0.4, 9], [2050, 0.25, 12]], 1, 0.5), 0, 0.7);
  mixIn(out, whoosh(0.5, () => 0.9, (t) => Math.exp(-t * 5) * (0.6 + 0.4 * Math.sin(t * 240)), 1), 0.03, 0.5);
  return normalize(out, 0.8);
}
function platsch() {
  const out = buffer(0.75);
  mixIn(out, whoosh(0.7, (t) => 0.5 - t * 0.5, (t) => Math.min(1, t / 0.02) * Math.exp(-t * 4.5), 1), 0, 0.9);
  for (let k = 0; k < 40; k++) {                        // drops falling back
    const at = Math.floor((0.1 + ((noise() + 1) / 2) * 0.55) * RATE), f = 700 + ((noise() + 1) / 2) * 1500;
    for (let j = 0; j < 500 && at + j < out.length; j++) out[at + j] += Math.sin(2 * Math.PI * (f + j * 2) * j / RATE) * Math.exp(-j / 90) * 0.16;
  }
  return normalize(out, 0.8);
}
function jubel() {
  // spectators cheer: many rough voices, a few whistles
  const out = buffer(1.4);
  for (let v = 0; v < 14; v++) {
    const f0 = 180 + ((noise() + 1) / 2) * 260, at = ((noise() + 1) / 2) * 0.25;
    let ph = 0, a = 0, b = 0;
    const c = 2 * Math.sin(Math.PI * (700 + v * 60) / RATE);
    for (let i = 0; i < 1.1 * RATE; i++) {
      const t = i / RATE, j = Math.round(at * RATE) + i;
      if (j >= out.length) break;
      ph += (f0 * (1 + 0.15 * Math.sin(t * (5 + v)))) / RATE;
      const src = pulse(0.2)(ph) + noise() * 0.6;
      a += c * b; b += c * (src - a - b * 0.5);
      out[j] += b * 0.12 * Math.sin(Math.PI * Math.min(1, t / 1.1));
    }
  }
  for (const at of [0.2, 0.55]) {
    let ph = 0;
    for (let i = 0; i < 0.3 * RATE; i++) {
      const t = i / RATE, j = Math.round(at * RATE) + i;
      ph += (2400 + 500 * Math.sin(t * 30)) / RATE;
      out[j] += Math.sin(2 * Math.PI * ph) * 0.12 * Math.sin(Math.PI * t / 0.3);
    }
  }
  return normalize(out, 0.7);
}
function zielhupe() {
  // the air horn at the finish
  const out = buffer(1.0);
  let p1 = 0, p2 = 0, p3 = 0;
  for (let i = 0; i < 0.9 * RATE; i++) {
    const t = i / RATE;
    p1 += 311 / RATE; p2 += 392 / RATE; p3 += 466 / RATE;
    out[i] = (saw0(p1) + saw0(p2) + saw0(p3) * 0.8) * 0.3 * Math.min(1, t / 0.02) * Math.min(1, (0.9 - t) / 0.08);
  }
  let s = 0;
  for (let i = 0; i < out.length; i++) { s += (out[i] - s) * 0.35; out[i] = s; }
  return normalize(out, 0.7);
}

const SOUNDS = {
  motor,
  kies,
  rutschen,
  piep: () => notes([[880, 0, 0.18]], pulse(0.5), 0.5),
  los: () => notes([[1760, 0, 0.5]], pulse(0.5), 0.5),
  schalten: () => {
    const out = buffer(0.09);
    mixIn(out, thud(0.08, 260, 120, 40, 0.5, 1), 0, 0.6);
    mixIn(out, metal(0.03, [[2600, 0.3, 120]], 1, 0.6), 0, 0.4);
    return normalize(out, 0.5);
  },
  landung: () => thud(0.4, 120, 45, 9, 0.9, 0.9),
  krach,
  planke,
  platsch,
  pfosten: () => {
    const out = buffer(0.25);
    mixIn(out, thud(0.2, 420, 220, 22, 0.5, 1), 0, 0.7);
    mixIn(out, whoosh(0.2, () => 0.5, env(0.005, 14), 1), 0.03, 0.4);
    return normalize(out, 0.7);
  },
  jubel,
  ansage: () => notes([[1175, 0, 0.05], [1568, 0.06, 0.07]], tri, 1),
  zielhupe,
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
  console.error('Aufruf: node tools/gen-assets/rally-sound.js <Vorlagen-Ordner> [--wav] [--ffmpeg <Pfad>]');
  process.exit(1);
}
const fi = args.indexOf('--ffmpeg');
const ffmpeg = fi >= 0 ? args[fi + 1] : process.env.FFMPEG || 'ffmpeg';
const ext = args.includes('--wav') ? '.wav' : '.ogg';
const assets = path.join(dir, 'assets');
fs.mkdirSync(assets, { recursive: true });
for (const [name, fn] of [['titel', titel], ['ziel', ziel]]) {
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
