// 2D graphics of the RPG battle template MONDKLINGE:
//   assets/logo.png    the title "MONDKLINGE" in moonlight silver with a blade underneath (4 bpp)
//   assets/icon.png    16x16 icon of the Memory Card save: a crescent moon and stars (4 bpp)
//   assets/fx.png      64x32 grey effects, tinted and added in the game (4 bpp, black = transparent):
//                      glow 32x32 at (0,0), spark (32,0), flame (48,0), shard (32,16), ring (48,16)
//   assets/zahlen.png  80x110: digits 0-9 (8x10) for damage (row 0), healing (row 1) and MP (row 2),
//                      below them eight words, 10 pixels high: SCHWACH, RESISTENT, VERFEHLT,
//                      KRITISCH, GIFT, SCHLAF, SCHUTZ, BELEBT (8 bpp)
//   assets/bilder.png  180x28: portraits 20x20 of the turn order (rendered from the OBJ models in
//                      assets/: runa, elio, ilva, moosling, kaefer, irrlicht, wolf, waechter, ritter),
//                      below them status icons 8x8: poison, sleep, protection, turn marker (8 bpp)
// Run tools/gen-assets/models.js <template>/assets first (the portraits need the models).
//   node tools/gen-assets/battle-art.js <template-dir>
'use strict';
const fs = require('fs');
const path = require('path');
const { Canvas, mix } = require('./pixel');

