// Generates the pictures of the template LEUCHTFEUER (a picture story on two discs), all drawn in code:
//   assets/cover.png        256x144: the lighthouse at night (title picture, on every disc)
//   assets/page1..6.png     256x144: the six pictures of the story (1-3 = chapter 1 on disc 1,
//                           4-6 = chapter 2 on disc 2)
//   assets/logo.png         the title lettering (4 bpp, transparent)
//   assets/cd.png           48x48 a CD for the "insert disc" screen (4 bpp, transparent)
//   src/scenes.h            where the lamp, the boat's lantern, the horizon ... are in each picture
//                           (main.c draws its effects there)
//   node tools/gen-assets/story-art.js <template-dir>
'use strict';
const fs = require('fs');
const path = require('path');
const { hex, Canvas, hash } = require('./pixel');

const W = 256;
const H = 144;
const C = (s) => hex(s).slice(0, 3);
const lerp = (a, b, t) => a + (b - a) * t;
const mixc = (a, b, t) => [lerp(a[0], b[0], t), lerp(a[1], b[1], t), lerp(a[2], b[2], t)];
const clamp01 = (v) => Math.max(0, Math.min(1, v));
const mul = (c, k) => [c[0] * k, c[1] * k, c[2] * k];

/** colour along a list of stops [[t, colour], ...] */
function grad(stops, t) {
  if (t <= stops[0][0]) return stops[0][1];
  for (let i = 1; i < stops.length; i++) {
    if (t <= stops[i][0]) return mixc(stops[i - 1][1], stops[i][1], (t - stops[i - 1][0]) / (stops[i][0] - stops[i - 1][0]));
  }
  return stops[stops.length - 1][1];
}

/** An RGB picture in floats (blending, additive light), with a mask of the pixels drawn. */
class Pic {
  constructor(w = W, h = H) {
    this.w = w;
    this.h = h;
    this.d = new Float32Array(w * h * 3);
    this.al = new Uint8Array(w * h);
  }
  inside(x, y) {
    return x >= 0 && y >= 0 && x < this.w && y < this.h;
  }
  get(x, y) {
    x = Math.floor(x);
    y = Math.floor(y);
    if (!this.inside(x, y)) return [0, 0, 0];
    const o = (y * this.w + x) * 3;
    return [this.d[o], this.d[o + 1], this.d[o + 2]];
  }
  put(x, y, c, a = 1) {
    x = Math.floor(x);
    y = Math.floor(y);
    if (!c || a <= 0 || !this.inside(x, y)) return;
    const o = (y * this.w + x) * 3;
    const k = Math.min(1, a);
    for (let i = 0; i < 3; i++) this.d[o + i] += (c[i] - this.d[o + i]) * k;
    if (a >= 0.5) this.al[y * this.w + x] = 1;
  }
  add(x, y, c, k = 1) {
    x = Math.floor(x);
    y = Math.floor(y);
    if (!this.inside(x, y)) return;
    const o = (y * this.w + x) * 3;
    for (let i = 0; i < 3; i++) this.d[o + i] += c[i] * k;
  }
  rect(x, y, w, h, c, a = 1) {
    for (let j = 0; j < h; j++) for (let i = 0; i < w; i++) this.put(x + i, y + j, typeof c === 'function' ? c(x + i, y + j) : c, a);
  }
  /** filled polygon (pixel centres inside); c may be a function (x, y) => colour */
  poly(pts, c, a = 1) {
    const ys = pts.map((p) => p[1]);
    const xs = pts.map((p) => p[0]);
    const x0 = Math.max(0, Math.floor(Math.min(...xs)));
    const x1 = Math.min(this.w - 1, Math.ceil(Math.max(...xs)));
    for (let y = Math.max(0, Math.floor(Math.min(...ys))); y <= Math.min(this.h - 1, Math.ceil(Math.max(...ys))); y++) {
      for (let x = x0; x <= x1; x++) {
        const px = x + 0.5;
        const py = y + 0.5;
        let inside = false;
        for (let i = 0, j = pts.length - 1; i < pts.length; j = i++) {
          const [xi, yi] = pts[i];
          const [xj, yj] = pts[j];
          if (yi > py !== yj > py && px < ((xj - xi) * (py - yi)) / (yj - yi) + xi) inside = !inside;
        }
        if (inside) this.put(x, y, typeof c === 'function' ? c(x, y) : c, a);
      }
    }
  }
  /** filled ellipse; c may be a function (x, y, dx, dy) => colour (dx, dy from -1 to 1) */
  ell(cx, cy, rx, ry, c, a = 1) {
    for (let y = Math.floor(cy - ry - 1); y <= cy + ry + 1; y++) {
      for (let x = Math.floor(cx - rx - 1); x <= cx + rx + 1; x++) {
        const dx = (x + 0.5 - cx) / rx;
        const dy = (y + 0.5 - cy) / ry;
        if (dx * dx + dy * dy <= 1) this.put(x, y, typeof c === 'function' ? c(x, y, dx, dy) : c, a);
      }
    }
  }
  line(x0, y0, x1, y1, c, a = 1) {
    const n = Math.max(1, Math.ceil(Math.hypot(x1 - x0, y1 - y0) * 1.5));
    for (let i = 0; i <= n; i++) this.put(x0 + ((x1 - x0) * i) / n, y0 + ((y1 - y0) * i) / n, c, a);
  }
  /** soft additive light around (cx, cy) */
  glow(cx, cy, r, c, k = 1, { yMax = Infinity, sy = 1 } = {}) {
    for (let y = Math.floor(cy - r * sy); y <= cy + r * sy; y++) {
      if (y > yMax) break;
      for (let x = Math.floor(cx - r); x <= cx + r; x++) {
        const d = Math.hypot(x + 0.5 - cx, (y + 0.5 - cy) / sy) / r;
        if (d < 1) this.add(x, y, c, k * (1 - d) * (1 - d));
      }
    }
  }
  canvas() {
    const cv = new Canvas(this.w, this.h);
    for (let y = 0; y < this.h; y++) {
      for (let x = 0; x < this.w; x++) {
        if (!this.al[y * this.w + x]) continue;
        const o = (y * this.w + x) * 3;
        cv.set(x, y, [0, 1, 2].map((i) => Math.max(0, Math.min(255, Math.round(this.d[o + i])))).concat(255));
      }
    }
    return cv;
  }
}

