// Levels of the "Puzzle (2D)" template LICHTWEG, checked by a solver and written as src/levels.h.
//   node tools/gen-assets/puzzle-levels.js <template-dir>      writes <template-dir>/src/levels.h
//   node tools/gen-assets/puzzle-levels.js --check [n]          only solve and print (all or level n)
// The solver proves every level solvable, not solved at the start, and finds the fewest moves (par):
// placing a piece is one move, turning it from / to \ another one.
'use strict';
const fs = require('fs');
const path = require('path');

// Legend (also written into levels.h):
//   #  wall               .  floor (pieces can go here)      ,  chasm: light crosses, nothing can stand
//   > < ^ v  lamp, colour from `colors` in reading order (R G B, Y = R+G, C = G+B, M = R+B, W = all)
//   r g b y c m w  crystal that needs exactly this colour
//   / \  fixed mirror      R G B Y C M  fixed colour filter (lets only its colour through)
//   %  fixed beam splitter /     &  fixed beam splitter \      P  fixed prism
const LEVELS = [
  {
    name: 'ERSTES LICHT',
    colors: 'R',
    pieces: { m: 1 },
    rows: [
      '########',
      '#>.....#',
      '#......#',
      '#......#',
      '#....r.#',
      '########',
    ],
  },
  {
    name: 'UM DIE ECKE',
    colors: 'R',
    pieces: { m: 2 },
    rows: [
      '#########',
      '#>...#..#',
      '#....#..#',
      '#....#..#',
      '#......r#',
      '#########',
    ],
  },
  {
    name: 'DIE SCHLUCHT',
    colors: 'G',
    pieces: { m: 3 },
    rows: [
      '##########',
      '#>,,.,.,,#',
      '#,,,,,,,,#',
      '#.,,/,,,,#',
      '#,,,,,,,,#',
      '#.,,,,,.g#',
      '##########',
    ],
  },
  {
    name: 'ZWEI FARBEN',
    colors: 'RG',
    pieces: { m: 3 },
    rows: [
      '##########',
      '#>.......#',
      '#........#',
      '#........#',
      '#.^......#',
      '######g#r#',
    ],
  },
  {
    name: 'GELB',
    colors: 'RG',
    pieces: { m: 3 },
    rows: [
      '###########',
      '#>........#',
      '#.........#',
      '#...###...#',
      '#...#y....#',
      '#...#.....#',
      '#>........#',
      '###########',
    ],
  },
  {
    name: 'GETEILT',
    colors: 'B',
    pieces: { m: 2, s: 1 },
    rows: [
      '#########',
      '#.....b.#',
      '#.......#',
      '#>......#',
      '#.......#',
      '#.....b.#',
      '#########',
    ],
  },
  {
    name: 'FARBFILTER',
    colors: 'W',
    pieces: { m: 1, s: 1 },
    rows: [
      '###########',
      '#>........#',
      '#.........#',
      '#..R...B..#',
      '#.........#',
      '#..r...b..#',
      '###########',
    ],
  },
  {
    name: 'DAS PRISMA',
    colors: 'W',
    pieces: { m: 1, p: 1 },
    rows: [
      '############',
      '#.....r....#',
      '#..........#',
      '#..........#',
      '#>.........g',
      '#..........#',
      '#...b......#',
      '############',
    ],
  },
  {
    name: 'SPIEGELKABINETT',
    colors: 'RG',
    pieces: { m: 3 },
    rows: [
      '############',
      '#>.../....r#',
      '#.....\\.g..#',
      '#./.../....#',
      '#.../.\\....#',
      '#..../\\....#',
      '#>.........#',
      '############',
    ],
  },
  {
    name: 'WEISS',
    colors: 'RGB',
    pieces: { m: 4 },
    rows: [
      '############',
      '#>.........#',
      '#..........#',
      '#...,,,,...#',
      '#....,w....#',
      '#....###...#',
      '#^........<#',
      '############',
    ],
  },
  {
    name: 'TUERKIS UND MAGENTA',
    colors: 'RBG',
    pieces: { m: 3, s: 1 },
    rows: [
      '############',
      '#>.........#',
      '#..........#',
      '#>......c..#',
      '#..........#',
      '#......m...#',
      '#.........<#',
      '############',
    ],
  },
  {
    name: 'DIE KUPPEL',
    colors: 'W',
    pieces: { m: 3, s: 1, p: 1 },
    rows: [
      '############',
      '#.,,y,,.,,.#',
      '#,,,,,,,,,,#',
      '#,,,,,,,,,,#',
      '#>.,.,,.,.c#',
      '#,,,,,,,,,,#',
      '#.,,.,,.,,.#',
      '############',
    ],
  },
];

