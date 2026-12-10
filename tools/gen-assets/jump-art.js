// Generates the pixel art of the "Jump'n'Run (2D)" template NACHTLICHT (all original, drawn in code):
//   tiles.png    128x128  8 bpp, 16x16 tiles (street, bricks, roofs, water, house fronts, clock tower ...)
//   mira.png     128x256  8 bpp, 32x32 frames of Mira the lamplighter, rows 0-3 facing right, 4-7 left
//   enemies.png  128x160  8 bpp, 32x32 frames (soot beetle, spiky beetle, bat, ghost, poof)
//   items.png    128x128  8 bpp, sparks, stars, hearts, spring, crumble block, platform, lamp posts,
//                         goal lantern, moon, light glow, HUD digits
//   far.png      256x96   4 bpp, distant roofs and towers (parallax)
//   near.png     256x96   4 bpp, nearer houses (parallax)
//   logo.png     256x48   4 bpp, title lettering
//   node tools/gen-assets/jump-art.js <assets-dir>
// The layout must match the TILE_*, MIRA_*, EN_* and IT_* numbers in the template's main.c.
'use strict';
const fs = require('fs');
const path = require('path');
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

// ---- palette ------------------------------------------------------------------------------
const C = {
  outline: hex('#18142a'),
  cob: hex('#64687e'), cobL: hex('#80849c'), cobH: hex('#a4a8c0'), cobD: hex('#4a4c62'), mortar: hex('#2a2a3c'),
  earth: hex('#3a2c32'), earthL: hex('#4a3a3e'), earthD: hex('#2a2026'), pebble: hex('#585266'),
  brick: hex('#843c3a'), brickL: hex('#a0504a'), brickD: hex('#682e30'), bmortar: hex('#382432'),
  cap: hex('#868aa0'), capL: hex('#aeb2c6'), capD: hex('#585a70'),
  stone: hex('#5a5e76'), stoneL: hex('#747892'), stoneD: hex('#404258'), crack: hex('#2c2c40'),
  moss: hex('#3a7448'), mossL: hex('#56985e'), mossD: hex('#285436'),
  wood: hex('#8a5a36'), woodL: hex('#a87446'), woodD: hex('#5e3c24'), woodDD: hex('#3e2618'),
  iron: hex('#4a4a5e'), ironL: hex('#7c7c94'), ironD: hex('#2a2a38'),
  roof: hex('#6a2a36'), roofL: hex('#883a44'), roofD: hex('#481a26'), roofH: hex('#a8505a'),
  water: hex('#1e3a6c'), waterL: hex('#2e5a98'), waterH: hex('#80b4ea'), waterD: hex('#142a50'),
  plaster: hex('#4e4a60'), plasterL: hex('#5c586e'), plasterD: hex('#403c52'),
  beam: hex('#30242a'), beamL: hex('#443430'),
  glass: hex('#ffd25a'), glassL: hex('#fff0b0'), glassD: hex('#e09a30'),
  dglass: hex('#1c2646'), dglassL: hex('#36466a'),
  dbrick: hex('#3e2a38'), dbrickL: hex('#4c3642'), dbrickD: hex('#30202c'),
  tower: hex('#363a52'), towerL: hex('#444862'), towerD: hex('#282a3e'),
  brass: hex('#c08c38'), brassL: hex('#e8c060'), brassD: hex('#7a5624'),
  face: hex('#e8e0c4'), faceD: hex('#b4ac94'),
  leaf: hex('#2c663a'), leafL: hex('#44884c'), flowerR: hex('#e0485a'), flowerY: hex('#f0d040'),
  white: hex('#f4f4f0'),
};

// ---- tiles ----------------------------------------------------------------------------------
const TILES = [];
const tile = (index, draw) => TILES.push([index, draw]);

/** cobblestones: rounded 6x4 stones, every other row shifted */
function cobbles(t, y0, dark) {
  const k = dark ? 0.35 : 0;
  const col = (c) => mix(c, C.mortar, k);
  t.fill((x, y) => {
    if (y < y0) return null;
    const row = Math.floor((y - y0) / 4);
    const sx = (x + (row & 1) * 3 + 12) % 6;
    const sy = (y - y0) % 4;
    if (sx === 5 || sy === 3) return col(C.mortar);
    if ((sx === 0 && sy === 0) || (sx === 4 && sy === 2)) return col(C.mortar); // rounded corners
    if (sy === 0 || sx === 0) return col(C.cobL);
    if (sy === 2 || sx === 4) return col(C.cobD);
    return hash(x, y, row) < 0.15 ? col(C.cobD) : col(C.cob);
  });
}

function bricks(t, y0, pal, seed) {
  t.fill((x, y) => {
    if (y < y0) return null;
    const row = Math.floor((y - y0) / 4);
    const sx = (x + (row & 1) * 4) % 8;
    const sy = (y - y0) % 4;
    if (sy === 3 || sx === 7) return pal.m;
    if (sy === 0) return pal.l;
    return hash(x, y, seed) < 0.18 ? pal.d : pal.c;
  });
}
const BRICK = { c: C.brick, l: C.brickL, d: C.brickD, m: C.bmortar };
const DBRICK = { c: C.dbrick, l: C.dbrickL, d: C.dbrickD, m: hex('#241820') };
const CHIMNEY = { c: mix(C.brick, C.bmortar, 0.3), l: C.brick, d: C.brickD, m: C.bmortar };

/** big stone blocks 16x8 (offset 8 every row) */
function blocks(t, y0, pal, seed, bw = 16, bh = 8) {
  t.fill((x, y) => {
    if (y < y0) return null;
    const row = Math.floor((y - y0) / bh);
    const sx = (x + (row & 1) * (bw >> 1)) % bw;
    const sy = (y - y0) % bh;
    if (sy === bh - 1 || sx === bw - 1) return pal.m;
    if (sy === 0 || sx === 0) return pal.l;
    if (sy === bh - 2 || sx === bw - 2) return pal.d;
    const r = hash(x, y, seed);
    return r < 0.06 ? pal.m : r < 0.2 ? pal.d : pal.c;
  });
}
const STONE = { c: C.stone, l: C.stoneL, d: C.stoneD, m: C.crack };
const TOWER = { c: C.tower, l: C.towerL, d: C.towerD, m: hex('#1e2030') };
const DSTONE = { c: hex('#2e3044'), l: hex('#383a50'), d: hex('#262838'), m: hex('#1a1a28') };

function plaster(t, seed) {
  t.fill((x, y) => {
    const r = hash(x, y, seed);
    return r < 0.07 ? C.plasterD : r < 0.12 ? C.plasterL : C.plaster;
  });
}

function water(t, phase, top) {
  t.fill((x, y) => {
    if (top) {
      const surf = 3 + Math.round(Math.sin((x + phase * 4) * 0.785) * 1.2);
      if (y < surf) return null;
      if (y === surf) return C.waterH;
      if (y === surf + 1) return C.waterL;
    }
    const r = hash(x + phase * 5, y, 9);
    if (r < 0.05) return C.waterL;
    return y > 10 ? C.waterD : C.water;
  });
}

