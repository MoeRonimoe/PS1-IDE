// Images of the cage football template ("Fußball (3D)"):
//   pitch.png  512x256  artificial turf of the whole cage floor (36 x 20 m) with stripes and lines
//   ads.png    192x128  eight advertising boards (96x32 each, 3 m x 1 m in the game)
//   glow.png    32x32   soft light for the floodlights (drawn additively)
//   pano.png   768x256  only if <render-dir> is given: the 1536x128 city panorama rendered by
//                       tools/gen-assets/football-scene.py, rolled so that column 0 looks along
//                       game +z and cut into two bands stacked on top of each other
//   node tools/gen-assets/football-art.js <assets-dir> [render-dir]
'use strict';
const fs = require('fs');
const path = require('path');
const { decodePng, encodePng } = require('../../src/main/convert/png');

const [assetsDir, renderDir] = process.argv.slice(2);
if (!assetsDir) {
  console.error('Aufruf: node tools/gen-assets/football-art.js <assets-ordner> [render-ordner]');
  process.exit(1);
}

let seed = 1234;
const rnd = () => ((seed = (seed * 1103515245 + 12345) & 0x7fffffff) / 0x7fffffff);
const clamp = (v, lo, hi) => (v < lo ? lo : v > hi ? hi : v);

function image(w, h) {
  return { width: w, height: h, rgba: Buffer.alloc(w * h * 4) };
}
function put(img, x, y, c, a = 1) {
  if (x < 0 || y < 0 || x >= img.width || y >= img.height) return;
  const o = (y * img.width + x) * 4;
  for (let k = 0; k < 3; k++) img.rgba[o + k] = Math.round(img.rgba[o + k] * (1 - a) + c[k] * a);
  img.rgba[o + 3] = 255;
}
function save(name, img) {
  fs.writeFileSync(path.join(assetsDir, name), encodePng(img));
  console.log(path.join(assetsDir, name), `${img.width}x${img.height}`);
}

// ---- pitch ---------------------------------------------------------------------------------
// world: x -1800..1800 (u 0..511), z +1000..-1000 (v 0..255, v = 0 is the far side), in cm
const HX = 1800, HZ = 1000, LINE = 1785, LZ = 985, AREA_R = 500, POST = 150;
const lineHalf = 5;

