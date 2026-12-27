// The nine holes of the mini golf template SOMMERBAHN, written to src/holes.h.
//   node tools/gen-assets/golf-holes.js <template-dir> [--print]
// Every hole is a grid of tiles (32 units wide) (one character each) plus a height for every tile corner,
// so slopes, hills and bowls come from the corners. --print shows the maps and heights.
//
// Characters:  (space) lawn outside the course   # wall    . carpet   , carpet (second colour)
//              s sand    ~ water (a stroke penalty)    w wooden bridge   @ tee   O hole
//              A B C D   diagonal wall: the solid half lies north-west, north-east, south-west,
//                        south-east of the tile's diagonal
//              b bumper post (bounces harder)   M solid but not drawn (the windmill stands there)
// Decoration on lawn tiles: T tree, Y fir, k bush, f flowers, P bench, L lamp
'use strict';
const fs = require('fs');
const path = require('path');

const T = 32;

class Hole {
  constructor(name, par, w, h) {
    this.name = name;
    this.par = par;
    this.w = w;
    this.h = h;
    this.map = Array.from({ length: h }, () => Array(w).fill(' '));
    this.hgt = Array.from({ length: h + 1 }, () => Array(w + 1).fill(0));
    this.objs = [];
  }
  rect(c0, r0, c1, r1, ch = '.') {
    for (let r = r0; r <= r1; r++) for (let c = c0; c <= c1; c++) this.map[r][c] = ch;
    return this;
  }
  set(c, r, ch) { this.map[r][c] = ch; return this; }
  /** heights of the corners in [c0..c1] x [r0..r1] (corner indices) set by fn(c, r) (in units) */
  heights(c0, r0, c1, r1, fn) {
    for (let r = r0; r <= r1; r++) for (let c = c0; c <= c1; c++) this.hgt[r][c] = fn(c, r);
    return this;
  }
  /** ramp along the rows: corner row ra has height a, row rb height b, linear between; rows past rb keep b */
  rampRows(c0, c1, ra, rb, a, b, rest = true) {
    const lo = Math.min(ra, rb);
    const hi = Math.max(ra, rb);
    for (let r = 0; r <= this.h; r++) {
      let v;
      if (r >= lo && r <= hi) v = a + ((b - a) * (r - ra)) / (rb - ra);
      else if (!rest) continue;
      else v = (rb > ra ? r > rb : r < rb) ? b : a;
      for (let c = c0; c <= c1; c++) this.hgt[r][c] = Math.round(v);
    }
    return this;
  }
  /** soft bump (positive) or dip (negative) around corner (cx, cr), radius in tiles */
  bump(cx, cr, radius, height, sx = 1, sz = 1) {
    for (let r = 0; r <= this.h; r++)
      for (let c = 0; c <= this.w; c++) {
        const d = Math.hypot((c - cx) / sx, (r - cr) / sz) / radius;
        if (d < 1) this.hgt[r][c] += Math.round(height * (0.5 + 0.5 * Math.cos(Math.PI * d)));
      }
    return this;
  }
  /** a moving obstacle; x, z in tiles (centre of the course grid, fractions allowed) */
  obj(o) { this.objs.push(o); return this; }
  /** walls round every playable tile (8 neighbours), then decoration on the lawn */
  finish(decor = '', seed = 1) {
    const play = (c, r) => c >= 0 && r >= 0 && c < this.w && r < this.h && !' #ABCDMTYkfPL'.includes(this.map[r][c]);
    for (let r = 0; r < this.h; r++)
      for (let c = 0; c < this.w; c++) {
        if (this.map[r][c] !== ' ') continue;
        let near = false;
        for (let dr = -1; dr <= 1; dr++) for (let dc = -1; dc <= 1; dc++) if (play(c + dc, r + dr)) near = true;
        if (near) this.map[r][c] = '#';
      }
    // corners that only touch walls or lawn take the height of the nearest playable corner,
    // so wall tops stay level with the course
    const touch = (c, r) => [[c - 1, r - 1], [c, r - 1], [c - 1, r], [c, r]].some(([x, y]) => play(x, y));
    const known = Array.from({ length: this.h + 1 }, (_, r) => Array.from({ length: this.w + 1 }, (_, c) => touch(c, r)));
    for (let pass = 0; pass < this.w + this.h; pass++) {
      let changed = false;
      for (let r = 0; r <= this.h; r++)
        for (let c = 0; c <= this.w; c++) {
          if (known[r][c]) continue;
          let best = null;
          for (const [dc, dr] of [[1, 0], [-1, 0], [0, 1], [0, -1]]) {
            const x = c + dc;
            const y = r + dr;
            if (x < 0 || y < 0 || x > this.w || y > this.h || !known[y][x] || known[y][x] === 'n') continue;
            if (best === null || this.hgt[y][x] > best) best = this.hgt[y][x];
          }
          if (best !== null) { this.hgt[r][c] = best; known[r][c] = 'n'; changed = true; }
        }
      for (let r = 0; r <= this.h; r++) for (let c = 0; c <= this.w; c++) if (known[r][c] === 'n') known[r][c] = true;
      if (!changed) break;
    }
    // decoration on the lawn, at least two tiles away from the course
    let s = seed * 7919;
    const rnd = () => ((s = (s * 1103515245 + 12345) & 0x7fffffff) / 0x7fffffff);
    const free = [];
    for (let r = 0; r < this.h; r++)
      for (let c = 0; c < this.w; c++) {
        if (this.map[r][c] !== ' ') continue;
        let ok = true;
        for (let dr = -1; dr <= 1; dr++) for (let dc = -1; dc <= 1; dc++) {
          const x = c + dc;
          const y = r + dr;
          if (x >= 0 && y >= 0 && x < this.w && y < this.h && this.map[y][x] !== ' ') ok = false;
        }
        if (ok) free.push([c, r]);
      }
    for (const ch of decor) {
      for (let tries = 0; tries < 40 && free.length; tries++) {
        const i = Math.floor(rnd() * free.length);
        const [c, r] = free[i];
        const crowd = this.map.some((row, y) => row.some((v, x) => 'TYkfPL'.includes(v) && Math.abs(x - c) < 3 && Math.abs(y - r) < 3));
        if (crowd && tries < 39) continue;
        this.map[r][c] = ch;
        free.splice(i, 1);
        break;
      }
    }
    return this;
  }
  find(ch) {
    for (let r = 0; r < this.h; r++) for (let c = 0; c < this.w; c++) if (this.map[r][c] === ch) return [c, r];
    return null;
  }
}