/** window frame with glass; lit = warm light */
function windowTile(t, lit) {
  plaster(t, 21);
  t.rect(2, 1, 12, 14, C.beam);
  t.fill((x, y) => {
    if (x < 3 || x > 12 || y < 2 || y > 12) return null;
    if (x === 7 || x === 8 || y === 7) return C.beamL;
    if (lit) return x + y < 10 ? C.glassL : x + y > 19 ? C.glassD : C.glass;
    return x - y === 1 || x - y === 2 ? C.dglassL : C.dglass;
  });
  t.rect(1, 13, 14, 2, C.woodD); // sill
  t.rect(1, 13, 14, 1, C.woodL);
}

tile(1, (t) => cobbles(t, 1, false) || t.rect(0, 0, 16, 1, C.cobH));
tile(2, (t) => cobbles(t, 0, true));
tile(3, (t) => t.fill((x, y) => {
  const r = hash(x, y, 3);
  if (r < 0.04) return C.pebble;
  return r < 0.14 ? C.earthD : r < 0.22 ? C.earthL : C.earth;
}));
tile(4, (t) => {
  bricks(t, 4, BRICK, 4);
  t.rect(0, 0, 16, 4, C.cap);
  t.rect(0, 0, 16, 1, C.capL);
  t.rect(0, 3, 16, 1, C.capD);
  t.set(5, 1, C.capL);
  t.set(12, 2, C.capD);
});
tile(5, (t) => bricks(t, 0, BRICK, 5));
tile(6, (t) => {
  blocks(t, 0, STONE, 6);
  // moss on top with drips
  t.fill((x, y) => {
    const d = 2 + Math.floor(hash(x, 0, 66) * 3);
    if (y > d) return null;
    return y === 0 ? C.mossL : y === d ? C.mossD : C.moss;
  });
});
tile(7, (t) => blocks(t, 0, STONE, 7));
tile(8, (t) => {
  // plank (one-way): board at the top, brackets below
  t.fill((x, y) => {
    if (y > 4) return null;
    if (y === 0) return C.woodL;
    if (y === 4) return C.woodDD;
    return hash(x, y, 8) < 0.2 || (x === 7 && y === 2) ? C.woodD : C.wood;
  });
  t.set(2, 2, C.ironL);
  t.set(13, 2, C.ironL);
  t.line(2, 5, 5, 9, C.woodD);
  t.line(13, 5, 10, 9, C.woodD);
});
tile(9, (t) => {
  roofTiles(t, 3);
  t.rect(0, 0, 16, 3, C.roofL);
  t.rect(0, 0, 16, 1, C.roofH);
  t.rect(0, 3, 16, 1, C.roofD);
});
function roofTiles(t, y0) {
  t.fill((x, y) => {
    if (y < y0) return null;
    const row = Math.floor((y - y0) / 4);
    const sx = (x + (row & 1) * 4) % 8;
    const sy = (y - y0) % 4;
    if (sy === 3) return sx === 0 || sx === 7 ? C.roofD : C.roofD;
    if (sx === 0 && sy === 2) return C.roofD;
    if (sx === 7 && sy === 2) return C.roofD;
    if (sy === 0) return C.roofL;
    return hash(x, y, 10) < 0.1 ? C.roofD : C.roof;
  });
}
tile(10, (t) => roofTiles(t, 0));
tile(11, (t) => {
  bricks(t, 5, CHIMNEY, 11);
  t.rect(0, 0, 16, 4, C.cap);
  t.rect(0, 0, 16, 1, C.capL);
  t.rect(0, 4, 16, 1, C.capD);
  t.rect(3, 0, 10, 1, hex('#1e1c26')); // soot in the opening
});
tile(12, (t) => bricks(t, 0, CHIMNEY, 12));
tile(13, (t) => {
  // crate
  t.fill((x, y) => (hash(x, y, 13) < 0.15 ? C.woodD : y % 5 === 4 ? C.woodD : C.wood));
  t.line(2, 2, 13, 13, C.woodL, 2);
  t.line(13, 2, 2, 13, C.woodL, 2);
  t.fill((x, y) => (x < 2 || y < 2 || x > 13 || y > 13 ? (x === 0 || y === 0 ? C.woodL : C.woodDD) : null));
  [[1, 1], [14, 1], [1, 14], [14, 14]].forEach(([x, y]) => t.set(x, y, C.ironL));
});
tile(14, (t) => {
  // spikes
  for (let s = 0; s < 4; s++) {
    const cx = s * 4 + 2;
    t.poly([[cx - 2, 13], [cx, 3], [cx + 2, 13]], (x) => (x < cx ? C.ironL : C.iron));
    t.set(cx, 3, C.white);
  }
  t.rect(0, 13, 16, 3, C.ironD);
  t.rect(0, 13, 16, 1, C.iron);
});
tile(15, (t) => water(t, 0, true));
tile(16, (t) => water(t, 1, true));
tile(17, (t) => water(t, 0, false));
tile(18, (t) => plaster(t, 18));
tile(19, (t) => {
  plaster(t, 19);
  t.rect(6, 0, 4, 16, C.beam);
  t.rect(6, 0, 1, 16, C.beamL);
});
tile(20, (t) => windowTile(t, true));
tile(21, (t) => windowTile(t, false));
tile(22, (t) => {
  // door top (arch)
  plaster(t, 22);
  t.ell(8, 16, 7, 14, (x, y, dx, dy) => (dx * dx + dy * dy > 0.7 ? C.beam : x === 8 ? C.woodDD : x < 5 ? C.woodL : C.wood));
});
tile(23, (t) => {
  plaster(t, 23);
  t.rect(1, 0, 14, 16, C.beam);
  t.fill((x, y) => (x < 2 || x > 13 || y > 14 ? null : x === 8 ? C.woodDD : x < 5 ? C.woodL : C.wood));
  t.rect(10, 7, 2, 2, C.brassL);
  t.rect(0, 15, 16, 1, C.capD); // step
});
tile(24, (t) => bricks(t, 0, DBRICK, 24));
tile(25, (t) => {
  // hanging sign with a little lantern painted on it (on a house wall)
  plaster(t, 25);
  t.rect(0, 1, 14, 2, C.ironD);
  t.rect(0, 1, 14, 1, C.ironL);
  t.set(3, 3, C.ironL);
  t.set(3, 4, C.ironL);
  t.set(11, 3, C.ironL);
  t.set(11, 4, C.ironL);
  t.rect(1, 5, 13, 9, C.woodDD);
  t.rect(2, 6, 11, 7, C.wood);
  t.rect(2, 6, 11, 1, C.woodL);
  t.rect(6, 7, 3, 1, C.ironD);
  t.rect(6, 8, 3, 3, C.glass);
  t.set(7, 9, C.glassL);
  t.rect(6, 11, 3, 1, C.ironD);
});
tile(26, (t) => {
  // flower box (on a house wall)
  plaster(t, 26);
  for (let i = 0; i < 7; i++) {
    const x = 1 + i * 2;
    const h = 3 + Math.floor(hash(i, 1, 26) * 4);
    t.line(x, 11, x, 11 - h, C.leaf);
    t.set(x + 1, 10 - (h >> 1), C.leafL);
    t.disc(x + 0.5, 11 - h, 1.3, i % 2 ? C.flowerR : C.flowerY);
  }
  t.rect(0, 10, 16, 6, C.woodD);
  t.rect(0, 10, 16, 1, C.woodL);
  t.rect(1, 12, 14, 1, C.woodDD);
});
tile(27, (t) => {
  // barrel
  t.ell(8, 8, 7, 8, (x) => (x < 5 ? C.woodL : x > 11 ? C.woodD : C.wood));
  [3, 12].forEach((y) => t.fill((x, yy) => (yy === y && t.get(x, yy) ? C.ironD : null)));
  t.fill((x, y) => (x === 8 && y > 1 && y < 15 && t.get(x, y) ? C.woodD : null));
});
tile(28, (t) => {
  // iron railing
  t.rect(0, 2, 16, 2, C.ironD);
  t.rect(0, 2, 16, 1, C.ironL);
  for (let x = 1; x < 16; x += 4) t.rect(x, 4, 1, 11, C.ironD);
  for (let x = 1; x < 16; x += 4) t.set(x, 1, C.iron);
  t.rect(0, 14, 16, 2, C.ironD);
});
tile(29, (t) => blocks(t, 0, TOWER, 29));
tile(30, (t) => {
  blocks(t, 0, TOWER, 30);
  t.ell(8, 7, 4, 6, C.towerD);
  t.rect(4, 7, 8, 9, C.towerD);
  t.ell(8, 7, 3, 5, hex('#c07a30'));
  t.rect(5, 7, 6, 8, hex('#c07a30'));
  t.rect(5, 9, 6, 6, hex('#a05a28'));
  t.rect(7, 3, 2, 12, C.towerD);
  t.rect(3, 14, 10, 2, C.towerL);
});
tile(31, (t) => {
  blocks(t, 0, DSTONE, 31);
  t.rect(2, 3, 12, 10, hex('#101018'));
  for (let x = 3; x < 14; x += 3) t.rect(x, 3, 1, 10, C.iron);
  t.rect(2, 3, 12, 1, C.ironL);
  t.rect(2, 12, 12, 1, C.ironD);
});
tile(36, (t) => {
  // tower beam (one-way), in front of the tower wall
  blocks(t, 0, TOWER, 36);
  t.fill((x, y) => {
    if (y > 5) return null;
    if (y === 0) return C.woodL;
    if (y === 5) return C.woodDD;
    return hash(x, y, 36) < 0.25 ? C.woodDD : C.woodD;
  });
  t.set(3, 2, C.ironL);
  t.set(12, 2, C.ironL);
  t.set(3, 3, C.ironD);
  t.set(12, 3, C.ironD);
});
tile(37, (t) => {
  plaster(t, 37);
  t.rect(0, 6, 16, 4, C.beam);
  t.rect(0, 6, 16, 1, C.beamL);
});
tile(38, (t) => {
  // dormer window in the roof
  roofTiles(t, 0);
  t.poly([[1, 6], [8, 0], [15, 6], [15, 16], [1, 16]], C.roofD);
  t.rect(4, 7, 8, 9, C.beam);
  t.rect(5, 8, 6, 8, C.glass);
  t.rect(5, 8, 3, 3, C.glassL);
  t.rect(5, 11, 6, 1, C.beamL);
  t.rect(7, 8, 2, 8, C.beamL);
  t.line(1, 6, 8, -1, C.roofH);
  t.line(8, -1, 15, 6, C.roofL);
});
tile(39, (t) => {
  // balcony (one-way) in front of a house wall
  plaster(t, 39);
  t.fill((x, y) => {
    if (y > 4) return null;
    if (y === 0) return C.woodL;
    if (y === 4) return C.woodDD;
    return hash(x, y, 39) < 0.2 ? C.woodD : C.wood;
  });
  t.line(3, 5, 3, 9, C.beam);
  t.line(12, 5, 12, 9, C.beam);
  t.rect(0, 5, 16, 1, C.plasterD);
});
tile(44, (t) => {
  blocks(t, 0, STONE, 44);
  t.fill((x, y) => {
    const r = hash(x >> 1, y >> 1, 44);
    return r < 0.22 ? (hash(x, y, 45) < 0.4 ? C.mossL : C.moss) : null;
  });
});
tile(46, (t) => blocks(t, 0, DSTONE, 46));
tile(47, (t) => {
  // ivy on the tower wall
  blocks(t, 0, TOWER, 47);
  for (let i = 0; i < 9; i++) {
    const x = Math.floor(hash(i, 0, 47) * 14) + 1;
    const y = Math.floor(hash(i, 1, 47) * 14) + 1;
    t.ell(x, y, 2.2, 1.6, (xx) => (xx < x ? C.leafL : C.leaf));
  }
  t.line(8, 0, 6, 8, C.woodDD);
  t.line(6, 8, 9, 16, C.woodDD);
});
tile(48, (t) => {
  // chain in front of the tower wall
  blocks(t, 0, TOWER, 48);
  for (let y = 0; y < 16; y += 4) {
    t.rect(7, y, 2, 3, C.ironL);
    t.set(7, y + 1, C.ironD);
    t.set(8, y + 3, C.iron);
  }
});

