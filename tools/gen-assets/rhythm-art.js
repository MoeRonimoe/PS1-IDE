// Generates the pixel art of the rhythm game template PULSAR (all original, drawn in code):
//   sprites.png  256x256 8 bpp: notes and targets (white, the game tints them per lane), light for
//                additive blending (glow, ring, flare, hold beam, sparks), the judgement words,
//                combo and score digits, grades, stars and button symbols
//   nebula.png   128x96 4 bpp: a nebula for the sky (drawn additive and stretched)
//   horizon.png  160x80 4 bpp: the left half of the plateau with the radio telescope (the right
//                half is the same picture mirrored)
//   logo.png 256x64 4 bpp, icon.png 16x16 4 bpp
//   src/atlas.h  texture coordinates for main.c (written from the same layout)
//   node tools/gen-assets/rhythm-art.js <template-dir>
'use strict';
const fs = require('fs');
const path = require('path');
const { hex, mix, Canvas, hash, region } = require('./pixel');

const grey = (v) => [v, v, v, 255];
const OUT = hex('#141420');
const lines = [];          // atlas.h
const def = (name, value) => lines.push(`#define ${name.padEnd(18)} ${value}`);
const note = (text) => lines.push('', `/* ${text} */`);

/** draw n frames of w x h side by side at (u, v) and write NAME_U/_V/_W/_H (and _N) */
function put(cv, name, u, v, w, h, n, draw) {
  for (let i = 0; i < n; i++) draw(region(cv, u + i * w, v, w, h), i);
  def(`${name}_U`, u);
  def(`${name}_V`, v);
  def(`${name}_W`, w);
  def(`${name}_H`, h);
  if (n > 1) def(`${name}_N`, n);
}

// ---- pixel font (5x7) --------------------------------------------------------------------------------
const FONT = {
  A: ['.###.', '#...#', '#...#', '#####', '#...#', '#...#', '#...#'],
  B: ['####.', '#...#', '#...#', '####.', '#...#', '#...#', '####.'],
  C: ['.####', '#....', '#....', '#....', '#....', '#....', '.####'],
  D: ['####.', '#...#', '#...#', '#...#', '#...#', '#...#', '####.'],
  E: ['#####', '#....', '#....', '####.', '#....', '#....', '#####'],
  F: ['#####', '#....', '#....', '####.', '#....', '#....', '#....'],
  G: ['.####', '#....', '#....', '#.###', '#...#', '#...#', '.####'],
  H: ['#...#', '#...#', '#...#', '#####', '#...#', '#...#', '#...#'],
  I: ['###', '.#.', '.#.', '.#.', '.#.', '.#.', '###'],
  K: ['#...#', '#..#.', '#.#..', '##...', '#.#..', '#..#.', '#...#'],
  L: ['#....', '#....', '#....', '#....', '#....', '#....', '#####'],
  M: ['#...#', '##.##', '#.#.#', '#.#.#', '#...#', '#...#', '#...#'],
  N: ['#...#', '##..#', '#.#.#', '#.#.#', '#..##', '#...#', '#...#'],
  O: ['.###.', '#...#', '#...#', '#...#', '#...#', '#...#', '.###.'],
  P: ['####.', '#...#', '#...#', '####.', '#....', '#....', '#....'],
  R: ['####.', '#...#', '#...#', '####.', '#.#..', '#..#.', '#...#'],
  S: ['.####', '#....', '#....', '.###.', '....#', '....#', '####.'],
  s: ['.###.', '#...#', '#....', '.###.', '....#', '#...#', '.###.'],   // rundes S fuer die Note (das eckige sieht gross wie eine 5 aus)
  T: ['#####', '..#..', '..#..', '..#..', '..#..', '..#..', '..#..'],
  U: ['#...#', '#...#', '#...#', '#...#', '#...#', '#...#', '.###.'],
  0: ['.###.', '#...#', '#..##', '#.#.#', '##..#', '#...#', '.###.'],
  1: ['..#..', '.##..', '..#..', '..#..', '..#..', '..#..', '.###.'],
  2: ['.###.', '#...#', '....#', '..##.', '.#...', '#....', '#####'],
  3: ['####.', '....#', '....#', '.###.', '....#', '....#', '####.'],
  4: ['...#.', '..##.', '.#.#.', '#..#.', '#####', '...#.', '...#.'],
  5: ['#####', '#....', '####.', '....#', '....#', '#...#', '.###.'],
  6: ['.###.', '#....', '#....', '####.', '#...#', '#...#', '.###.'],
  7: ['#####', '....#', '...#.', '..#..', '.#...', '.#...', '.#...'],
  8: ['.###.', '#...#', '#...#', '.###.', '#...#', '#...#', '.###.'],
  9: ['.###.', '#...#', '#...#', '.####', '....#', '....#', '.###.'],
};
const glyphW = (ch, s) => (FONT[ch] ? FONT[ch][0].length * s : 3 * s);
const textWidth = (str, s = 1) => [...str].reduce((w, ch) => w + glyphW(ch, s) + s, 0) - s;

