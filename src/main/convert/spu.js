'use strict';
// Sound chip (SPU) helpers for the SoundFont converter: ADPCM encoding and decoding, resampling
// with loops, and the ADSR register values for SoundFont volume envelopes.
//
// SPU ADPCM: blocks of 16 bytes for 28 samples. Byte 0 = filter << 4 | shift, byte 1 = flags
// (1 = loop end: jump to the repeat address, 2 = repeat: keep playing there (without it the
// voice is muted), 4 = loop start: this block becomes the repeat address), then 14 bytes with
// 28 signed 4-bit values, low nibble first.

const FILTERS = [[0, 0], [60, 0], [115, -52], [98, -55], [122, -60]];
const BLOCK = 28;
const SPU_RATE = 44100;

function clamp16(v) {
  return v < -32768 ? -32768 : v > 32767 ? 32767 : v;
}

/** Decoded value of one nibble (what the SPU computes). */
function decodeOne(nib, shift, f, s1, s2) {
  const t = nib >= 8 ? nib - 16 : nib;
  return clamp16(((t << 12) >> shift) + ((s1 * f[0] + s2 * f[1] + 32) >> 6));
}

/**
 * Encode one block with a given filter; returns { err, shift, nibbles, s1, s2 } for the best
 * shift (squared error over the block, with the decoder's state carried along).
 */
function encodeBlockFilter(pcm, pos, filter, s1In, s2In) {
  const f = FILTERS[filter];
  let best = null;
  for (let shift = 0; shift <= 12; shift++) {
    let s1 = s1In, s2 = s2In, err = 0;
    const nibbles = new Array(BLOCK);
    const step = 1 << (12 - shift);
    for (let i = 0; i < BLOCK; i++) {
      const x = pcm[pos + i] || 0;
      const pred = (s1 * f[0] + s2 * f[1] + 32) >> 6;
      let q = Math.round((x - pred) / step);
      if (q < -8) q = -8;
      if (q > 7) q = 7;
      const nib = q & 15;
      const y = decodeOne(nib, shift, f, s1, s2);
      const d = x - y;
      err += d * d;
      if (best && err >= best.err) break;
      nibbles[i] = nib;
      s2 = s1;
      s1 = y;
    }
    if (!best || err < best.err) best = { err, shift, nibbles, s1, s2 };
  }
  return best;
}

/**
 * PCM (Int16Array or array of numbers, length padded to 28) -> SPU ADPCM Buffer.
 * loopBlock = block index where the loop starts (-1 = no loop: the last block mutes the voice).
 * The loop start block uses filter 0, so it decodes the same after the jump back.
 */
function encodeAdpcm(pcm, loopBlock = -1) {
  const n = Math.max(1, Math.ceil(pcm.length / BLOCK));
  const out = Buffer.alloc(n * 16);
  let s1 = 0, s2 = 0;
  for (let b = 0; b < n; b++) {
    let best = null, bestFilter = 0;
    const filters = b === loopBlock || b === 0 ? [0] : [0, 1, 2, 3, 4];
    for (const filter of filters) {
      const r = encodeBlockFilter(pcm, b * BLOCK, filter, s1, s2);
      if (!best || r.err < best.err) { best = r; bestFilter = filter; }
    }
    const o = b * 16;
    out[o] = (bestFilter << 4) | best.shift;
    let flags = 0;
    if (b === loopBlock) flags |= 4;
    if (b === n - 1) flags |= loopBlock >= 0 ? 3 : 1;
    out[o + 1] = flags;
    for (let i = 0; i < BLOCK; i += 2) out[o + 2 + i / 2] = best.nibbles[i] | (best.nibbles[i + 1] << 4);
    s1 = best.s1;
    s2 = best.s2;
  }
  return out;
}

/** SPU ADPCM -> Int16Array (one pass, without following the loop). */
function decodeAdpcm(buf) {
  const n = Math.floor(buf.length / 16);
  const out = new Int16Array(n * BLOCK);
  let s1 = 0, s2 = 0;
  for (let b = 0; b < n; b++) {
    const o = b * 16;
    let shift = buf[o] & 15;
    if (shift > 12) shift = 9;
    const f = FILTERS[Math.min(4, buf[o] >> 4)];
    for (let i = 0; i < BLOCK; i++) {
      const byte = buf[o + 2 + (i >> 1)];
      const nib = i & 1 ? byte >> 4 : byte & 15;
      const y = decodeOne(nib, shift, f, s1, s2);
      out[b * BLOCK + i] = y;
      s2 = s1;
      s1 = y;
    }
  }
  return out;
}

// ---- resampling ------------------------------------------------------------------------------

const TAPS = 8; // half width of the windowed sinc in input samples (at cutoff 1)

function sinc(x) {
  if (Math.abs(x) < 1e-9) return 1;
  const p = Math.PI * x;
  return Math.sin(p) / p;
}

/**
 * Value of the band-limited signal at position t. get(i) returns input sample i (it decides
 * about edges and loops), cutoff <= 1 is relative to the input's Nyquist frequency.
 */
function interp(get, t, cutoff) {
  const half = Math.ceil(TAPS / cutoff);
  const c = Math.floor(t);
  let sum = 0, wsum = 0;
  for (let i = c - half + 1; i <= c + half; i++) {
    const x = t - i;
    const w = 0.5 + 0.5 * Math.cos((Math.PI * x) / (half + 1)); // Hann window
    const k = cutoff * sinc(cutoff * x) * w;
    sum += get(i) * k;
    wsum += k;
  }
  return wsum ? sum / wsum : 0;          // normalized: a constant stays the same
}

