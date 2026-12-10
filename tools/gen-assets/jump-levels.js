// Composes the three levels of the "Jump'n'Run (2D)" template NACHTLICHT and writes src/levels.h.
// levels.h is the version to edit by hand; this script only produced its first version.
//   node tools/gen-assets/jump-levels.js resources/templates/psyq-jumpnrun
'use strict';
const fs = require('fs');
const path = require('path');

/** join segments (arrays of equal-length rows) side by side */
function cat(...segs) {
  const h = segs[0].length;
  segs.forEach((s, i) => {
    if (s.length !== h) throw new Error(`Segment ${i}: ${s.length} Zeilen statt ${h}`);
    const w = s[0].length;
    s.forEach((r, y) => {
      if (r.length !== w) throw new Error(`Segment ${i} Zeile ${y}: ${r.length} statt ${w} Zeichen: "${r}"`);
    });
  });
  return segs[0].map((_, y) => segs.map((s) => s[y]).join(''));
}

/** mutable grid */
function grid(w, h, fill = '.') {
  const g = Array.from({ length: h }, () => Array(w).fill(fill));
  return {
    w,
    h,
    put(x, y, rows) {
      (Array.isArray(rows) ? rows : [rows]).forEach((r, j) => [...r].forEach((c, i) => {
        if (c !== ' ' && c !== '.' && y + j >= 0 && y + j < h && x + i >= 0 && x + i < w) g[y + j][x + i] = c;
      }));
    },
    get: (x, y) => g[y][x],
    rows: () => g.map((r) => r.join('')),
  };
}

// ============================================================== Level 1: DIE GASSEN
const A = [
  '........................',
  '........................',
  '........................',
  '........................',
  '........................',
  '..rrrrrrrrrr............',
  '..rrrrrrrrrr............',
  '..pwppwppwpp............',
  '..pfppfppfpp.....*.*.*..',
  '..==========............',
  '..pwpp$ppwpp............',
  '..pfppdppfpp............',
  '.Pppppqppppp.a.....*....',
  '########################',
  '########################',
];
const B = [
  '........................',
  '........................',
  '........................',
  '........................',
  '........................',
  '............S...........',
  '........................',
  '...........*.*..........',
  '........................',
  '...........xx...........',
  '..........xxxx..........',
  '....*.....xxxx..........',
  '...*.*...xxxxxx...K.....',
  '########################',
  '########################',
];
const Cn = [
  '............................',
  '............................',
  '............................',
  '............................',
  '............................',
  '............................',
  '............................',
  '..........*.*.*.*.*.........',
  '............................',
  '............................',
  '.........M>>>>>>>>>>........',
  '.....--.....................',
  '..L.........................',
  '#####~~~~~~~~~~~~~~~~~~~####',
  '#####~~~~~~~~~~~~~~~~~~~####',
];
const D = [
  '..............................',
  '..............................',
  '..............................',
  '.......*.*.*.......*...S......',
  '....................rrrrrrrr..',
  '...rrrrrrrrrr...--..rrrrrrrr..',
  '...rrrrrrrrrr.......kwkkkwkk..',
  '...pwppwppwpp.......kkkkkkkk..',
  '...pfppfppfpp--.....kwkkkwkk..',
  '...==========.......kkkkkkkk..',
  '...pwpp$ppwpp...F...kokkkokk..',
  '...pfppdppfpp--.....kkdkkkkk..',
  '...ppppqppppp.......kkqkkkkkK.',
  '##############################',
  '##############################',
];
const E = [
  '............................',
  '............................',
  '............................',
  '..............*.*.*.........',
  '............................',
  '...............H............',
  '...........bbbbbbbb.........',
  '...........bbbbbbbb.........',
  '............................',
  '............................',
  '............................',
  '............................',
  '.L.....J....^^^^^^......K...',
  '###########bbbbbbbbb########',
  '###########bbbbbbbbb########',
];
const F = [
  '..............................',
  '..............................',
  '..............................',
  '..............................',
  '..............................',
  '..........S...................',
  '..............................',
  '.........ccc..................',
  '..............................',
  '......xx......................',
  '.....xxxx...........*.*.......',
  '....xxxxxx....................',
  '...xxxxxxxx......K.........Z..',
  '##############################',
  '##############################',
];
const l1rows = cat(A, B, Cn, D, E, F);
const g1 = grid(l1rows[0].length, 15);
g1.put(0, 0, l1rows);
const sparksAt = (g, list) => list.forEach(([x, y]) => {
  if (g.get(x, y) !== '.' && !'pkwoTfq|=$dn'.includes(g.get(x, y))) throw new Error('Funke auf ' + g.get(x, y) + ' bei ' + x + ',' + y);
  g.put(x, y, '*');
});
sparksAt(g1, [[14, 11], [15, 10], [16, 10], [17, 11], [44, 10], [45, 10], [46, 10], [53, 10], [54, 10],
  [92, 11], [93, 11], [94, 11], [118, 5], [119, 5], [126, 11], [127, 11],
  [137, 11], [138, 10], [139, 9], [140, 8], [141, 8], [150, 11], [151, 11], [152, 11]]);
