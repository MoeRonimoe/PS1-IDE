// The three levels of the dungeon crawler template SCHICHTWECHSEL as text maps (24 x 24 tiles):
// composes them, checks them (closed borders, keys for the locks, links, every floor reachable,
// note lines short enough) and writes src/levels.h.
//   node tools/gen-assets/crawl-levels.js <src-dir>    check and write levels.h
//   node tools/gen-assets/crawl-levels.js --print      check and print the maps
'use strict';
const W = 24, H = 24;

function level(name) {
  const g = Array.from({ length: H }, () => Array(W).fill('#'));
  const L = {
    name, g, notes: [], links: [], start: null,
    rect(x0, y0, x1, y1, c) { for (let y = y0; y <= y1; y++) for (let x = x0; x <= x1; x++) g[y][x] = c; return L; },
    put(x, y, c) { g[y][x] = c; return L; },
    note(x, y, text) { g[y][x] = 'n'; L.notes.push({ x, y, text }); return L; },
    link(fx, fy, tx, ty) { L.links.push({ fx, fy, tx, ty }); return L; },
    rows() { return g.map((r) => r.join('')); },
  };
  return L;
}

// ------------------------------------------------------------------ Erste Sohle
const l1 = level('ERSTE SOHLE');
l1.rect(1, 3, 7, 8, 'B').rect(2, 4, 6, 7, '_')
  .put(1, 5, 'K').put(3, 5, 'S').put(4, 6, 'l').put(7, 5, 'D')
  .note(2, 4, 'SCHICHTBUCH, NACHTSCHICHT:\nAM ALTEN MANN DURCHGESCHLAGEN.\nDAHINTER SILBER WIE NIE.\nOBERSTEIGER BRANDT SAGT: WEITER.\n\nSEITHER KEINE MELDUNG.');
l1.rect(8, 5, 20, 5, '=').put(11, 5, 'H').put(20, 5, 'o');
// Vorratskammer
l1.rect(10, 3, 10, 4, '.').rect(8, 1, 12, 2, ',').put(8, 1, '1').put(12, 1, '3').put(9, 2, 'r').put(12, 2, 'r').put(10, 1, 'l');
// Kammer im Nordosten
l1.rect(16, 4, 16, 4, '.').rect(14, 1, 19, 3, '.').put(18, 2, 'k').put(19, 1, '2').put(17, 1, 'l')
  .note(14, 1, 'KOBOLDE IN DER STRECKE!\nSIE WERFEN MIT STEINEN UND\nHALTEN SICH AUF ABSTAND.\nRIEKES SCHLEUDER REICHT WEIT.');
// Gang nach Sueden, Querschlag
l1.rect(13, 6, 13, 10, '.').rect(10, 11, 16, 13, ',').put(13, 12, 'l').put(11, 13, 'r').put(15, 13, 'a')
  .note(10, 11, 'HIER KLINGT DER FELS HOHL.\nBRUECHIGES GESTEIN HAUT JOST\nMIT DER KEILHAUE AUF.');
// Westen hinter dem Bruch
l1.rect(7, 12, 9, 12, ',').put(6, 12, 'x').rect(2, 11, 5, 14, ',').put(2, 12, 'M').put(5, 14, '4');
// Tuer nach Sueden, Halle
l1.rect(13, 14, 13, 16, '.').put(13, 15, 'D');
l1.rect(9, 17, 17, 21, '.').put(11, 19, '#').put(15, 19, '#').put(10, 20, 'k').put(16, 18, 'r').put(16, 20, 'r').put(13, 19, 'l')
  .note(9, 17, 'DIE FAHRT ZUR ZWEITEN SOHLE\nIST ABGESCHLOSSEN. DEN\nSCHLUESSEL HAT DER STEIGER\nHINTER DAS GITTER GELEGT.\nDAS GITTER HEBT SICH, WENN\nDER HUNT AUF DER PLATTE STEHT.');
