// Images of the first-person shooter template ("Ego-Shooter (3D)"):
//   fx.png    128x128  effects and HUD symbols (black = transparent, effects are drawn additively):
//                      row 0:  muzzle flash, lamp glow, dust, hit spray      (32x32 each)
//                      row 1:  explosion in four frames                     (32x32 each)
//                      row 2:  smoke (drawn subtractively), then 16x16 symbols: health, bullets,
//                              grenade, charge, radio, boat, star
//   pano.png  768x256  sea and evening sky all around Kap Morra: 1536x128 (column 0 looks along
//                      game +z, a quarter further along +x), cut into two bands stacked on top
//                      of each other for ps1lib/pano. The sun stands low in the south-west, the
//                      same direction as the sunlight baked into the level (fps-level.js).
//   node tools/gen-assets/fps-art.js <assets-dir>
'use strict';
const fs = require('fs');
const path = require('path');
const { encodePng } = require('../../src/main/convert/png');

const assetsDir = process.argv[2];
if (!assetsDir) {
  console.error('Aufruf: node tools/gen-assets/fps-art.js <assets-ordner>');
  process.exit(1);
}

let seed = 777;
const rnd = () => ((seed = (seed * 1103515245 + 12345) & 0x7fffffff) / 0x7fffffff);
const clamp = (v, lo, hi) => (v < lo ? lo : v > hi ? hi : v);
const mix = (a, b, t) => a.map((x, k) => x + (b[k] - x) * t);
const smooth = (t) => t * t * (3 - 2 * t);

function image(w, h) {
  return { width: w, height: h, rgba: Buffer.alloc(w * h * 4) };
}
function set(img, x, y, c) {
  if (x < 0 || y < 0 || x >= img.width || y >= img.height) return;
  const o = (y * img.width + x) * 4;
  for (let k = 0; k < 3; k++) img.rgba[o + k] = clamp(Math.round(c[k]), 0, 255);
  img.rgba[o + 3] = 255;
}
function get(img, x, y) {
  const o = (y * img.width + x) * 4;
  return [img.rgba[o], img.rgba[o + 1], img.rgba[o + 2]];
}
function save(name, img) {
  fs.writeFileSync(path.join(assetsDir, name), encodePng(img));
  console.log(path.join(assetsDir, name), `${img.width}x${img.height}`);
}

/** Value noise on a grid with period px (wraps horizontally when wrapW is given). */
function noise2(seedBase, wrapW) {
  const h = (x, y) => {
    let n = (x * 374761393 + y * 668265263 + seedBase * 982451653) | 0;
    n = (n ^ (n >>> 13)) * 1274126177;
    return ((n ^ (n >>> 16)) >>> 0) / 4294967295;
  };
  return (x, y, px) => {
    const gx = x / px;
    const gy = y / px;
    const x0 = Math.floor(gx);
    const y0 = Math.floor(gy);
    const fx = smooth(gx - x0);
    const fy = smooth(gy - y0);
    const W = wrapW ? Math.round(wrapW / px) : 0;
    const X = (i) => (W ? ((i % W) + W) % W : i);
    const a = h(X(x0), y0);
    const b = h(X(x0 + 1), y0);
    const c = h(X(x0), y0 + 1);
    const d = h(X(x0 + 1), y0 + 1);
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
  };
}
const fbm = (n, x, y, px, oct = 4) => {
  let s = 0;
  let amp = 0.5;
  let norm = 0;
  for (let i = 0; i < oct; i++) {
    s += n(x, y, px) * amp;
    norm += amp;
    amp *= 0.5;
    px /= 2;
  }
  return s / norm;
};

// ---- effects -------------------------------------------------------------------------------

const fx = image(128, 128);
const cell = (cx, cy, size, fn) => {
  for (let y = 0; y < size; y++) {
    for (let x = 0; x < size; x++) {
      const dx = (x + 0.5 - size / 2) / (size / 2);
      const dy = (y + 0.5 - size / 2) / (size / 2);
      const c = fn(dx, dy, Math.hypot(dx, dy), Math.atan2(dy, dx));
      if (c) set(fx, cx + x, cy + y, c);
    }
  }
};
const nfx = noise2(5);

