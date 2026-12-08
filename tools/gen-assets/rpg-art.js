// Generates the pixel art of the "Top-Down-RPG" template (all original, drawn in code):
//   tiles.png   128x128, 16x16 tiles (grass, paths, trees, water, houses, cave ...)
//   sprites.png 128x128, 16x16 cells (hero, villagers, slime, chest, crystals, key, hearts, sword)
//   icon.png    16x16, at most 16 colours (memory card icon)
//   node tools/gen-assets/rpg-art.js <assets-dir>
// The cell layout must match the TILE_* and SPR_* numbers in the template's main.c.
'use strict';
const fs = require('fs');
const path = require('path');
const { encodePng } = require('../../src/main/convert/png');

const hex = (s) => [parseInt(s.slice(1, 3), 16), parseInt(s.slice(3, 5), 16), parseInt(s.slice(5, 7), 16), 255];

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
  png() {
    return encodePng({ width: this.w, height: this.h, rgba: this.px });
  }
}

// deterministic "random" per pixel, so the files are reproducible
function hash(x, y, seed) {
  let h = (x * 374761393 + y * 668265263 + seed * 2147483647) | 0;
  h = Math.imul(h ^ (h >>> 13), 1274126177);
  return ((h ^ (h >>> 16)) >>> 0) / 4294967296;
}

/** A 16x16 cell at column/row of a sheet: draw(x, y, colour) with local coordinates. */
function cell(canvas, col, row) {
  const ox = col * 16;
  const oy = row * 16;
  return {
    set: (x, y, c) => x >= 0 && y >= 0 && x < 16 && y < 16 && canvas.set(ox + x, oy + y, c),
    fill: (f) => {
      for (let y = 0; y < 16; y++) for (let x = 0; x < 16; x++) {
        const c = f(x, y);
        if (c) canvas.set(ox + x, oy + y, c);
      }
    },
    /** rows of characters; key maps a character to a colour ('.' = leave as is) */
    art: (rows, key, dx = 0, dy = 0, mirror = false) => {
      rows.forEach((line, y) => {
        if (line.length !== 16) throw new Error(`Zeile mit ${line.length} statt 16 Zeichen: "${line}"`);
        for (let x = 0; x < 16; x++) {
          const ch = line[mirror ? 15 - x : x];
          if (ch !== '.' && key[ch]) canvas.set(ox + x + dx, oy + y + dy, key[ch]);
        }
      });
    },
  };
}

// ---- palette ------------------------------------------------------------------------------
const C = {
  outline: hex('#1a1420'),
  grass: hex('#4a9a3a'), grassL: hex('#5cb04a'), grassD: hex('#3a7f30'),
  flowerY: hex('#f4e04a'), flowerP: hex('#f06a8a'), white: hex('#f4f4f0'),
  path: hex('#c8a26a'), pathD: hex('#a8824e'), pathL: hex('#dcbc86'),
  cob: hex('#a4a0a0'), cobL: hex('#bcb8b4'), mortar: hex('#6e6a6a'),
  leaf: hex('#2f7a2a'), leafL: hex('#44a03a'), leafD: hex('#1e5a1e'),
  fleaf: hex('#24602a'), fleafL: hex('#2f7a32'), fleafD: hex('#164416'),
  trunk: hex('#6a4424'), trunkD: hex('#4a2e18'),
  water: hex('#2a64c8'), waterL: hex('#4a8ae0'), waterH: hex('#a8d0f4'), waterD: hex('#1e4aa0'),
  plank: hex('#a8743c'), plankD: hex('#7a5228'), plankL: hex('#c08850'),
  rock: hex('#7a7470'), rockL: hex('#96908a'), rockD: hex('#5a5450'), crack: hex('#4a4440'),
  plaster: hex('#e0d0a8'), plasterD: hex('#c4b48c'),
  roof: hex('#b83c30'), roofL: hex('#d0503c'), roofD: hex('#8a2a22'),
  glass: hex('#6aa8d8'), glassL: hex('#b4d8f0'),
  door: hex('#7a4a24'), doorD: hex('#5a341a'), gold: hex('#e0c040'), goldD: hex('#a8862a'), goldL: hex('#f8e890'),
  black: hex('#100c0c'), iron: hex('#8a8a96'), ironL: hex('#b4b4c0'),
  cfloor: hex('#4a4038'), cfloorL: hex('#5a5046'), cfloorD: hex('#3a322c'),
  cwall: hex('#3a3640'), cwallL: hex('#4e4a56'), cwallD: hex('#26232a'),
  stair: hex('#c8b890'), stairD: hex('#9a8a68'),
  skin: hex('#f0c090'), skinD: hex('#d09870'), eye: hex('#1a1420'),
};

