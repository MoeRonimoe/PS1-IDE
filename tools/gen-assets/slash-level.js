// Levels of the hack'n'slash template MORGENGRAUEN: three parts of the town of Nebelfurt at night.
//   hafen.obj, altstadt.obj, domberg.obj   levels for the asset type "Level (OBJ mit Sektoren)": one
//                 object per sector (blocks of 8 x 8 tiles), 2 m tiles, every face textured from the
//                 atlas, moonlight, street lamps and lit windows baked into the vertex colours
//   stadt.png     256x256 texture atlas: eight 64x64 tiles and four tall 64x128 facades
//   levels.h      start, creatures, items, props, fountains, lamps, window lights, boss arena and
//                 exit of every level in PS1 coordinates (y down, 1 m = 100)
//   node tools/gen-assets/slash-level.js <assets-dir> [src-dir]
// Every map is a block of text (legend below) plus an optional height map; the generator prints the
// maps, checks that the exit can be reached from the start and that nothing stands inside a wall.
'use strict';
const fs = require('fs');
const path = require('path');
const { encodePng } = require('../../src/main/convert/png');

const [assetsDir, srcDir, debugJson] = process.argv.slice(2);
if (!assetsDir) {
  console.error('Aufruf: node tools/gen-assets/slash-level.js <assets-ordner> [src-ordner]');
  process.exit(1);
}

const TS = 2; // tile size in metres
const UNIT = 100; // PS1 units per metre (asset option "Skalierung", same as the figures)
const WATER = -1.1; // water surface below the streets

let seed = 1793;
const rnd = () => ((seed = (seed * 1103515245 + 12345) & 0x7fffffff) / 0x7fffffff);
const clamp = (v, lo, hi) => (v < lo ? lo : v > hi ? hi : v);
const lerp = (a, b, t) => a + (b - a) * t;

// ------------------------------------------------------------------------------------------
// texture atlas: slot (col, row) of 64x64; tall facades take two rows
// ------------------------------------------------------------------------------------------

const SLOTS = {
  cobble: [0, 0], mud: [0, 1], planks: [0, 2], grass: [0, 3],
  slabs: [1, 0], water: [1, 1], mauer: [1, 2], lager: [1, 3],
  fachwerk_u: [2, 0, 2], fachwerk_o: [2, 2, 2], stein_u: [3, 0, 2], stein_o: [3, 2, 2],
};

function hash(x, y, s) {
  let h = (x * 374761393 + y * 668265263 + s * 2147483647) | 0;
  h = Math.imul(h ^ (h >>> 13), 1274126177);
  return ((h ^ (h >>> 16)) >>> 0) / 4294967295;
}
/** tileable value noise, period p cells over w x h pixels */
function vnoise(x, y, p, s, w = 64, h = 64) {
  const fx = (x / w) * p;
  const fy = (y / h) * p;
  const x0 = Math.floor(fx);
  const y0 = Math.floor(fy);
  const tx = fx - x0;
  const ty = fy - y0;
  const sx = tx * tx * (3 - 2 * tx);
  const sy = ty * ty * (3 - 2 * ty);
  const g = (i, j) => hash(((i % p) + p) % p, ((j % p) + p) % p, s);
  return lerp(lerp(g(x0, y0), g(x0 + 1, y0), sx), lerp(g(x0, y0 + 1), g(x0 + 1, y0 + 1), sx), sy);
}
function fbm(x, y, s, oct = 4, p = 4, w = 64, h = 64) {
  let v = 0;
  let a = 0.5;
  let n = 0;
  for (let o = 0; o < oct; o++) {
    v += vnoise(x, y, p << o, s + o * 17, w, h) * a;
    n += a;
    a *= 0.5;
  }
  return v / n;
}
const mix = (c, d, t) => c.map((x, k) => lerp(x, d[k], t));
const shade = (c, f) => c.map((x) => x * f);

/** ashlar stone blocks (rows of 16 px, offset every other row) */
function ashlar(x, y, base, s, bw = 24, bh = 16) {
  const row = Math.floor(y / bh);
  const off = row % 2 ? bw / 2 : 0;
  const bx = Math.floor((x + off) / bw);
  const lx = (x + off) % bw;
  const ly = y % bh;
  const tint = 0.82 + hash(bx, row, s) * 0.28;
  let c = shade(base, tint * (0.8 + fbm(x, y, s + 1, 4, 4, 64, 128) * 0.4));
  const edge = Math.min(lx, bw - 1 - lx, ly, bh - 1 - ly);
  if (edge < 1) c = shade(base, 0.42);
  else if (edge < 2) c = shade(c, 0.8);
  else if (ly < 3) c = shade(c, 1.06);
  return c;
}

/** dark window with mullions; the game puts a warm glow in front of the lit ones */
function windowPx(x, y, x0, y0, w, h, arch) {
  const lx = x - x0;
  const ly = y - y0;
  if (lx < 0 || ly < 0 || lx >= w || ly >= h) return null;
  if (arch) {
    const r = w / 2;
    if (ly < r && Math.hypot(lx + 0.5 - r, ly + 0.5 - r) > r) return null;
  }
  if (lx < 2 || lx >= w - 2 || ly < 2 || ly >= h - 2) return [58, 42, 28]; // frame
  if (Math.abs(lx - w / 2 + 0.5) < 1 || Math.abs(ly - h / 2 + 0.5) < 1) return [52, 38, 26]; // mullions
  return mix([24, 30, 44], [46, 56, 72], (lx + ly) / (w + h) + fbm(x, y, 900) * 0.2);
}