/**
 * Big text: every font pixel becomes s x s. fill(y01) gives the colour from top (0) to bottom (1);
 * an outline of o pixels in colour oc goes around it.
 */
function bigText(t, str, x, y, s, fill, oc, o = 1) {
  const h = 7 * s;
  const mask = new Set();
  let cx = x;
  for (const ch of str) {
    const g = FONT[ch];
    if (g) g.forEach((row, gy) => [...row].forEach((p, gx) => {
      if (p !== '#') return;
      for (let j = 0; j < s; j++) for (let i = 0; i < s; i++) mask.add(`${cx + gx * s + i},${y + gy * s + j}`);
    }));
    cx += glyphW(ch, s) + s;
  }
  if (oc) for (const k of mask) {
    const [px, py] = k.split(',').map(Number);
    for (let dy = -o; dy <= o; dy++) for (let dx = -o; dx <= o; dx++) if (!mask.has(`${px + dx},${py + dy}`)) t.set(px + dx, py + dy, oc);
  }
  for (const k of mask) {
    const [px, py] = k.split(',').map(Number);
    t.set(px, py, fill((py - y) / (h - 1), px - x, py - y));
  }
  return cx - s;
}
const grad = (...stops) => (f) => {
  const n = stops.length - 1;
  const i = Math.min(n - 1, Math.floor(f * n));
  return mix(stops[i], stops[i + 1], Math.round((f * n - i) * 4) / 4);   // in a few steps: fewer colours
};

