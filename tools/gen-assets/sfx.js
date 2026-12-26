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

/** Biquad filters (RBJ cookbook); each call returns a function x -> y with its own state. */
function biquad(b0, b1, b2, a1, a2) {
  let x1 = 0, x2 = 0, y1 = 0, y2 = 0;
  return (x) => {
    const y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
    x2 = x1; x1 = x; y2 = y1; y1 = y;
    return y;
  };
}
function bandpass(f, q) {
  const w = (2 * Math.PI * f) / RATE, al = Math.sin(w) / (2 * q), a0 = 1 + al;
  return biquad(al / a0, 0, -al / a0, (-2 * Math.cos(w)) / a0, (1 - al) / a0);
}
function highpass(f, q = 0.707) {
  const w = (2 * Math.PI * f) / RATE, al = Math.sin(w) / (2 * q), c = Math.cos(w), a0 = 1 + al;
  return biquad((1 + c) / 2 / a0, -(1 + c) / a0, (1 + c) / 2 / a0, (-2 * c) / a0, (1 - al) / a0);
}

/** Referee's whistle of the given length: about 2.75 kHz, trilled by the pea. */
function whistle(len) {
  seed = 2001;
  const n = Math.round(len * RATE);
  const out = new Float32Array(n);
  let ph = 0;
  for (let i = 0; i < n; i++) {
    const t = i / RATE;
    const trill = Math.sin(2 * Math.PI * 29 * t);
    ph += (2750 + 140 * trill) / RATE;
    const env = Math.min(1, t / 0.012) * Math.min(1, (len - t) / 0.03);
    out[i] = ((Math.sin(2 * Math.PI * ph) * 0.85 + Math.sin(4 * Math.PI * ph) * 0.12) * (0.6 + 0.4 * trill) + noise() * 0.04) * env * 0.5;
  }
  return out;
}