const PAINT = {
  cobble(x, y) {
    let d1 = 99;
    let d2 = 99;
    let id = 0;
    for (let j = -1; j <= 5; j++) {
      for (let i = -1; i <= 5; i++) {
        const cx = i * 13 + hash((i + 5) % 5, (j + 5) % 5, 41) * 10;
        const cy = j * 13 + hash((i + 5) % 5, (j + 5) % 5, 42) * 10;
        for (const [ox, oy] of [[0, 0], [65, 0], [-65, 0], [0, 65], [0, -65]]) {
          const d = Math.hypot(x - cx - ox, y - cy - oy);
          if (d < d1) {
            d2 = d1;
            d1 = d;
            id = (i + 5) * 7 + j;
          } else if (d < d2) d2 = d;
        }
      }
    }
    let c = shade([104, 100, 98], 0.72 + hash(id, 1, 43) * 0.36);
    c = shade(c, 1.12 - d1 / 20);
    if (d2 - d1 < 1.6) c = shade([46, 44, 40], 0.9 + fbm(x, y, 44) * 0.2);
    if (fbm(x, y, 45, 3, 2) > 0.66) c = mix(c, [60, 70, 84], 0.35); // wet
    return c;
  },
  mud(x, y) {
    let c = shade([84, 70, 52], 0.7 + fbm(x, y, 61) * 0.45);
    if (hash(x >> 1, y >> 1, 62) > 0.94) c = [120, 112, 100];
    const p = fbm(x, y, 63, 3, 2);
    if (p > 0.64) c = mix(c, [38, 46, 58], Math.min(1, (p - 0.64) * 8)); // puddles
    return c;
  },
  planks(x, y) {
    const plank = Math.floor(y / 11);
    const lx = (x + plank * 23) % 64;
    let c = shade([112, 82, 54], 0.74 + hash(plank, 0, 31) * 0.25);
    c = shade(c, 0.85 + fbm(lx * 0.5, y * 4, 32, 3, 4) * 0.3);
    if (y % 11 === 0) c = [30, 22, 16];
    if (lx === 0 || lx === 40) c = shade(c, 0.6);
    if ((lx === 3 || lx === 37) && y % 11 === 5) c = [150, 150, 150]; // nails
    return c;
  },
  grass(x, y) {
    let c = shade([54, 74, 44], 0.7 + fbm(x, y, 71) * 0.4);
    if (hash(x, y, 72) > 0.85) c = shade(c, 1.3);
    if (fbm(x, y, 73, 3, 2) > 0.68) c = mix(c, [70, 60, 44], 0.6);
    return c;
  },
  slabs(x, y) {
    const bx = Math.floor(x / 32);
    const by = Math.floor(y / 32);
    let c = shade([116, 112, 104], 0.8 + hash(bx, by, 81) * 0.2 + fbm(x, y, 82) * 0.18);
    if (x % 32 === 0 || y % 32 === 0) c = [52, 50, 46];
    if (fbm(x, y, 83, 3, 2) > 0.7) c = shade(c, 0.8);
    return c;
  },
  water(x, y) {
    const w = Math.sin((x + fbm(x, y, 151) * 30) * 0.2) * Math.sin((y + fbm(x, y, 152) * 30) * 0.25);
    let c = mix([18, 30, 44], [34, 52, 70], 0.5 + w * 0.5);
    if (w > 0.8) c = [90, 110, 130];
    return c;
  },
  mauer(x, y) {
    let c = ashlar(x, y, [104, 100, 94], 11, 22, 13);
    if (fbm(x, y, 12, 3, 2) > 0.66) c = mix(c, [56, 70, 44], 0.45); // moss
    return c;
  },
  lager(x, y) {
    // vertical boards of a warehouse
    const b = Math.floor(x / 10.67);
    const lx = x - b * 10.67;
    let c = shade([96, 72, 50], 0.72 + hash(b, 0, 91) * 0.28);
    c = shade(c, 0.85 + fbm(x * 4, y * 0.5, 92, 3, 4) * 0.3);
    if (lx < 1) c = [30, 22, 16];
    if (y > 56) c = shade(c, 0.85);
    return c;
  },
  fachwerk_u(x, y) {
    // ground floor: plaster between posts, a window, a stone plinth
    let c = shade([176, 164, 140], 0.78 + fbm(x, y, 101, 4, 4, 64, 128) * 0.25);
    if (fbm(x, y, 102, 3, 2, 64, 128) > 0.66) c = shade(c, 0.82);
    const timber = (k) => shade([74, 48, 30], 0.85 + fbm(x * 3, y * 0.5, 103 + k, 3, 4, 64, 128) * 0.3);
    if (x < 6 || x > 57) c = timber(0);
    if (y < 8) c = timber(1);
    const w = windowPx(x, y, 20, 46, 24, 36, false);
    if (w) c = w;
    if (y >= 104) c = ashlar(x, y, [92, 88, 84], 105, 21, 12);
    return c;
  },
  fachwerk_o(x, y) {
    // upper floor: timber frame with braces, a window, the roof edge above
    let c = shade([182, 170, 146], 0.78 + fbm(x, y, 111, 4, 4, 64, 128) * 0.25);
    const timber = (k) => shade([70, 46, 28], 0.85 + fbm(x * 3, y * 0.5, 113 + k, 3, 4, 64, 128) * 0.3);
    if (x < 5 || x > 58) c = timber(0);
    if ((y >= 18 && y < 24) || y >= 122) c = timber(1);
    if (y >= 84 && y < 122 && (Math.abs(x - 5 - (y - 84) * 0.55) < 3 || Math.abs(58 - x - (y - 84) * 0.55) < 3)) c = timber(2);
    const w = windowPx(x, y, 21, 34, 22, 40, false);
    if (w) c = w;
    if (y < 18) {
      // roof: rows of tiles seen from below, the gutter
      const row = Math.floor(y / 6);
      c = shade([96, 50, 40], 0.65 + hash(Math.floor((x + row * 3) / 6), row, 115) * 0.3);
      if (y % 6 === 5) c = [40, 24, 20];
      if (y >= 15) c = [36, 30, 28];
    }
    return c;
  },
  stein_u(x, y) {
    let c = ashlar(x, y, [120, 114, 104], 121);
    const w = windowPx(x, y, 18, 38, 28, 52, true);
    if (w) c = w;
    if (y >= 108) c = ashlar(x, y, [92, 88, 82], 122, 32, 20);
    return c;
  },
  stein_o(x, y) {
    let c = ashlar(x, y, [126, 120, 110], 131);
    const w = windowPx(x, y, 22, 30, 20, 56, true);
    if (w) c = w;
    if (y < 10) c = shade([100, 96, 90], y < 3 ? 0.7 : 1.05); // cornice
    if (fbm(x, y, 132, 3, 2, 64, 128) > 0.7) c = mix(c, [64, 76, 52], 0.35);
    return c;
  },
};

function atlas() {
  const W = 256;
  const img = { width: W, height: W, rgba: Buffer.alloc(W * W * 4) };
  for (const [name, [col, row, rows = 1]] of Object.entries(SLOTS)) {
    const u0 = col * 64;
    const v0 = row * 64;
    for (let y = 0; y < 64 * rows; y++) {
      for (let x = 0; x < 64; x++) {
        const c = PAINT[name](x, y);
        const o = ((v0 + y) * W + u0 + x) * 4;
        for (let k = 0; k < 3; k++) img.rgba[o + k] = clamp(Math.round(c[k]), 0, 255);
        img.rgba[o + 3] = 255;
      }
    }
  }
  return img;
}

// window centres in the facades (texel row from the top of the band), for the lit windows
const WINDOW_V = { fachwerk_o: 54, stein_o: 58, fachwerk_u: 64, stein_u: 64 };

// ------------------------------------------------------------------------------------------
// maps
// ------------------------------------------------------------------------------------------
//
//   .  cobbles      ,  mud          p  planks (piers, bridges)   g  grass     s  stone slabs
//   ~  water (lower, not walkable)
//   ^ v < >  stairs rising to the north / south / west / east (heights from the ends)
//   #  timber-framed house (8 m)    S  stone house (8 m)          W  warehouse (6 m)
//   M  town wall (5 m)              K  cathedral (18 m)           _  low wall (1 m above the floor)
//   D  passage under a house (floor like the street, ceiling 3.4 m)
// Heights (optional, one digit per tile): floor height in half metres.