// ---- sprites ----------------------------------------------------------------------------------------
function sprites() {
  const cv = new Canvas(256, 256);
  note('sprites.png (8 bpp): Noten und Ziele sind weiss und werden pro Spur eingefaerbt');

  // the gem: an octagon-like diamond with light from the top left
  const gem = (t, x, y) => {
    const dx = (x + 0.5 - 16) / 13;
    const dy = (y + 0.5 - 16) / 13;
    return Math.abs(dx) + Math.abs(dy) <= 1.25 && Math.abs(dx) <= 0.95 && Math.abs(dy) <= 0.95;
  };
  // arrows in a 32x32 box: 0 left, 1 down, 2 up, 3 right
  const arrow = (dir, x, y) => {
    let u = x + 0.5 - 16;
    let v = y + 0.5 - 16;
    // rotate so that every arrow can be tested as "pointing up"
    if (dir === 0) [u, v] = [-v, u];
    else if (dir === 1) [u, v] = [-u, -v];
    else if (dir === 3) [u, v] = [v, -u];
    const head = v >= -8 && v <= -1 && Math.abs(u) <= v + 9;
    const stem = v > -1 && v <= 7 && Math.abs(u) <= 2.5;
    return head || stem;
  };
  put(cv, 'S_NOTE', 0, 0, 32, 32, 4, (t, dir) => {
    t.fill((x, y) => {
      if (!gem(t, x, y)) return null;
      const dx = (x + 0.5 - 16) / 13;
      const dy = (y + 0.5 - 16) / 13;
      if (arrow(dir, x, y)) return grey(96);
      const lit = -dx - dy;                        // light from the top left
      return grey(lit > 0.5 ? 255 : lit > 0 ? 232 : lit > -0.5 ? 205 : 170);
    });
    // a dark rim around the arrow and around the gem
    const rim = [];
    for (let y = 0; y < 32; y++) for (let x = 0; x < 32; x++) {
      if (!gem(t, x, y) || arrow(dir, x, y)) continue;
      if ([[1, 0], [-1, 0], [0, 1], [0, -1]].some(([a, b]) => arrow(dir, x + a, y + b))) rim.push([x, y]);
    }
    rim.forEach(([x, y]) => t.set(x, y, grey(150)));
    t.outline(OUT);
  });
  put(cv, 'S_TARGET', 128, 0, 32, 32, 4, (t, dir) => {
    t.fill((x, y) => {
      if (!gem(t, x, y)) return null;
      const inner = (() => {
        const dx = (x + 0.5 - 16) / 10;
        const dy = (y + 0.5 - 16) / 10;
        return Math.abs(dx) + Math.abs(dy) <= 1.25 && Math.abs(dx) <= 0.95 && Math.abs(dy) <= 0.95;
      })();
      if (!inner) return grey(230);                  // the frame
      if (arrow(dir, x, y)) return grey(150);        // the arrow, quieter
      return null;
    });
    t.outline(OUT);
  });

  note('Licht fuer additive Transparenz (schwarz = nichts)');
  put(cv, 'S_GLOW', 0, 32, 32, 32, 1, (t) => t.fill((x, y) => {
    const r = Math.hypot(x + 0.5 - 16, y + 0.5 - 16) / 16;
    return r < 1 ? grey(Math.round(255 * (1 - r) ** 2 / 16) * 16) : null;
  }));
  put(cv, 'S_RING', 32, 32, 32, 32, 1, (t) => t.fill((x, y) => {
    const d = Math.abs(Math.hypot(x + 0.5 - 16, y + 0.5 - 16) - 13);
    return d < 2.5 ? grey(Math.round(255 * (1 - d / 2.5) / 32) * 32) : null;
  }));
  put(cv, 'S_FLARE', 64, 32, 32, 32, 1, (t) => t.fill((x, y) => {
    const dx = Math.abs(x + 0.5 - 16);
    const dy = Math.abs(y + 0.5 - 16);
    const r = Math.hypot(dx, dy);
    let v = Math.max(0, 1 - r / 9) ** 2 + Math.max(0, 1 - dx / 1.6) * Math.max(0, 1 - dy / 16) + Math.max(0, 1 - dy / 1.6) * Math.max(0, 1 - dx / 16);
    v = Math.min(1, v);
    return v > 0.03 ? grey(Math.round(255 * v / 16) * 16) : null;
  }));
  // the beam of a hold note: bright in the middle, faint bands that the game scrolls
  put(cv, 'S_HOLD', 96, 32, 16, 32, 1, (t) => t.fill((x, y) => {
    const d = Math.abs(x + 0.5 - 8) / 8;
    const band = (y % 8) < 2 ? 1 : 0.75;
    const v = Math.max(0, 1 - d * d) * band;
    return v > 0.05 ? grey(Math.round(240 * v / 16) * 16) : null;
  }));
  put(cv, 'S_SPARK', 112, 32, 8, 8, 2, (t, i) => t.fill((x, y) => {
    const dx = Math.abs(x + 0.5 - 4);
    const dy = Math.abs(y + 0.5 - 4);
    const v = i === 0 ? Math.max(0, 1 - Math.hypot(dx, dy) / 3.5) : Math.max(0, 1 - Math.min(dx, dy) / 1.2) * Math.max(0, 1 - Math.max(dx, dy) / 4);
    return v > 0.05 ? grey(Math.round(255 * v / 32) * 32) : null;
  }));

  note('Bewertungen (fertig eingefaerbt): Breite = echte Textbreite');
  const words = [
    ['W_PERFEKT', 'PERFEKT', grad(hex('#fffbe0'), hex('#ffe060'), hex('#ff9a20')), hex('#3a1c00')],
    ['W_GUT', 'GUT', grad(hex('#e8ffe0'), hex('#80f070'), hex('#20a040')), hex('#06280e')],
    ['W_OK', 'OK', grad(hex('#e0f6ff'), hex('#70c8ff'), hex('#2a70e0')), hex('#061838')],
    ['W_DANEBEN', 'DANEBEN', grad(hex('#e0d8e0'), hex('#c08090'), hex('#803048')), hex('#200810')],
  ];
  words.forEach(([name, str, fill, oc], i) => {
    const w = textWidth(str, 2) + 4;
    const u = (i % 2) * 128;
    const v = 64 + Math.floor(i / 2) * 18;
    bigText(region(cv, u, v, 128, 18), str, 2, 2, 2, fill, oc, 2);
    def(`${name}_U`, u);
    def(`${name}_V`, v);
    def(`${name}_W`, w);
    def(`${name}_H`, 18);
  });

  note('Combo-Ziffern, Combo-Schrift, Noten fuer das Ergebnis (S A B C D)');
  put(cv, 'S_BIGDIG', 0, 100, 18, 24, 10, (t, i) => bigText(t, String(i), 1, 1, 3, grad(hex('#ffffff'), hex('#b8f0ff'), hex('#40b0f0')), hex('#0c1430'), 1));
  {
    const w = textWidth('COMBO', 2) + 2;
    bigText(region(cv, 184, 104, 72, 16), 'COMBO', 1, 1, 2, grad(hex('#ffffff'), hex('#9ad0ff')), hex('#0c1430'), 1);
    def('S_COMBO_U', 184);
    def('S_COMBO_V', 104);
    def('S_COMBO_W', w);
    def('S_COMBO_H', 16);
  }
  const gradeFill = [
    grad(hex('#fffbe0'), hex('#ffd040'), hex('#ff8a10')),
    grad(hex('#f0ffe8'), hex('#80f070'), hex('#20a040')),
    grad(hex('#e8f8ff'), hex('#70c8ff'), hex('#2a70e0')),
    grad(hex('#f8e8ff'), hex('#c890ff'), hex('#7040c0')),
    grad(hex('#e8e8f0'), hex('#a0a0b8'), hex('#585870')),
  ];
  put(cv, 'S_GRADE', 0, 128, 48, 48, 5, (t, i) => {
    const ch = 'sABCD'[i];
    const w = glyphW(ch, 6);
    bigText(t, ch, Math.floor((48 - w) / 2), 2, 6, gradeFill[i], hex('#10101c'), 2);
  });

  note('Punkte-Ziffern, Sterne, Tasten-Symbole');
  put(cv, 'S_DIGIT', 0, 176, 12, 16, 10, (t, i) => bigText(t, String(i), 1, 1, 2, grad(hex('#ffffff'), hex('#c8d8f0')), hex('#0c1020'), 1));
  put(cv, 'S_STAR', 120, 176, 12, 12, 2, (t, i) => {
    const pts = [];
    for (let k = 0; k < 10; k++) {
      const a = -Math.PI / 2 + (k * Math.PI) / 5;
      const r = k % 2 ? 2.4 : 5.6;
      pts.push([6 + Math.cos(a) * r, 6.3 + Math.sin(a) * r]);
    }
    t.poly(pts, i === 0 ? (x, y) => (y < 6 ? hex('#fff0a0') : hex('#ffc030')) : hex('#3a3a58'));
    t.outline(OUT);
  });
  const BTN = [hex('#ff7ac8'), hex('#7aa8ff'), hex('#58e8a8'), hex('#ff6060')];   // square, cross, triangle, circle
  put(cv, 'S_BTN', 144, 176, 16, 16, 4, (t, i) => {
    t.disc(8, 8, 7.5, hex('#2a2a3c'));
    t.disc(8, 7.5, 6.5, hex('#3c3c52'));
    const c = BTN[i];
    if (i === 0) { for (let k = 0; k < 7; k++) { t.set(5 + k, 5, c); t.set(5 + k, 11, c); t.set(5, 5 + k, c); t.set(11, 5 + k, c); } }
    else if (i === 1) { for (let k = 0; k < 7; k++) { t.set(5 + k, 5 + k, c); t.set(11 - k, 5 + k, c); t.set(5 + k, 6 + k, c); t.set(11 - k, 6 + k, c); } }
    else if (i === 2) { t.line(8, 4, 4, 11, c); t.line(8, 4, 12, 11, c); t.line(4, 11, 12, 11, c); }
    else { for (let a = 0; a < 64; a++) t.set(8 + Math.cos(a / 10.2) * 3.6, 8 + Math.sin(a / 10.2) * 3.6, c); }
    t.outline(OUT);
  });
  // small d-pad arrows for the help screen
  put(cv, 'S_DPAD', 208, 176, 12, 12, 4, (t, dir) => {
    t.fill((x, y) => {
      let u = x + 0.5 - 6;
      let v = y + 0.5 - 6;
      if (dir === 0) [u, v] = [-v, u];
      else if (dir === 1) [u, v] = [-u, -v];
      else if (dir === 3) [u, v] = [v, -u];
      return (v >= -5 && v <= 0 && Math.abs(u) <= v + 5.5) || (v > 0 && v <= 4.5 && Math.abs(u) <= 1.6) ? hex('#e8e8f4') : null;
    });
    t.outline(OUT);
  });
  return cv;
}