// ---- the nine holes ---------------------------------------------------------------------------

function holes() {
  const H = [];
  // 1: straight in, gently downhill at the end
  H.push(new Hole('AUFWAERMEN', 2, 11, 30)
    .rect(3, 2, 7, 27).set(5, 25, '@').set(4, 5, 'O')
    .rect(3, 13, 7, 14, ',')
    .rampRows(3, 8, 15, 9, 0, -14)
    .finish('TkfTYPfk', 1));

  // 2: dogleg to the right with a bank in the corner
  {
    const h = new Hole('KNICK', 2, 22, 30).rect(3, 3, 7, 27).rect(3, 3, 19, 7);
    for (let i = 0; i < 4; i++) {
      h.set(3 + i, 6 - i, 'A');
      for (let c = 3; c < 3 + i; c++) h.set(c, 6 - i, '#');
    }
    h.set(3, 3, '#').set(4, 3, '#').set(5, 3, '#').set(3, 4, '#').set(4, 4, '#').set(3, 5, '#');
    h.set(8, 8, '#');
    h.set(5, 25, '@').set(17, 5, 'O').rect(8, 3, 9, 7, ',').rect(12, 6, 13, 7, 's');
    H.push(h.finish('TYkfTLkfT', 2));
  }

  // 3: over a hill
  H.push(new Hole('HUEGEL', 2, 13, 30)
    .rect(3, 2, 9, 27).set(6, 25, '@').set(7, 4, 'O')
    .bump(6.5, 15, 5, 34, 2.2, 1).rect(5, 2, 7, 2, 's')
    .finish('YTkfPTkY', 3));

  // 4: a pond with a narrow bridge on the left
  H.push(new Hole('BRUECKE', 3, 15, 32)
    .rect(3, 2, 11, 29).rect(3, 12, 11, 18, '~').rect(4, 12, 6, 18, 'w')
    .set(8, 27, '@').set(9, 5, 'O')
    .finish('TkfYTLfkT', 4)
    .obj({ kind: 'duck', x: 9.5, z: 15.5, len: 40, speed: 6 }));

  // 5: the windmill: a tunnel through the house, the sails close it now and then
  {
    const h = new Hole('WINDMUEHLE', 3, 13, 32).rect(3, 2, 9, 29).set(6, 27, '@').set(5, 5, 'O');
    h.rect(3, 13, 9, 16, 'M').rect(5, 13, 7, 16, '.');
    h.obj({ kind: 'mill', x: 6.5, z: 17.15, len: 130, speed: 18 });
    H.push(h.finish('kTfYkLTf', 5));
  }

  // 6: the funnel: a round bowl with the hole at the bottom
  {
    const h = new Hole('TRICHTER', 2, 19, 30).rect(3, 3, 15, 15).rect(7, 15, 11, 27);
    /* die Ecken abschneiden: Diagonalen aus drei Kacheln, dahinter Bande */
    for (let i = 0; i < 3; i++) h.set(3 + i, 5 - i, 'A').set(13 + i, 3 + i, 'B').set(3 + i, 13 + i, 'C').set(15 - i, 13 + i, 'D');
    for (const [c, r] of [[3, 3], [4, 3], [3, 4], [14, 3], [15, 3], [15, 4], [3, 14], [3, 15], [4, 15], [15, 14], [15, 15], [14, 15]]) h.set(c, r, '#');
    h.set(9, 25, '@').set(10, 8, 'O');
    h.bump(9.5, 9.5, 6.8, -26);
    H.push(h.finish('TYkfTPkfYL', 6));
  }

  // 7: the snake: three lanes joined by banked turns, bumpers in the bends
  {
    const h = new Hole('SCHLANGE', 3, 19, 34).rect(3, 22, 7, 31).rect(3, 22, 15, 26).rect(11, 11, 15, 26).rect(3, 11, 15, 15).rect(3, 2, 7, 15);
    h.set(3, 23, 'A').set(4, 22, 'A').set(3, 22, '#').set(15, 25, 'D').set(14, 26, 'D').set(15, 26, '#');
    h.set(14, 11, 'B').set(15, 12, 'B').set(15, 11, '#').set(3, 14, 'C').set(4, 15, 'C').set(3, 15, '#');
    h.set(8, 27, '#').set(9, 27, '#').set(10, 27, '#');
    h.rect(8, 16, 10, 21, '#');
    h.set(9, 24, 'b').set(13, 18, 'b').set(9, 13, 'b');
    h.set(5, 29, '@').set(5, 4, 'O');
    h.rect(11, 18, 15, 19, ',').rect(12, 22, 13, 23, 's');
    H.push(h.finish('TkYfTLkfP', 7));
  }

  // 8: the jump: up the ramp and over the water
  H.push(new Hole('SCHANZE', 3, 13, 36)
    .rect(3, 2, 9, 33).rect(3, 17, 9, 21, '~')
    .set(6, 31, '@').set(5, 7, 'O')
    .rampRows(3, 10, 27, 22, 0, 34, false)
    .heights(3, 22, 10, 22, () => 34)
    .rect(3, 22, 9, 26, ',')
    .finish('YTkfTkLfY', 8));

  // 9: the spinners and a slope up to the last green
  H.push(new Hole('KREISEL', 3, 21, 36)
    .rect(3, 2, 17, 33).set(10, 31, '@').set(12, 5, 'O')
    .rampRows(3, 18, 14, 10, 0, 22)
    .rect(3, 10, 17, 13, ',').rect(13, 3, 15, 4, 's')
    .set(5, 19, 'b').set(15, 19, 'b').set(10, 26, 'b')
    .finish('TYkfTLPkfY', 9)
    .obj({ kind: 'spin', x: 7, z: 22, len: 64, speed: 20 })
    .obj({ kind: 'spin', x: 14, z: 22, len: 64, speed: -26, angle: 1024 }));
  return H;
}

