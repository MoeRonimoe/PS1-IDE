'use strict';
// Palette reduction for 4bpp/8bpp TIMs. Works in the PS1's native 5:5:5 colour space.

/** 8-bit channel -> 5-bit channel (rounded). */
const TO5 = new Uint8Array(256);
for (let i = 0; i < 256; i++) TO5[i] = Math.round((i * 31) / 255);

function pack15(r5, g5, b5) {
  return r5 | (g5 << 5) | (b5 << 10);
}

/**
 * Median cut over a 15-bit colour histogram.
 * @param {Uint32Array} hist  counts indexed by packed 15-bit colour
 * @param {number} maxColors
 * @returns {number[]} palette of packed 15-bit colours
 */
function medianCut(hist, maxColors) {
  const colors = [];
  for (let c = 0; c < 32768; c++) if (hist[c]) colors.push(c);
  if (colors.length <= maxColors) return colors;

  const ch = (c, k) => (c >> (k * 5)) & 31;
  const makeBox = (list) => {
    let min = [31, 31, 31];
    let max = [0, 0, 0];
    let count = 0;
    for (const c of list) {
      for (let k = 0; k < 3; k++) {
        const v = ch(c, k);
        if (v < min[k]) min[k] = v;
        if (v > max[k]) max[k] = v;
      }
      count += hist[c];
    }
    const ranges = [max[0] - min[0], max[1] - min[1], max[2] - min[2]];
    // weight green a little higher: the eye is most sensitive to it
    const weighted = [ranges[0] * 1.0, ranges[1] * 1.2, ranges[2] * 0.8];
    const axis = weighted.indexOf(Math.max(...weighted));
    return { list, count, axis, range: ranges[axis] };
  };

  const boxes = [makeBox(colors)];
  while (boxes.length < maxColors) {
    // split the box with the largest (pixel count x spread)
    let best = -1;
    let bestScore = -1;
    boxes.forEach((b, i) => {
      if (b.list.length < 2 || b.range === 0) return;
      const score = b.range * Math.sqrt(b.count);
      if (score > bestScore) {
        bestScore = score;
        best = i;
      }
    });
    if (best < 0) break;
    const box = boxes[best];
    const sorted = box.list.slice().sort((a, b) => ch(a, box.axis) - ch(b, box.axis));
    let acc = 0;
    let cut = 1;
    for (let i = 0; i < sorted.length - 1; i++) {
      acc += hist[sorted[i]];
      if (acc >= box.count / 2) {
        cut = i + 1;
        break;
      }
      cut = i + 1;
    }
    boxes.splice(best, 1, makeBox(sorted.slice(0, cut)), makeBox(sorted.slice(cut)));
  }

  return boxes.map((b) => {
    let r = 0, g = 0, bl = 0;
    for (const c of b.list) {
      const n = hist[c];
      r += ch(c, 0) * n;
      g += ch(c, 1) * n;
      bl += ch(c, 2) * n;
    }
    return pack15(Math.round(r / b.count), Math.round(g / b.count), Math.round(bl / b.count));
  });
}

function nearest(palette, r, g, b) {
  let best = 0;
  let bestD = Infinity;
  for (let i = 0; i < palette.length; i++) {
    const c = palette[i];
    const dr = (c & 31) - r;
    const dg = ((c >> 5) & 31) - g;
    const db = ((c >> 10) & 31) - b;
    const d = dr * dr * 3 + dg * dg * 4 + db * db * 2;
    if (d < bestD) {
      bestD = d;
      best = i;
      if (d === 0) break;
    }
  }
  return best;
}

/**
 * Map opaque pixels to palette indices.
 * @param {object} img {width,height,rgba}
 * @param {Uint8Array} opaqueMask 1 = pixel is opaque
 * @param {number[]} palette packed 15-bit colours
 * @param {boolean} dither Floyd-Steinberg error diffusion
 * @returns {Int16Array} palette index per pixel (-1 for transparent)
 */
function mapPixels(img, opaqueMask, palette, dither) {
  const { width, height, rgba } = img;
  const out = new Int16Array(width * height).fill(-1);
  if (!dither) {
    const cache = new Int16Array(32768).fill(-1);
    for (let i = 0; i < width * height; i++) {
      if (!opaqueMask[i]) continue;
      const r = TO5[rgba[i * 4]];
      const g = TO5[rgba[i * 4 + 1]];
      const b = TO5[rgba[i * 4 + 2]];
      const key = pack15(r, g, b);
      if (cache[key] < 0) cache[key] = nearest(palette, r, g, b);
      out[i] = cache[key];
    }
    return out;
  }
  // error buffers in 5-bit units (float)
  const err = new Float32Array(width * height * 3);
  for (let i = 0; i < width * height; i++) {
    err[i * 3] = (rgba[i * 4] * 31) / 255;
    err[i * 3 + 1] = (rgba[i * 4 + 1] * 31) / 255;
    err[i * 3 + 2] = (rgba[i * 4 + 2] * 31) / 255;
  }
  const spread = (x, y, er, eg, eb, f) => {
    if (x < 0 || x >= width || y >= height) return;
    const j = y * width + x;
    if (!opaqueMask[j]) return;
    err[j * 3] += er * f;
    err[j * 3 + 1] += eg * f;
    err[j * 3 + 2] += eb * f;
  };
  for (let y = 0; y < height; y++) {
    for (let x = 0; x < width; x++) {
      const i = y * width + x;
      if (!opaqueMask[i]) continue;
      const r = Math.min(31, Math.max(0, err[i * 3]));
      const g = Math.min(31, Math.max(0, err[i * 3 + 1]));
      const b = Math.min(31, Math.max(0, err[i * 3 + 2]));
      const idx = nearest(palette, Math.round(r), Math.round(g), Math.round(b));
      out[i] = idx;
      const c = palette[idx];
      const er = r - (c & 31);
      const eg = g - ((c >> 5) & 31);
      const eb = b - ((c >> 10) & 31);
      spread(x + 1, y, er, eg, eb, 7 / 16);
      spread(x - 1, y + 1, er, eg, eb, 3 / 16);
      spread(x, y + 1, er, eg, eb, 5 / 16);
      spread(x + 1, y + 1, er, eg, eb, 1 / 16);
    }
  }
  return out;
}

module.exports = { TO5, pack15, medianCut, mapPixels };
