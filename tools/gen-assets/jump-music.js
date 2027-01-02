// Music of the Jump'n'Run template NACHTLICHT as a SoundFont and MIDI files:
//   node tools/gen-assets/jump-music.js resources/templates/psyq-jumpnrun [--check]
// writes assets/band.sf2 (instruments synthesized here) and the songs titel, gassen, daecher,
// uhrturm, geschafft, vorbei and ende (.mid). The IDE turns them into SPU samples and compact
// note lists (asset types "SoundFont (SF2)" and "MIDI"), ps1lib/seq plays them on the SPU.
// --check converts everything like the IDE and prints the sizes and the number of voices.
//
// Instruments (bank 0): 0 Spieluhr, 1 Celesta, 2 Pizzicato, 3 Floete, 4 Streicher, 5 Turmglocke,
// 6 Horn. Bank 128 (MIDI channel 10): 36 kick, 37 rim, 38 snare, 42/46 closed/open hat (they
// cut each other off), 45/48 toms, 49 crash, 76/77 wood blocks (the clock), 81 triangle.
// The looped instruments keep every partial on a multiple of rate / loop length, so the loop
// joins without a click; vibrato is baked into the loop (one whole cycle per loop).
'use strict';
const fs = require('fs');
const path = require('path');
const { writeSf2, writeMidi } = require('./sf2write');

const R = 22050;
const TAU = 2 * Math.PI;
const hz = (n) => 440 * Math.pow(2, (n - 69) / 12);
let seed = 20240611;
const noise = () => ((seed = (seed * 1103515245 + 12345) & 0x7fffffff) / 0x3fffffff) - 1;

function normalize(buf, peak) {
  let m = 0;
  for (const v of buf) m = Math.max(m, Math.abs(v));
  const out = new Int16Array(buf.length);
  for (let i = 0; i < buf.length; i++) out[i] = Math.round((buf[i] / (m || 1)) * peak * 32767);
  return out;
}

function rootOf(f) {
  const exact = 69 + 12 * Math.log2(f / 440);
  const root = Math.round(exact);
  return { root, correction: Math.round((root - exact) * 100) };
}

/**
 * A looped tone. partials: [harmonic ratio, amplitude, decay in s (0 = steady)]. The attack part
 * (attack s) lets the decaying partials fade; from the loop start on they stay as they are.
 * vibrato: [depth as a fraction of the frequency, s until it is full]; the loop is then one
 * vibrato cycle long (loopSec = 1 / rate of the vibrato).
 */
function looped({ note, partials, attack = 0.06, loopSec = 0.1, click = 0, clickDecay = 0.004, vibrato = null, peak = 0.9 }) {
  const L = Math.max(28, Math.round((loopSec * R) / 28) * 28);
  const k = Math.max(1, Math.round((hz(note) * L) / R));
  const f0 = (k * R) / L;
  const A = Math.max(28, Math.round((attack * R) / 28) * 28);
  const fv = R / L; // vibrato rate: one cycle per loop
  const buf = new Float64Array(A + L);
  const parts = partials.map(([h, a, d]) => ({ n: Math.max(1, Math.round(h * k)), a, d }));
  for (let i = 0; i < A + L; i++) {
    const t = Math.min(i, A) / R;
    // vibrato: phase deviation beta * sin(2 pi fv t), with beta = depth * f / fv (constant in the loop)
    const depth = vibrato ? vibrato[0] * Math.min(1, t / vibrato[1]) : 0;
    const dev = depth ? ((depth * f0) / fv) * Math.sin((TAU * fv * i) / R) : 0;
    let s = 0;
    for (const p of parts) {
      const amp = p.d ? p.a * Math.exp(-t / p.d) : p.a;
      s += amp * Math.sin((TAU * p.n * i) / L + (p.n / k) * dev * TAU);
    }
    if (click && i < A) s += click * noise() * Math.exp(-i / R / clickDecay);
    buf[i] = s;
  }
  return { pcm: normalize(buf, peak), loop: [A, A + L], ...rootOf(f0) };
}

/** A one-shot: fn(t) -> value, length in s, faded out at the end. */
function oneShot(len, fn, peak = 0.9, fadeOut = 0.02) {
  const n = Math.round(len * R);
  const buf = new Float64Array(n);
  for (let i = 0; i < n; i++) {
    const t = i / R;
    buf[i] = fn(t, i) * Math.min(1, (len - t) / fadeOut);
  }
  return normalize(buf, peak);
}