const LEVELS = [
  {
    name: 'hafen',
    title: 'HAFEN',
    map: [
      'MMMMMMMMMMMMMMMMMMMMMMMMDDMMMMMM',
      'M######..#####S~~ssssssssssssssM',
      'M######..#####S~~ssssssssssssssM',
      'M.............S~~ssssssssssssssM',
      'M.WWWWW.......S~~ssssssssssssssM',
      'M.WWWWW..###...ppssssssssssssssM',
      'M.WWWWW..###...ppssssssssssssssM',
      'M........###..S~~ssssssssssssssM',
      'M##..,.......,S~~ssssssssssssssM',
      'M##..WWWW.....S~~ssssssssssssssM',
      'M....WWWW..##S#~~SSSSSSS#######M',
      'M.,..WWWW..##..~~....,.........M',
      'MWWW.......##..~~..WWWWW..WWWW.M',
      'MWWW..###......pp..WWWWW..WWWW.M',
      'MWWW..###...,..pp..WWWWW..WWWW.M',
      'M..............pp..............M',
      'M_____p_____p__~~___p______p___M',
      '~~~~~~p~~~~~p~~~~~~~p~~~~~~p~~~~',
      '~~~ppppp~~~~p~~~~~~~ppp~~~~p~~~~',
      '~~~p~~~~~~~~p~~~~~~~p~~~~~~~~~~~',
      '~~~p~~~~~~~ppp~~~~~~~~~~~~~~~~~~',
      '~~~p~~~~~~~~~~~~~~~~~~~~~~~~~~~~',
      '~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~',
      '~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~',
    ],
    start: [3.5, 20.5, 'n'],
    exit: [24, 0, 25, 0],
    arena: [24, 5.5, 6.5],
    lamps: [[1.4, 15.4], [9, 15.4], [14, 15.6], [17.6, 15.4], [24, 15.4], [30.6, 15.4], [3.4, 8], [7, 3.6], [12.4, 6.6],
      [18, 2], [30, 2], [18, 9], [30, 9], [18, 11.4], [26, 11.4], [3.4, 21]],
    ents: [
      ['fountain', 10, 4], ['fountain', 9.5, 15.6],
      // the quay and the piers
      ['gebannter', 6.5, 15.5, 's'], ['gebannte', 8, 15.2, 'w'], ['hund', 22.5, 15.5, 'w'], ['hund', 23.5, 15.4, 'w'],
      ['gebannter', 13, 15.5, 'w'], ['gebannte', 20.5, 18.5, 'n'], ['gebannter', 30.5, 12.5, 's'],
      // alleys of the warehouses
      ['gebannte', 4.5, 12.5, 's'], ['gebannter', 9.5, 11.5, 'e'], ['hund', 10, 8.5, 's'], ['hund', 11, 9.5, 's'],
      ['gebannter', 1.5, 6, 's'], ['gebannte', 3.5, 3.5, 'e'], ['gebannter', 7.5, 1.5, 's'], ['fledermaus', 13.5, 12.5, 'n'],
      ['fledermaus', 13.5, 4.5, 'e'], ['gebannte', 13, 7.5, 'n'], ['gebannter', 17.5, 13.5, 'e'], ['hund', 30.5, 14, 'n'],
      // the fish market
      ['schlachter', 24, 5, 's'],
      ['tinktur', 13.5, 3.5], ['tinktur', 30.5, 14.5], ['oel', 1.5, 11.5], ['zeichen', 3.5, 21.5], ['zeichen', 7.5, 1.2],
      ['zeichen', 30.5, 12], ['tinktur', 12.5, 20.5], ['oel', 24.5, 11.5],
      ['fass', 4.4, 14.4], ['fass', 4.7, 13.6], ['kiste', 11.5, 14.5], ['kiste', 12, 14.6], ['fass', 18.4, 14.5], ['kiste', 28.5, 11.5],
      ['fass', 5.5, 3.5], ['kiste', 8.5, 2.5], ['fass', 18.2, 8.5], ['kiste', 18.5, 1.5], ['fass', 29.6, 1.6], ['kiste', 29.5, 9.2],
      ['fass', 3.5, 9.5], ['kiste', 25.5, 14.5],
      ['ruderboot', 9, 19.5, 'n'], ['ruderboot', 17.5, 20.5, 'e'], ['ruderboot', 25, 19, 'n'],
      ['tor', 25, 0.95, 'n'],
    ],
  },
  {
    name: 'altstadt',
    title: 'ALTSTADT',
    map: [
      'MMMMMMMMMMMMMMMMMMMMMMMMMMDDMMMM',
      'MSSSSSggg_######.....#sssssssssM',
      'MSSSSSggg_######.....#sssssssssM',
      'MSSSSSggg_######.....#sssssssssM',
      'MSSSSSggg_######.....#sssssssssM',
      'Mgggggggg.............sssssssssM',
      'Mgggggggg_............sssssssssM',
      'Mgggggggg_#sssssssssss#.######.M',
      'Mgggggggg_#sssssssssss#.######.M',
      'Mgggggggg_#sssssssssss#.######.M',
      'M_________#sssssssssss#.######.M',
      'M#########.sssssssssss..######.M',
      'M#########.sssssssssss..DDDDDD.M',
      'M#########.sssssssssss..######.M',
      'M#########.sssssssssss#.######.M',
      'M...###########..######.######.M',
      'M.......................######.M',
      'M.......................######.M',
      'M#####..#######..######....####M',
      'M#####..#######..######....####M',
      'M#####.............####....####M',
      'M#####.............####....####M',
      'M#####..###############....####M',
      'MMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMM',
    ],
    start: [6.5, 21, 'n'],
    exit: [26, 0, 27, 0],
    arena: null,
    lamps: [[6, 19.6], [12, 20.4], [16.6, 16.4], [3, 16.4], [21.4, 17.4], [10.6, 11.4], [11.4, 7.4], [22.4, 11.4], [16, 6.6],
      [9.6, 5.4], [5, 7], [23.4, 15], [30.6, 9], [30.6, 15], [25, 20], [22.6, 2], [29.6, 5.4], [17.5, 1.5]],
    ents: [
      ['fountain', 16.5, 11], ['fountain', 24.5, 20.5],
      ['gebannter', 6.5, 19, 'n'], ['hund', 11.5, 20.5, 'w'], ['hund', 12.5, 21.2, 'w'], ['gebannte', 15.5, 18.5, 's'],
      ['gebannter', 2, 16.5, 'e'], ['gebannte', 10, 16.6, 's'], ['moorbrut', 19.5, 16.5, 'w'], ['fledermaus', 2.5, 15.5, 'e'],
      ['gebannter', 13.5, 9, 's'], ['gebannte', 19, 13.5, 'w'], ['hund', 14.5, 13.5, 'n'], ['hund', 18.5, 8, 's'],
      ['gebannter', 23.5, 9.5, 's'], ['fledermaus', 27, 12.5, 'w'], ['gebannte', 30.5, 16, 'n'], ['moorbrut', 30.5, 8, 's'],
      ['gebannter', 5.5, 6.5, 'e'], ['gebannte', 3, 9, 'n'], ['fledermaus', 7.5, 3, 's'], ['gebannter', 18.5, 3.5, 's'],
      ['hund', 25, 22.5, 'n'], ['gebannte', 24.5, 18.5, 'n'],
      ['moorbrut', 25, 3, 's'], ['moorbrut', 28, 3.5, 's'], ['gebannter', 23, 5.5, 'e'], ['hund', 29.5, 6, 'w'],
      ['tinktur', 1.5, 15.5], ['tinktur', 18, 1.5], ['oel', 30.5, 7.5], ['tinktur', 26, 21.5], ['oel', 7.5, 1.5],
      ['zeichen', 2, 15.2], ['zeichen', 7.5, 1.2], ['zeichen', 26.5, 18.5],
      ['grabstein', 2.5, 6.5, 's'], ['grabstein', 4.5, 6.5, 's'], ['grabstein', 6.5, 6.5, 's'], ['grabkreuz', 2.5, 8.5, 's'],
      ['grabstein', 4.5, 8.5, 's'], ['grabkreuz', 6.5, 8.5, 's'], ['grabstein', 7.5, 2.5, 'e'], ['grabkreuz', 7.5, 4, 'e'],
      ['fass', 8.5, 21.6], ['kiste', 9.2, 21.5], ['fass', 18.5, 21.5], ['kiste', 1.5, 17.5], ['fass', 11.5, 7.5],
      ['kiste', 21.5, 7.5], ['fass', 21.5, 14.2], ['kiste', 16.5, 4.5], ['fass', 22.5, 1.5], ['kiste', 30.5, 1.5],
      ['tor', 27, 0.95, 'n'],
    ],
  },
  {
    name: 'domberg',
    title: 'DOMBERG',
    map: [
      'KKKKKKKKKKKKKKKKKKKKKKKK',
      'KKKKKKKKKKKKKKKKKKKKKKKK',
      'MKKKKKKKKKKDDKKKKKKKKKKM',
      'MSSssssssssssssssssssSSM',
      'MSSssssssssssssssssssSSM',
      'MSSssssssssssssssssssSSM',
      'MSSssssssssssssssssssSSM',
      'MSSssssssssssssssssssSSM',
      'MSSssssssssssssssssssSSM',
      'MSSssssssssssssssssssSSM',
      'MSSssssssssssssssssssSSM',
      'MSSssssssssssssssssssSSM',
      'MSS^^^_______________SSM',
      'MSS^^^_ggggggggggggggSSM',
      'MSS^^^_ggggggggggggggSSM',
      'MSSggggggggggggggggggSSM',
      'MSSggggggggggggggggggSSM',
      'MSSggggggggggggggggggSSM',
      'MSSggggggggggggggggggSSM',
      'MSSggggggggggggggggggSSM',
      'MSSggggggggggggggggggSSM',
      'MSSggggggggggggggggggSSM',
      'MSS_______^^^^_______SSM',
      'MSSSSSSSSS^^^^SSSSSSSSSM',
      'MSSSSSSSSS^^^^SSSSSSSSSM',
      'MSSSSSSSSS^^^^SSSSSSSSSM',
      'M###................###M',
      'M###................###M',
      'M###................###M',
      'M###................###M',
      'M###................###M',
      'MMMMMMMMMMMMMMMMMMMMMMMM',
    ],
    heights: [
      '000000000000000000000000',
      '000000000000000000000000',
      '000000000008800000000000',
      '000888888888888888888000',
      '000888888888888888888000',
      '000888888888888888888000',
      '000888888888888888888000',
      '000888888888888888888000',
      '000888888888888888888000',
      '000888888888888888888000',
      '000888888888888888888000',
      '000888888888888888888000',
      '000000000000000000000000',
      '000000044444444444444000',
      '000000044444444444444000',
      '000444444444444444444000',
      '000444444444444444444000',
      '000444444444444444444000',
      '000444444444444444444000',
      '000444444444444444444000',
      '000444444444444444444000',
      '000444444444444444444000',
      '000000000000000000000000',
      '000000000000000000000000',
      '000000000000000000000000',
      '000000000000000000000000',
      '000000000000000000000000',
      '000000000000000000000000',
      '000000000000000000000000',
      '000000000000000000000000',
      '000000000000000000000000',
      '000000000000000000000000',
    ],
    start: [11.5, 29.5, 'n'],
    exit: [11, 2, 12, 2],
    arena: [12, 7, 8],
    lamps: [[4.6, 27], [19.4, 27], [9.4, 26.4], [14.6, 26.4], [3.6, 16], [20.4, 16], [3.6, 20.6], [20.4, 20.6], [7.4, 13.6],
      [3.6, 11.4], [20.4, 11.4], [3.6, 3.6], [20.4, 3.6], [10.6, 3.4], [13.4, 3.4]],
    ents: [
      ['fountain', 12, 18],
      ['gebannter', 10.5, 27.5, 'n'], ['gebannte', 13.5, 27, 'w'], ['hund', 6, 27.5, 'e'], ['hund', 17, 28.5, 'w'],
      ['gebannter', 11, 23.5, 's'], ['gebannte', 12.5, 22.6, 's'],
      ['gebannter', 6.5, 19.5, 'e'], ['gebannte', 17.5, 20.5, 'w'], ['moorbrut', 12, 15.5, 's'], ['hund', 8.5, 16, 's'],
      ['hund', 15.5, 16.5, 's'], ['fledermaus', 5, 17, 'e'], ['fledermaus', 18.5, 18, 'w'], ['gebannter', 4.5, 15.5, 'n'],
      ['moorbrut', 9.5, 14, 'w'], ['gebannte', 16.5, 14, 'w'],
      ['wasserspeier', 12, 6, 's'],
      ['tinktur', 3.5, 21.5], ['oel', 20.5, 21.5], ['tinktur', 20.5, 13.5], ['zeichen', 4.5, 28.5], ['zeichen', 19.5, 29.5],
      ['zeichen', 19.5, 15.2],
      ['grabstein', 6, 17.5, 's'], ['grabstein', 8, 17.5, 's'], ['grabkreuz', 10, 17.5, 's'], ['grabstein', 14, 17.5, 's'],
      ['grabkreuz', 16, 17.5, 's'], ['grabstein', 18, 17.5, 's'], ['grabstein', 6, 20, 's'], ['grabkreuz', 8, 20, 's'],
      ['grabstein', 16, 20, 's'], ['grabkreuz', 18, 20, 's'], ['grabstein', 10, 20.4, 's'], ['grabstein', 14, 20.4, 's'],
      ['fass', 4.5, 26.5], ['kiste', 19.5, 26.5], ['fass', 19.4, 30.5], ['kiste', 4, 30.5],
    ],
  },
];

