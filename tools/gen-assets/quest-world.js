#!/usr/bin/env node
// BRUECKENSCHLAG (RPG template psyq-quest): the world as text.
//
// Everything the game knows about its world is written down here and checked before the game is
// built: the maps as rows of characters, who lives where, what they say, what can be bought, which
// monsters attack, which quests there are. The compiler at the end of this file checks it (unknown
// names, flags that are tested but never set, texts that are too long for their box) and writes
// src/world.h for main.c.
//
//   node tools/gen-assets/quest-world.js <template>/src      writes <template>/src/world.h
//
// Texts are written with real umlauts; the generator turns them into the DIN 66003 letters of the
// game font ({ = ae, | = oe, } = ue, [ = Ae, \ = Oe, ] = Ue, ~ = ss) and wraps them to the width of
// the text box (the font has proportional letters, see quest-font.js). '$' is the coin symbol.
//
// ---- maps ------------------------------------------------------------------------------------
// One character per tile (1 tile = 128 units = 1.28 m), north is up.
//   ground:  . grass   , meadow   : path   = cobbles   _ planks   ~ water   % moor   ; gravel
//   blocks:  # wall (indoors)   W forest   H house (any rectangle of H is one house)   D door
//            | fence   " hedge   X blocked (invisible, shows the map's floor)
//   props:   see PROPS (trees, rocks, barrels ...), placed on the tile with a little jitter
//   anything else is looked up in the map's legend:
//     npc: figure (NPCS) [script: other script than the figure's own] [wander: tiles]
//     critter: model that walks around (chicken)      chest: item (or 'taler') [n]
//     foe: formation (FORMATIONS), visible on the map and walking around [wander]
//     warp: map [to: marker there]   exit at the edge: step on it
//     door: map or script [to: marker]   a door in a house wall: walk against it
//     entry: arrival place for warps and the start        step: script when stepped on
//     look: script when looked at with X [glint: sparkles]   shrine: save point (bildstock)
//     prop: model [rot: quarter turns] [dx, dz: offset]    alt: {flag, off, on} tile changes with a flag
//     ground: tile under the marker   dir: N O S W (facing / arrival direction)   if: flag or !flag
//
// ---- scripts ---------------------------------------------------------------------------------
//   @name                 starts a script (NPCs use the script with their own name)
//   Name: text            a speaker talks (the text is split into pages of three lines)
//   * text                narration
//   if cond / elif cond / else      conditions: flag  !flag  quest q = 2 (= != < <= > >=)
//                                   has item [n]  !has item  gold >= 10  party fips   joined by 'and'
//   ask question          followed by 2-4 answers '- answer', each with its own indented block
//   set f / clear f       flags (up to 255, saved on the memory card)
//   quest q n             quest q is now at step n (the Wanderbuch shows the step's text)
//   give item [n] / take item [n] / gold +n / gold -n / join hero
//   fight formation       battle (no fleeing); when lost, the script ends (wake up at the last rest)
//   shop id / inn price / rest / heal / save
//   warp map marker / fade out / fade in / reload (builds the map again, for alt tiles)
//   sound name / music name (music karte = the map's own) / wait frames / turn npc N|O|S|W
//   call script / stop / ending
'use strict';
const fs = require('fs');
const path = require('path');

const HEROES = { greta: {}, alwine: {}, fips: {} };

// name shown in the text box and the portrait in bilder.png (order of PORTRAITS in quest-art.js)
const SPEAKERS = {
  greta: { name: 'Greta', portrait: 0 },
  alwine: { name: 'Alwine', portrait: 1 },
  fips: { name: 'Fips', portrait: 2 },
  anselm: { name: 'Anselm', portrait: 3 },
  rosa: { name: 'Rosa', portrait: 4 },
  korbinian: { name: 'Korbinian', portrait: 5 },
  hanne: { name: 'Hanne', portrait: 6 },
  lene: { name: 'Lene', portrait: 7 },
  veit: { name: 'Veit', portrait: 8 },
  wendelin: { name: 'Wendelin', portrait: 9 },
  jakob: { name: 'Jakob', portrait: 10 },
  marthe: { name: 'Marthe', portrait: 11 },
  dorle: { name: 'Dorle', portrait: 12 },
  ottokar: { name: 'Ottokar', portrait: 13 },
  moorwicht: { name: 'Moorwicht', portrait: 14 },
  strolch: { name: 'Strolch', portrait: 15 },
  sepp: { name: 'Sepp', portrait: -1 },
  liese: { name: 'Liese', portrait: -1 },
  toni: { name: 'Toni', portrait: -1 },
  alois: { name: 'Alois', portrait: -1 },
  hias: { name: 'Hias', portrait: -1 },
  vroni: { name: 'Vroni', portrait: -1 },
  bertl: { name: 'Bertl', portrait: -1 },
  minka: { name: 'Minka', portrait: -1 },
};

// figures on the maps: speaker, model, body (bones of the model: mann frau kind dick wicht, tier = rigid)
const NPCS = {
  anselm: { model: 'anselm', body: 'dick' },
  rosa: { model: 'rosa', body: 'frau' },
  korbinian: { model: 'korbinian', body: 'dick', idle: 1 },
  hanne: { model: 'hanne', body: 'frau' },
  lene: { model: 'lene', body: 'frau' },
  veit: { model: 'veit', body: 'mann' },
  wendelin: { model: 'wendelin', body: 'mann' },
  jakob: { model: 'jakob', body: 'mann' },
  marthe: { model: 'marthe', body: 'frau', idle: 1 },
  dorle: { model: 'dorle', body: 'frau' },
  ottokar: { model: 'ottokar', body: 'dick' },
  alwine: { model: 'alwine', body: 'frau', idle: 1 },
  fips: { model: 'fips', body: 'kind' },
  moorwicht: { model: 'moorwicht', body: 'wicht' },
  sepp: { model: 'knecht', body: 'mann' },
  liese: { model: 'magd', body: 'frau' },
  toni: { model: 'bub', body: 'kind' },
  alois: { model: 'knecht', body: 'mann' },
  hias: { model: 'knecht', body: 'mann', idle: 1 },
  vroni: { model: 'magd', body: 'frau' },
  bertl: { model: 'bub', body: 'kind' },
  strolch: { model: 'strolch', body: 'tier', script: 'strolch_daheim' },
  minka: { model: 'minka', body: 'tier' },
};

// use: skill of main.c the item casts; equip: waffe, kleidung, talisman; who: heroes that can wear it
const ITEMS = {
  heiltrank: { name: 'Heiltrank', desc: 'Heilt 80 LP bei einer Person.', price: 12, use: 'SK_TRANK' },
  honigtee: { name: 'Honigtee', desc: 'Gibt einer Person 30 KP zurück.', price: 24, use: 'SK_TEE' },
  wegerich: { name: 'Wegerich', desc: 'Heilt Gift und 40 LP bei einer Person.', price: 8, use: 'SK_WEGERICH' },
  riechsalz: { name: 'Riechsalz', desc: 'Weckt eine ohnmächtige Person mit halben LP wieder auf.', price: 40, use: 'SK_RIECHSALZ' },
  brotzeit: { name: 'Brotzeit', desc: 'Brot, Käse und Most: heilt 60 LP bei der ganzen Gruppe.', price: 60, use: 'SK_BROTZEIT' },
  glutkiesel: { name: 'Glutstein', desc: 'Ein glühender Stein zum Werfen: Feuer auf einen Gegner.', price: 30, use: 'SK_GLUTSTEIN' },

  hammer: { name: 'Zimmermannshammer', desc: 'Greta hat ihn seit der Lehre.', equip: 'waffe', atk: 8, who: ['greta'] },
  breitbeil: { name: 'Breitbeil', desc: 'Schwer und scharf, zum Behauen von Balken.', equip: 'waffe', price: 120, atk: 15, who: ['greta'] },
  bundaxt: { name: 'Bundaxt', desc: 'Die Axt der Meister. Trifft hart.', equip: 'waffe', price: 340, atk: 24, spd: -1, who: ['greta'] },
  haselstab: { name: 'Haselstab', desc: 'Alwines Wanderstab aus Haselholz.', equip: 'waffe', atk: 4, mag: 4, who: ['alwine'] },
  eichenstab: { name: 'Eichenstab', desc: 'Kräftiger Stab, in dem noch der Wald flüstert.', equip: 'waffe', price: 150, atk: 8, mag: 10, who: ['alwine'] },
  mistelstab: { name: 'Mistelstab', desc: 'Mit einem Mistelzweig gekrönt. Stärkt Kräuterkunde.', equip: 'waffe', price: 360, atk: 11, mag: 18, who: ['alwine'] },
  astschleuder: { name: 'Astschleuder', desc: 'Selbst geschnitzt, aus einer Astgabel.', equip: 'waffe', atk: 7, who: ['fips'] },
  lederschleuder: { name: 'Lederschleuder', desc: 'Mit Lederband, schießt weit und genau.', equip: 'waffe', price: 140, atk: 13, who: ['fips'] },
  eschenschleuder: { name: 'Eschenschleuder', desc: 'Leicht und zäh. Fips wird noch schneller.', equip: 'waffe', price: 330, atk: 20, spd: 2, who: ['fips'] },

  kluft: { name: 'Zimmermannskluft', desc: 'Schwarzer Cord mit Perlmuttknöpfen.', equip: 'kleidung', def: 6, who: ['greta'] },
  kraeuterkleid: { name: 'Kräuterkleid', desc: 'Grünes Leinen mit vielen Taschen.', equip: 'kleidung', def: 4, who: ['alwine'] },
  lederhose: { name: 'Lederhose', desc: 'Unverwüstlich. Fips hat sie vom großen Bruder.', equip: 'kleidung', def: 4, who: ['fips'] },
  lodenjacke: { name: 'Lodenjacke', desc: 'Warm und wasserdicht.', equip: 'kleidung', price: 90, def: 10 },
  lederweste: { name: 'Lederweste', desc: 'Dickes Rindsleder, hält manchen Hieb ab.', equip: 'kleidung', price: 220, def: 16 },
  filzmantel: { name: 'Filzmantel', desc: 'Dicker Filz, gegen Hauer, Krallen und Kälte.', equip: 'kleidung', price: 420, def: 24 },

  eichelkette: { name: 'Eichelkette', desc: 'Eicheln an einer Schnur. Schützt ein wenig.', equip: 'talisman', price: 100, def: 4, mag: 4 },
  wolfszahn: { name: 'Wolfszahn', desc: 'An einem Lederband. Macht mutig.', equip: 'talisman', price: 260, atk: 6 },
  bernstein: { name: 'Bernstein', desc: 'Warm wie ein Sonnenstrahl. Stärkt Kräuter und Kniffe.', equip: 'talisman', price: 260, mag: 8 },
  gloeckchen: { name: 'Katzenglöckchen', desc: 'Von Minka. Wer es trägt, ist flink.', equip: 'talisman', spd: 5 },
  kleeblatt: { name: 'Glücksklee', desc: 'Vierblättrig und gepresst. Von Lene.', equip: 'talisman', def: 3, spd: 3, mag: 3 },

  brief: { name: 'Lenes Brief', desc: 'Versiegelt, an Jakob in Birkenfeld.', key: true },
  antwort: { name: 'Jakobs Antwort', desc: 'Ein Brief an Lene. Er duftet nach Mehl.', key: true },
  holzkohle: { name: 'Holzkohle', desc: 'Ein Sack Holzkohle vom Köhler Veit, für Korbinian.', key: true },
  naegel: { name: 'Nägel', desc: 'Zweihundert geschmiedete Nägel für den Steg.', key: true },
  balken: { name: 'Eichenbalken', desc: 'Tote Äste der Alten Eiche, kerngesund und hart.', key: true },
};

const SHOPS = {
  laden: { name: 'Hannes Kramladen', items: ['heiltrank', 'wegerich', 'honigtee', 'riechsalz', 'brotzeit', 'lodenjacke', 'eichelkette'] },
  schmiede: { name: 'Schmiede', items: ['breitbeil', 'eichenstab', 'lederschleuder', 'lederweste', 'glutkiesel'] },
  krug: { name: 'Birkenkrug', items: ['heiltrank', 'wegerich', 'honigtee', 'riechsalz', 'brotzeit', 'bundaxt', 'mistelstab', 'eschenschleuder'] },
  krug2: { name: 'Ottokars Truhe', items: ['filzmantel', 'wolfszahn', 'bernstein', 'glutkiesel'] },
};