// ---- scene parts ---------------------------------------------------------------------------------

function sky(p, horizon, stops) {
  for (let y = 0; y < horizon; y++) {
    const c = grad(stops, y / Math.max(1, horizon - 1));
    for (let x = 0; x < W; x++) p.put(x, y, c);
  }
}

function stars(p, maxY, seed, density = 0.012) {
  for (let y = 0; y < maxY; y++) {
    for (let x = 0; x < W; x++) {
      const h = hash(x, y, seed);
      if (h > density) continue;
      const b = 0.35 + 0.65 * hash(x, y, seed + 1);
      const fade = clamp01(1.25 - y / maxY);
      const c = hash(x, y, seed + 2) < 0.3 ? [255, 236, 200] : [215, 228, 255];
      p.put(x, y, c, b * fade);
      if (h < density * 0.07) {
        for (const [dx, dy] of [[-1, 0], [1, 0], [0, -1], [0, 1]]) p.put(x + dx, y + dy, c, 0.45 * fade);
      }
    }
  }
}

function moon(p, cx, cy, r, glowK = 0.8) {
  p.glow(cx, cy, r * 4.2, [70, 82, 120], glowK);
  p.ell(cx, cy, r, r, (x, y, dx, dy) => {
    const l = 1 - 0.28 * clamp01((dx + dy) * 0.5 + 0.45);
    return mul([240, 236, 214], l);
  });
  for (const [ox, oy, cr] of [[-0.35, -0.2, 0.22], [0.25, 0.3, 0.16], [0.1, -0.45, 0.12], [-0.1, 0.5, 0.1]]) {
    p.ell(cx + ox * r, cy + oy * r, cr * r, cr * r, (x, y) => mul(p.get(x, y), 0.86));
  }
}

function sun(p, cx, cy, r, core, halo, glowR, glowK, horizon) {
  p.glow(cx, cy, glowR, halo, glowK, { yMax: horizon - 1 });
  p.ell(cx, cy, r, r, (x, y, dx, dy) => (y < horizon ? mixc(core, [255, 250, 230], clamp01(0.6 - dy * 0.5)) : null));
}

/** a cloud from blobs [[cx, cy, rx, ry], ...]: light on top, darker below, soft at the edge */
function cloud(p, blobs, light, dark, alpha = 1, seed = 1) {
  const x0 = Math.floor(Math.min(...blobs.map((b) => b[0] - b[2])));
  const x1 = Math.ceil(Math.max(...blobs.map((b) => b[0] + b[2])));
  const y0 = Math.floor(Math.min(...blobs.map((b) => b[1] - b[3])));
  const y1 = Math.ceil(Math.max(...blobs.map((b) => b[1] + b[3])));
  for (let y = y0; y <= y1; y++) {
    for (let x = x0; x <= x1; x++) {
      let m = 0;
      for (const [cx, cy, rx, ry] of blobs) {
        const dx = (x + 0.5 - cx) / rx;
        const dy = (y + 0.5 - cy) / ry;
        m = Math.max(m, 1 - dx * dx - dy * dy);
      }
      if (m <= 0) continue;
      const t = clamp01((y - y0) / Math.max(1, y1 - y0));
      const n = (hash(x >> 1, y >> 1, seed) - 0.5) * 0.1;
      p.put(x, y, mul(mixc(light, dark, clamp01(t * 1.1 + n)), 1 + n), clamp01(m * 3.2) * alpha);
    }
  }
}

/** a row of clouds between x0 and x1 around height y */
function cloudBank(p, x0, x1, y, size, light, dark, seed, alpha = 1) {
  let x = x0;
  let k = 0;
  while (x < x1) {
    const w = size * (0.8 + hash(k, 1, seed) * 0.9);
    const blobs = [];
    const n = 3 + Math.floor(hash(k, 2, seed) * 3);
    for (let i = 0; i < n; i++) {
      const bx = x + (w * (i + 0.5)) / n;
      const by = y - hash(k, 10 + i, seed) * size * 0.35;
      const r = size * (0.28 + hash(k, 20 + i, seed) * 0.3);
      blobs.push([bx, by, r * 1.5, r * 0.75]);
    }
    blobs.push([x + w / 2, y + size * 0.12, w * 0.6, size * 0.22]);
    cloud(p, blobs, light, dark, alpha, seed + k);
    x += w * (0.75 + hash(k, 3, seed) * 0.5);
    k++;
  }
}