/** Sine sweep (kick, toms): frequency from f1 to f2 with time constant tf, level decay. */
function sweep(f1, f2, tf, decay, len, clickAmt = 0) {
  let ph = 0;
  return oneShot(len, (t) => {
    const f = f2 + (f1 - f2) * Math.exp(-t / tf);
    ph += (TAU * f) / R;
    return Math.sin(ph) * Math.exp(-t / decay) + clickAmt * noise() * Math.exp(-t / 0.003);
  });
}

/** Noise through a simple high pass (one pole), level decay. */
function hiss(cut, decay, len, peak = 0.8, ring = null) {
  const a = Math.exp((-TAU * cut) / R);
  let prev = 0, y = 0;
  return oneShot(len, (t) => {
    const x = noise();
    y = a * (y + x - prev);
    prev = x;
    let s = y;
    if (ring) for (const [f, amt] of ring) s += amt * Math.sin(TAU * f * t) * (0.6 + 0.4 * noise());
    return s * Math.exp(-t / decay);
  }, peak);
}

// ---- the instruments -------------------------------------------------------------------------

function instruments() {
  const S = [];   // samples
  const I = [];   // instruments
  const add = (name, sample, zones) => {
    const si = S.length;
    S.push({ name, rate: R, ...sample });
    return zones.map((z) => ({ sample: si, ...z }));
  };
  const inst = (name, zones) => { I.push({ name, zones }); return I.length - 1; };

  // 0 music box: a tine with its strong inharmonic overtone, a metallic click
  inst('Spieluhr', add('spieluhr', looped({ note: 84, loopSec: 0.1, attack: 0.08, click: 0.25,
    partials: [[1, 1, 0], [2, 0.12, 0.2], [6.27, 0.45, 0.05], [3.01, 0.06, 0.1]] }),
  [{ loop: true, attack: 0, decay: 1.6, sustain: 100, release: 0.45 }]));
  // 1 celesta: soft hammer, octave partials
  inst('Celesta', add('celesta', looped({ note: 72, loopSec: 0.1, attack: 0.08, click: 0.12,
    partials: [[1, 1, 0], [2, 0.3, 0.25], [4, 0.14, 0.12], [3, 0.05, 0]] }),
  [{ loop: true, attack: 0.002, decay: 1.4, sustain: 100, release: 0.3 }]));
  // 2 pizzicato strings: a plucked saw whose highs die away fast
  inst('Pizzicato', add('pizzicato', looped({ note: 48, loopSec: 0.1, attack: 0.1, click: 0.3, clickDecay: 0.006,
    partials: Array.from({ length: 14 }, (_, i) => [i + 1, 1 / (i + 1), i ? 0.12 / (i + 1) : 0]) }),
  [{ loop: true, attack: 0.002, decay: 0.45, sustain: 100, release: 0.12 }]));
  // 3 flute: nearly a sine with a breathy start and a gentle delayed vibrato
  inst('Floete', add('floete', looped({ note: 79, loopSec: 1 / 5.2, attack: 0.1, click: 0.08, clickDecay: 0.05,
    partials: [[1, 1, 0], [2, 0.2, 0], [3, 0.08, 0], [4, 0.03, 0]], vibrato: [0.005, 0.1] }),
  [{ loop: true, attack: 0.04, decay: 1, sustain: 1, release: 0.14 }]));
  // 4 strings: two detuned saws that beat twice a second
  {
    const L = 394 * 28;
    const k = Math.round((hz(57) * L) / R);
    const A = 28 * 4;
    const buf = new Float64Array(A + L);
    for (let i = 0; i < A + L; i++) {
      let s = 0;
      for (let h = 1; h <= 16; h++) {
        const a = 1 / Math.pow(h, 1.35);
        s += a * Math.sin((TAU * h * k * i) / L) + a * Math.sin((TAU * h * (k + 1) * i) / L + h);
      }
      buf[i] = s;
    }
    inst('Streicher', add('streicher', { pcm: normalize(buf, 0.85), loop: [A, A + L], ...rootOf(((k + 0.5) * R) / L) },
      [{ loop: true, attack: 0.22, decay: 1, sustain: 0, release: 0.5 }]));
  }
  // 5 tower bell: the partials of a cast bell (hum, prime, minor third, fifth, nominal ...)
  {
    const f = hz(60);
    const partials = [[0.5, 0.5, 2.4], [1, 0.8, 1.6], [1.19, 0.5, 1.1], [1.5, 0.3, 0.8], [2, 0.7, 1.0], [2.52, 0.25, 0.5], [3.01, 0.2, 0.35], [4.2, 0.12, 0.2]];
    const pcm = oneShot(1.8, (t) => partials.reduce((s, [h, a, d]) => s + a * Math.exp(-t / d) * Math.sin(TAU * f * h * t), 0) + 0.15 * noise() * Math.exp(-t / 0.004), 0.9, 0.3);
    inst('Turmglocke', add('turmglocke', { pcm, root: 60 }, [{ attack: 0, decay: 6, sustain: 0, release: 0.6 }]));
  }
  // 6 horn: warm and round, a little vibrato
  inst('Horn', add('horn', looped({ note: 57, loopSec: 1 / 4.8, attack: 0.1, click: 0.02,
    partials: Array.from({ length: 10 }, (_, i) => [i + 1, 1 / Math.pow(i + 1, 1.8), 0]), vibrato: [0.004, 0.15] }),
  [{ loop: true, attack: 0.05, decay: 1, sustain: 0, release: 0.18 }]));

  // drum kit
  const kit = [];
  const drum = (key, name, pcm, zone = {}) => kit.push(...add(name, { pcm, root: key }, [{ key: [key, key], root: key, attack: 0, decay: 6, sustain: 0, release: 0.08, ...zone }]));
  drum(36, 'kick', sweep(140, 46, 0.03, 0.16, 0.36, 0.4));
  drum(37, 'rim', oneShot(0.07, (t) => (Math.sin(TAU * 1650 * t) * 0.7 + Math.sin(TAU * 920 * t) * 0.5 + noise() * 0.4) * Math.exp(-t / 0.012)));
  {
    const body = sweep(230, 170, 0.02, 0.06, 0.26);
    const sn = hiss(1200, 0.08, 0.26, 0.9);
    drum(38, 'snare', Int16Array.from(sn, (v, i) => Math.max(-32767, Math.min(32767, v * 0.75 + body[i] * 0.55))));
  }
  drum(42, 'hat', hiss(6500, 0.018, 0.06, 0.6, [[7800, 0.2], [10400, 0.15]]), { exclusive: 1 });
  drum(46, 'hat_offen', hiss(6000, 0.16, 0.42, 0.6, [[7800, 0.2], [10400, 0.15]]), { exclusive: 1, release: 0.1 });
  drum(45, 'tom_tief', sweep(150, 92, 0.05, 0.14, 0.32, 0.15));
  drum(48, 'tom_hoch', sweep(220, 140, 0.05, 0.12, 0.28, 0.15));
  drum(49, 'becken', hiss(3500, 0.35, 0.95, 0.7, [[4230, 0.25], [5870, 0.2], [7310, 0.15]]), { release: 0.3 });
  drum(76, 'holz_hoch', oneShot(0.09, (t) => (Math.sin(TAU * 1180 * t) + 0.3 * Math.sin(TAU * 2950 * t)) * Math.exp(-t / 0.018) + 0.2 * noise() * Math.exp(-t / 0.002)));
  drum(77, 'holz_tief', oneShot(0.09, (t) => (Math.sin(TAU * 820 * t) + 0.3 * Math.sin(TAU * 2110 * t)) * Math.exp(-t / 0.02) + 0.2 * noise() * Math.exp(-t / 0.002)));
  drum(81, 'triangel', oneShot(0.7, (t) => (Math.sin(TAU * 3520 * t) + 0.4 * Math.sin(TAU * 5650 * t) + 0.25 * Math.sin(TAU * 8170 * t)) * Math.exp(-t / 0.22), 0.6, 0.1), { release: 0.3 });
  const kitIdx = inst('Schlagzeug', kit);

  const names = ['Spieluhr', 'Celesta', 'Pizzicato', 'Floete', 'Streicher', 'Turmglocke', 'Horn'];
  const presets = names.map((name, program) => ({ name, program, instrument: program }));
  presets.push({ name: 'Schlagzeug', bank: 128, program: 0, instrument: kitIdx });
  return { name: 'NACHTLICHT', samples: S, instruments: I, presets };
}

