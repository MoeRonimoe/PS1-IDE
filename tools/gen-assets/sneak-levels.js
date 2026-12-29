// The three levels of the stealth template KATZENSPRUNG as text maps (32 x 32 tiles of 1.28 m):
// composes them, checks them (closed borders, every floor reachable, things placed against a wall,
// guard routes walkable and connected, notes short enough) and writes src/levels.h.
//   node tools/gen-assets/sneak-levels.js <src-dir>    check and write levels.h
//   node tools/gen-assets/sneak-levels.js --print      check and print the maps
'use strict';
const W = 32, H = 32;

function level(name, sub) {
  const g = Array.from({ length: H }, () => Array(W).fill('#'));
  const L = {
    name, sub, g, notes: [], guards: [], start: null, code: [0, 0, 0],
    rect(x0, y0, x1, y1, c) { for (let y = y0; y <= y1; y++) for (let x = x0; x <= x1; x++) g[y][x] = c; return L; },
    frame(x0, y0, x1, y1, c) {
      for (let x = x0; x <= x1; x++) { g[y0][x] = c; g[y1][x] = c; }
      for (let y = y0; y <= y1; y++) { g[y][x0] = c; g[y][x1] = c; }
      return L;
    },
    put(x, y, c) { g[y][x] = c; return L; },
    puts(c, ...pts) { for (const [x, y] of pts) g[y][x] = c; return L; },
    note(x, y, text) { g[y][x] = '4'; L.notes.push({ x, y, text }); return L; },
    guard(kind, name, route) { L.guards.push({ kind, name, route }); return L; },
    rows() { return g.map((r) => r.join('')); },
  };
  return L;
}

// Blickrichtungen der Wachen: 0 N, 1 NO, 2 O, 3 SO, 4 S, 5 SW, 6 W, 7 NW, -1 = in Laufrichtung
const N = 0, NE = 1, E = 2, SE = 3, S = 4, SW = 5, Wd = 6, NW = 7, ANY = -1;

// Zeilen in Kurzschrift: je Eintrag ein Zeichen und wie oft es kommt ("#15 E #16")
function rle(s) {
  return s.trim().split(/\s+/).map((tok) => tok[0].repeat(tok.length > 1 ? +tok.slice(1) : 1)).join('');
}
function fromRows(name, sub, rows) {
  const L = level(name, sub);
  rows.forEach((r, y) => {
    const s = rle(r);
    if (s.length !== W) throw new Error(`${name}: Zeile ${y} hat ${s.length} Zeichen: ${s}`);
    for (let x = 0; x < W; x++) L.g[y][x] = s[x];
  });
  if (rows.length !== H) throw new Error(`${name}: ${rows.length} Zeilen`);
  return L;
}
const noteAt = (L, x, y, text) => { if (L.g[y][x] !== '4') throw new Error(`${L.name}: keine Notiz bei ${x},${y}`); L.notes.push({ x, y, text }); };