// ---- tiles ----------------------------------------------------------------------------------
function grass(t, seed = 1) {
  t.fill((x, y) => {
    const r = hash(x, y, seed);
    return r < 0.1 ? C.grassL : r < 0.18 ? C.grassD : C.grass;
  });
  // a few blades
  for (let i = 0; i < 4; i++) {
    const x = Math.floor(hash(i, 7, seed) * 14) + 1;
    const y = Math.floor(hash(i, 9, seed) * 13) + 2;
    t.set(x, y, C.grassD);
    t.set(x, y - 1, C.grassL);
  }
}

function blob(t, cx, cy, rx, ry, dark, mid, light, seed) {
  t.fill((x, y) => {
    const dx = (x + 0.5 - cx) / rx;
    const dy = (y + 0.5 - cy) / ry;
    const d = dx * dx + dy * dy;
    if (d > 1) return null;
    if (d > 0.72) return dark;
    const lit = dx + dy < -0.5 ? light : mid;
    return hash(x, y, seed) < 0.12 ? dark : lit;
  });
}

const TILES = [];
function tile(index, draw) {
  TILES.push([index, draw]);
}

tile(0, (t) => grass(t, 1));
tile(1, (t) => {
  grass(t, 2);
  [[3, 4, C.flowerY], [11, 3, C.flowerP], [7, 9, C.white], [12, 12, C.flowerY], [3, 12, C.flowerP]].forEach(([x, y, c]) => {
    t.set(x, y, c);
    t.set(x - 1, y, c);
    t.set(x + 1, y, c);
    t.set(x, y - 1, c);
    t.set(x, y + 1, c);
    t.set(x, y, C.flowerY === c ? C.flowerP : C.flowerY);
  });
});
tile(2, (t) => t.fill((x, y) => {
  const r = hash(x, y, 3);
  return r < 0.08 ? C.pathD : r < 0.14 ? C.pathL : C.path;
}));
tile(3, (t) => t.fill((x, y) => {
  // cobblestones: 8x8 stones, every other row shifted
  const sx = (x + ((y >> 3) & 1) * 4) & 7;
  const sy = y & 7;
  if (sx === 0 || sy === 0) return C.mortar;
  return sx === 1 || sy === 1 ? C.cobL : C.cob;
}));
tile(4, (t) => {
  grass(t, 4);
  for (let y = 11; y < 16; y++) for (let x = 6; x < 10; x++) t.set(x, y, x === 6 || x === 9 ? C.trunkD : C.trunk);
  blob(t, 8, 6.5, 7.5, 6.5, C.leafD, C.leaf, C.leafL, 4);
});
tile(5, (t) => {
  grass(t, 5);
  for (let y = 12; y < 16; y++) for (let x = 6; x < 10; x++) t.set(x, y, x === 6 ? C.trunkD : C.trunk);
  blob(t, 8, 6, 7.5, 6.5, C.fleafD, C.fleaf, C.fleafL, 5);
  blob(t, 8, 4, 5, 3.5, C.fleafD, C.fleafL, C.leafL, 6);
});
tile(6, (t) => {
  grass(t, 6);
  blob(t, 8, 10, 7, 5.5, C.leafD, C.leaf, C.leafL, 7);
});
function water(t, phase) {
  t.fill((x, y) => {
    const wave = (x + phase * 4 + (y >> 2) * 3) % 16;
    if ((y & 3) === 1 && wave < 3) return C.waterH;
    if ((y & 3) === 2 && wave < 5) return C.waterL;
    return hash(x, y, 8) < 0.06 ? C.waterD : C.water;
  });
}
tile(8, (t) => water(t, 0));
tile(9, (t) => water(t, 1));
tile(10, (t) => t.fill((x, y) => {
  // bridge planks (walk east-west): vertical boards, rails at top and bottom
  if (y < 2 || y > 13) return y === 0 || y === 15 ? C.plankD : C.plankL;
  if ((x & 3) === 0) return C.plankD;
  return hash(x, y, 10) < 0.1 ? C.plankL : C.plank;
}));
function rock(t, seed) {
  t.fill((x, y) => {
    const r = hash(x >> 1, y >> 1, seed);
    if (y > 13) return C.rockD;
    return r < 0.15 ? C.rockD : r < 0.35 ? C.rockL : C.rock;
  });
  [[3, 2, 5, 6], [10, 4, 12, 9], [6, 9, 8, 12]].forEach(([x0, y0, x1, y1]) => {
    for (let i = 0; i <= y1 - y0; i++) t.set(x0 + Math.round(((x1 - x0) * i) / (y1 - y0)), y0 + i, C.crack);
  });
}
tile(11, (t) => rock(t, 11));
tile(12, (t) => {
  rock(t, 12);
  // dark arch: the mine entrance
  t.fill((x, y) => {
    const dx = (x + 0.5 - 8) / 5.5;
    const dy = (y + 0.5 - 16) / 13;
    return dx * dx + dy * dy <= 1 ? C.black : null;
  });
});
tile(13, (t) => {
  t.fill(() => C.path);
  // iron gate across the path
  t.fill((x, y) => {
    if (y < 2 || y > 14) return null;
    if (y === 2 || y === 8) return C.ironL;
    if ((x & 3) === 1) return C.iron;
    if ((x & 3) === 2) return C.outline;
    return null;
  });
  t.set(7, 9, C.gold);
  t.set(8, 9, C.gold);
  t.set(7, 10, C.goldD);
  t.set(8, 10, C.goldD);
});
tile(14, (t) => {
  grass(t, 14);
  for (let y = 9; y < 16; y++) {
    t.set(7, y, C.trunkD);
    t.set(8, y, C.trunk);
  }
  t.fill((x, y) => {
    if (x < 2 || x > 13 || y < 2 || y > 9) return null;
    if (x === 2 || x === 13 || y === 2 || y === 9) return C.plankD;
    return y === 4 || y === 7 ? (x > 3 && x < 12 ? C.trunkD : C.plank) : C.plank;
  });
});
tile(15, (t) => {
  grass(t, 15);
  t.fill((x, y) => {
    const dx = (x + 0.5 - 8) / 7;
    const dy = (y + 0.5 - 9) / 6;
    const d = dx * dx + dy * dy;
    if (d > 1) return null;
    if (d > 0.45) return hash(x >> 1, y, 15) < 0.3 ? C.rockL : d > 0.85 ? C.rockD : C.cob;
    return d < 0.2 ? C.waterD : hex('#162a50');
  });
});
tile(16, (t) => t.fill((x, y) => {
  // roof tiles: rows of shingles
  const row = y >> 2;
  const sx = (x + (row & 1) * 2) & 3;
  if ((y & 3) === 3) return C.roofD;
  if (sx === 0) return C.roofD;
  return (y & 3) === 0 ? C.roofL : C.roof;
}));
function wall(t) {
  t.fill((x, y) => {
    if (y === 0 || y === 15) return C.trunk;
    if (x === 0 || x === 15) return C.trunkD;
    return hash(x, y, 17) < 0.08 ? C.plasterD : C.plaster;
  });
}
tile(17, wall);
tile(18, (t) => {
  wall(t);
  t.fill((x, y) => {
    if (x < 3 || x > 12 || y < 3 || y > 11) return null;
    if (x === 3 || x === 12 || y === 3 || y === 11 || x === 7 || x === 8 || y === 7) return C.trunk;
    return x + y < 13 ? C.glassL : C.glass;
  });
});
tile(19, (t) => {
  wall(t);
  t.fill((x, y) => {
    if (x < 3 || x > 12 || y < 2) return null;
    if (x === 3 || x === 12 || y === 2) return C.doorD;
    return (x & 3) === 3 ? C.doorD : C.door;
  });
  t.set(10, 9, C.gold);
});
tile(20, (t) => {
  grass(t, 20);
  t.fill((x, y) => {
    const post = x === 1 || x === 2 || x === 13 || x === 14;
    if (post && y >= 3 && y <= 14) return x === 1 || x === 13 ? C.plank : C.plankD;
    if ((y === 5 || y === 6 || y === 10 || y === 11) && !post) return y === 5 || y === 10 ? C.plankL : C.plankD;
    return null;
  });
});
tile(21, (t) => t.fill((x, y) => {
  const r = hash(x, y, 21);
  return r < 0.1 ? C.cfloorD : r < 0.18 ? C.cfloorL : C.cfloor;
}));
function cwall(t, seed) {
  t.fill((x, y) => {
    const r = hash(x >> 2, (y + ((x >> 2) & 1) * 2) >> 2, seed);
    const edge = (x & 3) === 0 || ((y + ((x >> 2) & 1) * 2) & 3) === 0;
    if (edge) return C.cwallD;
    return r < 0.4 ? C.cwallL : C.cwall;
  });
}
tile(22, (t) => cwall(t, 22));
tile(23, (t) => {
  t.fill((x, y) => {
    // stairs up to the daylight
    if (y < 4) return C.stair;
    const step = (y - 4) >> 2;
    return (y & 3) === 0 ? C.stairD : [C.stair, C.cfloorL, C.cfloor][Math.min(2, step)];
  });
});
tile(24, (t) => {
  cwall(t, 24);
  const gem = [[7, 4], [6, 5], [7, 5], [8, 5], [6, 6], [7, 6], [8, 6], [6, 7], [7, 7], [8, 7], [7, 8], [10, 8], [10, 9], [9, 9], [11, 9], [10, 10]];
  gem.forEach(([x, y], i) => t.set(x, y, i % 3 === 0 ? hex('#d0f8ff') : hex('#7ae0f0')));
});

