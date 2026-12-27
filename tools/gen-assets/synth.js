// Small chiptune synthesizer shared by music.js and rhythm-songs.js: oscillators, notes with an
// envelope, noise drums, a final filter and WAV output (22050 Hz, mono, 16 bit).
//   const sy = createSynth({ bpm: 120, steps: 128 });   // steps = 16th notes
//   sy.note(0, 4, midi(60), pulse(0.25), 0.2);          // start step, length in steps, Hz, wave, gain
//   sy.drum(4, 'snare');
//   fs.writeFileSync('song.wav', sy.render());
'use strict';

const RATE = 22050;

const midi = (n) => 440 * Math.pow(2, (n - 69) / 12);
const pulse = (duty) => (ph) => (ph % 1 < duty ? 1 : -1);
const tri = (ph) => 4 * Math.abs((ph % 1) - 0.5) - 1;
const saw0 = (ph) => 2 * (ph % 1) - 1;
const bell = (ph) => Math.sin(2 * Math.PI * ph) * 0.8 + Math.sin(6 * Math.PI * ph) * 0.2;

function createSynth({ bpm, steps, rate = RATE, seed = 4242 }) {
  const STEP = 60 / bpm / 4; // one 16th note in seconds
  const total = Math.round(steps * STEP * rate);
  const mix = new Float32Array(total);
  let s = seed;
  const noise = () => ((s = (s * 1103515245 + 12345) & 0x7fffffff) / 0x3fffffff) - 1;
  // breathy flute: triangle plus a little noise
  const flute = (ph) => tri(ph) * 0.92 + noise() * 0.08;

  /** Adds a note: wave(phase) shaped by env(t, len), with optional vibrato. */
  function note(startStep, nsteps, freq, wave, gain, { vibrato = 0, release = 0.03, attack = 0.005 } = {}) {
    const start = Math.round(startStep * STEP * rate);
    const len = nsteps * STEP;
    const n = Math.min(total - start, Math.round(len * rate));
    let ph = 0;
    for (let i = 0; i < n; i++) {
      const t = i / rate;
      const vib = vibrato && t > 0.12 ? 1 + vibrato * Math.sin(2 * Math.PI * 5.5 * t) : 1;
      ph += (freq * vib) / rate;
      const env = Math.min(1, t / attack) * (0.65 + 0.35 * Math.exp(-t * 8)) * Math.min(1, (len - t) / release);
      mix[start + i] += wave(ph) * env * gain;
    }
  }

  function drum(startStep, kind) {
    const start = Math.round(startStep * STEP * rate);
    const len = { kick: 0.14, snare: 0.13, taiko: 0.42, taikoHi: 0.2, rim: 0.03, clap: 0.12, crash: 0.9 }[kind] || 0.035;
    const n = Math.min(total - start, Math.round(len * rate));
    let ph = 0;
    let lp = 0;
    for (let i = 0; i < n; i++) {
      const t = i / rate;
      const env = (1 - t / len) ** 2;
      let v;
      if (kind === 'kick') {
        ph += (45 + 110 * Math.exp(-t * 30)) / rate;
        v = Math.sin(2 * Math.PI * ph) * 0.55;
      } else if (kind === 'taiko' || kind === 'taikoHi') {
        // big drum: low skin with a falling pitch and a bit of the stick's noise
        const f0 = kind === 'taiko' ? 62 : 118;
        ph += (f0 * (1 + 0.6 * Math.exp(-t * 18))) / rate;
        lp += (noise() - lp) * 0.2;
        v = Math.sin(2 * Math.PI * ph) * (kind === 'taiko' ? 0.75 : 0.45) + lp * 0.5 * Math.exp(-t * 60);
      } else if (kind === 'rim') {
        ph += 1700 / rate;
        v = (Math.sin(2 * Math.PI * ph) * 0.12 + noise() * 0.08) * Math.exp(-t * 90);
      } else {
        const w = noise();
        lp += (w - lp) * 0.5;
        const hp = w - lp; // bright part of the noise
        if (kind === 'snare') {
          ph += 185 / rate;
          v = hp * 0.3 + Math.sin(2 * Math.PI * ph) * 0.18 * Math.exp(-t * 25);
        } else if (kind === 'clap') {
          // three quick bursts, then a short tail
          const burst = t < 0.03 ? (Math.floor(t / 0.01) % 2 === 0 ? 1 : 0.35) : Math.exp(-(t - 0.03) * 30);
          v = hp * 0.32 * burst;
        } else if (kind === 'crash') {
          v = hp * 0.12 * Math.exp(-t * 3);
        } else {
          v = hp * 0.09;
        }
      }
      mix[start + i] += v * env;
    }
  }

  /** DC blocker + gentle low-pass (softens the aliasing of the pulse waves), normalized WAV. */
  function render(level = 0.85) {
    let prevIn = 0;
    let prevOut = 0;
    let lp = 0;
    let peak = 0;
    for (let i = 0; i < total; i++) {
      const hp = mix[i] - prevIn + 0.995 * prevOut;
      prevIn = mix[i];
      prevOut = hp;
      lp += (hp - lp) * 0.75;
      mix[i] = lp;
      peak = Math.max(peak, Math.abs(lp));
    }
    return wav(mix, level / peak, rate);
  }

  return { STEP, total, mix, rate, noise, flute, note, drum, render };
}

function wav(samples, gain, rate = RATE) {
  const data = Buffer.alloc(samples.length * 2);
  samples.forEach((v, i) => data.writeInt16LE(Math.max(-32767, Math.min(32767, Math.round(v * gain * 32767))), i * 2));
  const h = Buffer.alloc(44);
  h.write('RIFF', 0);
  h.writeUInt32LE(36 + data.length, 4);
  h.write('WAVEfmt ', 8);
  h.writeUInt32LE(16, 16);
  h.writeUInt16LE(1, 20);
  h.writeUInt16LE(1, 22);
  h.writeUInt32LE(rate, 24);
  h.writeUInt32LE(rate * 2, 28);
  h.writeUInt16LE(2, 32);
  h.writeUInt16LE(16, 34);
  h.write('data', 36);
  h.writeUInt32LE(data.length, 40);
  return Buffer.concat([h, data]);
}

module.exports = { RATE, midi, pulse, tri, saw0, bell, createSynth, wav };