const DX = [1, 0, -1, 0];
const DY = [0, 1, 0, -1];
const ARROW = { '>': 0, v: 1, '<': 2, '^': 3 };
const COLOR = { R: 1, G: 2, B: 4, Y: 3, C: 6, M: 5, W: 7 };
const REFLECT = { '/': [3, 2, 1, 0], '\\': [1, 0, 3, 2] };

function parse(lv) {
  const h = lv.rows.length;
  const w = lv.rows[0].length;
  if (lv.rows.some((r) => r.length !== w)) throw new Error(`${lv.name}: rows differ in length`);
  if (w > 12 || h > 8) throw new Error(`${lv.name}: ${w}x${h} is larger than 12x8`);
  const emitters = [];
  const crystals = [];
  let ci = 0;
  lv.rows.forEach((row, y) => [...row].forEach((ch, x) => {
    if (ch in ARROW) {
      const c = COLOR[lv.colors[ci++]];
      if (!c) throw new Error(`${lv.name}: colour missing for lamp ${ci}`);
      emitters.push({ x, y, d: ARROW[ch], c });
    }
    if ('rgbycmw'.includes(ch)) crystals.push({ x, y, need: COLOR[ch.toUpperCase()] });
  }));
  if (ci !== lv.colors.length) throw new Error(`${lv.name}: ${lv.colors.length} colours for ${ci} lamps`);
  return { ...lv, w, h, emitters, crystals };
}

/** Follows every beam. placed: Map cell index -> 'm/', 'm\\', 's/', 's\\', 'p'. */
function trace(L, placed) {
  const seen = new Uint8Array(L.w * L.h * 4);
  const hits = new Uint8Array(L.w * L.h);
  const lit = new Set();
  const rays = L.emitters.map((e) => ({ x: e.x, y: e.y, d: e.d, c: e.c }));
  while (rays.length) {
    let { x, y, d, c } = rays.pop();
    for (;;) {
      x += DX[d];
      y += DY[d];
      if (x < 0 || y < 0 || x >= L.w || y >= L.h) break;
      const i = y * L.w + x;
      c &= ~seen[i * 4 + d];
      if (!c) break;
      seen[i * 4 + d] |= c;
      let ch = L.rows[y][x];
      const p = placed.get(i);
      if (p) ch = p === 'p' ? 'P' : p[0] === 'm' ? p[1] : p[1] === '/' ? '%' : '&';
      if (ch === '#' || ch in ARROW) break;
      if ('rgbycmw'.includes(ch)) {
        hits[i] |= c;
        break;
      }
      if (ch === '.' || ch === ',') {
        if (ch === '.') lit.add(i);
        continue;
      }
      if (ch === '/' || ch === '\\') {
        d = REFLECT[ch][d];
        continue;
      }
      if (ch === '%' || ch === '&') {
        rays.push({ x, y, d: REFLECT[ch === '%' ? '/' : '\\'][d], c });
        continue;
      }
      if (ch === 'P') {
        if (c & 1) rays.push({ x, y, d: (d + 3) & 3, c: 1 });   // red bends left
        if (c & 4) rays.push({ x, y, d: (d + 1) & 3, c: 4 });   // blue bends right
        if (!(c & 2)) break;
        c = 2;                                                   // green goes straight on
        continue;
      }
      if (ch in COLOR) {
        c &= COLOR[ch];
        if (!c) break;
        continue;
      }
      throw new Error(`unknown tile ${ch}`);
    }
  }
  return { hits, lit };
}

const solved = (L, t) => L.crystals.every((k) => t.hits[k.y * L.w + k.x] === k.need);
const cost = (placed) => [...placed.values()].reduce((n, p) => n + 1 + (p.endsWith('\\') ? 1 : 0), 0);

function solve(L) {
  const inv = { m: 0, s: 0, p: 0, ...L.pieces };
  const seenStates = new Set();
  const solutions = [];
  let states = 0;
  const placed = new Map();
  (function dfs() {
    const key = [...placed.entries()].sort((a, b) => a[0] - b[0]).map((e) => e.join(':')).join(',');
    if (seenStates.has(key)) return;
    seenStates.add(key);
    states++;
    const t = trace(L, placed);
    if (solved(L, t)) {
      solutions.push(new Map(placed));
      return;
    }
    for (const i of [...t.lit].sort((a, b) => a - b)) {
      if (placed.has(i)) continue;
      for (const type of ['m', 's', 'p']) {
        if (!inv[type]) continue;
        for (const o of type === 'p' ? ['p'] : [type + '/', type + '\\']) {
          placed.set(i, o);
          inv[type]--;
          dfs();
          inv[type]++;
          placed.delete(i);
        }
      }
    }
  })();
  solutions.sort((a, b) => cost(a) - cost(b));
  return { solutions, states, par: solutions.length ? cost(solutions[0]) : 0 };
}

