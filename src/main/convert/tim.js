'use strict';
// Image <-> TIM (PlayStation texture image) conversion.
const { TO5, pack15, medianCut, mapPixels } = require('./quantize');
const { tr } = require('../i18n');

const VRAM_W = 1024; // in 16-bit units
const VRAM_H = 512;
const STP = 0x8000;

/** Halfwords (16-bit VRAM units) occupied by one row of `width` pixels. */
function halfwordsFor(width, bpp) {
  if (bpp === 4) return Math.ceil(width / 4);
  if (bpp === 8) return Math.ceil(width / 2);
  return width;
}

/** Width in VRAM halfwords covered by one texture page for a depth. */
function tpageSpan(bpp) {
  return bpp === 4 ? 64 : bpp === 8 ? 128 : 256;
}

function isTransparent(rgba, i, mode, threshold) {
  const a = rgba[i * 4 + 3];
  if (mode === 'none') return false;
  if (a < threshold) return true;
  const r = rgba[i * 4];
  const g = rgba[i * 4 + 1];
  const b = rgba[i * 4 + 2];
  if (mode === 'black') return TO5[r] === 0 && TO5[g] === 0 && TO5[b] === 0;
  if (mode === 'magenta') return r >= 248 && g <= 7 && b >= 248;
  return false;
}

/** Validate VRAM placement and return human-readable warnings (German, shown in the UI). */
function vramWarnings({ bpp, x, y, clutX, clutY, multiPage = false }, width, height) {
  const w = [];
  const hw = halfwordsFor(width, bpp);
  if (x < 0 || y < 0 || x + hw > VRAM_W || y + height > VRAM_H) {
    w.push(tr('Bild ({x},{y} {hw}×{height}) liegt außerhalb des VRAM (1024×512).', { x, y, hw, height }));
  }
  const span = tpageSpan(bpp);
  // multiPage: the image is drawn in strips (e.g. a 320x240 background), crossing pages is intended
  if (!multiPage && (x % 64) + hw > span) {
    w.push(tr('Bild überschreitet die Texture-Page horizontal (max. {span} Halbwörter ab x={page}). Als Textur nur teilweise nutzbar.', { span, page: Math.floor(x / 64) * 64 }));
  }
  if (!multiPage && (y % 256) + height > 256) {
    w.push(tr('Bild überschreitet die Texture-Page vertikal (Grenze bei y=256).'));
  }
  if (bpp !== 16) {
    const colors = bpp === 4 ? 16 : 256;
    if (clutX % 16 !== 0) w.push(tr('CLUT-X ({clutX}) muss ein Vielfaches von 16 sein.', { clutX }));
    if (clutX < 0 || clutY < 0 || clutX + colors > VRAM_W || clutY >= VRAM_H) w.push(tr('CLUT liegt außerhalb des VRAM.'));
    if (rectsOverlap([x, y, hw, height], [clutX, clutY, colors, 1])) w.push(tr('CLUT überlappt die Bilddaten.'));
  }
  return w;
}

function rectsOverlap(a, b) {
  return a[0] < b[0] + b[2] && b[0] < a[0] + a[2] && a[1] < b[1] + b[3] && b[1] < a[1] + a[3];
}

/**
 * Encode an RGBA image as TIM.
 * opts: { bpp: 4|8|16, x, y, clutX, clutY, transparency: 'alpha'|'black'|'magenta'|'none',
 *         semiTransparent: bool, dither: bool, alphaThreshold, multiPage: bool }
 * @returns {{buffer: Buffer, info: object}}
 */
