// 2D graphics of the rally template HOEHENRAUSCH (Rallye Wolfsgrat, October 1985):
//   assets/atlas.png     256x256 (8 bpp), 64x64 tiles in rows of four, in the order of TILES in
//                        rally-stages.js: asphalt, gravel road, packed snow, ice, shoulder, meadow,
//                        darker meadow, forest floor, rock, scree, snow, snow with grass, water,
//                        mud, snow bank, guard rail (beam above, post below). The road tiles run
//                        from the edge (u = 0) to the middle of the road (u = 63), the game
//                        mirrors them for the other half.
//   assets/himmel1..3.png  the sky all around each stage (4 bpp): 1536x96 with the horizon in
//                        row 66, cut into two bands of 768 stacked for ps1lib/pano; column 0 looks
//                        along +z, a quarter further along +x. Distant ridges, clouds, the light
//                        from the side of the sun (sunYaw in rally-stages.js) and the valley in
//                        haze below the horizon
//   assets/hud.png       256x96 (8 bpp, transparent): the co-driver's calls, 32x32 each: left
//                        curves (hairpin, 1 .. 6), right curves, crest, jump, dip, bumps, ford,
//                        ice, finish, caution
//   assets/fx.png        128x32 (8 bpp, black = transparent, semi-transparent): dust, snow dust,
//                        splash, spark, clod
//   assets/logo.png      the title (4 bpp), assets/icon.png the Memory Card icon (16x16, 4 bpp)
//   node tools/gen-assets/rally-art.js <template-dir>
'use strict';
const fs = require('fs');
const path = require('path');
const { Canvas, hash, mix, region } = require('./pixel');

const clamp = (v, a = 0, b = 1) => Math.max(a, Math.min(b, v));
const scale = (c, k) => [0, 1, 2].map((i) => clamp(Math.round(c[i] * k), 0, 255)).concat(255);
const lerp = (a, b, t) => mix(a, b, clamp(t));

// ---- tiling noise (period 64 unless given) ----------------------------------------------------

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
function fbm(x, y, seed, oct = [[16, 0.5], [8, 0.27], [4, 0.15], [2, 0.08]], period = 64) {
  let s = 0;
  oct.forEach(([cell, w], k) => { s += vnoise(x, y, cell, seed + k * 31, period) * w; });
  return s;
}
const grain = (x, y, seed, k) => 1 + (hash(x, y, seed) - 0.5) * k;

/** cell noise (period 64): the nearest of jittered points, the gap to the second nearest and the cell */
function worley(x, y, cell, seed) {
  const P = 64 / cell, gx = Math.floor(x / cell), gy = Math.floor(y / cell);
  let d1 = 1e9, d2 = 1e9, id = 0;
  for (let j = -1; j <= 1; j++) for (let i = -1; i <= 1; i++) {
    const cx = gx + i, cy = gy + j, wx = ((cx % P) + P) % P, wy = ((cy % P) + P) % P;
    const px = (cx + 0.15 + hash(wx, wy, seed) * 0.7) * cell, py = (cy + 0.15 + hash(wx, wy, seed + 1) * 0.7) * cell;
    const d = Math.hypot(x + 0.5 - px, y + 0.5 - py);
    if (d < d1) { d2 = d1; d1 = d; id = wx * 97 + wy; } else if (d < d2) d2 = d;
  }
  return { d1, gap: d2 - d1, id };
}

// ---- atlas ------------------------------------------------------------------------------------