const FONT = {
  A: ['.###.', '#...#', '#...#', '#####', '#...#', '#...#', '#...#'],
  B: ['####.', '#...#', '#...#', '####.', '#...#', '#...#', '####.'],
  C: ['.###.', '#...#', '#....', '#....', '#....', '#...#', '.###.'],
  D: ['####.', '#...#', '#...#', '#...#', '#...#', '#...#', '####.'],
  E: ['#####', '#....', '#....', '####.', '#....', '#....', '#####'],
  F: ['#####', '#....', '#....', '####.', '#....', '#....', '#....'],
  G: ['.###.', '#...#', '#....', '#.###', '#...#', '#...#', '.###.'],
  H: ['#...#', '#...#', '#...#', '#####', '#...#', '#...#', '#...#'],
  I: ['###', '.#.', '.#.', '.#.', '.#.', '.#.', '###'],
  K: ['#...#', '#..#.', '#.#..', '##...', '#.#..', '#..#.', '#...#'],
  L: ['#....', '#....', '#....', '#....', '#....', '#....', '#####'],
  M: ['#...#', '##.##', '#.#.#', '#.#.#', '#...#', '#...#', '#...#'],
  N: ['#...#', '##..#', '#.#.#', '#.#.#', '#..##', '#...#', '#...#'],
  O: ['.###.', '#...#', '#...#', '#...#', '#...#', '#...#', '.###.'],
  R: ['####.', '#...#', '#...#', '####.', '#.#..', '#..#.', '#...#'],
  S: ['.####', '#....', '#....', '.###.', '....#', '....#', '####.'],
  T: ['#####', '..#..', '..#..', '..#..', '..#..', '..#..', '..#..'],
  U: ['#...#', '#...#', '#...#', '#...#', '#...#', '#...#', '.###.'],
  V: ['#...#', '#...#', '#...#', '#...#', '.#.#.', '.#.#.', '..#..'],
  W: ['#...#', '#...#', '#...#', '#.#.#', '#.#.#', '##.##', '#...#'],
  P: ['####.', '#...#', '#...#', '####.', '#....', '#....', '#....'],
  Z: ['#####', '....#', '...#.', '..#..', '.#...', '#....', '#####'],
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

/** Pixels of a text (s x s per font pixel), as a Set of "x,y". */
function textMask(str, s, gap) {
  const mask = new Set();
  let cx = 0;
  for (const ch of str) {
    const g = FONT[ch];
    g.forEach((row, gy) => [...row].forEach((p, gx) => {
      if (p !== '#') return;
      for (let j = 0; j < s; j++) for (let i = 0; i < s; i++) mask.add(`${cx + gx * s + i},${gy * s + j}`);
    }));
    cx += g[0].length * s + gap;
  }
  return { mask, w: cx - gap, h: 7 * s };
}

function logo() {
  // silver letters fading to moon blue, a navy outline, a drop shadow; a sword as underline
  const { mask, w, h } = textMask('MONDKLINGE', 3, 3);
  const cv = new Canvas(w + 8, h + 16);
  const has = (x, y) => mask.has(`${x},${y}`);
  const shadow = [10, 10, 34, 255];
  const outline = [22, 28, 78, 255];
  const put = (x, y, c) => cv.set(x + 3, y + 2, c);
  for (const k of mask) {
    const [x, y] = k.split(',').map(Number);
    for (let dy = -1; dy <= 3; dy++) for (let dx = -1; dx <= 3; dx++) put(x + dx, y + dy, shadow);
  }
  for (const k of mask) {
    const [x, y] = k.split(',').map(Number);
    for (let dy = -2; dy <= 2; dy++) for (let dx = -2; dx <= 2; dx++) if (Math.abs(dx) + Math.abs(dy) <= 3) put(x + dx, y + dy, outline);
  }
  for (const k of mask) {
    const [x, y] = k.split(',').map(Number);
    const f = y / (h - 1);
    let c = mix([238, 242, 255], [118, 138, 210], Math.round(f * 4) / 4);
    if (!has(x, y - 1)) c = [255, 255, 255, 255];
    put(x, y, c);
  }
  // the blade: hilt on the left, a long blade with a highlight, the tip on the right
  const by = h + 9;
  const x0 = 10;
  const x1 = w - 4;
  for (let x = x0 - 8; x <= x1 + 2; x++) for (let y = by - 3; y <= by + 3; y++) cv.set(x, y, shadow);
  for (let x = x0; x <= x1; x++) {
    const half = x > x1 - 10 ? Math.max(0, Math.round(((x1 - x) / 10) * 2)) : 2;
    for (let y = by - half; y <= by + half; y++) cv.set(x, y, y === by - half ? [255, 255, 255, 255] : y === by + half ? [120, 140, 205, 255] : [196, 212, 255, 255]);
  }
  for (let y = by - 5; y <= by + 5; y++) for (let x = x0 - 2; x <= x0 - 1; x++) cv.set(x, y, [236, 192, 80, 255]);
  for (let x = x0 - 8; x < x0 - 2; x++) for (let y = by - 1; y <= by + 1; y++) cv.set(x, y, [120, 70, 34, 255]);
  cv.set(x0 - 9, by, [236, 192, 80, 255]);
  return cv;
}

function icon() {
  // a crescent moon in pale gold and three stars on transparent ground
  const cv = new Canvas(16, 16);
  for (let y = 0; y < 16; y++) {
    for (let x = 0; x < 16; x++) {
      const a = Math.hypot(x + 0.5 - 7, y + 0.5 - 8) < 6.2;
      const b = Math.hypot(x + 0.5 - 9.6, y + 0.5 - 6.6) < 5.2;
      if (a && !b) cv.set(x, y, x < 4 ? [255, 236, 150, 255] : [236, 196, 90, 255]);
    }
  }
  for (const [x, y] of [[12, 11], [13, 3], [10, 14]]) {
    cv.set(x, y, [255, 255, 255, 255]);
    cv.set(x - 1, y, [150, 170, 255, 255]);
    cv.set(x + 1, y, [150, 170, 255, 255]);
  }
  return cv;
}

function fx() {
  // grey shapes on black; the game tints them and adds them to the picture
  const cv = new Canvas(64, 32);
  const grey = (x, y, v) => {
    const g = Math.round(Math.max(0, Math.min(1, v)) * 15) * 17;
    if (g > 0) cv.set(x, y, [g, g, g, 255]);
  };
  for (let y = 0; y < 32; y++) for (let x = 0; x < 32; x++) {
    const d = Math.hypot(x + 0.5 - 16, y + 0.5 - 16) / 16;
    grey(x, y, (1 - d) ** 1.8);
  }
  for (let y = 0; y < 16; y++) for (let x = 0; x < 16; x++) {
    const dx = Math.abs(x + 0.5 - 8);
    const dy = Math.abs(y + 0.5 - 8);
    const star = Math.max(Math.max(0, 1 - dx / 1.6) * Math.max(0, 1 - dy / 8), Math.max(0, 1 - dy / 1.6) * Math.max(0, 1 - dx / 8));
    grey(32 + x, y, Math.max(star, (1 - Math.hypot(dx, dy) / 5) * 0.9));
  }
  for (let y = 0; y < 16; y++) for (let x = 0; x < 16; x++) {
    const t = (y + 0.5) / 16; // 0 top (tip) .. 1 bottom
    const half = 6.5 * Math.sin(Math.PI * Math.min(1, t ** 0.75)) * (t > 0.85 ? (1 - t) / 0.15 * 0.6 + 0.4 : 1);
    const dx = Math.abs(x + 0.5 - 8);
    if (dx > half) continue;
    const core = 1 - dx / (half + 0.01);
    grey(48 + x, y, 0.35 + core * 0.55 * Math.min(1, t * 1.6));
  }
  for (let y = 0; y < 16; y++) for (let x = 0; x < 16; x++) {
    const dx = Math.abs(x + 0.5 - 8);
    const dy = Math.abs(y + 0.5 - 8);
    const d = dx / 3.4 + dy / 7.6;
    if (d > 1) continue;
    grey(32 + x, 16 + y, x < 8 ? 1 - d * 0.5 : 0.55 - d * 0.3);
  }
  for (let y = 0; y < 16; y++) for (let x = 0; x < 16; x++) {
    const d = Math.abs(Math.hypot(x + 0.5 - 8, y + 0.5 - 8) - 6);
    grey(48 + x, 16 + y, 1 - d / 1.6);
  }
  return cv;
}

/** A glyph or a word with a 1 pixel dark outline, colours from top to bottom. */
function stamp(cv, ox, oy, str, top, bottom, line) {
  let cx = 0;
  const on = new Set();
  for (const ch of str) {
    const g = FONT[ch];
    g.forEach((row, gy) => [...row].forEach((p, gx) => { if (p === '#') on.add(`${cx + gx},${gy}`); }));
    cx += g[0].length + 1;
  }
  const w = cx - 1;
  for (let y = -1; y <= 7; y++) for (let x = -1; x <= w; x++) {
    if (on.has(`${x},${y}`)) continue;
    let near = false;
    for (let dy = -1; dy <= 1; dy++) for (let dx = -1; dx <= 1; dx++) if (on.has(`${x + dx},${y + dy}`)) near = true;
    if (near) cv.set(ox + 1 + x, oy + 1 + y, line);
  }
  for (const k of on) {
    const [x, y] = k.split(',').map(Number);
    cv.set(ox + 1 + x, oy + 1 + y, mix(top, bottom, Math.round((y / 6) * 3) / 3));
  }
  return w + 2;
}

const WORDS = [
  ['SCHWACH', [255, 220, 120], [255, 110, 40], [80, 20, 10, 255]],
  ['RESISTENT', [220, 226, 240], [130, 140, 170], [30, 32, 48, 255]],
  ['VERFEHLT', [250, 250, 250], [180, 180, 190], [40, 40, 50, 255]],
  ['KRITISCH', [255, 250, 160], [255, 180, 30], [90, 40, 0, 255]],
  ['GIFT', [210, 140, 255], [130, 60, 200], [40, 10, 60, 255]],
  ['SCHLAF', [190, 210, 255], [90, 120, 230], [20, 26, 70, 255]],
  ['SCHUTZ', [200, 250, 255], [80, 190, 240], [10, 50, 70, 255]],
  ['BELEBT', [255, 248, 200], [240, 200, 80], [80, 60, 10, 255]],
];

function zahlen() {
  const cv = new Canvas(80, 30 + WORDS.length * 10);
  const rows = [
    [[255, 255, 230], [255, 200, 60], [70, 30, 10, 255]],
    [[220, 255, 200], [70, 210, 90], [10, 50, 20, 255]],
    [[210, 245, 255], [70, 150, 255], [10, 30, 80, 255]],
  ];
  rows.forEach(([top, bottom, line], r) => {
    for (let i = 0; i < 10; i++) stamp(cv, i * 8, r * 10, String(i), top, bottom, line);
  });
  const widths = WORDS.map(([word, top, bottom, line], i) => stamp(cv, 0, 30 + i * 10, word, top, bottom, line));
  console.log('  Woerter (Breite): ' + WORDS.map(([w], i) => `${w} ${widths[i]}`).join(', '));
  return cv;
}

// ---- portraits: the OBJ models rendered small, flat shaded, with an outline --------------------

function loadObj(file) {
  const text = fs.readFileSync(file, 'utf8');
  const mtl = {};
  const mf = /mtllib (.+)/.exec(text);
  if (mf) {
    let cur = null;
    for (const line of fs.readFileSync(path.join(path.dirname(file), mf[1].trim()), 'utf8').split(/\r?\n/)) {
      const p = line.trim().split(/\s+/);
      if (p[0] === 'newmtl') cur = p[1];
      if (p[0] === 'Kd') mtl[cur] = p.slice(1, 4).map(Number);
    }
  }
  const v = [];
  const faces = [];
  let mat = null;
  for (const line of text.split(/\r?\n/)) {
    const p = line.trim().split(/\s+/);
    if (p[0] === 'v') v.push(p.slice(1, 4).map(Number));
    if (p[0] === 'usemtl') mat = p[1];
    if (p[0] === 'f') faces.push({ idx: p.slice(1).map((s) => parseInt(s, 10) - 1), mat });
  }
  return { v, faces, mtl };
}

/** Renders a model into a size x size portrait. yaw 180 = from the front; keep(p) picks the framed part. */
function portrait(file, { yaw = 200, pitch = 8, keep = () => true, zoom = 1 }, size = 20) {
  const { v, faces, mtl } = loadObj(file);
  const ss = 4;
  const N = size * ss;
  const ya = (yaw * Math.PI) / 180;
  const pa = (pitch * Math.PI) / 180;
  const view = (p) => {
    let [x, y, z] = p;
    [x, z] = [x * Math.cos(ya) - z * Math.sin(ya), x * Math.sin(ya) + z * Math.cos(ya)];
    [y, z] = [y * Math.cos(pa) - z * Math.sin(pa), y * Math.sin(pa) + z * Math.cos(pa)];
    return [x, y, z];
  };
  const pts = v.filter(keep).map(view);
  const min = [0, 1].map((i) => Math.min(...pts.map((p) => p[i])));
  const max = [0, 1].map((i) => Math.max(...pts.map((p) => p[i])));
  const c = [(min[0] + max[0]) / 2, (min[1] + max[1]) / 2];
  const ext = (Math.max(max[0] - min[0], max[1] - min[1]) / 2) * 1.08 / zoom;
  const col = new Float32Array(N * N * 3);
  const zb = new Float32Array(N * N).fill(-1e9);
  const light = (() => { const l = [-0.4, 0.8, -0.6]; const n = Math.hypot(...l); return l.map((x) => x / n); })();
  for (const f of faces) {
    const P = f.idx.map((i) => v[i]);
    const S = P.map((p) => {
      const q = view(p);
      return [((q[0] - c[0]) / ext) * (N / 2) + N / 2, N / 2 - ((q[1] - c[1]) / ext) * (N / 2), q[2]];
    });
    const area = (S[1][0] - S[0][0]) * (S[2][1] - S[0][1]) - (S[2][0] - S[0][0]) * (S[1][1] - S[0][1]);
    if (area >= 0) continue;
    const u = sub3(P[1], P[0]);
    const w = sub3(P[2], P[0]);
    let n = [u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0]];
    const nl = Math.hypot(...n) || 1;
    n = n.map((x) => x / nl);
    const lit = 0.5 + 0.6 * Math.max(0, n[0] * light[0] + n[1] * light[1] + n[2] * light[2]);
    const kd = mtl[f.mat] || [1, 0, 1];
    for (let t = 1; t + 1 < S.length; t++) tri(S[0], S[t], S[t + 1], kd.map((x) => Math.min(1, x * lit)), col, zb, N);
  }
  // box filter down to size x size; a pixel is solid when most of its samples are covered
  const cv = new Canvas(size, size);
  const solid = [];
  for (let y = 0; y < size; y++) for (let x = 0; x < size; x++) {
    let n = 0;
    const s = [0, 0, 0];
    for (let j = 0; j < ss; j++) for (let i = 0; i < ss; i++) {
      const k = (y * ss + j) * N + x * ss + i;
      if (zb[k] > -1e9) { n++; s[0] += col[k * 3]; s[1] += col[k * 3 + 1]; s[2] += col[k * 3 + 2]; }
    }
    if (n * 2 >= ss * ss) {
      cv.set(x, y, s.map((q) => Math.round((q / n) * 255)).concat(255));
      solid.push(`${x},${y}`);
    }
  }
  const has = new Set(solid);
  for (let y = 0; y < size; y++) for (let x = 0; x < size; x++) {
    if (has.has(`${x},${y}`)) continue;
    if ([[1, 0], [-1, 0], [0, 1], [0, -1]].some(([dx, dy]) => has.has(`${x + dx},${y + dy}`))) cv.set(x, y, [16, 14, 24, 255]);
  }
  return cv;
}
const sub3 = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]];
function tri(a, b, c, rgb, col, zb, N) {
  const x0 = Math.max(0, Math.floor(Math.min(a[0], b[0], c[0])));
  const x1 = Math.min(N - 1, Math.ceil(Math.max(a[0], b[0], c[0])));
  const y0 = Math.max(0, Math.floor(Math.min(a[1], b[1], c[1])));
  const y1 = Math.min(N - 1, Math.ceil(Math.max(a[1], b[1], c[1])));
  const den = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1]);
  if (Math.abs(den) < 1e-12) return;
  for (let y = y0; y <= y1; y++) for (let x = x0; x <= x1; x++) {
    const px = x + 0.5;
    const py = y + 0.5;
    const l1 = ((b[1] - c[1]) * (px - c[0]) + (c[0] - b[0]) * (py - c[1])) / den;
    const l2 = ((c[1] - a[1]) * (px - c[0]) + (a[0] - c[0]) * (py - c[1])) / den;
    const l3 = 1 - l1 - l2;
    if (l1 < 0 || l2 < 0 || l3 < 0) continue;
    const z = l1 * a[2] + l2 * b[2] + l3 * c[2];
    const i = y * N + x;
    if (z <= zb[i]) continue;
    zb[i] = z;
    col.set(rgb, i * 3);
  }
}