/** 32x32 clock face (tiles 32, 33, 40, 41), the hands at almost midnight */
function clockFace(cv) {
  const t = region(cv, 0, 64, 32, 32);
  blocks(t, 0, TOWER, 32);
  t.disc(16, 16, 15, C.brassD);
  t.disc(16, 16, 14, C.brass);
  t.disc(16, 16, 12.5, (x, y, dx, dy) => (dx + dy < -0.9 ? C.white : C.face));
  for (let h = 0; h < 12; h++) {
    const a = (h / 12) * Math.PI * 2;
    const len = h % 3 === 0 ? 2.5 : 1.2;
    t.line(16 + Math.sin(a) * 11, 16 - Math.cos(a) * 11, 16 + Math.sin(a) * (11 - len), 16 - Math.cos(a) * (11 - len), C.outline);
  }
  const hand = (a, len, c, th) => t.line(16, 16, 16 + Math.sin(a) * len, 16 - Math.cos(a) * len, c, th);
  hand(-0.1, 7, C.outline, 2);
  hand(-0.05, 10, C.outline, 1);
  t.disc(16, 16, 1.5, C.brassD);
}
/** 32x32 brass gear (tiles 34, 35, 42, 43) */
function gear(cv) {
  const t = region(cv, 32, 64, 32, 32);
  blocks(t, 0, DSTONE, 34);
  t.fill((x, y) => {
    const dx = x + 0.5 - 16;
    const dy = y + 0.5 - 16;
    const d = Math.hypot(dx, dy);
    const a = Math.atan2(dy, dx);
    const tooth = Math.cos(a * 10) > 0.3 ? 14 : 11.5;
    if (d > tooth) return null;
    if (d < 3) return hex('#141420');
    if (d < 5) return C.brassD;
    if (d > 6.5 && d < 9 && Math.cos(a * 5) > 0.55) return hex('#141420'); // spokes gaps
    if (d > tooth - 1.2) return C.brassD;
    return dx + dy < -4 ? C.brassL : C.brass;
  });
}