// ---- characters -----------------------------------------------------------------------------
// Upper body (rows 0-12) per view, legs (rows 13-15) per view and frame.
// o outline, h hair, s skin, e eye, t tunic, w belt, p trousers, b boots
const FRONT = [
  '................',
  '....oooooooo....',
  '...ohhhhhhhho...',
  '..ohhhhhhhhhho..',
  '..ohhhhhhhhhho..',
  '..ohssssssssho..',
  '..ohsessssesho..',
  '..oossssssssoo..',
  '...otttttttto...',
  '..osttttttttso..',
  '..oswwwwwwwwso..',
  '...otttttttto...',
  '...oppppppppo...',
];
const BACK = FRONT.map((l, y) => (y >= 5 && y <= 7 ? ['..ohhhhhhhhhho..', '..ohhhhhhhhhho..', '..oohhhhhhhhoo..'][y - 5] : l));
const SIDE = [
  '................',
  '....oooooooo....',
  '...ohhhhhhhho...',
  '..ohhhhhhhhhho..',
  '..ohhhhhhhhhho..',
  '..ossssshhhhho..',
  '..osesssshhhho..',
  '..oossssssshoo..',
  '...otttttttto...',
  '...otttsstttto..',
  '...owwwwwwwwo...',
  '...otttttttto...',
  '...oppppppppo...',
];
const LEGS = {
  front: [
    ['....oppo.oppo...', '....obbo.obbo...', '....oooo.oooo...'],
    ['....oppo.oppo...', '....obbo.oooo...', '....oooo........'],
    ['....oppo.oppo...', '....oooo.obbo...', '.........oooo...'],
  ],
  side: [
    ['.....oppppo.....', '.....obbbbo.....', '.....oooooo.....'],
    ['....oppo.oppo...', '...obbo...obbo..', '...ooo.....ooo..'],
    ['.....oppppo.....', '......obbo......', '......oooo......'],
  ],
};
// long robe instead of trousers (the elder)
const ROBE = {
  front: [['...otttttttto...', '...otttttttto...', '...oooooooooo...']],
  side: [['...otttttttto...', '...otttttttto...', '...oooooooooo...']],
};