// ---- nebula: soft clouds, mostly dark, for additive drawing -----------------------------------------
function vnoise(x, y, scale, seed) {
  const gx = x / scale;
  const gy = y / scale;
  const x0 = Math.floor(gx);
  const y0 = Math.floor(gy);
  const fx = gx - x0;
  const fy = gy - y0;
  const sx = fx * fx * (3 - 2 * fx);
  const sy = fy * fy * (3 - 2 * fy);
  const h = (a, b) => hash(a, b, seed);
  return (h(x0, y0) * (1 - sx) + h(x0 + 1, y0) * sx) * (1 - sy) + (h(x0, y0 + 1) * (1 - sx) + h(x0 + 1, y0 + 1) * sx) * sy;
}
function nebula() {
  const cv = new Canvas(128, 96);
  const pal = [hex('#0e0618'), hex('#1a0a2e'), hex('#2a0e44'), hex('#3a1458'), hex('#2a2060'), hex('#203070'), hex('#3a2a80'), hex('#58307c'), hex('#7a3a88')];
  const t = region(cv, 0, 0, 128, 96);
  t.fill((x, y) => {
    // fades out to every edge, so the stretched picture has no visible border
    const ex = Math.min(x, 127 - x) / 40;
    const ey = Math.min(y, 95 - y) / 30;
    const edge = Math.min(1, ex, ey);
    const n = vnoise(x, y, 24, 51) * 0.55 + vnoise(x, y, 11, 52) * 0.3 + vnoise(x, y, 5, 53) * 0.15;
    const v = Math.max(0, (n - 0.35) * 2.2) * edge;
    const i = Math.min(pal.length - 1, Math.floor(v * pal.length));
    return v < 0.04 ? null : pal[i];
  });
  return cv;
}