// ---- Mira -----------------------------------------------------------------------------------
const M = {
  hair: hex('#e2602c'), hairL: hex('#f8924c'), hairD: hex('#a83c1e'),
  skin: hex('#f8c8a0'), skinD: hex('#d89a7a'), cheek: hex('#f0907e'),
  coat: hex('#2c4c9c'), coatL: hex('#4068c4'), coatD: hex('#1c3070'),
  scarf: hex('#f0c838'), scarfD: hex('#c09020'),
  legs: hex('#3a2a4a'), boot: hex('#5a3a26'), bootL: hex('#7a5436'),
  frame: hex('#3a3044'), lamp: hex('#ffe070'), lampL: hex('#fff8d0'),
  eye: hex('#18142a'), white: hex('#ffffff'),
};

/**
 * Mira facing right in a 32x32 cell (feet on row 31).
 * p: bob, lean, legs [[angle, knee], [angle, knee]] (front leg first, angle 0 = down, + = forward),
 *    armF / armB (0 = down, + = forward, PI = up), tail (ponytail swing), eyes ('open'|'shut'|'x'), lantern (1 = lit)
 */
function mira(t, p) {
  const bob = p.bob || 0;
  const lean = p.lean || 0;
  const hipX = 15.5 + lean * 0.3;
  const hipY = 21 + bob;
  const shX = 15.5 + lean;
  const shY = 14.5 + bob;
  const headX = 16.5 + lean * 1.2;
  const headY = 8.5 + bob;

  const limb = (x, y, a, len) => [x + Math.sin(a) * len, y + Math.cos(a) * len];
  const leg = ([a, k], dark) => {
    const [kx, ky] = limb(hipX, hipY, a, 5);
    const [fx, fy] = limb(kx, ky, a - k, 5);
    const c = dark ? mix(M.legs, M.eye, 0.4) : M.legs;
    t.line(hipX, hipY, kx, ky, c, 3);
    t.line(kx, ky, fx, fy, c, 2.6);
    const b = dark ? mix(M.boot, M.eye, 0.4) : M.boot;
    t.ell(fx + 1, fy - 0.5, 2.6, 1.8, b);
    if (!dark) t.set(fx + 1, fy - 1.5, M.bootL);
  };
  const arm = (a, dark, front) => {
    const [ex, ey] = limb(shX, shY + 0.5, a, 6.5);
    t.line(shX, shY + 0.5, ex, ey, dark ? M.coatD : M.coat, 2.6);
    t.disc(ex, ey, 1.4, dark ? M.skinD : M.skin);
    return [ex, ey];
  };

  // back limbs
  leg(p.legs[1], true);
  arm(p.armB, true, false);
  // ponytail
  const tail = p.tail || 0;
  t.ell(headX - 6.5, headY + 1 - tail, 3.2, 3.8, (x, y, dx, dy) => (dx + dy < -0.6 ? M.hairL : dy > 0.5 ? M.hairD : M.hair));
  t.disc(headX - 4.8, headY - 1.5, 1.6, M.scarf); // hair band
  // coat (A-line)
  t.poly([[shX - 4, shY - 1], [shX + 4, shY - 1], [hipX + 6, hipY + 2.5], [hipX - 6, hipY + 2.5]], (x, y) =>
    y >= hipY + 1.5 ? M.coatD : x < hipX - 3 ? M.coatD : x > shX + 1 ? M.coatL : M.coat);
  // buttons
  t.set(shX + 2, shY + 3, M.scarf);
  t.set(shX + 2.5, shY + 6, M.scarf);
  // front leg
  leg(p.legs[0], false);
  // head
  t.disc(headX, headY, 6.4, (x, y, dx, dy) => {
    if (dy < -0.15 || dx < -0.25 || (dy < 0.1 && dx < 0.2)) return dx + dy < -0.9 ? M.hairL : M.hair;
    return dx > 0.75 && dy > 0.3 ? M.skinD : M.skin;
  });
  // fringe strands over the forehead
  t.set(headX + 3, headY - 1, M.hair);
  t.set(headX + 4, headY - 2, M.hairD);
  t.set(headX + 1, headY - 1, M.hairD);
  // face
  const ex = headX + 3;
  const ey = headY + 0.5;
  if (p.eyes === 'shut') {
    t.set(ex, ey + 1, M.eye);
    t.set(ex - 1, ey + 1, M.eye);
  } else if (p.eyes === 'x') {
    t.set(ex - 1, ey, M.eye);
    t.set(ex + 1, ey, M.eye);
    t.set(ex, ey + 1, M.eye);
    t.set(ex - 1, ey + 2, M.eye);
    t.set(ex + 1, ey + 2, M.eye);
  } else {
    t.set(ex, ey, M.eye);
    t.set(ex, ey + 1, M.eye);
    t.set(ex - 1, ey, M.white);
  }
  t.set(ex + 1.5, ey + 2.5, M.cheek);
  if (p.mouth) t.set(ex + 1, ey + 3.6, M.eye);
  // scarf with a flowing end
  t.rect(shX - 3.5, shY - 1.5, 8, 2, M.scarf);
  t.rect(shX - 3.5, shY + 0.5, 8, 1, M.scarfD);
  const s = p.scarf || 0;
  t.line(shX - 4, shY, shX - 7, shY + 1.5 - s, M.scarf, 1.6);
  t.set(shX - 8, shY + 2 - s, M.scarfD);
  // front arm with the lantern
  const [hx, hy] = arm(p.armF, false, true);
  if (p.lantern !== 0) {
    const lx = hx + (p.lanternDx || 0);
    const ly = hy + 1;
    t.line(hx, hy, lx, ly, M.frame);
    t.rect(lx - 2, ly, 5, 1, M.frame);
    t.rect(lx - 2, ly + 1, 5, 4, M.frame);
    t.rect(lx - 1, ly + 1, 3, 3, M.lamp);
    t.set(lx, ly + 2, M.lampL);
    t.rect(lx - 2, ly + 5, 5, 1, M.frame);
  }
  t.outline(C.outline);
}