/** Many voices at once: noise through three vowel formants, with a slow flutter. */
function crowd(seconds, env, s0, level) {
  seed = s0;
  const n = Math.round(seconds * RATE);
  const out = new Float32Array(n);
  const f1 = bandpass(620, 1.4), f2 = bandpass(1150, 2), f3 = bandpass(2500, 2.5);
  let lp = 0;
  for (let i = 0; i < n; i++) {
    const t = i / RATE;
    const x = noise();
    const flutter = 0.78 + 0.22 * Math.sin(2 * Math.PI * 5.3 * t) * Math.sin(2 * Math.PI * 3.1 * t + 1);
    lp += (f1(x) + f2(x) * 0.6 + f3(x) * 0.22 - lp) * 0.5;
    out[i] = lp * env(t) * level * flutter * 1.8;
  }
  return out;
}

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
  // ---- Top-Down-RPG (each one seeds its own noise, so it sounds the same however it is generated)
  // sword swing: noise through a sweeping low-pass
  sword: () => {
    seed = 777;
    const n = Math.round(0.16 * RATE);
    const out = new Float32Array(n);
    let lp = 0;
    for (let i = 0; i < n; i++) {
      const t = i / n;
      const k = 0.04 + 0.5 * Math.sin(Math.PI * t) ** 2;
      lp += (noise() - lp) * k;
      out[i] = lp * Math.min(1, t * 12) * (1 - t) * 1.4;
    }
    return out;
  },
  // sword hits an enemy: falling thump plus a click
  hit: () => {
    seed = 778;
    return tone(0.12, (t) => 220 * Math.pow(0.3, t / 0.12), decay(0.12, 2)).map((s, i) => s * 0.7 + (i < 200 ? noise() * 0.5 * (1 - i / 200) : 0));
  },
  // hero gets hurt: falling square with a wobble
  hurt: () => tone(0.25, (t) => (520 - 900 * t) * (1 + 0.06 * Math.sin(2 * Math.PI * 30 * t)), attackDecay(0.25), sq).map((s) => s * 0.28),
  // chest opens: short creak, then a rising three-note jingle
  open: () => {
    seed = 779;
    const creak = new Float32Array(Math.round(0.07 * RATE));
    let lp = 0;
    for (let i = 0; i < creak.length; i++) {
      lp += (noise() - lp) * 0.08;
      creak[i] = lp * 2 * (1 - i / creak.length);
    }
    const notes = [784, 1047, 1319].map((f, i) => tone(i === 2 ? 0.3 : 0.08, () => f, attackDecay(i === 2 ? 0.3 : 0.08), tri));
    return concat(creak, ...notes).map((s) => s * 0.6);
  },
  // enemy vanishes: soft falling noise puff
  poof: () => {
    seed = 780;
    const n = Math.round(0.3 * RATE);
    const out = new Float32Array(n);
    let lp = 0;
    for (let i = 0; i < n; i++) {
      const t = i / n;
      lp += (noise() - lp) * (0.35 - 0.3 * t);
      out[i] = lp * (1 - t) ** 2 * 1.3;
    }
    return out;
  },
  // iron gate unlocks: metallic clank (inharmonic partials)
  gate: () => {
    seed = 781;
    const n = Math.round(0.5 * RATE);
    const out = new Float32Array(n);
    const partials = [[196, 1], [311, 0.6], [487, 0.45], [733, 0.3]];
    for (let i = 0; i < n; i++) {
      const t = i / RATE;
      let s = 0;
      for (const [f, a] of partials) s += Math.sin(2 * Math.PI * f * t) * a * Math.exp(-t * (6 + f / 200));
      out[i] = s * 0.35 + (i < 400 ? noise() * 0.4 * (1 - i / 400) : 0);
    }
    return out;
  },
  // ---- Arena-Shooter
  // laser shot: short falling square chirp (plays very often, so quiet and short)
  laser: () => tone(0.07, (t) => 1500 * Math.pow(0.35, t / 0.07), attackDecay(0.07, 0.001), sq).map((s) => s * 0.22),
  // enemy explodes: noise burst through a closing low-pass plus a low thump
  explode: () => {
    seed = 782;
    const n = Math.round(0.35 * RATE);
    const out = new Float32Array(n);
    let lp = 0;
    let ph = 0;
    for (let i = 0; i < n; i++) {
      const t = i / n;
      lp += (noise() - lp) * (0.6 - 0.55 * t);
      ph += (120 * Math.pow(0.4, t)) / RATE;
      out[i] = (lp * 0.9 + Math.sin(2 * Math.PI * ph) * 0.5 * (1 - t)) * (1 - t) ** 2 * 0.7;
    }
    return out;
  },
  // ship destroyed / bomb: long rumbling explosion
  bigboom: () => {
    seed = 783;
    const n = Math.round(1.1 * RATE);
    const out = new Float32Array(n);
    let lp = 0;
    let ph = 0;
    for (let i = 0; i < n; i++) {
      const t = i / n;
      lp += (noise() - lp) * (0.45 - 0.42 * t);
      ph += (70 * Math.pow(0.5, t)) / RATE;
      out[i] = (lp * 1.1 + Math.sin(2 * Math.PI * ph) * 0.6) * Math.min(1, t * 60) * (1 - t) ** 1.5 * 0.6;
    }
    return out;
  },
  // power-up collected: fast rising arpeggio with a shimmer
  powerup: () => concat(...[523, 659, 784, 1047, 1319, 1568].map((f, i) => tone(i === 5 ? 0.2 : 0.04, (t) => f * (1 + 0.01 * Math.sin(2 * Math.PI * 25 * t)), attackDecay(i === 5 ? 0.2 : 0.04), sq))).map((s) => s * 0.3),
  // new wave: two-tone alert, twice
  wave: () => concat(...[660, 990, 660, 990].map((f) => tone(0.11, () => f, attackDecay(0.11, 0.003), tri))).map((s) => s * 0.55),
  // ---- Survival-Horror
  // footstep on old boards: dull low knock with a little grit
  step: () => {
    seed = 790;
    return tone(0.09, (t) => 95 * Math.pow(0.6, t / 0.09), decay(0.09, 3)).map((s, i) => s * 0.55 + (i < 300 ? noise() * 0.12 * (1 - i / 300) : 0));
  },
  // flare pistol: sharp pop, then the hiss of the burning flare
  flare: () => {
    seed = 791;
    const n = Math.round(0.6 * RATE);
    const out = new Float32Array(n);
    let lp = 0;
    for (let i = 0; i < n; i++) {
      const t = i / RATE;
      lp += (noise() - lp) * 0.5;
      const pop = Math.exp(-t * 60) * (noise() * 0.8 + Math.sin(2 * Math.PI * 140 * t) * 0.6);
      const hiss = (noise() - lp) * 0.25 * Math.min(1, t * 20) * Math.max(0, 1 - t / 0.6);
      out[i] = pop + hiss;
    }
    return out;
  },
  // flare hits the creature: wet slap
  splat: () => {
    seed = 792;
    const n = Math.round(0.22 * RATE);
    const out = new Float32Array(n);
    let lp = 0;
    for (let i = 0; i < n; i++) {
      const t = i / n;
      lp += (noise() - lp) * (0.25 - 0.2 * t);
      out[i] = (lp * 1.6 + Math.sin(2 * Math.PI * 70 * (i / RATE)) * 0.4) * (1 - t) ** 2;
    }
    return out;
  },
  // creature growl: low rough voice with a wobble
  growl: () => {
    seed = 793;
    const n = Math.round(0.9 * RATE);
    const out = new Float32Array(n);
    let ph = 0;
    let lp = 0;
    for (let i = 0; i < n; i++) {
      const t = i / n;
      ph += (62 + 18 * Math.sin(2 * Math.PI * 3.3 * t) + 10 * t) / RATE;
      lp += (noise() - lp) * 0.15;
      const v = saw(ph) * 0.5 + lp * 0.9;
      out[i] = v * Math.min(1, t * 8) * (1 - t) ** 1.2 * (0.7 + 0.3 * Math.sin(2 * Math.PI * 9 * t));
    }
    return out;
  },
  // keeper is grabbed: short low groan
  ouch: () => tone(0.3, (t) => 180 - 80 * t, (t) => Math.min(1, t / 0.02) * Math.max(0, 1 - t / 0.3), tri).map((s, i) => s * 0.5 + noise() * 0.06 * Math.max(0, 1 - i / 6000)),
  // heavy door: creaking hinge, then a thud
  door: () => {
    seed = 794;
    const creak = tone(0.55, (t) => 300 + 120 * Math.sin(2 * Math.PI * 1.6 * t) + 90 * t, (t) => Math.min(1, t / 0.05) * Math.max(0, 1 - t / 0.55), saw)
      .map((s, i) => s * (0.5 + 0.5 * Math.sin(i * 0.017)) * 0.18);
    const thud = tone(0.25, (t) => 70 * Math.pow(0.5, t / 0.25), decay(0.25, 2)).map((s, i) => s * 0.8 + (i < 250 ? noise() * 0.3 * (1 - i / 250) : 0));
    return concat(creak, thud);
  },
  // item picked up: two soft bell tones
  pickup: () => concat(tone(0.12, () => 660, decay(0.12, 2)), tone(0.4, () => 990, decay(0.4, 2))).map((s) => s * 0.45),
  // thunder: crack, then a long rumble
  thunder: () => {
    seed = 795;
    const n = Math.round(2.6 * RATE);
    const out = new Float32Array(n);
    let lp = 0;
    let lp2 = 0;
    for (let i = 0; i < n; i++) {
      const t = i / n;
      lp += (noise() - lp) * (0.5 * Math.exp(-t * 6) + 0.03);
      lp2 += (lp - lp2) * 0.2;
      const swell = Math.min(1, t * 40) * (1 - t) ** 1.3 * (0.75 + 0.25 * Math.sin(2 * Math.PI * 2.2 * t));
      out[i] = lp2 * 2.4 * swell;
    }
    return out;
  },
  // storm outside (seamless loop): wind with gusts and rain
  storm: () => {
    seed = 796;
    const len = Math.round(3 * RATE);
    const fade = Math.round(0.5 * RATE);
    const raw = new Float32Array(len + fade);
    let lp = 0;
    let lp2 = 0;
    let rain = 0;
    for (let i = 0; i < raw.length; i++) {
      const t = (i % len) / len;
      const gust = 0.55 + 0.3 * Math.sin(2 * Math.PI * 2 * t) + 0.15 * Math.sin(2 * Math.PI * 5 * t + 1);
      lp += (noise() - lp) * (0.02 + 0.03 * gust);
      lp2 += (lp - lp2) * 0.3;
      rain = rain * 0.6 + (noise() > 0.93 ? noise() * 0.5 : 0);
      raw[i] = lp2 * 3.2 * gust + rain * 0.18;
    }
    const out = new Float32Array(len);
    for (let i = 0; i < len; i++) out[i] = i < fade ? raw[i] * (i / fade) + raw[len + i] * (1 - i / fade) : raw[i];
    return out.map((s) => s * 0.6);
  },
  // ---- fighting game ----
  // swing through the air: band-passed noise that rises and falls
  whoosh: () => {
    seed = 1201;
    const n = Math.round(0.2 * RATE);
    const out = new Float32Array(n);
    let lp = 0;
    let lp2 = 0;
    for (let i = 0; i < n; i++) {
      const t = i / RATE;
      const k = 0.05 + 0.25 * Math.sin((Math.PI * t) / 0.2);
      lp += (noise() - lp) * k;
      lp2 += (lp - lp2) * k;
      out[i] = (lp - lp2) * 2.2 * Math.sin((Math.PI * t) / 0.2) ** 2;
    }
    return out;
  },
  // light hit: short low thump plus a slap of noise
  punch: () => {
    seed = 1301;
    const body = tone(0.12, (t) => 150 * Math.pow(0.45, t / 0.12), decay(0.12, 2));
    return body.map((s, i) => s * 0.8 + (i < 500 ? noise() * 0.55 * (1 - i / 500) ** 2 : 0));
  },
  // heavy hit: deeper thump, longer crack
  smash: () => {
    seed = 1401;
    const body = tone(0.28, (t) => 110 * Math.pow(0.35, t / 0.28), decay(0.28, 1.6));
    let lp = 0;
    return body.map((s, i) => {
      lp += (noise() - lp) * 0.35;
      return s * 0.9 + (i < 1400 ? lp * 0.9 * (1 - i / 1400) ** 2 : 0);
    });
  },
  // blocked: dull knock of forearm on forearm
  block: () => {
    seed = 1501;
    return tone(0.09, (t) => 420 * Math.pow(0.6, t / 0.09), decay(0.09, 3), tri).map((s, i) => s * 0.6 + (i < 160 ? noise() * 0.4 * (1 - i / 160) : 0));
  },
  // body hits the stone floor
  thud: () => {
    seed = 1601;
    let lp = 0;
    return tone(0.35, (t) => 70 * Math.pow(0.6, t / 0.35), decay(0.35, 2)).map((s, i) => {
      lp += (noise() - lp) * 0.08;
      return s * 0.85 + lp * 1.4 * Math.max(0, 1 - i / 4000);
    });
  },
  // bronze gong for the start of a round: inharmonic partials, slow decay
  gong: () => {
    const n = Math.round(1.8 * RATE);
    const parts = [[110, 1], [167, 0.7], [221, 0.55], [302, 0.4], [389, 0.3], [512, 0.18], [671, 0.12]];
    const out = new Float32Array(n);
    for (let i = 0; i < n; i++) {
      const t = i / RATE;
      let s = 0;
      parts.forEach(([f, a], k) => {
        s += Math.sin(2 * Math.PI * f * t * (1 + 0.002 * Math.sin(2 * Math.PI * 3 * t))) * a * Math.exp(-t * (1.6 + k * 0.5));
      });
      out[i] = s * 0.32 * Math.min(1, t / 0.004);
    }
    return out;
  },
  // knockout: a long, deep boom
  ko: () => {
    seed = 1701;
    let lp = 0;
    return tone(0.9, (t) => 55 * Math.pow(0.5, t / 0.9), decay(0.9, 1.4)).map((s, i) => {
      lp += (noise() - lp) * 0.06;
      return s * 0.8 + lp * 1.8 * Math.max(0, 1 - i / 9000) ** 2;
    });
  },
  // wind over the high moor (loop): soft gusts, no rain
  wind: () => {
    seed = 1801;
    const len = Math.round(3 * RATE);
    const fade = Math.round(0.4 * RATE);
    const raw = new Float32Array(len + fade);
    let lp = 0;
    let lp2 = 0;
    for (let i = 0; i < raw.length; i++) {
      const t = (i % len) / len;
      const gust = 0.5 + 0.3 * Math.sin(2 * Math.PI * t) + 0.2 * Math.sin(2 * Math.PI * 3 * t + 2);
      lp += (noise() - lp) * (0.015 + 0.02 * gust);
      lp2 += (lp - lp2) * 0.2;
      raw[i] = lp2 * 3.5 * gust;
    }
    const out = new Float32Array(len);
    for (let i = 0; i < len; i++) out[i] = i < fade ? raw[i] * (i / fade) + raw[len + i] * (1 - i / fade) : raw[i];
    return out.map((s) => s * 0.55);
  },
  // ---- cage football ----
  // kick of a leather ball: short hollow "thock"
  kick: () => {
    seed = 2101;
    const f = bandpass(1800, 1.2);
    return tone(0.09, (t) => 190 * Math.pow(0.5, t / 0.09), decay(0.09, 2.5)).map((s, i) => (s * 0.85 + (i < 260 ? f(noise()) * 1.1 * (1 - i / 260) ** 2 : 0)) * 0.72);
  },
  // referee's pea whistle: bright tone, trilled by the pea
  whistle: () => whistle(0.32),
  // final whistle: two short, one long
  whistle_end: () => concat(whistle(0.16), new Float32Array(Math.round(0.1 * RATE)), whistle(0.16), new Float32Array(Math.round(0.1 * RATE)), whistle(0.9)),
  // ball rattles into the net
  net: () => {
    seed = 2201;
    const hp = highpass(1500);
    const n = Math.round(0.45 * RATE);
    const out = new Float32Array(n);
    for (let i = 0; i < n; i++) {
      const t = i / RATE;
      const env = Math.min(1, t / 0.01) * Math.exp(-t * 7) * (0.7 + 0.3 * Math.sin(2 * Math.PI * 38 * t));
      out[i] = hp(noise()) * env * 0.7;
    }
    return out;
  },
  // ball against the boards: dull bang, the fence above rattles
  board: () => {
    seed = 2301;
    const bp = bandpass(3200, 2.5);
    const body = tone(0.5, (t) => 120 * Math.pow(0.7, t / 0.5), decay(0.18, 2));
    return body.map((s, i) => {
      const t = i / RATE;
      const rattle = bp(noise()) * Math.exp(-t * 6) * (0.5 + 0.5 * Math.sin(2 * Math.PI * 27 * t)) * 0.9;
      return (s * 0.75 + (i < 200 ? noise() * 0.3 * (1 - i / 200) : 0) + rattle) * 0.68;
    });
  },
  // ball against the post: metallic ring
  post: () => {
    const parts = [[880, 1], [1243, 0.6], [2110, 0.35], [3020, 0.2]];
    const n = Math.round(0.8 * RATE);
    const out = new Float32Array(n);
    for (let i = 0; i < n; i++) {
      const t = i / RATE;
      let s = 0;
      parts.forEach(([f, a], k) => { s += Math.sin(2 * Math.PI * f * t) * a * Math.exp(-t * (4 + k * 3)); });
      out[i] = s * 0.32 * Math.min(1, t / 0.002) + Math.sin(2 * Math.PI * 140 * t) * Math.exp(-t * 30) * 0.4;
    }
    return out;
  },
  // the spectators cheer: many voices (noise through vowel formants), swells up and fades
  cheer: () => crowd(2.6, (t) => Math.min(1, t / 0.25) * (t < 1.2 ? 1 : Math.exp(-(t - 1.2) * 1.6)), 2401, 1.0),
  // "oooh" after a near miss: lower, rising vowel
  ooh: () => crowd(1.3, (t) => Math.min(1, t / 0.2) * Math.exp(-Math.max(0, t - 0.5) * 2.5), 2501, 0.55),
  // murmur of the spectators (loop)
  crowd: () => {
    const len = Math.round(3 * RATE);
    const fade = Math.round(0.5 * RATE);
    const raw = crowd((len + fade) / RATE, (t) => 0.5 + 0.2 * Math.sin(2 * Math.PI * t / 3) + 0.15 * Math.sin(2 * Math.PI * t * 1.7), 2601, 0.3);
    const out = new Float32Array(len);
    for (let i = 0; i < len; i++) out[i] = i < fade ? raw[i] * (i / fade) + raw[len + i] * (1 - i / fade) : raw[i];
    return out;
  },
  // fuse goes in and the power comes back: clunk, rising hum
  power: () => {
    seed = 797;
    const clunk = tone(0.15, (t) => 110 * Math.pow(0.5, t / 0.15), decay(0.15, 2)).map((s, i) => s * 0.8 + (i < 300 ? noise() * 0.4 * (1 - i / 300) : 0));
    const hum = tone(1.2, (t) => 50 + 70 * Math.min(1, t / 0.8), (t) => Math.min(1, t / 0.3) * Math.max(0, 1 - Math.max(0, t - 0.9) / 0.3), saw).map((s) => s * 0.25);
    return concat(clunk, hum);
  },
  // ---- first-person shooter ----
  // rifle shot: sharp crack, a low boom and a rolling echo from the walls
  rifle: () => gunshot(0.9, 3001, { crack: 1.0, boom: 95, body: 0.85, tail: 0.5 }),
  // submachine gun: short, lighter shot (played again for every bullet)
  smg: () => gunshot(0.22, 3002, { crack: 0.8, boom: 140, body: 0.6, tail: 0.15 }),
  // rifle bolt: open (click-slide) and close (slide-clack)
  bolt: () => concat(click(0.03, 3101, 2600, 0.6), slide(0.09, 3102, 0.25), silence(0.12), slide(0.07, 3103, 0.22), click(0.05, 3104, 1800, 0.75)),
  // new magazine: out, in, cocking handle
  reload: () => concat(click(0.04, 3201, 1500, 0.5), silence(0.25), slide(0.05, 3202, 0.2), click(0.05, 3203, 1200, 0.8), silence(0.18), click(0.03, 3204, 2400, 0.55), slide(0.06, 3205, 0.25), click(0.04, 3206, 2000, 0.65)),
  // trigger on an empty chamber
  empty: () => click(0.04, 3301, 3200, 0.45),
  // bullet strikes stone and whines away
  ricochet: () => {
    seed = 3401;
    const hit = click(0.03, 3402, 2200, 0.5);
    const whine = tone(0.32, (t) => 3400 * Math.pow(0.55, t / 0.32) + 200 * Math.sin(2 * Math.PI * 40 * t), (t) => Math.min(1, t / 0.01) * (1 - t / 0.32) ** 2).map((s) => s * 0.22);
    return concat(hit, whine);
  },
  // grenade / demolition charge: hard bang, then a long rumble with falling debris
  blast: () => {
    seed = 3501;
    const n = Math.round(1.8 * RATE);
    const out = new Float32Array(n);
    let lp = 0;
    let lp2 = 0;
    let ph = 0;
    for (let i = 0; i < n; i++) {
      const t = i / RATE;
      const k = t / 1.8;
      lp += (noise() - lp) * (0.7 * Math.exp(-t * 6) + 0.05);
      lp2 += (lp - lp2) * 0.3;
      ph += (60 * Math.pow(0.45, k)) / RATE;
      const debris = t > 0.35 && noise() > 0.9993 ? 1 : 0;
      out[i] = (lp2 * 1.6 * Math.exp(-t * 2.2) + Math.sin(2 * Math.PI * ph) * 0.7 * Math.exp(-t * 3) + debris * 0.4) * Math.min(1, t / 0.002);
    }
    return out.map((s) => Math.max(-1, Math.min(1, s * 0.9)));
  },
  // grenade hits the floor
  clink: () => concat(click(0.06, 3601, 900, 0.6), tone(0.12, () => 1700, decay(0.12, 3)).map((s) => s * 0.15)),
  // short cry of a hit soldier (vowel formants on a falling pitch)
  grunt: () => voice(0.32, 3701, (t) => 165 - 60 * t, 1.0),
  // longer cry when he falls
  cry: () => voice(0.7, 3702, (t) => 210 - 120 * t, 0.9),
  // the player is hit: dull thump and a short breath
  hurt2: () => {
    seed = 3801;
    const thump = tone(0.12, (t) => 90 * Math.pow(0.5, t / 0.12), decay(0.12, 2)).map((s) => s * 0.9);
    return concat(thump, voice(0.18, 3802, (t) => 130 - 40 * t, 0.6));
  },
  // timer of a demolition charge
  beep: () => tone(0.07, () => 1760, (t) => Math.min(1, t / 0.003) * (t < 0.06 ? 1 : (0.07 - t) / 0.01), sq).map((s) => s * 0.25),
  // radio message in Morse code: "KM" twice (dah-di-dah dah-dah)
  morse: () => {
    const parts = [];
    const dit = 0.07;
    const sym = { '-': 3 * dit, '.': dit };
    for (let r = 0; r < 2; r++) {
      for (const letter of ['-.-', '--']) {
        for (const s of letter) {
          parts.push(tone(sym[s], () => 760, (t) => Math.min(1, t / 0.004) * Math.min(1, (sym[s] - t) / 0.004), Math.sin).map((x) => x * 0.4));
          parts.push(silence(dit));
        }
        parts.push(silence(dit * 2));
      }
      parts.push(silence(dit * 4));
    }
    return concat(...parts);
  },
  // alarm siren on the fortress (loop)
  alarm: () => {
    const len = 1.6;
    return tone(len, (t) => 520 + 380 * (0.5 - 0.5 * Math.cos((2 * Math.PI * t) / len)), () => 1, (ph) => Math.sin(2 * Math.PI * ph) * 0.7 + Math.sin(6 * Math.PI * ph) * 0.2).map((s) => s * 0.3);
  },
  // surf and wind at the coast (loop)
  surf: () => {
    seed = 3901;
    const len = Math.round(4 * RATE);
    const fade = Math.round(0.5 * RATE);
    const raw = new Float32Array(len + fade);
    let lp = 0;
    let lp2 = 0;
    for (let i = 0; i < raw.length; i++) {
      const t = (i % len) / len;
      const wave = 0.35 + 0.65 * Math.pow(0.5 - 0.5 * Math.cos(2 * Math.PI * t), 2) + 0.15 * Math.sin(2 * Math.PI * 3 * t + 1);
      lp += (noise() - lp) * (0.04 + 0.12 * wave);
      lp2 += (lp - lp2) * 0.35;
      raw[i] = lp2 * 2.6 * wave;
    }
    const out = new Float32Array(len);
    for (let i = 0; i < len; i++) out[i] = i < fade ? raw[i] * (i / fade) + raw[len + i] * (1 - i / fade) : raw[i];
    return out.map((s) => s * 0.6);
  },
  // ---- Jump'n'Run (NACHTLICHT) ----
  // spark collected: two quick bright bell notes
  spark: () => concat(tone(0.035, () => 1568, attackDecay(0.035, 0.001), tri), tone(0.14, () => 2349, decay(0.14, 2), tri)).map((s) => s * 0.45),
  // star collected: rising sparkling arpeggio
  star: () => concat(...[1047, 1319, 1568, 2093, 2637].map((f, i) => tone(i === 4 ? 0.35 : 0.05, () => f, i === 4 ? decay(0.35, 2) : attackDecay(0.05), tri))).map((s, i) => (s + Math.sin((2 * Math.PI * 3136 * i) / RATE) * 0.15 * Math.max(0, 1 - i / 13000)) * 0.5),
  // stomping on an enemy: low squash plus a short upward blip
  stomp: () => {
    seed = 4001;
    const thump = tone(0.07, (t) => 220 - 1400 * t, attackDecay(0.07, 0.001), sq).map((s) => s * 0.35 + noise() * 0.1);
    return concat(thump, tone(0.08, (t) => 600 + 3000 * t, attackDecay(0.08), sq).map((s) => s * 0.2));
  },
  // spring: wobbling "boing"
  boing: () => tone(0.4, (t) => (180 + 500 * t) * (1 + 0.12 * Math.sin(2 * Math.PI * 22 * t)), decay(0.4, 1.5), tri).map((s) => s * 0.6),
  // a lamp catches fire: soft whoosh, then a warm chord
  ignite: () => {
    seed = 4002;
    const n = Math.round(0.22 * RATE);
    const whoosh = new Float32Array(n);
    let lp = 0;
    for (let i = 0; i < n; i++) {
      const t = i / n;
      lp += (noise() - lp) * (0.05 + 0.3 * t);
      whoosh[i] = lp * Math.sin(Math.PI * t) * 1.4;
    }
    const chord = tone(0.6, () => 523, decay(0.6, 2), tri).map((s, i) => (s + Math.sin((2 * Math.PI * 659 * i) / RATE) * 0.7 + Math.sin((2 * Math.PI * 784 * i) / RATE) * 0.5) * decay(0.6, 2)(i / RATE));
    return concat(whoosh, chord).map((s) => s * 0.35);
  },
  // crumbling stone: rumbling low noise with crackles
  crumble: () => {
    seed = 4003;
    const n = Math.round(0.45 * RATE);
    const out = new Float32Array(n);
    let lp = 0;
    for (let i = 0; i < n; i++) {
      const t = i / n;
      lp += (noise() - lp) * 0.08;
      const crack = noise() > 0.995 ? 0.8 : 0;
      out[i] = (lp * 2.2 + crack) * (1 - t) ** 1.5;
    }
    return out.map((s) => s * 0.6);
  },
  // falling into the water
  splash: () => {
    seed = 4004;
    const n = Math.round(0.5 * RATE);
    const out = new Float32Array(n);
    let lp = 0;
    let hp = 0;
    for (let i = 0; i < n; i++) {
      const t = i / n;
      const x = noise();
      lp += (x - lp) * (0.5 - 0.4 * t);
      hp = lp - hp * 0.2;
      out[i] = hp * Math.min(1, t * 40) * (1 - t) ** 2 + Math.sin(2 * Math.PI * (300 - 200 * t) * i / RATE) * 0.15 * (1 - t);
    }
    return out.map((s) => s * 0.8);
  },
  // level cleared: little major fanfare
  fanfare: () => concat(...[[523, 0.1], [659, 0.1], [784, 0.1], [1047, 0.22], [784, 0.1], [1047, 0.5]].map(([f, d]) =>
    tone(d, () => f, attackDecay(d, 0.004), sq).map((s, i) => s * 0.6 + Math.sin((2 * Math.PI * f * 0.5 * i) / RATE) * 0.3 * attackDecay(d, 0.004)(i / RATE)))).map((s) => s * 0.3),
  // --- Puzzle (LICHTWEG) ---
  // setting a piece down: a soft knock on stone and a glassy ping
  place: () => {
    seed = 5001;
    const knock = tone(0.06, (t) => 300 - 1500 * t, attackDecay(0.06, 0.001)).map((s) => s * 0.5 + noise() * 0.08);
    return mixInto(knock, tone(0.22, () => 1760, decay(0.22, 3)).map((s) => s * 0.22), 0.01);
  },
  // turning a piece: two ratchet clicks
  turn: () => concat(click(0.025, 5002, 2400, 0.55), silence(0.03), click(0.03, 5003, 2000, 0.6)),
  // lifting a piece back up: a rising pop
  lift: () => tone(0.09, (t) => 500 + 4000 * t, attackDecay(0.09, 0.002), tri).map((s) => s * 0.4),
  // a crystal lights up: bell triad with a shimmer
  chime: () => {
    const n = Math.round(0.9 * RATE);
    const out = new Float32Array(n);
    [[1319, 0], [1661, 0.05], [1976, 0.1], [2637, 0.15]].forEach(([f, at]) => {
      const s0 = Math.round(at * RATE);
      for (let i = s0; i < n; i++) {
        const t = (i - s0) / RATE;
        out[i] += (Math.sin(2 * Math.PI * f * t) * 0.8 + Math.sin(2 * Math.PI * f * 2.76 * t) * 0.15) * Math.exp(-t * 4.5) * Math.min(1, t / 0.003) * 0.16;
      }
    });
    return out;
  },
  // undo: a falling sweep
  undo: () => tone(0.14, (t) => 1400 * Math.pow(0.3, t / 0.14), attackDecay(0.14, 0.003), tri).map((s) => s * 0.35),
  // not possible: a short low buzz
  deny: () => tone(0.13, () => 130, attackDecay(0.13, 0.003), sq).map((s) => s * 0.2),
  // puzzle solved: harp run up, then a bright chord
  // shoot'em-up: the player's rapid fire (quiet, it repeats ten times a second)
  zap: () => {
    seed = 6101;
    const hp = highpass(2500);
    return tone(0.06, (t) => 2200 * Math.pow(0.45, t / 0.06), attackDecay(0.06, 0.001), sq).map((v, i) => (v * 0.12 + hp(noise()) * 0.1 * Math.max(0, 1 - i / 900)));
  },
  // a shot hits armour: short metallic tick
  tink: () => concat(click(0.02, 6201, 3400, 0.5), tone(0.05, () => 2600, decay(0.05, 3), tri).map((v) => v * 0.12)),
  solved: () => {
    const run = concat(...[784, 988, 1175, 1319, 1568, 1976, 2349].map((f) => tone(0.055, () => f, decay(0.2, 2), tri).map((s) => s * 0.4)));
    const n = Math.round(1.3 * RATE);
    const chord = new Float32Array(n);
    [1568, 1976, 2349, 3136].forEach((f, k) => {
      for (let i = 0; i < n; i++) {
        const t = i / RATE;
        chord[i] += Math.sin(2 * Math.PI * f * t + k) * Math.exp(-t * 2.6) * Math.min(1, t / 0.01) * 0.13;
      }
    });
    return concat(run, chord);
  },
};