// ------------------------------------------------------------------------------------------
// tiles
// ------------------------------------------------------------------------------------------

const SOLID = {
  '#': { top: 8, m: 'fachwerk' },
  S: { top: 8, m: 'stein' },
  W: { top: 6, m: 'lager' },
  M: { top: 5, m: 'mauer' },
  K: { top: 18, m: 'dom' },
  _: { top: 1, m: 'mauer', low: true },
};
const FLOOR = { '.': 'cobble', ',': 'mud', p: 'planks', g: 'grass', s: 'slabs', D: 'cobble', '^': 'slabs', v: 'slabs', '<': 'slabs', '>': 'slabs', '~': 'water' };
const RAMP = { '^': [0, -1], v: [0, 1], '<': [-1, 0], '>': [1, 0] };
// wall textures in bands from the floor: [texture, band height in m]
const BANDS = {
  fachwerk: [['fachwerk_u', 4], ['fachwerk_o', 4]],
  stein: [['stein_u', 4], ['stein_o', 4]],
  dom: [['stein_u', 4], ['stein_o', 4], ['stein_o', 4], ['stein_o', 4], ['stein_o', 4]],
  lager: [['lager', 3]],
  mauer: [['mauer', 2]],
  planks: [['planks', 2]],
};

let L; // current level
let map;
const VOID = { solid: true, void: true, top: -Infinity, m: 'mauer' };
const at = (x, z) => (x >= 0 && z >= 0 && x < L.cols && z < L.rows ? map[z][x] : VOID);

