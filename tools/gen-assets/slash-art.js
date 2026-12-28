// 2D graphics of the hack'n'slash template MORGENGRAUEN (Nebelfurt at night):
//   assets/logo.png   the title "MORGENGRAUEN" in broken pale letters with a dark red edge and the
//                     glow of the first light behind them (4 bpp)
//   assets/icon.png   16x16 icon of the Memory Card save: the cathedral bell (4 bpp)
//   assets/fx.png     128x80 (8 bpp, black = transparent, semi-transparent): row 0 glow, fog, spark,
//                     flame (32x32 each), row 32 shockwave ring and splinters; row 64 the 16x16
//                     icons tonic, oil, pilgrim token, flame, skull and the lock-on marker
// The town comes from tools/gen-assets/slash-level.js, the figures from models.js.
//   node tools/gen-assets/slash-art.js <template-dir>
'use strict';
const fs = require('fs');
const path = require('path');
const { Canvas, hash, mix } = require('./pixel');

// letters 6 x 9 with a slanted, broken stroke (a little like old print)
const FONT = {
  M: ['#....#', '##..##', '###.##', '#.##.#', '#.##.#', '#....#', '#....#', '#....#', '##..##'],
  O: ['.####.', '##..##', '#....#', '#....#', '#....#', '#....#', '#....#', '##..##', '.####.'],
  R: ['#####.', '##..##', '#....#', '#...##', '#####.', '#.##..', '#..##.', '#...##', '##..##'],
  G: ['.####.', '##..##', '#.....', '#.....', '#..###', '#...##', '#....#', '##..##', '.####.'],
  E: ['######', '##....', '#.....', '#.....', '#####.', '#.....', '#.....', '##....', '######'],
  N: ['##...#', '###..#', '#.#..#', '#.##.#', '#..#.#', '#..###', '#...##', '#....#', '##..##'],
  A: ['..##..', '.####.', '##..##', '#....#', '#....#', '######', '#....#', '#....#', '##..##'],
  U: ['##..##', '#....#', '#....#', '#....#', '#....#', '#....#', '#....#', '##..##', '.####.'],
};

function textMask(str, s, gap) {
  const mask = new Set();
  let cx = 0;
  for (const ch of str) {
    const g = FONT[ch];
    g.forEach((row, gy) => [...row].forEach((p, gx) => {
      if (p !== '#') return;
      // slant: rows lower down move left a little (italic), every font pixel is s x s
      const sl = Math.round((8 - gy) * 0.35 * s * 0.5);
      for (let j = 0; j < s; j++) for (let i = 0; i < s; i++) mask.add(`${cx + gx * s + i + sl},${gy * s + j}`);
    }));
    cx += g[0].length * s + gap;
  }
  return { mask, w: cx - gap + Math.round(8 * 0.35 * s * 0.5) + 1, h: 9 * s };
}

function logo() {
  const { mask, w, h } = textMask('MORGENGRAUEN', 3, 2);
  const pad = 5;
  const cv = new Canvas(Math.min(256, w + pad * 2), h + pad * 2 + 2);
  const has = (x, y) => mask.has(`${x},${y}`);
  const glow = [86, 40, 34, 255];
  const glow2 = [150, 70, 40, 255];
  const edge = [44, 10, 12, 255];
  for (const k of mask) {
    const [x, y] = k.split(',').map(Number);
    for (let dy = -4; dy <= 4; dy++) for (let dx = -4; dx <= 4; dx++) {
      const d = Math.abs(dx) + Math.abs(dy);
      if (d <= 4) cv.set(x + pad + dx, y + pad + dy, d > 2 ? glow : glow2);
    }
  }
  for (const k of mask) {
    const [x, y] = k.split(',').map(Number);
    for (let dy = -1; dy <= 1; dy++) for (let dx = -1; dx <= 1; dx++) cv.set(x + pad + dx, y + pad + dy, edge);
  }
  for (const k of mask) {
    const [x, y] = k.split(',').map(Number);
    const f = y / (h - 1);
    let c = mix([238, 226, 196], [150, 128, 104], Math.round(f * 3) / 3);
    if (!has(x, y - 1)) c = [255, 246, 220, 255];
    else if (!has(x, y + 1)) c = mix(c, [70, 40, 36], 0.5);
    if (hash(x >> 1, y >> 1, 17) > 0.86) c = mix(c, [120, 90, 70], 0.5);     // worn
    cv.set(x + pad, y + pad, c);
  }
  return cv;
}