const QUESTS = {
  steg: {
    name: 'Ein Steg über die Lind',
    steps: [
      'Das Hochwasser hat die Brücke von Lindenau fortgerissen. Bürgermeister Anselm wünscht sich einen Steg. Dafür braucht es Nägel vom Schmied Korbinian und Eichenbalken aus dem Eichwald.',
      'Der Steg steht. Am anderen Ufer der Lind führt der Weg nach Osten, nach Birkenfeld.',
    ],
  },
  naegel: {
    name: 'Nägel vom Schmied',
    steps: [
      'Korbinian fehlt Holzkohle für die Esse. Der Köhler Veit hat seinen Meiler im Eichwald, westlich von Lindenau.',
      'Wildschweine zerwühlen Veits Meiler. Jag sie fort!',
      'Veit hat dir einen Sack Holzkohle mitgegeben. Bring ihn Korbinian in die Schmiede.',
      'Korbinian hat die Nägel geschmiedet. Bring sie Anselm.',
    ],
  },
  balken: {
    name: 'Eichenbalken',
    steps: [
      'Im Eichwald wohnt eine Kräuterfrau, die weiß, welche Eichen man fällen darf.',
      'Alwine führt dich zur Alten Eiche im Süden des Eichwalds. Borkenkäfer fressen sie auf, angeführt von einem riesigen Käfer.',
      'Die Alte Eiche ist gerettet und hat dir ihre toten Äste überlassen: gute Balken für den Steg. Bring sie Anselm.',
    ],
  },
  bach: {
    name: 'Der trockene Bach',
    steps: [
      'In Birkenfeld ist der Birkenbach versiegt, die Mühle steht still. Müller Wendelin gibt Lindenau die Schuld.',
      'Fips ist seinem Hund Strolch ins Moor nachgelaufen. Der Weg ins Moor beginnt im Nordosten von Birkenfeld, am trockenen Bach.',
      'Fips geht mit. Irgendwo im Moor ist Strolch. Und der Bach kommt auch von dort.',
      'Strolch ist wieder da und hat Witterung aufgenommen: Im Nordosten des Moores staut etwas den Bach.',
      'Der Moorwicht lässt den Bach wieder fließen, wenn die Birkenfelder keinen Torf mehr in seinem Moor stechen. Sag es Wendelin.',
      'Wendelin hat eingewilligt, das Mühlrad dreht sich wieder.',
    ],
  },
  bruecke: {
    name: 'Die neue Brücke',
    steps: [
      'Wendelin will mit Anselm reden. Er wartet an der alten Brücke von Lindenau.',
      'Lindenau und Birkenfeld bauen zusammen eine neue Brücke.',
    ],
  },
  minka: {
    name: 'Hannes Katze',
    steps: [
      'Die Krämerin Hanne vermisst ihre graue Katze Minka. Zuletzt lief sie in den Eichwald.',
      'Minka sitzt auf deinem Arm und schnurrt. Bring sie zu Hanne in den Kramladen.',
      'Minka ist wieder daheim. Hanne hat dir Minkas Glöckchen geschenkt.',
    ],
  },
  brief: {
    name: 'Ein Brief nach Birkenfeld',
    steps: [
      'Lene bittet dich, ihrem Jakob in Birkenfeld einen Brief zu bringen. Jakob ist der Sohn des Müllers.',
      'Jakob hat geantwortet. Bring Lene seinen Brief.',
      'Lene hat den Brief gelesen und gestrahlt. Im Frühjahr gibt es eine Hochzeit.',
    ],
  },
  mondkraut: {
    name: 'Mondkraut',
    steps: [
      'Alwine sucht Mondkraut. Es wächst nur auf einer stillen Insel im Moor, im Südosten.',
      'Alwine hat Mondkraut gepflückt und kann jetzt MONDTAU bereiten.',
    ],
  },
};

// monster kinds are defined in main.c (MK_...); the arena is the place of the battle
const FORMATIONS = {
  w1: { mons: ['frischling', 'frischling'], arena: 'wald' },
  w2: { mons: ['kraehe', 'frischling', 'kraehe'], arena: 'wald' },
  w3: { mons: ['borkenkaefer', 'kraehe'], arena: 'wald' },
  w4: { mons: ['frischling', 'keiler'], arena: 'wald' },
  w5: { mons: ['borkenkaefer', 'frischling', 'borkenkaefer'], arena: 'wald' },
  veit: { mons: ['frischling', 'keiler', 'frischling'], arena: 'wald' },
  boss1: { mons: ['borkenkaefer', 'borkenfuerst', 'borkenkaefer'], arena: 'eiche', boss: true },
  m1: { mons: ['irrwisch', 'schlammling'], arena: 'moor' },
  m2: { mons: ['moorkroete', 'kraehe', 'kraehe'], arena: 'moor' },
  m3: { mons: ['schlammling', 'irrwisch', 'schlammling'], arena: 'moor' },
  m4: { mons: ['moorkroete', 'irrwisch', 'moorkroete'], arena: 'moor' },
  m5: { mons: ['keiler', 'schlammling', 'irrwisch'], arena: 'moor' },
  strolch: { mons: ['schlammling', 'moorkroete', 'schlammling'], arena: 'moor' },
  boss2: { mons: ['irrwisch', 'moorwicht', 'irrwisch'], arena: 'damm', boss: true },
};

// characters that stand for a model in every map
const PROPS = {
  T: { model: 'waldbaum', jitter: 28 },
  P: { model: 'obstbaum', jitter: 20 },
  A: { model: 'waldtanne', jitter: 28 },
  Y: { model: 'weissbirke', jitter: 24 },
  B: { model: 'hasel', jitter: 30 },
  O: { model: 'findling', jitter: 24 },
  S: { model: 'schilf', jitter: 30 },
  R: { model: 'baumstumpf', jitter: 24 },
  F: { model: 'bierfass', jitter: 12 },
  K: { model: 'kistenstapel', jitter: 8 },
  L: { model: 'dorflaterne', jitter: 0 },
  U: { model: 'ziehbrunnen', jitter: 0 },
  N: { model: 'dorfbank', jitter: 0 },
  G: { model: 'moorbaum', jitter: 28 },
};

// sounds the scripts may play (main.c has the same order in scriptSfx)
const SCRIPT_SOUNDS = ['hammer', 'platsch', 'bellen', 'heilung', 'stufe', 'quest', 'tuer', 'taler'];
const MUSIC = ['titel', 'dorf', 'wald', 'moor', 'kampf', 'boss', 'fest'];
const START = { map: 'lindenau', marker: '@' };

const doorTo = (map, to) => ({ door: map, to, ground: 'D' });