function buildMap(lv) {
  L = { cols: lv.map[0].length, rows: lv.map.length };
  lv.map.forEach((r, i) => {
    if (r.length !== L.cols) throw new Error(`${lv.name}: Zeile ${i} hat ${r.length} statt ${L.cols} Zeichen`);
  });
  const H = (x, z) => (lv.heights ? Number(lv.heights[z][x]) * 0.5 : 0);
  map = lv.map.map((row, z) => row.split('').map((ch, x) => {
    const sector = `b${Math.floor(x / 8)}_${Math.floor(z / 8)}`;
    if (SOLID[ch]) return { solid: true, ch, ...SOLID[ch], s: sector };
    if (!FLOOR[ch]) throw new Error(`${lv.name}: unbekanntes Zeichen '${ch}' bei ${x},${z}`);
    const h = ch === '~' ? WATER : H(x, z);
    const t = { ch, s: sector, fm: FLOOR[ch], f: [h, h, h, h], out: ch !== 'D', water: ch === '~' };
    if (ch === 'D') Object.assign(t, { ceil: 3.4, roof: 8, cm: 'lager' });
    return t;
  }));
  // stairs: heights from the tiles before and after the run
  for (let z = 0; z < L.rows; z++) {
    for (let x = 0; x < L.cols; x++) {
      const t = map[z][x];
      if (!RAMP[t.ch]) continue;
      const [dx, dz] = RAMP[t.ch];
      let a = 0;
      while (RAMP[at(x - dx * (a + 1), z - dz * (a + 1)).ch]) a++;
      let b = 0;
      while (RAMP[at(x + dx * (b + 1), z + dz * (b + 1)).ch]) b++;
      const lo = at(x - dx * (a + 1), z - dz * (a + 1));
      const hi = at(x + dx * (b + 1), z + dz * (b + 1));
      if (lo.solid || hi.solid) throw new Error(`${lv.name}: Treppe bei ${x},${z} endet an einer Wand`);
      const h0 = lo.f[0];
      const h1 = hi.f[0];
      const n = a + b + 1;
      // corner (cx, cz) in 0..1 of this tile -> position along the run
      const hAt = (cx, cz) => {
        const along = dx ? (dx > 0 ? cx : 1 - cx) : (dz > 0 ? cz : 1 - cz);
        return lerp(h0, h1, (a + along) / n);
      };
      t.f = [hAt(0, 0), hAt(1, 0), hAt(0, 1), hAt(1, 1)];
      t.ramp = true;
    }
  }
  // houses on a hill stand on the highest street next to them
  for (let z = 0; z < L.rows; z++) {
    for (let x = 0; x < L.cols; x++) {
      const t = map[z][x];
      if (!t.solid || t.low) continue;
      let base = 0;
      for (let dz = -1; dz <= 1; dz++) {
        for (let dx = -1; dx <= 1; dx++) {
          const n = at(x + dx, z + dz);
          if (!n.solid && !n.water) base = Math.max(base, ...n.f);
        }
      }
      t.top += base;
    }
  }
  // a passage is as high as the houses (or the wall) it goes through, its front has their material
  for (let z = 0; z < L.rows; z++) {
    for (let x = 0; x < L.cols; x++) {
      const t = map[z][x];
      if (t.ch !== 'D') continue;
      const cnt = {};
      let roof = 0;
      for (const [dx, dz] of [[1, 0], [-1, 0], [0, 1], [0, -1]]) {
        const n = at(x + dx, z + dz);
        if (!n.solid || n.void || n.low) continue;
        cnt[n.m] = (cnt[n.m] || 0) + 1;
        roof = Math.max(roof, n.top);
      }
      if (roof) t.roof = roof;
      const m = Object.keys(cnt).sort((a, b) => cnt[b] - cnt[a])[0];
      if (m) t.wm = m === 'lager' ? 'fachwerk' : m;
    }
  }
  // low walls: 1 m above the highest floor next to them
  for (let z = 0; z < L.rows; z++) {
    for (let x = 0; x < L.cols; x++) {
      const t = map[z][x];
      if (!t.low) continue;
      let top = -Infinity;
      for (const [dx, dz] of [[1, 0], [-1, 0], [0, 1], [0, -1]]) {
        const n = at(x + dx, z + dz);
        if (!n.solid && !n.water) top = Math.max(top, ...n.f);
      }
      t.top = (top === -Infinity ? 0 : top) + 1;
    }
  }
}

// ------------------------------------------------------------------------------------------
// entities (tile coordinates -> PS1 units; y = floor height)
// ------------------------------------------------------------------------------------------

const ps1 = (tx, tz, h = null) => {
  const t = at(Math.floor(tx), Math.floor(tz));
  const y = h ?? (t.solid ? 0 : t.f.reduce((a, b) => a + b, 0) / 4);
  return [Math.round(tx * TS * UNIT), Math.round(-y * UNIT), Math.round(-tz * TS * UNIT)];
};
const ANG = { n: 0, e: 1024, s: 2048, w: 3072 };
const KINDS = {
  gebannter: ['LE_ENEMY', 'EK_GEBANNTER'], gebannte: ['LE_ENEMY', 'EK_GEBANNTE'], hund: ['LE_ENEMY', 'EK_HUND'],
  fledermaus: ['LE_ENEMY', 'EK_FLEDERMAUS'], moorbrut: ['LE_ENEMY', 'EK_MOORBRUT'], schlachter: ['LE_ENEMY', 'EK_SCHLACHTER'],
  wasserspeier: ['LE_ENEMY', 'EK_WASSERSPEIER'],
  tinktur: ['LE_ITEM', 'IT_TINKTUR'], oel: ['LE_ITEM', 'IT_OEL'], zeichen: ['LE_ITEM', 'IT_ZEICHEN'],
  fass: ['LE_PROP', 'PR_FASS'], kiste: ['LE_PROP', 'PR_KISTE'], grabstein: ['LE_PROP', 'PR_GRABSTEIN'], grabkreuz: ['LE_PROP', 'PR_GRABKREUZ'],
  ruderboot: ['LE_PROP', 'PR_RUDERBOOT'], tor: ['LE_PROP', 'PR_TOR'],
  fountain: ['LE_FOUNTAIN', '0'],
};

// lamps for the baked light: tile x, tile z, height above the floor, colour, radius in m
function lampList(lv) {
  const warm = [1.0, 0.7, 0.38];
  return lv.lamps.map(([x, z]) => {
    const t = at(Math.floor(x), Math.floor(z));
    const base = t.solid ? 0 : Math.max(...t.f);
    return { x: x * TS, z: z * TS, y: base + 2.85, col: warm, r: 8.5, kind: 0, px: x, pz: z };
  });
}

// ------------------------------------------------------------------------------------------
// geometry
// ------------------------------------------------------------------------------------------

const AMBIENT = [0.15, 0.17, 0.26];
const AMBIENT_IN = [0.2, 0.18, 0.18];
const MOON = { dir: norm([0.45, 0.62, 0.64]), col: [0.2, 0.25, 0.38] }; // towards the moon (OBJ space), high in the south-east

function norm(v) {
  const l = Math.hypot(...v);
  return v.map((x) => x / l);
}

function blockerHeight(x, z) {
  const t = at(Math.floor(x / TS), Math.floor(z / TS));
  if (t.void) return -Infinity;
  if (t.solid) return t.top;
  if (!t.out) return t.roof;
  return Math.max(...t.f);
}

function moonShadow(p) {
  const step = 0.25;
  const h = Math.hypot(MOON.dir[0], MOON.dir[2]);
  const tan = MOON.dir[1] / h;
  const dx = (MOON.dir[0] / h) * step;
  const dz = (MOON.dir[2] / h) * step;
  let x = p[0];
  let z = p[2];
  for (let d = step; d < 40; d += step) {
    x += dx;
    z += dz;
    if (blockerHeight(x, z) > p[1] + d * tan + 0.05) return 0;
  }
  return 1;
}

function lampVisible(l, p) {
  const dx = p[0] - l.x;
  const dz = p[2] - l.z;
  const len = Math.hypot(dx, dz);
  const n = Math.ceil(len / 0.2);
  for (let i = 1; i < n; i++) {
    const t = (i / n) * Math.max(0, (len - 0.15) / len);
    const tl = at(Math.floor((l.x + dx * t) / TS), Math.floor((l.z + dz * t) / TS));
    if (tl.solid && tl.top > Math.min(l.y, p[1]) + 0.05) return false;
  }
  return true;
}