function segDist(px, pz, ax, az, bx, bz) {
  const dx = bx - ax, dz = bz - az;
  const t = clamp(((px - ax) * dx + (pz - az) * dz) / (dx * dx + dz * dz), 0, 1);
  return Math.hypot(px - (ax + dx * t), pz - (az + dz * t));
}
/** distance to an arc around (cx, cz) with radius r between the angles a0..a1 (radians, a0 < a1) */
function arcDist(px, pz, cx, cz, r, a0, a1) {
  let a = Math.atan2(pz - cz, px - cx);
  while (a < a0) a += Math.PI * 2;
  if (a <= a1) return Math.abs(Math.hypot(px - cx, pz - cz) - r);
  const e0 = [cx + Math.cos(a0) * r, cz + Math.sin(a0) * r], e1 = [cx + Math.cos(a1) * r, cz + Math.sin(a1) * r];
  return Math.min(Math.hypot(px - e0[0], pz - e0[1]), Math.hypot(px - e1[0], pz - e1[1]));
}
function lineDist(x, z) {
  let d = Infinity;
  // boundary, halfway line, centre circle and spot
  d = Math.min(d, segDist(x, z, -LINE, -LZ, LINE, -LZ), segDist(x, z, -LINE, LZ, LINE, LZ));
  d = Math.min(d, segDist(x, z, -LINE, -LZ, -LINE, LZ), segDist(x, z, LINE, -LZ, LINE, LZ));
  d = Math.min(d, segDist(x, z, 0, -LZ, 0, LZ));
  d = Math.min(d, Math.abs(Math.hypot(x, z) - 300), Math.max(0, Math.hypot(x, z) - 12));
  for (const s of [-1, 1]) {
    const gx = s * LINE;
    // penalty area: quarter circles around the posts, joined by a straight line
    d = Math.min(d, segDist(x, z, gx - s * AREA_R, -POST, gx - s * AREA_R, POST));
    if (s > 0) {
      d = Math.min(d, arcDist(x, z, gx, -POST, AREA_R, Math.PI, Math.PI * 1.5));
      d = Math.min(d, arcDist(x, z, gx, POST, AREA_R, Math.PI * 0.5, Math.PI));
    } else {
      d = Math.min(d, arcDist(x, z, gx, -POST, AREA_R, Math.PI * 1.5, Math.PI * 2));
      d = Math.min(d, arcDist(x, z, gx, POST, AREA_R, 0, Math.PI * 0.5));
    }
    d = Math.min(d, Math.max(0, Math.hypot(x - (gx - s * 1000), z) - 10));      // second penalty mark
    for (const t of [-1, 1]) {                                                    // corner arcs
      const a0 = s > 0 ? (t > 0 ? Math.PI : Math.PI * 0.5) : (t > 0 ? Math.PI * 1.5 : 0);
      d = Math.min(d, arcDist(x, z, gx, t * LZ, 30, a0, a0 + Math.PI * 0.5));
    }
  }
  return d;
}
function pitch() {
  const W = 512, H = 256, img = image(W, H), SS = 3;
  const sx = (2 * HX) / W, sz = (2 * HZ) / H;
  for (let v = 0; v < H; v++) for (let u = 0; u < W; u++) {
    const x0 = -HX + (u + 0.5) * sx, z0 = HZ - (v + 0.5) * sz;
    // turf: mowing stripes of 3 m, a little noise, worn goal mouths and centre, darker along the boards
    const stripe = Math.floor((x0 + HX) / 300) % 2 ? 1.07 : 0.94;
    let k = stripe * (0.96 + rnd() * 0.08);
    let col = [48, 122, 44];
    const wear = (cx, cz, r, amt) => {
      const w = Math.exp(-((x0 - cx) ** 2 + (z0 - cz) ** 2) / (r * r)) * amt;
      col = [col[0] * (1 - w) + 70 * w, col[1] * (1 - w) + 98 * w, col[2] * (1 - w) + 48 * w];
    };
    wear(1650, 0, 230, 0.55);
    wear(-1650, 0, 230, 0.55);
    wear(0, 0, 140, 0.35);
    const edge = Math.min(HX - Math.abs(x0), HZ - Math.abs(z0));
    if (edge < 60) k *= 0.82 + 0.18 * (edge / 60);
    col = col.map((c) => c * k);
    // lines, supersampled
    let cover = 0;
    for (let a = 0; a < SS; a++) for (let b = 0; b < SS; b++) {
      const x = -HX + (u + (a + 0.5) / SS) * sx, z = HZ - (v + (b + 0.5) / SS) * sz;
      if (lineDist(x, z) < lineHalf) cover++;
    }
    cover /= SS * SS;
    const lc = [228, 234, 224].map((c) => c * (0.88 + rnd() * 0.12));
    put(img, u, v, col.map((c, i) => c * (1 - cover) + lc[i] * cover));
  }
  return img;
}

// ---- stroke font (same glyphs as the game: lines in a 5 x 5 grid) --------------------------
const FONT = {
  A: '0401 0110 1030 3041 4144 0242', B: '0004 0030 3041 4132 0232 3243 4334 3404', C: '4010 1001 0103 0314 1444',
  D: '0004 0030 3041 4143 4334 3404', E: '0004 0040 0232 0444', F: '0004 0040 0232', G: '4010 1001 0103 0314 1444 4442 4222',
  H: '0004 4044 0242', I: '1030 2024 1434', J: '4043 4334 3414 1403', K: '0004 0212 1240 1244', L: '0004 0444',
  M: '0400 0022 2240 4044', N: '0400 0044 4440', O: '1030 3041 4143 4334 3414 1403 0301 0110', P: '0004 0030 3041 4132 3202',
  Q: '1030 3041 4143 4334 3414 1403 0301 0110 2344', R: '0004 0030 3041 4132 3202 2244', S: '4010 1001 0112 1232 3243 4334 3404',
  T: '0040 2024', U: '0003 0314 1434 3443 4340', V: '0002 0224 2442 4240', W: '0004 0422 2244 4440', X: '0044 4004',
  Y: '0022 4022 2224', Z: '0040 4004 0444', 1: '1120 2024 1434', 2: '0110 1030 3041 4142 4204 0444', '+': '0222 2024 2242',
};
function strokeText(img, text, x0, y0, w, h, th, col) {
  // thick anti-aliased strokes
  const segs = [];
  let x = x0;
  for (const ch of text) {
    const g = FONT[ch];
    if (g) for (const s of g.split(' ')) {
      const p = s.split('').map(Number);
      segs.push([x + (p[0] * w) / 4, y0 + (p[1] * h) / 4, x + (p[2] * w) / 4, y0 + (p[3] * h) / 4]);
    }
    x += w * 1.5;
  }
  for (let py = 0; py < img.height; py++) for (let px = 0; px < img.width; px++) {
    let d = Infinity;
    for (const [ax, ay, bx, by] of segs) d = Math.min(d, segDist(px + 0.5, py + 0.5, ax, ay, bx, by));
    const a = clamp(th / 2 + 0.5 - d, 0, 1);
    if (a > 0) put(img, px, py, col, a);
  }
}
const textWidth = (t, w) => t.length * w * 1.5 - w * 0.5;