// ---- songs -----------------------------------------------------------------------------------

const PRG = { box: 0, cel: 1, pizz: 2, flute: 3, str: 4, bell: 5, horn: 6 };
const Q = 96;           // ticks per quarter
const X = Q / 4;        // one 16th

/** Collects the notes of one song: tracks by channel, positions in 16ths. gain scales the
    loudness of all tracks (measured with a simulated SPU: peaks stay below 24000 of 32767). */
function createSong({ bpm, barLen = 16, gain = 1 }) {
  const tracks = new Map();
  const markers = [];
  const track = (ch, program, volume = 100, pan = 64) => {
    if (!tracks.has(ch)) tracks.set(ch, { channel: ch, program: ch === 9 ? undefined : program, volume: Math.min(127, Math.round(volume * Math.sqrt(gain))), pan, events: [] });
    return tracks.get(ch);
  };
  const note = (ch, pos, len, key, vel) => {
    if (!key) return;
    const t = tracks.get(ch);
    t.events.push([Math.round(pos * X), 'on', key, vel], [Math.round((pos + len) * X) - 2, 'off', key]);
  };
  const line = (ch, pos, notes, vel, shift = 0) => {
    for (const [k, len] of notes) { if (k) note(ch, pos, len * 0.95, k + shift, vel); pos += len; }
  };
  const chord = (ch, pos, len, keys, vel) => keys.forEach((k) => note(ch, pos, len, k, vel));
  const hit = (pos, key, vel) => note(9, pos, 1, key, vel);
  const mark = (pos, text) => markers.push([Math.round(pos * X), text]);
  const midi = (endPos) => writeMidi({ ppq: Q, bpm, markers, tracks: [...tracks.values()], end: Math.round(endPos * X) });
  return { track, note, line, chord, hit, mark, midi, barLen };
}