const PI = Math.PI;
const MIRA_FRAMES = [];
// 0, 1 idle (breathing)
MIRA_FRAMES.push({ legs: [[0.15, 0.1], [-0.1, 0.05]], armF: 0.55, armB: -0.2, tail: 0 });
MIRA_FRAMES.push({ bob: 1, legs: [[0.15, 0.25], [-0.1, 0.2]], armF: 0.6, armB: -0.15, tail: -1, lanternDx: 0.5 });
// 2..7 run cycle
for (let f = 0; f < 6; f++) {
  const ph = (f / 6) * PI * 2;
  const s = Math.sin(ph);
  const legA = [0.8 * s, 0.25 + 1.1 * Math.max(0, -Math.cos(ph))];
  const legB = [-0.8 * s, 0.25 + 1.1 * Math.max(0, Math.cos(ph))];
  MIRA_FRAMES.push({
    bob: f % 3 === 0 ? 0 : -1,
    lean: 1.5,
    legs: [legA, legB],
    armF: 0.9 - 0.7 * s,
    armB: 0.7 * s,
    tail: f % 3 === 0 ? 0 : 1,
    scarf: f % 2,
    mouth: 0,
  });
}
// 8 jump, 9 fall, 10 hurt, 11/12 cheer, 13 die, 14 skid, 15 land
MIRA_FRAMES.push({ bob: -2, lean: 1, legs: [[0.9, 1.6], [-0.4, 1.0]], armF: 2.4, armB: -0.9, tail: -2, scarf: -1, mouth: 1 });
MIRA_FRAMES.push({ bob: -1, legs: [[0.4, 0.5], [-0.3, 0.4]], armF: 2.0, armB: -1.6, tail: 2, scarf: 2 });
MIRA_FRAMES.push({ bob: 0, lean: -2.5, legs: [[0.6, 0.4], [0.2, 0.3]], armF: 2.2, armB: 2.6, tail: 2, eyes: 'shut', mouth: 1 });
MIRA_FRAMES.push({ bob: 0, legs: [[0.15, 0.1], [-0.15, 0.1]], armF: PI - 0.3, armB: -2.6, tail: 0, eyes: 'shut', mouth: 1 });
MIRA_FRAMES.push({ bob: -2, legs: [[0.5, 1.0], [-0.5, 0.9]], armF: PI - 0.1, armB: -2.8, tail: -2, eyes: 'shut', mouth: 1, scarf: -1 });
MIRA_FRAMES.push({ bob: 0, legs: [[0.4, 0.2], [-0.4, 0.2]], armF: 2.6, armB: -2.6, tail: 2, eyes: 'x', mouth: 1, lantern: 0 });
MIRA_FRAMES.push({ bob: 0, lean: -2, legs: [[0.8, 0.0], [-0.1, 0.7]], armF: 1.4, armB: -1.4, tail: 2, scarf: 2 });
MIRA_FRAMES.push({ bob: 2, legs: [[0.5, 1.2], [-0.4, 1.1]], armF: 0.9, armB: -0.6, tail: -1 });

// ---- enemies --------------------------------------------------------------------------------
const E = {
  shell: hex('#4a2a6a'), shellL: hex('#6e44a0'), shellH: hex('#b088e0'), shellD: hex('#2e1a44'),
  red: hex('#9a2a30'), redL: hex('#c8443c'), redH: hex('#f08070'), redD: hex('#5e1820'),
  spike: hex('#c8c8d8'), spikeD: hex('#7a7a90'),
  leg: hex('#1e1626'), eye: hex('#fff4c0'), pupil: hex('#18142a'),
  bat: hex('#3a2a4e'), batL: hex('#56406e'), batD: hex('#241a32'), batEye: hex('#ff5040'),
  ghost: hex('#d8f0f4'), ghostL: hex('#ffffff'), ghostD: hex('#8ab8c8'), ghostDD: hex('#5a8098'),
  poof: hex('#e8e8f0'), poofD: hex('#a8a8bc'),
};

function beetle(t, frame, spiky) {
  const pal = spiky ? { c: E.red, l: E.redL, h: E.redH, d: E.redD } : { c: E.shell, l: E.shellL, h: E.shellH, d: E.shellD };
  // legs
  const lift = frame ? 1 : 0;
  [[9, 0], [15, 1], [21, 0]].forEach(([x, k]) => {
    const up = (k ^ frame) & 1 ? 1 : 0;
    t.line(x, 25, x - 2 + up * 2, 30 - up, E.leg, 1.6);
  });
  // head
  t.disc(25, 24 - lift * 0, 4, E.leg);
  t.set(27, 23, E.eye);
  t.set(28, 23, E.eye);
  t.set(28, 22, E.pupil);
  t.line(26, 20, 29, 17, E.leg); // feeler
  t.line(24, 20, 25, 16, E.leg);
  // shell
  t.ell(15, 22 - lift * 0.5, 10, 7, (x, y, dx, dy) => {
    if (dy > 0.55) return pal.d;
    if (dx < -0.1 && dx > -0.45 && dy < -0.3 && dy > -0.75) return pal.h;
    if (Math.abs(x + 0.5 - 15) < 0.6 && dy < 0.5) return pal.d; // wing split
    return dx + dy < -0.2 ? pal.l : pal.c;
  });
  if (spiky) {
    [[8, 16], [13, 14], [18, 14], [22, 17]].forEach(([x, y], i) => {
      t.poly([[x - 2, y + 2], [x + (i < 2 ? -1 : 1), y - 5], [x + 2, y + 2]], (xx) => (xx < x ? E.spike : E.spikeD));
    });
  }
  t.outline(C.outline);
}

function bat(t, frame) {
  const wing = [-6, 0, 5][frame];
  const body = (side) => {
    const s = side;
    t.poly([
      [16 + s * 3, 15],
      [16 + s * 9, 12 + wing * 0.6],
      [16 + s * 14, 13 + wing],
      [16 + s * 12, 18 + wing * 0.5],
      [16 + s * 9, 17],
      [16 + s * 6, 20],
      [16 + s * 3, 19],
    ], (x) => (Math.abs(x - 16) > 9 ? E.batD : E.bat));
    t.line(16 + s * 3, 15, 16 + s * 14, 13 + wing, E.batL);
  };
  body(-1);
  body(1);
  t.disc(16, 17, 4.5, (x, y, dx, dy) => (dx + dy < -0.6 ? E.batL : E.bat));
  t.poly([[12.5, 15], [13, 10], [15.5, 13.5]], E.bat);
  t.poly([[19.5, 15], [19, 10], [16.5, 13.5]], E.bat);
  t.set(14, 16, E.batEye);
  t.set(18, 16, E.batEye);
  t.set(15, 19, E.ghostL);
  t.set(17, 19, E.ghostL);
  t.outline(C.outline);
}