/** calm sea: gradient, wave crests in perspective, optional reflection column of the sun or moon */
function sea(p, horizon, stops, { seed = 3, crest, trough, refl = null, glitter = 0.55 } = {}) {
  for (let y = horizon; y < H; y++) {
    const c = grad(stops, (y - horizon) / (H - horizon));
    for (let x = 0; x < W; x++) p.put(x, y, c);
  }
  let y = horizon + 1;
  let k = 0;
  while (y < H) {
    const t = (y - horizon) / (H - horizon);
    const len = 2 + t * 11;
    let x = -20 + hash(k, 0, seed) * 10;
    let i = 0;
    while (x < W) {
      const h = hash(k, i, seed);
      const L = Math.round(len * (0.5 + h));
      if (h < 0.62) {
        for (let j = 0; j < L; j++) {
          p.put(x + j, y, crest, 0.3 + 0.35 * t);
          if (t > 0.25) p.put(x + j + 1, y + 1, trough, 0.35);
        }
      }
      x += L + len * (0.5 + hash(k, i + 50, seed) * 1.4);
      i++;
    }
    y += 1 + Math.floor(t * 4.5) + (hash(k, 99, seed) < 0.5 ? 0 : 1);
    k++;
  }
  if (refl) {
    for (let yy = horizon; yy < H; yy++) {
      const t = (yy - horizon) / (H - horizon);
      const half = refl.w0 + t * refl.w1;
      p.glow(refl.x, yy, half * 1.6, refl.color, 0.012 * refl.k, { sy: 0.2 });
      for (let x = Math.floor(refl.x - half); x <= refl.x + half; x++) {
        const d = Math.abs(x - refl.x) / half;
        if (hash(x >> 1, yy, seed + 7) < glitter * (1 - d * d)) p.put(x, yy, refl.color, 0.45 + 0.45 * (1 - d));
      }
    }
  }
}

/** rock or cliff: polygon, shaded from its top edge, with big facets */
function rock(p, pts, { top, mid, dark, edge = null, seed = 5, depth = 36 }) {
  const mask = new Pic(W, H);
  mask.poly(pts, [1, 1, 1]);
  const topY = new Array(W).fill(-1);
  for (let x = 0; x < W; x++) {
    for (let y = 0; y < H; y++) {
      if (mask.al[y * W + x]) {
        topY[x] = y;
        break;
      }
    }
  }
  for (let y = 0; y < H; y++) {
    for (let x = 0; x < W; x++) {
      if (!mask.al[y * W + x]) continue;
      const dep = y - topY[x];
      const facet = 0.84 + hash(Math.floor(x / 7), Math.floor((y + x * 0.4) / 5), seed) * 0.3;
      const grain = 1 + (hash(x, y, seed + 1) - 0.5) * 0.1;
      const slope = (topY[Math.min(W - 1, x + 2)] - topY[Math.max(0, x - 2)]) * 0.04;
      let c = grad([[0, top], [0.35, mid], [1, dark]], dep / depth);
      c = mul(c, clamp01(facet * grain - slope * 0.5) * 1.05);
      if (edge && dep < 2) c = mixc(c, edge, dep === 0 ? 0.8 : 0.4);
      p.put(x, y, c);
    }
  }
  return topY;
}