function character(sheet, col, row, look, view, frame) {
  const t = cell(sheet, col, row);
  const key = {
    o: C.outline, h: hex(look.hair), s: C.skin, e: C.eye, t: hex(look.tunic), w: hex(look.belt),
    p: hex(look.trousers), b: hex(look.boots),
  };
  const mirror = view === 'right';
  const upper = view === 'down' ? FRONT : view === 'up' ? BACK : SIDE;
  const legsSet = (look.robe ? ROBE : LEGS)[view === 'down' || view === 'up' ? 'front' : 'side'];
  const legs = legsSet[Math.min(frame, legsSet.length - 1)];
  t.art([...upper, ...legs], key, 0, 0, mirror);
  if (look.beard && view !== 'up') {
    const beard = view === 'down'
      ? ['..oohhhhhhhhoo..', '...ohhhhhhhho...', '....ohhhhhho....']
      : ['..oohhhhhhhhoo..', '...ohhhhhhho....', '....ohhhhho.....'];
    const rows = new Array(16).fill('................');
    rows[7] = beard[0];
    rows[8] = beard[1];
    rows[9] = beard[2];
    t.art(rows, key, 0, 0, mirror);
  }
  if (look.longHair) {
    const rows = new Array(16).fill('................');
    if (view === 'up') {
      rows[8] = '...ohhhhhhhho...';
      rows[9] = '...ohhhhhhhho...';
      rows[10] = '....ohhhhhho....';
    } else if (view === 'down') {
      rows[8] = '..oh........ho..';
      rows[9] = '..oh........ho..';
    } else {
      rows[8] = '.......ohhhho...';
      rows[9] = '........ohhho...';
    }
    t.art(rows, key, 0, 0, mirror);
  }
  if (look.helmet && view !== 'up') {
    // miner's lamp
    const rows = new Array(16).fill('................');
    rows[2] = view === 'down' ? '.......oo.......' : '...oo...........';
    rows[3] = view === 'down' ? '......oyyo......' : '..oyyo..........';
    t.art(rows, { o: C.outline, y: hex('#fff6a0') }, 0, 0, mirror);
  }
}