// muzzle flash: bright core and five uneven rays
cell(0, 0, 32, (dx, dy, r, a) => {
  const rays = Math.pow(Math.max(0, Math.cos(a * 2.5 + 0.4)), 6) * (0.75 + 0.25 * Math.sin(a * 7));
  const v = clamp(1.25 - r * 2.2, 0, 1) + rays * clamp(1 - r, 0, 1) * 0.9;
  if (v < 0.04) return null;
  return mix([200, 70, 10], [255, 250, 210], clamp(v, 0, 1)).map((x) => x * clamp(v * 1.4, 0, 1));
});
// lamp glow: soft warm round light
cell(32, 0, 32, (dx, dy, r) => {
  const v = Math.pow(clamp(1 - r, 0, 1), 2.2);
  if (v < 0.03) return null;
  return [255 * v, 225 * v, 160 * v];
});
// dust: grey cloudy blob (additive, so it stays dim)
cell(64, 0, 32, (dx, dy, r) => {
  const n = nfx((dx + 1) * 16 + 64, (dy + 1) * 16, 6);
  const v = clamp((1 - r) * 1.4 - 0.25 + (n - 0.5) * 0.8, 0, 1) * 0.55;
  if (v < 0.05) return null;
  return [180 * v, 170 * v, 150 * v];
});
// hit spray: dark red mist
cell(96, 0, 32, (dx, dy, r) => {
  const n = nfx((dx + 1) * 16 + 96, (dy + 1) * 16, 5);
  const v = clamp((1 - r) * 1.5 - 0.35 + (n - 0.5) * 1.0, 0, 1) * 0.6;
  if (v < 0.06) return null;
  return [150 * v, 30 * v, 20 * v];
});
// explosion, four frames: white core -> orange fireball -> red with smoke -> dim
for (let f = 0; f < 4; f++) {
  cell(f * 32, 32, 32, (dx, dy, r) => {
    const n = fbm(nfx, (dx + 1) * 16 + f * 40, (dy + 1) * 16 + 100, 10, 3);
    const size = [0.6, 0.85, 0.95, 1.0][f];
    const edge = clamp((size - r) / size + (n - 0.5) * 0.9, 0, 1);
    if (edge < 0.04) return null;
    const heat = clamp(edge * [1.6, 1.25, 0.9, 0.55][f] - f * 0.12, 0, 1);
    const c = heat > 0.66 ? mix([255, 190, 60], [255, 250, 220], (heat - 0.66) / 0.34) : heat > 0.33 ? mix([210, 70, 15], [255, 190, 60], (heat - 0.33) / 0.33) : mix([40, 20, 15], [210, 70, 15], heat / 0.33);
    return c.map((x) => x * clamp(edge * 1.8, 0, 1) * [1, 1, 0.85, 0.6][f]);
  });
}
// smoke (subtracted from the picture: grey = darker)
cell(0, 64, 32, (dx, dy, r) => {
  const n = fbm(nfx, (dx + 1) * 16, (dy + 1) * 16 + 200, 9, 3);
  const v = clamp((1 - r) * 1.3 - 0.2 + (n - 0.5) * 0.9, 0, 1) * 0.5;
  if (v < 0.05) return null;
  return [140 * v, 140 * v, 140 * v];
});

// 16x16 symbols for the HUD (white/colour on transparent black, 1 px dark outline)
const ICONS = {
  health: { x: 32, y: 64, draw: (x, y) => (Math.abs(x - 7.5) < 2.2 && Math.abs(y - 7.5) < 6.2) || (Math.abs(y - 7.5) < 2.2 && Math.abs(x - 7.5) < 6.2), col: [230, 235, 225] },
  bullet: { x: 48, y: 64, draw: (x, y) => [3.5, 7.5, 11.5].some((bx) => Math.abs(x - bx) < 1.6 && y > (Math.abs(x - bx) < 0.8 ? 1.5 : 2.5) && y < 13.5), col: [225, 185, 90] },
  grenade: { x: 64, y: 64, draw: (x, y) => Math.hypot((x - 7.5) / 4.6, (y - 9) / 5.6) < 1 || (Math.abs(x - 7.5) < 1.6 && y > 1.5 && y < 4.5) || (x > 8 && x < 11 && y > 2 && y < 3.5), col: [150, 170, 100] },
  charge: { x: 80, y: 64, draw: (x, y) => ([4, 8, 12].some((bx) => Math.abs(x - bx) < 1.5 && y > 4.5 && y < 14.5)) || (x > 7.5 && x < 8.6 && y > 1 && y < 4.6) || (y > 1 && y < 2.2 && x > 8 && x < 12), col: [205, 150, 85] },
  radio: { x: 96, y: 64, draw: (x, y) => ((x > 1.5 && x < 14.5 && y > 6.5 && y < 14.5) && Math.hypot(x - 6, y - 10.5) > 2) || (x > 10.5 && x < 11.8 && y > 0.5 && y < 7), col: [140, 175, 130] },
  boat: { x: 112, y: 64, draw: (x, y) => (y > 8.5 && y < 12.5 && x > 1.5 + (y - 8.5) && x < 14.5 - (y - 8.5) * 0.6) || (x > 5.5 && x < 10.5 && y > 4.5 && y < 9), col: [170, 200, 225] },
  star: { x: 32, y: 80, draw: (x, y) => { const dx = x - 7.5, dy = y - 8; const a = Math.atan2(dy, dx); const r = Math.hypot(dx, dy); return r < 3.2 + 3.6 * Math.pow(Math.abs(Math.cos(a * 2.5 + Math.PI / 2)), 3); }, col: [250, 215, 80] },
};
for (const ic of Object.values(ICONS)) {
  const inside = (x, y) => x >= 0 && y >= 0 && x < 16 && y < 16 && ic.draw(x + 0.5, y + 0.5);
  for (let y = 0; y < 16; y++) {
    for (let x = 0; x < 16; x++) {
      if (inside(x, y)) set(fx, ic.x + x, ic.y + y, mix(ic.col, [255, 255, 255], y < 6 ? 0.25 : 0));
      else if ([[-1, 0], [1, 0], [0, -1], [0, 1]].some(([a, b]) => inside(x + a, y + b))) set(fx, ic.x + x, ic.y + y, [16, 16, 16]);
    }
  }
}
save('fx.png', fx);