// ------------------------------------------------------------------ I. Der Park
const l1 = fromRows('I. DER PARK', 'UEBER DIE MAUER IST ES NUR EIN KATZENSPRUNG', [
  '#32',
  '#15 E #16',
  'M .5 o :18 o .5 M',
  'M .5 :3 p :12 p :3 .5 M',
  'M .5 :20 .5 M',
  'M h12 . h ,2 h . h12 M',
  'M H11 .3 ,2 .3 H11 M',
  'M 1 .9 H .3 ,2 .3 H G .8 6 M',
  'M . h3 . h3 T 7 H .3 ,2 .3 H .10 M',
  'M .13 p ,2 p .5 H2 . H2 .3 M',
  'M . h2 . h4 .2 .4 ,2 .4 .10 M',
  'M .10 H .3 ,2 .3 H .2 c .4 G .2 M',
  'M G .7 c . H ,8 H .10 M',
  'M H4 . H6 ,8 H5 . H5 M',
  'M .11 ,2 ~4 ,2 .11 M',
  'M . ,10 ,2 ~ U2 ~ ,2 ,10 . M',
  'M . ,10 ,2 ~ U2 ~ ,2 ,10 . M',
  'M .11 ,2 ~4 ,2 .11 M',
  'M H4 . H6 ,8 H5 . H5 M',
  'M .10 H ,8 H .10 M',
  'M .9 1 H .3 ,2 .3 H .7 1 .2 M',
  'M .2 G .3 G .3 H .3 ,2 .3 H . #8 . M',
  'M .10 H .2 p ,2 p .2 . . # k2 8 w2 F # . M',
  'M .10 . .3 ,2 .3 . . # w6 # . M',
  'M .5 G .4 . .3 ,2 .3 H . D w6 # . M',
  'M .10 H .3 ,2 .3 H . # w 4 w4 # . M',
  'M .10 H .3 ,2 .3 H . # w4 3 w # . M',
  'M .2 G .5 G . H .3 ,2 .3 H G # 2 w2 T w k # . M',
  'M .6 2 .3 H .3 ,2 .3 H . #8 . M',
  'M @ .9 H .3 ,2 .3 H .10 M',
  'M H11 .8 H11 M',
  'M32',
]);
noteAt(l1, 24, 25, 'ZETTEL AM SCHUPPENTOR:\nDER SCHLUESSEL ZUM WINTERGARTEN\nHAENGT HINTEN AN DER WAND.\nHAUPTSCHALTER DER LATERNEN\nNICHT ANFASSEN!\n          - GAERTNER POHL');
l1.start = { x: 1, y: 29, dir: N };
l1.guard('w', 'ERNST', [[12, 4, 20, Wd], [13, 10, 0, ANY], [12, 14, 0, ANY], [12, 19, 0, ANY], [15, 27, 40, S], [15, 27, 25, E], [15, 27, 25, Wd],
  [19, 19, 0, ANY], [19, 12, 0, ANY], [18, 6, 0, ANY], [19, 4, 20, E]])
  .guard('w', 'BRUNO', [[16, 3, 50, S], [16, 3, 30, SE], [16, 3, 50, S], [16, 3, 30, SW]])
  .guard('d', 'HASSO', [[21, 8, 10, ANY], [29, 8, 10, ANY], [29, 12, 0, ANY], [24, 11, 10, ANY], [21, 11, 0, ANY]]);

// ------------------------------------------------------------------ II. Die Villa
const l2 = fromRows('II. DIE VILLA', 'DER KONSUL VERGISST NIE EINE ZAHL', [
  '#32',
  '# l _6 l # l .10 l # l _6 X #',
  '# _6 T _ # .3 _ O _2 O _ . 9 . # _8 #',
  '# _2 B _ B _3 # .3 _6 .3 # _3 T _4 #',
  '# _2 B _ B _3 D .3 _2 T _3 .3 Q _4 7 _3 #',
  '# 1 _ B _ B _3 # m .2 _6 .3 # _8 #',
  '# _2 B _ B _ 5 _ # .3 _6 .3 # _7 m #',
  '# _2 B _ B _3 # .9 S . s # _8 #',
  '# _2 B _ B _3 # #2 D #2 E #6 # _2 O _5 #',
  '# m _5 4 _ # l :10 l # _8 #',
  '# _2 O _4 s # :2 c :6 c :2 # s _6 l #',
  '# #3 D #4 # :12 # #3 D #4 #',
  '# =8 D :4 _4 :4 D =8 #',
  '# #3 D #4 # S :3 _4 :4 # # D #6 #',
  '# l .6 s # :4 _4 :4 # l :5 S : #',
  '# m .7 # :4 _4 :3 C # :8 #',
  '# .8 # :4 _4 :4 # :7 1 #',
  '# . 8 T4 .2 D :4 _4 :4 # :2 T4 :2 #',
  '# .2 T4 8 . # :4 _4 :4 D :2 T4 :2 #',
  '# .8 # :4 _4 :4 # :7 F #',
  '# m .6 2 # :12 # :8 #',
  '# .8 # :12 # : 6 :2 2 :3 #',
  '# .3 S .3 l # l s :9 l # :7 l #',
  '#15 D #16',
  '#10 o :10 o #10',
  '#10 :10 G : #10',
  '#10 :2 m :6 m :2 #10',
  '#10 :3 o :4 o :3 #10',
  '#10 : 1 :3 m :6 #10',
  '#10 :2 m :6 m :2 #10',
  '#10 o :4 @ :5 o #10',
  '#32',
]);
noteAt(l2, 7, 9, 'IM BUCH "ZAHLEN UND ZINSEN":\nTRESOR ARBEITSZIMMER\n      17 - 42 - 8\nDER KONSUL VERGISST ZAHLEN,\nABER NIE SEIN GELD.');
l2.start = { x: 15, y: 30, dir: N };
l2.code = [17, 42, 8];
l2.guard('w', 'KARL', [[15, 10, 30, N], [20, 11, 20, NE], [20, 21, 20, SE], [15, 22, 30, S], [11, 21, 20, SW], [11, 11, 20, NW]])
  .guard('w', 'OTTO', [[11, 2, 20, Wd], [20, 3, 0, ANY], [20, 6, 20, E], [11, 6, 0, ANY], [8, 4, 0, ANY], [2, 9, 30, S], [8, 4, 0, ANY], [11, 6, 10, N]])
  .guard('b', 'ANTON', [[27, 20, 40, S], [24, 15, 30, N], [26, 12, 0, ANY], [12, 12, 0, ANY], [5, 12, 0, ANY], [2, 15, 30, NW], [7, 21, 20, S],
    [5, 12, 0, ANY], [12, 12, 0, ANY], [26, 12, 0, ANY]])
  .guard('w', 'FRANZ', [[24, 12, 30, Wd], [29, 12, 30, E]]);

