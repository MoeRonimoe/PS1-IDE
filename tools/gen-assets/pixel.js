// Shared pixel-art helpers for the asset generators: an RGBA canvas that writes PNG, a
// deterministic per-pixel hash, drawing regions (rect, ellipse, line, polygon, outline ...) and colours.
'use strict';
const { encodePng } = require('../../src/main/convert/png');

const hex = (s) => [parseInt(s.slice(1, 3), 16), parseInt(s.slice(3, 5), 16), parseInt(s.slice(5, 7), 16), 255];
const mix = (a, b, t) => [0, 1, 2].map((i) => Math.round(a[i] + (b[i] - a[i]) * t)).concat(255);

class Canvas {
  constructor(w, h) {
    this.w = w;
    this.h = h;
    this.px = Buffer.alloc(w * h * 4);
  }
  set(x, y, c) {
    if (!c || x < 0 || y < 0 || x >= this.w || y >= this.h) return;
    const o = (y * this.w + x) * 4;
    this.px[o] = c[0];
    this.px[o + 1] = c[1];
    this.px[o + 2] = c[2];
    this.px[o + 3] = c[3] === undefined ? 255 : c[3];
  }
  get(x, y) {
    if (x < 0 || y < 0 || x >= this.w || y >= this.h) return null;
    const o = (y * this.w + x) * 4;
    return this.px[o + 3] ? [this.px[o], this.px[o + 1], this.px[o + 2], 255] : null;
  }
  png() {
    return encodePng({ width: this.w, height: this.h, rgba: this.px });
  }
  colours() {
    const s = new Set();
    for (let i = 0; i < this.px.length; i += 4) if (this.px[i + 3]) s.add(this.px.readUInt32BE(i));
    return s.size;
  }
}

// deterministic "random" per pixel, so the files are reproducible
function hash(x, y, seed) {
  let h = (x * 374761393 + y * 668265263 + seed * 2147483647) | 0;
  h = Math.imul(h ^ (h >>> 13), 1274126177);
  return ((h ^ (h >>> 16)) >>> 0) / 4294967296;
}

const CLEAR = [0, 0, 0, 0];

/** A w x h area of a canvas with local coordinates and a few drawing helpers. */
function region(cv, ox, oy, w, h) {
  const r = {
    w,
    h,
    set(x, y, c) {
      x = Math.floor(x);
      y = Math.floor(y);
      if (c && x >= 0 && y >= 0 && x < w && y < h) cv.set(ox + x, oy + y, c);
    },
    get(x, y) {
      return x < 0 || y < 0 || x >= w || y >= h ? null : cv.get(ox + x, oy + y);
    },
    fill(f) {
      for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) r.set(x, y, f(x, y));
    },
    rect(x, y, rw, rh, c) {
      for (let j = 0; j < rh; j++) for (let i = 0; i < rw; i++) r.set(x + i, y + j, c);
    },
    /** filled ellipse; c may be a function (x, y, dx, dy) => colour, dx/dy normalised -1..1 */
    ell(cx, cy, rx, ry, c) {
      for (let y = Math.floor(cy - ry - 1); y <= cy + ry + 1; y++) for (let x = Math.floor(cx - rx - 1); x <= cx + rx + 1; x++) {
        const dx = (x + 0.5 - cx) / rx;
        const dy = (y + 0.5 - cy) / ry;
        if (dx * dx + dy * dy <= 1) r.set(x, y, typeof c === 'function' ? c(x, y, dx, dy) : c);
      }
    },
    disc(cx, cy, rad, c) {
      r.ell(cx, cy, rad, rad, c);
    },
    /** thick line from (x0,y0) to (x1,y1) */
    line(x0, y0, x1, y1, c, th = 1) {
      const n = Math.max(1, Math.ceil(Math.hypot(x1 - x0, y1 - y0) * 2));
      for (let i = 0; i <= n; i++) {
        const x = x0 + ((x1 - x0) * i) / n;
        const y = y0 + ((y1 - y0) * i) / n;
        if (th <= 1) r.set(x, y, c);
        else r.disc(x, y, th / 2, c);
      }
    },
    /** filled polygon, points [[x, y], ...] (pixel centres inside are filled) */
    poly(pts, c) {
      const ys = pts.map((p) => p[1]);
      for (let y = Math.floor(Math.min(...ys)); y <= Math.ceil(Math.max(...ys)); y++) {
        for (let x = 0; x < w; x++) {
          const px = x + 0.5;
          const py = y + 0.5;
          let inside = false;
          for (let i = 0, j = pts.length - 1; i < pts.length; j = i++) {
            const [xi, yi] = pts[i];
            const [xj, yj] = pts[j];
            if (yi > py !== yj > py && px < ((xj - xi) * (py - yi)) / (yj - yi) + xi) inside = !inside;
          }
          if (inside) r.set(x, y, typeof c === 'function' ? c(x, y) : c);
        }
      }
    },
    /** rows of characters; key maps a character to a colour ('.' = leave as is) */
    art(rows, key, dx = 0, dy = 0) {
      rows.forEach((line, y) => {
        for (let x = 0; x < line.length; x++) if (key[line[x]]) r.set(x + dx, y + dy, key[line[x]]);
      });
    },
    /** 1-pixel outline around everything drawn so far */
    outline(c) {
      const add = [];
      for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
        if (r.get(x, y)) continue;
        if (r.get(x - 1, y) || r.get(x + 1, y) || r.get(x, y - 1) || r.get(x, y + 1)) add.push([x, y]);
      }
      add.forEach(([x, y]) => r.set(x, y, c));
    },
    clear() {
      for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) cv.set(ox + x, oy + y, CLEAR);
    },
  };
  return r;
}

/** copy a w x h block mirrored left/right */
function mirror(cv, sx, sy, dx, dy, w, h) {
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
    const o = ((sy + y) * cv.w + sx + w - 1 - x) * 4;
    cv.set(dx + x, dy + y, [cv.px[o], cv.px[o + 1], cv.px[o + 2], cv.px[o + 3]]);
  }
}

module.exports = { hex, mix, Canvas, hash, CLEAR, region, mirror };