function build(lv) {
  const LAMPS = lampList(lv);
  const glows = [];
  const verts = [];
  const vindex = new Map();
  const vcol = [];
  const uvs = [];
  const groups = new Map();

  const vid = (p) => {
    const key = p.map((x) => x.toFixed(3)).join(',');
    if (!vindex.has(key)) {
      vindex.set(key, verts.length);
      verts.push(p);
      vcol.push([0, 0, 0, 0]);
    }
    return vindex.get(key);
  };
  const uvid = (u, v) => {
    uvs.push([u / 255, 1 - v / 255]);
    return uvs.length;
  };

  const light = (p, n, outdoor, ao) => {
    const amb = outdoor ? AMBIENT : AMBIENT_IN;
    let c = amb.map((x) => x * (0.8 + 0.2 * (n[1] > 0.5 ? 1 : n[1] < -0.5 ? 0.6 : 0.82)));
    if (outdoor) {
      const lam = Math.max(0, n[0] * MOON.dir[0] + n[1] * MOON.dir[1] + n[2] * MOON.dir[2]);
      if (lam > 0) {
        const s = moonShadow(p);
        c = c.map((x, k) => x + MOON.col[k] * lam * s);
      }
    }
    for (const l of [...LAMPS, ...glows]) {
      const lz = l.z;
      const d = Math.hypot(p[0] - l.x, p[1] - l.y, p[2] - lz);
      if (d >= l.r) continue;
      const dir = [(l.x - p[0]) / d, (l.y - p[1]) / d, (lz - p[2]) / d];
      const lam = 0.3 + 0.7 * Math.max(0, n[0] * dir[0] + n[1] * dir[1] + n[2] * dir[2]);
      const fall = (1 - d / l.r) ** 2;
      if (!lampVisible(l, p)) continue;
      c = c.map((x, k) => x + l.col[k] * fall * lam * (l.win ? 0.8 : 1.9));
    }
    const grit = 0.94 + rnd() * 0.08;
    return c.map((x) => clamp(x * ao * grit, 0, 1.9));
  };

  /** quad or triangle; pts in OBJ space (counter-clockwise from the front), texel uvs in the slot */
  const face = (sector, pts, tex, tuv, n, outdoor, ao = null) => {
    if (curPass === 0) return;
    const slot = SLOTS[tex];
    if (!slot) throw new Error('Textur fehlt: ' + tex);
    const u0 = slot[0] * 64;
    const v0 = slot[1] * 64;
    const vh = (slot[2] || 1) * 64 - 1;
    const ids = pts.map((p, k) => {
      const i = vid(p);
      const c = light(p, n, outdoor, ao ? ao[k] : 1);
      for (let j = 0; j < 3; j++) vcol[i][j] += c[j];
      vcol[i][3]++;
      return i + 1;
    });
    const t = tuv.map(([u, v]) => uvid(u0 + clamp(Math.round(u), 0, 63), v0 + clamp(Math.round(v), 0, vh)));
    if (!groups.has(sector)) groups.set(sector, { faces: [], mat: null });
    const g = groups.get(sector);
    const mat = tex === 'water' ? 'deko_wasser' : 'tile';
    if (mat !== g.mat) g.faces.push(`usemtl ${mat}`);
    g.mat = mat;
    g.faces.push('f ' + ids.map((v, k) => `${v}/${t[k]}`).join(' '));
  };

  const cornerAO = (gx, gz, h) => {
    let k = 0;
    for (const [dx, dz] of [[-1, -1], [0, -1], [-1, 0], [0, 0]]) {
      const t = at(gx + dx, gz + dz);
      if ((t.solid && !t.void) || (t.f && Math.min(...t.f) > h + 0.3)) k++;
    }
    return 1 - 0.13 * k;
  };

  /**
   * vertical wall along an edge (p0 -> p1, OBJ x/z) from the bottom (b0, b1) up to the top (t0, t1),
   * cut into the bands of the wall material; `lit`: chance of a lit window in the upper bands.
   */
  const wallStrip = (sector, p0, p1, b0, b1, t0, t1, n, wm, outdoor, base) => {
    const bands = BANDS[wm] || BANDS.mauer;
    let L0 = base; // the bands start at the floor of the street
    let bi = 0;
    const hi = Math.max(t0, t1);
    while (L0 < hi - 1e-4) {
      const [tex, bh] = bands[Math.min(bi, bands.length - 1)];
      const L1 = L0 + bh;
      const bb0 = Math.max(b0, L0);
      const bb1 = Math.max(b1, L0);
      const tt0 = Math.min(t0, L1);
      const tt1 = Math.min(t1, L1);
      if (tt0 - bb0 > 1e-4 || tt1 - bb1 > 1e-4) {
        const y = [bb0, bb1, Math.max(tt1, bb1), Math.max(tt0, bb0)];
        const P = [[p0[0], y[0], p0[1]], [p1[0], y[1], p1[1]], [p1[0], y[2], p1[1]], [p0[0], y[3], p0[1]]];
        const rows = (SLOTS[tex][2] || 1) * 64;
        const V = (yy) => ((L1 - yy) / bh) * (rows - 1); // texel row from the top of the band
        const T = [[0, V(y[0])], [63, V(y[1])], [63, V(y[2])], [0, V(y[3])]];
        const aoW = [y[0] - b0 < 0.01 ? 0.8 : 1, y[1] - b1 < 0.01 ? 0.8 : 1, 1, 1];
        if (Math.abs(y[2] - y[1]) < 1e-4) face(sector, [P[0], P[1], P[3]], tex, [T[0], T[1], T[3]], n, outdoor, [aoW[0], aoW[1], 1]);
        else if (Math.abs(y[3] - y[0]) < 1e-4) face(sector, [P[0], P[1], P[2]], tex, [T[0], T[1], T[2]], n, outdoor, [aoW[0], aoW[1], 1]);
        else face(sector, P, tex, T, n, outdoor, aoW);
        // a lit window: only where the whole band is there
        const wv = WINDOW_V[tex];
        if (wv && curPass === 0 && outdoor && tt0 > L1 - 0.01 && bb0 < L0 + 0.01 && hash(Math.round(p0[0] * 7 + p1[0]), Math.round(p0[1] * 5 + p1[1] * 3), Math.round(L0 * 11)) < (bi ? 0.3 : 0.12)) {
          const wy = L1 - (wv / (rows - 1)) * bh;
          const mx = (p0[0] + p1[0]) / 2 + n[0] * 0.12;
          const mz = (p0[1] + p1[1]) / 2 + n[2] * 0.12;
          glows.push({ x: mx, z: mz, y: wy, col: [1, 0.66, 0.3], r: 3.6, win: true });
        }
      }
      L0 = L1;
      bi++;
    }
  };

  let curPass = 0;
  // two passes: first find the window lights (they light the streets), then build the faces
  for (const pass of [0, 1]) {
    if (pass === 1) {
      verts.length = 0;
      vindex.clear();
      vcol.length = 0;
      uvs.length = 0;
      groups.clear();
    }
    curPass = pass;
    const capped = new Set();
    for (let z = 0; z < L.rows; z++) {
      for (let x = 0; x < L.cols; x++) {
        const t = map[z][x];
        if (t.solid) continue;
        const X0 = x * TS;
        const X1 = X0 + TS;
        const Z0 = z * TS;
        const Z1 = Z0 + TS;
        const out = !!t.out;
        const fNW = [X0, t.f[0], Z0];
        const fNE = [X1, t.f[1], Z0];
        const fSW = [X0, t.f[2], Z1];
        const fSE = [X1, t.f[3], Z1];
        const fn = norm([t.f[0] - t.f[1], TS, t.f[0] - t.f[2]]);
        const ao = [cornerAO(x, z, t.f[0]), cornerAO(x, z + 1, t.f[2]), cornerAO(x + 1, z + 1, t.f[3]), cornerAO(x + 1, z, t.f[1])];
        if (pass) face(t.s, [fNW, fSW, fSE, fNE], t.fm, [[0, 0], [0, 63], [63, 63], [63, 0]], fn, out, t.water ? null : ao);
        if (!out && pass) {
          const c = t.f.map((h) => h + t.ceil);
          face(t.s, [[X0, c[0], Z0], [X1, c[1], Z0], [X1, c[3], Z1], [X0, c[2], Z1]], t.cm, [[0, 0], [63, 0], [63, 63], [0, 63]], [0, -1, 0], false);
        }
        const edges = [
          [0, -1, 0, 1, [X0, Z0], [X1, Z0], [0, 0, 1]],
          [1, 0, 1, 3, [X1, Z0], [X1, Z1], [-1, 0, 0]],
          [0, 1, 3, 2, [X1, Z1], [X0, Z1], [0, 0, -1]],
          [-1, 0, 2, 0, [X0, Z1], [X0, Z0], [1, 0, 0]],
        ];
        for (const [dx, dz, ka, kb, pa, pb, n] of edges) {
          const nb = at(x + dx, z + dz);
          const b0 = t.f[ka];
          const b1 = t.f[kb];
          const top0 = out ? Infinity : t.f[ka] + t.ceil;
          const top1 = out ? Infinity : t.f[kb] + t.ceil;
          const base = Math.min(b0, b1);
          const emit = (B0, B1, T0, T1, wm, bandBase = base) => {
            const e = [pb[0] - pa[0], 0, pb[1] - pa[1]];
            const nn = [-e[2], 0, e[0]];
            if (nn[0] * n[0] + nn[2] * n[2] > 0) wallStrip(t.s, pa, pb, B0, B1, T0, T1, n, wm, out, bandBase);
            else wallStrip(t.s, pb, pa, B1, B0, T1, T0, n, wm, out, bandBase);
          };
          if (nb.void) continue;
          if (nb.solid) {
            const T0 = out ? nb.top : top0;
            const T1 = out ? nb.top : top1;
            if (pass === 0) {
              // only facades of houses have windows
              if (out && (nb.m === 'fachwerk' || nb.m === 'stein' || nb.m === 'dom')) emit(t.water ? 0 : b0, t.water ? 0 : b1, T0, T1, nb.m, t.water ? 0 : base);
              continue;
            }
            if (t.water) {
              // below the street a quay wall, above it the house
              emit(b0, b1, 0, 0, 'mauer');
              if (T0 > 0) emit(0, 0, T0, T1, nb.m, 0);
            } else if (T0 > b0 + 1e-4 || T1 > b1 + 1e-4) emit(b0, b1, T0, T1, nb.m);
            // cap on low walls and the town wall
            const key = `${x + dx},${z + dz}`;
            if (!capped.has(key) && (nb.low || nb.m === 'mauer')) {
              capped.add(key);
              const cx0 = (x + dx) * TS;
              const cz0 = (z + dz) * TS;
              const y = nb.top;
              face(t.s, [[cx0, y, cz0], [cx0, y, cz0 + TS], [cx0 + TS, y, cz0 + TS], [cx0 + TS, y, cz0]], 'mauer', [[0, 0], [0, 63], [63, 63], [63, 0]], [0, 1, 0], out);
            }
            continue;
          }
          if (pass === 0) continue;
          const nbCorner = (k) => {
            const gx = (k & 1) + x;
            const gz = (k >> 1) + z;
            return nb.f[(gz - (z + dz)) * 2 + (gx - (x + dx))];
          };
          const nf0 = nbCorner(ka);
          const nf1 = nbCorner(kb);
          if (nf0 > b0 + 1e-4 || nf1 > b1 + 1e-4) {
            // riser: a quay wall into the water, the side of a pier, a terrace wall
            const wm = nb.fm === 'planks' ? 'planks' : 'mauer';
            emit(b0, b1, Math.min(Math.max(nf0, b0), top0), Math.min(Math.max(nf1, b1), top1), wm);
          }
          const nTop0 = nb.out ? Infinity : nbCorner(ka) + nb.ceil;
          const nTop1 = nb.out ? Infinity : nbCorner(kb) + nb.ceil;
          if (nTop0 < top0 - 1e-4 || nTop1 < top1 - 1e-4) {
            const T0 = out ? nb.roof : top0;
            const T1 = out ? nb.roof : top1;
            // the facade above a passage continues the bands of the house
            if (T0 > nTop0 + 1e-4 || T1 > nTop1 + 1e-4) emit(nTop0, nTop1, T0, T1, nb.wm || 'fachwerk', base);
          }
        }
      }
    }
  }

  const L2 = [`# ${lv.title} - generated by PS1 IDE (tools/gen-assets/slash-level.js), y up, 1 unit = 1 m`, `mtllib ${lv.name}.mtl`];
  verts.forEach((p, i) => {
    const c = vcol[i];
    const k = c[3] || 1;
    // OBJ: x east, y up, z south (the converter turns north into +z on the PS1)
    L2.push(`v ${+p[0].toFixed(3)} ${+p[1].toFixed(3)} ${+p[2].toFixed(3)} ${(c[0] / k).toFixed(3)} ${(c[1] / k).toFixed(3)} ${(c[2] / k).toFixed(3)}`);
  });
  for (const t of uvs) L2.push(`vt ${t.map((x) => +x.toFixed(5)).join(' ')}`);
  for (const [s, g] of groups) L2.push(`o ${s}`, ...g.faces);
  return { obj: L2.join('\n') + '\n', faces: [...groups.values()].reduce((n, g) => n + g.faces.filter((l) => l.startsWith('f ')).length, 0), lamps: LAMPS, glows };
}

