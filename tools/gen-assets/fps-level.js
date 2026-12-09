// Level of the first-person shooter template ("Ego-Shooter (3D)"): the island fortress Kap Morra.
//   festung.obj   level for the asset type "Level (OBJ mit Sektoren)": one object per sector,
//                 2 m tiles, every face textured from the atlas, light baked into vertex colours
//   atlas.png     256x256 texture atlas, 16 tiles of 64x64 (one tile = 2 x 2 m)
//   mission.h     start, enemies, pickups, objectives and lamps in PS1 coordinates
//   node tools/gen-assets/fps-level.js <assets-dir> [src-dir]
// The map is painted from rectangles (see buildMap) and printed as ASCII for a quick check.
'use strict';
const fs = require('fs');
const path = require('path');
const { encodePng } = require('../../src/main/convert/png');

const [assetsDir, srcDir] = process.argv.slice(2);
if (!assetsDir) {
  console.error('Aufruf: node tools/gen-assets/fps-level.js <assets-ordner> [src-ordner]');
  process.exit(1);
}

const COLS = 40;
const ROWS = 32;
const TS = 2; // tile size in metres
const UNIT = 128; // PS1 units per metre (asset option "Skalierung")
const WALL_TOP = 5; // height of fortress walls and buildings

let seed = 4711;
const rnd = () => ((seed = (seed * 1103515245 + 12345) & 0x7fffffff) / 0x7fffffff);
const clamp = (v, lo, hi) => (v < lo ? lo : v > hi ? hi : v);
const lerp = (a, b, t) => a + (b - a) * t;

// ------------------------------------------------------------------------------------------
// texture atlas
// ------------------------------------------------------------------------------------------

const TILES = ['stone', 'plaster', 'wood', 'cobble', 'sand', 'dirt', 'metal', 'concrete', 'ceiling', 'crate', 'crate_top', 'sandbag', 'rock', 'stairs', 'water', 'panel'];

function hash(x, y, s) {
  let h = (x * 374761393 + y * 668265263 + s * 2147483647) | 0;
  h = Math.imul(h ^ (h >>> 13), 1274126177);
  return ((h ^ (h >>> 16)) >>> 0) / 4294967295;
}
/** tileable value noise on a 64 pixel tile, period p cells */
function vnoise(x, y, p, s) {
  const fx = (x / 64) * p;
  const fy = (y / 64) * p;
  const x0 = Math.floor(fx);
  const y0 = Math.floor(fy);
  const tx = fx - x0;
  const ty = fy - y0;
  const sx = tx * tx * (3 - 2 * tx);
  const sy = ty * ty * (3 - 2 * ty);
  const g = (i, j) => hash(((i % p) + p) % p, ((j % p) + p) % p, s);
  return lerp(lerp(g(x0, y0), g(x0 + 1, y0), sx), lerp(g(x0, y0 + 1), g(x0 + 1, y0 + 1), sx), sy);
}
function fbm(x, y, s, oct = 4, p = 4) {
  let v = 0;
  let a = 0.5;
  let n = 0;
  for (let o = 0; o < oct; o++) {
    v += vnoise(x, y, p << o, s + o * 17) * a;
    n += a;
    a *= 0.5;
  }
  return v / n;
}
const mix = (c, d, t) => c.map((x, k) => lerp(x, d[k], t));
const shade = (c, f) => c.map((x) => x * f);

