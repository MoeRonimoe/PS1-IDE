// 2D graphics of the RPG template BRUECKENSCHLAG:
//   assets/atlas.png   256x256 (8 bpp): 64x64 textures in rows of four: grass, meadow with
//                      flowers, path, cobbles, planks, water, moor, gravel shore, rock face, moss
//                      (top of the rocks), forest edge (trunks), canopy, half-timbered wall, wall
//                      with a window, door, roof tiles. Walls, rocks and the forest edge run from
//                      their top (v = 0) down to the ground (v = 63), the game stretches them
//   assets/font.png    128x72 (4 bpp): the proportional font of quest-font.js, 16 glyphs of 8x12
//                      per row for the codes 32..127, white with a shadow (the game tints them)
//   assets/fx.png      128x32 (4 bpp, black = transparent), grey, tinted and added in the game:
//                      glow 32x32 (0,0), spark (32,0), flame (48,0), leaf (32,16), ring (48,16),
//                      pebble (64,0), drop (64,16), puff 32x32 (80,0), root (112,0), star (112,16)
//   assets/bilder.png  256x92 (8 bpp): portraits 32x32 of the speakers (rendered from the models in
//                      assets/, see PORTRAITS), below them the turn order pictures 20x20 of heroes
//                      and monsters (ICONS20), then 8x8 icons: poison, sleep, courage, roots,
//                      marker, potion, herb, weapon, clothing, charm, key item, coin
//   assets/logo.png    the title "BRÜCKENSCHLAG" over a wooden bridge (4 bpp)
//   assets/icon.png    16x16 icon of the Memory Card save: a bridge over water (4 bpp)
// Run tools/gen-assets/models.js <template>/assets first (the portraits need the models).
//   node tools/gen-assets/quest-art.js <template-dir>
'use strict';
const fs = require('fs');
const path = require('path');
const { Canvas, hash, mix, region } = require('./pixel');
const { portrait } = require('./portrait');
const FONT = require('./quest-font');

const clamp = (v, a = 0, b = 1) => Math.max(a, Math.min(b, v));
const scale = (c, k) => [0, 1, 2].map((i) => clamp(Math.round(c[i] * k), 0, 255)).concat(255);
const lerp = (a, b, t) => mix(a, b, clamp(t));

// ---- tiling noise (period 64) -----------------------------------------------------------------

function vnoise(x, y, cell, seed, period = 64) {
  const P = Math.max(1, Math.round(period / cell));
  const gx = Math.floor(x / cell);
  const gy = Math.floor(y / cell);
  const fx = x / cell - gx;
  const fy = y / cell - gy;
  const h = (i, j) => hash(((i % P) + P) % P, ((j % P) + P) % P, seed);
  const sx = fx * fx * (3 - 2 * fx);
  const sy = fy * fy * (3 - 2 * fy);
  const a = h(gx, gy), b = h(gx + 1, gy), c = h(gx, gy + 1), d = h(gx + 1, gy + 1);
  return a + (b - a) * sx + (c - a) * sy + (a - b - c + d) * sx * sy;
}
function fbm(x, y, seed, oct = [[16, 0.5], [8, 0.27], [4, 0.15], [2, 0.08]]) {
  let s = 0;
  oct.forEach(([cell, w], k) => { s += vnoise(x, y, cell, seed + k * 31) * w; });
  return s;
}
const grain = (x, y, seed, k) => 1 + (hash(x & 63, y & 63, seed) - 0.5) * k;

/** cell noise (period 64 in x and y): nearest jittered point, gap to the second nearest, cell id */
function worley(x, y, cell, seed, sy = 1) {
  const P = 64 / cell, Q = Math.max(1, Math.round(64 / (cell * sy)));
  const gx = Math.floor(x / cell), gy = Math.floor(y / (cell * sy));
  let d1 = 1e9, d2 = 1e9, id = 0;
  for (let j = -1; j <= 1; j++) for (let i = -1; i <= 1; i++) {
    const cx = gx + i, cy = gy + j, wx = ((cx % P) + P) % P, wy = ((cy % Q) + Q) % Q;
    const px = (cx + 0.15 + hash(wx, wy, seed) * 0.7) * cell, py = (cy + 0.15 + hash(wx, wy, seed + 1) * 0.7) * cell * sy;
    const d = Math.hypot(x + 0.5 - px, (y + 0.5 - py) / sy);
    if (d < d1) { d2 = d1; d1 = d; id = wx * 97 + wy; } else if (d < d2) d2 = d;
  }
  return { d1, gap: d2 - d1, id };
}

