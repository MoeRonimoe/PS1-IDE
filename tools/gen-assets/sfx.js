// Generates the sound effects used by the project templates (22050 Hz, mono, 16 bit WAV).
//   node tools/gen-assets/sfx.js <outdir> [name ...]
'use strict';
const fs = require('fs');
const path = require('path');

const RATE = 22050;

function wav(samples) {
  const data = Buffer.alloc(samples.length * 2);
  samples.forEach((s, i) => data.writeInt16LE(Math.max(-32767, Math.min(32767, Math.round(s * 32767))), i * 2));
  const h = Buffer.alloc(44);
  h.write('RIFF', 0);
  h.writeUInt32LE(36 + data.length, 4);
  h.write('WAVEfmt ', 8);
  h.writeUInt32LE(16, 16);
  h.writeUInt16LE(1, 20);
  h.writeUInt16LE(1, 22);
  h.writeUInt32LE(RATE, 24);
  h.writeUInt32LE(RATE * 2, 28);
  h.writeUInt16LE(2, 32);
  h.writeUInt16LE(16, 34);
  h.write('data', 36);
  h.writeUInt32LE(data.length, 40);
  return Buffer.concat([h, data]);
}

// deterministic noise so the files are reproducible
let seed = 12345;
const noise = () => ((seed = (seed * 1103515245 + 12345) & 0x7fffffff) / 0x3fffffff) - 1;

const sq = (ph) => (ph % 1 < 0.5 ? 1 : -1);
const tri = (ph) => 4 * Math.abs((ph % 1) - 0.5) - 1;
const saw = (ph) => 2 * (ph % 1) - 1;

/** Tone with a frequency curve f(t) and amplitude envelope env(t), t in seconds. */
function tone(seconds, f, env, wave = Math.sin) {
  const n = Math.round(seconds * RATE);
  const out = new Float32Array(n);
  let ph = 0;
  for (let i = 0; i < n; i++) {
    const t = i / RATE;
    ph += f(t) / RATE;
    out[i] = (wave === Math.sin ? Math.sin(2 * Math.PI * ph) : wave(ph)) * env(t);
  }
  return out;
}

const concat = (...parts) => {
  const out = new Float32Array(parts.reduce((s, p) => s + p.length, 0));
  let o = 0;
  for (const p of parts) {
    out.set(p, o);
    o += p.length;
  }
  return out;
};

const decay = (len, k = 1) => (t) => Math.max(0, 1 - t / len) ** k;
const attackDecay = (len, a = 0.005) => (t) => Math.min(1, t / a) * Math.max(0, 1 - t / len) ** 2;

const SOUNDS = {
  // menu cursor: very short soft blip
  menu_move: () => tone(0.05, () => 880, attackDecay(0.05, 0.002), tri).map((s) => s * 0.5),
  // menu confirm: two rising notes
  menu_select: () => concat(tone(0.06, () => 660, attackDecay(0.06), sq), tone(0.12, () => 990, attackDecay(0.12), sq)).map((s) => s * 0.35),
  // collectible: bright arpeggio
  collect: () => concat(...[1047, 1319, 1568, 2093].map((f, i) => tone(i === 3 ? 0.16 : 0.045, () => f, attackDecay(i === 3 ? 0.16 : 0.045)))).map((s) => s * 0.6),
  // game over: falling square sweep
  gameover: () => tone(0.7, (t) => 440 * Math.pow(0.25, t / 0.7), (t) => (t < 0.6 ? 1 : (0.7 - t) / 0.1), sq).map((s) => s * 0.3),
  // jump: rising sweep
  jump: () => tone(0.16, (t) => 280 + 2600 * t, attackDecay(0.16), sq).map((s) => s * 0.3),
  // landing / bump: short noise thump
  land: () => {
    const n = Math.round(0.08 * RATE);
    const out = new Float32Array(n);
    let lp = 0;
    for (let i = 0; i < n; i++) {
      lp += (noise() - lp) * 0.15;
      out[i] = lp * 1.6 * (1 - i / n) ** 2;
    }
    return out;
  },
  // ring / checkpoint: shimmering chord
  ring: () => tone(0.45, () => 1320, decay(0.45, 2)).map((s, i) => (s + Math.sin((2 * Math.PI * 1760 * i) / RATE) * decay(0.45, 2)(i / RATE)) * 0.35),
  // engine loop: periodic, length a multiple of 28 samples (one SPU-ADPCM block) for a seamless loop
  engine: () => {
    const period = 224; // 98.4 Hz at 22050 Hz
    const n = period * 25; // 5600 samples = 200 ADPCM blocks
    const rumble = new Float32Array(period);
    for (let i = 0; i < period; i++) rumble[i] = noise();
    const out = new Float32Array(n);
    for (let i = 0; i < n; i++) {
      const ph = (i % period) / period;
      out[i] = (saw(ph) * 0.5 + sq(ph * 2) * 0.2 + tri(ph * 3) * 0.15 + rumble[i % period] * 0.15) * 0.55;
    }
    return out;
  },
};

const outDir = process.argv[2];
if (!outDir) {
  console.log('Usage: node tools/gen-assets/sfx.js <outdir> [' + Object.keys(SOUNDS).join(' ') + ']');
  process.exit(1);
}
fs.mkdirSync(outDir, { recursive: true });
for (const name of process.argv.length > 3 ? process.argv.slice(3) : Object.keys(SOUNDS)) {
  if (!SOUNDS[name]) throw new Error('unknown sound ' + name);
  const file = path.join(outDir, name + '.wav');
  fs.writeFileSync(file, wav(SOUNDS[name]()));
  console.log(file);
}
