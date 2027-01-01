// The proportional pixel font of the RPG template BRUECKENSCHLAG, shared by quest-art.js (draws
// assets/font.png) and quest-world.js (wraps the dialogue lines and writes the widths into
// src/world.h).
//
// Every glyph has 10 rows: row 0 holds the dots of the capital umlauts, the capitals and the
// ascenders fill rows 1..7, small letters rows 3..7, descenders rows 8..9 (baseline under row 7).
// In the game a glyph is a SPRT of 8 x 12 pixels from font.png (16 glyphs per row, codes 32..127),
// with a baked shadow one pixel to the right and below.
//
// The C source stays ASCII: the umlauts take the places of the German DIN 66003 variant of ASCII,
// as on old German printers and terminals:  { = ae   | = oe   } = ue   [ = Ae   \ = Oe   ] = Ue
// ~ = sz (ss).  quest-world.js converts the texts; hand-written strings in main.c use the same
// letters ("Gegenst{nde" shows "Gegenstände").  '$' is a coin, '*' a small times sign.
'use strict';

// rows are separated by '/', the first row given is row `top` (default 1 for capitals)
const G = {};
function glyph(ch, top, rows) {
  const r = rows.split('/');
  const full = [];
  const w = Math.max(...r.map((s) => s.length));
  for (let y = 0; y < 10; y++) {
    const s = r[y - top];
    full.push(s === undefined ? '.'.repeat(w) : s.padEnd(w, '.'));
  }
  G[ch] = { w, rows: full };
}

// capitals (rows 1..7)
glyph('A', 1, '.###./#...#/#...#/#####/#...#/#...#/#...#');
glyph('B', 1, '####./#...#/#...#/####./#...#/#...#/####.');
glyph('C', 1, '.###./#...#/#..../#..../#..../#...#/.###.');
glyph('D', 1, '####./#...#/#...#/#...#/#...#/#...#/####.');
glyph('E', 1, '####/#.../#.../###./#.../#.../####');
glyph('F', 1, '####/#.../#.../###./#.../#.../#...');
glyph('G', 1, '.###./#...#/#..../#.###/#...#/#...#/.###.');
glyph('H', 1, '#...#/#...#/#...#/#####/#...#/#...#/#...#');
glyph('I', 1, '###/.#./.#./.#./.#./.#./###');
glyph('J', 1, '..##/...#/...#/...#/...#/#..#/.##.');
glyph('K', 1, '#...#/#..#./#.#../##.../#.#../#..#./#...#');
glyph('L', 1, '#.../#.../#.../#.../#.../#.../####');
glyph('M', 1, '#...#/##.##/#.#.#/#.#.#/#...#/#...#/#...#');
glyph('N', 1, '#...#/##..#/#.#.#/#.#.#/#..##/#...#/#...#');
glyph('O', 1, '.###./#...#/#...#/#...#/#...#/#...#/.###.');
glyph('P', 1, '####./#...#/#...#/####./#..../#..../#....');
glyph('Q', 1, '.###./#...#/#...#/#...#/#.#.#/#..#./.##.#');
glyph('R', 1, '####./#...#/#...#/####./#.#../#..#./#...#');
glyph('S', 1, '.###./#...#/#..../.###./....#/#...#/.###.');
glyph('T', 1, '#####/..#../..#../..#../..#../..#../..#..');
glyph('U', 1, '#...#/#...#/#...#/#...#/#...#/#...#/.###.');
glyph('V', 1, '#...#/#...#/#...#/#...#/.#.#./.#.#./..#..');
glyph('W', 1, '#...#/#...#/#...#/#.#.#/#.#.#/##.##/#...#');
glyph('X', 1, '#...#/#...#/.#.#./..#../.#.#./#...#/#...#');
glyph('Y', 1, '#...#/#...#/.#.#./..#../..#../..#../..#..');
glyph('Z', 1, '#####/....#/...#./..#../.#.../#..../#####');
// capital umlauts: the dots in row 0, the letter one row shorter
glyph('[', 0, '.#.#./...../.###./#...#/#...#/#####/#...#/#...#');
glyph('\\', 0, '.#.#./...../.###./#...#/#...#/#...#/#...#/.###.');
glyph(']', 0, '.#.#./...../#...#/#...#/#...#/#...#/#...#/.###.');

// small letters (x-height rows 3..7)
glyph('a', 3, '.##./...#/.###/#..#/.###');
glyph('b', 1, '#.../#.../###./#..#/#..#/#..#/###.');
glyph('c', 3, '.###/#.../#.../#.../.###');
glyph('d', 1, '...#/...#/.###/#..#/#..#/#..#/.###');
glyph('e', 3, '.##./#..#/####/#.../.###');
glyph('f', 1, '.##/#../###/#../#../#../#..');
glyph('g', 3, '.###/#..#/#..#/#..#/.###/...#/.##.');
glyph('h', 1, '#.../#.../###./#..#/#..#/#..#/#..#');
glyph('i', 1, '#/./#/#/#/#/#');
glyph('j', 1, '.#/../.#/.#/.#/.#/.#/.#/#.');
glyph('k', 1, '#.../#.../#..#/#.#./##../#.#./#..#');
glyph('l', 1, '#./#./#./#./#./#./.#');
glyph('m', 3, '##.#./#.#.#/#.#.#/#.#.#/#.#.#');
glyph('n', 3, '###./#..#/#..#/#..#/#..#');
glyph('o', 3, '.##./#..#/#..#/#..#/.##.');
glyph('p', 3, '###./#..#/#..#/#..#/###./#.../#...');
glyph('q', 3, '.###/#..#/#..#/#..#/.###/...#/...#');
glyph('r', 3, '#.#/##./#../#../#..');
glyph('s', 3, '.###/#.../.##./...#/###.');
glyph('t', 2, '#../###/#../#../#../.##');
glyph('u', 3, '#..#/#..#/#..#/#..#/.###');
glyph('v', 3, '#...#/#...#/.#.#./.#.#./..#..');
glyph('w', 3, '#...#/#...#/#.#.#/#.#.#/.#.#.');
glyph('x', 3, '#...#/.#.#./..#../.#.#./#...#');
glyph('y', 3, '#..#/#..#/#..#/#..#/.###/...#/.##.');
glyph('z', 3, '####/..#./.#../#.../####');
glyph('{', 1, '#..#/..../.##./...#/.###/#..#/.###');
glyph('|', 1, '#..#/..../.##./#..#/#..#/#..#/.##.');
glyph('}', 1, '#..#/..../#..#/#..#/#..#/#..#/.###');
glyph('~', 1, '.##./#..#/#..#/#.#./#..#/#..#/#.#.');