// ---- atlas ------------------------------------------------------------------------------------

const WOOD = [92, 62, 38];
function timber(x, y, seed) {
  // dark oak beam with a little grain
  return scale(WOOD, (0.86 + vnoise(x, y * 0.25, 4, seed) * 0.24) * grain(x, y, seed + 1, 0.12));
}
function plaster(x, y) {
  let c = lerp([206, 196, 172], [232, 224, 204], fbm(x, y, 301));
  c = scale(c, grain(x, y, 302, 0.08));
  if (vnoise(x, y, 8, 303) > 0.8) c = lerp(c, [180, 170, 150], 0.35);          // weathered spots
  return c;
}
function plinth(x, y) {
  const w = worley(x, y, 8, 311, 0.5);
  let c = lerp([104, 100, 94], [150, 144, 132], hash(w.id, 0, 312));
  c = scale(c, grain(x, y, 313, 0.14));
  if (w.gap < 1.0) c = [62, 58, 54, 255];
  return c;
}
/** the half-timbered frame: posts at both edges and in the middle, rails, braces in the lower half */
function frame(x, y, braces) {
  if (y >= 57) return plinth(x, y);
  if (x <= 3 || x >= 60) return timber(x, y, 321);
  if (y <= 3 || (y >= 29 && y <= 31) || (y >= 53 && y <= 56)) return timber(x, y, 322);
  if (x >= 30 && x <= 33) return timber(x, y, 323);
  if (braces && y > 31 && y < 53) {
    const t = (y - 31) / 22;
    const a = 4 + t * 25;                                                      // left: post foot -> middle top
    const b = 59 - t * 25;
    if (Math.abs(x - a) < 2.2 || Math.abs(x - b) < 2.2) return timber(x, y, 324);
  }
  return null;
}