const LOOKS = {
  hero: { hair: '#7a4a24', tunic: '#3aa04a', belt: '#6a4424', trousers: '#5a5470', boots: '#6a4424' },
  elder: { hair: '#e8e8e8', tunic: '#6a4aa0', belt: '#e0c040', trousers: '#6a4aa0', boots: '#4a3470', beard: true, robe: true },
  mira: { hair: '#e07a30', tunic: '#c84a5a', belt: '#7a2a34', trousers: '#c84a5a', boots: '#6a4424', longHair: true, robe: true },
  pip: { hair: '#f0d050', tunic: '#4a7ae0', belt: '#2a4aa0', trousers: '#6a4424', boots: '#4a2e18' },
  miner: { hair: '#e0b030', tunic: '#7a7a8a', belt: '#4a4450', trousers: '#4a4a5a', boots: '#3a2a1a', helmet: true },
};
const VIEWS = ['down', 'up', 'left', 'right'];

// ---- objects --------------------------------------------------------------------------------
function slime(t, frame, hurt) {
  const rx = frame ? 7 : 6;
  const ry = frame ? 5 : 6;
  const cy = 16 - ry - 1;
  t.fill((x, y) => {
    const dx = (x + 0.5 - 8) / rx;
    const dy = (y + 0.5 - cy) / ry;
    const d = dx * dx + (dy < 0 ? dy * dy : dy * dy * 2.2);
    if (d > 1 || y > 15) return null;
    if (hurt) return d > 0.7 ? hex('#c0c0c0') : C.white;
    if (d > 0.7) return hex('#1e5a3a');
    if (dx < -0.2 && dy < -0.3) return hex('#9af0b0');
    return hex('#4ac070');
  });
  if (!hurt) {
    const ey = cy - 1;
    [[5, ey], [10, ey]].forEach(([x, y]) => {
      t.set(x, y, C.outline);
      t.set(x, y + 1, C.outline);
    });
  }
}

