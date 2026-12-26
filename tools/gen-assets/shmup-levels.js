// Generates src/stages.h of the "Shoot'em-up (2D)" template NORDWIND: the maps of the three
// stages as text (one line per row of map corners, 16 wide, row 0 = the end with the boss) and
// the attack waves. The maps come from noise and a few rules; the waves are written by hand below.
//   node tools/gen-assets/shmup-levels.js <template-dir>
'use strict';
const fs = require('fs');
const path = require('path');

const W = 16;
const ROWS = 200;
const ARENA = 18;           // rows 0..17: the boss arena (the camera stops at row 0)

// deterministic noise
function hash(x, y, seed) {
  let h = (x * 374761393 + y * 668265263 + seed * 2147483647) | 0;
  h = Math.imul(h ^ (h >>> 13), 1274126177);
  return ((h ^ (h >>> 16)) >>> 0) / 4294967296;
}
function noise(x, y, seed) {
  const x0 = Math.floor(x), y0 = Math.floor(y), fx = x - x0, fy = y - y0;
  const sx = fx * fx * (3 - 2 * fx), sy = fy * fy * (3 - 2 * fy);
  const h = (i, j) => hash(i, j, seed);
  const a = h(x0, y0) + (h(x0 + 1, y0) - h(x0, y0)) * sx;
  const b = h(x0, y0 + 1) + (h(x0 + 1, y0 + 1) - h(x0, y0 + 1)) * sx;
  return a + (b - a) * sy;
}
let rs = 1;
const rand = () => ((rs = (rs * 1103515245 + 12345) & 0x7fffffff) / 0x7fffffff);

// ---- terrain: level 0, 1 or 2 per corner -------------------------------------------------------
function terrain(fn) {
  const lv = [];
  for (let r = 0; r < ROWS; r++) {
    lv.push([]);
    for (let x = 0; x < W; x++) lv[r].push(fn(x, r));
  }
  // level 2 never touches level 0 directly (there is always a strip of level 1 in between)
  for (let r = 0; r < ROWS; r++) for (let x = 0; x < W; x++) {
    if (lv[r][x] !== 0) continue;
    for (let dy = -1; dy <= 1; dy++) for (let dx = -1; dx <= 1; dx++) {
      const v = lv[r + dy] && lv[r + dy][x + dx];
      if (v === 2) lv[r][x] = 1;
    }
  }
  return lv;
}

function coast(x, r) {      // stage 1: land on the right, ice along the coast and floes on the sea
  let c = 9 + 2.2 * Math.sin(r / 21) + 1.3 * Math.sin(r / 8.3 + 1);
  if (r > 150) c -= (r - 150) / 12;              // the harbour town at the start
  if (r < 44) c += (44 - r) / 3.5;               // towards the end the coast falls back: open sea
  c += (noise(x / 2, r / 2, 11) - 0.5) * 1.6;
  if (x >= c) return 2;
  if (x >= c - 1.5) return 1;
  if (r < ARENA && x > 2 && x < 13) return 0;    // open water for the icebreaker
  if (noise(x / 2.4, r / 2.4, 12) > 0.75) return 1;
  if (r > 64 && r < 126 && noise(x / 3, r / 3, 13) > 0.8) return 2;   // small islands
  return 0;
}

function fjord(x, r) {      // stage 2: a winding river between rock and snowy heights
  const cx = 7.5 + 3.2 * Math.sin(r / 17) + 1.2 * Math.sin(r / 7 + 2);
  let w = 2.3 + 1.0 * Math.sin(r / 11 + 1);
  if (r < 30) w += (30 - r) / 4;                 // the river opens into a lake
  const d = Math.abs(x - cx) - w + (noise(x / 2, r / 2, 21) - 0.5) * 1.4;
  if (d < 0) return 0;
  if (d < 1.8 + noise(x / 3, r / 3, 22) * 2) return 1;
  return 2;
}