function encodeTim(img, opts = {}) {
  const bpp = Number(opts.bpp || 16);
  if (![4, 8, 16].includes(bpp)) throw new Error(tr('Ungültige Farbtiefe {bpp}', { bpp: opts.bpp }));
  const { width, height, rgba } = img;
  const x = opts.x | 0;
  const y = opts.y | 0;
  const clutX = opts.clutX | 0;
  const clutY = opts.clutY | 0;
  const mode = opts.transparency || 'alpha';
  const threshold = opts.alphaThreshold ?? 128;
  const stpBit = opts.semiTransparent ? STP : 0;

  const n = width * height;
  const opaque = new Uint8Array(n);
  let transparentCount = 0;
  for (let i = 0; i < n; i++) {
    if (isTransparent(rgba, i, mode, threshold)) transparentCount++;
    else opaque[i] = 1;
  }

  // 15-bit colour of an opaque pixel, never 0x0000 (that value means "transparent" on the GPU)
  const vramColor = (c15) => (c15 === 0 ? STP : c15 | stpBit);

  const hw = halfwordsFor(width, bpp);
  const info = { bpp, width, height, x, y, clutX, clutY, halfwords: hw, transparentPixels: transparentCount };
  info.warnings = vramWarnings({ bpp, x, y, clutX, clutY, multiPage: Boolean(opts.multiPage) }, width, height);

  let clutBlock = null;
  let pixels;

  if (bpp === 16) {
    pixels = Buffer.alloc(hw * height * 2);
    for (let i = 0; i < n; i++) {
      const v = opaque[i] ? vramColor(pack15(TO5[rgba[i * 4]], TO5[rgba[i * 4 + 1]], TO5[rgba[i * 4 + 2]])) : 0;
      pixels.writeUInt16LE(v, i * 2);
    }
  } else {
    const maxColors = bpp === 4 ? 16 : 256;
    const reserve = transparentCount > 0 || width % (bpp === 4 ? 4 : 2) !== 0 ? 1 : 0;
    const hist = new Uint32Array(32768);
    let uniqueBefore = 0;
    for (let i = 0; i < n; i++) {
      if (!opaque[i]) continue;
      const c = pack15(TO5[rgba[i * 4]], TO5[rgba[i * 4 + 1]], TO5[rgba[i * 4 + 2]]);
      if (!hist[c]) uniqueBefore++;
      hist[c]++;
    }
    const palette = medianCut(hist, maxColors - reserve);
    const exact = uniqueBefore <= maxColors - reserve;
    const indices = mapPixels(img, opaque, palette, Boolean(opts.dither) && !exact);
    info.colors = palette.length;
    info.sourceColors = uniqueBefore;
    info.reduced = !exact;

    // CLUT: index 0 = transparent when needed
    const clut = new Uint16Array(maxColors);
    palette.forEach((c, i) => {
      clut[i + reserve] = vramColor(c);
    });
    clutBlock = Buffer.alloc(12 + maxColors * 2);
    clutBlock.writeUInt32LE(12 + maxColors * 2, 0);
    clutBlock.writeUInt16LE(clutX, 4);
    clutBlock.writeUInt16LE(clutY, 6);
    clutBlock.writeUInt16LE(maxColors, 8);
    clutBlock.writeUInt16LE(1, 10);
    for (let i = 0; i < maxColors; i++) clutBlock.writeUInt16LE(clut[i], 12 + i * 2);

    pixels = Buffer.alloc(hw * height * 2);
    const perHalfword = bpp === 4 ? 4 : 2;
    const rowPixels = hw * perHalfword;
    for (let yy = 0; yy < height; yy++) {
      for (let xx = 0; xx < rowPixels; xx++) {
        let idx = 0;
        if (xx < width) {
          const v = indices[yy * width + xx];
          idx = v < 0 ? 0 : v + reserve;
        }
        const off = yy * hw * 2;
        if (bpp === 8) pixels[off + xx] = idx;
        else {
          const byte = off + (xx >> 1);
          // left pixel in the low nibble
          pixels[byte] |= (xx & 1) === 0 ? idx & 15 : (idx & 15) << 4;
        }
      }
    }
  }

  const header = Buffer.alloc(8);
  header.writeUInt32LE(0x10, 0);
  header.writeUInt32LE((bpp === 4 ? 0 : bpp === 8 ? 1 : 2) | (clutBlock ? 8 : 0), 4);
  const pixHeader = Buffer.alloc(12);
  pixHeader.writeUInt32LE(12 + pixels.length, 0);
  pixHeader.writeUInt16LE(x, 4);
  pixHeader.writeUInt16LE(y, 6);
  pixHeader.writeUInt16LE(hw, 8);
  pixHeader.writeUInt16LE(height, 10);
  const parts = [header];
  if (clutBlock) parts.push(clutBlock);
  parts.push(pixHeader, pixels);
  const buffer = Buffer.concat(parts);
  info.size = buffer.length;
  return { buffer, info };
}

