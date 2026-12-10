// Generates the pixel art of the "Puzzle (2D)" template LICHTWEG (all original, drawn in code):
//   pieces.png  192x128  8 bpp, 24x24 cells: floor, wall, chasm, cursor, crystal, mirrors, beam
//                        splitters, prism, colour filter, lamps in four directions, light glow,
//                        HUD digits and symbols
//   logo.png    256x48   4 bpp, title lettering
//   icon.png    16x16    4 bpp, memory card icon
//   node tools/gen-assets/puzzle-art.js <assets-dir>
// The layout must match the A_* numbers in the template's main.c. White and grey parts (crystal,
// lens, filter glass, glow) are tinted in the game with the sprite colour.
'use strict';
const fs = require('fs');
const path = require('path');
const { hex, mix, Canvas, hash, region } = require('./pixel');

const C = {
  outline: hex('#0e0c1a'),
  slab: hex('#2c3350'), slabL: hex('#3a4364'), slabH: hex('#4c5880'), slabD: hex('#20263c'), joint: hex('#151a2c'),
  wall: hex('#3a3050'), wallL: hex('#4e4268'), wallH: hex('#62567e'), wallD: hex('#28203a'), wallDD: hex('#1a1428'),
  brass: hex('#c08c38'), brassL: hex('#e8c060'), brassH: hex('#fff0a8'), brassD: hex('#7a5624'), brassDD: hex('#4a3418'),
  iron: hex('#4a4a5e'), ironL: hex('#7c7c94'), ironD: hex('#2a2a38'),
  silver: hex('#c8d2e6'), silverL: hex('#ffffff'), silverD: hex('#8890a8'), back: hex('#3a3e50'),
  glass: hex('#9cc4ec'), glassL: hex('#e0f4ff'), glassD: hex('#5a80b0'),
  space: hex('#05071a'), space2: hex('#0a0e28'), star: hex('#8890c0'), starL: hex('#d0d8ff'),
  rock: hex('#1c1e30'), rockL: hex('#2c3048'),
};
const grey = (v) => [v, v, v, 255];

// ---- tiles and pieces -----------------------------------------------------------------------
function floor(t, variant) {
  t.fill((x, y) => {
    const n = hash(x, y, 11 + variant);
    let c = n < 0.18 ? C.slabD : n > 0.9 ? C.slabL : C.slab;
    if (x === 0 || y === 0) c = C.slabH;
    if (x === 1 || y === 1) c = n < 0.5 ? C.slabL : c;
    if (x === 23 || y === 23) c = C.joint;
    if (x === 22 || y === 22) c = C.slabD;
    return c;
  });
  if (variant === 1) {   // a fine crack
    [[6, 9], [7, 10], [8, 10], [9, 11], [10, 12], [11, 12], [12, 13], [12, 14]].forEach(([x, y]) => t.set(x, y, C.joint));
  }
  // small engraved star in the middle of every slab
  t.set(11, 11, C.slabD);
  t.set(12, 12, C.slabD);
  t.set(11, 12, C.slabL);
  t.set(12, 11, C.slabL);
}

function wall(t) {
  t.fill((x, y) => {
    const n = hash(x, y, 21);
    if (y < 17) {            // top face: a carved panel with a bevel
      if (y === 0 || x === 0) return C.wallH;
      if (x === 23) return C.wallD;
      if (y === 3 && x >= 3 && x <= 20) return C.wallD;
      if (x === 3 && y >= 3 && y <= 14) return C.wallD;
      if (y === 14 && x >= 3 && x <= 20) return C.wallH;
      if (x === 20 && y >= 3 && y <= 14) return C.wallH;
      if (x > 3 && x < 20 && y > 3 && y < 14) return n < 0.06 ? C.wallD : C.wall;
      return n < 0.05 ? C.wallD : n > 0.96 ? C.wallH : C.wallL;
    }
    if (y === 17) return C.brassL;   // brass band
    if (y === 18) return C.brass;
    if (y === 19) return C.brassD;
    return y === 23 ? C.wallDD : n < 0.3 ? C.wallDD : C.wallD;   // front face
  });
  // rivets on the band
  [4, 12, 20].forEach((x) => t.set(x, 18, C.brassH));
}