function ghost(t, frame) {
  t.fill((x, y) => {
    const cx = 16;
    const dx = x + 0.5 - cx;
    const top = 6;
    if (y < top) return null;
    // round head, straight sides, wavy hem
    const hw = y < 16 ? Math.sqrt(Math.max(0, 100 - (y + 0.5 - 16) ** 2)) : 10 - (y - 16) * 0.15;
    if (Math.abs(dx) > hw) return null;
    const hem = 26 + Math.round(Math.sin((x + frame * 3) * 0.9) * 2);
    if (y > hem) return null;
    if (dx < -5 && y < 14) return E.ghostL;
    if (dx > 6 || y > hem - 2) return E.ghostD;
    return E.ghost;
  });
  // eyes and mouth (looking right)
  t.rect(17, 12, 2, 4, E.pupil);
  t.rect(22, 12, 2, 4, E.pupil);
  t.set(17, 12, E.ghostDD);
  t.set(22, 12, E.ghostDD);
  t.ell(20.5, 19.5, 2, 1.6 + frame * 0.4, E.ghostDD);
  // little arm
  t.ell(8 + frame, 18, 3, 2, E.ghostD);
  t.outline(C.outline);
}

function poof(t, frame) {
  const n = [4, 6, 7][frame];
  const r = [4, 5.5, 4.5][frame];
  const spread = [3, 7, 10][frame];
  for (let i = 0; i < n; i++) {
    const a = (i / n) * PI * 2 + frame;
    const x = 16 + Math.cos(a) * spread;
    const y = 18 + Math.sin(a) * spread * 0.8;
    t.disc(x, y, r - (frame === 2 ? 1 : 0), (xx, yy, dx, dy) => (dx + dy < -0.5 ? E.poof : dy > 0.4 ? E.poofD : E.poof));
  }
  if (frame === 0) t.disc(16, 18, 5, E.poof);
  t.outline(mix(E.poofD, C.outline, 0.5));
}

// ---- items ----------------------------------------------------------------------------------
const I = {
  spark: hex('#ffe060'), sparkL: hex('#ffffff'), sparkD: hex('#f0a030'),
  star: hex('#ffd030'), starL: hex('#fff4a0'), starD: hex('#d08a10'),
  heart: hex('#e83a4a'), heartL: hex('#ffb0b8'), heartD: hex('#a01e30'),
  empty: hex('#3a3448'), emptyL: hex('#4e4860'),
  spring: hex('#c8c8d8'), springD: hex('#7a7a90'), pad: hex('#d03a3a'), padL: hex('#f07060'),
  moon: hex('#f4ecc4'), moonD: hex('#d4c896'), moonDD: hex('#b0a478'),
};

function spark(t, frame) {
  const len = [5, 6, 7, 6][frame];
  const diag = [2, 3, 2, 1][frame];
  t.line(8 - len, 8, 8 + len, 8, I.sparkD);
  t.line(8, 8 - len, 8, 8 + len, I.sparkD);
  t.line(8 - len + 1, 8, 8 + len - 1, 8, I.spark);
  t.line(8, 8 - len + 1, 8, 8 + len - 1, I.spark);
  for (let d = 1; d <= diag; d++) [[1, 1], [1, -1], [-1, 1], [-1, -1]].forEach(([a, b]) => t.set(8 + a * d, 8 + b * d, I.spark));
  t.disc(8.5, 8.5, 1.8, I.sparkL);
}

function star(t, frame) {
  const pts = [];
  for (let i = 0; i < 10; i++) {
    const a = (i / 10) * PI * 2 - PI / 2;
    const r = i % 2 ? 3.2 : 7.4;
    pts.push([8 + Math.cos(a) * r, 8.5 + Math.sin(a) * r]);
  }
  t.poly(pts, (x, y) => (x + y < 13 ? I.starL : x + y > 19 ? I.starD : I.star));
  if (frame) {
    t.set(5, 6, I.sparkL);
    t.set(6, 5, I.sparkL);
  }
  t.set(7, 8, C.outline);
  t.set(9, 8, C.outline);
  t.outline(C.outline);
}

const HEART = [
  '..oo...oo..',
  '.orro.orro.',
  'orwrrorrrro',
  'orwrrrrrrro',
  'orrrrrrrrro',
  '.orrrrrrro.',
  '..orrrrro..',
  '...orrro...',
  '....oro....',
  '.....o.....',
];

function lampPost(t, lit) {
  // base and pole
  t.rect(3, 44, 10, 4, C.iron);
  t.rect(3, 44, 10, 1, C.ironL);
  t.rect(5, 41, 6, 3, C.ironD);
  t.rect(6, 14, 4, 28, C.iron);
  t.rect(6, 14, 1, 28, C.ironL);
  t.rect(5, 29, 6, 2, C.ironL);
  t.rect(4, 13, 8, 2, C.ironD);
  // head: cage with glass
  t.rect(3, 4, 10, 9, C.ironD);
  t.fill((x, y) => {
    if (x < 4 || x > 11 || y < 5 || y > 11) return null;
    if (x === 7 || x === 8) return lit ? C.glassD : C.ironD;
    if (!lit) return x + y < 12 ? hex('#3a4870') : hex('#232c4a');
    return Math.hypot(x - 7.5, y - 8) < 2.6 ? I.sparkL : C.glass;
  });
  t.poly([[1, 4.5], [8, -0.5], [15, 4.5]], C.iron);
  t.rect(2, 4, 12, 1, C.ironD);
  t.set(8, 0, C.ironL);
  t.outline(C.outline);
}

function goalLantern(t, lit) {
  // stand
  t.rect(10, 43, 12, 5, C.iron);
  t.rect(10, 43, 12, 1, C.ironL);
  t.rect(13, 28, 6, 15, C.iron);
  t.rect(13, 28, 2, 15, C.ironL);
  t.rect(12, 34, 8, 2, C.brass);
  // lantern
  t.rect(6, 26, 20, 3, C.brassD);
  t.rect(6, 26, 20, 1, C.brass);
  t.rect(7, 9, 18, 17, C.brassD);
  t.fill((x, y) => {
    if (x < 8 || x > 23 || y < 10 || y > 24) return null;
    if (x === 13 || x === 18) return C.brassD;
    if (!lit) return x + y < 24 ? hex('#3a4870') : hex('#232c4a');
    const d = Math.hypot(x - 15.5, (y - 18) * 0.8);
    if (d < 2.5) return I.sparkL;
    if (d < 4.5) return I.spark;
    return x + y < 26 ? C.glassL : C.glass;
  });
  if (lit) {
    t.ell(15.5, 19, 2, 3.5, I.spark);
    t.ell(15.5, 20, 1, 2, I.sparkL);
  }
  // roof with finial
  t.poly([[3, 9.5], [16, 1], [29, 9.5]], (x, y) => (x < 16 ? C.brass : C.brassD));
  t.line(4, 9, 16, 1.5, C.brassL);
  t.disc(16, 1.5, 1.6, C.brassL);
  t.outline(C.outline);
}

function moon(t) {
  t.disc(16, 16, 13, (x, y, dx, dy) => (dx + dy > 0.9 ? I.moonD : I.moon));
  [[11, 12, 2.5], [20, 19, 3.2], [18, 9, 1.6], [12, 21, 1.5]].forEach(([x, y, r]) => {
    t.disc(x, y, r, I.moonD);
    t.disc(x + 0.6, y + 0.6, r * 0.6, I.moonDD);
  });
}