// Fahrt nach unten
l1.put(18, 19, 'L').rect(19, 17, 22, 21, '.').put(22, 17, 'M').put(22, 21, '>').put(20, 19, 'l');
// Schatzkammer hinter dem Gitter (Hebel im Osten)
l1.put(8, 19, 'G').rect(2, 18, 7, 21, ',').put(2, 18, '6').put(2, 21, '7').put(6, 21, '2').put(4, 19, 'a');
// Ostfluegel hinter dem Gitter (Trittplatte am Ende des Gleises)
l1.rect(19, 6, 19, 6, '.').put(19, 7, 'G').rect(18, 8, 22, 10, '.').put(22, 10, '5').put(18, 10, '1').put(21, 7, '$').put(20, 9, 'l');
// Asselkammer mit Hebel
l1.rect(17, 12, 18, 12, '.').rect(19, 12, 22, 15, '.').put(20, 13, 'a').put(21, 15, 'a').put(22, 14, 'h').put(20, 12, 'l');
l1.link(20, 5, 19, 7).link(22, 14, 8, 19);
l1.start = { x: 3, y: 5, dir: 1 };

// ------------------------------------------------------------------ Zweite Sohle
const l2 = level('ZWEITE SOHLE');
l2.rect(1, 1, 7, 6, 'B').rect(2, 2, 6, 5, '_').put(1, 3, 'K').put(6, 2, '<').put(4, 4, 'S').put(4, 3, 'l').put(4, 6, 'D')
  .note(2, 2, 'ZWEITE SOHLE. DIE PUMPE STEHT\nSTILL, DIE HAUPTSTRECKE LAEUFT\nVOLL. IM WESTEN SAMMELN SICH\nSCHLAGWETTER: KEIN FEUER DORT!');
l2.rect(4, 7, 4, 9, '.').rect(4, 10, 18, 10, '=').rect(12, 10, 14, 10, '~').put(6, 10, 'r').put(9, 10, 'a');
// Pumpenkammer
l2.rect(9, 6, 9, 9, '.').rect(9, 2, 13, 5, ',').put(13, 3, 'P').put(10, 2, 'k').put(12, 5, 'k').put(11, 3, 'l')
  .note(9, 2, 'DIE PUMPE HAELT DIE SOHLE\nTROCKEN. HEBEL UMLEGEN, DANN\nLAEUFT DAS WASSER AB.');
// Schlagwetter im Westen hinter der Wettertuer
l2.rect(4, 11, 4, 13, '.').put(4, 14, 'W').rect(2, 15, 7, 18, '%').put(3, 16, 'i').put(6, 17, 'i').put(2, 18, 'M').put(7, 15, '1')
  .note(3, 12, 'WETTERTUER AUF, DANN ZIEHEN\nFRISCHE WETTER DURCH DIE\nSTRECKE. SCHLAGWETTER\nBRENNEN SONST WIE PULVER.');
l2.put(4, 19, 'D').rect(2, 20, 8, 22, ',').put(8, 22, 'M').put(5, 21, 'a').put(2, 22, '3').put(2, 20, '7').put(6, 20, 'l');
// Kammer im Sueden
l2.rect(10, 11, 10, 13, '.').rect(9, 14, 11, 18, ',').put(10, 15, 'r').put(9, 17, 'r').put(11, 14, 'r').put(9, 18, '4').put(11, 18, '6').put(12, 16, '$').put(10, 16, 'l');
// Norden hinter dem Bruch
l2.rect(18, 5, 18, 9, '.').put(18, 6, 'x').rect(15, 1, 21, 4, ',').put(21, 1, 'M').put(15, 1, '2').put(16, 4, '2').put(19, 2, 'k').put(17, 2, 'l').put(22, 2, '$');
// Hoehle der Asselkoenigin
l2.rect(17, 11, 17, 13, '.').rect(13, 14, 20, 21, ':')
  .put(15, 16, '#').put(18, 16, '#').put(15, 19, '#').put(18, 19, '#').put(16, 18, 'Q')
  .put(14, 14, 'l').put(20, 14, 'l').put(14, 21, 'l').put(20, 21, 'l')
  .put(21, 18, 'G').put(22, 18, '>');