const TILE = {
  gras(x, y) {
    let c = lerp([70, 112, 46], [118, 156, 66], fbm(x, y, 11));
    c = scale(c, grain(x, y, 12, 0.26));
    if (hash(x, y, 13) > 0.93) c = scale(c, 0.78);                             // blades in shadow
    if (hash(x, y, 14) > 0.975) c = [156, 184, 86, 255];                       // blades in the light
    return c;
  },
  wiese(x, y) {
    let c = TILE.gras(x, y);
    const w = worley(x, y, 8, 21);
    const kind = hash(w.id, 3, 22);
    if (w.d1 < 1.6 && hash(w.id, 5, 23) > 0.35) {
      c = kind < 0.45 ? [236, 236, 222, 255] : kind < 0.8 ? [240, 208, 70, 255] : [180, 120, 210, 255];
      if (w.d1 < 0.7) c = kind < 0.45 ? [250, 220, 90, 255] : scale(c, 1.1);  // the eye of the daisy
    }
    return c;
  },
  weg(x, y) {
    let c = lerp([124, 98, 68], [164, 134, 96], fbm(x, y, 31));
    c = scale(c, grain(x, y, 32, 0.28));
    if (hash(x, y, 33) > 0.95) c = scale([178, 164, 140], grain(x, y, 34, 0.2));   // pebbles
    if (hash(x, y, 35) > 0.97) c = [90, 72, 52, 255];
    if (vnoise(x, y, 16, 36) > 0.74) c = scale(c, 0.9);                           // trodden hollows
    return c;
  },
  pflaster(x, y) {
    const w = worley(x, y, 8, 41);
    let c = lerp([112, 106, 98], [164, 154, 138], hash(w.id, 0, 42));
    c = scale(c, (0.84 + 0.26 * clamp(1 - w.d1 / 6)) * grain(x, y, 43, 0.12));
    if (w.gap < 1.3) c = lerp([66, 70, 46], [50, 52, 42], hash(x, y, 44));            // moss in the joints
    return c;
  },
  diele(x, y) {
    const b = Math.floor(y / 16);
    const v = y % 16;
    if (v === 15) return [48, 34, 24, 255];                                        // gap between the boards
    const off = hash(b, 1, 51) * 64;
    let c = lerp([126, 88, 54], [160, 118, 74], 0.4 + hash(b, 2, 52) * 0.4);
    c = scale(c, 0.88 + 0.2 * Math.sin(((x + off) / 64) * Math.PI * 6 + v * 0.7 + vnoise(x, y, 8, 53) * 3) * 0.5);
    c = scale(c, grain(x, y, 54, 0.1));
    if (v === 0) c = scale(c, 1.12);
    if ((x === 3 || x === 60) && (v === 4 || v === 11)) c = [46, 40, 36, 255];     // nails
    return c;
  },
  wasser(x, y) {
    const w = Math.sin(((y + vnoise(x, y, 16, 61) * 20) * Math.PI) / 8);
    let c = lerp([46, 90, 104], [92, 146, 156], 0.5 + w * 0.3 + (fbm(x, y, 62) - 0.5) * 0.6);
    if (w > 0.93 && hash(x, y, 63) > 0.7) c = [170, 206, 210, 255];
    return c;
  },
  moor(x, y) {
    let c = lerp([54, 44, 32], [88, 74, 50], fbm(x, y, 71));
    c = scale(c, grain(x, y, 72, 0.28));
    const p = vnoise(x, y, 16, 73);
    if (p > 0.7) c = lerp(c, [40, 52, 50], clamp((p - 0.7) * 6));                  // black water
    if (p > 0.8 && hash(x, y, 74) > 0.9) c = [110, 126, 120, 255];                  // a glint
    if (vnoise(x, y, 8, 75) > 0.7) c = lerp(c, [74, 96, 48], 0.6);                  // moss cushions
    return c;
  },
  kies(x, y) {
    const w = worley(x, y, 4, 81);
    let c = lerp([130, 120, 100], [192, 180, 154], hash(w.id, 0, 82));
    c = scale(c, 0.8 + 0.3 * clamp(1 - w.d1 / 3));
    if (w.gap < 0.7) c = [92, 84, 70, 255];
    return scale(c, grain(x, y, 83, 0.12));
  },
  fels(x, y) {
    const w = worley(x, y, 16, 91, 0.45);
    let c = lerp([96, 92, 86], [152, 146, 134], fbm(x, y, 92) * 0.6 + hash(w.id, 1, 93) * 0.4);
    c = scale(c, grain(x, y, 94, 0.16) * (0.82 + 0.24 * clamp(1 - w.d1 / 12)));
    if (w.gap < 1.1) c = scale(c, 0.55);
    if (vnoise(x, y, 8, 95) > 0.75) c = lerp(c, [96, 110, 66], 0.45);               // lichen
    if (y < 4) c = lerp(c, [84, 116, 54], 0.7 - y * 0.15);                          // grass on the edge
    return c;
  },
  moos(x, y) {
    let c = lerp([96, 94, 86], [140, 136, 124], fbm(x, y, 101));
    const m = fbm(x, y, 102);
    if (m > 0.42) c = lerp([64, 96, 42], [104, 136, 58], (m - 0.42) * 3 * grain(x, y, 103, 0.4));
    return scale(c, grain(x, y, 104, 0.14));
  },
  waldrand(x, y) {
    // dark depth between the trunks, foliage above, ferns below
    let c = lerp([18, 30, 20], [34, 50, 30], fbm(x, y, 111));
    const trunks = [[6, 5], [21, 7], [37, 5], [50, 8]];
    for (const [tx, tw] of trunks) {
      const dx = x - tx;
      if (dx >= 0 && dx < tw) {
        const k = 0.6 + 0.5 * Math.sin((dx / tw) * Math.PI);
        c = scale([86, 66, 48], k * grain(x, y, 112, 0.2) * (0.86 + vnoise(x, y, 4, 113) * 0.28));
      }
    }
    const leaf = 26 + vnoise(x, y, 8, 114) * 12;
    if (y < leaf) {
      const n = fbm(x, y, 115);
      c = lerp([28, 58, 26], [78, 118, 44], n * (1.2 - y / 40));
      if (hash(x, y, 116) > 0.9) c = scale(c, 1.3);
    }
    const fern = 52 + vnoise(x, y, 4, 117) * 8;
    if (y > fern) c = lerp([40, 76, 30], [82, 120, 46], hash(x, y, 118));
    return c;
  },
  laub(x, y) {
    const w = worley(x, y, 8, 121);
    const k = clamp(1 - w.d1 / 7);
    let c = lerp([30, 60, 26], [92, 136, 52], k * 0.8 + hash(w.id, 0, 122) * 0.3);
    if (w.gap < 1.2) c = [22, 40, 20, 255];
    if (k > 0.75 && hash(x, y, 123) > 0.6) c = lerp(c, [150, 184, 84], 0.5);        // sunlit leaves
    return scale(c, grain(x, y, 124, 0.18));
  },
  fachwerk(x, y) {
    return frame(x, y, true) || plaster(x, y);
  },
  fenster(x, y) {
    const f = frame(x, y, false);
    if (f) return f;
    if (x >= 12 && x <= 51 && y >= 7 && y <= 27) {
      if (x <= 13 || x >= 50 || y <= 8 || y >= 26 || x === 31 || x === 32 || y === 17) return [124, 84, 50, 255];   // the window frame
      const gl = lerp([40, 52, 66], [92, 112, 130], clamp((x - 12 + (27 - y)) / 40));
      if (x - y > 10 && x - y < 14) return lerp(gl, [190, 206, 214], 0.6);              // a reflection
      return gl;
    }
    if (x >= 6 && x <= 11 && y >= 7 && y <= 27) return scale([60, 96, 66], 0.9 + (y % 4 === 0 ? -0.2 : 0));    // shutters
    if (x >= 52 && x <= 57 && y >= 7 && y <= 27) return scale([60, 96, 66], 0.9 + (y % 4 === 0 ? -0.2 : 0));
    if (x >= 10 && x <= 53 && y >= 28 && y <= 29) {                                       // flower box
      const h = hash(x, y, 131);
      return h > 0.5 ? [210, 60, 70, 255] : h > 0.25 ? [240, 150, 170, 255] : [60, 110, 46, 255];
    }
    return plaster(x, y);
  },
  tuer(x, y) {
    if (y >= 57) return x >= 10 && x <= 53 ? scale([150, 144, 132], grain(x, y, 141, 0.2)) : plinth(x, y);   // a step
    if (x <= 3 || x >= 60 || y <= 3) return timber(x, y, 142);
    if (x >= 12 && x <= 51 && y >= 6) {
      if (x <= 13 || x >= 50 || y <= 7) return timber(x, y, 143);                          // door frame
      const p = Math.floor((x - 14) / 9);
      let c = lerp([110, 70, 40], [138, 92, 54], hash(p, 0, 144));
      c = scale(c, grain(x, y, 145, 0.14) * (0.9 + vnoise(x, y * 0.2, 4, 146) * 0.2));
      if ((x - 14) % 9 === 8) c = [64, 42, 26, 255];
      if ((y >= 14 && y <= 15) || (y >= 46 && y <= 47)) c = [56, 56, 60, 255];               // iron bands
      if (x >= 43 && x <= 45 && y >= 30 && y <= 33) c = [200, 170, 90, 255];                 // handle
      return c;
    }
    return plaster(x, y);
  },
  dach(x, y) {
    const row = Math.floor(y / 8);
    const v = y % 8;
    const off = (row & 1) * 5;
    const u = (x + off) % 10;
    const id = Math.floor((x + off) / 10) + row * 7;
    let c = lerp([138, 56, 40], [176, 80, 54], hash(id, 0, 151));
    c = scale(c, 1.08 - v * 0.05 + (u === 0 ? -0.25 : 0));
    if (v === 7) c = scale(c, 0.55);
    if (vnoise(x, y, 8, 152) > 0.78) c = lerp(c, [100, 110, 60], 0.4);                     // moss
    return scale(c, grain(x, y, 153, 0.1));
  },
};
const TILES = ['gras', 'wiese', 'weg', 'pflaster', 'diele', 'wasser', 'moor', 'kies', 'fels', 'moos', 'waldrand', 'laub', 'fachwerk', 'fenster', 'tuer', 'dach'];