// digits: all 4 wide, so numbers line up in columns
glyph('0', 1, '.##./#..#/#..#/#..#/#..#/#..#/.##.');
glyph('1', 1, '..#./.##./..#./..#./..#./..#./.###');
glyph('2', 1, '.##./#..#/...#/..#./.#../#.../####');
glyph('3', 1, '###./...#/...#/.##./...#/...#/###.');
glyph('4', 1, '..#./.##./#.#./#.#./####/..#./..#.');
glyph('5', 1, '####/#.../###./...#/...#/#..#/.##.');
glyph('6', 1, '.##./#.../#.../###./#..#/#..#/.##.');
glyph('7', 1, '####/...#/..#./..#./.#../.#../.#..');
glyph('8', 1, '.##./#..#/#..#/.##./#..#/#..#/.##.');
glyph('9', 1, '.##./#..#/#..#/.###/...#/...#/.##.');

// punctuation and signs
glyph(' ', 1, '..');
glyph('.', 7, '#');
glyph(',', 7, '#/#');
glyph('!', 1, '#/#/#/#/#/./#');
glyph('?', 1, '.##./#..#/...#/..#./.#../..../.#..');
glyph(':', 4, '#/./././#');
glyph(';', 4, '#/./././#/#');
glyph('-', 5, '###');
glyph('+', 3, '.#./.#./###/.#./.#.');
glyph('=', 4, '###/.../###');
glyph('/', 1, '..#/..#/.#./.#./.#./#../#..');
glyph('(', 1, '.#/#./#./#./#./#./.#');
glyph(')', 1, '#./.#/.#/.#/.#/.#/#.');
glyph('"', 1, '#.#/#.#');
glyph("'", 1, '#/#');
glyph('%', 1, '##..#/##.#./...#./..#../.#.../.#.##/#..##');
glyph('<', 2, '..#/.#./#../.#./..#');
glyph('>', 2, '#../.#./..#/.#./#..');
glyph('*', 4, '#.#/.#./#.#');
glyph('&', 1, '.##../#..#./#.#../.#.../#.#.#/#..#./.##.#');
glyph('#', 3, '.##./####/####/.##.');                     // a bullet
glyph('$', 2, '.###./#####/##.##/#####/.###.');           // a coin (Taler)
glyph('_', 8, '####');
glyph('^', 1, '..#../.###./#####');                       // arrow up (lists)
glyph('`', 5, '#####/.###./..#..');                       // arrow down (lists)
glyph('@', 2, '.#.#./#####/#####/.###./..#..');           // a heart (LP)

const CODES = Array.from({ length: 96 }, (_, i) => String.fromCharCode(32 + i));
const missing = CODES.filter((c) => !G[c] && c !== '\x7f');
// the rest of the ASCII range: an empty box, so nothing goes missing silently
for (const c of missing) glyph(c, 1, '###/#.#/#.#/#.#/#.#/#.#/###');

/** advance of a glyph: its width plus one pixel of space */
const advance = (ch) => (G[ch] ? G[ch].w + 1 : 0);

/** width of a text in pixels (no space after the last glyph) */
function textWidth(s) {
  let w = 0;
  for (const ch of s) w += advance(ch);
  return Math.max(0, w - 1);
}

// DIN 66003: the German umlauts on the places of { | } [ \ ] ~
const DIN = { 'ä': '{', 'ö': '|', 'ü': '}', 'Ä': '[', 'Ö': '\\', 'Ü': ']', 'ß': '~' };
const TYPO = { '„': '"', '“': '"', '”': '"', '‚': "'", '‘': "'", '’': "'", '–': '-', '—': '-', '…': '...', '×': '*', '«': '"', '»': '"' };
function encode(s) {
  let out = '';
  for (const ch of s) {
    if (DIN[ch]) out += DIN[ch];
    else if (TYPO[ch]) out += TYPO[ch];
    else if ('{|}[\\]~'.includes(ch)) throw new Error(`Zeichen „${ch}“ ist im Spiel ein Umlaut, bitte nicht im Text verwenden: ${s}`);
    else if (ch === '\n') out += ch;   // line break of wrapped texts
    else if (ch.charCodeAt(0) < 32 || ch.charCodeAt(0) > 126) throw new Error(`Zeichen „${ch}“ gibt es in der Schrift nicht: ${s}`);
    else out += ch;
  }
  return out;
}

module.exports = { G, CODES, advance, textWidth, encode, CELL_W: 8, CELL_H: 12 };