// every function gets the texel (x across from the road edge, y along the road) and returns a colour
const TILE = {
  asphalt(x, y) {
    let c = scale([78, 78, 82], (0.86 + fbm(x, y, 3) * 0.28) * grain(x, y, 4, 0.22));
    if (hash(x, y, 5) > 0.985) c = [132, 130, 126, 255];                      // a light chip
    if (x >= 2 && x <= 4) c = lerp(c, [226, 226, 218], 0.86 * (0.8 + fbm(x, y, 6) * 0.4));   // edge line
    if (x >= 61 && y < 32) c = lerp(c, [222, 218, 196], 0.82);                 // dashes in the middle
    if (x > 30 && x < 52) c = scale(c, 0.93);                                  // where the wheels run
    return c;
  },
  kiesweg(x, y) {
    const n = fbm(x, y, 11);
    let c = lerp([126, 112, 92], [168, 154, 128], n);
    c = scale(c, grain(x, y, 12, 0.34));
    if (hash(x, y, 13) > 0.93) c = scale([190, 178, 156], grain(x, y, 14, 0.2));     // pebbles
    if (hash(x, y, 15) > 0.95) c = [88, 78, 66, 255];
    const track = Math.exp(-(((x - 44) / 6) ** 2));                          // two ruts left by cars
    c = scale(c, 1 - track * 0.2);
    if (x < 6) c = lerp(c, [150, 138, 108], 0.5 * (1 - x / 6));               // loose gravel at the edge
    return c;
  },
  schneeweg(x, y) {
    const n = fbm(x, y, 21);
    let c = lerp([176, 180, 192], [222, 226, 236], n);
    c = scale(c, grain(x, y, 22, 0.08));
    const track = Math.exp(-(((x - 44) / 5) ** 2));
    c = lerp(c, [150, 156, 172], track * 0.55);                                // packed tracks
    if (track > 0.5 && hash(x >> 1, y, 23) > 0.86) c = [196, 206, 222, 255];   // polished ice in them
    if (x < 8) c = lerp(c, [236, 238, 244], (1 - x / 8) * 0.6);
    return c;
  },
  eisweg(x, y) {
    const n = fbm(x, y * 0.5, 31);
    let c = lerp([126, 150, 176], [186, 206, 224], n);
    if (vnoise(x, y, 8, 32) > 0.72) c = lerp(c, [230, 240, 250], 0.55);         // shiny streaks
    if (hash(x, y, 33) > 0.97) c = [240, 246, 252, 255];
    if (x < 6) c = lerp(c, [220, 226, 236], (1 - x / 6) * 0.7);
    return c;
  },
  bankett(x, y) {
    const n = fbm(x, y, 41);
    let c = lerp([108, 96, 76], [138, 124, 96], n);
    c = scale(c, grain(x, y, 42, 0.3));
    const grass = clamp((x - 16) / 40 + (vnoise(x, y, 8, 43) - 0.5) * 0.9);
    if (hash(x, y, 44) < grass * 0.9) c = lerp([66, 92, 44], [104, 128, 58], hash(x, y, 45));
    return c;
  },
  gras(x, y) {
    const n = fbm(x, y, 51);
    let c = lerp([72, 104, 46], [116, 142, 64], n);
    c = scale(c, grain(x, y, 52, 0.26));
    if (hash(x, y, 53) > 0.97) c = [150, 168, 80, 255];
    return c;
  },
  gras2(x, y) {
    const n = fbm(x, y, 61);
    let c = lerp([58, 84, 40], [96, 116, 52], n);
    c = scale(c, grain(x, y, 62, 0.3));
    if (vnoise(x, y, 16, 63) > 0.68) c = lerp(c, [120, 104, 60], 0.45);          // dry patches
    if (hash(x, y, 64) > 0.985) c = [210, 200, 110, 255];                       // flowers
    return c;
  },
  waldboden(x, y) {
    const n = fbm(x, y, 71);
    let c = lerp([66, 52, 36], [102, 82, 56], n);
    c = scale(c, grain(x, y, 72, 0.34));
    if (vnoise(x, y, 8, 73) > 0.62) c = lerp(c, [58, 84, 44], 0.6);             // moss
    if (hash(x, y, 74) > 0.96) c = [128, 96, 60, 255];                           // needles in the light
    return c;
  },
  fels(x, y) {
    const n = fbm(x, y, 81);
    const w = worley(x, y, 16, 85);
    let c = lerp([92, 90, 88], [150, 146, 138], n * 0.7 + hash(w.id, 1, 86) * 0.3);
    c = scale(c, grain(x, y, 82, 0.16) * (0.86 + 0.2 * clamp(1 - w.d1 / 14)));
    if (w.gap < 1.1) c = scale(c, 0.58);                                         // joints between the blocks
    if (vnoise(x, y, 8, 84) > 0.76) c = lerp(c, [100, 112, 70], 0.4);           // lichen
    return c;
  },
  geroell(x, y) {
    const w = worley(x, y, 8, 91);
    let c = lerp([98, 92, 84], [164, 154, 140], hash(w.id, 0, 92));
    c = scale(c, 0.8 + 0.3 * clamp(1 - w.d1 / 6));                               // round stones
    if (w.gap < 1.0) c = [64, 58, 52, 255];
    c = scale(c, grain(x, y, 93, 0.16));
    return c;
  },
  schnee(x, y) {
    const n = fbm(x, y, 101);
    let c = lerp([196, 202, 218], [240, 242, 250], n);
    if (hash(x, y, 102) > 0.985) c = [255, 255, 255, 255];
    return c;
  },
  schnee2(x, y) {
    const n = fbm(x, y, 111);
    let c = lerp([190, 196, 212], [236, 240, 248], n);
    const patch = vnoise(x, y, 16, 112);
    if (patch > 0.66) c = lerp(c, [104, 112, 84], clamp((patch - 0.66) * 5));   // grass through the snow
    else if (patch < 0.2) c = lerp(c, [120, 118, 116], 0.5);                     // a stone
    return c;
  },
  wasser(x, y) {
    const w = Math.sin((y + vnoise(x, y, 16, 121) * 20) * Math.PI / 8);
    let c = lerp([60, 96, 110], [110, 150, 160], 0.5 + w * 0.3 + (fbm(x, y, 122) - 0.5) * 0.6);
    if (w > 0.85 && hash(x, y, 123) > 0.6) c = [200, 220, 226, 255];
    return c;
  },
  schlamm(x, y) {
    const n = fbm(x, y, 131);
    let c = lerp([70, 58, 42], [112, 96, 70], n);
    c = scale(c, grain(x, y, 132, 0.26));
    if (hash(x, y, 133) > 0.95) c = [138, 128, 110, 255];                       // pebbles
    if (vnoise(x, y, 8, 134) > 0.74) c = lerp(c, [74, 90, 96], 0.5);            // puddles
    return c;
  },
  schneerand(x, y) {
    const n = fbm(x, y, 141);
    let c = lerp([170, 172, 180], [226, 230, 240], n);
    const dirt = clamp(1 - x / 26 + (vnoise(x, y, 8, 142) - 0.5) * 0.8);
    c = lerp(c, [120, 114, 106], dirt * 0.55);                                   // thrown up from the road
    if (hash(x, y, 143) > 0.97) c = [96, 90, 84, 255];
    return c;
  },
  planke(x, y) {
    if (y < 32) {                                                                // the W-beam
      const p = y / 31;
      let k = 0.62 + 0.38 * Math.sin(p * Math.PI * 2 - 0.6);
      if (p > 0.08 && p < 0.14) k = 1.08;
      let c = scale([168, 172, 176], k * grain(x, y, 151, 0.06));
      if (x % 32 === 16 && (y === 10 || y === 21)) c = [70, 72, 76, 255];         // bolts
      if (vnoise(x, y, 8, 152) > 0.8) c = lerp(c, [130, 100, 74], 0.25);           // a bit of rust
      return c;
    }
    const k = x >= 24 && x <= 39 ? 0.7 + 0.3 * Math.sin((x - 24) / 15 * Math.PI) : 0.5;
    return scale([150, 150, 154], k * grain(x, y, 153, 0.1));
  },
};
const TILES = ['asphalt', 'kiesweg', 'schneeweg', 'eisweg', 'bankett', 'gras', 'gras2', 'waldboden',
  'fels', 'geroell', 'schnee', 'schnee2', 'wasser', 'schlamm', 'schneerand', 'planke'];