const level1 = g1.rows();

// ============================================================== Level 2: UEBER DEN DAECHERN
function house(g, x, w, top, style, seed) {
  g.put(x, top, 'r'.repeat(w));
  g.put(x, top + 1, 'r'.repeat(w));
  for (let y = top + 2; y < g.h; y++) {
    const r = y - top - 2;
    let row = '';
    for (let c = 0; c < w; c++) {
      const base = style === 'k' ? 'k' : 'p';
      let ch = base;
      if (r % 3 === 0 && c % 3 === 1) ch = (c * 7 + y * 3 + seed) % 5 === 0 ? 'o' : 'w';
      else if (style === 'p' && r % 3 === 1 && c % 3 === 1 && (c + y + seed) % 2 === 0) ch = 'f';
      else if (style === 'p' && r % 3 === 2 && w > 6) ch = '=';
      row += ch;
    }
    g.put(x, y, row);
  }
}
function chimney(g, x, top) {
  g.put(x, top - 2, ['h', 'h']);
}
const L2W = 160;
const g2 = grid(L2W, 15);
house(g2, 0, 14, 9, 'p', 1);
house(g2, 17, 10, 8, 'k', 2);
chimney(g2, 21, 8);
house(g2, 31, 12, 7, 'p', 3);
house(g2, 49, 10, 9, 'k', 4);
house(g2, 61, 14, 7, 'p', 5);
house(g2, 80, 12, 8, 'k', 6);
chimney(g2, 84, 8);
chimney(g2, 89, 8);
house(g2, 95, 10, 10, 'p', 7);
house(g2, 112, 10, 5, 'k', 8);
house(g2, 126, 16, 8, 'p', 9);
house(g2, 145, 15, 9, 'k', 10);
// dormers
g2.put(36, 7, '@');
g2.put(66, 7, '@');
g2.put(70, 7, '@');
g2.put(131, 8, '@');
g2.put(138, 8, '@');
// objects
g2.put(2, 8, 'P');
g2.put(5, 6, '*.*.*');
g2.put(14, 6, '*.*');
g2.put(24, 7, 'K');
g2.put(28, 8, 'cc');
g2.put(27, 5, '*..*');
g2.put(34, 4, '*.*.*');
g2.put(38, 3, 'F');
g2.put(43, 8, 'M>>>>>');
g2.put(44, 5, '*.*.*');
g2.put(51, 8, 'L');
g2.put(57, 7, '..');
g2.put(56, 4, '*.*');
g2.put(63, 6, 'J');
g2.put(66, 0, 'S');
g2.put(65, 2, '*.*');
g2.put(71, 6, 'K');
g2.put(76, 8, 'ccc');
g2.put(78, 3, 'G');
g2.put(86, 7, 'Y');
g2.put(82, 4, '*......*');
g2.put(97, 9, 'L');
g2.put(101, 9, 'H');
g2.put(106, 6, 'V');
g2.put(106, 7, ['v', 'v', 'v', 'v']);
g2.put(107, 3, '*.*');
g2.put(116, 2, '*.*.*');
g2.put(122, 7, '--');
g2.put(123, 5, 'F');
g2.put(123, 11, 'S');
g2.put(125, 11, 'J');
g2.put(122, 12, '----');
g2.put(128, 7, 'L');
g2.put(136, 3, 'G');
g2.put(133, 5, '*.*.*.*');
g2.put(146, 6, '*.*.*');
g2.put(152, 8, 'K');
g2.put(156, 8, 'Z');
g2.put(10, 3, 'S');
sparksAt(g2, [[3, 7], [4, 7], [19, 6], [23, 6], [33, 6], [35, 6], [39, 6], [41, 6], [52, 7], [54, 7], [69, 5], [72, 5],
  [85, 5], [86, 5], [87, 5], [99, 8], [103, 8], [113, 4], [121, 4], [139, 7], [140, 7], [148, 8], [150, 8]]);