function atlas() {
  const cv = new Canvas(256, 256);
  TILES.forEach((name, i) => {
    const r = region(cv, (i & 3) * 64, (i >> 2) * 64, 64, 64);
    r.fill((x, y) => TILE[name](x, y));
  });
  return cv;
}

// ---- font -------------------------------------------------------------------------------------

function font() {
  const cv = new Canvas(128, 72);
  const ink = [248, 248, 248, 255];
  const shadow = [20, 20, 30, 255];
  FONT.CODES.forEach((ch, i) => {
    const g = FONT.G[ch];
    if (!g) return;
    const ox = (i & 15) * 8, oy = (i >> 4) * 12;
    const on = (x, y) => g.rows[y] && g.rows[y][x] === '#';
    for (let y = 0; y < 11; y++) for (let x = 0; x < 8; x++) {
      if (on(x, y)) cv.set(ox + x, oy + y, ink);
      else if (on(x - 1, y - 1) || on(x - 1, y) || on(x, y - 1)) cv.set(ox + x, oy + y, shadow);
    }
  });
  return cv;
}

// ---- effects ----------------------------------------------------------------------------------

function fx() {
  const cv = new Canvas(128, 32);
  const grey = (x, y, v) => {
    const g = Math.round(clamp(v) * 15) * 17;
    if (g > 0) cv.set(x, y, [g, g, g, 255]);
  };
  const each = (ox, oy, n, f) => { for (let y = 0; y < n; y++) for (let x = 0; x < n; x++) grey(ox + x, oy + y, f(x + 0.5, y + 0.5)); };
  each(0, 0, 32, (x, y) => (1 - Math.hypot(x - 16, y - 16) / 16) ** 1.8);                     // glow
  each(32, 0, 16, (x, y) => {                                                                   // spark
    const dx = Math.abs(x - 8), dy = Math.abs(y - 8);
    return Math.max(Math.max(0, 1 - dx / 1.6) * Math.max(0, 1 - dy / 8), Math.max(0, 1 - dy / 1.6) * Math.max(0, 1 - dx / 8), (1 - Math.hypot(dx, dy) / 5) * 0.9);
  });
  each(48, 0, 16, (x, y) => {                                                                   // flame
    const t = y / 16;
    const half = 6.5 * Math.sin(Math.PI * Math.min(1, t ** 0.75)) * (t > 0.85 ? ((1 - t) / 0.15) * 0.6 + 0.4 : 1);
    const dx = Math.abs(x - 8);
    return dx > half ? 0 : 0.35 + (1 - dx / (half + 0.01)) * 0.55 * Math.min(1, t * 1.6);
  });
  each(32, 16, 16, (x, y) => {                                                                  // leaf
    const u = (x - 8) * 0.7 + (y - 8) * 0.7, v = (x - 8) * 0.7 - (y - 8) * 0.7;
    const d = (u / 7) ** 2 + (v / 3.4) ** 2;
    if (d > 1) return 0;
    return Math.abs(v) < 0.5 ? 0.55 : 0.95 - d * 0.35;
  });
  each(48, 16, 16, (x, y) => 1 - Math.abs(Math.hypot(x - 8, y - 8) - 6) / 1.6);               // ring
  each(64, 0, 16, (x, y) => {                                                                   // pebble
    const d = Math.hypot((x - 8) / 5, (y - 8) / 4);
    return d > 1 ? 0 : 0.55 + (x < 7 && y < 7 ? 0.4 : 0) - d * 0.2;
  });
  each(64, 16, 16, (x, y) => {                                                                  // drop
    const t = y / 16;
    const half = 5 * Math.sin(Math.PI * Math.min(1, t * 0.9 + 0.1)) * Math.min(1, t * 2);
    const dx = Math.abs(x - 8);
    return dx > half ? 0 : 0.5 + (x < 8 && t > 0.5 ? 0.4 : 0);
  });
  each(80, 0, 32, (x, y) => {                                                                   // puff
    const d = Math.hypot(x - 16, y - 16) / 15;
    const n = fbm(x * 2, y * 2, 401);
    return d > 1 ? 0 : (1 - d) ** 0.8 * (0.5 + n * 0.7);
  });
  each(112, 0, 16, (x, y) => {                                                                  // root
    const c = 8 + Math.sin(y * 0.6) * 2.5;
    const w = 2.2 - y / 16;
    let v = Math.abs(x - c) < w ? 0.9 : 0;
    if (Math.abs(x - c - (y - 9) * 0.8) < 0.9 && y > 9) v = 0.7;
    return v;
  });
  each(112, 16, 16, (x, y) => {                                                                 // star
    const a = Math.atan2(y - 8, x - 8);
    const r = Math.hypot(x - 8, y - 8);
    const lim = 3 + 4 * Math.abs(Math.cos(a * 2.5));
    return r < lim ? 1 - r / 9 : 0;
  });
  return cv;
}