// ------------------------------------------------------------------------------------------
// checks, ASCII, header
// ------------------------------------------------------------------------------------------

function walkable(x, z) {
  const t = at(x, z);
  return !t.solid && !t.water;
}

function check(lv) {
  const [sx, sz] = lv.start;
  if (!walkable(Math.floor(sx), Math.floor(sz))) throw new Error(`${lv.name}: Start in einer Wand`);
  const seen = new Set([`${Math.floor(sx)},${Math.floor(sz)}`]);
  const q = [[Math.floor(sx), Math.floor(sz)]];
  while (q.length) {
    const [x, z] = q.shift();
    for (const [dx, dz] of [[1, 0], [-1, 0], [0, 1], [0, -1]]) {
      const k = `${x + dx},${z + dz}`;
      if (seen.has(k) || !walkable(x + dx, z + dz)) continue;
      const a = at(x, z);
      const b = at(x + dx, z + dz);
      // a step of more than 0.6 m cannot be climbed
      if (Math.abs(Math.max(...a.f) - Math.max(...b.f)) > 0.6 && !a.ramp && !b.ramp) continue;
      seen.add(k);
      q.push([x + dx, z + dz]);
    }
  }
  const [ex0, ez0, ex1, ez1] = lv.exit;
  let reach = false;
  for (let z = ez0; z <= ez1; z++) for (let x = ex0; x <= ex1; x++) if (seen.has(`${x},${z}`)) reach = true;
  if (!reach) throw new Error(`${lv.name}: Ausgang vom Start aus nicht erreichbar`);
  const bad = [];
  for (const e of lv.ents) {
    const [kind, x, z] = e;
    if (kind === 'tor' || kind === 'ruderboot') continue;
    if (!walkable(Math.floor(x), Math.floor(z))) bad.push(`${kind} bei ${x},${z} steht nicht auf begehbarem Boden (${at(Math.floor(x), Math.floor(z)).ch})`);
    else if (!seen.has(`${Math.floor(x)},${Math.floor(z)}`)) bad.push(`${kind} bei ${x},${z} ist nicht erreichbar`);
  }
  for (const [x, z] of lv.lamps) {
    const t = at(Math.floor(x), Math.floor(z));
    if (t.solid || t.water) bad.push(`Laterne bei ${x},${z} steht in ${t.ch}`);
  }
  if (bad.length) throw new Error(`${lv.name}:\n  ` + bad.join('\n  ') + '\n' + lv.map.map((r, i) => String(i).padStart(2) + ' ' + r).join('\n'));
  return seen.size;
}