// status icons 8x8: k outline, g/G poison, b/B sleep, c/C protection, y/Y marker
const ICONS = [
  ['...k....', '..kgk...', '.kgggk..', '.kgGgk..', 'kggGGgk.', 'kgGGGgk.', '.kgggk..', '..kkk...'],
  ['kkkkk...', 'kbbbk...', '..kbk...', '.kbkkkkk', 'kbbbkbbk', 'kkkk.kbk', '....kbkk', '....kbbk'],
  ['kkkkkkk.', 'kcCCCck.', 'kcCcCck.', 'kcCCCck.', 'kccCcck.', '.kccck..', '..kck...', '...k....'],
  ['kkkkkkk.', 'kyYYYyk.', '.kyYyk..', '.kyYyk..', '..kyk...', '..kyk...', '...k....', '........'],
];
const ICON_COLORS = {
  k: [16, 14, 24, 255], g: [200, 120, 255, 255], G: [130, 60, 200, 255], b: [150, 180, 255, 255], B: [80, 110, 220, 255],
  c: [170, 240, 255, 255], C: [70, 170, 230, 255], y: [255, 236, 130, 255], Y: [240, 180, 40, 255],
};

const PORTRAITS = [
  ['runa', { keep: (p) => p[1] > 1.27, yaw: 205 }],
  ['elio', { keep: (p) => p[1] > 1.3 && p[1] < 1.9 && Math.abs(p[0]) < 0.25, yaw: 200 }],
  ['ilva', { keep: (p) => p[1] > 1.24 && Math.abs(p[0]) < 0.25, yaw: 200 }],
  ['moosling', { yaw: 195 }],
  ['kaefer', { yaw: 215, pitch: 22 }],
  ['irrlicht', { keep: (p) => p[1] > -0.16, yaw: 200, zoom: 0.85 }],
  ['wolf', { keep: (p) => p[2] < -0.3 && p[1] > 0.55, yaw: 140, pitch: 6 }],
  ['waechter', { keep: (p) => p[1] > 1.45, yaw: 200 }],
  ['ritter', { keep: (p) => p[1] > 1.58, yaw: 200 }],
];