// ---- pictures: portraits, turn order, icons -----------------------------------------------------

// speakers in the order of the SPEAKERS table in quest-world.js
const PORTRAITS = [
  ['greta', { keep: (p) => p[1] > 1.24, yaw: 200 }],
  ['alwine', { keep: (p) => p[1] > 1.2, yaw: 200 }],
  ['fips', { keep: (p) => p[1] > 0.9, yaw: 200 }],
  ['anselm', { keep: (p) => p[1] > 1.24, yaw: 200 }],
  ['rosa', { keep: (p) => p[1] > 1.2, yaw: 200 }],
  ['korbinian', { keep: (p) => p[1] > 1.28, yaw: 200 }],
  ['hanne', { keep: (p) => p[1] > 1.2, yaw: 200 }],
  ['lene', { keep: (p) => p[1] > 1.2, yaw: 200 }],
  ['veit', { keep: (p) => p[1] > 1.24, yaw: 200 }],
  ['wendelin', { keep: (p) => p[1] > 1.16, yaw: 200 }],
  ['jakob', { keep: (p) => p[1] > 1.24, yaw: 200 }],
  ['marthe', { keep: (p) => p[1] > 1.2, yaw: 200 }],
  ['dorle', { keep: (p) => p[1] > 1.2, yaw: 200 }],
  ['ottokar', { keep: (p) => p[1] > 1.24, yaw: 200 }],
  ['moorwicht', { keep: (p) => p[1] > 1.4, yaw: 200 }],
  ['strolch', { keep: (p) => p[2] < -0.05, yaw: 150, pitch: 10 }],
];
// heroes and monsters in the order of the pictures in main.c (heroDefs / monDefs .icon)
const ICONS20 = [
  ['greta', { keep: (p) => p[1] > 1.24, yaw: 205 }],
  ['alwine', { keep: (p) => p[1] > 1.2, yaw: 205 }],
  ['fips', { keep: (p) => p[1] > 0.9, yaw: 205 }],
  ['frischling', { yaw: 140, pitch: 10 }],
  ['kraehe', { yaw: 150, pitch: 10 }],
  ['borkenkaefer', { yaw: 215, pitch: 22 }],
  ['keiler', { keep: (p) => p[2] < 0.1, yaw: 150, pitch: 8 }],
  ['borkenfuerst', { yaw: 210, pitch: 18 }],
  ['irrwisch', { yaw: 200, zoom: 0.9 }],
  ['moorkroete', { yaw: 200, pitch: 14 }],
  ['schlammling', { yaw: 200, pitch: 8 }],
  ['moorwicht', { keep: (p) => p[1] > 1.4, yaw: 205 }],
];
// 8x8 icons: k outline, the other letters colours
const ICONS8 = [
  ['...k....', '..kgk...', '.kgggk..', '.kgGgk..', 'kggGGgk.', 'kgGGGgk.', '.kgggk..', '..kkk...'],   // poison
  ['kkkkk...', 'kbbbk...', '..kbk...', '.kbkkkkk', 'kbbbkbbk', 'kkkk.kbk', '....kbkk', '....kbbk'],   // sleep
  ['..kk....', '.kyyk...', 'kyYYyk..', 'kyYYyk.k', '.kyyk.ky', '..kk.kyk', '....kyk.', '....kk..'],   // courage
  ['..k.....', '.kwk..k.', '.kwk.kwk', '..kwkwk.', '...kwk..', '..kwkwk.', '.kwk.kwk', 'kwk...k.'],   // roots
  ['kkkkkkk.', 'kyYYYyk.', '.kyYyk..', '.kyYyk..', '..kyk...', '..kyk...', '...k....', '........'],   // marker
  ['..kkk...', '..kck...', '.kcCck..', 'krrrrrk.', 'krRRRrk.', 'krRRRrk.', '.krrrk..', '..kkk...'],   // potion
  ['....kk..', '...kgk..', '..kgGk..', '.kgGk...', 'kgGk.kk.', '.kk.kgk.', '...kgk..', '...kk...'],   // herb
  ['.kkk....', 'kwwwk...', 'kwWWwk..', '.kwWWkk.', '..kkwwk.', '....kwk.', '....kwk.', '.....k..'],   // weapon
  ['.kk.kk..', 'kbbkbbk.', 'kbBBBbk.', '.kbBbk..', '.kbBbk..', '.kbBbk..', '.kbbbk..', '.kkkkk..'],   // clothing
  ['..kkk...', '.kyyyk..', 'kyk.kyk.', 'kyk.kyk.', '.kyyyk..', '..kgk...', '.kgGgk..', '..kkk...'],   // charm
  ['.kkk....', 'kyyyk...', 'kykyk...', 'kyyyk...', '.kykkkk.', '.kyyyyk.', '.kykkyk.', '.kkk.kk.'],   // key item
  ['.kkkk...', 'kyyyyk..', 'kyYYyk..', 'kyYYyk..', 'kyYYyk..', 'kyyyyk..', '.kkkk...', '........'],   // coin
];
const ICON_COLORS = {
  k: [16, 14, 24, 255], g: [120, 220, 90, 255], G: [50, 150, 50, 255], b: [150, 180, 255, 255], B: [80, 110, 220, 255],
  y: [255, 236, 130, 255], Y: [240, 180, 40, 255], w: [214, 170, 110, 255], W: [150, 104, 60, 255], c: [230, 230, 240, 255],
  C: [170, 170, 190, 255], r: [240, 90, 90, 255], R: [180, 40, 50, 255],
};