function show(L, placed) {
  const t = trace(L, placed);
  return L.rows.map((row, y) => [...row].map((ch, x) => {
    const p = placed.get(y * L.w + x);
    if (p) return p === 'p' ? 'P' : p[0] === 'm' ? p[1] : p[1] === '/' ? '%' : '&';
    if (ch === '.' && t.lit.has(y * L.w + x)) return '+';
    return ch;
  }).join('')).join('\n');
}

function check(only) {
  const out = [];
  LEVELS.forEach((lv, n) => {
    if (only !== undefined && n !== only) return;
    const L = parse(lv);
    if (solved(L, trace(L, new Map()))) throw new Error(`${lv.name}: already solved at the start`);
    const r = solve(L);
    if (!r.solutions.length) throw new Error(`${lv.name}: no solution (${r.states} states)`);
    const best = r.solutions.filter((s) => cost(s) === r.par).length;
    out.push({ n: n + 1, name: lv.name, par: r.par, solutions: r.solutions.length, best, states: r.states });
    console.log(`${String(n + 1).padStart(2)} ${lv.name.padEnd(22)} par ${r.par}  Loesungen ${r.solutions.length} (${best} mit par)  Zustaende ${r.states}`);
    if (only !== undefined) console.log(show(L, r.solutions[0]) + '\n');
  });
  return out;
}

function writeHeader(dir) {
  const res = check();
  const lines = [];
  lines.push('/* levels.h - Level von LICHTWEG (erzeugt von tools/gen-assets/puzzle-levels.js, darf aber');
  lines.push('   gern von Hand geaendert werden; "ziel" = kleinste Zahl an Zuegen, vom Loeser berechnet)');
  lines.push(' *');
  lines.push(' * Ein Zeichen = ein Feld (24x24 Pixel), hoechstens 12 x 8 Felder:');
  lines.push(' *   #  Mauer                 .  Boden: hier darf man Teile hinstellen');
  lines.push(' *   ,  Schlucht: das Licht geht darueber, hinstellen geht nicht');
  lines.push(' *   > < ^ v   Lampe, leuchtet in Pfeilrichtung. Ihre Farbe steht der Reihe nach (von links');
  lines.push(' *             oben zeilenweise) in "farben": R G B, Y = R+G, C = G+B, M = R+B, W = weiss');
  lines.push(' *   r g b y c m w   Kristall, der genau diese Farbe braucht (y = gelb, c = tuerkis,');
  lines.push(' *                   m = magenta, w = weiss); jede andere Mischung zaehlt nicht');
  lines.push(' *   / und \\  fester Spiegel     % und &  fester Strahlteiler (wie / und \\)');
  lines.push(' *   R G B Y C M   Farbfilter: laesst nur diese Farbe durch');
  lines.push(' *   P  festes Prisma: Rot knickt nach links ab, Gruen geht geradeaus, Blau nach rechts');
  lines.push(' * Was der Spieler hinstellen darf, steht in spiegel/teiler/prismen.');
  lines.push(' */');
  lines.push('#ifndef LEVELS_H');
  lines.push('#define LEVELS_H');
  lines.push('');
  lines.push('typedef struct {');
  lines.push('    const char *name;');
  lines.push('    const char *const *rows;');
  lines.push('    int h;                      /* Zeilen; alle gleich lang */');
  lines.push('    const char *farben;         /* Farbe jeder Lampe */');
  lines.push('    int spiegel, teiler, prismen;');
  lines.push('    int ziel;                   /* so wenige Zuege reichen */');
  lines.push('} LevelDef;');
  lines.push('');
  LEVELS.forEach((lv, n) => {
    lines.push(`static const char *const level${n + 1}[] = {`);
    for (const r of lv.rows) lines.push(`    "${r.replace(/\\/g, '\\\\')}",`);
    lines.push('};');
  });
  lines.push('');
  lines.push(`#define LEVELS ${LEVELS.length}`);
  lines.push('static const LevelDef levels[LEVELS] = {');
  LEVELS.forEach((lv, n) => {
    const p = { m: 0, s: 0, p: 0, ...lv.pieces };
    lines.push(`    { "${lv.name}", level${n + 1}, ${lv.rows.length}, "${lv.colors}", ${p.m}, ${p.s}, ${p.p}, ${res[n].par} },`);
  });
  lines.push('};');
  lines.push('');
  lines.push('#endif');
  lines.push('');
  fs.writeFileSync(path.join(dir, 'src', 'levels.h'), lines.join('\n'));
  console.log('geschrieben:', path.join(dir, 'src', 'levels.h'));
}

if (require.main === module) {
  if (process.argv[2] === '--check') check(process.argv[3] ? Number(process.argv[3]) - 1 : undefined);
  else if (process.argv[2]) writeHeader(process.argv[2]);
  else console.log('node puzzle-levels.js <template-dir> | --check [n]');
}

module.exports = { LEVELS, parse, trace, solve };