const MAPS = {
  lindenau: {
    name: 'Lindenau', style: 'dorf', music: 'dorf', arena: 'wald', floor: '.',
    rows: [
      'WWWWWWWWWWWWWWWWWWWWWWWWWWWWW;~~~~WWWWWW',
      'WWWWWWWWWWWWWWWWWWWWWWWWWWWWW;~~~~WWWWWW',
      'WWWWWWWWWWWWWWWWWWWWWWWWWWWWW;~~~~;...WW',
      'WW.HHHHHH...........HHHHHH...;~~~~;...WW',
      'WW.HHHHHHP..HHHHH.T.HHHHHH.T.;~~~~;.A.WW',
      'WW.HHHHHH.,.HHHHH...HHHHHH..,;~~~~;...WW',
      'WW.HHHHHH...HHHHH...HHHHHH...;~~~~;...WW',
      'WW.HHH1HH...HH2HHK..HH4HHH...;~~~~;...WW',
      'WW....:..,T...:.,.....:...N..;~~~~;...WW',
      'WWP...:.FF....:.......:....P.;~~~~;..TWW',
      'WW.,..::::::..:....,..:,.....;~~~~;...WW',
      'WW.........:=========L.....,.;~~~~;...WW',
      'WWT........=========U=...,...;~~~~;...WW',
      'WW.,.....B.========m==.,...Bk;~~~~;...WW',
      'WW.v.......===========.......;~~~~;.B.WW',
      '....,......====XXX====.....&.;rrrr;...WW',
      '<::@:::::::====XqX====:::::::;yppy;:..WW',
      '.....:.....====XXX====.....w.;RRRR;:..WW',
      'WW...:...,.=======a===....,..;~~~~;:..WW',
      'WW...:.....==N=====N==:::::..;~~~~;:..:W',
      'WWT,.:.,...L==b======L...,:..;~~~~;::::>',
      'WW...:...P...:.......:..P.:..;~~~~;:..:W',
      'WW.HH3HH.....l...,...:.,..:.,;~~~~;:x.WW',
      'WW.HHHHH.,...:.......:,..K:..;~~~~;:..WW',
      'WW.HHHHH,..HH5HH.T.HH6HHH.:::;sttt;:..WW',
      'WW,HHHHH.,.HHHHH..,HHHHHH....;~~~~;...WW',
      'WW.....,...HHHHH..,HHHHHH....;~~~~;...WW',
      'WW|||||.||||HHHH...HHHHHH.T..;~~~~;.T.WW',
      'WW|,,,,,,,,|.......HHHHHH.,..;~~~~;...WW',
      'WW|,c,c,,,,|..,,Y,,,,,,,,,,,B;~~~~;..AWW',
      'WW|,,,,,C,,|..,,,,,,,,,,,Y,,.;~~~~;...WW',
      'WW|,,,,,,,,|..,,,,,,,,,,,,,,.;~~~~;...WW',
      'WWWWWWWWWWWWWWWWWWWWWWWWWWWWW;~~~~WWWWWW',
      'WWWWWWWWWWWWWWWWWWWWWWWWWWWWW;~~~~WWWWWW',
    ],
    legend: {
      '@': { entry: true, dir: 'O', ground: ':' },
      '<': { warp: 'eichwald', to: '>', dir: 'O', ground: ':' },
      '>': { warp: 'birkenfeld', to: '<', dir: 'W', ground: ':' },
      1: { ...doorTo('gasthaus', 'x'), dir: 'S' },
      2: { ...doorTo('schmiede', 'x'), dir: 'S' },
      3: { ...doorTo('laden', 'x'), dir: 'N' },
      4: { door: 'rathaus', dir: 'S' },
      5: { door: 'lenes_haus', dir: 'N' },
      6: { door: 'scheune', dir: 'N' },
      q: { prop: 'linde', ground: '.' },
      v: { shrine: true, dir: 'O' },
      x: { prop: 'wegweiser', look: 'wegweiser', block: true, rot: 3 },
      a: { npc: 'anselm', if: '!wendelin_da', ground: '=', dir: 'W' },
      '&': { npc: 'anselm', script: 'bruecke', if: 'wendelin_da', dir: 'O' },
      w: { npc: 'wendelin', script: 'bruecke', if: 'wendelin_da', dir: 'O' },
      l: { npc: 'lene', ground: ':', dir: 'S' },
      k: { npc: 'sepp', dir: 'O' },
      m: { npc: 'liese', ground: '=', wander: 2 },
      b: { npc: 'toni', ground: '=', wander: 3 },
      c: { critter: 'huhn', ground: ',' },
      C: { critter: 'henne', ground: ',' },
      // the old bridge: stumps of the piers in the water, later the new bridge with railings
      y: { alt: { flag: 'bruecke', off: '~', on: '_' } },
      p: { alt: { flag: 'bruecke', off: '~', on: '_' }, prop: 'pfeilerstumpf', if: '!bruecke' },
      r: { prop: 'gelaender', if: 'bruecke', dz: -58, rot: 0, ground: '~' },
      R: { prop: 'gelaender', if: 'bruecke', dz: 58, rot: 0, ground: '~' },
      // the footbridge (steg): where it will be, and the posts once it is built
      s: { alt: { flag: 'steg', off: '~', on: '_' }, look: 'stegplatz', if: '!steg' },
      t: { alt: { flag: 'steg', off: '~', on: '_' }, prop: 'stegpfosten', if: 'steg', dz: -56 },
    },
  },

  gasthaus: {
    name: 'Gasthaus Zur Linde', style: 'innen', music: 'dorf', floor: '_',
    rows: [
      '############',
      '#FF_r_e__kX#',
      '#_XcXX_____#',
      '#__________#',
      '#_hth_____g#',
      '#__________#',
      '#_____hth__#',
      '#__________#',
      '#__________#',
      '######x#####',
    ],
    legend: {
      x: { warp: 'lindenau', to: '1', dir: 'N', ground: '_' },
      r: { npc: 'rosa', dir: 'S' },
      c: { prop: 'tresen', block: true, dx: 64 },
      e: { prop: 'kamin', block: true, rot: 2 },
      k: { prop: 'regal', block: true, rot: 2, dx: 64 },
      t: { prop: 'wirtstisch', block: true },
      h: { prop: 'hocker', block: true, rot: 1 },
      g: { npc: 'alois', dir: 'W' },
    },
  },

  schmiede: {
    name: 'Schmiede', style: 'innen', music: 'dorf', floor: '_',
    rows: [
      '##########',
      '#XeX___kX#',
      '#XXX_o___#',
      '#___m____#',
      '#________#',
      '#K______F#',
      '#________#',
      '#####x####',
    ],
    legend: {
      x: { warp: 'lindenau', to: '2', dir: 'N', ground: '_' },
      e: { prop: 'esse', block: true, rot: 2 },
      o: { npc: 'korbinian', dir: 'S' },
      m: { prop: 'amboss', block: true, rot: 1 },
      k: { prop: 'regal', block: true, rot: 2, dx: 64 },
    },
  },

  laden: {
    name: 'Hannes Kramladen', style: 'innen', music: 'dorf', floor: '_',
    rows: [
      '##########',
      '#kX__h_kX#',
      '#__XcXX__#',
      '#________#',
      '#______n_#',
      '#F______K#',
      '#________#',
      '#####x####',
    ],
    legend: {
      x: { warp: 'lindenau', to: '3', dir: 'N', ground: '_' },
      h: { npc: 'hanne', dir: 'S' },
      c: { prop: 'tresen', block: true, dx: 64 },
      k: { prop: 'regal', block: true, rot: 2, dx: 64 },
      n: { npc: 'minka', script: 'minka_daheim', if: 'minka_daheim', dir: 'W' },
    },
  },

  eichwald: {
    name: 'Eichwald', style: 'wald', music: 'wald', arena: 'wald', floor: '.',
    rows: [
      'WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW',
      'WWWWWWWWWWWWWWWWBTWWWWWWWWWWWWWWWWWWWWWWWWWW',
      'WWWWWWWWWBAWWB.....WWWWWWWWWWWWWWWWWWWWWWWWW',
      'WWWA..B,.....B..4..WTBWWWATAWWWWWWWWWATWWBTW',
      'WWWW.,,,,,,........W........,,,....W.......W',
      'WWWW,,n,,,,,.......W....,HHHHH,,,..WT......W',
      'WWWW.,,,,,,,,..BWWWW.R,,,HHHHH,,,,.T....1..W',
      'WWWAR,,,,,,f...BWWWW.,,,,HH9HH,,,,.BO......W',
      'WWWT..,,,,,,...WWWWW.,,,,,,,,,,,,,.T....j..W',
      'WWWW.B..,......BBTBW.,,,."":"".,,..A....B..W',
      'WWWWWWWWTW:::::::::T.B,,,,,w,,,,,,.WWW:TWWWW',
      'WWWWWWWWWWBBWTTWWW:W.R+.,,,,,,,,...BWB:WWWWW',
      'WWWWWWWWWWWWWWWWWW:T....,,,......BOWWT:TWWWW',
      'WWWWWWWWWWWWWWWWWW:W...............WWW:AWWWW',
      'WWWWWBWTAWAWWTBTWWgWTTWTWTTTWWeTBTWWWW:TWWWW',
      'WWWWA...........WW:AWWWWWWWWWW:AWTTWTW:WWWWW',
      'WWWWT...........WW:WWWWWWWWWWW:...,.,,:R...W',
      'WWWWW...........AB:WWWWWWWWWWW:.,,,,,,,,,..W',
      'WWWWW....T...h..BW:WWWWWWWWWWW:,,,,,e,,,,..W',
      'WWWWW..O.XXX....WW:ATTWWWWWWTA:,,,,,,,,,,,::',
      'WWWWA....XMX....::::::::f::::::::::::::::::>',
      'WWWWA....XXX....WWWW:BWBWAWWWW:,,,,,,,,,,,::',
      'WWWWT......BV...WWWW:WWWWWWWWW:,,,,,,,,,,,.W',
      'WWWWW..BK.......BWWW:TWWWWWWWW:...,,,,,,...W',
      'WWWWA.B....RT...WWWW:BWWWWWWWW:.....,.:R...W',
      'WWWWT......TR...WWWT:WWWWWWWWW:BWWWWTT:WWWWW',
      'WWWWWWAWWWAWTWBWWWWWgWWWTWWWAA:AWAWWWW:AWWWW',
      'WWWBABTABWWWWWWWT...:...,.,,...R....WW:WWWWW',
      'WWB.......TWWWWWA..T:,,,,,,,,,,,....BW:TWWWW',
      'WWW..BR....WWTWWW...:,,ZZZZZ,,,,,,..WW:WWWWW',
      'WWB...i....::::::::::,,ZZzZZ,,,,,i,.TWkWWWWW',
      'WWW.2T.....WWABWW.,,,,XXXXXXX,,,,,,BWW:BWWWW',
      'WWW...B....WWWWWW.,,,,XXXEXXX,,,,,.......BWW',
      'WWW...B....WWWWWT,j,,,XXXXXXX,,,,,........WW',
      'WWW..B.....TWWWWT.,,,,,,,,,,,,,,,,B.T.....WW',
      'WWA..B.....WWWWWT..,,,,,,,,,,,,,,,.....3..WW',
      'WWWAWAWAWWWWWWWWB...,.,,,,,,,,,,,.....B...WW',
      'WWWWWWWWWWWWWWWWT...................WWAWWTWW',
      'WWWWWWWWWWWWWWWWWBWWWWWTAWWWWTWWWWAWWWWWWWWW',
      'WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW',
    ],
    legend: {
      '>': { warp: 'lindenau', to: '<', dir: 'W', ground: ':' },
      9: { door: 'alwines_huette', dir: 'S' },
      '+': { shrine: true, dir: 'S' },
      w: { npc: 'alwine', if: '!alwine_dabei', dir: 'S' },
      h: { npc: 'veit', dir: 'W' },
      M: { prop: 'meiler', ground: '.' },
      V: { prop: 'holzstoss', block: true, rot: 1 },
      n: { npc: 'minka', if: '!minka_gefunden', dir: 'O', ground: ',' },
      E: { prop: 'alteiche', ground: ',' },
      z: { prop: 'borkenfuerst', if: '!eiche_gerettet', block: true, dir: 'N', ground: ',' },
      Z: { step: 'eiche', if: '!eiche_gerettet', ground: ',' },
      1: { chest: 'heiltrank', n: 3 },
      2: { chest: 'taler', n: 60 },
      3: { chest: 'lodenjacke' },
      4: { chest: 'riechsalz', n: 2 },
      e: { foe: 'w1', ground: ',' },
      f: { foe: 'w2', ground: ':' },
      g: { foe: 'w3', ground: ':' },
      i: { foe: 'w4', ground: ',' },
      j: { foe: 'w5', ground: ',' },
      k: { foe: 'w4', ground: ':' },
    },
  },

  birkenfeld: {
    name: 'Birkenfeld', style: 'dorf', music: 'dorf', arena: 'wald', floor: '.',
    rows: [
      'WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW',
      'WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW',
      'WWWWWWWWWWWWWWWWWWWWW.T.HHHHHH........WW',
      'WW...................j..HHHHHH.B...WWWWW',
      'WW.A.........:::::::::::7HHHHH...:::f::>',
      'WW...........:..........HHHHHH...:.WWWWW',
      'WWbbbbbbbbbbb_bbbbbbbbbbbbbbMbbbb_bbbbbb',
      'WWbbbbbbbbbbb_bbbbbbbbbbbbbbbbbbb_bbbbbb',
      'WW...........:................,..:..,.WW',
      'WW.,.....,...:.....,..,..........:.B..WW',
      'WW..HHHHHH...:........P...HHHHH..:....WW',
      'WW..HHHHHHP..:.........,..HHHHH.T:....WW',
      'WW..HHHHHH...:....,...,.K.HHHHH..:....WW',
      'WW..HHHHHH..,:,,,,,,,,,,,.HH2HH..:....WW',
      'WW,.HHH1HH...:,,,,,,,,,,,..,:....:..A,WW',
      'WW.....:::::::,,Y.....Y,,..d:.s..:...,WW',
      'WW,.........:.,,...U....,...:....:....WW',
      'WW.T........:.,,..w....,,...:....:,...WW',
      'WW........v.:.,,......,,,...:.,..:..T,WW',
      '....,.,.,...:.,Y...Y...,,...:....:....WW',
      '<:::::::::::::::::::::::::::::::::....WW',
      '...B........:.,,,,,,,,,,,:.....FF.....WW',
      'WW.........k:...:....,...:.....,......WW',
      'WW....:::::::...:........::::.........WW',
      'WW..HH3HH.....,.:.........HH4HHH.|,||.WW',
      'WW..HHHHH.....HH5HH.......HHHHHH,|,C|.WW',
      'WW.,HHHHH.T...HHHHH.......HHHHHH.|c,|.WW',
      'WW..HHHHH,....HHHHH,..P..,HHHHHH,|,,|.WW',
      'WW.,..........HHHHH.......HHHHHH.||||.WW',
      'WW,,,,,,,T,,Y.......,,,,,,,,,,,,,,,,,AWW',
      'WW,,,,,,,,,,,...,...,m,,,,,,,,,,,,,,,,WW',
      'WW,,,,,,,,,,,...,...,,,,,,,,,,,,,,,,,.WW',
      'WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW',
      'WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW',
    ],
    legend: {
      '<': { warp: 'lindenau', to: '>', dir: 'O', ground: ':' },
      '>': { warp: 'moor', to: '<', dir: 'W', ground: ':' },
      1: { ...doorTo('krug', 'x'), dir: 'S' },
      2: { door: 'dorles_haus', dir: 'S' },
      3: { door: 'wendelins_haus', dir: 'N' },
      4: { door: 'hof', dir: 'N' },
      5: { door: 'haus', dir: 'N' },
      7: { door: 'muehle', dir: 'W' },
      b: { alt: { flag: 'bach', off: ';', on: '~' } },
      M: { alt: { flag: 'bach', off: ';', on: '~' }, prop: 'muehlrad', rot: 1, dz: 20 },
      v: { shrine: true, dir: 'O' },
      w: { npc: 'wendelin', if: '!wendelin_da', dir: 'S' },
      d: { npc: 'dorle', dir: 'S' },
      j: { npc: 'jakob', dir: 'S' },
      m: { npc: 'marthe', dir: 'N', ground: ',' },
      f: { npc: 'fips', if: '!fips_dabei', dir: 'W', ground: ':' },
      s: { npc: 'strolch', script: 'strolch_daheim', if: 'strolch_daheim', dir: 'S' },
      k: { npc: 'hias', dir: 'O' },
      c: { critter: 'huhn', ground: ',' },
      C: { critter: 'henne', ground: ',' },
    },
  },

  krug: {
    name: 'Birkenkrug', style: 'innen', music: 'dorf', floor: '_',
    rows: [
      '############',
      '#eX_____koF#',
      '#______XcXX#',
      '#__________#',
      '#_hth______#',
      '#________b_#',
      '#_hth_____g#',
      '#__________#',
      '######x#####',
    ],
    legend: {
      x: { warp: 'birkenfeld', to: '1', dir: 'N', ground: '_' },
      e: { prop: 'kamin', block: true, rot: 2, dx: 64 },
      k: { prop: 'regal', block: true, rot: 2 },
      o: { npc: 'ottokar', dir: 'S' },
      c: { prop: 'tresen', block: true, dx: 64 },
      t: { prop: 'wirtstisch', block: true },
      h: { prop: 'hocker', block: true, rot: 1 },
      b: { npc: 'vroni', dir: 'W' },
      g: { npc: 'bertl', dir: 'W' },
    },
  },

  moor: {
    name: 'Hochmoor', style: 'moor', music: 'moor', arena: 'moor', floor: '%',
    rows: [
      'WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW',
      'WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW',
      'WW%%S%S%%%%%%%S%O%S%%%%%%%%%S%%%%GG%%%%S%%WW',
      '%%%%%%G%S%%%%%%%4%%%GSS%O%%%%S%%S%%%GG%O~~WW',
      '<:(:::%%%%%%%S%%%%%%%%%%%%%G%S%%%%%%%%%%~~WW',
      '%%%%%:%%%%%S%%O%%%%%%%%%%%%%%%%%%%%%~~~~~~WW',
      'WWS%Sh%%%%%%%S%SS%%%%%%%%%%%%%%%%%%%%XXX%%WW',
      'WWbbb:bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbGXQX%%WW',
      'WW%bb:bbbbbbbbbbbbbbbbbbbbbbbbbbbbbb%XXX%%WW',
      'WW%G%:%%%%e%%%%%%%S%%SG%%%%%%S%%%%%%%%%%%%WW',
      'WW%%%:________:%%%%%%%%%%%%S~~~%%%%%%%Z%%%WW',
      'WW%%%%~~~~~~~__%%%%%O%%G%~~~~~~~%%%G%S%%G%WW',
      'WW%%%~~~~~~~~__~%O%%%%%~~~~~~~~~~~%%:::%%%WW',
      'WW%%%G~~~~~~~__~G%%%%%%~~~~~~~~~~%%%:%%G%%WW',
      'WW%1%%%~~~~~~__%f%%%%S%~~~~~~~~~~~~%i%%%%%WW',
      'WW%%%%%%%~~~%%:S%%%%%O~~~~~~~~~~~~%%:%%%%%WW',
      'WW%%S%G%%SS%%G:%S%%%%%%~~~~~~~~~~%%G:%%%%%WW',
      'WW%%%SW%%G%%S%:%%%%+%%%%~~~~~~~S~h%%:%%%%%WW',
      'WW%%WWWSW%%G%%:::::::::%%Gg%~~_:_::::%%S%%WW',
      'WW%WWWWWW%%%%%:%%%%%%%:%%%S%%%:%G%O%O%%%%%WW',
      'WW%WWWWWW%%%%S:%%%%%%%:%%%SG%%:%%%%%%%S%%%WW',
      'WW%%GGWWWW%%%%:%%S%%%%:%%%%%%%:SG%%%%%%WWWWW',
      'WW%%WWWWW%%%%%:%%%%%%S:::::::::::::%%%SWWWWW',
      'WW%S%%%%%%%%%%:%%~~~GS:%%%S%O%G%G%:%%%WWWWWW',
      'WW%%%%G%G%%O%%_~~~~~~~_%%%%%%%%%S%_f%G%WWWWW',
      'WW%%%%%%%%%%%%e~~~~~~~_~S%%G%%%~~~_~~%%OWWWW',
      'WW%%%%%%%%%%%~_~~~~~~~_~%%%%%%~~~~_~~~~WWSWW',
      'WWS%%G%%~~%%%~_~~~~~~~_~G%%%%S~~~%%%%~~WWWWW',
      'WW%%%%~~~~~%%~_~~~~~~~_~%S%%W~~~~%Gk%~~~W%WW',
      'WW%%~~~G%%~~~__~~~~~~~_~%%%WWW~~~%S%O~~~%%WW',
      'WWG%%~~%%s_____~~~~~~~_%i%WWWW~~~~_~~~~%%SWW',
      'WW%%%~~%%%~~%%%%%%~%%S:S%%OWWWS~~~~~~~%G%%WW',
      'WW%%%~~~~~~~%S%%%%%%%S:%%%%SW%%%%~%~%%%O%SWW',
      'WW%%%%%S~~%%%G%%G%%%%%:SS%%%%S%%%%%%%%%%%%WW',
      'WW%%%%%%%%%%%%%%%WW%G%:::::::g:%S%%%%%%%2SWW',
      'WW%%%%%%G%%%%%%GWWWGWW%%%%%%%%%%%%%%%%%%%%WW',
      'WW%%%%S%%G%S%%WWSWWWWWW%%%3%S%%%%S%%%%G%%%WW',
      'WW%%S%%%%%%%%%%WWWWWWW%G%%%%S%%%%%%%%%%%%%WW',
      'WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW',
      'WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW',
    ],
    legend: {
      '<': { warp: 'birkenfeld', to: '>', dir: 'O', ground: ':' },
      '(': { step: 'moor_ankunft', if: '!moor_gesehen', ground: ':' },
      b: { alt: { flag: 'bach', off: ';', on: '~' } },
      '+': { shrine: true, dir: 'S' },
      Q: { prop: 'damm', if: '!bach', ground: '%' },
      Z: { npc: 'moorwicht', if: 'strolch_gefunden', dir: 'S' },
      s: { npc: 'strolch', script: 'strolch_insel', if: '!strolch_gefunden', dir: 'O' },
      k: { look: 'mondkraut', glint: true, if: '!mondkraut' },
      1: { chest: 'wegerich', n: 3 },
      2: { chest: 'filzmantel' },
      3: { chest: 'taler', n: 150 },
      4: { chest: 'honigtee', n: 2 },
      e: { foe: 'm1' },
      f: { foe: 'm2' },
      g: { foe: 'm3', ground: ':' },
      h: { foe: 'm4' },
      i: { foe: 'm5' },
    },
  },
};