const LATERNE_CHORDS = [
  [41, [65, 69, 72, 77]], [38, [62, 65, 69, 74]], [46, [62, 65, 70, 74]], [48, [64, 67, 72, 76]],
  [41, [65, 69, 72, 77]], [45, [64, 69, 72, 76]], [43, [62, 67, 70, 74]], [48, [64, 67, 70, 76]],
];
const LATERNE_MELODY = [
  [[77, 2], [76, 2], [77, 2], [81, 4], [79, 2], [77, 4]],
  [[74, 6], [72, 2], [74, 4], [77, 4]],
  [[74, 2], [72, 2], [70, 2], [74, 4], [77, 2], [79, 4]],
  [[79, 6], [77, 2], [76, 8]],
  [[77, 2], [76, 2], [77, 2], [81, 4], [84, 2], [81, 4]],
  [[81, 4], [79, 2], [76, 2], [72, 4], [76, 4]],
  [[74, 4], [77, 2], [79, 2], [82, 4], [79, 4]],
  [[76, 4], [79, 4], [77, 8]],
];
// Gassen, part B: Bb C Am Dm | Gm C F C7, the flute answers
const GASSEN_B_CHORDS = [
  [46, [62, 65, 70, 74]], [48, [64, 67, 72, 76]], [45, [64, 69, 72, 76]], [38, [62, 65, 69, 74]],
  [43, [62, 67, 70, 74]], [48, [64, 67, 72, 76]], [41, [65, 69, 72, 77]], [48, [64, 67, 70, 76]],
];
const GASSEN_B = [
  [[74, 4], [77, 4], [82, 6], [81, 2]],
  [[79, 4], [76, 4], [72, 8]],
  [[76, 4], [72, 2], [76, 2], [81, 6], [79, 2]],
  [[77, 12], [0, 4]],
  [[74, 2], [77, 2], [79, 4], [82, 4], [79, 4]],
  [[76, 2], [79, 2], [84, 4], [82, 4], [79, 4]],
  [[81, 6], [79, 2], [77, 4], [72, 4]],
  [[79, 4], [76, 4], [72, 4], [76, 4]],
];
// Daecher: D minor, wind over the roofs
const DAECHER_CHORDS = [
  [38, [62, 65, 69, 74]], [46, [62, 65, 70, 74]], [41, [65, 69, 72, 77]], [48, [64, 67, 72, 76]],
  [38, [62, 65, 69, 74]], [46, [62, 65, 70, 74]], [43, [62, 67, 70, 74]], [45, [61, 64, 69, 73]],
];
const DAECHER_A = [
  [[74, 6], [76, 2], [77, 4], [81, 4]],
  [[82, 6], [81, 2], [79, 4], [77, 4]],
  [[77, 4], [76, 2], [77, 2], [81, 4], [84, 4]],
  [[79, 12], [0, 4]],
  [[74, 4], [77, 4], [81, 4], [86, 4]],
  [[86, 6], [84, 2], [82, 4], [81, 4]],
  [[79, 4], [82, 4], [81, 2], [79, 2], [77, 2], [79, 2]],
  [[81, 8], [73, 4], [76, 4]],
];
const DAECHER_B = [
  [[81, 2], [77, 2], [74, 2], [77, 2], [81, 4], [86, 4]],
  [[86, 2], [84, 2], [82, 4], [77, 4], [74, 4]],
  [[72, 2], [77, 2], [81, 2], [84, 2], [86, 4], [84, 4]],
  [[84, 6], [79, 2], [76, 8]],
  [[77, 2], [76, 2], [74, 4], [81, 4], [77, 4]],
  [[82, 4], [81, 2], [79, 2], [77, 4], [74, 4]],
  [[79, 6], [82, 2], [86, 4], [84, 4]],
  [[85, 8], [81, 4], [76, 4]],
];
// Uhrturm: A minor, the clock ticks, the bell strikes
const UHR_CHORDS = [
  [45, [64, 69, 72, 76]], [41, [65, 69, 72, 77]], [43, [62, 67, 71, 74]], [40, [64, 68, 71, 76]],
  [45, [64, 69, 72, 76]], [38, [62, 65, 69, 74]], [40, [64, 68, 71, 76]], [45, [64, 69, 72, 76]],
];
const UHR_A = [
  [[69, 4], [72, 4], [76, 6], [74, 2]],
  [[72, 4], [69, 4], [65, 8]],
  [[67, 4], [71, 4], [74, 4], [79, 4]],
  [[76, 8], [74, 4], [71, 4]],
  [[72, 4], [71, 2], [72, 2], [76, 4], [81, 4]],
  [[77, 6], [76, 2], [74, 4], [72, 4]],
  [[71, 4], [68, 4], [71, 4], [74, 4]],
  [[69, 12], [0, 4]],
];
const UHR_B = [
  [[81, 2], [84, 2], [88, 4], [86, 2], [84, 2], [83, 4]],
  [[81, 4], [77, 4], [72, 4], [77, 4]],
  [[79, 2], [83, 2], [86, 4], [91, 4], [86, 4]],
  [[88, 6], [86, 2], [83, 4], [80, 4]],
  [[81, 4], [84, 4], [88, 4], [93, 4]],
  [[89, 6], [88, 2], [86, 4], [84, 4]],
  [[83, 4], [80, 4], [83, 2], [86, 2], [88, 4]],
  [[81, 12], [0, 4]],
];