function icon() {
  // the bell: bronze, light from the left, a dark mouth and the clapper
  const cv = new Canvas(16, 16);
  const bronze = [200, 146, 70, 255];
  const bronze2 = [130, 84, 36, 255];
  const hi = [250, 214, 140, 255];
  for (let y = 1; y < 15; y++) {
    const t = (y - 1) / 13;
    const half = y < 3 ? 2 : 2.5 + t * t * 4.6;
    for (let x = 0; x < 16; x++) {
      const dx = x + 0.5 - 8;
      if (Math.abs(dx) > half) continue;
      let c = dx < -half * 0.35 ? hi : dx < half * 0.3 ? bronze : bronze2;
      if (y === 13 || y === 14) c = y === 14 ? [70, 44, 20, 255] : bronze2;
      if (y === 10 && Math.abs(dx) < half - 1) c = bronze2;
      cv.set(x, y, c);
    }
  }
  cv.set(7, 15, [90, 90, 96, 255]);
  cv.set(8, 15, [90, 90, 96, 255]);
  for (let x = 6; x < 10; x++) cv.set(x, 0, [80, 56, 30, 255]);
  return cv;
}

// ---- effects (greys: the game tints them) ----

function put(cv, x, y, v) {
  // v 0..1 -> grey; black stays transparent
  const g = Math.round(Math.max(0, Math.min(1, v)) * 255);
  if (g >= 6) cv.set(x, y, [g, g, g, 255]);
}