function chasm(t) {
  t.fill((x, y) => {
    const n = hash(x, y, 31);
    if (n > 0.985) return C.starL;
    if (n > 0.965) return C.star;
    return hash(x >> 2, y >> 2, 32) > 0.5 ? C.space : C.space2;
  });
}

function lip(t) {   // edge of the floor above a chasm (drawn over the chasm)
  for (let x = 0; x < 24; x++) {
    const d = 3 + Math.floor(hash(x, 0, 41) * 3);
    for (let y = 0; y < d; y++) t.set(x, y, y === 0 ? C.rockL : C.rock);
  }
}

function cursor(t) {
  const W = grey(250);
  const arms = [[0, 0, 1, 1], [23, 0, -1, 1], [0, 23, 1, -1], [23, 23, -1, -1]];
  for (const [x0, y0, sx, sy] of arms) {
    for (let i = 0; i < 7; i++) {
      for (let k = 0; k < 2; k++) {
        t.set(x0 + sx * i, y0 + sy * k, W);
        t.set(x0 + sx * k, y0 + sy * i, W);
      }
    }
  }
}

function crystal(t) {
  // three hexagonal prisms with pointed tops, grey shading (tinted in the game)
  const prism = (cx, top, bottom, hw) => {
    t.poly([[cx - hw, top + hw], [cx, top], [cx + hw, top + hw], [cx + hw, bottom], [cx, bottom + 2], [cx - hw, bottom]], (x, y) => {
      const dx = x + 0.5 - cx;
      const upper = y < top + hw - Math.abs(dx) * 0.2;
      if (dx < -hw * 0.35) return upper ? grey(200) : grey(150);
      if (dx > hw * 0.35) return upper ? grey(120) : grey(90);
      return upper ? grey(255) : grey(205);
    });
  };
  prism(7, 9, 19, 3);
  prism(17, 8, 19, 3);
  prism(12, 2, 20, 4);
  // sparkle lines
  t.set(11, 6, grey(255));
  t.set(11, 7, grey(255));
  t.set(10, 12, grey(240));
  t.outline(grey(28));
}

function plinth(t) {   // dark base under the crystal (not tinted)
  t.ell(12, 20, 9, 3.5, (x, y, dx, dy) => (dy < -0.2 ? C.ironL : dy < 0.4 ? C.iron : C.ironD));
  t.outline(C.outline);
}

function basePlate(t, ring, mid, dark) {
  t.disc(12, 12, 10, (x, y, dx, dy) => (dx + dy < -0.6 ? ring : dx + dy > 0.7 ? dark : mid));
  t.disc(12, 12, 7.5, (x, y, dx, dy) => (dx + dy < -0.5 ? dark : mid));
}

function mirrorPiece(t, back) {   // back = 0: "/", 1: "\"
  basePlate(t, C.brassL, C.brass, C.brassD);
  const pts = back ? [[5, 5], [18, 18]] : [[5, 18], [18, 5]];
  const [[x0, y0], [x1, y1]] = pts;
  // shadow, back plate, silver face, highlight
  t.line(x0 + 1, y0 + 2, x1 + 1, y1 + 2, C.brassDD, 3);
  t.line(x0, y0 + 1, x1, y1 + 1, C.back, 3);
  t.line(x0, y0, x1, y1, C.silver, 3);
  t.line(x0 + (back ? 1 : -1) * 0.7, y0 - 0.7, x1 + (back ? 1 : -1) * 0.7, y1 - 0.7, C.silverL, 1);
  // end posts
  t.disc(x0, y0, 1.6, C.brassH);
  t.disc(x1, y1, 1.6, C.brassH);
  t.outline(C.outline);
}