const ARP = [0, 2, 1, 3, 2, 1, 3, 2];

function titel() {
  // calm: the music box plays the lantern tune, strings hold the chords
  const s = createSong({ bpm: 92, gain: 1.3 });
  s.track(0, PRG.box, 110, 58); s.track(1, PRG.cel, 70, 76); s.track(2, PRG.pizz, 96); s.track(3, PRG.str, 70); s.track(9, 0, 80);
  for (let bar = 0; bar < 8; bar++) {
    const p = bar * 16;
    const [root, arp] = LATERNE_CHORDS[bar];
    s.line(0, p, LATERNE_MELODY[bar], 100);
    s.chord(3, p, 16, arp.slice(0, 3).map((n) => n - 12), 60);
    s.note(2, p, 3, root, 90);
    s.note(2, p + 8, 3, root + 7, 80);
    for (let k = 0; k < 4; k++) s.note(1, p + 2 + k * 4, 2, arp[ARP[k * 2]] + 12, 46);
    if (bar % 4 === 0) s.hit(p, 81, 60);
  }
  return s.midi(8 * 16);
}

function gassenBar(s, p, chord, melody, partB) {
  const [root, arp] = chord;
  // pizzicato oom-pah: root and fifth, the strings answer on the off-beats very softly
  [[0, 0], [4, 7], [8, 12], [12, 7]].forEach(([k, iv]) => s.note(2, p + k, 2, root + iv, 96));
  for (const k of [2, 6, 10, 14]) s.chord(3, p + k, 1.5, arp.slice(0, 3).map((n) => n - 12), 34);
  // music box 8ths two octaves up
  for (let k = 0; k < 8; k++) s.note(1, p + k * 2, 1, arp[ARP[k]] + 12, 52);
  if (melody) s.line(0, p, melody, 104);
  // light drums
  for (let k = 0; k < 16; k++) {
    if (k === 0 || k === 8) s.hit(p + k, 36, 100);
    if (k === 4 || k === 12) s.hit(p + k, partB ? 38 : 37, partB ? 70 : 84);
    if (k % 4 === 2) s.hit(p + k, partB && k === 14 ? 46 : 42, 58);
  }
}