function chest(t, open) {
  const wood = hex('#a06030');
  const woodD = hex('#6a3a1a');
  t.fill((x, y) => {
    if (x < 1 || x > 14) return null;
    if (open) {
      if (y < 2 || y > 15) return null;
      if (y < 7) return y === 2 || x === 1 || x === 14 ? woodD : y === 6 ? C.black : wood; // lid, flipped up
      if (y === 7 || y === 15 || x === 1 || x === 14) return C.outline;
      if (y === 8) return C.black;
      return (y === 11 ? C.gold : wood);
    }
    if (y < 4 || y > 15) return null;
    if (y === 4 || y === 15 || x === 1 || x === 14) return C.outline;
    if (y === 8) return woodD;
    if (x === 4 || x === 11) return C.goldD;
    return y < 8 ? hex('#b87038') : wood;
  });
  if (!open) {
    t.set(7, 8, C.gold);
    t.set(8, 8, C.gold);
    t.set(7, 9, C.goldD);
    t.set(8, 9, C.goldD);
  }
}

function crystal(t, color) {
  const [dark, mid, light] = color.map(hex);
  const rows = [
    '................',
    '.......oo.......',
    '......olmo......',
    '.....ollmmo.....',
    '....ollmmmdo....',
    '...ollmmmmddo...',
    '...olmmmmmmdo...',
    '...olmmmmmmdo...',
    '...olmmmmmmdo...',
    '...ollmmmmddo...',
    '....olmmmmdo....',
    '.....olmmdo.....',
    '......omdo......',
    '.......oo.......',
    '................',
    '................',
  ];
  t.art(rows, { o: C.outline, l: light, m: mid, d: dark });
  t.set(6, 4, C.white);
  t.set(5, 6, C.white);
}

const SPRITES = [];
function sprite(col, row, draw) {
  SPRITES.push([col, row, draw]);
}

