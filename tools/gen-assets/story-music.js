// Music and sounds of the template LEUCHTFEUER (a picture story on two discs):
//   assets/titel.ogg     the theme of the title (F major, music box and pads; on every disc)
//   assets/kapitel1.ogg  chapter 1 "Das Licht" (D minor, harp and flute at night; disc 1)
//   assets/kapitel2.ogg  chapter 2 "Der Sturm" (C minor storm, then E flat major; disc 2)
//   assets/blatt.wav     turning a page        assets/donner.wav  thunder
//   node tools/gen-assets/story-music.js <template-dir> [--wav] [--ffmpeg <path>]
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
  bpm: 80,
  bars: [
    [41, [65, 69, 72], [[72, 4], [69, 2], [70, 2], [72, 8]]],
    [45, [64, 69, 72], [[76, 4], [74, 4], [72, 8]]],
    [38, [62, 65, 69], [[74, 4], [72, 2], [69, 2], [65, 8]]],
    [36, [64, 67, 72], [[67, 6], [69, 2], [72, 8]]],
    [34, [62, 65, 70], [[70, 4], [74, 4], [77, 8]]],
    [41, [65, 69, 72], [[76, 4], [74, 2], [72, 2], [69, 8]]],
    [43, [62, 67, 70], [[70, 4], [69, 4], [67, 4], [70, 4]]],
    [36, [64, 67, 70], [[72, 12], [_, 4]]],
  ],
};

const KAPITEL1 = {
  bpm: 92,
  bars: [
    [38, [62, 65, 69], [[69, 6], [67, 2], [65, 4], [62, 4]]],
    [34, [62, 65, 70], [[65, 4], [67, 4], [70, 8]]],
    [41, [65, 69, 72], [[69, 6], [72, 2], [77, 4], [76, 4]]],
    [36, [64, 67, 72], [[74, 8], [72, 4], [67, 4]]],
    [38, [62, 65, 69], [[69, 6], [67, 2], [65, 4], [69, 4]]],
    [34, [62, 65, 70], [[74, 4], [72, 4], [70, 4], [69, 4]]],
    [43, [62, 67, 70], [[67, 4], [70, 4], [74, 4], [72, 4]]],
    [45, [61, 64, 69], [[73, 12], [_, 4]]],
  ],
};