function gassen() {
  const s = createSong({ bpm: 144, gain: 0.85 });
  s.track(0, PRG.cel, 110, 60); s.track(1, PRG.box, 80, 80); s.track(2, PRG.pizz, 104); s.track(3, PRG.str, 80); s.track(4, PRG.flute, 100, 66); s.track(9, 0, 92);
  // intro: two bars without a tune
  gassenBar(s, 0, LATERNE_CHORDS[0], null);
  gassenBar(s, 16, LATERNE_CHORDS[7], null);
  s.mark(32, 'loopStart');
  s.hit(32, 49, 70);
  for (let bar = 0; bar < 8; bar++) gassenBar(s, 32 + bar * 16, LATERNE_CHORDS[bar], LATERNE_MELODY[bar]);
  s.mark(160, 'Teil B');
  s.hit(160, 49, 64);
  for (let bar = 0; bar < 8; bar++) {
    const p = 160 + bar * 16;
    gassenBar(s, p, GASSEN_B_CHORDS[bar], null, true);
    s.line(4, p, GASSEN_B[bar], 100);
    // the celesta echoes the last note of the flute an octave up, one beat later
    if (bar % 2 === 1) s.note(0, p + 12, 4, GASSEN_B[bar][GASSEN_B[bar].length - 1][0] + 12, 60);
  }
  s.mark(288, 'loopEnd');
  return s.midi(288);
}

function daecher() {
  const s = createSong({ bpm: 132, gain: 0.8 });
  s.track(0, PRG.flute, 108, 60); s.track(1, PRG.box, 72, 84); s.track(2, PRG.pizz, 108); s.track(3, PRG.str, 92); s.track(4, PRG.cel, 80, 44); s.track(9, 0, 96);
  const bar = (p, chord, melody, second) => {
    const [root, arp] = chord;
    s.chord(3, p, 16, [arp[0] - 12, arp[1] - 12, arp[2] - 12], 56);
    [0, 0, 12, 0, 7, 0, 12, 7].forEach((iv, k) => s.note(2, p + k * 2, 1.6, root + iv, k % 2 ? 76 : 98));
    if (melody) s.line(0, p, melody, 100);
    // music box: a rising figure on beat 4, with the celesta in the second pass
    [0, 1, 2, 3].forEach((i) => s.note(1, p + 12 + i, 1, arp[i] + 12, 50));
    if (second) [0, 2, 1, 3].forEach((i, k) => s.note(4, p + 4 + k * 2, 1, arp[i] + 24, 42));
    for (let k = 0; k < 16; k++) {
      if (k === 0 || k === 6 || k === 8) s.hit(p + k, 36, k === 6 ? 80 : 104);
      if (k === 4 || k === 12) s.hit(p + k, 38, 88);
      if (k % 2 === 0 && k !== 14) s.hit(p + k, 42, k % 4 ? 50 : 64);
      if (k === 14) s.hit(p + k, 46, 56);
    }
  };
  // intro: strings and hats
  s.chord(3, 0, 16, [50, 53, 57], 52);
  for (let k = 0; k < 16; k += 2) s.hit(k, 42, 44 + k * 2);
  s.hit(12, 45, 70); s.hit(14, 48, 76);
  s.mark(16, 'loopStart');
  s.hit(16, 49, 76);
  for (let b = 0; b < 8; b++) bar(16 + b * 16, DAECHER_CHORDS[b], DAECHER_A[b], false);
  s.mark(144, 'Teil B');
  s.hit(144, 49, 70);
  for (let b = 0; b < 8; b++) bar(144 + b * 16, DAECHER_CHORDS[b], DAECHER_B[b], true);
  s.mark(272, 'loopEnd');
  return s.midi(272);
}