g2.put(9, 6, '-');
const level2 = g2.rows();

// ============================================================== Level 3: DER UHRTURM
const L3H = 64;
const g3 = grid(24, L3H);
// tower body (cols 5..18) and roof
for (let y = 7; y < L3H - 2; y++) g3.put(5, y, 'T'.repeat(14));
g3.put(4, 5, 'r'.repeat(16));
g3.put(4, 6, 'r'.repeat(16));
g3.put(11, 4, 'Z');
g3.put(11, 8, ['12', '34']);
g3.put(7, 28, ['56', '78']);
g3.put(15, 48, ['56', '78']);
// windows, ivy and chains
[[8, 15], [15, 22], [7, 39], [12, 51], [16, 33], [9, 58], [14, 58]].forEach(([x, y]) => g3.put(x, y, 'n'));
[[5, 24], [5, 25], [18, 48], [18, 49], [18, 50], [5, 40]].forEach(([x, y]) => g3.put(x, y, 'e'));
[[12, 30], [12, 31], [12, 32], [16, 10], [16, 11], [16, 12]].forEach(([x, y]) => g3.put(x, y, 'l'));
// door at the bottom
g3.put(11, 60, ['d', 'q']);
// street
g3.put(0, L3H - 2, '#'.repeat(24));
g3.put(0, L3H - 1, '#'.repeat(24));
// the climb, from the bottom up (row = where Mira stands)
const ledges = [
  [59, 6, 'tttt'],
  [56, 12, 'ttttt'],
  [53, 6, 'tttt'],
  [50, 1, 'sss'],
  [47, 6, 'tttttt'],
  [44, 13, 'ccc'],
  [41, 17, 'sss'],
  [38, 11, 'tttt'],
  [35, 5, 'tttt'],
  [23, 14, 'tttt'],
  [20, 5, 'ttttttt'],
  [17, 12, 'ccc'],
  [14, 11, 'ttttttt'],
  [11, 5, 'tttt'],
  [8, 1, 'sss'],
  [59, 21, 'ss'],
];
ledges.forEach(([y, x, s]) => g3.put(x, y, s));
g3.put(10, 26, 'V');
g3.put(10, 27, ['v', 'v', 'v', 'v', 'v', 'v']);
g3.put(2, L3H - 3, 'P');
g3.put(4, L3H - 4, '*.*');
g3.put(7, 57, '*.*');
g3.put(13, 54, '*.*.*');
g3.put(8, 52, 'K');
g3.put(7, 51, '*');
g3.put(2, 46, 'S');
g3.put(9, 46, 'L');
g3.put(7, 45, '*...*');
g3.put(14, 42, '*');
g3.put(18, 39, '*');
g3.put(20, 37, 'S');
g3.put(8, 36, 'F');
g3.put(12, 36, '*.*');
g3.put(6, 33, '*.*');
g3.put(11, 22, '*');
g3.put(15, 21, '*.*');
g3.put(17, 18, 'G');
g3.put(6, 19, 'L');
g3.put(8, 18, '*.*');
g3.put(13, 15, '*.*');
g3.put(15, 13, 'Y');
g3.put(6, 9, '*.*');
g3.put(2, 6, '*');
g3.put(22, 56, 'S');
sparksAt(g3, [[2, 49], [3, 49], [14, 43], [15, 43], [18, 40], [19, 40], [6, 34], [7, 34], [11, 24], [12, 24],
  [9, 19], [10, 19], [13, 16], [14, 16], [12, 12], [13, 12], [1, 7], [3, 7]]);