function atlas() {
  const cv = new Canvas(256, 256);
  TILES.forEach((name, i) => {
    const r = region(cv, (i & 3) * 64, (i >> 2) * 64, 64, 64);
    r.fill((x, y) => TILE[name](x, y));
  });
  return cv;
}

// ---- panoramas --------------------------------------------------------------------------------

const PW = 1536, PH = 96, HOR = 66;
// the same stage colours as rally-stages.js
const SKIES = [
  { name: 'himmel1', sky: [86, 132, 196], haze: [186, 196, 204], ground: [96, 112, 70], sun: [255, 236, 200], sunYaw: 2600, seed: 1,
    ridges: [{ h: 50, c: [132, 150, 180], snow: 0.62, cell: 150, at: 900, w: 650 }, { h: 18, c: [110, 128, 140], snow: 0, cell: 90 }, { h: 12, c: [86, 108, 96], snow: 0, cell: 48 }], forest: [54, 76, 52] },
  { name: 'himmel2', sky: [70, 96, 170], haze: [214, 168, 140], ground: [92, 96, 78], sun: [255, 206, 150], sunYaw: 900, seed: 2,
    ridges: [{ h: 54, c: [120, 120, 158], snow: 0.66, cell: 120 }, { h: 30, c: [92, 92, 112], snow: 0.8, cell: 72 }], forest: [62, 70, 62] },
  { name: 'himmel3', sky: [38, 44, 86], haze: [150, 146, 170], ground: [176, 180, 196], sun: [236, 196, 210], sunYaw: 3300, seed: 3,
    ridges: [{ h: 52, c: [132, 130, 166], snow: 0.45, cell: 110 }, { h: 30, c: [170, 172, 196], snow: 0.2, cell: 60 }], forest: [70, 80, 96] },
];