/**
 * Prepare a sample for the SPU. pcm = Int16Array of the whole sample, rate = its rate,
 * loop = null or { start, end } (end exclusive) in input samples, maxRate = upper limit.
 * Returns { pcm (Int16Array, length a multiple of 28), rate (exact, may be fractional),
 * loopBlock (-1 = none) }. A loop is resampled so its length is a multiple of 28 samples and
 * it starts on a block: the rate is adjusted for that, the pitch stays right because it is
 * computed from the returned rate.
 */
function prepareSample(pcm, rate, loop, maxRate) {
  const n = pcm.length;
  let r = rate > maxRate ? maxRate / rate : 1;
  if (!loop || loop.end - loop.start < 4 || loop.end > n || loop.start < 0) {
    // one-shot
    const outLen = Math.max(1, Math.ceil(n * r));
    const cutoff = Math.min(1, r) * 0.95;
    const get = (i) => (i >= 0 && i < n ? pcm[i] : 0);
    const out = new Int16Array(Math.ceil(outLen / BLOCK) * BLOCK);
    for (let j = 0; j < outLen; j++) out[j] = r === 1 ? get(j) : clamp16(Math.round(interp(get, j / r, cutoff)));
    return { pcm: out, rate: rate * r, loopBlock: -1 };
  }
  const L = loop.end - loop.start;
  const loopOut = Math.max(BLOCK, Math.round((L * r) / BLOCK) * BLOCK);
  r = loopOut / L;
  const cutoff = Math.min(1, r) * 0.95;
  const lsOut = loop.start * r;                     // fractional position of the loop start
  const pad = (BLOCK - (Math.ceil(lsOut) % BLOCK)) % BLOCK;
  const startOut = Math.ceil(lsOut) + pad;          // loop start in the output (on a block)
  const total = startOut + loopOut;
  const out = new Int16Array(total);
  const plain = (i) => (i >= 0 && i < n ? pcm[i] : 0);
  const cyc = (i) => pcm[loop.start + ((((i - loop.start) % L) + L) % L)];
  // before the loop: the output position j maps to input t = (j - pad') / r, so that the loop
  // start (startOut) maps exactly to loop.start
  const shift = startOut - lsOut;
  for (let j = 0; j < startOut; j++) {
    const t = (j - shift) / r;
    out[j] = t < -TAPS ? 0 : clamp16(Math.round(r === 1 && Number.isInteger(t) ? plain(t) : interp(plain, t, cutoff)));
  }
  for (let j = 0; j < loopOut; j++) {
    const t = loop.start + j / r;
    out[startOut + j] = clamp16(Math.round(r === 1 ? cyc(loop.start + j) : interp(cyc, t, cutoff)));
  }
  return { pcm: out, rate: rate * r, loopBlock: startOut / BLOCK };
}

// ---- ADSR ------------------------------------------------------------------------------------

/** SoundFont timecents -> seconds (-32768 = 0). */
function tc2s(tc) {
  return tc <= -32768 ? 0 : Math.pow(2, tc / 1200);
}

/** Linear attack: best shift (0..31) and step (0..3) for a rise time in seconds. */
function attackBits(seconds) {
  const target = seconds * SPU_RATE;
  let best = { sh: 0, st: 0, d: Infinity };
  for (let sh = 0; sh < 32; sh++) {
    for (let st = 0; st < 4; st++) {
      const step = (7 - st) << Math.max(0, 11 - sh);
      const cycles = 1 << Math.max(0, sh - 11);
      const t = Math.ceil(32767 / step) * cycles;
      const d = Math.abs(Math.log((t + 1) / (target + 1)));
      if (d < best.d) best = { sh, st, d };
    }
  }
  return best;
}

/**
 * Exponential decrease: shift for a fall of 96 dB in seconds. The level falls by the factor
 * e every 2^(shift+1) samples.
 */
function expShift(seconds, max) {
  const tau = (seconds * SPU_RATE) / Math.log(Math.pow(10, 96 / 20));
  const sh = Math.round(Math.log2(Math.max(1, tau)) - 1);
  return Math.max(0, Math.min(max, sh));
}

/**
 * SoundFont volume envelope -> SPU ADSR registers.
 * env = { attack, hold, decay, sustain (cB of attenuation), release } with times in seconds.
 * Returns { adsr1, adsr2 }. The SPU has 16 sustain levels; a sustain below 1/16 keeps
 * decaying during the sustain phase (like a plucked string or a piano).
 */
function adsrRegs(env) {
  const a = attackBits(env.attack + (env.hold || 0) * 0.5);
  const dsh = expShift(env.decay, 15);
  const level = Math.pow(10, -Math.max(0, env.sustain) / 200);
  let sl = Math.round(level * 16) - 1;
  let sustainBits;
  if (level < 1 / 16) {
    sl = 0;
    sustainBits = (1 << 15) | (1 << 14) | (Math.min(31, dsh) << 8);      // exponential, down
  } else {
    sl = Math.max(0, Math.min(15, sl));
    sustainBits = (31 << 8) | (3 << 6);                                  // linear, slowest: flat
  }
  const rsh = expShift(env.release, 31);
  const adsr1 = (a.sh << 10) | (a.st << 8) | (dsh << 4) | sl;
  const adsr2 = sustainBits | (1 << 5) | rsh;
  return { adsr1, adsr2 };
}

/** SPU pitch register value for a sample rate (4096 = 44100 Hz). */
function basePitch(rate) {
  return Math.max(1, Math.min(0x3fff, Math.round((rate * 4096) / SPU_RATE)));
}

module.exports = { FILTERS, BLOCK, encodeAdpcm, decodeAdpcm, prepareSample, adsrRegs, attackBits, expShift, tc2s, basePitch };