const PAINT = {
  stone(x, y) {
    // ashlar blocks: 4 rows of 16 px, offset every other row
    const row = Math.floor(y / 16);
    const off = row % 2 ? 12 : 0;
    const bx = Math.floor((x + off) / 24);
    const lx = (x + off) % 24;
    const ly = y % 16;
    const tint = 0.85 + hash(bx, row, 3) * 0.25;
    let c = shade([118, 116, 108], tint * (0.8 + fbm(x, y, 11) * 0.4));
    const edge = Math.min(lx, 23 - lx, ly, 15 - ly);
    if (edge < 1) c = [52, 50, 46];
    else if (edge < 2) c = shade(c, 0.78);
    else if (ly < 3) c = shade(c, 1.08);
    return c;
  },
  plaster(x, y) {
    let c = shade([196, 188, 166], 0.85 + fbm(x, y, 21) * 0.25);
    if (fbm(x, y, 22, 3, 2) > 0.68) c = shade(c, 0.86); // stains
    if (y >= 44) {
      // dark wainscot with vertical boards
      c = shade([92, 66, 42], 0.8 + fbm(x * 3, y * 0.4, 23) * 0.35);
      if (x % 16 === 0) c = [48, 34, 22];
      if (y === 44 || y === 45) c = [130, 100, 66];
    }
    return c;
  },
  wood(x, y) {
    const plank = Math.floor(y / 11);
    const lx = (x + plank * 23) % 64;
    let c = shade([128, 88, 52], 0.78 + hash(plank, 0, 31) * 0.25);
    c = shade(c, 0.85 + fbm(lx * 0.5, y * 4, 32, 3, 4) * 0.3);
    if (y % 11 === 0) c = [44, 30, 18];
    if (lx === 0 || lx === 40) c = shade(c, 0.6);
    return c;
  },
  cobble(x, y) {
    // cells of a jittered grid: nearest centre wins, distance to the second gives the gap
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
    const gap = d2 - d1;
    let c = shade([112, 106, 98], 0.75 + hash(id, 1, 43) * 0.35);
    c = shade(c, 1.1 - d1 / 22);
    if (gap < 1.6) c = shade([58, 52, 44], 0.9 + fbm(x, y, 44) * 0.2);
    return c;
  },
  sand(x, y) {
    const r = Math.sin((y + fbm(x, y, 51) * 12) * 0.6) * 0.05;
    return shade([190, 168, 124], 0.86 + fbm(x, y, 52) * 0.2 + r + (hash(x, y, 53) - 0.5) * 0.08);
  },
  dirt(x, y) {
    let c = shade([108, 86, 60], 0.75 + fbm(x, y, 61) * 0.45);
    if (hash(x >> 1, y >> 1, 62) > 0.93) c = [140, 130, 116];
    if (fbm(x, y, 63, 3, 2) > 0.66) c = mix(c, [74, 92, 46], 0.6);
    return c;
  },
  metal(x, y) {
    let c = shade([96, 102, 104], 0.86 + fbm(x, y, 71, 2) * 0.18);
    const dx = (x + y) % 8;
    const dy = (x - y + 64) % 8;
    if (dx === 0 || dy === 0) c = shade(c, 1.12);
    if (x % 32 === 0 || y % 32 === 0) c = [44, 46, 48];
    if ((x % 32 === 3 || x % 32 === 28) && (y % 32 === 3 || y % 32 === 28)) c = [150, 152, 150];
    if (fbm(x, y, 72, 3, 2) > 0.7) c = mix(c, [110, 66, 36], 0.5); // rust
    return c;
  },
  concrete(x, y) {
    let c = shade([128, 128, 122], 0.8 + fbm(x, y, 81) * 0.3);
    if (y % 32 === 0) c = shade(c, 0.7); // formwork joints
    if (hash(x, y, 82) > 0.97) c = shade(c, 0.75);
    return c;
  },
  ceiling(x, y) {
    let c = shade([84, 62, 42], 0.7 + fbm(x * 0.4, y * 3, 91, 3, 4) * 0.35);
    if (x % 16 === 0) c = [36, 26, 18];
    if (y >= 26 && y < 38) c = shade([60, 44, 30], 0.9 + fbm(x * 3, y, 92) * 0.2); // beam
    if (y === 26 || y === 37) c = [28, 20, 14];
    return c;
  },
  crate(x, y) {
    let c = shade([150, 112, 64], 0.78 + fbm(x * 0.3, y * 2, 101, 3, 4) * 0.3);
    if (y % 16 === 0) c = shade(c, 0.6);
    const frame = x < 6 || x > 57 || y < 6 || y > 57;
    const diag = Math.abs(x - y) < 4;
    if (frame || diag) c = shade([120, 86, 46], 0.85 + fbm(x, y, 102) * 0.2);
    if (frame && (x === 6 || x === 57 || y === 6 || y === 57)) c = [50, 34, 18];
    // stencil mark
    if (!frame && !diag && x > 34 && x < 52 && y > 12 && y < 22 && (x + y) % 3) c = [40, 36, 30];
    return c;
  },
  crate_top(x, y) {
    let c = shade([156, 118, 70], 0.8 + fbm(x * 2, y * 0.3, 111, 3, 4) * 0.25);
    if (x % 16 === 0) c = [56, 40, 22];
    if (y < 5 || y > 58) c = shade(c, 0.75);
    return c;
  },
  sandbag(x, y) {
    const row = Math.floor(y / 12.8);
    const off = row % 2 ? 11 : 0;
    const lx = (x + off) % 22;
    const ly = y - row * 12.8;
    const bulge = Math.sin((lx / 22) * Math.PI) * Math.sin((ly / 12.8) * Math.PI);
    let c = shade([150, 136, 100], 0.55 + bulge * 0.55 + fbm(x, y, 121) * 0.15);
    if (lx < 1 || ly < 0.8) c = [60, 54, 40];
    return c;
  },
  rock(x, y) {
    const n = fbm(x, y, 131, 5, 4);
    let c = shade([92, 88, 84], 0.6 + n * 0.6);
    if (fbm(x, y * 2, 132, 3, 4) > 0.62) c = shade(c, 0.7);
    if (fbm(x, y, 133, 3, 2) > 0.7) c = mix(c, [70, 84, 52], 0.45); // moss
    return c;
  },
  stairs(x, y) {
    const ly = y % 16;
    let c = shade([126, 124, 116], 0.82 + fbm(x, y, 141) * 0.25);
    if (ly >= 12) c = shade(c, 0.62); // riser in shadow
    if (ly === 0) c = shade(c, 1.15); // nosing
    return c;
  },
  water(x, y) {
    const w = Math.sin((x + fbm(x, y, 151) * 30) * 0.2) * Math.sin((y + fbm(x, y, 152) * 30) * 0.25);
    let c = mix([28, 58, 72], [52, 92, 104], 0.5 + w * 0.5);
    if (w > 0.75) c = [120, 150, 156];
    return c;
  },
  panel(x, y) {
    let c = shade([84, 98, 88], 0.86 + fbm(x, y, 161, 2) * 0.16);
    if (x % 32 === 0 || y === 0 || y === 40) c = [36, 42, 38];
    if (y > 8 && y < 30 && x % 32 > 4 && x % 32 < 28) {
      // instrument panel: dials and switches
      const cx = (x % 32) - 16;
      const cy = y - 19;
      if (Math.hypot(cx + 6, cy) < 5) c = Math.hypot(cx + 6, cy) < 4 ? [200, 196, 170] : [30, 30, 28];
      else if (Math.hypot(cx - 6, cy) < 5) c = Math.hypot(cx - 6, cy) < 4 ? [200, 196, 170] : [30, 30, 28];
      else c = [48, 56, 52];
      if (Math.abs(cx + 6 - cy * 0.5) < 0.8 && Math.hypot(cx + 6, cy) < 3.5) c = [150, 30, 20];
    }
    if (y > 46 && y < 56 && x % 8 > 2 && x % 8 < 6) c = x % 16 < 8 ? [170, 40, 30] : [210, 190, 90];
    return c;
  },
};