function splitterPiece(t, back) {
  basePlate(t, C.ironL, C.iron, C.ironD);
  const [[x0, y0], [x1, y1]] = back ? [[5, 5], [18, 18]] : [[5, 18], [18, 5]];
  t.line(x0, y0 + 1, x1, y1 + 1, C.glassD, 3);
  t.line(x0, y0, x1, y1, C.glass, 3);
  // half-silvered: dots along the pane
  for (let i = 1; i < 12; i += 2) {
    const k = i / 12;
    t.set(x0 + (x1 - x0) * k, y0 + (y1 - y0) * k, C.glassL);
  }
  t.disc(x0, y0, 1.6, C.silverL);
  t.disc(x1, y1, 1.6, C.silverL);
  t.outline(C.outline);
}

function prismPiece(t) {
  basePlate(t, C.brassL, C.brass, C.brassD);
  t.poly([[12, 3], [21, 19], [3, 19]], (x, y) => {
    const side = x + 0.5 - 12;
    if (y > 16) return C.glassD;
    return side < -2 ? C.glassL : side > 2 ? C.glass : hex('#c8e8f8');
  });
  t.line(12, 3, 3, 19, C.silverL);
  // rainbow glint at the right corner
  t.set(19, 17, hex('#ff7060'));
  t.set(20, 18, hex('#70ff80'));
  t.set(21, 19, hex('#7090ff'));
  t.outline(C.outline);
}

function filterFrame(t) {
  t.rect(3, 3, 18, 18, C.brass);
  t.rect(3, 3, 18, 1, C.brassL);
  t.rect(3, 3, 1, 18, C.brassL);
  t.rect(3, 20, 18, 1, C.brassD);
  t.rect(20, 3, 1, 18, C.brassD);
  t.rect(6, 6, 12, 12, null);
  for (let y = 6; y < 18; y++) for (let x = 6; x < 18; x++) t.set(x, y, [0, 0, 0, 0]);
  [[4, 4], [19, 4], [4, 19], [19, 19]].forEach(([x, y]) => t.set(x, y, C.brassH));
  t.outline(C.outline);
}

function filterGlass(t) {   // white pane, tinted and drawn half transparent
  for (let y = 6; y < 18; y++) for (let x = 6; x < 18; x++) {
    const streak = (x + y) % 7 === 0 || (x + y) % 7 === 1;
    t.set(x, y, streak ? grey(255) : grey(200));
  }
}

function rivets(t) {   // marks fixed pieces
  for (const [x, y] of [[2, 2], [21, 2], [2, 21], [21, 21]]) {
    t.rect(x - 1, y - 1, 3, 3, C.ironD);
    t.set(x - 1, y - 1, C.ironL);
  }
}

function lampRight(t) {
  // mount
  t.rect(5, 15, 6, 5, C.ironD);
  t.rect(4, 19, 8, 2, C.iron);
  // body
  t.rect(3, 7, 12, 10, C.brass);
  t.rect(3, 7, 12, 2, C.brassL);
  t.rect(3, 15, 12, 2, C.brassD);
  t.rect(3, 9, 1, 6, C.brassD);
  [6, 10].forEach((x) => t.rect(x, 7, 1, 10, C.brassD));
  // front ring
  t.rect(15, 5, 4, 14, C.brassL);
  t.rect(15, 5, 4, 2, C.brassH);
  t.rect(15, 17, 4, 2, C.brassD);
  // lens (dark glass, lit in the game by the lens sprite)
  t.rect(19, 7, 2, 10, C.glassD);
  t.outline(C.outline);
}

function rotate(cv, sx, sy, dx, dy, size, turns) {
  for (let y = 0; y < size; y++) for (let x = 0; x < size; x++) {
    let u = x;
    let v = y;
    for (let k = 0; k < turns; k++) [u, v] = [v, size - 1 - u];   // one quarter turn clockwise
    const c = cv.get(sx + u, sy + v);
    cv.set(dx + x, dy + y, c || [0, 0, 0, 0]);
  }
}