/** lighthouse: red and white bands, gallery, lantern room, roof. Returns the lamp's position. */
function lighthouse(p, x, baseY, h, { lit = false, dim = 1, glass = [60, 70, 92], tint = [1, 1, 1] } = {}) {
  const wb = Math.max(5, Math.round(h * 0.3));
  const wt = Math.max(3, Math.round(h * 0.19));
  const top = baseY - Math.round(h * 0.76);
  const band = C('#c23b32');
  const wall = C('#ece6d6');
  for (let y = top; y <= baseY; y++) {
    const t = (baseY - y) / (baseY - top);
    const half = lerp(wb, wt, t) / 2;
    for (let xx = Math.floor(x - half); xx <= Math.ceil(x + half); xx++) {
      const u = (xx + 0.5 - x) / half;
      if (Math.abs(u) > 1.05) continue;
      const c = Math.floor(t * 4.2) % 2 ? band : wall;
      const shade = 1.06 - 0.5 * clamp01((u + 0.15) * 0.9);
      p.put(xx, y, [c[0] * shade * dim * tint[0], c[1] * shade * dim * tint[1], c[2] * shade * dim * tint[2]]);
    }
  }
  const dark = mul([42, 40, 48], dim);
  // door and two small windows
  const dw = Math.max(2, Math.round(wb * 0.22));
  p.rect(Math.round(x - dw / 2), baseY - Math.max(3, Math.round(h * 0.09)), dw, Math.max(3, Math.round(h * 0.09)), dark);
  for (const f of [0.35, 0.6]) p.rect(Math.round(x - 0.5), Math.round(baseY - h * 0.76 * f), 1, Math.max(1, Math.round(h * 0.04)), lit ? [255, 214, 130] : dark);
  // gallery with railing
  const gw = wt + Math.max(4, Math.round(h * 0.08));
  p.rect(Math.round(x - gw / 2), top - 1, gw, 2, mul([58, 56, 62], dim));
  const lh = Math.max(3, Math.round(h * 0.11));
  const lw = Math.max(3, wt - 1);
  const ly = top - 1 - lh;
  p.rect(Math.round(x - gw / 2), ly + lh - 3, 1, 3, dark);
  p.rect(Math.round(x + gw / 2) - 1, ly + lh - 3, 1, 3, dark);
  p.rect(Math.round(x - gw / 2), ly + lh - 3, gw, 1, dark);
  // lantern room: glowing glass or dark glass, with frames
  for (let y = ly; y < ly + lh; y++) {
    for (let xx = Math.round(x - lw / 2); xx < Math.round(x - lw / 2) + lw; xx++) {
      const u = Math.abs(xx + 0.5 - x) / (lw / 2);
      const c = lit ? mixc([255, 255, 236], [255, 196, 90], clamp01(u * 0.9)) : glass;
      p.put(xx, y, (xx - Math.round(x - lw / 2)) % 3 === 2 && !lit ? dark : c);
    }
  }
  // roof and the ball on top
  const rw = lw / 2 + 1.5;
  p.poly([[x - rw, ly + 0.5], [x + rw, ly + 0.5], [x + rw * 0.3, ly - rw * 0.9], [x - rw * 0.3, ly - rw * 0.9]], mul([120, 34, 30], dim));
  p.rect(Math.round(x - 0.5), Math.floor(ly - rw * 0.9) - 2, 1, 2, dark);
  const lamp = { x: Math.round(x), y: Math.round(ly + lh / 2) };
  if (lit) {
    p.glow(lamp.x, lamp.y, h * 0.55, [255, 214, 140], 0.5);
    p.glow(lamp.x, lamp.y, h * 0.2, [255, 240, 200], 0.6);
  }
  return lamp;
}

function house(p, x, baseY, w, h, { wall, roof, window: win }) {
  p.rect(x, baseY - h, w, h, (xx) => mul(wall, xx > x + w * 0.6 ? 0.78 : 1));
  p.poly([[x - 2, baseY - h + 0.5], [x + w + 2, baseY - h + 0.5], [x + w / 2, baseY - h - h * 0.7]], roof);
  p.rect(x + 2, baseY - h + 2, 2, 2, win);
  if (w > 9) p.rect(x + w - 4, baseY - h + 2, 2, 2, win);
  p.rect(x + Math.floor(w / 2) - 1, baseY - 3, 2, 3, mul(wall, 0.45));
}

/** fishing boat, tilted by ang (radians); returns the lantern position */
function boat(p, cx, cy, s, ang, { hull = [70, 44, 36], cabin = [200, 190, 170], dim = 1, lantern = true } = {}) {
  const ca = Math.cos(ang);
  const sa = Math.sin(ang);
  const T = ([x, y]) => [cx + (x * ca - y * sa) * s, cy + (x * sa + y * ca) * s];
  p.poly([[-11, -1], [11, -2], [8, 3], [-8, 3]].map(T), mul(hull, dim));
  p.poly([[-11, -1], [11, -2], [11, -1], [-11, 0]].map(T), mul([150, 60, 44], dim));
  p.poly([[-5, -1], [1, -1], [1, -5], [-5, -5]].map(T), mul(cabin, dim));
  p.poly([[-4, -4], [-2, -4], [-2, -3], [-4, -3]].map(T), lantern ? [255, 214, 120] : mul([50, 60, 80], dim));
  const [mx0, my0] = T([4, -1]);
  const [mx1, my1] = T([4, -12]);
  p.line(mx0, my0, mx1, my1, mul([60, 46, 40], dim));
  const [lx, ly] = T([4, -12]);
  if (lantern) {
    p.glow(lx, ly, 9 * s, [255, 200, 120], 0.7);
    p.rect(Math.round(lx), Math.round(ly), 1, 1, [255, 246, 200]);
  }
  return { x: Math.round(lx), y: Math.round(ly) };
}