function uhrturm() {
  const s = createSong({ bpm: 152, gain: 0.7 });
  s.track(0, PRG.horn, 112, 56); s.track(1, PRG.box, 76, 88); s.track(2, PRG.pizz, 110); s.track(3, PRG.str, 88); s.track(4, PRG.bell, 100, 40); s.track(5, PRG.cel, 92, 72); s.track(9, 0, 96);
  const tick = (p) => { for (let k = 0; k < 4; k++) s.hit(p + k * 4, k % 2 ? 77 : 76, k % 2 ? 66 : 76); };
  const bell = (p, key) => { s.note(4, p, 12, key, 110); s.mark(p, 'Glocke'); };
  const bar = (p, chord, lead, second, n) => {
    const [root, arp] = chord;
    tick(p);
    s.chord(3, p, 16, arp.slice(0, 3).map((k) => k - 12), second ? 62 : 52);
    for (let k = 0; k < 8; k++) s.note(2, p + k * 2, 1.5, root + (k === 7 ? 7 : k === 4 ? 12 : 0), k % 2 ? 80 : 100);
    if (lead) s.line(second ? 5 : 0, p, lead, 104);
    if (second) s.line(1, p, lead, 50, 12);
    else for (let k = 0; k < 4; k++) s.note(1, p + 2 + k * 4, 1, arp[ARP[k]] + 24, 44);
    s.hit(p, 36, 104);
    s.hit(p + 8, 38, 84);
    if (second) { s.hit(p + 6, 36, 80); s.hit(p + 14, 38, 60); }
    if (n % 8 === 7) { s.hit(p + 12, 48, 80); s.hit(p + 13, 48, 70); s.hit(p + 14, 45, 84); s.hit(p + 15, 45, 76); }
  };
  // intro: the clock alone, then the bell
  tick(0); tick(16);
  bell(0, 57);
  s.mark(32, 'loopStart');
  s.hit(32, 49, 80);
  for (let b = 0; b < 8; b++) {
    if (b % 4 === 0) bell(32 + b * 16, b ? 52 : 57);
    bar(32 + b * 16, UHR_CHORDS[b], UHR_A[b], false, b);
  }
  s.mark(160, 'Teil B');
  s.hit(160, 49, 84);
  for (let b = 0; b < 8; b++) {
    if (b % 4 === 0) bell(160 + b * 16, b ? 52 : 57);
    bar(160 + b * 16, UHR_CHORDS[b], UHR_B[b], true, b);
  }
  s.mark(288, 'loopEnd');
  return s.midi(288);
}

function geschafft() {
  // level cleared: a rising call and a big F major chord
  const s = createSong({ bpm: 132, gain: 0.55 });
  s.track(0, PRG.horn, 112, 56); s.track(1, PRG.cel, 104, 72); s.track(2, PRG.pizz, 110); s.track(3, PRG.str, 96); s.track(4, PRG.bell, 96, 44); s.track(5, PRG.box, 92, 84); s.track(9, 0, 100);
  const call = [[77, 2], [81, 2], [84, 2], [89, 6], [84, 2], [89, 2]];
  s.line(0, 0, call, 106, -12);
  s.line(1, 0, call, 96);
  s.note(2, 0, 2, 41, 100); s.note(2, 8, 2, 48, 96);
  for (let k = 0; k < 16; k += 2) s.hit(k, 42, 56);
  s.hit(0, 36, 100); s.hit(12, 48, 84); s.hit(13, 48, 76); s.hit(14, 45, 90); s.hit(15, 45, 84);
  s.chord(3, 16, 22, [53, 57, 60, 65], 90);
  s.note(0, 16, 22, 65, 110);
  s.note(1, 16, 22, 89, 80);
  s.note(2, 16, 4, 29 + 12, 110);
  s.note(4, 16, 16, 65, 104);
  [77, 81, 84, 89, 93, 96].forEach((k, i) => s.note(5, 16 + i, 6, k, 70));
  s.hit(16, 49, 100); s.hit(16, 36, 110); s.hit(16, 81, 70);
  return s.midi(44);
}

function vorbei() {
  // game over: slow and falling, the low bell at the end
  const s = createSong({ bpm: 76, gain: 0.95 });
  s.track(0, PRG.box, 112, 60); s.track(2, PRG.pizz, 104); s.track(3, PRG.str, 92); s.track(4, PRG.bell, 100, 44);
  s.line(0, 0, [[69, 4], [67, 4], [65, 4], [64, 4], [62, 12]], 100);
  s.chord(3, 0, 8, [50, 53, 57], 70);
  s.chord(3, 8, 8, [50, 55, 58], 66);
  s.chord(3, 16, 14, [49, 52, 57], 64);
  s.note(2, 0, 4, 38, 100); s.note(2, 8, 4, 43, 92); s.note(2, 16, 4, 33, 100);
  s.note(4, 16, 14, 50, 110);
  return s.midi(32);
}

