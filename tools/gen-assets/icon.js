// Generates the application icon: the four PlayStation face buttons (as in the title bar) on a
// dark rounded square. Writes resources/icon.ico (16-256 px, PNG-compressed) and resources/icon.png.
//   node tools/gen-assets/icon.js [outdir]
'use strict';
const fs = require('fs');
const path = require('path');
const { encodePng } = require('../../src/main/convert/png');

const BG = [0x1d, 0x1a, 0x29];
const CELL = [0x2c, 0x28, 0x3c];
const COLORS = { tri: [0x3e, 0xcf, 0x8e], cir: [0xff, 0x5a, 0x6e], cro: [0x6f, 0x8c, 0xff], squ: [0xe3, 0x7b, 0xd9] };
const SIZES = [16, 20, 24, 32, 40, 48, 64, 128, 256];
const SS = 5; // supersampling per axis

// --- distance helpers (coordinates in a 24x24 symbol box, as the SVG in dom.js) -------------
function segDist(px, py, ax, ay, bx, by) {
  const dx = bx - ax;
  const dy = by - ay;
  const t = Math.max(0, Math.min(1, ((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy)));
  return Math.hypot(px - ax - t * dx, py - ay - t * dy);
}
const polyDist = (px, py, pts) => {
  let d = Infinity;
  for (let i = 0; i < pts.length; i++) {
    const [a, b] = [pts[i], pts[(i + 1) % pts.length]];
    d = Math.min(d, segDist(px, py, a[0], a[1], b[0], b[1]));
  }
  return d;
};
const SHAPES = {
  tri: (x, y) => polyDist(x, y, [[12, 4.5], [20, 18], [4, 18]]),
  cir: (x, y) => Math.abs(Math.hypot(x - 12, y - 12) - 7.5),
  cro: (x, y) => Math.min(segDist(x, y, 6, 6, 18, 18), segDist(x, y, 18, 6, 6, 18)),
  squ: (x, y) => polyDist(x, y, [[5.5, 5.5], [18.5, 5.5], [18.5, 18.5], [5.5, 18.5]]),
};

function roundRectInside(x, y, size, r) {
  const cx = Math.min(Math.max(x, r), size - r);
  const cy = Math.min(Math.max(y, r), size - r);
  return Math.hypot(x - cx, y - cy) <= r;
}

/** One icon size as RGBA. Small sizes drop the cell discs and use bolder strokes. */
function render(size) {
  const small = size <= 48;
  const pad = size * (small ? 0.02 : 0.06);
  const inner = size - 2 * pad;
  const gap = inner * (small ? 0.02 : 0.05);
  const cell = (inner - gap) / 2;
  const symbol = cell * (small ? 1.2 : 0.62); // size of the 24-unit symbol box
  const stroke = small ? 3.6 : 2.6; // in symbol units
  const cells = [['tri', 0, 0], ['cir', 1, 0], ['cro', 0, 1], ['squ', 1, 1]].map(([k, cx, cy]) => ({
    k,
    x: pad + cx * (cell + gap),
    y: pad + cy * (cell + gap),
  }));
  const rgba = Buffer.alloc(size * size * 4);
  for (let py = 0; py < size; py++) {
    for (let px = 0; px < size; px++) {
      let r = 0;
      let g = 0;
      let b = 0;
      let a = 0;
      for (let sy = 0; sy < SS; sy++) {
        for (let sx = 0; sx < SS; sx++) {
          const x = px + (sx + 0.5) / SS;
          const y = py + (sy + 0.5) / SS;
          if (!roundRectInside(x, y, size, size * 0.22)) continue;
          let col = BG;
          for (const c of cells) {
            const lx = x - c.x;
            const ly = y - c.y;
            if (lx < 0 || ly < 0 || lx > cell || ly > cell) continue;
            if (!small && Math.hypot(lx - cell / 2, ly - cell / 2) <= cell / 2) col = CELL;
            const u = ((lx - (cell - symbol) / 2) / symbol) * 24;
            const v = ((ly - (cell - symbol) / 2) / symbol) * 24;
            if (SHAPES[c.k](u, v) <= stroke / 2) col = COLORS[c.k];
          }
          r += col[0];
          g += col[1];
          b += col[2];
          a += 1;
        }
      }
      const o = (py * size + px) * 4;
      if (a) {
        rgba[o] = Math.round(r / a);
        rgba[o + 1] = Math.round(g / a);
        rgba[o + 2] = Math.round(b / a);
      }
      rgba[o + 3] = Math.round((a / (SS * SS)) * 255);
    }
  }
  return encodePng({ width: size, height: size, rgba });
}

/** ICO container with PNG images (Windows Vista and newer read those directly). */
function ico(images) {
  const head = Buffer.alloc(6 + 16 * images.length);
  head.writeUInt16LE(0, 0);
  head.writeUInt16LE(1, 2);
  head.writeUInt16LE(images.length, 4);
  let offset = head.length;
  images.forEach(({ size, png }, i) => {
    const e = 6 + 16 * i;
    head[e] = size >= 256 ? 0 : size;
    head[e + 1] = size >= 256 ? 0 : size;
    head.writeUInt16LE(1, e + 4); // planes
    head.writeUInt16LE(32, e + 6); // bits per pixel
    head.writeUInt32LE(png.length, e + 8);
    head.writeUInt32LE(offset, e + 12);
    offset += png.length;
  });
  return Buffer.concat([head, ...images.map((x) => x.png)]);
}

const out = path.resolve(process.argv[2] || path.join(__dirname, '..', '..', 'resources'));
const images = SIZES.map((size) => ({ size, png: render(size) }));
fs.writeFileSync(path.join(out, 'icon.ico'), ico(images));
fs.writeFileSync(path.join(out, 'icon.png'), images.find((x) => x.size === 256).png);
console.log(`icon.ico (${SIZES.join(', ')} px) und icon.png → ${out}`);