/** stormy sea: layers of big waves with foam; between(k) is called before layer k (to draw a boat in the sea) */
function stormSea(p, horizon, seed, between = () => {}) {
  for (let y = horizon; y < H; y++) {
    const c = grad([[0, [40, 62, 66]], [1, [16, 28, 34]]], (y - horizon) / (H - horizon));
    for (let x = 0; x < W; x++) p.put(x, y, c);
  }
  const layers = 6;
  for (let k = 0; k < layers; k++) {
    between(k);
    const t = k / (layers - 1);
    const base = horizon + 4 + t * t * (H - horizon - 10) + t * 4;
    const A = 1.5 + t * 9;
    const f = 0.11 - t * 0.06;
    const ph = hash(k, 1, seed) * 6.28;
    const water = mixc([46, 72, 74], [20, 40, 46], t);
    const lightW = mixc([84, 116, 112], [62, 100, 98], t);
    for (let x = 0; x < W; x++) {
      const s1 = Math.sin(x * f + ph);
      const s2 = Math.sin(x * f * 2.17 + ph * 1.7);
      const crestY = base - A * (Math.pow(1 - Math.abs(Math.cos((x * f + ph) / 2)), 1.6) * 1.2 + 0.25 * s2 + 0.15 * s1);
      const peak = Math.pow(1 - Math.abs(Math.cos((x * f + ph) / 2)), 3);
      for (let y = Math.floor(crestY); y < H; y++) {
        const d = (y - crestY) / (A * 1.4 + 2);
        let c = mixc(lightW, water, clamp01(d));
        if (hash(x >> 1, y, seed + k) < 0.04 * (1 - clamp01(d))) c = mixc(c, [200, 220, 214], 0.6);
        p.put(x, y, c);
      }
      // foam on the crest, streaks down the face and spray above it
      const foam = peak * (0.6 + t * 0.4);
      for (let j = 0; j < 1 + t * 2; j++) if (hash(x, j, seed + 30 + k) < foam + 0.15) p.put(x, crestY + j, [226, 236, 230], 0.9 - j * 0.2);
      if (peak > 0.5 && hash(x, 7, seed + k) < 0.35) p.put(x, crestY - 1 - Math.floor(hash(x, 8, seed + k) * 3 * (1 + t)), [220, 232, 228], 0.7);
      if (peak > 0.3 && hash(x >> 1, 9, seed + k) < 0.3) {
        const len = Math.floor(A * hash(x, 10, seed + k));
        for (let j = 2; j < len; j++) p.put(x, crestY + j, [190, 210, 206], 0.35);
      }
    }
  }
  between(layers);
}

function rain(p, n, seed, { alpha = 0.3, len = 6, slope = 0.35, maxY = H } = {}) {
  for (let i = 0; i < n; i++) {
    const x = hash(i, 1, seed) * (W + 40) - 20;
    const y = hash(i, 2, seed) * maxY;
    p.line(x, y, x - len * slope, y + len, [190, 205, 215], alpha * (0.5 + hash(i, 3, seed) * 0.5));
  }
}

function gull(p, x, y, c, up) {
  const rows = up ? ['#.....#', '.#...#.', '..#.#..', '...#...'] : ['.......', '##...##', '..#.#..', '...#...'];
  rows.forEach((r, j) => [...r].forEach((ch, i) => ch === '#' && p.put(x + i - 3, y + j - 2, c)));
}

// ---- the pictures --------------------------------------------------------------------------------

const art = {};
const note = (name, values) => (art[name] = values);

function cover() {
  const p = new Pic();
  const hz = 100;
  sky(p, hz, [[0, [6, 10, 28]], [0.55, [18, 28, 64]], [1, [46, 58, 102]]]);
  stars(p, hz - 8, 11, 0.014);
  moon(p, 44, 70, 12, 0.9);
  cloudBank(p, 96, 190, 82, 16, [70, 80, 118], [30, 36, 64], 7, 0.75);
  sea(p, hz, [[0, [36, 48, 86]], [1, [8, 14, 34]]], { crest: [90, 108, 150], trough: [6, 10, 24], refl: { x: 44, w0: 4, w1: 18, color: [214, 218, 200], k: 1 } });
  rock(p, [[132, H], [146, 108], [160, 100], [176, 94], [184, 89], [226, 88], [240, 96], [256, 100], [256, H]], { top: [70, 76, 92], mid: [40, 42, 56], dark: [14, 16, 24], edge: [96, 110, 120], seed: 2 });
  rock(p, [[150, H], [162, 128], [174, 122], [190, 126], [204, 134], [214, H]], { top: [52, 56, 70], mid: [28, 30, 42], dark: [10, 12, 18], seed: 4, depth: 20 });
  house(p, 214, 89, 14, 8, { wall: [104, 104, 116], roof: [70, 40, 44], window: [255, 210, 120] });
  const lamp = lighthouse(p, 200, 90, 64, { lit: true, dim: 0.62, tint: [0.85, 0.9, 1.1] });
  note('COVER', { LAMP_X: lamp.x, LAMP_Y: lamp.y, HORIZON: hz, REFL_X: 44 });
  return p;
}

function page1() {
  // dusk: the sun sets, the keeper walks up to the lighthouse
  const p = new Pic();
  const hz = 96;
  sky(p, hz, [[0, [44, 42, 104]], [0.45, [150, 82, 128]], [0.8, [236, 132, 98]], [1, [255, 186, 112]]]);
  sun(p, 182, 93, 11, [255, 214, 130], [255, 150, 80], 70, 0.55, hz);
  cloud(p, [[150, 44, 40, 4], [190, 40, 34, 3], [120, 48, 26, 3]], [255, 170, 140], [150, 80, 120], 0.9, 3);
  cloud(p, [[210, 62, 36, 3], [240, 58, 26, 3]], [255, 190, 140], [200, 110, 110], 0.85, 4);
  cloud(p, [[60, 30, 30, 3], [90, 26, 20, 2]], [190, 120, 150], [110, 70, 120], 0.7, 5);
  sea(p, hz, [[0, [210, 130, 110]], [0.35, [110, 70, 104]], [1, [34, 30, 66]]], { crest: [255, 196, 140], trough: [40, 28, 60], refl: { x: 182, w0: 6, w1: 26, color: [255, 214, 140], k: 1.2 }, glitter: 0.6 });
  rock(p, [[0, 82], [20, 80], [44, 84], [70, 86], [96, 90], [110, 104], [124, 118], [136, H], [0, H]], { top: [96, 70, 74], mid: [58, 40, 52], dark: [24, 18, 30], edge: [120, 116, 70], seed: 6 });
  // the path up and the keeper on it
  for (let i = 0; i < 18; i++) p.put(84 + i, 89 + Math.round(i * 0.55), [150, 120, 100], 0.6);
  p.rect(92, 86, 2, 4, [40, 30, 44]);
  p.rect(92, 85, 2, 1, [220, 170, 130]);
  house(p, 74, 87, 16, 9, { wall: [170, 140, 140], roof: [110, 52, 56], window: [255, 214, 130] });
  const lamp = lighthouse(p, 40, 81, 66, { lit: false, dim: 0.85, glass: [255, 176, 110], tint: [1.08, 0.86, 0.86] });
  gull(p, 140, 22, [60, 40, 70], true);
  gull(p, 158, 30, [60, 40, 70], false);
  note('PAGE1', { LAMP_X: lamp.x, LAMP_Y: lamp.y, HORIZON: hz, REFL_X: 182 });
  return p;
}