// ------------------------------------------------------------------ III. Die Galerie
const l3 = fromRows('III. DIE GALERIE', 'DER NACHTFALTER FLIEGT HEUTE NACHT', [
  '#32',
  '# l _8 l # l .6 l # l _8 l #',
  '# _2 T 9 _6 # .3 T .4 # _ c _2 P _2 c _2 #',
  '# _7 O _2 # .6 S . # _10 #',
  '# _9 s # .7 m # m _9 #',
  '# #3 D #3 D #2 # .8 # _10 #',
  '# S .4 m .3 S # 7 .7 # G _9 #',
  '# .6 5 .3 # .8 # _7 6 _2 #',
  '# S .9 # .7 s # _10 #',
  '# .10 # .8 # _ 4 _8 #',
  '# .10 # .8 # s _9 #',
  '# #5 D #8 D #9 Q #5 #',
  '# l =3 c =4 c =6 l =3 c =4 c =3 l #',
  '# =30 #',
  '# = _28 = #',
  'E = _6 m _14 m _6 = #',
  '# = _28 = #',
  '# =30 #',
  '# l =3 c =4 c =6 s =3 c =4 c =3 l #',
  '# #5 D #8 _2 #8 D #5 #',
  '# s .10 # :2 _2 :2 # :10 l #',
  '# .10 l # :2 _2 :2 # :11 #',
  '# .11 # :2 _2 :2 # :11 #',
  '# .9 8 . # :2 _2 :2 # :8 1 :2 #',
  '# .4 T .6 # o : _2 : o # :4 T :6 #',
  '# .11 # :2 _2 :2 # :11 #',
  '# .11 # :2 _2 :2 # :11 #',
  '# .2 S .5 O .2 # :2 _2 : C # :7 S :3 #',
  '# .5 2 .5 # :2 _2 :2 # : 2 :9 #',
  '# l .9 m # 1 : @ _ :2 # l :8 s : #',
  '#32',
  '#32',
]);
noteAt(l3, 22, 9, 'DER NACHTFALTER, OEL, 1911.\nERWORBEN AUS DEM NACHLASS FINK.\nKLINGELDRAHT AM RAHMEN:\nWER IHN ABNIMMT, WECKT DAS HAUS.');
l3.start = { x: 15, y: 29, dir: N };
l3.guard('k', 'KROLL', [[3, 16, 40, Wd], [14, 16, 0, ANY], [28, 16, 40, E], [28, 13, 20, N], [17, 13, 0, ANY], [3, 17, 0, ANY]])
  .guard('w', 'EMIL', [[24, 26, 40, S], [25, 21, 0, ANY], [25, 18, 20, Wd], [25, 13, 20, N], [25, 17, 0, ANY], [24, 26, 30, E]])
  .guard('w', 'PAUL', [[6, 22, 30, S], [6, 18, 0, ANY], [6, 13, 0, ANY], [6, 9, 20, N], [6, 13, 0, ANY], [10, 16, 20, E], [6, 18, 0, ANY]])
  .guard('b', 'ANTON', [[15, 8, 50, N], [15, 13, 0, ANY], [11, 14, 0, ANY], [6, 13, 0, ANY], [6, 7, 40, Wd], [6, 13, 0, ANY], [15, 13, 0, ANY]]);