function atlas() {
  const W = 256;
  const img = { width: W, height: W, rgba: Buffer.alloc(W * W * 4) };
  TILES.forEach((name, i) => {
    const u0 = (i % 4) * 64;
    const v0 = Math.floor(i / 4) * 64;
    for (let y = 0; y < 64; y++) {
      for (let x = 0; x < 64; x++) {
        const c = PAINT[name](x, y);
        const o = ((v0 + y) * W + u0 + x) * 4;
        for (let k = 0; k < 3; k++) img.rgba[o + k] = clamp(Math.round(c[k]), 0, 255);
        img.rgba[o + 3] = 255;
      }
    }
  });
  return img;
}

// ------------------------------------------------------------------------------------------
// map
// ------------------------------------------------------------------------------------------

const solid = (top = WALL_TOP, m = 'stone') => ({ solid: true, top, m });
const VOID = { solid: true, void: true, top: -Infinity, m: 'stone' }; // outside the map: open sea and sky
let map;
const at = (x, z) => (x >= 0 && z >= 0 && x < COLS && z < ROWS ? map[z][x] : VOID);

function area(x0, z0, x1, z1, props) {
  for (let z = z0; z <= z1; z++) {
    for (let x = x0; x <= x1; x++) {
      const h = props.h ?? 0;
      map[z][x] = { ...props, f: [h, h, h, h] };
    }
  }
}
function wall(x0, z0, x1, z1, top = WALL_TOP, m = 'stone') {
  for (let z = z0; z <= z1; z++) for (let x = x0; x <= x1; x++) map[z][x] = solid(top, m);
}
/** ramp over the rectangle: floor rises from h0 to h1 towards dir ('n', 's', 'e', 'w') */
function ramp(x0, z0, x1, z1, dir, h0, h1, props) {
  for (let z = z0; z <= z1; z++) {
    for (let x = x0; x <= x1; x++) {
      const at2 = (gx, gz) => {
        let t;
        if (dir === 'n') t = (z1 + 1 - gz) / (z1 + 1 - z0);
        else if (dir === 's') t = (gz - z0) / (z1 + 1 - z0);
        else if (dir === 'e') t = (gx - x0) / (x1 + 1 - x0);
        else t = (x1 + 1 - gx) / (x1 + 1 - x0);
        return lerp(h0, h1, t);
      };
      map[z][x] = { ...props, ramp: true, f: [at2(x, z), at2(x + 1, z), at2(x, z + 1), at2(x + 1, z + 1)] };
    }
  }
}

// area types
const OUT = (s, fm, wm = 'stone', h = 0) => ({ s, fm, wm, out: true, h });
const IN = (s, fm, wm, cm, ceil, h = 0, roof = WALL_TOP) => ({ s, fm, wm, cm, ceil, h, roof });
const DOOR = (s, fm, h = 0, ceil = 2.4, wm = 'stone', roof = WALL_TOP) => ({ s, fm, wm, cm: 'stone', ceil, h, roof, door: true });

const ENT = { start: null, enemies: [], pickups: [], goals: [], lamps: [], boat: null, props: [] };