function page2() {
  // night: the lamp is lit
  const p = new Pic();
  const hz = 96;
  sky(p, hz, [[0, [6, 10, 30]], [0.6, [16, 26, 62]], [1, [38, 52, 96]]]);
  stars(p, hz - 6, 21, 0.016);
  moon(p, 208, 28, 9, 0.8);
  cloud(p, [[120, 70, 30, 3], [150, 66, 22, 3]], [64, 74, 112], [30, 36, 66], 0.7, 8);
  sea(p, hz, [[0, [30, 44, 84]], [1, [6, 12, 30]]], { crest: [84, 104, 150], trough: [4, 8, 20], refl: { x: 208, w0: 3, w1: 16, color: [210, 216, 200], k: 0.8 } });
  rock(p, [[0, 82], [20, 80], [44, 84], [70, 86], [96, 90], [110, 104], [124, 118], [136, H], [0, H]], { top: [54, 58, 80], mid: [30, 32, 48], dark: [10, 12, 20], edge: [70, 84, 92], seed: 6 });
  house(p, 74, 87, 16, 9, { wall: [86, 86, 104], roof: [60, 36, 44], window: [255, 214, 130] });
  const lamp = lighthouse(p, 40, 81, 66, { lit: true, dim: 0.6, tint: [0.85, 0.9, 1.1] });
  note('PAGE2', { LAMP_X: lamp.x, LAMP_Y: lamp.y, HORIZON: hz, REFL_X: 208 });
  return p;
}

function page3() {
  // night, looking out to sea: a small boat at the horizon, clouds come up
  const p = new Pic();
  const hz = 92;
  sky(p, hz, [[0, [8, 12, 32]], [0.6, [20, 30, 64]], [1, [44, 56, 94]]]);
  stars(p, hz - 10, 31, 0.014);
  cloudBank(p, -20, 150, 70, 30, [74, 80, 106], [26, 30, 48], 12, 1);
  cloudBank(p, -30, 120, 52, 24, [60, 64, 92], [22, 26, 44], 13, 0.9);
  sea(p, hz, [[0, [34, 46, 80]], [1, [6, 12, 28]]], { crest: [80, 100, 140], trough: [4, 8, 20] });
  const lantern = boat(p, 92, 92, 0.6, -0.02, { dim: 0.45 });
  rock(p, [[170, H], [182, 112], [196, 100], [214, 92], [236, 90], [256, 92], [256, H]], { top: [56, 60, 80], mid: [30, 32, 46], dark: [10, 12, 20], edge: [72, 86, 94], seed: 9 });
  const lamp = lighthouse(p, 226, 92, 84, { lit: true, dim: 0.58, tint: [0.85, 0.9, 1.1] });
  note('PAGE3', { LAMP_X: lamp.x, LAMP_Y: lamp.y, BOAT_X: lantern.x, BOAT_Y: lantern.y, HORIZON: hz });
  return p;
}

function page4() {
  // the storm: high waves, the boat in the middle, the lighthouse far away
  const p = new Pic();
  const hz = 78;
  sky(p, hz, [[0, [16, 20, 26]], [0.6, [34, 44, 50]], [1, [60, 74, 76]]]);
  cloudBank(p, -20, 280, 22, 34, [70, 78, 84], [26, 30, 36], 41, 1);
  cloudBank(p, -40, 280, 46, 26, [58, 66, 72], [22, 26, 32], 42, 0.95);
  rock(p, [[0, 66], [12, 62], [30, 64], [42, 72], [50, 80], [0, 80]], { top: [50, 56, 62], mid: [28, 32, 38], dark: [14, 16, 20], seed: 43, depth: 14 });
  const lamp = lighthouse(p, 18, 63, 34, { lit: true, dim: 0.55, tint: [0.85, 0.95, 1] });
  let lantern = null;
  stormSea(p, hz, 44, (k) => {
    if (k === 4) lantern = boat(p, 136, 100, 1.6, -0.22, { dim: 0.85, cabin: [222, 214, 196] });
  });
  rain(p, 170, 45, { alpha: 0.22, len: 7 });
  note('PAGE4', { LAMP_X: lamp.x, LAMP_Y: lamp.y, BOAT_X: lantern.x, BOAT_Y: lantern.y, HORIZON: hz });
  return p;
}

