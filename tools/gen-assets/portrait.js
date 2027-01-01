// Renders an OBJ model (as written by models.js) small and flat shaded into a Canvas, with a dark
// outline: portraits for dialogues and turn orders. Used by quest-art.js.
//   portrait(file, { yaw, pitch, keep, zoom, light }, size)
//     yaw 180 = from the front, pitch in degrees (positive = from above), keep(p) picks the part of
//     the model (p in OBJ units, y up) that is framed, zoom > 1 comes closer.
'use strict';
const fs = require('fs');
const path = require('path');
const { Canvas } = require('./pixel');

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

function portrait(file, { yaw = 200, pitch = 8, keep = () => true, zoom = 1, light = [-0.4, 0.8, -0.6], outline = [16, 14, 24, 255] } = {}, size = 20) {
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
  const ext = ((Math.max(max[0] - min[0], max[1] - min[1]) / 2) * 1.08) / zoom;
  const col = new Float32Array(N * N * 3);
  const zb = new Float32Array(N * N).fill(-1e9);
  const ln = Math.hypot(...light);
  const L = light.map((x) => x / ln);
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
    const lit = 0.5 + 0.6 * Math.max(0, n[0] * L[0] + n[1] * L[1] + n[2] * L[2]);
    const kd = mtl[f.mat] || [1, 0, 1];
    for (let t = 1; t + 1 < S.length; t++) tri(S[0], S[t], S[t + 1], kd.map((x) => Math.min(1, x * lit)), col, zb, N);
  }
  // box filter down to size x size; a pixel is solid when most of its samples are covered
  const cv = new Canvas(size, size);
  const has = new Set();
  for (let y = 0; y < size; y++) for (let x = 0; x < size; x++) {
    let n = 0;
    const s = [0, 0, 0];
    for (let j = 0; j < ss; j++) for (let i = 0; i < ss; i++) {
      const k = (y * ss + j) * N + x * ss + i;
      if (zb[k] > -1e9) { n++; s[0] += col[k * 3]; s[1] += col[k * 3 + 1]; s[2] += col[k * 3 + 2]; }
    }
    if (n * 2 >= ss * ss) {
      cv.set(x, y, s.map((q) => Math.round((q / n) * 255)).concat(255));
      has.add(`${x},${y}`);
    }
  }
  if (outline) {
    for (let y = 0; y < size; y++) for (let x = 0; x < size; x++) {
      if (has.has(`${x},${y}`)) continue;
      if ([[1, 0], [-1, 0], [0, 1], [0, -1]].some(([dx, dy]) => has.has(`${x + dx},${y + dy}`))) cv.set(x, y, outline);
    }
  }
  return cv;
}

module.exports = { loadObj, portrait };