const LEVELS = [l1, l2, l3];

// ------------------------------------------------------------------ Pruefen
// hoch (Weg und Sicht): # M H B S G c C U E D Q   niedrig (Weg, Sicht nur geduckt): h T O k o X P
// nur Weg: ~ l p   frei: Boeden, Funde, s F m @
const TALL = '#MHBSGcCUEDQ';
const LOW = 'hTOkoXP';
const POST = '~lp';
const FLOOR = '.,_:=w';
const FREE = FLOOR + 'sFm@123456789';
const WALLISH = '#MHB';                      // daran haengen Schalter und Sicherungskasten
const blocks = (c) => TALL.includes(c) || LOW.includes(c) || POST.includes(c);

function check(L) {
  const g = L.g;
  const errs = [];
  const at = (x, y) => (x < 0 || y < 0 || x >= W || y >= H ? '#' : g[y][x]);
  for (let y = 0; y < H; y++)
    for (let x = 0; x < W; x++) {
      const c = g[y][x];
      if (!(TALL + LOW + POST + FREE).includes(c)) errs.push(`unbekanntes Zeichen ${c} bei ${x},${y}`);
      if ((x === 0 || y === 0 || x === W - 1 || y === H - 1) && !'#MHE'.includes(c)) errs.push(`Rand offen bei ${x},${y}`);
    }
  // Erreichbarkeit (Tueren und Schloesser gelten als offen)
  const pass = (c) => !blocks(c) || c === 'D' || c === 'Q';
  const reach = Array.from({ length: H }, () => Array(W).fill(false));
  const q = [[L.start.x, L.start.y]];
  reach[L.start.y][L.start.x] = true;
  while (q.length) {
    const [x, y] = q.shift();
    for (const [dx, dy] of [[1, 0], [-1, 0], [0, 1], [0, -1]]) {
      const nx = x + dx, ny = y + dy;
      if (nx < 0 || ny < 0 || nx >= W || ny >= H || reach[ny][nx] || !pass(g[ny][nx])) continue;
      reach[ny][nx] = true;
      q.push([nx, ny]);
    }
  }
  const near = (x, y) => [[1, 0], [-1, 0], [0, 1], [0, -1]].some(([dx, dy]) => reach[y + dy] && reach[y + dy][x + dx]);
  const onWall = (x, y) => [[1, 0], [-1, 0], [0, 1], [0, -1]].some(([dx, dy]) => WALLISH.includes(at(x + dx, y + dy)));
  for (let y = 0; y < H; y++)
    for (let x = 0; x < W; x++) {
      const c = g[y][x];
      if (pass(c) && !reach[y][x]) errs.push(`${c} bei ${x},${y} nicht erreichbar`);
      if ('SGXPCEQ'.includes(c) && !near(x, y)) errs.push(`${c} bei ${x},${y} steht nirgends an`);
      if ('sF'.includes(c) && !onWall(x, y)) errs.push(`${c} bei ${x},${y} haengt an keiner Wand`);
      if (c === 'D' || c === 'Q') {
        const ew = TALL.includes(at(x - 1, y)) && TALL.includes(at(x + 1, y));
        const ns = TALL.includes(at(x, y - 1)) && TALL.includes(at(x, y + 1));
        if (!ew && !ns) errs.push(`Tuer bei ${x},${y} sitzt in keiner Wand`);
      }
    }
  if (g[L.start.y][L.start.x] !== '@') errs.push('Start ist nicht @');
  const count = (c) => [...L.rows().join('')].filter((k) => k === c).length;
  if (count('E') !== 1) errs.push(`${count('E')} Ausgaenge`);
  for (const n of L.notes) {
    if (n.text.split('\n').some((l) => l.length > 32)) errs.push(`Notiz ${n.x},${n.y}: Zeile zu lang`);
    if (n.text.split('\n').length > 7) errs.push(`Notiz ${n.x},${n.y}: zu viele Zeilen`);
  }
  // Wachen: jeder Wegpunkt begehbar, je zwei Punkte verbunden (Wachen haben die Schluessel)
  const bfs = (sx, sy) => {
    const d = Array.from({ length: H }, () => Array(W).fill(-1));
    const qq = [[sx, sy]];
    d[sy][sx] = 0;
    while (qq.length) {
      const [x, y] = qq.shift();
      for (const [dx, dy] of [[1, 0], [-1, 0], [0, 1], [0, -1]]) {
        const nx = x + dx, ny = y + dy;
        if (nx < 0 || ny < 0 || nx >= W || ny >= H || d[ny][nx] >= 0 || !pass(g[ny][nx])) continue;
        d[ny][nx] = d[y][x] + 1;
        qq.push([nx, ny]);
      }
    }
    return d;
  };
  for (const gd of L.guards) {
    if (!'wdbk'.includes(gd.kind)) errs.push(`Wache ${gd.name}: Art ${gd.kind}`);
    gd.route.forEach(([x, y], i) => {
      if (!pass(g[y][x]) || g[y][x] === 'D' || g[y][x] === 'Q') errs.push(`Wache ${gd.name}: Punkt ${i} (${x},${y}) ist ${g[y][x]}`);
      const [nx, ny] = gd.route[(i + 1) % gd.route.length];
      const d = bfs(x, y);
      if (d[ny][nx] < 0) errs.push(`Wache ${gd.name}: kein Weg von ${x},${y} nach ${nx},${ny}`);
    });
    const [gx, gy] = gd.route[0];
    if (Math.abs(gx - L.start.x) + Math.abs(gy - L.start.y) < 8) errs.push(`Wache ${gd.name} steht zu nah am Start`);
    if (gd.route.length > 12) errs.push(`Wache ${gd.name}: zu viele Wegpunkte`);
  }
  if (L.guards.length > 6) errs.push('zu viele Wachen');
  const loot = [...L.rows().join('')].filter((k) => '56789'.includes(k)).length;
  return { errs, loot, lamps: count('l') + count('p'), guards: L.guards.length };
}