// rows 0-1: hero, 4 views x 4 frames (stand, walk A, walk B, attack = stand)
VIEWS.forEach((view, v) => {
  for (let f = 0; f < 4; f++) {
    const col = (v & 1) * 4 + f;
    const row = v >> 1;
    sprite(col, row, (sheet) => character(sheet, col, row, LOOKS.hero, view, f === 3 ? 1 : f));
  }
});
// rows 2-3: villagers, 4 views each (elder, mira | pip, miner)
['elder', 'mira', 'pip', 'miner'].forEach((who, n) => {
  VIEWS.forEach((view, v) => {
    const col = (n & 1) * 4 + v;
    const row = 2 + (n >> 1);
    sprite(col, row, (sheet) => character(sheet, col, row, LOOKS[who], view, 0));
  });
});
// row 4: slime (2 frames + hurt), poof, chest closed/open, key, heart
sprite(0, 4, (s) => slime(cell(s, 0, 4), 0, false));
sprite(1, 4, (s) => slime(cell(s, 1, 4), 1, false));
sprite(2, 4, (s) => slime(cell(s, 2, 4), 0, true));
sprite(3, 4, (s) => {
  const t = cell(s, 3, 4);
  [[8, 8, 6], [4, 10, 3.5], [12, 10, 3.5], [8, 5, 3]].forEach(([cx, cy, r]) => t.fill((x, y) => {
    const d = Math.hypot(x + 0.5 - cx, y + 0.5 - cy);
    return d <= r ? (d > r - 1.2 ? hex('#b0b0b8') : C.white) : null;
  }));
});
sprite(4, 4, (s) => chest(cell(s, 4, 4), false));
sprite(5, 4, (s) => chest(cell(s, 5, 4), true));
sprite(6, 4, (s) => cell(s, 6, 4).art([
  '................',
  '................',
  '...oooo.........',
  '..oggggo........',
  '.oggoogyo.......',
  '.ogo..ogyo......',
  '.ogo..ogyo......',
  '.oggoogyoooooooo',
  '..oggggggggggggo',
  '...oooooggooggoo',
  '........oggooggo',
  '.........oo..oo.',
  '................',
  '................',
  '................',
  '................',
], { o: C.outline, g: C.gold, y: C.goldL }));
const HEART = [
  '................',
  '................',
  '...ooo...ooo....',
  '..orrro.orrro...',
  '.orwrrrorrrrro..',
  '.orwrrrrrrrrro..',
  '.orrrrrrrrrrro..',
  '..orrrrrrrrro...',
  '...orrrrrrro....',
  '....orrrrro.....',
  '.....orrro......',
  '......oro.......',
  '.......o........',
  '................',
  '................',
  '................',
];
sprite(7, 4, (s) => cell(s, 7, 4).art(HEART, { o: C.outline, r: hex('#e83a4a'), w: hex('#ffb0b8') }));
// row 5: crystals red/green/blue, empty heart, sword in 4 directions
sprite(0, 5, (s) => crystal(cell(s, 0, 5), ['#a01e30', '#e83a50', '#ff9aa8']));
sprite(1, 5, (s) => crystal(cell(s, 1, 5), ['#1e7a3a', '#3ad070', '#a8f8c0']));
sprite(2, 5, (s) => crystal(cell(s, 2, 5), ['#1e3aa0', '#4a7ae8', '#b0c8ff']));
sprite(3, 5, (s) => cell(s, 3, 5).art(HEART, { o: C.outline, r: hex('#3a3448'), w: hex('#4e4860') }));
const BLADE = { o: C.outline, b: hex('#e8eef8'), g: hex('#9aa4b8'), h: C.gold, d: hex('#6a4424') };
const SWORD_DOWN = [
  '......oddo......',
  '....ohhhhhho....',
  '......obgo......',
  '......obgo......',
  '......obgo......',
  '......obgo......',
  '......obgo......',
  '......obgo......',
  '......obgo......',
  '......obgo......',
  '.......oo.......',
  '................',
  '................',
  '................',
  '................',
  '................',
];
sprite(4, 5, (s) => cell(s, 4, 5).art(SWORD_DOWN, BLADE));
sprite(5, 5, (s) => cell(s, 5, 5).art([...SWORD_DOWN].reverse(), BLADE));
const SWORD_SIDE = SWORD_DOWN.map((_, y) => SWORD_DOWN.map((l) => l[y]).join(''));
// SWORD_SIDE points right (hilt on the left); left = mirrored
sprite(6, 5, (s) => cell(s, 6, 5).art(SWORD_SIDE, BLADE, 0, 0, true));
sprite(7, 5, (s) => cell(s, 7, 5).art(SWORD_SIDE, BLADE));

// ---- output ---------------------------------------------------------------------------------
const out = path.resolve(process.argv[2] || '.');
fs.mkdirSync(out, { recursive: true });

const tiles = new Canvas(128, 128);
for (const [index, draw] of TILES) draw(cell(tiles, index & 7, index >> 3));
fs.writeFileSync(path.join(out, 'tiles.png'), tiles.png());

const sprites = new Canvas(128, 128); // transparent background
for (const [, , draw] of SPRITES) draw(sprites);
fs.writeFileSync(path.join(out, 'sprites.png'), sprites.png());

const icon = new Canvas(16, 16);
icon.px.fill(0);
crystal(cell(icon, 0, 0), ['#1e3aa0', '#4a7ae8', '#b0c8ff']);
fs.writeFileSync(path.join(out, 'icon.png'), icon.png());

console.log(`tiles.png, sprites.png, icon.png → ${out}`);