const SCRIPTS = `
// ---------------------------------------------------------------- Lindenau
@intro
  * Lindenau an der Lind, im Herbst.
  * Drei Tage und drei Nächte hat es geregnet. Dann trat die Lind über die Ufer und riss die alte Brücke mit sich fort.
  Greta: So, das ist also Lindenau. Über die Brücke hier wollte ich weiter nach Osten.
  Greta: Na, wo Hochwasser war, gibt es Arbeit für eine Zimmerin. Mal sehen, wer hier das Sagen hat.

@anselm
  if quest steg = 0
    Anselm: Eine Zimmerin auf der Walz! Ich bin Anselm, Bürgermeister von Lindenau. Du kommst wie gerufen.
    Anselm: Das Hochwasser hat uns die Brücke genommen. Seitdem sind wir vom Osten abgeschnitten, auch von Birkenfeld.
    Anselm: Nicht, dass ich die Birkenfelder vermissen würde. Die behaupten, wir hätten die Brücke zu niedrig gebaut!
    Greta: Eine neue Brücke baut man nicht allein. Aber einen Steg über die Lind, den kann ich euch zimmern.
    Anselm: Ein Steg! Dann brauchst du Nägel, die schmiedet Korbinian. Und Eichenbalken aus dem Eichwald, westlich vom Dorf.
    Anselm: Im Wald haust die Kräuterfrau Alwine. Ohne sie fällt dort keiner eine Eiche. Hier, für unterwegs.
    give heiltrank 3
    gold +50
    quest steg 1
    quest balken 1
  elif quest steg = 1 and has naegel and has balken
    Anselm: Nägel und Balken! Dann nichts wie an die Lind.
    fade out
    sound hammer
    wait 24
    sound hammer
    wait 24
    sound hammer
    wait 30
    take naegel
    take balken
    set steg
    quest steg 2
    reload
    fade in
    * Am Abend steht der Steg über die Lind. Schmal, aber fest.
    Anselm: Saubere Arbeit! Jetzt kommst du nach Birkenfeld. Grüß die Sturköpfe nicht von mir.
  elif quest steg = 1 and has naegel
    Anselm: Die Nägel hast du schon. Jetzt fehlen nur noch die Eichenbalken aus dem Eichwald.
  elif quest steg = 1 and has balken
    Anselm: Prächtige Balken! Jetzt fehlen nur noch die Nägel von Korbinian.
  elif quest steg = 1
    Anselm: Nägel von Korbinian und Balken aus dem Eichwald, dann bauen wir den Steg.
  elif quest bach < 5
    Anselm: Na, was treiben die Birkenfelder? Schimpfen sie wieder über uns? Sollen sie nur.
  else
    Anselm: Der Bach war gestaut, sagst du? Dann haben wir Birkenfeld wohl Unrecht getan. Hm.

@bruecke
  if bruecke
    Anselm: Die Brücke hält hundert Jahre. Und wir Sturköpfe hoffentlich auch.
    stop
  Wendelin: Anselm.
  Anselm: Wendelin.
  * Eine Weile schauen beide auf den Fluss.
  Wendelin: Unser Bach war nicht eure Schuld. Das war der Moorwicht, weil wir ihm den Torf aus dem Moor gestochen haben.
  Anselm: Und die Brücke war wohl wirklich zu niedrig. Mein Großvater hat nie auf die Birkenfelder gehört.
  Wendelin: Dann bauen wir die neue zusammen. Hoch genug für jedes Hochwasser.
  Greta: Ich zeichne euch den Plan. Ihr bringt die Leute und das Holz.
  quest bruecke 2
  fade out
  music fest
  * Zwei Wochen lang sägen, hämmern und fluchen Lindenauer und Birkenfelder Seite an Seite.
  sound hammer
  wait 24
  sound hammer
  wait 40
  set bruecke
  reload
  fade in
  * Dann steht sie: die neue Brücke über die Lind.
  Anselm: Auf die Brücke! Und auf Greta, die unsere Dörfer wieder zusammengebracht hat.
  Wendelin: Auf Greta! Und auf die Lindenauer. Ein bisschen.
  if party alwine
    Alwine: Siehst du, Greta? Manches wächst von ganz allein, wenn man es nur lässt.
  if party fips
    Fips: Komm, Strolch, auf der Brücke gibt es Kuchen!
  Greta: Und ich? Ich ziehe weiter. Eine Zimmerin auf der Walz bleibt nicht lang an einem Ort.
  ending

@lene
  if quest brief = 0
    Lene: Du willst nach Osten? Dann könntest du Jakob in Birkenfeld einen Brief bringen. Er ist der Sohn vom Müller.
    Lene: Ich bin Anselms Tochter. Unsere Väter reden kein Wort miteinander, und seit die Brücke fort ist, höre ich nichts mehr von Jakob.
    give brief
    quest brief 1
  elif quest brief = 1
    Lene: Hast du Jakob schon gefunden? Er arbeitet an der Mühle von Birkenfeld.
  elif quest brief = 2
    Lene: Ein Brief von Jakob! Zeig her!
    take antwort
    * Lene liest. Dann wird sie rot bis unter die Zöpfe.
    Lene: Er will im Frühjahr um meine Hand anhalten. Bei beiden Vätern!
    Lene: Hier, das hab ich für dich gepresst. Ein vierblättriger Klee. Er soll dir so viel Glück bringen wie mir.
    give kleeblatt
    quest brief 3
  else
    Lene: Im Frühjahr gibt es eine Hochzeit. Die erste zwischen Lindenau und Birkenfeld seit Menschengedenken.

@sepp
  if !steg
    Sepp: Da, wo die Stümpfe aus dem Wasser schauen, stand sechzig Jahre lang unsere Brücke.
    Sepp: Die Birkenfelder sagten damals schon, sie sei zu niedrig. Aber wer hört schon auf die Birkenfelder.
  elif !bruecke
    Sepp: Der Steg hält. Aber mit dem Ochsenkarren kommt man nicht rüber. Wir brauchen eine richtige Brücke.
  else
    Sepp: Eine Brücke, gebaut von beiden Dörfern. Die steht noch, wenn wir alle längst im Kirchhof liegen.

@liese
  if !steg
    Liese: Ohne Brücke kommt kein Händler ins Dorf. Hanne gehen die Waren aus, und Rosa das Bier.
  else
    Liese: Seit der Steg steht, kommen wieder Leute von drüben. Sogar aus Birkenfeld, stell dir vor!

@toni
  if party fips
    Toni: Fips aus Birkenfeld! Wir haben letzten Sommer Frösche gefangen, bis uns der Müller verjagt hat.
  else
    Toni: Bist du eine echte Zimmerin? Mit Hut und allem? Ich werd auch Zimmermann. Oder Räuber.

@rosa
  Rosa: Willkommen in der Linde! Setz dich, Kind.
  ask Was darf es sein?
  - Zimmer (10$)
    inn 10
  - Neuigkeiten
    if !steg
      Rosa: Der Fuhrmann Alois sitzt seit zwei Wochen hier fest. Der trinkt mir noch die Fässer leer.
    elif quest bach < 5
      Rosa: Drüben in Birkenfeld ist der Bach versiegt, erzählt man. Und natürlich sollen wir schuld sein.
    else
      Rosa: Wenn es wirklich eine neue Brücke gibt, zapfe ich für beide Dörfer ein Fass umsonst.
  - Nichts
    Rosa: Dann ein andermal!

@alois
  if !steg
    Alois: Ich bin Fuhrmann. Seit die Brücke weg ist, sitze ich hier fest. Rosas Bier ist gut, aber nach zwei Wochen ...
    Alois: Im Eichwald gibt es Wildschweine. Die Frischlinge sind harmlos, aber vor den Keilern nimm dich in Acht.
  else
    Alois: Ein Steg! Für mich und mein Pferd reicht das nicht, aber wenigstens kommen wieder Nachrichten.
    Alois: Im Moor leben Kröten mit giftigem Speichel. Nimm Wegerich mit, der zieht das Gift heraus.

@korbinian
  if quest naegel = 0
    Korbinian: Nägel für einen Steg? Gern, ich mach dir zweihundert Stück. Aber meine Esse ist kalt.
    Korbinian: Mir ist die Holzkohle ausgegangen. Veit, der Köhler, hat seinen Meiler im Eichwald. Seit dem Hochwasser war er nicht mehr hier.
    quest naegel 1
  elif quest naegel < 3
    Korbinian: Ohne Holzkohle keine Glut, ohne Glut keine Nägel. Veit wohnt im Westen des Eichwalds.
  elif quest naegel = 3
    Korbinian: Holzkohle! Jetzt wird es warm hier drin.
    take holzkohle
    fade out
    sound hammer
    wait 20
    sound hammer
    wait 20
    sound hammer
    wait 20
    fade in
    give naegel
    quest naegel 4
    Korbinian: Zweihundert Nägel, gut gehärtet. Und wenn du besseres Werkzeug brauchst, du weißt ja, wo ich bin.
  else
    Korbinian: Die Esse glüht wieder. Was darf es sein?
    shop schmiede

@hanne
  if quest minka = 0
    Hanne: Willkommen im Kramladen! Ach, entschuldige. Ich bin nicht recht bei der Sache.
    Hanne: Meine Katze Minka ist beim Hochwasser in den Eichwald gelaufen und nicht mehr gekommen. Wenn du sie siehst, bring sie mir.
    quest minka 1
  elif quest minka = 2
    Hanne: Minka! Du hast sie gefunden!
    * Minka springt dir vom Arm und streicht Hanne um die Beine.
    set minka_daheim
    quest minka 3
    Hanne: Hier, nimm ihr Glöckchen. Sie braucht es nicht mehr, so dick, wie sie jetzt wieder wird. Es macht flink.
    give gloeckchen
    stop
  ask Was brauchst du?
  - Kaufen
    shop laden
  - Nichts
    Hanne: Komm bald wieder!

@minka_daheim
  * Minka schnurrt und blinzelt dich an.

@rathaus
  * Das Rathaus ist abgeschlossen. Anselm steht draußen auf dem Platz.

@lenes_haus
  * Drinnen klappert Geschirr. Du klopfst lieber nicht.

@scheune
  * Die Scheune. Es riecht nach Heu, und eine Kuh muht dich an.

@stegplatz
  if quest steg = 0
    * Hier ist die Lind schmal und ruhig. Ein guter Platz für einen Steg.
  else
    Greta: Hier soll der Steg hin. Dafür brauche ich Nägel und Eichenbalken.

@wegweiser
  * Auf dem Wegweiser steht: Birkenfeld.

@bildstock
  * Ein Bildstock am Wegesrand. Jemand hat frische Blumen davor gelegt.
  heal
  sound heilung
  * Die Gruppe schöpft neue Kraft.
  ask Spielstand speichern?
  - Ja
    save
  - Nein
    stop

// ---------------------------------------------------------------- Eichwald
@veit
  if quest naegel = 0
    Veit: Eine Fremde im Eichwald? Pass auf die Wildschweine auf. Seit dem Hochwasser sind sie ganz närrisch.
  elif quest naegel = 1
    Veit: Holzkohle für Korbinian? Schau dir meinen Meiler an! Die Wildschweine wühlen ihn jede Nacht auf.
    Greta: Dann jagen wir sie fort.
    Veit: Da! Da kommen sie schon wieder!
    quest naegel 2
    fight veit
    call veit_dank
  elif quest naegel = 2
    Veit: Sie sind wieder da! Hilf mir!
    fight veit
    call veit_dank
  elif quest naegel = 3
    Veit: Bring Korbinian die Kohle, bevor sie feucht wird.
  else
    Veit: Der Meiler raucht wieder. Danke dir!

@veit_dank
  Veit: Na also! Die kommen so schnell nicht wieder. Hier, ein Sack Holzkohle für Korbinian.
  give holzkohle
  quest naegel 3

@alwine
  Alwine: Eine Zimmerin im Eichwald. Du suchst sicher Holz. Aber hier wird nicht einfach gefällt.
  Greta: Nur ein paar Balken für einen Steg über die Lind. Welche Eiche darf ich nehmen?
  Alwine: Keine, die lebt. Aber die Alte Eiche im Süden stirbt. Borkenkäfer fressen sie, und ein riesiger führt sie an.
  Alwine: Hilf mir, die Käfer zu vertreiben. Dann schenkt dir die Eiche ihre toten Äste. Ich komme mit.
  join alwine
  set alwine_dabei
  quest balken 2

@alwines_huette
  if alwine_dabei
    Alwine: Komm rein, ruh dich aus. Ich koche uns einen Tee.
    fade out
    rest
    wait 30
    fade in
    ask Spielstand speichern?
    - Ja
      save
    - Nein
      stop
  else
    * Eine kleine Hütte zwischen Kräuterbeeten. Niemand öffnet.

@eiche
  if party alwine
    Alwine: Da ist er. Der Borkenfürst. Hör nur, wie die Alte Eiche ächzt.
    fight boss1
    set eiche_gerettet
    * Die Käfer sind fort. Die Alte Eiche atmet auf.
    Alwine: Sie wird noch hundert Jahre stehen. Nimm die toten Äste dort, sie sind hart wie Eisen.
    give balken
    quest balken 3
  else
    * Die Rinde der Alten Eiche knackt und knistert. Etwas frisst sich durch den Stamm.
    Greta: Ohne Hilfe komme ich gegen das nicht an. Die Kräuterfrau weiß bestimmt, was hier los ist.

@minka
  if quest minka >= 1
    * Die graue Katze maunzt und springt dir in die Arme. Das muss Minka sein.
    set minka_gefunden
    quest minka 2
  else
    * Eine graue Katze sitzt im Gras. Sie faucht, als du näher kommst.

// ---------------------------------------------------------------- Birkenfeld
@wendelin
  if quest bach = 0
    Wendelin: Du kommst über den neuen Steg, was? Dann sag deinem Anselm einen schönen Gruß von mir.
    Wendelin: Erst baut ihr eine Brücke, die beim ersten Hochwasser umfällt, und jetzt grabt ihr uns den Bach ab!
    Greta: Ich bin nicht aus Lindenau, ich bin auf der Walz. Was ist mit dem Bach?
    Wendelin: Versiegt! Seit dem Hochwasser kommt kein Tropfen mehr. Meine Mühle steht still. Wer soll das sonst gewesen sein?
    quest bach 1
  elif quest bach < 5
    Wendelin: Solange der Bach trocken ist, mahlt hier keiner sein Korn. Die Lindenauer lachen sich ins Fäustchen.
  elif quest bach = 5
    Greta: Der Bach war im Moor gestaut. Vom Moorwicht, weil ihr Torf in seinem Moor gestochen habt.
    Wendelin: Der Moorwicht? Das ist ein Ammenmärchen für kleine Kinder!
    Fips: Ist es nicht! Ich hab ihn gesehen! Und Strolch hat ihn gebissen!
    * In der Ferne knarrt etwas. Dann dreht sich langsam das Mühlrad.
    Wendelin: Dann war es nicht Lindenau. Dann hab ich Anselm Unrecht getan. Und nicht nur einmal.
    Wendelin: Gut. Kein Torf mehr aus dem Moor, mein Wort darauf. Und jetzt gehe ich nach Lindenau und rede mit Anselm. Über eine richtige Brücke.
    quest bach 6
    quest bruecke 1
    set wendelin_da
    set strolch_daheim

@jakob
  if quest brief = 1
    Jakob: Ein Brief? Von Lene!
    * Jakob liest. Dann liest er noch einmal. Dann grinst er über das ganze Gesicht.
    Jakob: Warte hier, ich schreibe gleich zurück!
    take brief
    give antwort
    quest brief 2
  elif quest brief = 2
    Jakob: Bring Lene meinen Brief, ja? Und sag ihr, ich komme, sobald es eine Brücke gibt.
  elif !bach
    Jakob: Die Mühle steht still, seit der Bach versiegt ist. Vater sagt, die Lindenauer sind schuld. Ich glaub das nicht.
  else
    Jakob: Hörst du das Rad? Endlich wieder Arbeit!

@dorle
  if quest bach = 0
    Dorle: Grüß dich! Hast du einen Jungen gesehen, so groß, mit Mütze und Schleuder? Mein Fips ist schon wieder unterwegs.
  elif quest bach = 1
    Dorle: Du suchst die Ursache für den trockenen Bach? Dann frag meinen Fips. Der treibt sich immer am Bach herum.
    Dorle: Sein Hund Strolch ist gestern ins Moor gelaufen, und Fips wollte hinterher. Bitte, schau nach ihm! Das Moor ist gefährlich.
    quest bach 2
  elif quest bach = 2
    Dorle: Fips ist bestimmt am Weg ins Moor, ganz im Nordosten. Bitte beeil dich!
  elif quest bach < 6
    Dorle: Pass mir gut auf meinen Fips auf, ja? Und sorg dafür, dass er sich hinter den Ohren wäscht.
  else
    Dorle: Strolch ist wieder daheim und Fips hat einen Freund gefunden. Danke dir, Greta.

@fips
  if quest bach < 2
    Fips: Strolch ist ins Moor gelaufen, mein Hund! Aber ich trau mich nicht allein da rein. Da gibt es Irrlichter und Schlammdinger.
  else
    Fips: Du bist die Zimmerin? Mama schickt dich? Strolch ist da reingelaufen, und ich trau mich nicht allein.
  Greta: Dann gehen wir zusammen.
  Fips: Echt? Ich bin ein guter Schütze. Mit der Schleuder treff ich jede Krähe!
  join fips
  set fips_dabei
  quest bach 3

@strolch_daheim
  Strolch: Wuff!
  * Strolch wedelt mit dem Schwanz.

@marthe
  if !bach
    Marthe: Torf stechen ist harte Arbeit, aber im Winter heizen wir damit. Das Moor gehört ja keinem.
  else
    Marthe: Kein Torf mehr aus dem Moor? Dann heizen wir eben mit Holz. Veit aus dem Eichwald wird sich freuen.

@hias
  if !bach
    Hias: Der Müller ist ein Sturkopf. Aber ein gerechter. Wenn du ihm beweist, dass Lindenau unschuldig ist, gibt er nach.
  else
    Hias: Der Bach fließt wieder! Ich hab zum ersten Mal gesehen, wie der Müller sich entschuldigt.

@ottokar
  Ottokar: Grüß Gott im Birkenkrug! Was darf es sein?
  ask Was darf es sein?
  - Zimmer (12$)
    inn 12
  - Vorräte
    shop krug
  - Ottokars Truhe
    Ottokar: Sachen von Fuhrleuten, die nicht zahlen konnten. Alles gute Ware!
    shop krug2
  - Nichts
    Ottokar: Dann komm gut heim.

@vroni
  if !bach
    Vroni: Die Lindenauer sind auch nur Leute. Mein Großvater war von drüben. Aber sag es keinem.
  else
    Vroni: Eine Brücke zwischen den Dörfern! Dann kann ich meine Base in Lindenau wieder besuchen.

@bertl
  Bertl: Oma sagt, die Irrwische im Moor lachen über Feuer. Aber Käfer fürchten sich davor. Oder umgekehrt? Ich weiß es nicht mehr.

@dorles_haus
  * Dorles Haus. Auf der Schwelle liegt eine Schüssel für Strolch.

@wendelins_haus
  * Das Haus des Müllers. Drinnen ist niemand, die Tür ist zu.

@hof
  * Ein Bauernhof. Die Hühner gackern im Stall.

@haus
  * Die Tür ist verschlossen.

@muehle
  if bach
    * In der Mühle rumpeln die Mahlsteine. Überall liegt Mehlstaub.
  else
    * Die Mühle. Drinnen ist es still, die Mahlsteine stehen.

// ---------------------------------------------------------------- Moor
@moor_ankunft
  set moor_gesehen
  Fips: Hier riecht es nach faulen Eiern. Strolch! STROLCH!
  if party alwine
    Alwine: Das Moor ist krank, es ist viel zu nass. Aber irgendwo hier wächst Mondkraut, auf einer stillen Insel im Südosten.
    quest mondkraut 1

@strolch_insel
  Fips: Strolch! Da bist du ja!
  * Strolch bellt. Aus dem Schlamm um die Insel erheben sich glucksende Gestalten.
  fight strolch
  sound bellen
  Fips: Braver Hund! Du hast was gewittert, oder?
  * Strolch schnüffelt, bellt und läuft nach Nordosten, immer am Bach entlang.
  set strolch_gefunden
  quest bach 4

@mondkraut
  if party alwine
    Alwine: Mondkraut! Es blüht nur, wo das Moor ganz still ist. Daraus mache ich Mondtau.
    set mondkraut
    quest mondkraut 2
    sound stufe
    * Alwine kann jetzt MONDTAU bereiten: Er heilt die ganze Gruppe und vertreibt Gift.
  else
    * Eine silbrige Pflanze. Du lässt sie lieber stehen.

@moorwicht
  if moorwicht_besiegt
    Moorwicht: Kein Spaten mehr in meinem Moor, so war es abgemacht. Dann darf euer Bach auch fließen.
    Moorwicht: Und jetzt lasst mich schlafen. Bis zum nächsten Hochwasser.
    stop
  Moorwicht: Wer trampelt da durch mein Moor? Noch mehr Torfstecher aus Birkenfeld?
  Greta: Wir suchen das Wasser vom Birkenbach. Du hast es aufgestaut!
  Moorwicht: Gerettet habe ich es! Sie stechen und stechen, bis das Moor trocken fällt. Und ohne Moor kein Moorwicht.
  Moorwicht: Also behalte ich das Wasser. Und euch gleich dazu!
  fight boss2
  Moorwicht: Genug, genug. Ihr seid stark. Aber mein Moor bleibt trotzdem durstig.
  ask Was sagst du?
  - Ein Handel
    Greta: Was, wenn die Birkenfelder keinen Torf mehr stechen? Dann hast du dein Wasser, und sie haben ihres.
  - Gib das Wasser!
    Greta: Lass den Bach frei, oder wir kommen wieder!
    Moorwicht: Drohen kann jeder. Was bietest du mir?
    Greta: Keinen Torf mehr aus deinem Moor. Dafür fließt der Bach.
  Moorwicht: Kein Spaten mehr in meinem Moor? Nun gut. Aber wehe, ich sehe noch einen.
  fade out
  sound platsch
  set bach
  set moorwicht_besiegt
  quest bach 5
  reload
  fade in
  * Mit einem Gurgeln bricht der Damm. Das Wasser sucht sich seinen alten Weg nach Birkenfeld.
  if party fips
    Fips: Der Bach ist wieder da! Komm, Strolch, wir sagen es dem Müller!
`;