function panorama(s) {
  const cv = new Canvas(PW, PH);
  const sunCol = Math.round(s.sunYaw * PW / 4096);
  const colDist = (x, c) => { const d = Math.abs(x - c) % PW; return Math.min(d, PW - d) / PW; };
  // ridged noise: sharp peaks and saddles
  const ridge = (x, rd, k) => {
    let h = 0;
    [[rd.cell, 0.62], [rd.cell / 3, 0.26], [rd.cell / 9, 0.12]].forEach(([cell, w], o) => {
      h += (1 - Math.abs(2 * vnoise(x, k * 7 + o * 3, cell, s.seed * 17 + k * 5 + o, PW) - 1)) * w;
    });
    if (rd.at !== undefined) h *= clamp(1 - colDist(x, rd.at) * PW / rd.w) ** 0.6;       // one range only
    return Math.max(1, Math.round(rd.h * clamp((h - 0.22) * 1.55) ** 1.25));
  };
  for (let x = 0; x < PW; x++) {
    const sd = colDist(x, sunCol), sunNear = clamp(1 - sd * 3) ** 2;
    const rh = s.ridges.map((rd, k) => ridge(x, rd, k));
    const fh = Math.round(3 + fbm(x, 3, s.seed * 5, [[24, 0.6], [6, 0.4]], PW) * 6);
    for (let y = 0; y < PH; y++) {
      let c;
      if (y < HOR) {
        const t = y / HOR;
        c = lerp(scale(s.sky, 0.82), s.haze, t ** 1.5);
        c = lerp(c, s.sun, sunNear * t ** 1.8 * 0.55);
        const cl = fbm(x, y * 4, s.seed * 3 + 40, [[96, 0.55], [32, 0.3], [8, 0.15]], PW);
        const band = clamp((t - 0.1) / 0.4) * (1 - clamp((t - 0.7) / 0.25));
        const cov = clamp((cl - 0.5) * 3) * band;
        if (cov > 0) c = lerp(c, lerp(lerp(s.haze, [250, 250, 250], 0.4), s.sun, sunNear * 0.5), cov * 0.7);
        // ridges, the far one first
        s.ridges.forEach((rd, k) => {
          const top = HOR - rh[k];
          if (y >= top) {
            let rc = lerp(rd.c, s.haze, k === 0 ? 0.35 : 0.15);
            // snow above the snow line, thinning out in the gullies
            const line = HOR - rd.h * rd.snow - (hash(x >> 1, 0, s.seed + k) - 0.5) * 4;
            if (rd.snow && y < line && vnoise(x, y, 4, s.seed + 60 + k, PW) > 0.3) rc = lerp(rc, [236, 238, 246], 0.78);
            rc = lerp(rc, s.sun, sunNear * 0.2);
            c = scale(rc, 0.95 + (hash(x >> 2, y >> 1, s.seed) - 0.5) * 0.08);
          }
        });
        if (y >= HOR - fh) c = lerp(s.forest, s.haze, 0.3);                      // the forest on the near hills
      } else {
        const t = (y - HOR) / (PH - HOR);
        c = lerp(lerp(s.ground, s.haze, 0.55), scale(s.ground, 0.7), t ** 0.7);
        c = scale(c, 0.94 + (fbm(x, y * 3, s.seed + 90, [[32, 0.6], [8, 0.4]], PW) - 0.5) * 0.18);
      }
      cv.set(x, y, c);
    }
  }
  // two bands of 768 under each other
  const out = new Canvas(PW / 2, PH * 2);
  for (let y = 0; y < PH; y++) for (let x = 0; x < PW; x++) {
    const band = x < PW / 2 ? 0 : 1;
    out.set(x - band * (PW / 2), y + band * PH, cv.get(x, y));
  }
  return out;
}