function fortressRects() {  // stage 3: compounds of steel plates with armoured walls on a snow field
  rs = 31;
  const plates = [], walls = [];
  let r = ROWS - 8;
  let side = 0;
  while (r > ARENA + 14) {
    const h = 6 + Math.floor(rand() * 5);
    const w = 5 + Math.floor(rand() * 4);
    const c0 = side ? W - w - 1 - Math.floor(rand() * 2) : 1 + Math.floor(rand() * 2);
    plates.push([r - h, r, c0, c0 + w]);
    if (h >= 7 && w >= 6) walls.push([r - h + 2, r - 2, c0 + 2, c0 + w - 2]);
    if (rand() < 0.5) {                           // a smaller platform on the other side
      const c1 = side ? 2 : W - 6;
      plates.push([r - h + 1, r - h + 4, c1, c1 + 3]);
    }
    r -= h + 4 + Math.floor(rand() * 4);
    side ^= 1;
  }
  plates.push([0, ARENA + 2, 1, W - 2]);          // the boss compound
  walls.push([0, 2, 2, W - 3]);
  return { plates, walls };
}
const FORT = fortressRects();
function fortress(x, r) {
  const inside = (list) => list.some(([r0, r1, c0, c1]) => r >= r0 && r <= r1 && x >= c0 && x <= c1);
  if (inside(FORT.walls)) return 2;
  if (inside(FORT.plates)) return 1;
  return 0;
}

// ---- decorations and ground objects -------------------------------------------------------------
function uniform(lv, x, r, rad, ok) {
  for (let dy = -rad; dy <= rad; dy++) for (let dx = -rad; dx <= rad; dx++) {
    const row = lv[r + dy];
    if (!row || row[x + dx] === undefined || !ok(row[x + dx])) return false;
  }
  return true;
}
function build(def) {
  const lv = terrain(def.terrain);
  const map = lv.map((row) => row.map((v) => '.,#'[v]));
  const used = lv.map((row) => row.map(() => false));
  const free = (x, r, rad) => {
    for (let dy = -rad; dy <= rad; dy++) for (let dx = -rad; dx <= rad; dx++) if (used[r + dy] && used[r + dy][x + dx]) return false;
    return true;
  };
  const mark = (x, r, rad) => {
    for (let dy = -rad; dy <= rad; dy++) for (let dx = -rad; dx <= rad; dx++) if (used[r + dy] && used[r + dy][x + dx] !== undefined) used[r + dy][x + dx] = true;
  };
  // objects first (they must not land on a decoration)
  let placed = 0;
  for (const [row0, hint, ch, levels, optional] of def.objects) {
    const big = ch === 'S';
    const ok = (v) => levels.includes(v);
    let done = false;
    // first close to the hint, then (if the terrain has no room there) across the whole row and a few rows further
    const tries = [[6, [0, 1, -1, 2, -2]], [W, [0, 1, -1, 2, -2, 3, -3, 4, -4, 5, -5, 6, -6]]];
    for (const [kmax, drs] of tries) for (let k = 0; k <= kmax && !done; k++) for (const x of [hint - k, hint + k]) for (const dr of drs) {
      const row = row0 + dr;
      if (done || x < 1 || x > W - 2 || row < ARENA || row > ROWS - 4) continue;
      const fits = big ? uniform(lv, x, row, 1, ok) && uniform(lv, x, row - 2, 1, ok) && uniform(lv, x, row + 2, 1, ok) : uniform(lv, x, row, 1, ok);
      if (fits && free(x, row, big ? 3 : 1)) {
        map[row][x] = ch;
        mark(x, row, big ? 3 : 1);
        done = true;
        placed++;
      }
    }
    if (!done && !optional) console.warn(`${def.name}: kein Platz fuer ${ch} in Reihe ${row0} bei Spalte ${hint}`);
  }
  // decorations: every rule is [letter, levels, chance, extra test]
  for (let r = 1; r < ROWS - 1; r++) for (let x = 1; x < W - 1; x++) {
    if (used[r][x] || !free(x, r, 1)) continue;
    for (const [ch, levels, chance, test] of def.decor) {
      if (!uniform(lv, x, r, 1, (v) => levels.includes(v))) continue;
      if (test && !test(x, r, lv)) continue;
      if (hash(x, r, def.seed + ch.charCodeAt(0)) >= chance) continue;
      map[r][x] = ch;
      mark(x, r, 1);
      break;
    }
  }
  return { map: map.map((row) => row.join('')), placed };
}
const near = (lv, x, r, level, rad) => {
  for (let dy = -rad; dy <= rad; dy++) for (let dx = -rad; dx <= rad; dx++) if (lv[r + dy] && lv[r + dy][x + dx] === level) return true;
  return false;
};