// ============================================================================================
// the compiler: checks everything and writes src/world.h
// ============================================================================================

const FONT = require('./quest-font');

const errors = [];
const err = (where, msg) => errors.push(`${where}: ${msg}`);
const cstr = (s) => '"' + s.replace(/\\/g, '\\\\').replace(/"/g, '\\"').replace(/\n/g, '\\n') + '"';
const ident = (s) => s.toUpperCase().replace(/[^A-Z0-9]/g, '_');

// ---- texts -----------------------------------------------------------------------------------

const texts = [];
const textIndex = new Map();
function text(s, where) {
  let e;
  try { e = FONT.encode(s); } catch (x) { err(where, x.message); e = '?'; }
  if (!textIndex.has(e)) { textIndex.set(e, texts.length); texts.push(e); }
  return textIndex.get(e);
}
/** wraps a text into lines of at most `width` pixels (in the game font) */
function wrap(s, width, where) {
  const words = s.split(/\s+/).filter(Boolean);
  const lines = [];
  let cur = '';
  for (const w of words) {
    const t = cur ? cur + ' ' + w : w;
    if (FONT.textWidth(FONT.encode(t)) <= width) cur = t;
    else {
      if (cur) lines.push(cur);
      cur = w;
      if (FONT.textWidth(FONT.encode(w)) > width) err(where, `Wort zu lang für die Zeile: ${w}`);
    }
  }
  if (cur) lines.push(cur);
  return lines;
}

// ---- tables ----------------------------------------------------------------------------------

const heroKeys = Object.keys(HEROES);
const speakerKeys = Object.keys(SPEAKERS);
const speakerByName = new Map(speakerKeys.map((k) => [SPEAKERS[k].name, k]));
const itemKeys = Object.keys(ITEMS);
const questKeys = Object.keys(QUESTS);
const foeKeys = Object.keys(FORMATIONS);
const shopKeys = Object.keys(SHOPS);
const mapKeys = Object.keys(MAPS);
const npcKeys = Object.keys(NPCS);

const flagList = [];
const flagSet = new Set();       // flags that are set somewhere
const flagUsed = new Map();      // flag -> where it is tested
function flag(name, where, setting) {
  if (!/^[a-z][a-z0-9_]*$/.test(name)) err(where, `Ungültiger Merker „${name}“`);
  if (!flagList.includes(name)) flagList.push(name);
  if (setting) flagSet.add(name);
  else if (!flagUsed.has(name)) flagUsed.set(name, where);
  return flagList.indexOf(name);
}
const need = (list, key, what, where) => {
  const i = list.indexOf(key);
  if (i < 0) err(where, `Unbekannt: ${what} „${key}“`);
  return Math.max(0, i);
};

// ---- the script language ---------------------------------------------------------------------

const OP = { END: 0, SAY: 1, ASK: 2, JMP: 3, JF: 4, SET: 5, CLR: 6, QUEST: 7, GIVE: 8, TAKE: 9, GOLD: 10, JOIN: 11, FIGHT: 12,
  SHOP: 13, REST: 14, SAVE: 15, HEAL: 16, WARP: 17, SOUND: 18, WAIT: 19, FADE: 20, RELOAD: 21, MUSIC: 22, ENDING: 23, INN: 24, TURN: 25, CALL: 26 };
const C = { FLAG: 0, QUEST: 1, ITEM: 2, GOLD: 3, PARTY: 4 };
const CMP = { '=': 0, '!=': 1, '<': 2, '<=': 3, '>': 4, '>=': 5 };

const code = [];           // u_short
const scriptStart = {};    // name -> offset

function parseCond(src, where) {
  const out = [];
  for (let part of src.split(/\s+and\s+/)) {
    part = part.trim();
    let neg = false;
    if (part.startsWith('!')) { neg = true; part = part.slice(1).trim(); }
    let m;
    if ((m = /^quest\s+(\w+)\s*(=|!=|<=|>=|<|>)\s*(\d+)$/.exec(part))) {
      if (neg) err(where, 'quest-Bedingung ohne ! schreiben (Vergleich umdrehen)');
      const q = need(questKeys, m[1], 'Auftrag', where);
      const v = +m[3];
      if (v > QUESTS[m[1]]?.steps.length) err(where, `Auftrag ${m[1]} hat nur ${QUESTS[m[1]].steps.length} Schritte`);
      out.push([(C.QUEST << 12) | (CMP[m[2]] << 9) | q, v]);
    } else if ((m = /^has\s+(\w+)(?:\s+(\d+))?$/.exec(part))) {
      const it = need(itemKeys, m[1], 'Gegenstand', where);
      out.push([(C.ITEM << 12) | ((neg ? CMP['<'] : CMP['>=']) << 9) | it, m[2] ? +m[2] : 1]);
    } else if ((m = /^gold\s*(=|!=|<=|>=|<|>)\s*(\d+)$/.exec(part))) {
      if (neg) err(where, 'gold-Bedingung ohne ! schreiben');
      out.push([(C.GOLD << 12) | (CMP[m[1]] << 9), +m[2]]);
    } else if ((m = /^party\s+(\w+)$/.exec(part))) {
      out.push([(C.PARTY << 12) | need(heroKeys, m[1], 'Held', where), neg ? 0 : 1]);
    } else if (/^[a-z][a-z0-9_]*$/.test(part)) {
      out.push([(C.FLAG << 12) | flag(part, where, false), neg ? 0 : 1]);
    } else err(where, `Bedingung nicht verstanden: ${part}`);
  }
  return out;
}

function emitCond(conds, where) {
  // JF n [w0 w1]*n target   (target patched later)
  code.push(OP.JF, conds.length);
  for (const [a, b] of conds) code.push(a, b);
  code.push(0);
  return code.length - 1;
}

const W_SAY = 236;     // text width next to a portrait
const W_NARR = 284;    // text width without portrait
const W_ASK = 236;
const W_OPT = 112;
const LINES = 3;

function say(speaker, s, where) {
  const sp = speaker === null ? 0 : speakerKeys.indexOf(speaker) + 1;
  const portrait = speaker !== null && SPEAKERS[speaker].portrait >= 0;
  const lines = wrap(s, portrait ? W_SAY : W_NARR, where);
  for (let i = 0; i < lines.length; i += LINES) code.push(OP.SAY, sp, text(lines.slice(i, i + LINES).join('\n'), where));
}

/** compiles the block of lines [i, end) at indentation ind */
function block(lines, i, end, ind, name) {
  while (i < end) {
    const { ind: li, s, n } = lines[i];
    const where = `Skript @${name}, Zeile ${n}`;
    if (li !== ind) { err(where, `Einrückung ${li} statt ${ind}`); i++; continue; }
    const bodyEnd = (from, lvl) => { let j = from; while (j < end && lines[j].ind > lvl) j++; return j; };
    let m;
    if ((m = /^if\s+(.+)$/.exec(s))) {
      const exits = [];
      let cond = parseCond(m[1], where);
      let j = i + 1;
      for (;;) {
        const patch = emitCond(cond, where);
        const e = bodyEnd(j, ind);
        block(lines, j, e, ind + 2, name);
        j = e;
        const next = j < end && lines[j].ind === ind ? lines[j].s : '';
        const el = /^elif\s+(.+)$/.exec(next);
        if (el || next === 'else') { code.push(OP.JMP, 0); exits.push(code.length - 1); }
        code[patch] = code.length;
        if (el) { cond = parseCond(el[1], `Skript @${name}, Zeile ${lines[j].n}`); j++; continue; }
        if (next === 'else') {
          const e2 = bodyEnd(j + 1, ind);
          block(lines, j + 1, e2, ind + 2, name);
          j = e2;
        }
        break;
      }
      for (const x of exits) code[x] = code.length;
      i = j;
      continue;
    }
    if ((m = /^ask\s+(.+)$/.exec(s))) {
      const q = wrap(m[1], W_ASK, where);
      if (q.length > 2) err(where, 'Frage zu lang (höchstens zwei Zeilen)');
      const opts = [];
      let j = i + 1;
      while (j < end && lines[j].ind === ind && lines[j].s.startsWith('- ')) {
        const e = bodyEnd(j + 1, ind);
        opts.push({ label: lines[j].s.slice(2).trim(), from: j + 1, to: e, n: lines[j].n });
        j = e;
      }
      if (opts.length < 2 || opts.length > 4) err(where, 'ask braucht 2 bis 4 Antworten (- ...)');
      code.push(OP.ASK, text(q.join('\n'), where), opts.length);
      const targets = [];
      for (const o of opts) {
        if (FONT.textWidth(FONT.encode(o.label)) > W_OPT) err(`Skript @${name}, Zeile ${o.n}`, `Antwort zu lang: ${o.label}`);
        code.push(text(o.label, where), 0);
        targets.push(code.length - 1);
      }
      const exits = [];
      opts.forEach((o, k) => {
        code[targets[k]] = code.length;
        block(lines, o.from, o.to, ind + 2, name);
        code.push(OP.JMP, 0);
        exits.push(code.length - 1);
      });
      for (const x of exits) code[x] = code.length;
      i = j;
      continue;
    }
    if (/^(elif|else)\b/.test(s) || s.startsWith('- ')) { err(where, `${s.split(' ')[0]} ohne passendes if/ask`); i++; continue; }
    if ((m = /^\*\s+(.+)$/.exec(s))) { say(null, m[1], where); i++; continue; }
    if ((m = /^([A-ZÄÖÜ][\wäöüß]*):\s+(.+)$/.exec(s))) {
      const sp = speakerByName.get(m[1]);
      if (!sp) err(where, `Unbekannter Sprecher „${m[1]}“`);
      else say(sp, m[2], where);
      i++;
      continue;
    }
    const w = s.split(/\s+/);
    const arg = (k) => w[k];
    const num = (k, def) => (w[k] === undefined ? def : (/^[+-]?\d+$/.test(w[k]) ? +w[k] : (err(where, `Zahl erwartet: ${w[k]}`), 0)));
    switch (w[0]) {
      case 'set': code.push(OP.SET, flag(arg(1), where, true)); break;
      case 'clear': code.push(OP.CLR, flag(arg(1), where, true)); break;
      case 'quest': {
        const q = need(questKeys, arg(1), 'Auftrag', where);
        const v = num(2, 1);
        if (QUESTS[arg(1)] && (v < 1 || v > QUESTS[arg(1)].steps.length)) err(where, `Auftrag ${arg(1)}: Schritt ${v} gibt es nicht`);
        code.push(OP.QUEST, q, v);
        break;
      }
      case 'give': code.push(OP.GIVE, need(itemKeys, arg(1), 'Gegenstand', where), num(2, 1)); break;
      case 'take': code.push(OP.TAKE, need(itemKeys, arg(1), 'Gegenstand', where), num(2, 1)); break;
      case 'gold': code.push(OP.GOLD, num(1, 0) & 0xffff); break;
      case 'join': code.push(OP.JOIN, need(heroKeys, arg(1), 'Held', where)); break;
      case 'fight': code.push(OP.FIGHT, need(foeKeys, arg(1), 'Gegnergruppe', where)); break;
      case 'shop': code.push(OP.SHOP, need(shopKeys, arg(1), 'Laden', where)); break;
      case 'inn': code.push(OP.INN, num(1, 10)); break;
      case 'rest': code.push(OP.REST); break;
      case 'save': code.push(OP.SAVE); break;
      case 'heal': code.push(OP.HEAL); break;
      case 'warp': {
        const mi = need(mapKeys, arg(1), 'Karte', where);
        code.push(OP.WARP, mi, 0);
        warpPatches.push({ at: code.length - 1, map: arg(1), marker: arg(2), where });
        break;
      }
      case 'sound': code.push(OP.SOUND, need(SCRIPT_SOUNDS, arg(1), 'Klang', where)); break;
      case 'music': code.push(OP.MUSIC, arg(1) === 'karte' ? 255 : need(MUSIC, arg(1), 'Musik', where)); break;
      case 'wait': code.push(OP.WAIT, num(1, 30)); break;
      case 'fade': code.push(OP.FADE, arg(1) === 'in' ? 1 : 0); break;
      case 'reload': code.push(OP.RELOAD); break;
      case 'turn': code.push(OP.TURN, need(npcKeys, arg(1), 'Figur', where), 'NOSW'.indexOf(arg(2) || 'S')); break;
      case 'stop': code.push(OP.END); break;
      case 'call': code.push(OP.CALL, 0); callPatches.push({ at: code.length - 1, name: arg(1), where }); break;
      case 'ending': code.push(OP.ENDING); break;
      default: err(where, `Befehl nicht verstanden: ${s}`);
    }
    i++;
  }
}

const warpPatches = [];
const callPatches = [];

function compileScripts(src) {
  const all = src.split(/\r?\n/).map((raw, k) => ({ raw, n: k + 1 }));
  let cur = null;
  const bodies = {};
  for (const { raw, n } of all) {
    if (!raw.trim() || raw.trim().startsWith('//')) continue;
    const m = /^@([a-z0-9_]+)\s*$/.exec(raw);
    if (m) {
      cur = m[1];
      if (bodies[cur]) err(`Skript @${cur}`, 'gibt es zweimal');
      bodies[cur] = [];
      continue;
    }
    if (!cur) { err(`Skripte, Zeile ${n}`, 'Zeile vor dem ersten @name'); continue; }
    const ind = raw.length - raw.trimStart().length;
    if (raw.includes('\t')) err(`Skript @${cur}, Zeile ${n}`, 'Tabulator statt Leerzeichen');
    bodies[cur].push({ ind, s: raw.trim(), n });
  }
  return bodies;
}

// ---- maps ------------------------------------------------------------------------------------

const GROUND = '.,:=_~%;';
const BLOCKS = '#WHD|"X';
const PROP_CHARS = Object.keys(PROPS);
const OB = { PROP: 0, NPC: 1, CHEST: 2, FOE: 3, WARP: 4, DOOR: 5, STEP: 6, LOOK: 7, CRITTER: 8, ALT: 9, SHRINE: 10 };
const DIRS = 'NOSW';

function condOf(c, where) {
  if (!c) return 0;
  const neg = c.startsWith('!');
  const f = flag(neg ? c.slice(1) : c, where, false);
  return neg ? -(f + 1) : f + 1;
}

function hashi(x, y, s) {
  let h = (x * 374761393 + y * 668265263 + s * 2147483647) | 0;
  h = Math.imul(h ^ (h >>> 13), 1274126177);
  return ((h ^ (h >>> 16)) >>> 0);
}

const mapOut = {};
function buildMap(key) {
  const M = MAPS[key];
  const where = `Karte ${key}`;
  const h = M.rows.length;
  const w = M.rows[0].length;
  M.rows.forEach((r, y) => { if (r.length !== w) err(where, `Zeile ${y} hat ${r.length} statt ${w} Zeichen`); });
  if (w > 48 || h > 40) err(where, `zu groß (${w}x${h}, höchstens 48x40)`);
  const floor = M.floor || '.';
  const tiles = M.rows.map((r) => [...r]);
  const objs = [];
  const markers = {};   // char -> [{x, y}]
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
    const c = tiles[y][x];
    if (GROUND.includes(c) || BLOCKS.includes(c)) continue;
    if (PROPS[c]) {
      const p = PROPS[c];
      const k = hashi(x, y, 7);
      const j = p.jitter ? p.jitter : 0;
      objs.push({ kind: OB.PROP, x, y, dir: k & 3, cond: 0, a: `M_${ident(p.model)}`, b: j ? ((k >> 4) % (2 * j + 1)) - j : 0, c: j ? ((k >> 12) % (2 * j + 1)) - j : 0 });
      continue;
    }
    const L = M.legend[c];
    if (!L) { err(where, `Zeichen „${c}“ bei ${x},${y} steht nicht in der Legende`); tiles[y][x] = floor; continue; }
    (markers[c] = markers[c] || []).push({ x, y });
    tiles[y][x] = L.ground || (L.door ? 'D' : L.block ? 'X' : floor);
    const lw = `${where}, „${c}“`;
    const cond = condOf(L.if, lw);
    const dir = L.dir ? DIRS.indexOf(L.dir) : 2;
    if (L.prop) objs.push({ kind: OB.PROP, x, y, dir: L.rot !== undefined ? L.rot : dir, cond, a: `M_${ident(L.prop)}`, b: L.dx || 0, c: L.dz || 0 });
    if (L.npc) {
      need(npcKeys, L.npc, 'Figur', lw);
      objs.push({ kind: OB.NPC, x, y, dir, cond, a: npcKeys.indexOf(L.npc), b: L.script ? -2 : -1, c: L.wander || 0, script: L.script });
    }
    if (L.critter) objs.push({ kind: OB.CRITTER, x, y, dir, cond, a: `M_${ident(L.critter)}`, b: L.wander || 2, c: 0 });
    if (L.chest) {
      const f = flag(`truhe_${key}_${x}_${y}`, lw, true);
      const gold = L.chest === 'taler';
      objs.push({ kind: OB.CHEST, x, y, dir, cond: 0, a: gold ? -1 : need(itemKeys, L.chest, 'Gegenstand', lw), b: L.n || 1, c: f });
      tiles[y][x] = 'X';
    }
    if (L.foe) objs.push({ kind: OB.FOE, x, y, dir, cond, a: need(foeKeys, L.foe, 'Gegnergruppe', lw), b: L.wander || 2, c: 0 });
    if (L.warp || L.door) {
      const target = L.warp || L.door;
      objs.push({ kind: L.door ? OB.DOOR : OB.WARP, x, y, dir, cond, a: 0, b: 0, c: 0, target, to: L.to, where: lw });
    }
    if (L.step) objs.push({ kind: OB.STEP, x, y, dir, cond, a: 0, b: 0, c: 0, script: L.step });
    if (L.look) objs.push({ kind: OB.LOOK, x, y, dir, cond, a: 0, b: 0, c: L.glint ? 1 : 0, script: L.look });
    if (L.alt) {
      const f = flag(L.alt.flag, lw, false);
      objs.push({ kind: OB.ALT, x, y, dir: 0, cond: f + 1, a: L.alt.off.charCodeAt(0), b: L.alt.on.charCodeAt(0), c: 0 });
      tiles[y][x] = L.alt.off;
    }
    if (L.shrine) { objs.push({ kind: OB.SHRINE, x, y, dir, cond, a: 'M_BILDSTOCK', b: 0, c: 0, script: L.shrine === true ? 'bildstock' : L.shrine }); tiles[y][x] = 'X'; }
    if (L.door && !L.ground) tiles[y][x] = 'D';
  }
  mapOut[key] = { w, h, tiles, objs, markers, floor };
}