function buildMap() {
  map = Array.from({ length: ROWS }, () => Array.from({ length: COLS }, () => solid()));

  // --- beach cove (south), rock all around, the sea beyond row 30 ---
  wall(0, 22, COLS - 1, ROWS - 1, 3, 'rock');
  area(5, 26, 25, 29, OUT('strand', 'sand', 'rock', -3));
  area(3, 27, 4, 29, OUT('strand', 'sand', 'rock', -3));
  area(26, 27, 28, 29, OUT('strand', 'sand', 'rock', -3));
  area(2, 30, 30, 31, { ...OUT('strand', 'water', 'rock', -3.5), water: true });
  // path up to the gate
  ramp(15, 23, 18, 25, 'n', -3, 0, OUT('pfad', 'dirt', 'rock'));

  // --- fortress ---
  // courtyard
  area(10, 10, 27, 14, OUT('hof_nord', 'cobble'));
  area(10, 15, 27, 18, OUT('hof_sued', 'cobble'));
  // cover: crate stacks and sandbag walls
  const block = (x, z, s, kind) => {
    map[z][x] = kind === 'crate'
      ? { ...OUT(s, 'crate_top'), h: 1.25, f: [1.25, 1.25, 1.25, 1.25], rm: 'crate', block: true }
      : { ...OUT(s, 'sandbag'), h: 0.9, f: [0.9, 0.9, 0.9, 0.9], rm: 'sandbag', block: true };
  };
  block(13, 17, 'hof_sued', 'crate');
  block(14, 17, 'hof_sued', 'crate');
  block(22, 16, 'hof_sued', 'sandbag');
  block(23, 16, 'hof_sued', 'sandbag');
  block(24, 16, 'hof_sued', 'sandbag');
  block(19, 12, 'hof_nord', 'crate');
  block(25, 11, 'hof_nord', 'crate');
  block(12, 12, 'hof_nord', 'sandbag');
  block(13, 12, 'hof_nord', 'sandbag');

  // gate tunnel and guard room
  area(16, 19, 17, 22, IN('tor', 'cobble', 'stone', 'stone', 4));
  area(11, 20, 14, 22, IN('wache', 'wood', 'plaster', 'ceiling', 3));
  area(15, 21, 15, 21, DOOR('wache', 'wood'));

  // barracks: corridor, dormitory, canteen
  area(7, 9, 8, 19, IN('kaserne', 'wood', 'plaster', 'ceiling', 3));
  area(2, 9, 5, 13, IN('schlafsaal', 'wood', 'plaster', 'ceiling', 3));
  area(2, 15, 5, 19, IN('kantine', 'wood', 'plaster', 'ceiling', 3));
  area(6, 11, 6, 11, DOOR('schlafsaal', 'wood'));
  area(6, 17, 6, 17, DOOR('kantine', 'wood'));
  area(9, 14, 9, 14, DOOR('kaserne', 'cobble'));

  // gun platform north (+1.5 m) with ramp and parapet; radio room to the west
  area(14, 3, 21, 9, OUT('geschuetz', 'metal', 'stone', 1.5));
  ramp(16, 8, 19, 9, 'n', 0, 1.5, OUT('hof_nord', 'stairs'));
  wall(13, 2, 22, 2, 2.6, 'stone');
  wall(22, 3, 22, 7, 2.6, 'stone');
  area(9, 3, 12, 6, IN('funkraum', 'concrete', 'panel', 'concrete', 2.8, 1.5));
  area(13, 5, 13, 5, DOOR('funkraum', 'metal', 1.5));

  // bunker: hall, ramp down, ammo store
  area(29, 13, 32, 17, IN('bunker', 'concrete', 'concrete', 'concrete', 2.6));
  area(28, 15, 28, 15, DOOR('bunker', 'concrete'));
  ramp(30, 9, 31, 12, 'n', 0, -3, IN('bunker_rampe', 'stairs', 'concrete', 'concrete', 2.6));
  area(28, 3, 35, 8, IN('lager', 'concrete', 'concrete', 'concrete', 3, -3));
}

// ------------------------------------------------------------------------------------------
// entities (tile coordinates -> PS1 units; y = floor height)
// ------------------------------------------------------------------------------------------

const ps1 = (tx, tz, h = null) => {
  const t = at(Math.floor(tx), Math.floor(tz));
  const y = h ?? (t.solid ? 0 : t.f.reduce((a, b) => a + b, 0) / 4);
  return [Math.round(tx * TS * UNIT), Math.round(-y * UNIT), Math.round(-tz * TS * UNIT)];
};
// angle: 0 = north (+z in PS1), 1024 = east
const ANG = { n: 0, e: 1024, s: 2048, w: 3072, ne: 512, se: 1536, sw: 2560, nw: 3584 };

function placeEntities() {
  ENT.start = { pos: ps1(13.5, 28.5), ang: 430 }; // looking up the path to the gate
  ENT.boat = { pos: ps1(9.5, 30.6, -3.5), ang: ANG.e };
  // enemies: tile x, tile z, facing, weapon (0 = Karabiner, 1 = MP), patrol target (tile) or null
  const E = [
    [16.5, 23.4, 's', 0, null], // sentry on the path
    [17, 21.5, 's', 1, null], // gate
    [12, 21, 'e', 0, null], // guard room
    [13.8, 20.6, 's', 0, null],
    [12, 16, 'e', 0, [21, 18.5]], // courtyard south, patrol
    [25, 18.5, 'w', 1, null],
    [20.5, 15, 's', 0, null],
    [11, 11, 'e', 0, [24, 13.5]], // courtyard north, patrol
    [26.5, 12.5, 'w', 0, null],
    [15, 4.5, 's', 0, null], // gun platform
    [20.5, 6, 'w', 1, null],
    [10, 4, 'e', 0, null], // radio room
    [7.5, 10, 's', 0, [8, 18.5]], // barracks corridor
    [3, 10, 'e', 0, null], // dormitory
    [4.5, 12.5, 'n', 1, null],
    [3, 17, 'e', 0, null], // canteen
    [5, 19, 'n', 0, null],
    [30, 14, 's', 1, null], // bunker
    [32, 17, 'w', 0, null],
    [29, 5, 'e', 0, null], // ammo store
    [34.5, 7, 'w', 1, null],
  ];
  for (const [x, z, f, w, p] of E) {
    ENT.enemies.push({ pos: ps1(x, z), ang: ANG[f], weapon: w, patrol: p ? ps1(p[0], p[1]) : null });
  }
  // pickups: 0 = Verbandskasten, 1 = Munition, 2 = Granaten
  const P = [
    [13.5, 21.5, 1], [2.5, 12.5, 0], [5.5, 15.5, 1], [5.5, 18.5, 2],
    [26.5, 10.5, 1], [11.5, 3.5, 0], [32.5, 13.5, 0], [35.5, 3.5, 1], [28.5, 8.5, 2], [21.5, 9.5, 1],
  ];
  for (const [x, z, k] of P) ENT.pickups.push({ pos: ps1(x, z), kind: k });
  // objectives: 0 = gun, 1 = ammo store, 2 = radio, 3 = boat
  ENT.goals.push({ pos: ps1(17.5, 4.2), kind: 0 });
  ENT.goals.push({ pos: ps1(32, 3.4), kind: 1 });
  ENT.goals.push({ pos: ps1(9.4, 4.5), kind: 2 });
  ENT.goals.push({ pos: ps1(10.5, 29.3), kind: 3 });
  // props drawn by the game: 0 = gun (cannon), 1 = radio set, 2 = ammo cache
  ENT.props.push({ pos: ps1(17.5, 3.5), ang: ANG.n, kind: 0 });
  ENT.props.push({ pos: ps1(9.3, 4.5), ang: ANG.e, kind: 1 });
  ENT.props.push({ pos: ps1(32, 3.3), ang: ANG.s, kind: 2 });
}