// ---- hud: the co-driver's calls ----------------------------------------------------------------

const OUTLINE = [20, 18, 16, 255];

function arrow(r, grade, right) {
  const ang = [180, 135, 110, 90, 65, 45, 25][grade] * Math.PI / 180;
  const col = lerp([255, 250, 230], [255, 96, 60], (6 - grade) / 6);
  const rad = grade === 0 ? 6 : 8;
  const x0 = grade === 0 ? 21 : 19, y0 = grade === 0 ? 14 : 18;
  const pts = [[x0, 30], [x0, y0]];
  const n = 16;
  for (let i = 1; i <= n; i++) {
    const p = ang * i / n;
    pts.push([x0 - rad + rad * Math.cos(p), y0 - rad * Math.sin(p)]);
  }
  if (grade === 0) pts.push([x0 - 2 * rad, y0 + 6]);
  const last = pts[pts.length - 1], prev = pts[pts.length - 2];
  const dx = last[0] - prev[0], dy = last[1] - prev[1], dl = Math.hypot(dx, dy) || 1;
  const fx = dx / dl, fy = dy / dl;
  const tip = [last[0] + fx * 6, last[1] + fy * 6];
  const head = [tip, [last[0] - fy * 5.5, last[1] + fx * 5.5], [last[0] + fy * 5.5, last[1] - fx * 5.5]];
  const mirrorPt = (p) => (right ? [31 - p[0], p[1]] : p);
  const P = pts.map(mirrorPt), H = head.map(mirrorPt);
  for (let i = 1; i < P.length; i++) r.line(P[i - 1][0], P[i - 1][1], P[i][0], P[i][1], OUTLINE, 7);
  r.poly(H.map(([x, y], k) => [x + (k === 0 ? fx * (right ? -1.5 : 1.5) : 0), y + (k === 0 ? fy * 1.5 : 0)]).map(([x, y]) => [x, y]), OUTLINE);
  // a slightly bigger head for the outline
  const Ho = H.map(([x, y]) => [x + (x - (H[0][0] + H[1][0] + H[2][0]) / 3) * 0.35, y + (y - (H[0][1] + H[1][1] + H[2][1]) / 3) * 0.35]);
  r.poly(Ho, OUTLINE);
  for (let i = 1; i < P.length; i++) r.line(P[i - 1][0], P[i - 1][1], P[i][0], P[i][1], col, 3.6);
  r.poly(H, col);
}