function ende() {
  // the end: the lantern tune on the horn, all lanterns burn again
  const s = createSong({ bpm: 100, gain: 0.85 });
  s.track(0, PRG.horn, 110, 58); s.track(1, PRG.cel, 80, 74); s.track(2, PRG.pizz, 100); s.track(3, PRG.str, 84); s.track(5, PRG.box, 70, 88); s.track(9, 0, 80);
  for (let bar = 0; bar < 8; bar++) {
    const p = bar * 16;
    const [root, arp] = LATERNE_CHORDS[bar];
    s.line(0, p, LATERNE_MELODY[bar], 100, -12);
    s.line(1, p, LATERNE_MELODY[bar], 62, 12);
    s.chord(3, p, 16, arp.slice(0, 3).map((n) => n - 12), 60);
    [[0, 0], [4, 7], [8, 12], [12, 7]].forEach(([k, iv]) => s.note(2, p + k, 2, root + iv, 90));
    for (let k = 0; k < 8; k++) s.note(5, p + k * 2, 1, arp[ARP[k]] + 12, 40);
    s.hit(p, 36, 86); s.hit(p + 8, 36, 70); s.hit(p + 4, 37, 60); s.hit(p + 12, 37, 60);
    for (let k = 2; k < 16; k += 4) s.hit(p + k, 42, 44);
    if (bar === 0 || bar === 4) s.hit(p, 81, 56);
  }
  return s.midi(128);
}

const SONGS = { titel, gassen, daecher, uhrturm, geschafft, vorbei, ende };

function main() {
  const dir = process.argv[2];
  if (!dir) {
    console.error('Aufruf: node tools/gen-assets/jump-music.js <Vorlagen-Ordner> [--check]');
    process.exit(1);
  }
  const out = path.join(dir, 'assets');
  fs.mkdirSync(out, { recursive: true });
  const font = writeSf2(instruments());
  fs.writeFileSync(path.join(out, 'band.sf2'), font);
  const songs = {};
  for (const [name, fn] of Object.entries(SONGS)) {
    songs[name] = fn();
    fs.writeFileSync(path.join(out, name + '.mid'), songs[name]);
  }
  console.log(`band.sf2 ${(font.length / 1024).toFixed(0)} KB, ${Object.keys(songs).length} Songs`);
  if (process.argv.includes('--check')) {
    const sf2 = require('../../src/main/convert/sf2');
    const midi = require('../../src/main/convert/midi');
    const used = new Map();
    for (const [name, buf] of Object.entries(songs)) {
      const { info, buffer } = midi.buildSong(buf);
      for (const [k, v] of info.used) { if (!used.has(k)) used.set(k, new Set()); v.forEach((n) => used.get(k).add(n)); }
      console.log(`  ${name.padEnd(10)} ${(info.lengthMs / 1000).toFixed(1).padStart(5)} s, Schleife ${(info.loopStartMs / 1000).toFixed(1)}-${(info.loopEndMs / 1000).toFixed(1)} s, ${String(info.maxNotes).padStart(2)} Noten gleichzeitig, ${buffer.length} Byte${info.marks.length ? ', Marker ' + info.marks.join(' ') : ''}${info.warnings.length ? ' ! ' + info.warnings.join(' ') : ''}`);
      if (process.argv.includes('--sng')) fs.writeFileSync(path.join(process.argv[process.argv.indexOf('--sng') + 1], name + '.sng'), buffer);
    }
    const bank = sf2.buildBank(font, { rate: 22050, presets: 'used', keys: 'all' }, used);
    console.log(`  Bank: ${bank.info.presets.length} Instrumente, ${bank.info.samples} Samples, ${(bank.info.spuBytes / 1024).toFixed(1)} KB Soundspeicher${bank.info.warnings.length ? ' ! ' + bank.info.warnings.join(' ') : ''}`);
    if (process.argv.includes('--sng')) fs.writeFileSync(path.join(process.argv[process.argv.indexOf('--sng') + 1], 'band.sbk'), bank.buffer);
  }
}

main();