// lamps for the baked light: tile x, tile z, height above floor, colour, radius in m
function lamps() {
  const warm = [1.0, 0.78, 0.5];
  const cold = [0.62, 0.78, 0.74];
  const L = [
    [8, 11, 2.7, warm, 7], [8, 17, 2.7, warm, 7], [4, 11, 2.7, warm, 7], [4, 17, 2.7, warm, 7],
    [13, 21.5, 2.7, warm, 6], [17, 21.5, 3.6, warm, 6],
    [11, 5, 2.6, [0.7, 0.9, 0.7], 6],
    [31, 15, 2.4, cold, 7], [31, 10.5, 1.5, cold, 5], [30, 5, 2.7, cold, 7], [34, 6, 2.7, cold, 6],
    [10.6, 10.6, 4.2, warm, 9], [27.4, 18.4, 4.2, warm, 9], [27.4, 10.6, 4.2, warm, 8], [10.6, 18.4, 4.2, warm, 8],
  ];
  return L.map(([x, z, hgt, col, r]) => {
    const t = at(Math.floor(x), Math.floor(z));
    const base = t.solid ? 0 : Math.max(...t.f);
    return { x: x * TS, z: z * TS, y: base + hgt, col, r };
  });
}

// ------------------------------------------------------------------------------------------
// geometry
// ------------------------------------------------------------------------------------------

const AMBIENT_OUT = [0.5, 0.52, 0.62];
const AMBIENT_IN = [0.3, 0.28, 0.27];
const SUN = { dir: norm([-0.72, 0.42, 0.35]), col: [0.75, 0.52, 0.34] }; // towards the sun (OBJ space), low in the west

function norm(v) {
  const l = Math.hypot(...v);
  return v.map((x) => x / l);
}

/** height at grid corner (gx, gz) of tile t */
const fh = (t, gx, gz, x, z) => t.f[(gz - z) * 2 + (gx - x)];
const ceilAt = (t, k) => (t.out ? null : t.f[k] + t.ceil);

function blockerHeight(x, z) {
  // world metres -> tile
  const t = at(Math.floor(x / TS), Math.floor(z / TS));
  if (t.solid) return t.top;
  if (!t.out) return t.roof;
  return Math.max(...t.f);
}

function sunShadow(p) {
  const step = 0.25;
  const h = Math.hypot(SUN.dir[0], SUN.dir[2]);
  const tan = SUN.dir[1] / h;
  const dx = (SUN.dir[0] / h) * step;
  const dz = (SUN.dir[2] / h) * step;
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
  // 2D: the line from the lamp to the point (stopped 0.15 m short) must not cross solid tiles
  const dx = p[0] - l.x;
  const dz = p[2] - l.z;
  const len = Math.hypot(dx, dz);
  const n = Math.ceil(len / 0.2);
  for (let i = 1; i < n; i++) {
    const t = (i / n) * Math.max(0, (len - 0.15) / len);
    const tl = at(Math.floor((l.x + dx * t) / TS), Math.floor((l.z + dz * t) / TS));
    if (tl.solid) return false;
    if (!tl.out && tl.f && l.y < Math.min(...tl.f)) return false;
  }
  return true;
}