function hudTexture() {
  const cv = new Canvas(256, 96);
  for (let g = 0; g <= 6; g++) {
    arrow(region(cv, g * 32, 0, 32, 32), g, false);
    arrow(region(cv, g * 32, 32, 32, 32), g, true);
  }
  const cell = (i) => region(cv, i * 32, 64, 32, 32);
  const white = [250, 246, 236, 255], car = [230, 60, 40, 255];
  const drawOutlined = (r, fn) => { fn(OUTLINE, 2.5); fn(null, 0); };
  // crest: a hill and a car on top
  {
    const r = cell(0);
    r.ell(16, 26, 13, 11, OUTLINE);
    r.ell(16, 27, 11, 9, [170, 150, 110, 255]);
    r.rect(0, 26, 32, 6, [0, 0, 0, 0]);
    r.rect(10, 11, 12, 6, OUTLINE); r.rect(11, 12, 10, 4, car);
    r.rect(2, 25, 28, 3, OUTLINE); r.rect(3, 25, 26, 2, [170, 150, 110, 255]);
  }
  // jump: a ramp and a car in the air
  {
    const r = cell(1);
    r.poly([[2, 28], [14, 20], [14, 29]], OUTLINE);
    r.poly([[4, 27], [13, 21], [13, 28]], [170, 150, 110, 255]);
    r.poly([[18, 12], [30, 10], [30, 16], [18, 18]], OUTLINE);
    r.poly([[19, 13], [29, 11], [29, 15], [19, 17]], car);
    r.line(14, 14, 18, 9, white, 1.5); r.line(12, 19, 17, 15, white, 1.5);
  }
  // dip
  {
    const r = cell(2);
    for (let x = 2; x < 30; x++) { const y = 12 + 10 * Math.sin((x - 2) / 27 * Math.PI); r.disc(x, y, 2.6, OUTLINE); }
    for (let x = 2; x < 30; x++) { const y = 12 + 10 * Math.sin((x - 2) / 27 * Math.PI); r.disc(x, y, 1.4, white); }
  }
  // bumps
  {
    const r = cell(3);
    for (const yy of [12, 21]) {
      for (let x = 2; x < 30; x++) r.disc(x, yy + 3 * Math.sin(x / 4.5 * Math.PI), 2.4, OUTLINE);
      for (let x = 2; x < 30; x++) r.disc(x, yy + 3 * Math.sin(x / 4.5 * Math.PI), 1.2, white);
    }
  }
  // ford: blue waves
  {
    const r = cell(4);
    r.rect(1, 6, 30, 22, OUTLINE);
    r.rect(2, 7, 28, 20, [60, 110, 170, 255]);
    for (const yy of [11, 17, 23]) for (let x = 3; x < 29; x++) r.set(x, yy + Math.round(1.5 * Math.sin(x / 2.5)), [200, 226, 250, 255]);
  }
  // ice: a crystal
  {
    const r = cell(5);
    drawOutlined(r, (o, t) => {
      const c = o || [190, 226, 255, 255], th = o ? 4.5 : 2;
      for (let k = 0; k < 3; k++) {
        const a = k * Math.PI / 3;
        r.line(16 - 12 * Math.cos(a), 16 - 12 * Math.sin(a), 16 + 12 * Math.cos(a), 16 + 12 * Math.sin(a), c, th);
      }
      void t;
    });
  }
  // finish: a chequered flag
  {
    const r = cell(6);
    r.rect(5, 3, 3, 27, OUTLINE); r.rect(6, 4, 1, 25, [200, 200, 200, 255]);
    r.rect(7, 4, 22, 15, OUTLINE);
    for (let y = 0; y < 13; y++) for (let x = 0; x < 20; x++) r.set(8 + x, 5 + y, ((x >> 2) + (y >> 2)) & 1 ? [20, 20, 20, 255] : white);
  }
  // caution: a red triangle with "!"
  {
    const r = cell(7);
    r.poly([[16, 1], [31, 29], [1, 29]], OUTLINE);
    r.poly([[16, 5], [28, 27], [4, 27]], [226, 40, 30, 255]);
    r.poly([[16, 10], [24, 25], [8, 25]], white);
    r.rect(15, 13, 3, 7, OUTLINE); r.rect(15, 22, 3, 2, OUTLINE);
  }
  return cv;
}

// ---- fx -------------------------------------------------------------------------------------------