// ---- output ----------------------------------------------------------------------------------

function compile(outFile) {
  // scripts first (they define the flags), then the maps
  const bodies = compileScripts(SCRIPTS);
  for (const [name, lines] of Object.entries(bodies)) {
    scriptStart[name] = code.length;
    block(lines, 0, lines.length, lines.length ? lines[0].ind : 0, name);
    code.push(OP.END);
  }
  for (const key of mapKeys) buildMap(key);
  const scriptNames = Object.keys(scriptStart);
  const scriptId = (name, where) => {
    if (!(name in scriptStart)) { err(where, `Skript @${name} fehlt`); return 0; }
    return scriptNames.indexOf(name);
  };
  // NPC default scripts
  for (const k of npcKeys) if (!NPCS[k].script && !(k in scriptStart)) err(`Figur ${k}`, `kein Skript @${k}`);
  // resolve warps (entry markers) and scripts of objects
  const entry = (mapKey, marker, where) => {
    const mo = mapOut[mapKey];
    if (!mo) { err(where, `Karte ${mapKey} fehlt`); return { x: 0, y: 0, dir: 2 }; }
    const L = MAPS[mapKey].legend[marker];
    const at = mo.markers[marker];
    if (!L || !at || at.length !== 1) { err(where, `Ziel „${marker}“ auf Karte ${mapKey} fehlt (oder gibt es mehrmals)`); return { x: 0, y: 0, dir: 2 }; }
    if (!L.entry && !L.warp && !L.door) err(where, `Ziel „${marker}“ auf Karte ${mapKey} ist kein Ankunftsort`);
    let { x, y } = at[0];
    const dir = DIRS.indexOf(L.dir || 'S');
    if (L.warp || L.door) { x += [0, 1, 0, -1][dir]; y += [-1, 0, 1, 0][dir]; }  // arrive in front of the door / beside the exit
    return { x, y, dir };
  };
  for (const key of mapKeys) {
    for (const o of mapOut[key].objs) {
      if (o.kind === OB.WARP || o.kind === OB.DOOR) {
        if (o.target === true) { o.a = -1; continue; }                 // locked door
        if (o.target in scriptStart && !(o.target in MAPS)) { o.a = -2; o.b = scriptId(o.target, o.where); continue; }   // door with a script
        const e = entry(o.target, o.to, o.where);
        o.a = mapKeys.indexOf(o.target);
        o.b = e.x | (e.y << 8);
        o.c = e.dir;
      }
      if (o.script !== undefined && o.kind !== OB.WARP && o.kind !== OB.DOOR) o.b = scriptId(o.script, `Karte ${key}`);
      if (o.kind === OB.NPC && o.b === -1) o.b = scriptId(NPCS[npcKeys[o.a]].script || npcKeys[o.a], `Figur ${npcKeys[o.a]}`);
      if (o.kind === OB.STEP || o.kind === OB.LOOK) o.a = o.b;
    }
  }
  for (const p of callPatches) code[p.at] = scriptId(p.name, p.where);
  for (const p of warpPatches) {
    const e = entry(p.map, p.marker, p.where);
    code[p.at] = e.x | (e.y << 8) | (e.dir << 14);
  }
  const start = entry(START.map, START.marker, 'START');
  // flags: tested but never set?
  for (const [f, where] of flagUsed) if (!flagSet.has(f) && !f.startsWith('truhe_')) err(where, `Merker „${f}“ wird abgefragt, aber nirgends gesetzt`);
  if (flagList.length > 255) err('Merker', `zu viele (${flagList.length}, höchstens 255)`);
  // quests
  const questSteps = [];
  for (const q of questKeys) for (const s of QUESTS[q].steps) {
    const lines = wrap(s, 208, `Auftrag ${q}`);
    if (lines.length > 5) err(`Auftrag ${q}`, `Beschreibung zu lang: ${s}`);
    questSteps.push(text(lines.join('\n'), `Auftrag ${q}`));
  }
  if (errors.length) {
    console.error(errors.join('\n'));
    console.error(`${errors.length} Fehler, world.h nicht geschrieben`);
    process.exit(1);
  }

  const L = [];
  L.push('/* world.h - erzeugt von tools/gen-assets/quest-world.js, nicht von Hand aendern:');
  L.push(' * Karten, Figuren, Gegenstaende, Auftraege und Skripte von BRUECKENSCHLAG.');
  L.push(' * Umlaute wie in DIN 66003: { = ae, | = oe, } = ue, [ = Ae, \\ = Oe, ] = Ue, ~ = ss */');
  L.push('');
  L.push(`#define QW_MAPS ${mapKeys.length}`);
  L.push(`#define QW_FLAGS ${flagList.length}`);
  L.push(`#define QW_ITEMS ${itemKeys.length}`);
  L.push(`#define QW_QUESTS ${questKeys.length}`);
  L.push(`#define QW_NPCS ${npcKeys.length}`);
  L.push(`#define QW_SPEAKERS ${speakerKeys.length}`);
  L.push(`#define QW_SCRIPTS ${scriptNames.length}`);
  L.push(`#define QW_START_MAP ${mapKeys.indexOf(START.map)}`);
  L.push(`#define QW_START_X ${start.x}`);
  L.push(`#define QW_START_Y ${start.y}`);
  L.push(`#define QW_START_DIR ${start.dir}`);
  L.push(`#define QW_SOUNDS ${SCRIPT_SOUNDS.length}`);
  L.push(`#define QW_MUSIC ${MUSIC.length}`);
  L.push('');
  L.push('/* Breite der Zeichen 32..127 in Pixeln (ohne Abstand) */');
  L.push('static const u_char fontW[96] = {');
  const fw = FONT.CODES.map((ch) => (FONT.G[ch] ? FONT.G[ch].w : 0));
  for (let i = 0; i < 96; i += 16) L.push('    ' + fw.slice(i, i + 16).join(', ') + ',');
  L.push('};');
  L.push('');
  L.push('/* Merker (Flags), gespeichert als Bits */');
  flagList.forEach((f, i) => L.push(`#define F_${ident(f)} ${i}`));
  L.push('');
  L.push('/* Gegenstaende */');
  L.push(`enum { ${itemKeys.map((k) => `IT_${ident(k)}`).join(', ')} };`);
  L.push(`static const ItemDef items[${itemKeys.length}] = {`);
  for (const k of itemKeys) {
    const it = ITEMS[k];
    const kind = it.equip ? 'IK_EQUIP' : it.key ? 'IK_KEY' : 'IK_USE';
    const slot = it.equip ? { waffe: 0, kleidung: 1, talisman: 2 }[it.equip] : 0;
    if (it.equip && slot === undefined) err(`Gegenstand ${k}`, `unbekannter Platz ${it.equip}`);
    const who = (it.who || heroKeys).reduce((m, h) => m | (1 << need(heroKeys, h, 'Held', `Gegenstand ${k}`)), 0);
    const dl = wrap(it.desc, 284, `Gegenstand ${k}`);
    if (dl.length > 2) err(`Gegenstand ${k}`, 'Beschreibung länger als zwei Zeilen');
    L.push(`    { ${cstr(FONT.encode(it.name))}, ${cstr(FONT.encode(dl.join('\n')))}, ${it.price || 0}, ${kind}, ${slot}, ${it.use || -1}, ` +
      `${it.atk || 0}, ${it.def || 0}, ${it.mag || 0}, ${it.spd || 0}, ${who} },`);
  }
  L.push('};');
  L.push('');
  L.push('/* Laeden: was es zu kaufen gibt */');
  L.push(`enum { ${shopKeys.map((k) => `SHOP_${ident(k)}`).join(', ')} };`);
  L.push(`static const ShopDef shops[${shopKeys.length}] = {`);
  for (const k of shopKeys) {
    const s = SHOPS[k];
    if (s.items.length > 8) err(`Laden ${k}`, 'höchstens 8 Waren');
    L.push(`    { ${cstr(FONT.encode(s.name))}, ${s.items.length}, { ${s.items.map((i) => `IT_${ident(i)}`).join(', ')} } },`);
    s.items.forEach((i) => need(itemKeys, i, 'Gegenstand', `Laden ${k}`));
  }
  L.push('};');
  L.push('');
  L.push('/* Gegnergruppen (MK_... aus main.c) */');
  L.push(`enum { ${foeKeys.map((k) => `FO_${ident(k)}`).join(', ')} };`);
  L.push(`static const Formation forms[${foeKeys.length}] = {`);
  for (const k of foeKeys) {
    const f = FORMATIONS[k];
    if (f.mons.length > 4) err(`Gegnergruppe ${k}`, 'höchstens 4 Gegner');
    const m = f.mons.map((x) => `MK_${ident(x)}`).concat(Array(4 - f.mons.length).fill('-1'));
    L.push(`    { { ${m.join(', ')} }, AR_${ident(f.arena)}, ${f.boss ? 1 : 0} },`);
  }
  L.push('};');
  L.push('');
  L.push('/* Sprecher: Name und Bild in bilder.png (-1 = keins) */');
  L.push(`static const Speaker speakers[${speakerKeys.length}] = {`);
  for (const k of speakerKeys) L.push(`    { ${cstr(FONT.encode(SPEAKERS[k].name))}, ${SPEAKERS[k].portrait} },`);
  L.push('};');
  L.push('');
  L.push('/* Figuren: Sprecher, Mesh (M_...), Koerperbau (FB_...), Haltung, Skript */');
  L.push(`enum { ${npcKeys.map((k) => `NPC_${ident(k)}`).join(', ')} };`);
  L.push(`static const NpcDef npcs[${npcKeys.length}] = {`);
  for (const k of npcKeys) {
    const n = NPCS[k];
    L.push(`    { ${need(speakerKeys, n.speaker || k, 'Sprecher', `Figur ${k}`)}, M_${ident(n.model || k)}, FB_${ident(n.body)}, ${n.idle || 0}, ${scriptId(n.script || k, `Figur ${k}`)} },`);
  }
  L.push('};');
  L.push('');
  L.push('/* Auftraege im Wanderbuch: Name, Anzahl Schritte, erster Text in questText */');
  L.push(`enum { ${questKeys.map((k) => `Q_${ident(k)}`).join(', ')} };`);
  L.push(`static const QuestDef quests[${questKeys.length}] = {`);
  let qs = 0;
  for (const k of questKeys) {
    L.push(`    { ${cstr(FONT.encode(QUESTS[k].name))}, ${QUESTS[k].steps.length}, ${qs} },`);
    qs += QUESTS[k].steps.length;
  }
  L.push('};');
  L.push(`static const u_short questText[${questSteps.length}] = { ${questSteps.join(', ')} };`);
  L.push('');
  L.push('/* Karten: Felder als Text (Zeile fuer Zeile), Dinge darauf */');
  const kindName = Object.fromEntries(Object.entries(OB).map(([n, v]) => [v, `OB_${n}`]));
  mapKeys.forEach((key, mi) => {
    const mo = mapOut[key];
    L.push(`static const char map${mi}Tiles[] =`);
    for (const r of mo.tiles) L.push('    ' + cstr(r.join('')));
    L.push('    ;');
    L.push(`static const QObj map${mi}Objs[${Math.max(1, mo.objs.length)}] = {`);
    for (const o of mo.objs) L.push(`    { ${kindName[o.kind]}, ${o.x}, ${o.y}, ${o.dir}, ${o.cond}, ${o.a}, ${o.b}, ${o.c} },`);
    if (!mo.objs.length) L.push('    { 0 }');
    L.push('};');
  });
  L.push(`static const QMap maps[${mapKeys.length}] = {`);
  mapKeys.forEach((key, mi) => {
    const M = MAPS[key];
    const mo = mapOut[key];
    L.push(`    { ${cstr(FONT.encode(M.name))}, ${mo.w}, ${mo.h}, '${mo.floor}', ST_${ident(M.style)}, ${MUSIC.indexOf(M.music)}, AR_${ident(M.arena || 'wald')}, map${mi}Tiles, map${mi}Objs, ${mo.objs.length} },`);
    need(MUSIC, M.music, 'Musik', `Karte ${key}`);
  });
  L.push('};');
  L.push('');
  L.push('/* Skripte als Befehlsfolgen (OP_..., siehe main.c) */');
  L.push(`enum { ${scriptNames.map((k) => `S_${ident(k)}`).join(', ')} };`);
  L.push(`static const u_short scriptAt[${scriptNames.length}] = { ${scriptNames.map((k) => scriptStart[k]).join(', ')} };`);
  L.push(`static const u_short scriptCode[${code.length}] = {`);
  for (let i = 0; i < code.length; i += 16) L.push('    ' + code.slice(i, i + 16).map((v) => v & 0xffff).join(', ') + ',');
  L.push('};');
  L.push('');
  L.push('/* alle Texte der Skripte und Auftraege */');
  L.push(`static const char *const texts[${texts.length}] = {`);
  for (const t of texts) L.push('    ' + cstr(t) + ',');
  L.push('};');
  if (errors.length) {
    console.error(errors.join('\n'));
    console.error(`${errors.length} Fehler, world.h nicht geschrieben`);
    process.exit(1);
  }
  fs.writeFileSync(outFile, L.join('\n') + '\n');
  const size = code.length * 2 + texts.reduce((s, t) => s + t.length + 5, 0);
  console.log(`world.h: ${mapKeys.length} Karten, ${npcKeys.length} Figuren, ${itemKeys.length} Gegenstände, ${questKeys.length} Aufträge, ` +
    `${scriptNames.length} Skripte (${code.length} Wörter), ${texts.length} Texte, ${flagList.length} Merker, etwa ${Math.round(size / 1024)} KB`);
}

if (require.main === module) {
  const out = process.argv[2];
  if (!out) {
    console.error('Aufruf: node tools/gen-assets/quest-world.js <vorlage>/src');
    process.exit(1);
  }
  compile(path.join(out, 'world.h'));
}