// ---- advertising boards ----------------------------------------------------------------------
const ADS = [
  { text: 'TRINKHALLE', bg: [[200, 30, 30], [140, 16, 16]], fg: [255, 236, 120] },
  { text: 'GLUECK AUF', bg: [[20, 20, 24], [44, 44, 50]], fg: [255, 200, 40] },
  { text: 'FRITTENBUDE', bg: [[255, 214, 40], [235, 160, 20]], fg: [150, 20, 20] },
  { text: 'PS1 IDE', bg: [[30, 50, 140], [16, 24, 80]], fg: [255, 255, 255] },
  { text: 'TAUBENVEREIN', bg: [[230, 232, 236], [180, 186, 196]], fg: [40, 70, 160] },
  { text: 'BOLZPLATZ', bg: [[20, 110, 50], [10, 70, 30]], fg: [255, 255, 255] },
  { text: 'KOHLE + STAHL', bg: [[70, 72, 80], [36, 38, 44]], fg: [255, 130, 40] },
  { text: 'CURRYWURST', bg: [[240, 120, 20], [190, 60, 10]], fg: [255, 250, 230] },
];
function ads() {
  const img = image(192, 128);
  ADS.forEach((ad, i) => {
    const ox = (i % 2) * 96, oy = Math.floor(i / 2) * 32;
    const panel = image(96, 32);
    for (let y = 0; y < 32; y++) for (let x = 0; x < 96; x++) {
      const t = y / 31;
      put(panel, x, y, ad.bg[0].map((c, k) => c * (1 - t) + ad.bg[1][k] * t));
    }
    for (let x = 0; x < 96; x++) { put(panel, x, 0, [20, 20, 20]); put(panel, x, 31, [10, 10, 10]); }
    for (let y = 0; y < 32; y++) { put(panel, 0, y, [16, 16, 16], 0.6); put(panel, 95, y, [16, 16, 16], 0.6); }
    // letters as big as fit
    let w = 9, h = 16;
    while (textWidth(ad.text, w) > 86) w -= 0.5;
    const th = w > 7 ? 2.4 : 1.8;
    strokeText(panel, ad.text, (96 - textWidth(ad.text, w)) / 2, 8, w, h, th, ad.fg);
    for (let y = 0; y < 32; y++) for (let x = 0; x < 96; x++) {
      const s = (y * 96 + x) * 4;
      put(img, ox + x, oy + y, [panel.rgba[s], panel.rgba[s + 1], panel.rgba[s + 2]]);
    }
  });
  return img;
}

// ---- floodlight glow ---------------------------------------------------------------------
function glow() {
  const img = image(32, 32);
  for (let y = 0; y < 32; y++) for (let x = 0; x < 32; x++) {
    const r = Math.hypot(x - 15.5, y - 15.5) / 16;
    const a = clamp(1 - r, 0, 1);
    const v = Math.round(255 * (a * a * 0.85 + (r < 0.25 ? (0.25 - r) * 0.6 : 0)));
    put(img, x, y, [v, v, Math.round(v * 0.92)]);
  }
  return img;
}

fs.mkdirSync(assetsDir, { recursive: true });
save('pitch.png', pitch());
save('ads.png', ads());
save('glow.png', glow());

// ---- panorama ----------------------------------------------------------------------------
if (renderDir) {
  const raw = decodePng(fs.readFileSync(path.join(renderDir, 'pano_raw.png')));
  const W = raw.width, H = raw.height;
  if (W !== 1536 || H !== 128) throw new Error(`pano_raw.png ist ${W}x${H}, erwartet 1536x128`);
  const BW = W / 2;
  const out = image(BW, H * 2);
  for (let c = 0; c < W; c++) {
    const src = (c + W / 2) % W;              // Blender's equirect image has +y (game +z) in its centre
    const band = Math.floor(c / BW);
    for (let y = 0; y < H; y++) {
      const s = (y * W + src) * 4;
      put(out, c % BW, band * H + y, [raw.rgba[s], raw.rgba[s + 1], raw.rgba[s + 2]]);
    }
  }
  save('pano.png', out);
  const avg = (y) => {
    const sum = [0, 0, 0];
    for (let x = 0; x < W; x++) for (let k = 0; k < 3; k++) sum[k] += raw.rgba[(y * W + x) * 4 + k];
    return sum.map((v) => Math.round(v / W));
  };
  console.log('Himmel oben (Zeile 0):', avg(0).join(','), ' Boden unten (Zeile 127):', avg(127).join(','));
}