function glow(t) {
  // soft round light for additive blending (brighter in the middle)
  t.fill((x, y) => {
    const d = Math.hypot(x + 0.5 - 16, y + 0.5 - 16) / 16;
    if (d >= 1) return null;
    const k = Math.pow(1 - d, 1.8);
    const v = Math.round(k * 12) / 12; // a few steps, so the palette stays small
    return [Math.round(200 * v), Math.round(150 * v), Math.round(60 * v), 255];
  });
}

const DIGITS = {
  0: ['.###.', '#...#', '#..##', '#.#.#', '##..#', '#...#', '.###.'],
  1: ['..#..', '.##..', '..#..', '..#..', '..#..', '..#..', '.###.'],
  2: ['.###.', '#...#', '....#', '...#.', '..#..', '.#...', '#####'],
  3: ['####.', '....#', '....#', '.###.', '....#', '....#', '####.'],
  4: ['...#.', '..##.', '.#.#.', '#..#.', '#####', '...#.', '...#.'],
  5: ['#####', '#....', '####.', '....#', '....#', '#...#', '.###.'],
  6: ['.###.', '#....', '#....', '####.', '#...#', '#...#', '.###.'],
  7: ['#####', '....#', '...#.', '..#..', '..#..', '.#...', '.#...'],
  8: ['.###.', '#...#', '#...#', '.###.', '#...#', '#...#', '.###.'],
  9: ['.###.', '#...#', '#...#', '.####', '....#', '....#', '.###.'],
  x: ['.....', '.....', '#...#', '.#.#.', '..#..', '.#.#.', '#...#'],
};

function digit(t, ch) {
  const g = DIGITS[ch];
  g.forEach((row, y) => [...row].forEach((c, x) => c === '#' && t.set(x + 1, y + 2, y < 3 ? C.white : hex('#ffe9a0'))));
  t.outline(C.outline);
}

// ---- parallax layers ------------------------------------------------------------------------
/** skyline of house silhouettes; layer: 0 = far, 1 = near */
function skyline(t, layer) {
  const seed = layer ? 71 : 37;
  const body = layer ? hex('#272a4a') : hex('#1a1d3a');
  const edge = layer ? hex('#3a3e66') : hex('#262a4e');
  const win = layer ? hex('#f0c060') : hex('#b08848');
  const winD = layer ? hex('#9a7040') : hex('#6a5038');
  const roof = layer ? hex('#33264a') : hex('#221c3e');
  let x = 0;
  let i = 0;
  const houses = [];
  while (x < 256) {
    const w = layer ? 28 + Math.floor(hash(i, 1, seed) * 20) : 16 + Math.floor(hash(i, 1, seed) * 18);
    const h = layer ? 34 + Math.floor(hash(i, 2, seed) * 30) : 24 + Math.floor(hash(i, 2, seed) * 26);
    houses.push([x, Math.min(w, 256 - x), h, i]);
    x += w;
    i++;
  }
  // towers on the far layer
  if (!layer) {
    const tower = (cx, top, w) => {
      t.rect(cx - w / 2, top, w, 96 - top, body);
      t.poly([[cx - w / 2 - 1, top + 0.5], [cx, top - 20], [cx + w / 2 + 1, top + 0.5]], roof);
      t.line(cx, top - 20, cx + w / 2 + 1, top, edge);
      t.rect(cx - 1, top + 6, 2, 4, win);
    };
    tower(60, 30, 10);
    tower(190, 24, 14);
    t.disc(190, 34, 4, hex('#c8b070')); // clock
    t.disc(190, 34, 3, hex('#e8d8a0'));
  }
  houses.forEach(([hx, w, h, n]) => {
    const top = 96 - h;
    const gable = hash(n, 3, seed) < 0.6;
    t.rect(hx, top, w, h, body);
    if (gable) {
      const peak = Math.floor(w * 0.45);
      t.poly([[hx - 1, top + 0.5], [hx + w / 2, top - peak], [hx + w + 1, top + 0.5]], roof);
      t.line(hx + w / 2, top - peak, hx + w + 1, top, edge);
    } else {
      t.rect(hx - 1, top - 3, w + 2, 3, roof);
      t.rect(hx - 1, top - 3, w + 2, 1, edge);
    }
    // chimney
    if (hash(n, 4, seed) < 0.6) {
      const cx = hx + 3 + Math.floor(hash(n, 5, seed) * (w - 8));
      const ch = gable ? top - Math.floor(w * 0.2) - 6 : top - 8;
      t.rect(cx, ch, 3 + layer, top - ch + 2, body);
      t.rect(cx - 1, ch, 5 + layer, 1, edge);
    }
    // windows
    const ww = layer ? 3 : 2;
    const wh = layer ? 4 : 2;
    for (let wy = top + 4; wy < 92; wy += layer ? 9 : 6) {
      for (let wx = hx + 3; wx < hx + w - 4; wx += layer ? 7 : 5) {
        const r = hash(wx, wy, seed + 1);
        if (r < (layer ? 0.32 : 0.22)) t.rect(wx, wy, ww, wh, r < 0.08 ? winD : win);
      }
    }
    t.rect(hx, top, 1, h, edge);
  });
}

// ---- logo -----------------------------------------------------------------------------------
const GLYPHS = {
  N: ['#...#', '##..#', '#.#.#', '#.#.#', '#..##', '#...#', '#...#'],
  A: ['.###.', '#...#', '#...#', '#####', '#...#', '#...#', '#...#'],
  C: ['.####', '#....', '#....', '#....', '#....', '#....', '.####'],
  H: ['#...#', '#...#', '#...#', '#####', '#...#', '#...#', '#...#'],
  T: ['#####', '..#..', '..#..', '..#..', '..#..', '..#..', '..#..'],
  L: ['#....', '#....', '#....', '#....', '#....', '#....', '#####'],
  I: ['###', '.#.', '.#.', '.#.', '.#.', '.#.', '###'],
};

function logo(t) {
  const S = 4;
  const word = 'NACHTLICHT';
  const shades = [hex('#fff4b0'), hex('#ffd860'), hex('#f0aa38'), hex('#c87424')];
  const shadow = hex('#3a1e5a');
  let total = 0;
  for (const ch of word) total += GLYPHS[ch][0].length * S + S;
  total -= S;
  let x0 = Math.floor((256 - total) / 2);
  const y0 = 8;
  const cells = [];
  for (const ch of word) {
    const g = GLYPHS[ch];
    g.forEach((row, gy) => [...row].forEach((c, gx) => c === '#' && cells.push([x0 + gx * S, y0 + gy * S])));
    x0 += g[0].length * S + S;
  }
  // shadow first (offset 3,3), then the letters
  cells.forEach(([x, y]) => t.rect(x + 3, y + 3, S, S, shadow));
  cells.forEach(([x, y]) => {
    for (let j = 0; j < S; j++) t.rect(x, y + j, S, 1, shades[Math.min(3, Math.floor(((y - y0 + j) / (7 * S)) * 4))]);
  });
  t.outline(C.outline);
  // sparkle above the first I
  const sx = 166;
  t.line(sx - 4, 3, sx + 4, 3, I.spark);
  t.line(sx, 0, sx, 7, I.spark);
  t.set(sx, 3, I.sparkL);
}