function page5() {
  // the beam finds the boat and shows it the way past the rocks
  const p = new Pic();
  const hz = 84;
  sky(p, hz, [[0, [14, 18, 28]], [0.6, [30, 40, 52]], [1, [56, 68, 78]]]);
  cloudBank(p, -20, 280, 26, 30, [62, 70, 80], [24, 28, 36], 51, 1);
  rock(p, [[0, 60], [10, 52], [26, 50], [40, 56], [56, 70], [70, 84], [0, 84]], { top: [56, 60, 70], mid: [30, 32, 42], dark: [12, 14, 20], seed: 52, depth: 18 });
  const lamp = lighthouse(p, 24, 52, 44, { lit: true, dim: 0.55, tint: [0.85, 0.95, 1] });
  sea(p, hz, [[0, [40, 58, 66]], [1, [12, 22, 30]]], { crest: [110, 140, 140], trough: [8, 14, 20], seed: 53 });
  const lantern = boat(p, 150, 100, 1.05, -0.1, { dim: 0.8 });
  // the beam on the water around the boat (main.c draws the beam itself)
  p.glow(150, 102, 36, [140, 130, 90], 0.35, { sy: 0.35 });
  rock(p, [[86, H], [96, 120], [104, 112], [112, 116], [120, 130], [126, H]], { top: [70, 74, 84], mid: [36, 38, 48], dark: [12, 14, 20], edge: [150, 170, 170], seed: 54, depth: 20 });
  rock(p, [[190, H], [198, 110], [210, 98], [220, 104], [232, 96], [244, 104], [256, 100], [256, H]], { top: [70, 74, 84], mid: [36, 38, 48], dark: [12, 14, 20], edge: [150, 170, 170], seed: 55, depth: 26 });
  rock(p, [[0, H], [0, 118], [14, 112], [30, 120], [44, 132], [52, H]], { top: [60, 64, 74], mid: [30, 32, 40], dark: [10, 12, 16], seed: 56, depth: 18 });
  // foam where the waves hit the rocks
  for (const [x0, x1, y] of [[94, 124, 122], [196, 250, 106], [4, 48, 122]]) {
    for (let x = x0; x < x1; x++) if (hash(x, y, 57) < 0.5) p.put(x, y + Math.floor(hash(x, 3, 57) * 4), [210, 224, 220], 0.8);
  }
  rain(p, 120, 58, { alpha: 0.18, len: 6 });
  note('PAGE5', { LAMP_X: lamp.x, LAMP_Y: lamp.y, BOAT_X: lantern.x, BOAT_Y: lantern.y, TARGET_X: 150, TARGET_Y: 100, HORIZON: hz });
  return p;
}

function page6() {
  // dawn: the boat is safe in the harbour
  const p = new Pic();
  const hz = 92;
  sky(p, hz, [[0, [96, 130, 196]], [0.5, [196, 176, 196]], [0.85, [255, 200, 160]], [1, [255, 226, 170]]]);
  sun(p, 86, 90, 10, [255, 230, 160], [255, 190, 120], 64, 0.5, hz);
  cloud(p, [[120, 34, 36, 4], [150, 30, 26, 3]], [255, 226, 220], [210, 170, 190], 0.85, 61);
  cloud(p, [[200, 50, 30, 3], [226, 46, 22, 3]], [255, 220, 200], [220, 170, 170], 0.8, 62);
  rock(p, [[0, 84], [14, 80], [30, 82], [44, 90], [52, 96], [0, 96]], { top: [150, 120, 130], mid: [110, 90, 110], dark: [80, 70, 96], seed: 63, depth: 10 });
  const lamp = lighthouse(p, 20, 82, 34, { lit: false, dim: 0.95, glass: [255, 220, 170], tint: [1.05, 0.95, 0.95] });
  sea(p, hz, [[0, [240, 200, 170]], [0.4, [150, 150, 180]], [1, [70, 90, 130]]], { crest: [255, 236, 200], trough: [70, 80, 120], refl: { x: 86, w0: 5, w1: 22, color: [255, 234, 180], k: 1.1 }, seed: 64, glitter: 0.6 });
  // harbour: pier with posts and a hut
  const wood = [110, 76, 60];
  for (let x = 150; x < W; x += 13) {
    p.rect(x, 104, 2, 22, mul(wood, 0.7));
    for (let j = 0; j < 8; j++) p.put(x + (j % 2), 126 + j, mul(wood, 0.5), 0.5 - j * 0.05);
  }
  p.rect(146, 101, 110, 3, wood);
  p.rect(146, 101, 110, 1, [170, 130, 100]);
  house(p, 214, 101, 22, 12, { wall: [210, 190, 170], roof: [150, 70, 60], window: [90, 90, 110] });
  const lantern = boat(p, 178, 116, 1.15, 0.02, { dim: 1, lantern: false });
  for (let x = 166; x < 192; x++) if (hash(x, 1, 65) < 0.5) p.put(x, 121, [255, 236, 210], 0.5);
  gull(p, 120, 40, [80, 70, 90], true);
  gull(p, 136, 50, [80, 70, 90], false);
  gull(p, 100, 58, [90, 80, 100], false);
  note('PAGE6', { LAMP_X: lamp.x, LAMP_Y: lamp.y, BOAT_X: lantern.x, BOAT_Y: lantern.y, HORIZON: hz, REFL_X: 86 });
  return p;
}