/** b added onto a, starting `at` seconds in (the result is as long as needed) */
function mixInto(a, b, at) {
  const s0 = Math.round(at * RATE);
  const out = new Float32Array(Math.max(a.length, s0 + b.length));
  out.set(a);
  b.forEach((s, i) => { out[s0 + i] += s; });
  return out;
}

function silence(seconds) {
  return new Float32Array(Math.round(seconds * RATE));
}

/** Gunshot: crack (filtered noise), low boom and an echo tail; length in seconds. */
function gunshot(len, s0, { crack, boom, body, tail }) {
  seed = s0;
  const n = Math.round(len * RATE);
  const out = new Float32Array(n);
  const hp = highpass(1500);
  let lp = 0;
  let ph = 0;
  for (let i = 0; i < n; i++) {
    const t = i / RATE;
    const x = noise();
    lp += (x - lp) * (0.5 * Math.exp(-t * 25) + 0.06);
    ph += (boom * Math.pow(0.5, t / 0.08)) / RATE;
    const c = hp(x) * crack * Math.exp(-t * 90);
    const b = (lp * body + Math.sin(2 * Math.PI * ph) * 0.6) * Math.exp(-t * 14);
    const echo = lp * tail * Math.exp(-t * 4.5) * (0.6 + 0.4 * Math.sin(2 * Math.PI * 7 * t));
    out[i] = (c + b + echo) * Math.min(1, t / 0.0008);
  }
  return out.map((s) => Math.max(-1, Math.min(1, s * 0.95)));
}