// ---- horizon: plateau with a radio telescope (left half) ---------------------------------------------
function horizon() {
  const cv = new Canvas(160, 80);
  const t = region(cv, 0, 0, 160, 80);
  const DARK = hex('#07081a');
  const BODY = hex('#0d1026');
  const RIM = hex('#4a3a7a');
  const RIM2 = hex('#2a2550');
  const STEEL = hex('#1c2040');
  const STEEL_L = hex('#5a5a90');
  const WIN = hex('#ffd890');
  // hills: high on the outside, low towards the middle of the screen
  const ground = (x) => 34 + Math.round(x * 0.22 + Math.sin(x / 13) * 4 + Math.sin(x / 5.3) * 1.5);
  for (let x = 0; x < 160; x++) {
    const g = ground(x);
    for (let y = g; y < 80; y++) t.set(x, y, y === g ? RIM : y === g + 1 ? RIM2 : y < g + 10 ? BODY : DARK);
  }
  // the big dish: a mount and a tilted parabolic bowl that looks up towards the pulsar
  const dish = (cx, cy, ra, rb, depth, ang) => {
    const ca = Math.cos(ang);
    const sa = Math.sin(ang);
    for (let y = Math.floor(cy - ra - depth - 2); y <= cy + ra + depth + 2; y++) for (let x = Math.floor(cx - ra - depth - 2); x <= cx + ra + depth + 2; x++) {
      const dx = x + 0.5 - cx;
      const dy = y + 0.5 - cy;
      const u = dx * ca + dy * sa;           // along the rim
      const v = -dx * sa + dy * ca;          // across the rim (positive = behind the bowl)
      const e = (u / ra) ** 2 + (v / rb) ** 2;
      if (e <= 1) t.set(x, y, e > 0.7 ? STEEL_L : (u > 0 ? STEEL : BODY));   // the open face
      else if (v > 0 && Math.abs(u) < ra && v < rb + depth * (1 - (u / ra) ** 2)) t.set(x, y, v > rb + depth * (1 - (u / ra) ** 2) - 1.5 ? STEEL : DARK); // the back
    }
    // feed arm from the middle of the bowl to the receiver in front of it
    const fx = cx + sa * (rb + 14);
    const fy = cy - ca * (rb + 14);
    t.line(cx - ca * ra * 0.6, cy - sa * ra * 0.6, fx, fy, STEEL);
    t.line(cx + ca * ra * 0.6, cy + sa * ra * 0.6, fx, fy, STEEL);
    t.disc(fx, fy, 1.6, STEEL_L);
    t.set(Math.round(fx), Math.round(fy), hex('#ff5070'));
  };
  const mx = 44;
  const my = ground(mx);
  t.rect(mx - 5, my - 12, 10, 12, STEEL);
  t.rect(mx - 5, my - 12, 10, 1, STEEL_L);
  t.line(mx - 9, my, mx - 3, my - 12, STEEL, 2);
  t.line(mx + 9, my, mx + 3, my - 12, STEEL, 2);
  t.rect(mx - 1, my - 20, 3, 8, STEEL);
  dish(mx + 1, my - 24, 19, 4, 7, 0.62);
  // a second, smaller dish further in
  const sx = 112;
  const syg = ground(sx);
  t.rect(sx - 1, syg - 8, 3, 8, STEEL);
  dish(sx, syg - 11, 9, 2, 4, 0.45);
  // the station hut with a lit window, a lattice mast with a red light
  const hx = 78;
  const hg = ground(hx + 6);
  t.rect(hx, hg - 9, 14, 9, BODY);
  t.rect(hx, hg - 10, 14, 1, RIM2);
  t.rect(hx + 3, hg - 6, 3, 2, WIN);
  t.rect(hx + 8, hg - 6, 3, 2, WIN);
  const tx = 18;
  const tg = ground(tx);
  for (let y = tg - 40; y < tg; y++) {
    const w = 1 + Math.floor((y - (tg - 40)) / 14);
    t.set(tx - w, y, STEEL);
    t.set(tx + w, y, STEEL);
    if ((y - tg) % 6 === 0) for (let k = -w; k <= w; k++) t.set(tx + k, y, STEEL);
  }
  t.set(tx, tg - 41, hex('#ff3050'));
  return cv;
}