const KAPITEL2 = {
  bpm: 120,
  bars: [
    // the storm
    [36, [60, 63, 67], [[72, 6], [70, 2], [67, 8]]],
    [32, [60, 63, 68], [[68, 6], [67, 2], [63, 8]]],
    [34, [62, 65, 70], [[70, 4], [72, 4], [74, 8]]],
    [31, [62, 67, 71], [[71, 8], [67, 8]]],
    [36, [60, 63, 67], [[75, 6], [74, 2], [72, 8]]],
    [32, [60, 63, 68], [[72, 4], [68, 4], [75, 8]]],
    [29, [60, 65, 68], [[77, 4], [75, 4], [72, 4], [68, 4]]],
    [31, [62, 67, 71], [[67, 8], [71, 8]]],
    // the light shows the way
    [39, [63, 67, 70], [[75, 6], [74, 2], [70, 8]]],
    [34, [62, 65, 70], [[74, 4], [77, 4], [74, 8]]],
    [36, [63, 67, 72], [[72, 6], [74, 2], [75, 8]]],
    [32, [63, 68, 72], [[72, 8], [68, 8]]],
    [39, [63, 67, 70], [[79, 6], [77, 2], [75, 8]]],
    [34, [62, 65, 70], [[74, 4], [77, 4], [82, 8]]],
    [32, [63, 68, 72], [[80, 4], [79, 4], [77, 4], [75, 4]]],
    [31, [62, 67, 71], [[74, 8], [71, 8]]],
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
  const { note, drum, render } = createSynth({ bpm: TITEL.bpm, steps, seed: 71 });
  bars.forEach((bar, b) => {
    const base = b * 16;
    const [root, chord] = bar;
    const second = b >= 8;
    // soft pad: the chord held for the whole bar
    for (const n of chord) note(base, 16, midi(n - 12), tri, 0.045, { attack: 0.25, release: 0.4 });
    // bass on 1 and 3
    note(base, 8, midi(root), tri, 0.22, { release: 0.2 });
    note(base + 8, 8, midi(root + 7), tri, 0.15, { release: 0.2 });
    // music box: the tune, an echo, the second time with a high arpeggio
    melody(base, bar, (pos, len, n) => {
      note(pos, len, midi(n + 12), bell, 0.15, { release: 0.3 });
      if (pos + 3 < steps) note(pos + 3, Math.min(len, steps - pos - 3), midi(n + 12), bell, 0.05, { release: 0.3 });
    });
    if (second) for (let k = 0; k < 8; k++) note(base + k * 2, 2, midi(chord[k % 3] + 24), bell, 0.035, { release: 0.2 });
    if (second && b % 2 === 0) drum(base, 'kick');
  });
  return render(0.8);
}

function kapitel1() {
  const bars = [...KAPITEL1.bars, ...KAPITEL1.bars];
  const steps = bars.length * 16;
  const { note, drum, flute, render } = createSynth({ bpm: KAPITEL1.bpm, steps, seed: 72 });
  bars.forEach((bar, b) => {
    const base = b * 16;
    const [root, chord] = bar;
    const second = b >= 8;
    // harp: 8ths up and down through the chord
    const harp = [0, 1, 2, 3, 2, 1, 2, 1];
    for (let k = 0; k < 8; k++) {
      const i = harp[k];
      const n = i === 3 ? chord[0] + 12 : chord[i];
      note(base + k * 2, 3, midi(n), pulse(0.5), 0.035, { release: 0.15 });
      note(base + k * 2, 3, midi(n), tri, 0.07, { release: 0.15 });
    }
    note(base, 16, midi(root), tri, 0.2, { attack: 0.05, release: 0.3 });
    // flute (the second time an octave higher, with a lower voice)
    melody(base, bar, (pos, len, n) => {
      note(pos, len, midi(n + (second ? 12 : 0)), flute, 0.16, { vibrato: 0.008, attack: 0.04, release: 0.08 });
      if (second) note(pos, len, midi(n), tri, 0.05, { attack: 0.04, release: 0.08 });
    });
    // waves: a quiet drum on 1, the second time also a soft beat
    if (b % 2 === 0) drum(base, 'kick');
    if (second) {
      drum(base + 8, 'kick');
      for (let k = 2; k < 16; k += 4) drum(base + k, 'hat');
    }
  });
  return render(0.8);
}

function kapitel2() {
  const bars = KAPITEL2.bars;
  const steps = bars.length * 16;
  const { note, drum, render } = createSynth({ bpm: KAPITEL2.bpm, steps, seed: 73 });
  bars.forEach((bar, b) => {
    const base = b * 16;
    const [root, chord] = bar;
    const storm = b < 8;
    if (storm) {
      // driving 8th bass, tremolo strings, taiko drums
      for (let k = 0; k < 8; k++) note(base + k * 2, 2, midi(root + (k % 4 === 3 ? 12 : 0)), saw0, 0.08, { release: 0.02 });
      for (let k = 0; k < 8; k++) note(base + k * 2, 2, midi(root), tri, 0.15, { release: 0.02 });
      for (let k = 0; k < 16; k++) for (const n of chord) note(base + k, 1, midi(n), saw0, 0.018, { release: 0.01 });
      for (const k of [0, 3, 6, 8, 11, 14]) drum(base + k, k % 8 === 0 ? 'taiko' : 'taikoHi');
      if (b % 4 === 3) for (let k = 12; k < 16; k++) drum(base + k, 'snare');
      if (b === 0 || b === 4) drum(base, 'crash');
    } else {
      // the light: broad strings, bells and a steady beat
      for (const n of chord) note(base, 16, midi(n), saw0, 0.022, { attack: 0.2, release: 0.3 });
      note(base, 8, midi(root), tri, 0.2, { release: 0.1 });
      note(base + 8, 8, midi(root + 7), tri, 0.15, { release: 0.1 });
      for (let k = 0; k < 8; k++) note(base + k * 2, 2, midi(chord[k % 3] + 12), bell, 0.04, { release: 0.15 });
      for (let k = 0; k < 16; k++) {
        if (k === 0 || k === 10) drum(base + k, 'kick');
        if (k === 4 || k === 12) drum(base + k, 'clap');
        if (k % 2 === 0) drum(base + k, 'hat');
      }
      if (b === 8 || b === 12) drum(base, 'crash');
    }
    // horn melody
    melody(base, bar, (pos, len, n) => {
      note(pos, len, midi(n), pulse(0.25), storm ? 0.11 : 0.1, { vibrato: 0.006, attack: 0.02, release: 0.05 });
      note(pos, len, midi(n - 12), saw0, 0.045, { attack: 0.02, release: 0.05 });
    });
  });
  return render(0.82);
}

// ---- sounds ------------------------------------------------------------------------------------

function blatt() {
  // turning a page: a short swish of noise that rises and falls
  const n = Math.round(0.28 * RATE);
  const out = new Float32Array(n);
  let s = 77;
  let lp = 0;
  for (let i = 0; i < n; i++) {
    const t = i / n;
    const w = ((s = (s * 1103515245 + 12345) & 0x7fffffff) / 0x3fffffff) - 1;
    const k = 0.08 + 0.5 * Math.sin(Math.PI * t);
    lp += (w - lp) * k;
    out[i] = (w - lp) * 0.4 * Math.sin(Math.PI * Math.min(1, t * 1.6)) * (1 - t);
  }
  return wav(out, 1);
}

function donner() {
  // thunder: a crack, then a long rumble of low noise with a few swells
  const n = Math.round(2.2 * RATE);
  const out = new Float32Array(n);
  let s = 99;
  let lp1 = 0;
  let lp2 = 0;
  for (let i = 0; i < n; i++) {
    const t = i / RATE;
    const w = ((s = (s * 1103515245 + 12345) & 0x7fffffff) / 0x3fffffff) - 1;
    lp1 += (w - lp1) * 0.05;
    lp2 += (lp1 - lp2) * 0.08;
    const crack = t < 0.15 ? w * (1 - t / 0.15) * 0.5 : 0;
    const swell = 0.6 + 0.4 * Math.sin(t * 7.3) * Math.sin(t * 2.1 + 1);
    out[i] = crack + lp2 * 9 * swell * Math.min(1, t * 12) * Math.exp(-t * 1.4);
  }
  let peak = 0;
  for (const v of out) peak = Math.max(peak, Math.abs(v));
  return wav(out, 0.9 / peak);
}

function encode(wavBuf, out, ffmpeg) {
  if (out.endsWith('.wav')) return fs.writeFileSync(out, wavBuf);
  const res = spawnSync(ffmpeg, ['-y', '-loglevel', 'error', '-f', 'wav', '-i', 'pipe:0', '-c:a', 'libvorbis', '-q:a', '4', out], { input: wavBuf });
  if (res.status !== 0) throw new Error('ffmpeg ist fehlgeschlagen' + (res.error ? ': ' + res.error.message : ': ' + res.stderr));
}

const args = process.argv.slice(2);
const dir = args.find((a, i) => !a.startsWith('--') && args[i - 1] !== '--ffmpeg');
if (!dir) {
  console.error('Aufruf: node tools/gen-assets/story-music.js <Vorlagen-Ordner> [--wav] [--ffmpeg <Pfad>]');
  process.exit(1);
}
const fi = args.indexOf('--ffmpeg');
const ffmpeg = fi >= 0 ? args[fi + 1] : process.env.FFMPEG || 'ffmpeg';
const ext = args.includes('--wav') ? '.wav' : '.ogg';
const assets = path.join(dir, 'assets');
fs.mkdirSync(assets, { recursive: true });
for (const [name, fn] of [['titel', titel], ['kapitel1', kapitel1], ['kapitel2', kapitel2]]) {
  const data = fn();
  encode(data, path.join(assets, name + ext), ffmpeg);
  console.log(`${name}${ext}: ${((data.length - 44) / 2 / RATE).toFixed(1)} s`);
}
fs.writeFileSync(path.join(assets, 'blatt.wav'), blatt());
fs.writeFileSync(path.join(assets, 'donner.wav'), donner());
console.log('blatt.wav, donner.wav');