function bilder(assets) {
  const cv = new Canvas(256, 92);
  const paste = (p, ox, oy) => { for (let y = 0; y < p.h; y++) for (let x = 0; x < p.w; x++) { const c = p.get(x, y); if (c) cv.set(ox + x, oy + y, c); } };
  PORTRAITS.forEach(([name, opts], i) => paste(portrait(path.join(assets, name + '.obj'), opts, 32), (i & 7) * 32, (i >> 3) * 32));
  ICONS20.forEach(([name, opts], i) => paste(portrait(path.join(assets, name + '.obj'), opts, 20), i * 20, 64));
  ICONS8.forEach((rows, i) => rows.forEach((row, y) => [...row].forEach((ch, x) => { if (ch !== '.') cv.set(i * 8 + x, 84 + y, ICON_COLORS[ch]); })));
  return cv;
}

// ---- logo and Memory Card icon -----------------------------------------------------------------

function logo() {
  // the title in warm wood and gold, a dark outline; underneath a wooden bridge over water
  const text = 'BRÜCKENSCHLAG';
  const s = 3;
  const mask = new Set();
  let cx = 0;
  for (const ch of text) {
    const g = FONT.G[FONT.encode(ch)];
    g.rows.forEach((row, gy) => [...row].forEach((p, gx) => {
      if (p !== '#') return;
      for (let j = 0; j < s; j++) for (let i = 0; i < s; i++) mask.add(`${cx + gx * s + i},${gy * s + j}`);
    }));
    cx += (g.w + 1) * s;                       // narrow spacing: the logo must stay within 256 texels
  }
  const w = cx - s, h = 8 * s;
  const cv = new Canvas(w + 12, h + 24);
  const put = (x, y, c) => cv.set(x + 5, y + 2, c);
  const shadow = [24, 14, 8, 255], outline = [58, 32, 16, 255];
  const pts = [...mask].map((k) => k.split(',').map(Number));
  for (const [x, y] of pts) for (let dy = -1; dy <= 3; dy++) for (let dx = -1; dx <= 3; dx++) put(x + dx, y + dy, shadow);
  for (const [x, y] of pts) for (let dy = -2; dy <= 2; dy++) for (let dx = -2; dx <= 2; dx++) if (Math.abs(dx) + Math.abs(dy) <= 3) put(x + dx, y + dy, outline);
  for (const [x, y] of pts) {
    const f = clamp((y - 2) / 14);
    let c = mix([255, 236, 160], [214, 130, 52], Math.round(f * 4) / 4);
    if (!mask.has(`${x},${y - 1}`)) c = [255, 252, 220, 255];
    put(x, y, c);
  }
  // the bridge: an arch of planks with a railing, water below
  const by = h + 17, x0 = 8, x1 = w + 4;
  for (let x = x0 - 4; x <= x1 + 4; x++) {
    const t = (x - x0) / (x1 - x0);
    const arch = Math.round(Math.sin(clamp(t) * Math.PI) * 9);
    for (let y = by - arch - 2; y <= by - arch + 1; y++) cv.set(x, y, y === by - arch - 2 ? [210, 160, 96, 255] : (x & 3) === 0 ? [70, 40, 22, 255] : [150, 98, 56, 255]);
    if ((x - x0) % 12 === 0) for (let y = by - arch - 8; y < by - arch - 2; y++) cv.set(x, y, [120, 76, 40, 255]);
    cv.set(x, by - arch - 7, [170, 116, 64, 255]);
    for (let y = by + 2; y < by + 6; y++) if (hash(x, y, 501) > 0.3) cv.set(x, y, (x + y * 3) % 7 === 0 ? [200, 230, 240, 255] : [60, 110, 150, 255]);
  }
  return cv;
}

