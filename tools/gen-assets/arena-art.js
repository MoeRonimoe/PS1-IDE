// Generates the memory card icon of the "Arena-Shooter" template (everything else in that game
// is drawn with lines at runtime):
//   icon.png 16x16, at most 16 colours: a neon prism on a dark background
//   node tools/gen-assets/arena-art.js <assets-dir>
'use strict';
const fs = require('fs');
const path = require('path');
const { encodePng } = require('../../src/main/convert/png');

const W = 16;
const H = 16;
const rgba = Buffer.alloc(W * H * 4);
const set = (x, y, [r, g, b]) => {
  if (x < 0 || y < 0 || x >= W || y >= H) return;
  const o = (y * W + x) * 4;
  rgba[o] = r;
  rgba[o + 1] = g;
  rgba[o + 2] = b;
  rgba[o + 3] = 255;
};
// Bresenham line
const line = (x0, y0, x1, y1, c) => {
  const dx = Math.abs(x1 - x0);
  const dy = -Math.abs(y1 - y0);
  const sx = x0 < x1 ? 1 : -1;
  const sy = y0 < y1 ? 1 : -1;
  let err = dx + dy;
  for (;;) {
    set(x0, y0, c);
    if (x0 === x1 && y0 === y1) break;
    const e2 = 2 * err;
    if (e2 >= dy) { err += dy; x0 += sx; }
    if (e2 <= dx) { err += dx; y0 += sy; }
  }
};

const BG = [12, 10, 34];
const GRID = [28, 30, 80];
const CYAN = [70, 220, 255];
const WHITE = [240, 250, 255];
const MAGENTA = [255, 60, 200];
const YELLOW = [255, 230, 90];

for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) set(x, y, x % 5 === 2 || y % 5 === 2 ? GRID : BG);
// outer prism
line(7, 1, 1, 13, CYAN);
line(8, 1, 14, 13, CYAN);
line(1, 14, 14, 14, CYAN);
line(1, 13, 1, 14, CYAN);
line(14, 13, 14, 14, CYAN);
set(7, 1, WHITE);
set(8, 1, WHITE);
set(7, 2, WHITE);
set(8, 2, WHITE);
// inner triangle
line(7, 7, 4, 12, MAGENTA);
line(8, 7, 11, 12, MAGENTA);
line(4, 12, 11, 12, MAGENTA);
// sparks
set(12, 4, YELLOW);
set(3, 4, YELLOW);
set(13, 5, MAGENTA);

const outDir = process.argv[2];
if (!outDir) {
  console.log('Usage: node tools/gen-assets/arena-art.js <assets-dir>');
  process.exit(1);
}
fs.mkdirSync(outDir, { recursive: true });
fs.writeFileSync(path.join(outDir, 'icon.png'), encodePng({ width: W, height: H, rgba }));
console.log(path.join(outDir, 'icon.png'));