function bilder(assets) {
  const cv = new Canvas(PORTRAITS.length * 20, 28);
  PORTRAITS.forEach(([name, opts], i) => {
    const p = portrait(path.join(assets, name + '.obj'), opts);
    for (let y = 0; y < 20; y++) for (let x = 0; x < 20; x++) {
      const px = p.get ? p.get(x, y) : null;
      if (px && px[3]) cv.set(i * 20 + x, y, px);
    }
  });
  ICONS.forEach((rows, i) => rows.forEach((row, y) => [...row].forEach((ch, x) => { if (ch !== '.') cv.set(i * 8 + x, 20 + y, ICON_COLORS[ch]); })));
  return cv;
}

const dir = process.argv[2];
if (!dir) {
  console.error('Aufruf: node tools/gen-assets/battle-art.js <Vorlagen-Ordner>');
  process.exit(1);
}
const assets = path.join(dir, 'assets');
fs.mkdirSync(assets, { recursive: true });
for (const [name, fn] of [['logo', logo], ['icon', icon], ['fx', fx], ['zahlen', zahlen], ['bilder', () => bilder(assets)]]) {
  const cv = fn();
  fs.writeFileSync(path.join(assets, name + '.png'), cv.png());
  console.log(`${name}.png ${cv.w}x${cv.h}, ${cv.colours()} Farben`);
}