function header(LV) {
  const AMB = [[44, 52, 78], [24, 24, 34], [22, 22, 32]];
  const OUT = [1, 0, 0];
  const cs = (s) => '"' + s.replace(/\\/g, '\\\\').replace(/"/g, '\\"').replace(/\n/g, '\\n') + '"';
  const o = [];
  o.push('/* Die drei Ebenen von KATZENSPRUNG als Text-Karten (32 x 32 Felder, ein Feld = 1,28 m).');
  o.push(' * Erzeugt von tools/gen-assets/sneak-levels.js (prueft auch Wege und Erreichbarkeit).');
  o.push(' *');
  o.push(' * hoch (halten Weg und Sicht auf):');
  o.push(' *   #  Wand / Hauswand   M  Gartenmauer   H  Hecke   B  Buecherregal   E  Ausgang');
  o.push(' *   S  Schrank (Versteck)   G  Gebuesch (Versteck)   c  Statue   C  Standuhr (sichert)');
  o.push(' *   U  Springbrunnen   D  Tuer   Q  verschlossene Tuer (Dietrich)');
  o.push(' * niedrig (halten den Weg auf, verdecken nur, wer sich duckt):');
  o.push(' *   h  Beet   T  Tisch   O  Sofa   k  Kiste   o  Pflanzkuebel   X  Tresor   P  Gemaelde');
  o.push(' * nur der Weg:  ~  Wasser   l  Lampe (innen)   p  Laterne (Park)');
  o.push(' * Boeden:  .  Rasen / Parkett   ,  Kies (laut)   _  Teppich (leise)   :  Stein   =  Dielen (knarren)');
  o.push(' *          w  Bretter   m  Mondlicht (Fenster)   s  Lichtschalter   F  Sicherungskasten   @  Start');
  o.push(' * Funde:   1 Kiesel  2 Aether  3 Schluessel  4 Notiz  5 Ring  6 Taschenuhr  7 Geldboerse');
  o.push(' *          8 Silberbesteck  9 Perlenkette');
  o.push(' *');
  o.push(' * Wachen: Art w Wachmann, d Hund, b Diener, k Oberwachtmeister (Taschenlampe);');
  o.push(' * Wegpunkte mit Wartezeit (1/10 s) und Blickrichtung (0 N ... 7 NW, -1 = Laufrichtung).');
  o.push(' */');
  o.push('#ifndef LEVELS_H');
  o.push('#define LEVELS_H');
  o.push('');
  o.push('#define KZ_W 32');
  o.push('#define KZ_H 32');
  o.push('#define KZ_LEVELS ' + LV.length);
  o.push('#define KZ_MAXGUARDS 6');
  o.push('#define KZ_MAXWAY 12');
  o.push('');
  o.push('typedef struct { signed char x, y; unsigned char wait; signed char look; } KzWay;');
  o.push('typedef struct { char kind; signed char nway; const char *name; const KzWay *way; } KzGuard;');
  o.push('typedef struct { signed char x, y; const char *text; } KzNote;');
  o.push('typedef struct {');
  o.push('    const char    *name, *sub;');
  o.push('    const char    *rows[KZ_H];');
  o.push('    signed char    startX, startY, startDir;  /* Richtung 0 N, 2 O, 4 S, 6 W */');
  o.push('    unsigned char  outdoor;                   /* 1 = Park: Rasen, Hecken, Mondlicht */');
  o.push('    unsigned char  ambR, ambG, ambB;          /* Grundlicht                        */');
  o.push('    signed char    nguards, nnotes;');
  o.push('    const KzGuard *guards;');
  o.push('    const KzNote  *notes;');
  o.push('    unsigned char  code[3];                   /* Zahlen des Tresors                */');
  o.push('} KzLevel;');
  o.push('');
  LV.forEach((L, i) => {
    L.guards.forEach((gd, k) => {
      o.push(`static const KzWay kzWay${i}_${k}[] = {`);
      o.push('    ' + gd.route.map(([x, y, w, l]) => `{ ${x}, ${y}, ${w}, ${l} }`).join(', ') + ',');
      o.push('};');
    });
    o.push(`static const KzGuard kzGuards${i}[] = {`);
    L.guards.forEach((gd, k) => o.push(`    { '${gd.kind}', ${gd.route.length}, ${cs(gd.name)}, kzWay${i}_${k} },`));
    o.push('};');
    o.push(`static const KzNote kzNotes${i}[] = {`);
    (L.notes.length ? L.notes : [{ x: -1, y: -1, text: '' }]).forEach((n) => o.push(`    { ${n.x}, ${n.y}, ${cs(n.text)} },`));
    o.push('};');
    o.push('');
  });
  o.push('static const KzLevel kzLevels[KZ_LEVELS] = {');
  LV.forEach((L, i) => {
    o.push(`    { ${cs(L.name)}, ${cs(L.sub)}, {`);
    L.rows.forEach((r, y) => o.push(`        ${cs(r)},${y % 4 === 0 ? ' /* ' + y + ' */' : ''}`));
    o.push(`      }, ${L.start.x}, ${L.start.y}, ${L.start.dir}, ${OUT[i]}, ${AMB[i].join(', ')},`);
    o.push(`      ${L.guards.length}, ${L.notes.length}, kzGuards${i}, kzNotes${i}, { ${L.code.join(', ')} } },`);
  });
  o.push('};');
  o.push('');
  o.push('#endif');
  return o.join('\n') + '\n';
}

let bad = 0;
const print = process.argv.includes('--print');
for (const L of LEVELS) {
  const r = check(L);
  console.log(`${L.name}: ${r.guards} Wachen, ${r.lamps} Lampen, ${r.loot} Beutestuecke`);
  if (print) {
    console.log('   ' + Array.from({ length: W }, (_, x) => x % 10).join(''));
    console.log(L.rows().map((s, i) => String(i).padStart(2) + ' ' + s).join('\n'));
  }
  for (const e of r.errs) console.log('  FEHLER: ' + e);
  bad += r.errs.length;
}
const out = process.argv.slice(2).find((a) => !a.startsWith('--'));
if (bad) process.exitCode = 1;
else if (out) {
  const fs = require('fs');
  const path = require('path');
  fs.mkdirSync(out, { recursive: true });
  fs.writeFileSync(path.join(out, 'levels.h'), header(LEVELS.map((L) => ({ name: L.name, sub: L.sub, rows: L.rows(), notes: L.notes, guards: L.guards, start: L.start, code: L.code }))));
  console.log('levels.h geschrieben');
}