function header(results) {
  const H = [];
  H.push('/* levels.h - Nebelfurt: Start, Kreaturen, Gegenstaende, Requisiten, Brunnen, Laternen, Fensterlicht,');
  H.push(' * Kampfplatz und Ausgang der drei Gebiete (PS1-Einheiten, y nach unten, 1 m = 100).');
  H.push(' * Erzeugt von tools/gen-assets/slash-level.js zusammen mit assets/hafen.obj, altstadt.obj, domberg.obj. */');
  H.push('#ifndef LEVELS_H');
  H.push('#define LEVELS_H');
  H.push('');
  H.push('enum { LE_ENEMY, LE_ITEM, LE_PROP, LE_FOUNTAIN };');
  H.push('enum { EK_GEBANNTER, EK_GEBANNTE, EK_HUND, EK_FLEDERMAUS, EK_MOORBRUT, EK_SCHLACHTER, EK_WASSERSPEIER, EK_COUNT };');
  H.push('enum { IT_TINKTUR, IT_OEL, IT_ZEICHEN, IT_COUNT };');
  H.push('enum { PR_FASS, PR_KISTE, PR_GRABSTEIN, PR_GRABKREUZ, PR_RUDERBOOT, PR_TOR, PR_COUNT };');
  H.push('');
  H.push('typedef struct { u_char type, kind; short x, y, z, ang; } LvEnt;');
  H.push('typedef struct { short x, y, z; } LvPoint;');
  H.push('typedef struct {');
  H.push('    short sx, sy, sz, sang;               /* Start                                         */');
  H.push('    short ex0, ez0, ex1, ez1;             /* Ausgang (Rechteck, x/z)                       */');
  H.push('    short ax, az, ar;                     /* Kampfplatz des Endgegners (ar = 0: keiner)    */');
  H.push('    const LvEnt *ents; short nents;');
  H.push('    const LvPoint *lamps; short nlamps;   /* Gaslaternen (Fuss der Laterne)                */');
  H.push('    const LvPoint *glows; short nglows;   /* erleuchtete Fenster                           */');
  H.push('} LvInfo;');
  H.push('');
  const p = (a) => `${a[0]}, ${a[1]}, ${a[2]}`;
  // largest counts over all levels: array sizes in main.c
  const most = (fn) => Math.max(...results.map(fn));
  const count = (r, type) => r.ents.filter((e) => e.type === type).length;
  H.push(`#define LV_MAX_ENEMIES   ${most((r) => count(r, 'LE_ENEMY'))}`);
  H.push(`#define LV_MAX_ITEMS     ${most((r) => count(r, 'LE_ITEM'))}`);
  H.push(`#define LV_MAX_PROPS     ${most((r) => count(r, 'LE_PROP'))}`);
  H.push(`#define LV_MAX_FOUNTAINS ${most((r) => count(r, 'LE_FOUNTAIN'))}`);
  H.push(`#define LV_MAX_LAMPS     ${most((r) => r.lamps.length)}`);
  H.push(`#define LV_MAX_GLOWS     ${most((r) => r.glows.length)}`);
  H.push(`#define LV_TOKENS        ${results.reduce((n, r) => n + r.ents.filter((e) => e.kind === 'IT_ZEICHEN').length, 0)}`);
  H.push('');
  for (const { lv, lamps, glows, ents } of results) {
    const N = lv.name;
    H.push(`/* ---- ${lv.title} ---- */`);
    H.push(`static const LvEnt ${N}Ents[] = {`);
    for (const e of ents) H.push(`    { ${e.type}, ${e.kind}, ${p(e.pos)}, ${e.ang} },`);
    H.push('};');
    H.push(`static const LvPoint ${N}Lamps[] = {`);
    for (const l of lamps) H.push(`    { ${p(ps1(l.px, l.pz))} },`);
    H.push('};');
    H.push(`static const LvPoint ${N}Glows[] = {`);
    for (const g of glows) H.push(`    { ${Math.round(g.x * UNIT)}, ${Math.round(-g.y * UNIT)}, ${Math.round(-g.z * UNIT)} },`);
    if (!glows.length) H.push('    { 0, 0, 0 },');
    H.push('};');
    H.push('');
  }
  H.push('static const LvInfo levelInfo[3] = {');
  for (const { lv, lamps, glows, ents, start, ex, arena } of results) {
    const N = lv.name;
    H.push(`    { ${p(start)}, ${ANG[lv.start[2]]}, ${ex.join(', ')}, ${arena.join(', ')},`);
    H.push(`      ${N}Ents, ${ents.length}, ${N}Lamps, ${lamps.length}, ${N}Glows, ${glows.length} },`);
  }
  H.push('};');
  H.push('');
  H.push('#endif');
  H.push('');
  return H.join('\n');
}

fs.mkdirSync(assetsDir, { recursive: true });
const results = [];
for (const lv of LEVELS) {
  buildMap(lv);
  const reach = check(lv);
  const { obj, faces, lamps, glows } = build(lv);
  fs.writeFileSync(path.join(assetsDir, lv.name + '.obj'), obj);
  fs.writeFileSync(path.join(assetsDir, lv.name + '.mtl'), `# ${lv.title}\nnewmtl tile\nKd 1 1 1\n\nnewmtl deko_wasser\nKd 1 1 1\n`);
  const ents = lv.ents.map(([kind, x, z, a]) => {
    const [type, k] = KINDS[kind] || [];
    if (!type) throw new Error(`${lv.name}: unbekannte Art ${kind}`);
    const t = at(Math.floor(x), Math.floor(z));
    const h = kind === 'ruderboot' ? WATER : t.solid ? 0 : null;
    return { type, kind: k, pos: ps1(x, z, h), ang: a ? ANG[a] : 0 };
  });
  const [ex0, ez0, ex1, ez1] = lv.exit;
  const ex = [ex0 * TS * UNIT, -(ez1 + 1) * TS * UNIT, (ex1 + 1) * TS * UNIT, -ez0 * TS * UNIT];
  const arena = lv.arena ? [Math.round(lv.arena[0] * TS * UNIT), Math.round(-lv.arena[1] * TS * UNIT), Math.round(lv.arena[2] * UNIT)] : [0, 0, 0];
  for (const type of ['LE_ENEMY', 'LE_ITEM']) {
    const n = ents.filter((e) => e.type === type).length;
    if (n > 32) throw new Error(`${lv.name}: mehr als 32 Eintraege vom Typ ${type} (Bitmasken im Spielstand)`);
  }
  results.push({ lv, lamps, glows, ents, start: ps1(lv.start[0], lv.start[1]), ex, arena });
  console.log(`${lv.title}: ${L.cols} x ${L.rows} Felder, ${reach} erreichbar, ${faces} Flaechen, ${lamps.length} Laternen, ${glows.length} Fenster, ${ents.length} Eintraege`);
}
fs.writeFileSync(path.join(assetsDir, 'stadt.png'), encodePng(atlas()));
if (srcDir) fs.writeFileSync(path.join(srcDir, 'levels.h'), header(results));
// optional: lamps and window lights in OBJ space for preview tools
if (debugJson) fs.writeFileSync(debugJson, JSON.stringify(Object.fromEntries(results.map((r) => [r.lv.name, { lamps: r.lamps.map((l) => [l.x, l.y, l.z]), glows: r.glows.map((g) => [g.x, g.y, g.z]) }]))));