// [row, kind, path, x, n, gap, dx, item]
const D = 'E_DRONE', V = 'E_DIVER', S = 'E_SPINNER', G = 'E_GUNSHIP', C = 'E_CARRIER';
const STAGES = [
  {
    name: 'DIE KUESTE', seed: 100, terrain: coast, scroll: 10, clouds: 3, boss: 1,
    legend: 'a Tanne, b/c Haus, d Fels, e Dalben, f Boot, g Steg, h Tank, i Eisbrocken, j Kran',
    decor: [
      ['b', [2], 0.22, (x, r, lv) => r > 140 && near(lv, x, r, 1, 3)],
      ['c', [2], 0.22, (x, r, lv) => r > 140 && near(lv, x, r, 1, 3)],
      ['h', [2], 0.05, (x, r) => r > 140],
      ['j', [2], 0.25, (x, r, lv) => r > 150 && near(lv, x, r, 1, 2)],
      ['a', [2], 0.3, (x, r) => noise(x / 3, r / 3, 5) > 0.5],
      ['d', [2], 0.05],
      ['e', [0], 0.02],
      ['f', [0], 0.025, (x, r, lv) => near(lv, x, r, 1, 2)],
      ['i', [0], 0.03],
    ],
    objects: [
      [178, 12, 'K', [2]], [172, 10, 'T', [2]], [164, 13, 'T', [2]], [156, 11, 'K', [2]], [150, 12, 'T', [1, 2]],
      [142, 13, 'C', [2]], [134, 12, 'T', [2]], [128, 4, 'S', [0]], [120, 12, 'R', [2]], [114, 13, 'T', [2]],
      [106, 12, 'C', [2]], [100, 12, 'T', [2]], [92, 4, 'T', [1, 2]], [88, 3, 'S', [0]], [80, 13, 'K', [2]],
      [72, 12, 'T', [2]], [64, 13, 'T', [1, 2]], [56, 5, 'S', [0]], [48, 13, 'C', [1, 2]], [40, 14, 'T', [1, 2]],
    ],
    waves: [
      [178, D, 'P_SINE', 56, 5, 16, 0], [170, D, 'P_SINE', 168, 5, 16, 0], [163, D, 'P_DOWN', 32, 5, 0, 40],
      [157, C, 'P_SIDE_L', 50, 1, 0, 0, 'I_POWER'], [150, V, 'P_DIVE', 40, 3, 24, 72],
      [143, D, 'P_SWOOP_R', 40, 6, 10, 0], [137, D, 'P_SWOOP_L', 184, 6, 10, 0], [129, G, 'P_STOP', 112, 1, 0, 0],
      [121, S, 'P_STOP', 56, 1, 0, 0], [118, S, 'P_STOP', 168, 1, 0, 0], [110, D, 'P_SINE', 112, 6, 14, 0],
      [104, C, 'P_SIDE_R', 40, 1, 0, 0, 'I_BOMB'], [97, V, 'P_DIVE', 30, 4, 20, 54],
      [90, D, 'P_RISE', 40, 4, 18, 0], [87, D, 'P_RISE', 184, 4, 18, 0], [80, G, 'P_STOP', 60, 1, 0, 0],
      [76, G, 'P_STOP', 164, 1, 0, 0], [68, D, 'P_SWOOP_R', 30, 6, 10, 0], [66, D, 'P_SWOOP_L', 194, 6, 10, 0],
      [58, S, 'P_STOP', 112, 1, 0, 0], [54, V, 'P_DIVE', 50, 5, 16, 30], [46, C, 'P_SIDE_L', 70, 1, 0, 0, 'I_POWER'],
      [40, D, 'P_DOWN', 20, 6, 8, 36], [34, D, 'P_SINE', 80, 6, 12, 0], [30, D, 'P_SINE', 144, 6, 12, 0],
      [24, G, 'P_STOP', 112, 1, 0, 0],
    ],
  },
  {
    name: 'DER FJORD', seed: 200, terrain: fjord, scroll: 11, clouds: 4, boss: 2,
    legend: 'a/b Tanne, c Fels, d Huette, e Gischt, f Mast, g Holzstapel, h Schneefels, i Geroell, j Eisloch',
    decor: [
      ['a', [2], 0.25, (x, r) => noise(x / 3, r / 3, 6) > 0.45],
      ['b', [2], 0.2, (x, r) => noise(x / 3, r / 3, 6) > 0.45],
      ['d', [2], 0.03],
      ['h', [2], 0.04],
      ['j', [2], 0.02],
      ['c', [1], 0.06],
      ['f', [1], 0.02],
      ['g', [1], 0.02],
      ['i', [1], 0.05],
      ['e', [0], 0.08, (x, r, lv) => near(lv, x, r, 1, 2)],
    ],
    objects: [
      [180, 5, 'T', [1]], [176, 10, 'T', [1]], [168, 3, 'K', [2]], [162, 12, 'T', [1]], [156, 8, 'S', [0]],
      [150, 4, 'T', [1]], [144, 11, 'C', [1, 2]], [138, 13, 'K', [2]], [132, 4, 'T', [1]], [128, 11, 'T', [1]],
      [120, 13, 'T', [1]], [114, 2, 'L', [2]], [108, 12, 'T', [1]], [102, 4, 'T', [1]], [96, 13, 'K', [2]],
      [90, 8, 'C', [1, 2]], [84, 11, 'T', [1]], [78, 4, 'T', [1]], [70, 8, 'S', [0]], [64, 12, 'T', [1]],
      [58, 3, 'T', [1]], [52, 13, 'R', [2]], [44, 5, 'T', [1]], [40, 11, 'T', [1]], [34, 8, 'T', [1]],
    ],
    waves: [
      [180, D, 'P_SWOOP_R', 40, 6, 10, 0], [174, D, 'P_SWOOP_L', 184, 6, 10, 0], [167, V, 'P_DIVE', 30, 5, 18, 40],
      [160, C, 'P_SIDE_R', 60, 1, 0, 0, 'I_POWER'], [154, S, 'P_STOP', 60, 1, 0, 0], [152, S, 'P_STOP', 164, 1, 0, 0],
      [145, D, 'P_RISE', 30, 5, 14, 0], [142, D, 'P_RISE', 194, 5, 14, 0], [136, G, 'P_STOP', 70, 1, 0, 0],
      [134, G, 'P_STOP', 154, 1, 0, 0], [126, D, 'P_DOWN', 16, 6, 0, 38], [122, D, 'P_DOWN', 35, 6, 0, 38],
      [116, C, 'P_SIDE_L', 40, 1, 0, 0, 'I_BOMB'], [110, V, 'P_DIVE', 20, 6, 14, 36], [102, S, 'P_STOP', 112, 1, 0, 0],
      [100, D, 'P_SINE', 50, 6, 12, 0], [98, D, 'P_SINE', 174, 6, 12, 0], [90, G, 'P_STOP', 112, 1, 0, 0],
      [86, S, 'P_STOP', 40, 1, 0, 0], [84, S, 'P_STOP', 184, 1, 0, 0], [76, C, 'P_SIDE_R', 50, 1, 0, 0, 'I_LIFE'],
      [70, D, 'P_SWOOP_R', 30, 8, 8, 0], [66, D, 'P_SWOOP_L', 194, 8, 8, 0], [58, V, 'P_DIVE', 40, 4, 16, 48],
      [52, G, 'P_STOP', 60, 1, 0, 0], [50, G, 'P_STOP', 164, 1, 0, 0], [42, D, 'P_RISE', 112, 6, 12, 0],
      [36, C, 'P_SIDE_L', 60, 1, 0, 0, 'I_POWER'], [30, S, 'P_STOP', 112, 1, 0, 0], [26, D, 'P_DOWN', 20, 6, 10, 36],
    ],
  },
  {
    name: 'DIE FESTUNG', seed: 300, terrain: fortress, scroll: 12, clouds: 2, boss: 3,
    legend: 'a Luefter, b Scheinwerfer, c Kisten, d Rohr, e Antenne, f Kuppel, g Warnstreifen, h Schneewehe, i Rohrkreuz, j Luke',
    decor: [
      ['a', [1], 0.08],
      ['b', [1], 0.06],
      ['d', [1], 0.05],
      ['f', [1], 0.04],
      ['g', [1], 0.04],
      ['i', [1], 0.03],
      ['e', [2], 0.12],
      ['j', [2], 0.08],
      ['c', [0], 0.025],
      ['h', [0], 0.05],
    ],
    objects: [],
    waves: [
      [180, D, 'P_SINE', 60, 6, 12, 0], [176, D, 'P_SINE', 164, 6, 12, 0], [170, V, 'P_DIVE', 30, 6, 12, 32],
      [164, G, 'P_STOP', 112, 1, 0, 0], [158, C, 'P_SIDE_L', 50, 1, 0, 0, 'I_POWER'], [152, S, 'P_STOP', 40, 1, 0, 0],
      [150, S, 'P_STOP', 184, 1, 0, 0], [144, D, 'P_SWOOP_R', 30, 8, 8, 0], [140, D, 'P_SWOOP_L', 194, 8, 8, 0],
      [134, G, 'P_STOP', 60, 1, 0, 0], [132, G, 'P_STOP', 164, 1, 0, 0], [126, V, 'P_DIVE', 20, 7, 12, 30],
      [120, D, 'P_RISE', 40, 6, 12, 0], [117, D, 'P_RISE', 184, 6, 12, 0], [112, C, 'P_SIDE_R', 60, 1, 0, 0, 'I_BOMB'],
      [106, S, 'P_STOP', 112, 1, 0, 0], [104, D, 'P_DOWN', 16, 6, 0, 38], [100, D, 'P_DOWN', 35, 6, 0, 38],
      [94, G, 'P_STOP', 40, 1, 0, 0], [92, G, 'P_STOP', 112, 1, 0, 0], [90, G, 'P_STOP', 184, 1, 0, 0],
      [82, C, 'P_SIDE_L', 70, 1, 0, 0, 'I_POWER'], [76, V, 'P_DIVE', 30, 6, 14, 32], [70, S, 'P_STOP', 60, 1, 0, 0],
      [68, S, 'P_STOP', 164, 1, 0, 0], [62, D, 'P_SINE', 112, 8, 10, 0], [56, D, 'P_SWOOP_R', 30, 6, 10, 0],
      [54, D, 'P_SWOOP_L', 194, 6, 10, 0], [48, G, 'P_STOP', 112, 1, 0, 0], [44, C, 'P_SIDE_R', 50, 1, 0, 0, 'I_BOMB'],
      [38, V, 'P_DIVE', 40, 5, 14, 36], [34, S, 'P_STOP', 80, 1, 0, 0], [32, S, 'P_STOP', 144, 1, 0, 0],
    ],
  },
];