const level3 = g3.rows();

// ============================================================== output
function check(name, rows) {
  const w = rows[0].length;
  rows.forEach((r, y) => {
    if (r.length !== w) throw new Error(`${name} Zeile ${y}: ${r.length} statt ${w}`);
  });
  const count = (c) => rows.join('').split(c).length - 1;
  if (count('P') !== 1) throw new Error(`${name}: ${count('P')} Startpunkte`);
  if (count('Z') !== 1) throw new Error(`${name}: ${count('Z')} Ziele`);
  if (count('S') !== 3) throw new Error(`${name}: ${count('S')} Sterne`);
  console.log(`${name}: ${w}x${rows.length}, ${count('*')} Funken, ${count('L')} Laternen, Gegner K${count('K')} Y${count('Y')} F${count('F')} G${count('G')}`);
}
check('level1', level1);
check('level2', level2);
check('level3', level3);

const cArray = (name, rows) => `static const char *const ${name}[${rows.length}] = {\n${rows.map((r) => `    "${r}",`).join('\n')}\n};\n`;

const header = `/*
 * levels.h - die drei Level von NACHTLICHT als Text-Karten
 *
 * Ein Zeichen = eine 16x16-Kachel. Alle Zeilen eines Levels sollten gleich lang sein
 * (kuerzere werden rechts mit "leer" aufgefuellt). Hoechstens 8192 Kacheln und 128 Zeilen.
 *
 * Fest:          #  Strasse (oben Pflaster, darunter Erde)   b  Mauer        s  Stein
 *                r  Dach    h  Schornstein   x  Kiste   m  Moosstein   @  Gaube (im Dach)
 *                ^  Stacheln (fest, verletzen beim Draufstehen)
 * Nur von oben:  -  Brett    _  Balkon (vor einer Hauswand)    t  Balken (vor dem Turm)
 * Gefahr:        ~  Wasser
 * Deko (man laeuft davor): p Putz  | Balken  = Querbalken  w Fenster hell  o Fenster dunkel
 *                d q  Tuer oben/unten   k  dunkle Mauer   $ Schild   f Blumenkasten
 *                a  Fass   i  Gelaender   T  Turmwand   n  Turmfenster   g  Gitter
 *                e  Efeu   l  Kette   u  dunkler Stein   1 2 / 3 4  Zifferblatt (2x2)
 *                5 6 / 7 8  Zahnrad (2x2)   .  leer (Himmel)
 * Objekte:       P  Start   L  Laterne (Kontrollpunkt)   Z  Ziel-Laterne   *  Funke
 *                S  Stern (3 pro Level)   H  Herz   K  Russkaefer   Y  Stachelkaefer
 *                F  Fledermaus   G  Gespenst   c  broeckelnder Stein   J  Sprungfeder
 *                M>>>>  Plattform, die Pfeile markieren den Weg nach rechts (3 Felder breit)
 *                V      Plattform nach unten: darunter so viele v, wie sie fahren soll
 * Hinter einem Objekt wird die Deko-Kachel links daneben gezeichnet.
 * Lizenz: MIT
 */
#ifndef LEVELS_H
#define LEVELS_H

typedef struct {
    const char        *name;   /* Name auf der Levelkarte */
    const char *const *rows;   /* Zeilen von oben nach unten */
    int                h;      /* Anzahl der Zeilen */
} LevelDef;

`;
const footer = `
#define LEVELS 3
static const LevelDef levels[LEVELS] = {
    { "DIE GASSEN",          level1, ${level1.length} },
    { "UEBER DEN DAECHERN",  level2, ${level2.length} },
    { "DER UHRTURM",         level3, ${level3.length} },
};

#endif
`;
const out = path.join(process.argv[2], 'src', 'levels.h');
fs.writeFileSync(out, header + '/* Level 1: Gassen, Kisten, Kanal, Daecher als Abkuerzung */\n' + cArray('level1', level1) +
  '\n/* Level 2: ueber die Daecher - zwischen den Haeusern geht es tief hinunter */\n' + cArray('level2', level2) +
  '\n/* Level 3: den Uhrturm hinauf */\n' + cArray('level3', level3) + footer);
console.log('geschrieben:', out);