function build() {
  const LAMPS = lamps();
  const verts = []; // [x, y, z]
  const vindex = new Map();
  const vcol = []; // accumulated colours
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

  /** colour of one corner of a face with normal n */
  const light = (p, n, outdoor, ao) => {
    const amb = outdoor ? AMBIENT_OUT : AMBIENT_IN;
    let c = amb.map((x) => x * (0.82 + 0.18 * (n[1] > 0.5 ? 1 : n[1] < -0.5 ? 0.6 : 0.85)));
    if (outdoor) {
      const lam = Math.max(0, n[0] * SUN.dir[0] + n[1] * SUN.dir[1] + n[2] * SUN.dir[2]);
      if (lam > 0) {
        const s = sunShadow(p);
        c = c.map((x, k) => x + SUN.col[k] * lam * s);
      }
    }
    for (const l of LAMPS) {
      const d = Math.hypot(p[0] - l.x, p[1] - l.y, p[2] - l.z);
      if (d >= l.r) continue;
      const dir = [(l.x - p[0]) / d, (l.y - p[1]) / d, (l.z - p[2]) / d];
      const lam = 0.3 + 0.7 * Math.max(0, n[0] * dir[0] + n[1] * dir[1] + n[2] * dir[2]);
      const fall = (1 - d / l.r) ** 2;
      if (!lampVisible(l, p)) continue;
      c = c.map((x, k) => x + l.col[k] * fall * lam * 1.3);
    }
    const grit = 0.94 + rnd() * 0.08;
    return c.map((x) => clamp(x * ao * grit, 0, 1.9));
  };

  /**
   * Quad or triangle; pts in OBJ space (counter-clockwise from the front), texel uvs per corner,
   * n = outward normal, ao per corner.
   */
  const face = (sector, pts, tex, tuv, n, outdoor, ao = null) => {
    const ti = TILES.indexOf(tex);
    if (ti < 0) throw new Error('Textur fehlt: ' + tex);
    const u0 = (ti % 4) * 64;
    const v0 = Math.floor(ti / 4) * 64;
    const ids = pts.map((p, k) => {
      const i = vid(p);
      const c = light(p, n, outdoor, ao ? ao[k] : 1);
      for (let j = 0; j < 3; j++) vcol[i][j] += c[j];
      vcol[i][3]++;
      return i + 1;
    });
    const t = tuv.map(([u, v]) => uvid(u0 + clamp(Math.round(u), 0, 63), v0 + clamp(Math.round(v), 0, 63)));
    if (!groups.has(sector)) groups.set(sector, { faces: [], mat: null });
    const g = groups.get(sector);
    const mat = tex === 'water' ? 'deko_wasser' : 'tile'; // water: drawn, but no floor to stand on
    if (mat !== g.mat) g.faces.push(`usemtl ${mat}`);
    g.mat = mat;
    g.faces.push('f ' + ids.map((v, k) => `${v}/${t[k]}`).join(' '));
  };

  // number of solid (or raised) tiles around grid corner -> ambient occlusion for floors
  const cornerAO = (gx, gz, h) => {
    let n = 0;
    for (const [dx, dz] of [[-1, -1], [0, -1], [-1, 0], [0, 0]]) {
      const t = at(gx + dx, gz + dz);
      if (t.solid || (t.f && Math.min(...t.f) > h + 0.3)) n++;
    }
    return 1 - 0.14 * n;
  };

  /** vertical wall strip along an edge from bottom (b0, b1) to top (t0, t1), facing n, pieces <= 2 m */
  const wallStrip = (sector, p0, p1, b0, b1, t0, t1, n, tex, outdoor) => {
    const lo = Math.min(b0, b1); // bands of 2 m from the bottom of the wall
    const hi = Math.max(t0, t1);
    for (let L = lo; L < hi - 1e-6; L += 2) {
      const y = [clamp(b0, L, L + 2), clamp(b1, L, L + 2), clamp(t1, L, L + 2), clamp(t0, L, L + 2)];
      // clip: bottom at least b, top at most t
      const bb0 = Math.max(b0, L);
      const bb1 = Math.max(b1, L);
      const tt0 = Math.min(t0, L + 2);
      const tt1 = Math.min(t1, L + 2);
      if (tt0 - bb0 < 1e-4 && tt1 - bb1 < 1e-4) continue;
      y[0] = bb0;
      y[1] = bb1;
      y[2] = Math.max(tt1, bb1);
      y[3] = Math.max(tt0, bb0);
      const P = [[p0[0], y[0], p0[1]], [p1[0], y[1], p1[1]], [p1[0], y[2], p1[1]], [p0[0], y[3], p0[1]]];
      // texel rows: the lowest band stands on the floor (row 63 at the bottom, e.g. wainscot),
      // higher bands start at the top of the tile
      const pieceTop = Math.max(y[2], y[3]);
      const V = (yy) => (L === lo ? L + 2 - yy : pieceTop - yy) * 31.5;
      const T = [[0, V(y[0])], [63, V(y[1])], [63, V(y[2])], [0, V(y[3])]];
      const aoW = [y[0] - b0 < 0.01 ? 0.8 : 1, y[1] - b1 < 0.01 ? 0.8 : 1, 1, 1];
      if (Math.abs(y[2] - y[1]) < 1e-4) face(sector, [P[0], P[1], P[3]], tex, [T[0], T[1], T[3]], n, outdoor, [aoW[0], aoW[1], 1]);
      else if (Math.abs(y[3] - y[0]) < 1e-4) face(sector, [P[0], P[1], P[2]], tex, [T[0], T[1], T[2]], n, outdoor, [aoW[0], aoW[1], 1]);
      else face(sector, P, tex, T, n, outdoor, aoW);
    }
  };

  const capped = new Set();
  for (let z = 0; z < ROWS; z++) {
    for (let x = 0; x < COLS; x++) {
      const t = map[z][x];
      if (t.solid) continue;
      const X0 = x * TS;
      const X1 = X0 + TS;
      const Z0 = z * TS;
      const Z1 = Z0 + TS;
      const out = !!t.out;
      // floor (OBJ: y up; corners NW, NE, SW, SE = f[0..3]); counter-clockwise from above
      const fNW = [X0, t.f[0], Z0];
      const fNE = [X1, t.f[1], Z0];
      const fSW = [X0, t.f[2], Z1];
      const fSE = [X1, t.f[3], Z1];
      const fn = norm([t.f[0] - t.f[1], TS, t.f[0] - t.f[2]]);
      const ao = [cornerAO(x, z, t.f[0]), cornerAO(x, z + 1, t.f[2]), cornerAO(x + 1, z + 1, t.f[3]), cornerAO(x + 1, z, t.f[1])];
      face(t.s, [fNW, fSW, fSE, fNE], t.fm, [[0, 0], [0, 63], [63, 63], [63, 0]], fn, out, t.block ? null : ao);
      // ceiling (counter-clockwise from below)
      if (!out) {
        const c = t.f.map((h) => h + t.ceil);
        face(t.s, [[X0, c[0], Z0], [X1, c[1], Z0], [X1, c[3], Z1], [X0, c[2], Z1]], t.cm, [[0, 0], [63, 0], [63, 63], [0, 63]], [0, -1, 0], false);
      }
      // edges: [neighbour dx, dz, corner a, corner b (indices into f), points, inward normal]
      const edges = [
        [0, -1, 0, 1, [X0, Z0], [X1, Z0], [0, 0, 1]], // north edge, wall faces south (+z)
        [1, 0, 1, 3, [X1, Z0], [X1, Z1], [-1, 0, 0]], // east
        [0, 1, 3, 2, [X1, Z1], [X0, Z1], [0, 0, -1]], // south
        [-1, 0, 2, 0, [X0, Z1], [X0, Z0], [1, 0, 0]], // west
      ];
      for (const [dx, dz, ka, kb, pa, pb, n] of edges) {
        const nb = at(x + dx, z + dz);
        const b0 = t.f[ka];
        const b1 = t.f[kb];
        const top0 = out ? Infinity : t.f[ka] + t.ceil;
        const top1 = out ? Infinity : t.f[kb] + t.ceil;
        // wall points run right-to-left seen from inside: p0 = pb? keep counter-clockwise from the front:
        // looking at the wall from the tile, pa is on the left for north edge? compute orientation below
        const emit = (B0, B1, T0, T1, tex) => {
          // order so that the face is counter-clockwise seen from the tile (normal n)
          const e = [pb[0] - pa[0], 0, pb[1] - pa[1]];
          const up = [0, 1, 0];
          const nn = [e[1] * up[2] - e[2] * up[1], e[2] * up[0] - e[0] * up[2], e[0] * up[1] - e[1] * up[0]];
          if (nn[0] * n[0] + nn[2] * n[2] > 0) wallStrip(t.s, pa, pb, B0, B1, T0, T1, n, tex, out);
          else wallStrip(t.s, pb, pa, B1, B0, T1, T0, n, tex, out);
        };
        if (nb.void) continue;
        if (nb.solid) {
          // indoors the wall always reaches the ceiling; outdoors it ends at the top of the solid tile
          const T0 = out ? nb.top : top0;
          const T1 = out ? nb.top : top1;
          if (T0 > b0 + 1e-4 || T1 > b1 + 1e-4) emit(b0, b1, T0, T1, nb.m === 'rock' ? 'rock' : t.wm);
          // cap on low solid tiles (parapets, rock edges below eye level)
          const key = `${x + dx},${z + dz}`;
          if (!capped.has(key) && nb.top - Math.max(...t.f) < 2.2 && nb.top < WALL_TOP) {
            capped.add(key);
            const cx0 = (x + dx) * TS;
            const cz0 = (z + dz) * TS;
            const y = nb.top;
            face(t.s, [[cx0, y, cz0], [cx0, y, cz0 + TS], [cx0 + TS, y, cz0 + TS], [cx0 + TS, y, cz0]], nb.m === 'rock' ? 'rock' : 'stone', [[0, 0], [0, 63], [63, 63], [63, 0]], [0, 1, 0], out);
          }
          continue;
        }
        // neighbour open: floor step (riser) if the neighbour is higher
        const nbCorner = (k) => {
          const gx = (k & 1) + x;
          const gz = (k >> 1) + z;
          return nb.f[(gz - (z + dz)) * 2 + (gx - (x + dx))];
        };
        const nf0 = nbCorner(ka);
        const nf1 = nbCorner(kb);
        if (nf0 > b0 + 1e-4 || nf1 > b1 + 1e-4) {
          emit(b0, b1, Math.min(Math.max(nf0, b0), top0), Math.min(Math.max(nf1, b1), top1), nb.rm || t.wm);
        }
        // upper wall: neighbour's ceiling lower than ours (door lintel, facade above a doorway)
        const nTop0 = nb.out ? Infinity : nbCorner(ka) + nb.ceil;
        const nTop1 = nb.out ? Infinity : nbCorner(kb) + nb.ceil;
        if (nTop0 < top0 - 1e-4 || nTop1 < top1 - 1e-4) {
          const T0 = out ? nb.roof : top0;
          const T1 = out ? nb.roof : top1;
          if (T0 > nTop0 + 1e-4 || T1 > nTop1 + 1e-4) emit(nTop0, nTop1, T0, T1, t.wm);
        }
      }
    }
  }

  // OBJ text: vertex colours = average of the corner colours
  const L = ['# Kap Morra - generated by PS1 IDE (tools/gen-assets/fps-level.js), y up, 1 unit = 1 m', 'mtllib festung.mtl'];
  verts.forEach((p, i) => {
    const c = vcol[i];
    const k = c[3] || 1;
    L.push(`v ${p.map((x) => +x.toFixed(3)).join(' ')} ${(c[0] / k).toFixed(3)} ${(c[1] / k).toFixed(3)} ${(c[2] / k).toFixed(3)}`);
  });
  for (const t of uvs) L.push(`vt ${t.map((x) => +x.toFixed(5)).join(' ')}`);
  for (const [s, g] of groups) L.push(`o ${s}`, ...g.faces);
  return { obj: L.join('\n') + '\n', faces: [...groups.values()].reduce((n, g) => n + g.faces.filter((l) => l.startsWith('f ')).length, 0), lamps: LAMPS };
}