// ---- output -----------------------------------------------------------------------------------

const KIND = { spin: 'OB_SPIN', mill: 'OB_MILL', duck: 'OB_DUCK' };

function header(H) {
  const L = [];
  L.push('/* Die neun Bahnen von SOMMERBAHN - erzeugt von tools/gen-assets/golf-holes.js.');
  L.push(' * Eigene Bahnen am besten dort anlegen (--print zeigt Karten und Hoehen) oder hier von Hand aendern:');
  L.push(' *   (Leerzeichen) Rasen   # Bande   . Teppich   , Teppich (zweite Farbe)   s Sand');
  L.push(' *   ~ Wasser (ein Strafschlag)   w Holzbruecke   @ Abschlag   O Loch   b Pfosten (federt)');
  L.push(' *   A B C D schraege Bande: die feste Haelfte liegt nordwestlich, nordoestlich, suedwestlich');
  L.push(' *           oder suedoestlich der Diagonale   M fest, aber unsichtbar (dort steht die Muehle)');
  L.push(' *   Schmuck auf dem Rasen: T Baum, Y Tanne, k Busch, f Blumen, P Bank, L Laterne');
  L.push(' * Zeile 0 liegt im Norden. height: eine Zahl je Kachelecke ((w + 1) x (h + 1)), 1 = 2 Einheiten');
  L.push(' * (eine Kachel ist 32 breit). Hindernisse: x, z in Einheiten von der Suedwestecke. */');
  L.push('');
  H.forEach((h, i) => {
    L.push(`static const char *const hole${i + 1}Map[${h.h}] = {`);
    for (const row of h.map) L.push(`    "${row.join('')}",`);
    L.push('};');
    L.push(`static const signed char hole${i + 1}Height[${(h.w + 1) * (h.h + 1)}] = {`);
    for (const row of h.hgt) L.push('    ' + row.map((v) => String(Math.round(v / 2))).join(',') + ',');
    L.push('};');
    if (h.objs.length) {
      L.push(`static const HoleObj hole${i + 1}Objs[${h.objs.length}] = {`);
      for (const o of h.objs) L.push(`    { ${KIND[o.kind]}, ${Math.round(o.x * T)}, ${Math.round((h.h - o.z) * T)}, ${o.len}, ${o.speed}, ${o.angle || 0} },`);
      L.push('};');
    }
    L.push('');
  });
  L.push('static const HoleDef holeDefs[HOLES] = {');
  H.forEach((h, i) => {
    L.push(`    { "${h.name}", ${h.w}, ${h.h}, ${h.par}, ${h.objs.length}, hole${i + 1}Map, hole${i + 1}Height, ${h.objs.length ? `hole${i + 1}Objs` : '0'} },`);
  });
  L.push('};');
  return L.join('\n') + '\n';
}

const args = process.argv.slice(2);
const dir = args.find((a) => !a.startsWith('--') && !/^\d+$/.test(a));
const H = holes();
for (const h of H) {
  if (h.w > 24 || h.h > 40) throw new Error(`${h.name}: zu gross`);
  if (!h.find('@') || !h.find('O')) throw new Error(`${h.name}: Abschlag oder Loch fehlt`);
}
if (args.includes('--print')) {
  H.forEach((h, i) => {
    console.log(`${i + 1} ${h.name} par ${h.par} ${h.w}x${h.h}`);
    h.map.forEach((row, r) => console.log(row.join('') + '   ' + h.hgt[r].map((v) => (v === 0 ? '.' : v > 0 ? String.fromCharCode(96 + Math.min(26, Math.ceil(v / 2))) : String.fromCharCode(64 + Math.min(26, Math.ceil(-v / 2))))).join('')));
    console.log('');
  });
}
if (dir) {
  const out = path.join(dir, 'src', 'holes.h');
  fs.writeFileSync(out, header(H));
  console.log(out);
}
module.exports = { holes, T };