l2.link(13, 3, 12, 10).link(-1, -1, 21, 18);
l2.start = { x: 4, y: 4, dir: 2 };

// ------------------------------------------------------------------ Der Alte Mann
const l3 = level('DER ALTE MANN');
l3.rect(9, 1, 13, 3, ',').put(10, 1, '<').put(12, 1, 'K').put(11, 2, 'S').put(13, 2, 'c')
  .note(9, 3, 'SCHLAEGEL UND EISEN, IN DEN\nFELS GEHAUEN. HIER HABEN DIE\nALTEN GEGRABEN, VOR\nHUNDERTEN VON JAHREN.');
l3.rect(11, 4, 11, 6, ',').rect(5, 6, 11, 6, ',').rect(5, 7, 5, 9, ',').put(7, 6, 'A');
// Kristallhoehle
l3.rect(2, 10, 8, 15, ':').put(2, 10, 'c').put(8, 12, 'c').put(4, 15, 'c').put(3, 12, 'A').put(7, 14, 'A').put(2, 15, 'M').put(6, 10, '6')
  .put(1, 12, '$').put(9, 11, '$').put(5, 12, '#');
// Osten: Koboldkammer mit dem Schluessel
l3.rect(12, 6, 18, 6, ',').rect(18, 2, 18, 5, ',').rect(16, 1, 21, 3, ',').put(20, 1, 'k').put(21, 3, 'k').put(16, 1, '5').put(21, 2, '1').put(19, 2, 'c').put(22, 1, '$');
// Schlagwetter-Tasche (nur mit Feuer zu raeumen)
l3.rect(18, 7, 18, 9, ',').rect(17, 10, 21, 12, '%').put(19, 11, 'i').put(21, 12, 'M').put(17, 12, '2')
  .note(19, 6, 'SCHLAGWETTER! DIE ALTEN HATTEN\nKEINE WETTERTUEREN. SIE HABEN\nES ABGEBRANNT, AUS SICHERER\nENTFERNUNG.');
// verschlossene Kammer suedlich der Kristallhoehle
l3.put(5, 16, 'L').rect(3, 17, 7, 19, ',').put(3, 19, 'M').put(7, 17, 'A').put(5, 19, '3').put(7, 19, '7');
// Weg zur grossen Halle
l3.rect(9, 13, 12, 13, ',').rect(12, 14, 12, 15, ',').put(12, 15, 'D').put(10, 13, 'k');
l3.rect(9, 16, 20, 22, ':').put(11, 18, '#').put(18, 18, '#').put(11, 21, '#').put(18, 21, '#').put(15, 19, 'X')
  .put(9, 16, 'c').put(20, 16, 'c').put(9, 22, 'c').put(20, 22, 'c').put(14, 16, '2').put(21, 19, '$');
l3.start = { x: 11, y: 2, dir: 2 };

const LEVELS = [l1, l2, l3];

// ------------------------------------------------------------------ Pruefen
const WALL = '#B$x';
const FLOOR = '.,_:=%~';
const PROP = 'hPHK<>Mn';
const PASS = 'Sloc1234567rakiAQXDWLG';
const ITEM = '1234567';
const MON = 'rakiAQX';