function fxTexture() {
  const cv = new Canvas(128, 32);
  const put = (x, y, c) => cv.set(x, y, c);
  for (let y = 0; y < 32; y++) for (let x = 0; x < 32; x++) {
    const dx = (x + 0.5 - 16) / 16, dy = (y + 0.5 - 16) / 16;
    const d = Math.hypot(dx, dy) + (vnoise(x, y, 8, 7, 32) - 0.5) * 0.35;
    // dust and snow dust: dithered discs (every texel is full or empty, so semi-transparency keeps no dark rim)
    const dens = clamp(1.1 - d * 1.15);
    if (hash(x, y, 1) < dens) put(x, y, [230, 222, 206, 255]);
    if (hash(x, y, 2) < dens * 0.95) put(32 + x, y, [240, 244, 255, 255]);
    // splash: drops flying up and out
    const a = Math.atan2(dy, dx), rr = Math.hypot(dx, dy);
    const spoke = Math.abs(Math.sin(a * 5 + 0.4));
    if ((rr < 0.35 && hash(x, y, 3) < 0.7) || (rr < 0.95 && spoke > 0.92 && hash(x, y, 4) < 0.85) || (rr < 0.8 && hash(x, y, 5) > 0.96)) put(64 + x, y, [210, 230, 245, 255]);
  }
  for (let y = 0; y < 16; y++) for (let x = 0; x < 16; x++) {
    const dx = x + 0.5 - 8, dy = y + 0.5 - 8, d = Math.hypot(dx, dy) / 8;
    const s = Math.max(0, 1 - Math.abs(dx) / 1.2) * Math.max(0, 1 - Math.abs(dy) / 7) + Math.max(0, 1 - Math.abs(dy) / 1.2) * Math.max(0, 1 - Math.abs(dx) / 7);
    const k = Math.max(s, 1 - d * 2.2);
    if (k > 0.15) put(96 + x, y, scale([255, 220, 140], clamp(k * 1.2)));        // spark
    if (d < 0.6 + (hash(x, y, 6) - 0.5) * 0.3) put(112 + x, y, scale([200, 200, 200], 0.8 + hash(x, y, 7) * 0.4));   // clod
  }
  return cv;
}

// ---- logo and icon ----------------------------------------------------------------------------------

const FONT = {
  H: ['##..##', '##..##', '##..##', '######', '######', '##..##', '##..##', '##..##'],
  O: ['.####.', '######', '##..##', '##..##', '##..##', '##..##', '######', '.####.'],
  E: ['######', '######', '##....', '#####.', '#####.', '##....', '######', '######'],
  N: ['##..##', '###.##', '######', '######', '##.###', '##..##', '##..##', '##..##'],
  R: ['#####.', '######', '##..##', '#####.', '####..', '##.##.', '##..##', '##..##'],
  A: ['.####.', '######', '##..##', '##..##', '######', '######', '##..##', '##..##'],
  U: ['##..##', '##..##', '##..##', '##..##', '##..##', '##..##', '######', '.####.'],
  S: ['.#####', '######', '##....', '#####.', '.#####', '....##', '######', '#####.'],
  C: ['.#####', '######', '##....', '##....', '##....', '##....', '######', '.#####'],
};
// a small 4x5 font for the subtitle
const SMALL = {
  A: ['.##.', '#..#', '####', '#..#', '#..#'], E: ['####', '#...', '###.', '#...', '####'], F: ['####', '#...', '###.', '#...', '#...'],
  G: ['.###', '#...', '#.##', '#..#', '.###'], L: ['#...', '#...', '#...', '#...', '####'], O: ['.##.', '#..#', '#..#', '#..#', '.##.'],
  R: ['###.', '#..#', '###.', '#.#.', '#..#'], S: ['.###', '#...', '.##.', '...#', '###.'], T: ['###.', '.#..', '.#..', '.#..', '.#..'],
  W: ['#..#', '#..#', '####', '####', '#..#'], Y: ['#.#.', '#.#.', '.#..', '.#..', '.#..'], '1': ['.#..', '##..', '.#..', '.#..', '###.'],
  '9': ['.##.', '#..#', '.###', '...#', '.##.'], '8': ['.##.', '#..#', '.##.', '#..#', '.##.'], '5': ['####', '#...', '###.', '...#', '###.'],
  ' ': ['....', '....', '....', '....', '....'],
};
function write(r, text, x, y, c) {
  let cx = x;
  for (const ch of text) {
    (SMALL[ch] || SMALL[' ']).forEach((row, gy) => [...row].forEach((p, gx) => { if (p === '#') r.set(cx + gx, y + gy, c); }));
    cx += 5;
  }
}