function lens(t) {   // 8x8, white centre
  t.ell(4, 4, 3.6, 3.6, (x, y, dx, dy) => grey(Math.round(255 - (dx * dx + dy * dy) * 110)));
}

function glow(t, size) {   // soft round light, black = adds nothing
  const r = size / 2;
  for (let y = 0; y < size; y++) for (let x = 0; x < size; x++) {
    const d = Math.hypot(x + 0.5 - r, y + 0.5 - r) / r;
    if (d >= 1) continue;
    const v = Math.round(Math.pow(1 - d, 2) * 31) * 8;
    if (v > 0) t.set(x, y, grey(Math.min(255, v)));
  }
}

// ---- HUD symbols ----------------------------------------------------------------------------
const DIGITS = [
  ['###', '#.#', '#.#', '#.#', '###'], ['.#.', '##.', '.#.', '.#.', '###'], ['###', '..#', '###', '#..', '###'],
  ['###', '..#', '.##', '..#', '###'], ['#.#', '#.#', '###', '..#', '..#'], ['###', '#..', '###', '..#', '###'],
  ['###', '#..', '###', '#.#', '###'], ['###', '..#', '.#.', '.#.', '.#.'], ['###', '#.#', '###', '#.#', '###'],
  ['###', '#.#', '###', '..#', '###'], ['...', '#.#', '.#.', '#.#', '...'],
];

function digit(t, g) {   // 8x12 cell, 3x5 font scaled 2x with outline
  g.forEach((row, y) => [...row].forEach((c, x) => {
    if (c === '#') t.rect(1 + x * 2, 1 + y * 2, 2, 2, y < 2 ? hex('#ffffff') : hex('#d8e4ff'));
  }));
  t.outline(C.outline);
}

function check(t) {
  t.line(2, 6, 5, 9, hex('#70f090'), 2);
  t.line(5, 9, 10, 3, hex('#70f090'), 2);
  t.outline(C.outline);
}

function crown(t) {
  t.poly([[1, 9], [1, 3], [4, 6], [6, 1], [8, 6], [11, 3], [11, 9]], (x, y) => (y < 5 ? C.brassH : C.brassL));
  t.rect(1, 9, 11, 2, C.brass);
  t.outline(C.outline);
}

function lock(t) {
  t.rect(2, 5, 8, 6, C.iron);
  t.rect(2, 5, 8, 1, C.ironL);
  t.line(3.5, 5, 3.5, 2.5, C.ironL);
  t.line(8.5, 5, 8.5, 2.5, C.ironL);
  t.line(3.5, 2, 8.5, 2, C.ironL);
  t.set(6, 7, C.ironD);
  t.set(6, 8, C.ironD);
  t.outline(C.outline);
}

// ---- logo -----------------------------------------------------------------------------------
const GLYPHS = {
  L: ['#....', '#....', '#....', '#....', '#....', '#....', '#####'],
  I: ['###', '.#.', '.#.', '.#.', '.#.', '.#.', '###'],
  C: ['.####', '#....', '#....', '#....', '#....', '#....', '.####'],
  H: ['#...#', '#...#', '#...#', '#####', '#...#', '#...#', '#...#'],
  T: ['#####', '..#..', '..#..', '..#..', '..#..', '..#..', '..#..'],
  W: ['#...#', '#...#', '#...#', '#.#.#', '#.#.#', '##.##', '#...#'],
  E: ['#####', '#....', '#....', '####.', '#....', '#....', '#####'],
  G: ['.####', '#....', '#....', '#.###', '#...#', '#...#', '.###.'],
};