function color15ToRgba(c) {
  const r = c & 31;
  const g = (c >> 5) & 31;
  const b = (c >> 10) & 31;
  return [(r * 255) / 31, (g * 255) / 31, (b * 255) / 31, c === 0 ? 0 : 255].map(Math.round);
}

/** Decode a TIM file (4/8/16 bpp) into RGBA for previews. */
function decodeTim(buf) {
  if (buf.length < 8 || buf.readUInt32LE(0) !== 0x10) throw new Error('Keine TIM-Datei');
  const flags = buf.readUInt32LE(4);
  const pmode = flags & 7;
  const bpp = [4, 8, 16, 24][pmode];
  if (!bpp || bpp === 24) throw new Error(tr('Nur 4/8/16-bit TIMs werden unterstützt'));
  let pos = 8;
  let clut = null;
  let clutX = 0;
  let clutY = 0;
  if (flags & 8) {
    const len = buf.readUInt32LE(pos);
    clutX = buf.readUInt16LE(pos + 4);
    clutY = buf.readUInt16LE(pos + 6);
    const cw = buf.readUInt16LE(pos + 8);
    clut = [];
    for (let i = 0; i < cw; i++) clut.push(buf.readUInt16LE(pos + 12 + i * 2));
    pos += len;
  }
  const x = buf.readUInt16LE(pos + 4);
  const y = buf.readUInt16LE(pos + 6);
  const hw = buf.readUInt16LE(pos + 8);
  const height = buf.readUInt16LE(pos + 10);
  const data = buf.subarray(pos + 12);
  const width = bpp === 4 ? hw * 4 : bpp === 8 ? hw * 2 : hw;
  const rgba = new Uint8Array(width * height * 4);
  for (let yy = 0; yy < height; yy++) {
    for (let xx = 0; xx < width; xx++) {
      let c;
      if (bpp === 16) c = data.readUInt16LE((yy * hw + xx) * 2);
      else if (bpp === 8) c = clut[data[yy * hw * 2 + xx]] ?? 0;
      else {
        const byte = data[yy * hw * 2 + (xx >> 1)];
        c = clut[(xx & 1) === 0 ? byte & 15 : byte >> 4] ?? 0;
      }
      const o = (yy * width + xx) * 4;
      const [r, g, b, a] = color15ToRgba(c);
      rgba[o] = r;
      rgba[o + 1] = g;
      rgba[o + 2] = b;
      rgba[o + 3] = a;
    }
  }
  return { width, height, rgba, bpp, x, y, halfwords: hw, clutX, clutY, clut };
}

/** Read only the placement header of a TIM (cheap, for VRAM maps). */
function readTimHeader(buf) {
  const flags = buf.readUInt32LE(4);
  const bpp = [4, 8, 16, 24][flags & 7];
  let pos = 8;
  let clutRect = null;
  if (flags & 8) {
    const len = buf.readUInt32LE(pos);
    clutRect = [buf.readUInt16LE(pos + 4), buf.readUInt16LE(pos + 6), buf.readUInt16LE(pos + 8), buf.readUInt16LE(pos + 10)];
    pos += len;
  }
  return {
    bpp,
    rect: [buf.readUInt16LE(pos + 4), buf.readUInt16LE(pos + 6), buf.readUInt16LE(pos + 8), buf.readUInt16LE(pos + 10)],
    clutRect,
  };
}

module.exports = { encodeTim, decodeTim, readTimHeader, vramWarnings, halfwordsFor, tpageSpan, rectsOverlap, VRAM_W, VRAM_H };