// ---- logo and icon -----------------------------------------------------------------------------------
function logo() {
  const cv = new Canvas(256, 64);
  const t = region(cv, 0, 0, 256, 64);
  const str = 'PULSAR';
  const s = 6;
  const w = textWidth(str, s);
  const x0 = Math.floor((256 - w) / 2);
  const fill = grad(hex('#e0f8ff'), hex('#5aa0ff'), hex('#ff40b0'));
  bigText(t, str, x0, 2, s, (f, x, y) => ((y % 7) === 5 ? hex('#2a1848') : fill(f)), hex('#0a0614'), 2);
  // subtitle
  const sub = 'SIGNALE AUS DER TIEFE';
  const sw = textWidth(sub, 1);
  bigText(t, sub, Math.floor((256 - sw) / 2), 52, 1, () => hex('#ffb0e0'), null);
  // a pulse line left and right of the subtitle
  const y = 55;
  const pulseY = (x) => (x % 24 === 6 ? -3 : x % 24 === 7 ? 3 : 0);
  for (let x = 8; x < (256 - sw) / 2 - 6; x++) t.set(x, y + pulseY(x), hex('#7060c0'));
  for (let x = Math.ceil((256 + sw) / 2) + 6; x < 248; x++) t.set(x, y + pulseY(x), hex('#7060c0'));
  return cv;
}
function icon() {
  const cv = new Canvas(16, 16);
  const t = region(cv, 0, 0, 16, 16);
  t.fill(() => hex('#0a0820'));
  t.line(2, 13, 13, 2, hex('#6040c0'));
  t.line(3, 13, 13, 3, hex('#3a2a80'));
  t.disc(8, 8, 3, hex('#70e0ff'));
  t.disc(8, 8, 1.5, hex('#ffffff'));
  t.set(3, 3, hex('#ffffff'));
  t.set(12, 11, hex('#c0c0ff'));
  return cv;
}

// ---- write -------------------------------------------------------------------------------------------
function main() {
  const dir = process.argv[2];
  if (!dir) {
    console.error('Aufruf: node tools/gen-assets/rhythm-art.js <vorlagen-ordner>');
    process.exit(1);
  }
  const outDir = path.join(dir, 'assets');
  fs.mkdirSync(outDir, { recursive: true });
  const files = [['sprites.png', sprites(), 255], ['nebula.png', nebula(), 15], ['horizon.png', horizon(), 15], ['logo.png', logo(), 15], ['icon.png', icon(), 15]];
  for (const [name, cv, max] of files) {
    const n = cv.colours();
    console.log(`${name}: ${cv.w}x${cv.h}, ${n} Farben${n > max ? ' – ZU VIELE (hoechstens ' + max + ')' : ''}`);
    fs.writeFileSync(path.join(outDir, name), cv.png());
  }
  const head = `/* atlas.h - Positionen der Bilder in den Texturen von PULSAR.
 * Erzeugt von tools/gen-assets/rhythm-art.js, nicht von Hand aendern. */
#ifndef ATLAS_H
#define ATLAS_H
`;
  fs.mkdirSync(path.join(dir, 'src'), { recursive: true });
  fs.writeFileSync(path.join(dir, 'src', 'atlas.h'), head + lines.join('\n') + '\n\n#endif\n');
  console.log('src/atlas.h geschrieben');
}
main();