function ascii() {
  const ch = (t) => {
    if (t.solid) return t.m === 'rock' ? ':' : t.top < WALL_TOP ? '_' : '#';
    if (t.water) return '~';
    if (t.block) return t.rm === 'crate' ? 'C' : 'S';
    if (t.ramp) return '/';
    if (t.door) return 'D';
    return t.out ? '.' : t.s[0];
  };
  return map.map((row) => row.map(ch).join('')).join('\n');
}

function missionHeader(lampList) {
  const L = [];
  L.push('/* mission.h - Kap Morra: Start, Gegner, Gegenstaende und Ziele (PS1-Einheiten, y nach unten).');
  L.push(' * Erzeugt von tools/gen-assets/fps-level.js zusammen mit assets/festung.obj. */');
  L.push('#ifndef MISSION_H');
  L.push('#define MISSION_H');
  L.push('');
  L.push('typedef struct { short x, y, z, ang; } MPos;');
  L.push('typedef struct { short x, y, z, ang, weapon, px, pz; } MEnemy;   /* px/pz: Patrouillenziel (0/0 = keins) */');
  L.push('typedef struct { short x, y, z, kind; } MItem;');
  L.push('');
  const p = (e) => `${e.pos[0]}, ${e.pos[1]}, ${e.pos[2]}`;
  L.push(`static const MPos missionStart = { ${p(ENT.start)}, ${ENT.start.ang} };`);
  L.push(`static const MPos missionBoat = { ${p(ENT.boat)}, ${ENT.boat.ang} };`);
  L.push('');
  L.push(`#define MISSION_ENEMIES ${ENT.enemies.length}`);
  L.push('static const MEnemy missionEnemies[MISSION_ENEMIES] = {');
  for (const e of ENT.enemies) L.push(`    { ${p(e)}, ${e.ang}, ${e.weapon}, ${e.patrol ? e.patrol[0] : 0}, ${e.patrol ? e.patrol[2] : 0} },`);
  L.push('};');
  L.push('');
  L.push('/* 0 = Verbandskasten, 1 = Munition, 2 = Granaten */');
  L.push(`#define MISSION_PICKUPS ${ENT.pickups.length}`);
  L.push('static const MItem missionPickups[MISSION_PICKUPS] = {');
  for (const e of ENT.pickups) L.push(`    { ${p(e)}, ${e.kind} },`);
  L.push('};');
  L.push('');
  L.push('/* Ziele: 0 = Geschuetz, 1 = Munitionslager, 2 = Funkgeraet, 3 = Boot */');
  L.push(`#define MISSION_GOALS ${ENT.goals.length}`);
  L.push('static const MItem missionGoals[MISSION_GOALS] = {');
  for (const e of ENT.goals) L.push(`    { ${p(e)}, ${e.kind} },`);
  L.push('};');
  L.push('');
  L.push('/* Kulisse: 0 = Geschuetz, 1 = Funkgeraet, 2 = Munitionskisten */');
  L.push(`#define MISSION_PROPS ${ENT.props.length}`);
  L.push('static const MPos missionProps[MISSION_PROPS] = {');
  for (const e of ENT.props) L.push(`    { ${p(e)}, ${e.ang} },   /* ${['Geschuetz', 'Funkgeraet', 'Munition'][e.kind]} */`);
  L.push('};');
  L.push('');
  L.push(`#define MISSION_LAMPS ${lampList.length}`);
  L.push('static const MItem missionLamps[MISSION_LAMPS] = {   /* kind: 0 = warm, 1 = kalt */');
  for (const l of lampList) L.push(`    { ${Math.round(l.x * UNIT)}, ${Math.round(-l.y * UNIT)}, ${Math.round(-l.z * UNIT)}, ${l.col[2] > 0.6 ? 1 : 0} },`);
  L.push('};');
  L.push('');
  L.push('#endif');
  L.push('');
  return L.join('\n');
}

buildMap();
placeEntities();
const { obj, faces, lamps: lampList } = build();
console.log(ascii());
fs.mkdirSync(assetsDir, { recursive: true });
fs.writeFileSync(path.join(assetsDir, 'festung.obj'), obj);
fs.writeFileSync(path.join(assetsDir, 'festung.mtl'), '# Kap Morra\nnewmtl tile\nKd 1 1 1\n\nnewmtl deko_wasser\nKd 1 1 1\n');
fs.writeFileSync(path.join(assetsDir, 'atlas.png'), encodePng(atlas()));
if (srcDir) fs.writeFileSync(path.join(srcDir, 'mission.h'), missionHeader(lampList));
console.log(`festung.obj: ${faces} Flaechen; atlas.png 256x256`);