function icon() {
  const cv = new Canvas(16, 16);
  for (let x = 0; x < 16; x++) {
    const arch = Math.round(Math.sin((x / 15) * Math.PI) * 3);
    for (let y = 8 - arch; y <= 9 - arch; y++) cv.set(x, y, y === 8 - arch ? [220, 168, 100, 255] : [130, 82, 44, 255]);
    if (x % 5 === 0) for (let y = 5 - arch; y < 8 - arch; y++) cv.set(x, y, [150, 98, 56, 255]);
    cv.set(x, 5 - arch, [190, 136, 80, 255]);
    for (let y = 12; y < 16; y++) cv.set(x, y, (x + y) % 5 === 0 ? [210, 236, 250, 255] : [64, 120, 170, 255]);
  }
  return cv;
}

const dir = process.argv[2];
if (!dir) {
  console.error('Aufruf: node tools/gen-assets/quest-art.js <Vorlagen-Ordner>');
  process.exit(1);
}
const assets = path.join(dir, 'assets');
fs.mkdirSync(assets, { recursive: true });
const want = process.argv.slice(3);
for (const [name, fn] of [['atlas', atlas], ['font', font], ['fx', fx], ['bilder', () => bilder(assets)], ['logo', logo], ['icon', icon]]) {
  if (want.length && !want.includes(name)) continue;
  const cv = fn();
  fs.writeFileSync(path.join(assets, name + '.png'), cv.png());
  console.log(`${name}.png ${cv.w}x${cv.h}, ${cv.colours()} Farben`);
}