function check(L) {
  const g = L.g;
  const errs = [];
  for (let y = 0; y < H; y++)
    for (let x = 0; x < W; x++) {
      const c = g[y][x];
      if (!(WALL + FLOOR + PROP + PASS).includes(c)) errs.push(`unbekanntes Zeichen ${c} bei ${x},${y}`);
      if ((x === 0 || y === 0 || x === W - 1 || y === H - 1) && !WALL.includes(c)) errs.push(`Rand offen bei ${x},${y}`);
    }
  const keys = L.rows().join('').split('5').length - 1;
  const locks = L.rows().join('').split('L').length - 1;
  if (keys < locks) errs.push(`${locks} Schloesser, aber ${keys} Schluessel`);
  for (const k of L.links) {
    if (k.fx >= 0 && !'ohP'.includes(g[k.fy][k.fx])) errs.push(`Verbindung von ${k.fx},${k.fy} (${g[k.fy][k.fx]}) ist kein Hebel/Platte/Pumpe`);
    if (!'G~'.includes(g[k.ty][k.tx])) errs.push(`Verbindung nach ${k.tx},${k.ty} (${g[k.ty][k.tx]}) ist kein Gitter/Wasser`);
  }
  for (const n of L.notes) if (n.text.split('\n').some((l) => l.length > 32)) errs.push(`Tafel ${n.x},${n.y}: Zeile zu lang`);
  // Erreichbarkeit: Bruch, Tueren, Gitter (mit Ausloeser), Wasser (mit Pumpe) gelten als offen
  const seen = Array.from({ length: H }, () => Array(W).fill(false));
  const q = [[L.start.x, L.start.y]];
  seen[L.start.y][L.start.x] = true;
  const open = (c) => FLOOR.includes(c) || PASS.includes(c) || c === 'x' || c === 'H';
  while (q.length) {
    const [x, y] = q.shift();
    for (const [dx, dy] of [[1, 0], [-1, 0], [0, 1], [0, -1]]) {
      const nx = x + dx, ny = y + dy;
      if (nx < 0 || ny < 0 || nx >= W || ny >= H || seen[ny][nx]) continue;
      if (!open(g[ny][nx])) continue;
      seen[ny][nx] = true;
      q.push([nx, ny]);
    }
  }
  const near = (x, y) => [[1, 0], [-1, 0], [0, 1], [0, -1]].some(([dx, dy]) => seen[y + dy] && seen[y + dy][x + dx]);
  for (let y = 0; y < H; y++)
    for (let x = 0; x < W; x++) {
      const c = g[y][x];
      if ((open(c) && c !== 'x') && !seen[y][x]) errs.push(`${c} bei ${x},${y} nicht erreichbar`);
      if (PROP.includes(c) && !near(x, y)) errs.push(`${c} bei ${x},${y} steht nirgends an`);
    }
  if (g[L.start.y][L.start.x] !== 'S') errs.push('Start ist nicht S');
  const count = (set) => [...L.rows().join('')].filter((c) => set.includes(c)).length;
  return { errs, kumpel: count('M'), items: count(ITEM), mons: count(MON) };
}