function logo() {
  const s = 4, gap = 3, pad = 5;
  const lines = [['HOEHEN', 0], ['RAUSCH', 14]];
  const mask = new Set();
  lines.forEach(([str, dx], li) => {
    let cx = dx;
    for (const ch of str) {
      FONT[ch].forEach((row, gy) => [...row].forEach((p, gx) => {
        if (p !== '#') return;
        for (let j = 0; j < s; j++) for (let k = 0; k < s; k++) mask.add(`${cx + gx * s + k + Math.round((7 - gy) * 0.9)},${li * (8 * s + 4) + gy * s + j}`);
      }));
      cx += 6 * s + gap;
    }
  });
  let maxX = 0;
  for (const k of mask) maxX = Math.max(maxX, +k.split(',')[0]);
  const w = maxX + 1 + pad * 2 + 4, h = 2 * (8 * s + 4) + 12 + pad * 2;
  const cv = new Canvas(Math.min(256, w), h);
  const r = region(cv, 0, 0, cv.w, cv.h);
  // a mountain ridge with snow behind the letters
  for (let x = 0; x < cv.w; x++) {
    const t = x / cv.w;
    const top = Math.round(h * 0.52 - 30 * Math.max(0, 1 - Math.abs(t - 0.62) * 3.2) - 12 * Math.max(0, 1 - Math.abs(t - 0.24) * 5) + Math.sin(x * 0.7) * 1.2);
    for (let y = top; y < h * 0.9; y++) r.set(x, y, y < top + 6 ? [230, 236, 246, 255] : lerp([70, 90, 130], [40, 54, 86], (y - top) / 40));
  }
  const has = (x, y) => mask.has(`${x},${y}`);
  for (const k of mask) {
    const [x, y] = k.split(',').map(Number);
    for (let d = 1; d <= 3; d++) r.set(x + pad + d, y + pad + d, [20, 30, 60, 255]);
  }
  for (const k of mask) {
    const [x, y] = k.split(',').map(Number);
    for (let dy = -2; dy <= 2; dy++) for (let dx = -2; dx <= 2; dx++) if (Math.abs(dx) + Math.abs(dy) <= 3) r.set(x + pad + dx, y + pad + dy, [14, 12, 16, 255]);
  }
  for (const k of mask) {
    const [x, y] = k.split(',').map(Number);
    const ly = (y % (8 * s + 4)) / (8 * s);
    const q = Math.floor(ly * 6) / 5;
    let c = lerp([255, 250, 236], [250, 176, 40], q);
    if (y >= 8 * s + 4) c = lerp([255, 236, 150], [226, 64, 36], q);
    if (!has(x, y - 1)) c = [255, 255, 246, 255];
    else if (!has(x, y + 1)) c = scale(c, 0.7);
    r.set(x + pad, y + pad, c);
  }
  const sub = 'RALLYE WOLFSGRAT 1985';
  const sw = sub.length * 5 - 1, sx = Math.round(cv.w / 2 - sw / 2), sy = h - 10;
  r.rect(sx - 4, sy - 2, sw + 8, 9, [14, 12, 16, 255]);
  write(r, sub, sx, sy, [250, 210, 90, 255]);
  return cv;
}

function icon() {
  const cv = new Canvas(16, 16);
  const r = region(cv, 0, 0, 16, 16);
  r.poly([[0, 13], [6, 3], [9, 7], [11, 5], [16, 13]], [70, 90, 140, 255]);
  r.poly([[4.4, 5.6], [6, 3], [7.8, 5.4], [6.6, 6.2]], [240, 244, 250, 255]);
  r.rect(0, 12, 16, 4, [110, 96, 76, 255]);
  r.rect(5, 10, 6, 3, [226, 50, 36, 255]);
  r.rect(6, 9, 3, 1, [150, 190, 230, 255]);
  r.outline([16, 14, 18, 255]);
  return cv;
}

const dir = process.argv[2];
if (!dir) {
  console.error('Aufruf: node tools/gen-assets/rally-art.js <vorlagen-ordner>');
  process.exit(1);
}
const out = path.join(dir, 'assets');
fs.mkdirSync(out, { recursive: true });
const files = { 'atlas.png': atlas(), 'hud.png': hudTexture(), 'fx.png': fxTexture(), 'logo.png': logo(), 'icon.png': icon() };
for (const s of SKIES) files[s.name + '.png'] = panorama(s);
for (const [name, cv] of Object.entries(files)) {
  fs.writeFileSync(path.join(out, name), cv.png());
  console.log(path.join(out, name), `${cv.w}x${cv.h}`, `${cv.colours()} Farben`);
}