function fxTexture() {
  const cv = new Canvas(128, 80);
  for (let y = 0; y < 32; y++) {
    for (let x = 0; x < 32; x++) {
      const dx = x + 0.5 - 16;
      const dy = y + 0.5 - 16;
      const d = Math.hypot(dx, dy) / 16;
      // glow
      put(cv, x, y, (1 - d) ** 2 * 1.05);
      // fog puff: soft blob with lumps
      const n = 0.55 + 0.45 * (hash(x >> 2, y >> 2, 3) * 0.6 + hash(x >> 1, y >> 1, 4) * 0.4);
      put(cv, 32 + x, y, Math.max(0, 1 - d * 1.15) ** 1.4 * n * 0.85);
      // spark: four rays and a core
      const ray = Math.max(0, 1 - Math.abs(dx) / 1.6) * Math.max(0, 1 - Math.abs(dy) / 15) + Math.max(0, 1 - Math.abs(dy) / 1.6) * Math.max(0, 1 - Math.abs(dx) / 15);
      put(cv, 64 + x, y, Math.max(ray, (1 - d * 2.2) * 1.2));
      // flame: a teardrop, hot at the bottom
      const fy = (y + 0.5) / 32;
      const w = 0.12 + Math.sin(Math.min(1, fy * 1.1) * Math.PI * 0.95) * 0.34 * (0.4 + fy * 0.6);
      const fd = Math.abs(x + 0.5 - 16) / 32 / w;
      if (fd < 1 && fy > 0.06) {
        const heat = (1 - fd) * (0.35 + fy * 0.75);
        const c = heat > 0.7 ? [255, 236, 170] : heat > 0.45 ? [250, 170, 60] : [190, 70, 24];
        const k = Math.min(1, heat * 1.4);
        cv.set(96 + x, y, [Math.round(c[0] * k), Math.round(c[1] * k), Math.round(c[2] * k), 255]);
      }
      // shockwave ring
      const rr = Math.abs(d - 0.78) / 0.16;
      put(cv, x, 32 + y, rr < 1 ? (1 - rr) * 0.9 : 0);
      // splinters: a few chips
      if (hash(x >> 2, y >> 2, 9) > 0.62 && d < 0.9 && ((x + y) & 3) !== 0) put(cv, 32 + x, 32 + y, 0.55 + hash(x, y, 10) * 0.45);
    }
  }
  // icons (16 x 16), outlined in near-black so that no pixel is pure black
  const icons = [
    // tonic: green bottle with a cork
    (x, y) => {
      if (y >= 2 && y < 5 && x >= 6 && x < 10) return [150, 110, 70];
      if (y >= 5 && y < 7 && x >= 6 && x < 10) return [60, 140, 90];
      const dx = Math.abs(x + 0.5 - 8);
      if (y >= 7 && y < 15 && dx < 5) return dx > 3.8 || y === 14 ? [20, 50, 30] : y < 10 ? [140, 230, 160] : [60, 170, 100];
      return null;
    },
    // oil: amber flask, round
    (x, y) => {
      if (y >= 1 && y < 5 && x >= 7 && x < 9) return [110, 100, 90];
      const d = Math.hypot(x + 0.5 - 8, y + 0.5 - 10) / 5.2;
      if (d < 1) return d > 0.82 ? [60, 34, 10] : y < 9 ? [250, 200, 110] : [210, 130, 40];
      return null;
    },
    // pilgrim token: golden scallop shell
    (x, y) => {
      const dx = x + 0.5 - 8;
      const dy = y + 0.5 - 4;
      const d = Math.hypot(dx, dy);
      if (y >= 3 && d < 11 && Math.abs(Math.atan2(dx, dy)) < 0.75) {
        const ribs = Math.abs(Math.sin(Math.atan2(dx, dy) * 6)) > 0.85;
        return d > 9.8 ? [90, 60, 20] : ribs ? [170, 120, 40] : [250, 214, 110];
      }
      if (y >= 12 && y < 15 && x >= 6 && x < 10) return [200, 150, 60];
      return null;
    },
    // flame
    (x, y) => {
      const fy = (y + 0.5) / 16;
      const w = 0.12 + Math.sin(Math.min(1, fy * 1.1) * Math.PI * 0.95) * 0.34 * (0.4 + fy * 0.6);
      const fd = Math.abs(x + 0.5 - 8) / 16 / w;
      if (fd < 1 && fy > 0.06) return fd > 0.75 ? [150, 40, 10] : fy > 0.6 && fd < 0.4 ? [255, 236, 170] : [250, 150, 40];
      return null;
    },
    // skull
    (x, y) => {
      const d = Math.hypot(x + 0.5 - 8, y + 0.5 - 7) / 6;
      if ((y === 8 || y === 9) && (x === 5 || x === 6 || x === 9 || x === 10)) return [20, 16, 16];
      if (d < 1 && y < 12) return d > 0.85 ? [60, 56, 50] : [226, 218, 196];
      if (y >= 12 && y < 15 && x >= 5 && x < 11) return (x & 1) ? [180, 172, 150] : [60, 56, 50];
      return null;
    },
    // lock-on: a ring with four teeth
    (x, y) => {
      const d = Math.hypot(x + 0.5 - 8, y + 0.5 - 8);
      if (Math.abs(d - 6) < 0.9) return [250, 120, 60];
      if ((Math.abs(x + 0.5 - 8) < 1 && (y < 3 || y > 12)) || (Math.abs(y + 0.5 - 8) < 1 && (x < 3 || x > 12))) return [255, 200, 120];
      return null;
    },
  ];
  icons.forEach((fn, i) => {
    for (let y = 0; y < 16; y++) for (let x = 0; x < 16; x++) {
      const c = fn(x, y);
      if (c) cv.set(i * 16 + x, 64 + y, [Math.max(8, c[0]), Math.max(8, c[1]), Math.max(8, c[2]), 255]);
    }
  });
  return cv;
}

const dir = process.argv[2];
if (!dir) {
  console.error('Aufruf: node tools/gen-assets/slash-art.js <vorlagen-ordner>');
  process.exit(1);
}
const out = path.join(dir, 'assets');
fs.mkdirSync(out, { recursive: true });
const files = { 'logo.png': logo(), 'icon.png': icon(), 'fx.png': fxTexture() };
for (const [name, cv] of Object.entries(files)) {
  fs.writeFileSync(path.join(out, name), cv.png());
  console.log(`${name}: ${cv.w || cv.width} x ${cv.h || cv.height}, ${cv.colours ? cv.colours() : '?'} Farben`);
}