function logo(t) {
  const S = 4;
  const word = 'LICHTWEG';
  const shades = [hex('#ffffff'), hex('#c8f0ff'), hex('#88c8f8'), hex('#6c84e8'), hex('#8a5ad8')];
  const shadow = hex('#1c1240');
  let total = 0;
  for (const ch of word) total += GLYPHS[ch][0].length * S + S;
  total -= S;
  let x0 = Math.floor((256 - total) / 2);
  const y0 = 10;
  const cells = [];
  for (const ch of word) {
    const g = GLYPHS[ch];
    g.forEach((row, gy) => [...row].forEach((c, gx) => c === '#' && cells.push([x0 + gx * S, y0 + gy * S])));
    x0 += g[0].length * S + S;
  }
  cells.forEach(([x, y]) => t.rect(x + 3, y + 3, S, S, shadow));
  cells.forEach(([x, y]) => {
    for (let j = 0; j < S; j++) t.rect(x, y + j, S, 1, shades[Math.min(4, Math.floor(((y - y0 + j) / (7 * S)) * 5))]);
  });
  t.outline(C.outline);
  // a thin light beam through the lettering, broken into three colours at the end
  const yb = y0 + 13;
  for (let x = 0; x < 256; x++) {
    if (t.get(x, yb)) continue;
    const c = x < 200 ? hex('#fff6d0') : null;
    if (c) t.set(x, yb, c);
  }
  [hex('#ff6050'), hex('#60ff80'), hex('#6090ff')].forEach((c, i) => {
    for (let x = 200; x < 256; x++) {
      const y = yb + Math.round(((x - 200) * (i - 1)) / 8);
      if (!t.get(x, y)) t.set(x, y, c);
    }
  });
}

function icon(t) {
  t.fill(() => hex('#0a0e28'));
  t.poly([[8, 1], [12, 5], [12, 12], [8, 15], [4, 12], [4, 5]], (x) => (x < 7 ? hex('#a8f0ff') : x > 8 ? hex('#4a8ad0') : hex('#e8ffff')));
  t.line(0, 8, 4, 8, hex('#fff6d0'));
  t.line(12, 8, 15, 5, hex('#ff6050'));
  t.line(12, 8, 15, 8, hex('#60ff80'));
  t.line(12, 8, 15, 11, hex('#6090ff'));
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

const atlas = new Canvas(192, 128);
const cell = (col, row) => region(atlas, col * 24, row * 24, 24, 24);
// row 0: floor, floor with crack, wall, chasm, chasm edge, cursor, crystal, crystal plinth
floor(cell(0, 0), 0);
floor(cell(1, 0), 1);
wall(cell(2, 0));
chasm(cell(3, 0));
lip(cell(4, 0));
cursor(cell(5, 0));
crystal(cell(6, 0));
plinth(cell(7, 0));
// row 1: mirror / \, splitter / \, prism, filter frame, filter glass, rivets
mirrorPiece(cell(0, 1), 0);
mirrorPiece(cell(1, 1), 1);
splitterPiece(cell(2, 1), 0);
splitterPiece(cell(3, 1), 1);
prismPiece(cell(4, 1));
filterFrame(cell(5, 1));
filterGlass(cell(6, 1));
rivets(cell(7, 1));
// row 2: lamp right, down, left, up; lens (8x8) at (96, 48)
lampRight(cell(0, 2));
rotate(atlas, 0, 48, 24, 48, 24, 1);
rotate(atlas, 0, 48, 48, 48, 24, 2);
rotate(atlas, 0, 48, 72, 48, 24, 3);
lens(region(atlas, 96, 48, 8, 8));
// row 3: glow 32x32 at (0, 72); digits 0-9 and x (8x12) from (32, 72); check, crown, lock (12x12)
glow(region(atlas, 0, 72, 32, 32), 32);
DIGITS.forEach((g, i) => digit(region(atlas, 32 + i * 8, 72, 8, 12), g));
check(region(atlas, 120, 72, 12, 12));
crown(region(atlas, 132, 72, 12, 12));
lock(region(atlas, 144, 72, 12, 12));
save('pieces.png', atlas, 255);

const logoCv = new Canvas(256, 48);
logo(region(logoCv, 0, 0, 256, 48));
save('logo.png', logoCv, 15);

const iconCv = new Canvas(16, 16);
icon(region(iconCv, 0, 0, 16, 16));
save('icon.png', iconCv, 15);