// ---- title lettering and the CD ------------------------------------------------------------------

const FONT = {
  C: ['.####', '#....', '#....', '#....', '#....', '#....', '.####'],
  E: ['#####', '#....', '#....', '####.', '#....', '#....', '#####'],
  F: ['#####', '#....', '#....', '####.', '#....', '#....', '#....'],
  H: ['#...#', '#...#', '#...#', '#####', '#...#', '#...#', '#...#'],
  L: ['#....', '#....', '#....', '#....', '#....', '#....', '#####'],
  R: ['####.', '#...#', '#...#', '####.', '#.#..', '#..#.', '#...#'],
  T: ['#####', '..#..', '..#..', '..#..', '..#..', '..#..', '..#..'],
  U: ['#...#', '#...#', '#...#', '#...#', '#...#', '#...#', '.###.'],
};

function logo(text) {
  const S = 2;
  const adv = 6 * S;
  const w = text.length * adv + 4;
  const h = 7 * S + 5;
  const p = new Pic(w, h);
  const ink = new Pic(w, h);
  [...text].forEach((ch, i) => {
    FONT[ch].forEach((row, y) => [...row].forEach((c, x) => c === '#' && ink.rect(2 + i * adv + x * S, 1 + y * S, S, S, [1, 1, 1])));
  });
  const on = (x, y) => x >= 0 && y >= 0 && x < w && y < h && ink.al[y * w + x];
  // shadow, outline, then the letters with a warm gradient
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) if (on(x - 2, y - 2)) p.put(x, y, [10, 10, 24]);
  for (let y = 0; y < h; y++) {
    for (let x = 0; x < w; x++) {
      if (on(x, y)) continue;
      if (on(x - 1, y) || on(x + 1, y) || on(x, y - 1) || on(x, y + 1)) p.put(x, y, [40, 24, 30]);
    }
  }
  for (let y = 0; y < h; y++) {
    for (let x = 0; x < w; x++) {
      if (!on(x, y)) continue;
      const t = (y - 1) / (7 * S);
      p.put(x, y, grad([[0, [255, 244, 190]], [0.5, [255, 200, 90]], [1, [232, 110, 50]]], t));
    }
  }
  return p;
}

function disc() {
  const p = new Pic(48, 48);
  const cx = 24;
  const cy = 24;
  for (let y = 0; y < 48; y++) {
    for (let x = 0; x < 48; x++) {
      const dx = x + 0.5 - cx;
      const dy = y + 0.5 - cy;
      const r = Math.hypot(dx, dy);
      if (r > 23 || r < 3.2) continue;
      const a = Math.atan2(dy, dx);
      let c;
      if (r < 7.5) c = r < 5 ? [150, 156, 170] : [210, 214, 224];
      else {
        // silver with a rainbow sheen along two diagonals
        const sheen = Math.pow(Math.abs(Math.cos(a - 0.8)), 6);
        const hue = (r / 23) * 2 + a;
        const rainbow = [128 + 127 * Math.sin(hue), 128 + 127 * Math.sin(hue + 2.1), 128 + 127 * Math.sin(hue + 4.2)];
        c = mixc(mixc([168, 176, 194], [228, 232, 240], clamp01(0.5 - dy / 46)), rainbow, sheen * 0.32);
      }
      if (r > 22) c = [96, 100, 116];
      p.put(x, y, c);
    }
  }
  return p;
}

// ---- write everything ----------------------------------------------------------------------------

const dir = process.argv[2];
if (!dir) {
  console.error('Aufruf: node tools/gen-assets/story-art.js <Vorlagen-Ordner>');
  process.exit(1);
}
const assetsDir = path.join(dir, 'assets');
fs.mkdirSync(assetsDir, { recursive: true });
const pictures = { cover: cover(), page1: page1(), page2: page2(), page3: page3(), page4: page4(), page5: page5(), page6: page6() };
for (const [name, p] of Object.entries(pictures)) {
  fs.writeFileSync(path.join(assetsDir, name + '.png'), p.canvas().png());
}
const lg = logo('LEUCHTFEUER');
fs.writeFileSync(path.join(assetsDir, 'logo.png'), lg.canvas().png());
fs.writeFileSync(path.join(assetsDir, 'cd.png'), disc().canvas().png());

const lines = [
  '/* scenes.h - generated by tools/gen-assets/story-art.js: where things are in the pictures',
  ' * (pixels from the top left of the 256x144 picture). main.c draws its effects there. */',
  '#ifndef SCENES_H',
  '#define SCENES_H',
  '',
  `#define ART_W ${W}`,
  `#define ART_H ${H}`,
  `#define LOGO_W ${lg.w}`,
  `#define LOGO_H ${lg.h}`,
];
for (const [name, values] of Object.entries(art)) {
  lines.push('');
  for (const [k, v] of Object.entries(values)) lines.push(`#define ${(name + '_' + k).padEnd(16)} ${v}`);
}
lines.push('', '#endif', '');
fs.mkdirSync(path.join(dir, 'src'), { recursive: true });
fs.writeFileSync(path.join(dir, 'src', 'scenes.h'), lines.join('\n'));
console.log(`${Object.keys(pictures).length} Bilder, logo.png (${lg.w}x${lg.h}), cd.png, src/scenes.h`);