// ---- panorama ------------------------------------------------------------------------------

const PW = 1536;
const PH = 128;
const HOR = 84;                                  // horizon row
const SUN_COL = 1041;                            // game yaw 2777 (south-west), see fps-level.js SUN
const pano = image(PW, PH);
const ncl = noise2(11, PW);
const nsea = noise2(23, PW);
const nland = noise2(31, PW);
const colDist = (x, c) => {
  const d = Math.abs(x - c) % PW;
  return Math.min(d, PW - d) / PW;            // 0 .. 0.5 (= 180 degrees)
};
const ZENITH = [58, 74, 108];
const HORIZON = [196, 176, 158];
const SUNSKY = [246, 186, 118];

// distant land: a long coast in the north-east and two islands
const LAND = [
  { c: 330, w: 260, h: 9, k: 0.6 },
  { c: 520, w: 120, h: 6, k: 0.7 },
  { c: 880, w: 40, h: 5, k: 0.9 },
  { c: 1330, w: 70, h: 7, k: 0.8 },
];
function landHeight(x) {
  let h = 0;
  for (const l of LAND) {
    const d = colDist(x, l.c) * PW;
    if (d > l.w) continue;
    const t = 1 - d / l.w;
    h = Math.max(h, l.h * Math.pow(smooth(t), l.k) * (0.65 + 0.7 * fbm(nland, x, 0, 24, 3)));
  }
  return h;
}

for (let x = 0; x < PW; x++) {
  const sd = colDist(x, SUN_COL);                     // 0 at the sun
  const sunNear = Math.pow(clamp(1 - sd * 2.6, 0, 1), 2);
  const lh = landHeight(x);
  for (let y = 0; y < PH; y++) {
    let c;
    if (y < HOR) {
      const t = y / HOR;                              // 0 top .. 1 horizon
      c = mix(ZENITH, HORIZON, Math.pow(t, 1.6));
      c = mix(c, SUNSKY, sunNear * Math.pow(t, 2.2) * 0.85);
      // clouds: stretched streaks, brighter towards the sun, darker undersides
      const cl = fbm(ncl, x, y * 4.5, 96, 4);
      const band = smooth(clamp((t - 0.15) / 0.5, 0, 1)) * (1 - smooth(clamp((t - 0.82) / 0.18, 0, 1)));
      const cov = clamp((cl - 0.48) * 3.2, 0, 1) * band;
      if (cov > 0) {
        const lit = mix([150, 140, 150], [255, 214, 160], sunNear);
        const shade = mix(lit, [92, 88, 104], clamp((fbm(ncl, x + 300, y * 4.5 + 40, 40, 2) - 0.4) * 1.5, 0, 1) * 0.6);
        c = mix(c, shade, cov * 0.85);
      }
      // the sun itself, half hidden in haze
      const sy = HOR - 12;
      const r = Math.hypot((colDist(x, SUN_COL) * PW), (y - sy) * 1.0);
      if (r < 7) c = mix(c, [255, 244, 210], clamp((7 - r) / 2.5, 0, 1));
      else if (r < 22) c = mix(c, [255, 220, 160], Math.pow((22 - r) / 15, 2) * 0.5);
      // land on the horizon
      if (y >= HOR - lh) c = mix([70, 74, 84], mix(HORIZON, [120, 110, 112], 0.6), clamp((HOR - y) / 12, 0, 0.5));
    } else {
      const t = (y - HOR) / (PH - HOR);               // 0 horizon .. 1 bottom
      c = mix([118, 124, 130], [34, 50, 64], Math.pow(t, 0.55));
      const w = fbm(nsea, x * 0.6, (y - HOR) * 6, 12, 3);
      c = c.map((v) => v * (0.88 + (w - 0.5) * 0.35));
      // glitter path under the sun
      const glit = sunNear * Math.pow(clamp(1 - colDist(x, SUN_COL) * PW / (10 + t * 60), 0, 1), 1.5);
      if (glit > 0 && w > 0.5) c = mix(c, [255, 220, 170], clamp(glit * (w - 0.5) * 4, 0, 0.9));
      if (y === HOR) c = mix(c, [160, 158, 156], 0.5);
    }
    set(pano, x, y, c);
  }
}
// two bands of 768 under each other
const out = image(768, 256);
for (let y = 0; y < PH; y++) {
  for (let x = 0; x < PW; x++) {
    const band = x < 768 ? 0 : 1;
    set(out, x - band * 768, y + band * PH, get(pano, x, y));
  }
}
save('pano.png', out);
