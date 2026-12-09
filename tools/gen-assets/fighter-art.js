// Turns the Blender renders of tools/gen-assets/fighter-scene.py into the images of the
// "Prügelspiel" template:
//   pano.png   768x256: the 1536x128 360° panorama, rolled so that column 0 looks along game +z
//              (yaw 0), then cut into two 768-pixel bands stacked on top of each other
//              (a TIM may be at most 1024 halfwords wide; ps1lib/pano.c draws the bands)
//   floor.png  256x256: the stone circle seen from above, 10 x 10 m
//   node tools/gen-assets/fighter-art.js <render-dir> <assets-dir>
// It also prints the colours the game needs for its fog and the grass ring, so that the 3D
// ground blends into the panorama.
'use strict';
const fs = require('fs');
const path = require('path');
const { decodePng, encodePng } = require('../../src/main/convert/png');

const [renderDir, assetsDir] = process.argv.slice(2);
if (!renderDir || !assetsDir) {
  console.error('Aufruf: node tools/gen-assets/fighter-art.js <render-ordner> <assets-ordner>');
  process.exit(1);
}

const read = (name) => decodePng(fs.readFileSync(path.join(renderDir, name)));
const hex = (c) => '#' + c.map((v) => v.toString(16).padStart(2, '0')).join('');

// ---- panorama -----------------------------------------------------------------------------
const raw = read('pano_raw.png');
const W = raw.width;
const H = raw.height;
if (W !== 1536 || H !== 128) throw new Error(`pano_raw.png ist ${W}x${H}, erwartet 1536x128`);
const BANDS = 2;
const BW = W / BANDS;
const out = Buffer.alloc(BW * H * BANDS * 4);
for (let c = 0; c < W; c++) {
  // Blender's equirect image has +Y (game +z) in its centre: roll by half the width
  const src = (c + W / 2) % W;
  const band = Math.floor(c / BW);
  const ox = c % BW;
  for (let y = 0; y < H; y++) {
    const s = (y * W + src) * 4;
    const d = ((band * H + y) * BW + ox) * 4;
    for (let k = 0; k < 4; k++) out[d + k] = raw.rgba[s + k];
    out[d + 3] = 255;
  }
}
fs.writeFileSync(path.join(assetsDir, 'pano.png'), encodePng({ width: BW, height: H * BANDS, rgba: out }));

function rowAverage(img, y0, y1) {
  const sum = [0, 0, 0];
  let n = 0;
  for (let y = y0; y <= y1; y++) for (let x = 0; x < img.width; x++) {
    const o = (y * img.width + x) * 4;
    for (let k = 0; k < 3; k++) sum[k] += img.rgba[o + k];
    n++;
  }
  return sum.map((v) => Math.round(v / n));
}
console.log(`pano.png ${BW}x${H * BANDS}`);
console.log('Dunst am Horizont (Zeilen 104-106):', hex(rowAverage(raw, 104, 106)), rowAverage(raw, 104, 106).join(','));
console.log('Boden in der Ferne (Zeilen 110-115):', hex(rowAverage(raw, 110, 115)), rowAverage(raw, 110, 115).join(','));
console.log('Himmel oben (Zeile 0):', hex(rowAverage(raw, 0, 0)), 'unten (Zeile 127):', hex(rowAverage(raw, 127, 127)));

// ---- floor --------------------------------------------------------------------------------
const floor = read('floor_raw.png');
if (floor.width !== 256 || floor.height !== 256) throw new Error(`floor_raw.png ist ${floor.width}x${floor.height}`);
for (let i = 0; i < floor.width * floor.height; i++) floor.rgba[i * 4 + 3] = 255;
fs.writeFileSync(path.join(assetsDir, 'floor.png'), encodePng(floor));
// the outer edge of the floor texture: the grass ring of the game starts with this colour
const edge = [0, 0, 0];
let n = 0;
for (let i = 0; i < 256; i++) for (const [x, y] of [[i, 2], [i, 253], [2, i], [253, i]]) {
  const o = (y * 256 + x) * 4;
  for (let k = 0; k < 3; k++) edge[k] += floor.rgba[o + k];
  n++;
}
const e = edge.map((v) => Math.round(v / n));
console.log('floor.png 256x256, Grasrand:', hex(e), e.join(','));