// ---- output ---------------------------------------------------------------------------------
const out = path.resolve(process.argv[2] || '.');
fs.mkdirSync(out, { recursive: true });
const save = (name, cv, max) => {
  const n = cv.colours();
  if (n > max) throw new Error(`${name}: ${n} Farben, erlaubt sind ${max}`);
  fs.writeFileSync(path.join(out, name), cv.png());
  console.log(`${name}: ${cv.w}x${cv.h}, ${n} Farben`);
};

const tiles = new Canvas(128, 128);
for (const [index, draw] of TILES) draw(region(tiles, (index & 7) * 16, (index >> 3) * 16, 16, 16));
clockFace(tiles);
gear(tiles);
save('tiles.png', tiles, 255);

const miraSheet = new Canvas(128, 256);
MIRA_FRAMES.forEach((p, f) => mira(region(miraSheet, (f & 3) * 32, (f >> 2) * 32, 32, 32), p));
for (let f = 0; f < 16; f++) mirror(miraSheet, (f & 3) * 32, (f >> 2) * 32, (f & 3) * 32, 128 + (f >> 2) * 32, 32, 32);
save('mira.png', miraSheet, 255);

const enemies = new Canvas(128, 160);
const ecell = (c, r) => region(enemies, c * 32, r * 32, 32, 32);
beetle(ecell(0, 0), 0, false);
beetle(ecell(1, 0), 1, false);
beetle(ecell(0, 1), 0, true);
beetle(ecell(1, 1), 1, true);
[0, 1, 2].forEach((f) => bat(ecell(f, 2), f));
ecell(3, 2).ell(15, 27, 10, 3, (x, y, dx, dy) => (dy < -0.3 ? E.shellL : E.shellD)); // squashed beetle
ecell(3, 2).outline(C.outline);
ghost(ecell(0, 3), 0);
ghost(ecell(1, 3), 1);
[0, 1, 2].forEach((f) => poof(ecell(f, 4), f));
for (const r of [0, 1, 3]) for (const c of [0, 1]) mirror(enemies, c * 32, r * 32, (c + 2) * 32, r * 32, 32, 32);
save('enemies.png', enemies, 255);

const items = new Canvas(128, 128);
const icell = (x, y, w = 16, h = 16) => region(items, x, y, w, h);
[0, 1, 2, 3].forEach((f) => spark(icell(f * 16, 0), f));
star(icell(64, 0), 0);
star(icell(80, 0), 1);
icell(96, 0).art(HEART, { o: C.outline, r: I.heart, w: I.heartL }, 2, 3);
icell(112, 0).art(HEART, { o: C.outline, r: I.empty, w: I.emptyL }, 2, 3);
// spring: extended / pressed
[0, 1].forEach((f) => {
  const t = icell(f * 16, 16);
  const top = f ? 9 : 3;
  for (let y = top + 3; y < 14; y += 2) t.line(3, y, 12, y + 1, I.spring, 1.5);
  t.rect(4, top + 3, 1, 14 - top - 3, I.springD);
  t.rect(1, top, 14, 3, I.pad);
  t.rect(1, top, 14, 1, I.padL);
  t.rect(2, 14, 12, 2, C.ironD);
  t.outline(C.outline);
});
// crumble block: 3 stages of cracks
[0, 1, 2].forEach((f) => {
  const t = icell(32 + f * 16, 16);
  t.fill((x, y) => (x === 0 || y === 0 ? hex('#b8a890') : x === 15 || y === 15 ? hex('#6a5a48') : hash(x, y, 77) < 0.12 ? hex('#7a6a56') : hex('#9a8a72')));
  const cracks = [[[4, 0], [7, 6], [5, 10]], [[11, 15], [9, 9], [12, 5]], [[0, 8], [5, 10], [9, 9], [15, 11]]];
  for (let c = 0; c <= f; c++) for (let i = 1; i < cracks[c].length; i++) t.line(...cracks[c][i - 1], ...cracks[c][i], hex('#3a2e24'));
});
star(icell(80, 16), 0);
icell(80, 16).fill((x, y) => {
  const c = items.get(80 + x, 16 + y);
  return c && c[0] !== C.outline[0] ? mix(c, I.empty, 0.75) : null;
});
// Mira's head for the lives counter
{
  const t = icell(96, 16);
  t.ell(3.5, 9, 2.6, 3.2, M.hair);
  t.disc(8.5, 8, 6, (x, y, dx, dy) => (dy < -0.15 || dx < -0.25 || (dy < 0.1 && dx < 0.2) ? (dx + dy < -0.9 ? M.hairL : M.hair) : M.skin));
  t.set(11, 8, M.eye);
  t.set(11, 9, M.eye);
  t.set(12, 11, M.cheek);
  t.rect(3, 14, 10, 2, M.scarf);
  t.outline(C.outline);
}
// moving platform 48x16
{
  const t = icell(0, 32, 48, 16);
  t.fill((x, y) => {
    if (y > 8) return null;
    if (y === 0) return C.woodL;
    if (y === 8) return C.woodDD;
    if (x % 12 === 11) return C.woodDD;
    return hash(x, y, 88) < 0.15 ? C.woodD : C.wood;
  });
  [[2, 1], [45, 1], [2, 6], [45, 6]].forEach(([x, y]) => t.set(x, y, C.ironL));
  t.rect(0, 9, 48, 2, C.ironD);
  t.line(8, 11, 14, 14, C.ironD);
  t.line(39, 11, 33, 14, C.ironD);
  t.rect(14, 13, 20, 2, C.iron);
  t.disc(24, 14, 2, C.brass);
  t.outline(C.outline);
}
lampPost(icell(0, 48, 16, 48), false);
lampPost(icell(16, 48, 16, 48), true);
goalLantern(icell(32, 48, 32, 48), false);
goalLantern(icell(64, 48, 32, 48), true);
moon(icell(96, 48, 32, 32));
glow(icell(96, 80, 32, 32));
Object.keys(DIGITS).forEach((ch, i) => digit(icell(i * 8, 112, 8, 16), ch));
save('items.png', items, 255);

const far = new Canvas(256, 96);
skyline(region(far, 0, 0, 256, 96), 0);
save('far.png', far, 15);
const near = new Canvas(256, 96);
skyline(region(near, 0, 0, 256, 96), 1);
save('near.png', near, 15);

const logoCv = new Canvas(256, 48);
logo(region(logoCv, 0, 0, 256, 48));
save('logo.png', logoCv, 15);