// stage 3: turrets on the walls and plates, tanks on the snow between the compounds
(() => {
  const st = STAGES[2];
  rs = 77;
  for (let r = ROWS - 14; r > ARENA + 10; r -= 5 + Math.floor(rand() * 3)) {
    const lvRow = (x) => fortress(x, r);
    const onWall = [];
    const onPlate = [];
    const onSnow = [];
    for (let x = 2; x < W - 2; x++) (lvRow(x) === 2 ? onWall : lvRow(x) === 1 ? onPlate : onSnow).push(x);
    // candidates: the 5th entry marks them optional (no warning if a neighbour already took the spot)
    if (onWall.length) st.objects.push([r, onWall[Math.floor(onWall.length / 2)], 'T', [2], true]);
    else if (onPlate.length) st.objects.push([r, onPlate[Math.floor(rand() * onPlate.length)], 'T', [1], true]);
    if (onSnow.length && rand() < 0.45) st.objects.push([r - 2, onSnow[Math.floor(rand() * onSnow.length)], rand() < 0.5 ? 'K' : 'C', [0], true]);
  }
})();

// ---- output -------------------------------------------------------------------------------------
const dir = path.resolve(process.argv[2] || '.');
fs.mkdirSync(path.join(dir, 'src'), { recursive: true });
const out = [];
out.push(`/* stages.h - Karten und Angriffswellen von NORDWIND.
 * Erzeugt von tools/gen-assets/shmup-levels.js; von Hand weiter bearbeiten geht genauso.
 *
 * Karte: eine Zeile pro Reihe von Eckpunkten (16 breit), Reihe 0 = Ende der Stufe (Boss-Arena),
 * die letzte Reihe = Start. Jede Bodenkachel liegt zwischen vier Eckpunkten und zeigt deren
 * Hoehen; die Kanten sucht sich das Spiel selbst aus (Dual Grid, 16 Kanten-Kacheln pro Hoehe).
 *   .  unten  (Wasser bzw. Schnee)          ,  Mitte (Eis, Fels, Stahlplatten)
 *   #  oben   (Land, Schnee, Mauern)
 *   a-j Verzierung (Bild T_DECO + 0..9 in tilesN.png), Hoehe wie der linke Nachbar
 *   T Geschuetz   K Panzer (faehrt nach unten)   L / R Panzer nach links / rechts
 *   S Kreuzer (auf Wasser, 2x4 Kacheln)   C Kiste mit Gegenstand
 *   (auch bei Gegnern: Hoehe wie der linke Nachbar)
 *
 * Wellen: wenn der obere Bildrand Reihe "row" erreicht, kommen n Gegner der Art "kind" auf der
 * Bahn "path", im Abstand von gap Bildern, jeder dx Pixel weiter rechts. x ist die Startspalte
 * im Spielfeld (0..223), bei P_SIDE_L / P_SIDE_R die Hoehe. item: was der Gegner fallen laesst.
 */
#ifndef STAGES_H
#define STAGES_H

#define MAP_W   ${W}
#define STAGES  ${STAGES.length}

enum { E_DRONE, E_DIVER, E_SPINNER, E_GUNSHIP, E_CARRIER,            /* in der Luft */
       E_TURRET, E_TANK, E_CRUISER, E_CRATE };                       /* am Boden    */
enum { P_DOWN, P_SINE, P_SWOOP_L, P_SWOOP_R, P_STOP, P_SIDE_L, P_SIDE_R, P_DIVE, P_RISE };
enum { I_NONE, I_POWER, I_BOMB, I_LIFE, I_MEDAL, I_SPARK };

typedef struct {
    short  row;
    u_char kind, path;
    short  x;
    u_char n, gap;
    short  dx;
    u_char item;
} Wave;

typedef struct {
    const char        *name;
    const char *const *map;
    short              rows;
    const Wave        *waves;     /* nach row absteigend, Ende: row < 0 */
    short              scroll;    /* Tempo in 1/16 Pixel pro Bild        */
    u_char             clouds;    /* Anzahl Wolken                       */
    u_char             boss;      /* 1 Eisbrecher, 2 Sturmvogel, 3 Kernturm */
} Stage;
`);
STAGES.forEach((st, i) => {
  const { map, placed } = build(st);
  const n = i + 1;
  out.push(`/* ---- Stufe ${n}: ${st.name} (${st.legend}) */`);
  out.push(`static const char *const stage${n}Map[] = {`);
  map.forEach((row, r) => out.push(`    "${row}",${r === 0 ? '   /* 0: Boss-Arena */' : r === ROWS - 1 ? `   /* ${r}: Start */` : r % 20 === 0 ? `   /* ${r} */` : ''}`));
  out.push('};');
  out.push(`static const Wave stage${n}Waves[] = {`);
  st.waves.forEach(([row, kind, p, x, cnt, gap, dx, item]) => out.push(`    { ${String(row).padStart(3)}, ${kind.padEnd(9)}, ${p.padEnd(9)}, ${String(x).padStart(3)}, ${cnt}, ${String(gap).padStart(2)}, ${String(dx).padStart(3)}, ${item || 'I_NONE'} },`));
  out.push('    { -1 }', '};', '');
  console.log(`Stufe ${n} ${st.name}: ${ROWS} Reihen, ${placed} Bodengegner, ${st.waves.length} Wellen`);
});
out.push('static const Stage stages[STAGES] = {');
STAGES.forEach((st, i) => out.push(`    { "${st.name}", stage${i + 1}Map, ${ROWS}, stage${i + 1}Waves, ${st.scroll}, ${st.clouds}, ${st.boss} },`));
out.push('};', '', '#endif', '');
fs.writeFileSync(path.join(dir, 'src', 'stages.h'), out.join('\n'));
console.log('src/stages.h geschrieben');