function header(LV) {
  const AMB = [[92, 84, 70], [84, 84, 90], [76, 80, 98]];
  const ROCK = [0, 0, 1];
  const cs = s => '"' + s.replace(/\\/g, '\\\\').replace(/"/g, '\\"').replace(/\n/g, '\\n') + '"';
  let o = [];
  o.push('/* Die drei Sohlen von SCHICHTWECHSEL als Text-Karten (24 x 24 Felder, ein Feld = 2,56 m).');
  o.push(' *');
  o.push(' * Stoesse:  #  Fels   B  Mauerung   $  Silbererz (aufhauen)   x  Bruchgestein (aufhauen, Dynamit)');
  o.push(' * Strecken: .  Ausbau (Holz)   ,  Fels   _  Fuellort   :  Halle (5 m hoch)   =  Gleis');
  o.push(' *           %  Schlagwetter   ~  Wasser (abpumpen)   S  Start');
  o.push(' * Dinge:    l  Grubenlampe   c  Kristall   o  Trittplatte   h  Hebel   P  Pumpe   H  Hunt');
  o.push(' *           K  Foerderkorb (Rast)   <  >  Fahrt nach oben / unten   n  Tafel   M  Kumpel');
  o.push(' *           D  Tuer   W  Wettertuer   L  verschlossene Tuer   G  Gitter');
  o.push(' * Funde:    1 Oel  2 Dynamit  3 Verband  4 Brot  5 Schluessel  6 Silber  7 Riechsalz');
  o.push(' * Wesen:    r Ratte  a Assel  k Kobold  i Irrlicht  A Alter  Q Koenigin  X Bergmoench');
  o.push(' *');
  o.push(' * links: Hebel, Platte oder Pumpe (fx, fy) -> Gitter oder Wasser (tx, ty); fx = -1: der Endgegner');
  o.push(' */');
  o.push('#ifndef LEVELS_H');
  o.push('#define LEVELS_H');
  o.push('');
  o.push('#define CR_W 24');
  o.push('#define CR_H 24');
  o.push('#define CR_LEVELS ' + LV.length);
  o.push('');
  o.push('typedef struct { signed char fx, fy, tx, ty; } CrLink;');
  o.push('typedef struct { signed char x, y; const char *text; } CrNote;');
  o.push('typedef struct {');
  o.push('    const char   *name;');
  o.push('    const char   *rows[CR_H];');
  o.push('    signed char   startX, startY, startDir;   /* Richtung: 0 N, 1 O, 2 S, 3 W */');
  o.push('    signed char   nlinks, nnotes;');
  o.push('    const CrLink *links;');
  o.push('    const CrNote *notes;');
  o.push('    unsigned char rock;                       /* 0 = Fels, 1 = Alter Mann (alte Baue, Hoehlen) */');
  o.push('    unsigned char ambR, ambG, ambB;           /* Grundlicht                                 */');
  o.push('} CrLevel;');
  o.push('');
  LV.forEach((L, i) => {
    if (L.rows.length !== 24 || L.rows.some(r => r.length !== 24)) throw new Error('size ' + L.name);
    o.push(`static const CrLink crLinks${i}[] = {`);
    (L.links.length ? L.links : [{ fx: 0, fy: 0, tx: 0, ty: 0 }]).forEach(k => o.push(`    { ${k.fx}, ${k.fy}, ${k.tx}, ${k.ty} },`));
    o.push('};');
    o.push(`static const CrNote crNotes${i}[] = {`);
    L.notes.forEach(n => o.push(`    { ${n.x}, ${n.y}, ${cs(n.text)} },`));
    o.push('};');
    o.push('');
  });
  o.push('static const CrLevel crLevels[CR_LEVELS] = {');
  LV.forEach((L, i) => {
    o.push(`    { ${cs(L.name)}, {`);
    L.rows.forEach((r, y) => o.push(`        ${cs(r)},${y % 4 === 0 ? ' /* ' + y + ' */' : ''}`));
    o.push(`      }, ${L.start.x}, ${L.start.y}, ${L.start.dir}, ${L.links.length}, ${L.notes.length}, crLinks${i}, crNotes${i},`);
    o.push(`      ${ROCK[i]}, ${AMB[i].join(', ')} },`);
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
  console.log(`${L.name}: ${r.kumpel} Kumpel, ${r.items} Gegenstaende, ${r.mons} Kreaturen`);
  if (print) console.log(L.rows().map((s, i) => String(i).padStart(2) + ' ' + s).join('\n'));
  for (const e of r.errs) console.log('  FEHLER: ' + e);
  bad += r.errs.length;
}
const out = process.argv.slice(2).find((a) => !a.startsWith('--'));
if (bad) process.exitCode = 1;
else if (out) {
  const fs = require('fs');
  const path = require('path');
  fs.mkdirSync(out, { recursive: true });
  fs.writeFileSync(path.join(out, 'levels.h'), header(LEVELS.map((L) => ({ name: L.name, rows: L.rows(), notes: L.notes, links: L.links, start: L.start }))));
  console.log('levels.h geschrieben');
}