/** Short metallic click with a resonance at f. */
function click(seconds, s0, f, level) {
  seed = s0;
  const bp = bandpass(f, 4);
  return tone(seconds, () => f * 0.5, decay(seconds, 4)).map((s, i) => (s * 0.3 + bp(noise()) * 2.5) * Math.max(0, 1 - i / (seconds * RATE)) ** 3 * level);
}

/** Metal sliding on metal. */
function slide(seconds, s0, level) {
  seed = s0;
  const bp = bandpass(3500, 1.5);
  const n = Math.round(seconds * RATE);
  return Float32Array.from({ length: n }, (_, i) => bp(noise()) * level * 2 * Math.sin((Math.PI * i) / n));
}

/** Rough vocal sound: a pulse train through two formants ("uh"/"ah"). */
function voice(seconds, s0, pitch, level) {
  seed = s0;
  const n = Math.round(seconds * RATE);
  const out = new Float32Array(n);
  const f1 = bandpass(650, 3);
  const f2 = bandpass(1100, 4);
  let ph = 0;
  for (let i = 0; i < n; i++) {
    const t = i / RATE;
    ph += pitch(t / seconds) / RATE;
    const pulse = (ph % 1) < 0.08 ? 1 : 0;
    const x = pulse + noise() * 0.12;
    const env = Math.min(1, t / 0.03) * Math.max(0, 1 - t / seconds) ** 1.2;
    out[i] = (f1(x) * 1.2 + f2(x) * 0.7) * env * level * 2.2;
  }
  return out.map((s) => Math.max(-1, Math.min(1, s)));
}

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
