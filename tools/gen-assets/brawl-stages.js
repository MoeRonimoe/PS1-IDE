// The three stages of the beat'em up template FAUSTREGEL (Moewenhafen, summer 1986), written to
// src/stages.h and checked on the way:
//   1 DER HAFEN       the quay at dusk: water and moored cutters behind, warehouses, a crane far off
//   2 DIE MARKTHALLE  the old market hall at night: tiled walls, arched windows, stalls, shutters
//   3 DER JAHRMARKT   the fair on the Sommerwiese: booths, a carousel and the ferris wheel behind
// A stage is a strip of segments of 2.56 m along x. Per segment one letter says what stands at the
// back (z = +260) and one what the floor is:
//   back   w  open quay edge: water behind (harbour)     H  warehouse wall      G  warehouse gate (door)
//          P  warehouse wall with posters                 M  hall wall           S  shop shutter (door)
//          A  dark archway (door)                         B  booth               T  tent entrance (door)
//          O  open fence with the fair behind
//   floor  p  planks   c  cobbles   m  market tiles   s  sawdust
// Doors are where enemies can come out of the back (spawn side B).
// Props: [x in segments, z in units (-250 front .. 230 back, larger = background), kind, item].
// Zones: the camera stops at x (in segments) until its enemies are beaten; spawns are strings
// "<kind><side>[@delay]": kinds K Kraehe, k Kraehe (mohawk), S Spatz, E Elster, R Raufbold,
// H Hinnerk, P Pit, Q Pat, Z Rabe; sides L (left edge), R (right edge), B (out of the nearest door);
// delay in frames after the previous spawn (default 30). Never more than ST_MAXALIVE at once.
//   node tools/gen-assets/brawl-stages.js <src-dir> [--check]
'use strict';
const fs = require('fs');
const path = require('path');

const SEG = 256;
const HALF_VIEW = 480;           // about half the width the camera sees at the back wall
const BACK = 'wHGPMSABTO';
const DOORS = 'GSAT';
const FLOORS = 'pcms';
const PROPS = ['crate', 'drum', 'fishbox', 'bollard', 'lamp', 'stall', 'fruit', 'pillar', 'hlamp', 'cutter', 'crane', 'container', 'carousel', 'wheel'];
const SOLID = { crate: 34, drum: 30, fishbox: 40, bollard: 20, lamp: 14, stall: 0, fruit: 30, pillar: 18 };   // radius for collisions (0 = back wall prop)
const ITEMS = { '': 0, a: 1, f: 2, w: 3, m: 4, g: 5 };
const KINDS = 'KkSERHPQZ';
const BOSSES = 'HPQZ';

const runs = (list) => list.map(([c, n]) => c.repeat(n)).join('');

const STAGES = [
  {
    name: 'DER HAFEN', place: 'MOEWENHAFEN, ABENDS',
    back: runs([['w', 5], ['H', 2], ['G', 1], ['H', 2], ['P', 1], ['H', 1], ['w', 6], ['H', 3], ['G', 1], ['H', 2], ['P', 1], ['w', 4], ['H', 2], ['G', 1], ['H', 3], ['w', 5]]),
    floor: null,                                     // planks in front of the water, cobbles elsewhere
    skyTop: [40, 30, 74], skyLow: [236, 128, 76], amb: [96, 84, 96], lamp: [255, 196, 120], fog: [200, 112, 84], fogNear: 1600, fogFar: 4200, music: 1,
    props: [
      [2.2, 228, 'bollard'], [4.1, 228, 'bollard'], [3.0, 228, 'lamp'], [1.6, 720, 'cutter'], [4.8, 2640, 'crane'], [1.0, 2700, 'container'],
      [6.0, -120, 'crate', 'a'], [6.6, -30, 'crate'], [8.6, 150, 'drum'], [9.4, 170, 'fishbox'], [10.6, 200, 'crate', 'f'],
      [12.2, 228, 'lamp'], [13.5, 228, 'bollard'], [15.5, 228, 'bollard'], [14.6, 760, 'cutter'], [16.5, 2600, 'crane'], [12.5, 2760, 'container'],
      [17.6, 228, 'bollard'], [14.0, -180, 'drum'], [16.2, -200, 'crate', 'm'],
      [19.5, 160, 'fishbox'], [20.5, -150, 'crate', 'f'], [22.0, 228, 'lamp'], [23.2, 190, 'drum'],
      [25.5, 228, 'bollard'], [27.0, 228, 'bollard'], [26.0, 700, 'cutter'], [27.5, 2680, 'container'], [24.8, -160, 'crate', 'w'],
      [29.5, 170, 'fishbox'], [31.0, -120, 'drum'], [32.5, 228, 'lamp'], [33.4, 180, 'crate', 'a'],
      [35.5, 228, 'bollard'], [37.5, 228, 'bollard'], [36.5, 740, 'cutter'], [38.0, 2700, 'crane'], [39.2, 228, 'lamp'],
    ],
    zones: [
      { x: 3.6, spawns: ['KR', 'KR@50'] },
      { x: 8.2, spawns: ['KB', 'KR@40', 'SL@80', 'kR@60'] },
      { x: 13.8, spawns: ['SR', 'SL@30', 'KR@90', 'kL@40'] },
      { x: 20.2, spawns: ['KB', 'kR@30', 'SR@70', 'KL@50', 'kB@90'] },
      { x: 25.2, spawns: ['RR', 'KL@60', 'SR@80'] },
      { x: 30.8, spawns: ['KB', 'SR@20', 'kL@60', 'RR@90', 'SL@60'] },
      { x: 38.1, boss: true, spawns: ['HR'] },
    ],
  },
  {
    name: 'DIE MARKTHALLE', place: 'HALLE AM FISCHMARKT, NACHTS',
    back: runs([['M', 3], ['S', 1], ['M', 3], ['A', 1], ['M', 2], ['S', 1], ['M', 4], ['A', 1], ['M', 3], ['S', 1], ['M', 2], ['S', 1], ['M', 3], ['A', 1], ['M', 3], ['S', 1], ['M', 5]]),
    floor: 'm',
    skyTop: [10, 12, 26], skyLow: [30, 34, 60], amb: [70, 72, 86], lamp: [255, 214, 150], fog: [18, 20, 30], fogNear: 0, fogFar: 0, music: 2,
    props: [
      [1.0, 210, 'pillar'], [5.0, 210, 'pillar'], [9.0, 210, 'pillar'], [13.0, 210, 'pillar'], [17.0, 210, 'pillar'], [21.0, 210, 'pillar'], [25.0, 210, 'pillar'], [29.0, 210, 'pillar'], [33.0, 210, 'pillar'],
      [3.0, 0, 'hlamp'], [7.0, 0, 'hlamp'], [11.0, 0, 'hlamp'], [15.0, 0, 'hlamp'], [19.0, 0, 'hlamp'], [23.0, 0, 'hlamp'], [27.0, 0, 'hlamp'], [31.0, 0, 'hlamp'], [35.0, 0, 'hlamp'],
      [2.0, 180, 'stall'], [6.2, 180, 'stall'], [10.5, 190, 'fruit'], [12.0, 180, 'stall'], [16.0, 180, 'stall'], [20.2, 185, 'fruit'], [22.2, 180, 'stall'], [27.0, 180, 'stall'], [31.6, 190, 'fruit'], [34.0, 180, 'stall'],
      [4.2, -140, 'crate', 'a'], [8.4, -190, 'crate', 'f'], [11.0, -60, 'drum'], [14.5, -170, 'crate', 'm'], [18.0, -120, 'crate', 'a'], [21.0, -200, 'drum'],
      [24.3, -150, 'crate', 'w'], [26.0, -40, 'fruit'], [29.2, -180, 'crate', 'f'], [32.5, -130, 'crate', 'g'],
    ],
    zones: [
      { x: 3.4, spawns: ['KB', 'SR@40', 'EL@80'] },
      { x: 8.0, spawns: ['EB', 'KR@30', 'kL@60', 'SR@60'] },
      { x: 11.6, spawns: ['RB', 'SL@50', 'ER@70'] },
      { x: 18.6, spawns: ['KB', 'kR@20', 'EL@60', 'SR@60', 'KB@80'] },
      { x: 22.4, spawns: ['RR', 'RL@120', 'EB@60'] },
      { x: 27.4, spawns: ['SB', 'SL@20', 'kR@60', 'EB@60', 'KL@50'] },
      { x: 33.6, boss: true, spawns: ['PR', 'QL@10'] },
    ],
  },
  {
    name: 'DER JAHRMARKT', place: 'SOMMERWIESE, MITTERNACHT',
    back: runs([['O', 3], ['B', 2], ['T', 1], ['B', 2], ['O', 4], ['B', 1], ['T', 1], ['B', 2], ['O', 3], ['B', 2], ['T', 1], ['B', 1], ['O', 4], ['B', 2], ['T', 1], ['B', 2], ['O', 3], ['B', 1], ['T', 1], ['B', 2], ['O', 5]]),
    floor: 's',
    skyTop: [8, 6, 26], skyLow: [78, 32, 86], amb: [76, 66, 92], lamp: [255, 170, 110], fog: [46, 20, 56], fogNear: 1400, fogFar: 4600, music: 3,
    props: [
      [1.5, 900, 'carousel'], [10.0, 2300, 'wheel'], [14.0, 950, 'carousel'], [28.0, 2400, 'wheel'], [32.0, 900, 'carousel'], [42.0, 2200, 'wheel'],
      [2.5, 228, 'lamp'], [9.5, 228, 'lamp'], [17.0, 228, 'lamp'], [25.0, 228, 'lamp'], [33.0, 228, 'lamp'], [41.0, 228, 'lamp'],
      [4.5, -150, 'crate', 'f'], [7.6, -80, 'drum'], [11.5, -190, 'crate', 'a'], [15.2, -140, 'crate', 'w'], [19.5, -60, 'drum'],
      [22.5, -180, 'crate', 'm'], [26.5, -150, 'crate', 'f'], [30.0, -100, 'drum'], [35.5, -160, 'crate', 'w'], [38.5, -190, 'crate', 'g'],
    ],
    zones: [
      { x: 4.6, spawns: ['KR', 'kL@30', 'SR@60', 'EB@60'] },
      { x: 9.4, spawns: ['RR', 'KR@40', 'SL@50', 'EL@80'] },
      { x: 14.6, spawns: ['SR', 'SL@10', 'SR@40', 'kB@60', 'KL@60'] },
      { x: 20.4, spawns: ['EB', 'RR@30', 'EL@80', 'KR@60'] },
      { x: 28.0, spawns: ['RL', 'RR@10', 'SB@90', 'kL@60'] },
      { x: 35.0, spawns: ['KB', 'EB@30', 'SR@40', 'kL@40', 'RR@80', 'SL@40'] },
      { x: 42.1, boss: true, spawns: ['ZR'] },
    ],
  },
];

// ---- checks ---------------------------------------------------------------------------------

const errors = [];
const err = (s, msg) => errors.push(`Abschnitt ${s + 1}: ${msg}`);

STAGES.forEach((st, si) => {
  const n = st.back.length;
  st.nseg = n;
  if (!st.floor) st.floor = [...st.back].map((c) => (c === 'w' ? 'p' : 'c')).join('');
  else if (st.floor.length === 1) st.floor = st.floor.repeat(n);
  if (st.floor.length !== n) err(si, `Boden hat ${st.floor.length} statt ${n} Felder`);
  [...st.back].forEach((c, i) => { if (!BACK.includes(c)) err(si, `unbekannte Rueckwand '${c}' bei ${i}`); });
  [...st.floor].forEach((c, i) => { if (!FLOORS.includes(c)) err(si, `unbekannter Boden '${c}' bei ${i}`); });
  if (st.name.length > 20 || st.place.length > 30) err(si, 'Name oder Ort zu lang');
  const len = n * SEG;
  // props
  const solid = [];
  st.props.forEach(([x, z, kind, item = ''], i) => {
    if (!PROPS.includes(kind)) err(si, `unbekanntes Teil ${kind}`);
    if (!(item in ITEMS)) err(si, `unbekannter Fund '${item}'`);
    if (item && kind !== 'crate') err(si, `nur Kisten tragen Funde (${kind} bei ${x})`);
    if (x < 0 || x * SEG > len) err(si, `${kind} bei ${x} liegt ausserhalb`);
    if (SOLID[kind] && z > 230) err(si, `${kind} bei ${x} steht hinter der Rueckwand`);
    if (SOLID[kind] && z < -250) err(si, `${kind} bei ${x} steht vor dem Laufbereich`);
    if (kind === 'lamp' || kind === 'bollard') if (z < 200) err(si, `${kind} bei ${x} gehoert an den Rand (z >= 200)`);
    if (SOLID[kind] && z <= 200) {
      for (const o of solid) {
        const d = Math.hypot((o.x - x) * SEG, o.z - z);
        if (d < SOLID[kind] + o.r + 50) err(si, `${kind} bei ${x} steht zu nah an ${o.kind} bei ${o.x} (${d.toFixed(0)})`);
      }
      solid.push({ x, z, r: SOLID[kind], kind });
    }
    if (kind === 'bollard' && !'w'.includes(st.back[Math.floor(x)])) err(si, `Poller bei ${x} steht nicht an der Kante`);
  });
  // zones
  let last = -1;
  st.zones.forEach((zn, zi) => {
    const cx = zn.x * SEG;
    if (cx < HALF_VIEW || cx > len - HALF_VIEW) err(si, `Zone ${zi + 1} bei ${zn.x}: die Kamera saehe ueber den Rand`);
    if (cx <= last + 2 * SEG) err(si, `Zone ${zi + 1} zu nah an der vorigen`);
    last = cx;
    if (!!zn.boss !== (zi === st.zones.length - 1)) err(si, 'der Boss gehoert in die letzte Zone (und nur dorthin)');
    const kinds = zn.spawns.map((s) => s[0]);
    if (zn.boss && !kinds.some((k) => BOSSES.includes(k))) err(si, 'Bosszone ohne Boss');
    if (!zn.boss && kinds.some((k) => BOSSES.includes(k))) err(si, `Boss in Zone ${zi + 1}`);
    zn.parsed = zn.spawns.map((s) => {
      const m = /^([A-Za-z])([LRB])(?:@(\d+))?$/.exec(s);
      if (!m || !KINDS.includes(m[1])) { err(si, `Zone ${zi + 1}: unlesbar "${s}"`); return null; }
      if (m[2] === 'B') {
        let best = 1e9;
        [...st.back].forEach((c, i) => { if (DOORS.includes(c)) best = Math.min(best, Math.abs((i + 0.5) * SEG - cx)); });
        if (best > HALF_VIEW - 80) err(si, `Zone ${zi + 1}: keine Tuer im Bild fuer "${s}" (naechste ${best.toFixed(0)} weit)`);
      }
      return { kind: KINDS.indexOf(m[1]), side: 'LRB'.indexOf(m[2]), delay: m[3] ? +m[3] : 30 };
    }).filter(Boolean);
  });
  // a crate with food in every stretch between zones is nice, not required
  const foods = st.props.filter((p) => p[3] && 'afwg'.includes(p[3])).length;
  if (foods < 4) err(si, `nur ${foods} Kisten mit Essen`);
});

if (errors.length) {
  console.error(errors.join('\n'));
  process.exit(1);
}

// ---- C output -------------------------------------------------------------------------------

const rgb = (c) => `{ ${c.join(', ')} }`;
const L = [];
L.push('/* FAUSTREGEL: die drei Abschnitte. Erzeugt von tools/gen-assets/brawl-stages.js - dort aendern und neu');
L.push('   erzeugen; das Skript prueft Tueren, Zonen, Abstaende und Funde. Ein Feld (Segment) ist 2,56 m lang.');
L.push('   Rueckwand: w Wasser  H Speicher  G Speichertor  P Plakate  M Hallenwand  S Rollladen  A Torbogen');
L.push('              B Bude  T Zelteingang  O Zaun mit Jahrmarkt dahinter     Boden: p Bohlen c Pflaster');
L.push('              m Fliesen s Saegespaene.  Tueren (G S A T): dort kommen Gegner von hinten. */');
L.push('#ifndef STAGES_H');
L.push('#define STAGES_H');
L.push('');
L.push(`#define ST_COUNT    ${STAGES.length}`);
L.push(`#define ST_SEG      ${SEG}       /* Laenge eines Felds                             */`);
L.push('#define ST_MAXALIVE 4         /* so viele Gegner hoechstens gleichzeitig (Normal) */');
L.push('');
L.push(`enum { ${PROPS.map((p) => 'PK_' + p.toUpperCase()).join(', ')}, PK_COUNT };`);
L.push('enum { IT_NONE, IT_APFEL, IT_FISCH, IT_WURST, IT_MUENZEN, IT_SCHWEIN, IT_COUNT };');
L.push('enum { EK_KRAEHE, EK_KRAEHE2, EK_SPATZ, EK_ELSTER, EK_RAUFBOLD, EK_HINNERK, EK_PIT, EK_PAT, EK_RABE, EK_COUNT };');
L.push('enum { SIDE_L, SIDE_R, SIDE_B };');
L.push('');
L.push('typedef struct { short x, z; u_char kind, item; } StProp;');
L.push('typedef struct { short delay; u_char kind, side; } StSpawn;');
L.push('typedef struct { short x; u_char first, count, boss, pad; } StZone;   /* Kamera steht bei x */');
L.push('typedef struct {');
L.push('    const char *name, *place;');
L.push('    const char *back, *floor;');
L.push('    short nseg, nprop, nzone, pad;');
L.push('    const StProp *props;');
L.push('    const StZone *zones;');
L.push('    const StSpawn *spawns;');
L.push('    u_char skyTop[3], skyLow[3], amb[3], lamp[3], fog[3], music;');
L.push('    short fogNear, fogFar;                  /* 0 = kein Nebel */');
L.push('} Stage;');
L.push('');
STAGES.forEach((st, si) => {
  const props = st.props.slice().sort((a, b) => a[0] - b[0]);
  L.push(`static const StProp stProps${si}[] = {`);
  for (let i = 0; i < props.length; i += 4) {
    L.push('    ' + props.slice(i, i + 4).map(([x, z, k, it = '']) => `{ ${Math.round(x * SEG)}, ${z}, PK_${k.toUpperCase()}, ${ITEMS[it]} }`).join(', ') + ',');
  }
  L.push('};');
  const spawns = [];
  const zones = st.zones.map((zn) => {
    const first = spawns.length;
    spawns.push(...zn.parsed);
    return { x: Math.round(zn.x * SEG), first, count: zn.parsed.length, boss: zn.boss ? 1 : 0 };
  });
  L.push(`static const StSpawn stSpawns${si}[] = {`);
  for (let i = 0; i < spawns.length; i += 5) L.push('    ' + spawns.slice(i, i + 5).map((s) => `{ ${s.delay}, ${s.kind}, ${s.side} }`).join(', ') + ',');
  L.push('};');
  L.push(`static const StZone stZones${si}[] = {`);
  L.push('    ' + zones.map((z) => `{ ${z.x}, ${z.first}, ${z.count}, ${z.boss}, 0 }`).join(', '));
  L.push('};');
  L.push('');
});
L.push('static const Stage stages[ST_COUNT] = {');
STAGES.forEach((st, si) => {
  L.push(`    { "${st.name}", "${st.place}",`);
  L.push(`      "${st.back}",`);
  L.push(`      "${st.floor}",`);
  L.push(`      ${st.nseg}, ${st.props.length}, ${st.zones.length}, 0, stProps${si}, stZones${si}, stSpawns${si},`);
  L.push(`      ${rgb(st.skyTop)}, ${rgb(st.skyLow)}, ${rgb(st.amb)}, ${rgb(st.lamp)}, ${rgb(st.fog)}, ${st.music}, ${st.fogNear}, ${st.fogFar} },`);
});
L.push('};');
L.push('');
L.push('#endif');

const dir = process.argv[2];
if (!dir) {
  console.error('Aufruf: node tools/gen-assets/brawl-stages.js <src-Ordner> [--check]');
  process.exit(1);
}
if (!process.argv.includes('--check')) {
  fs.mkdirSync(dir, { recursive: true });
  fs.writeFileSync(path.join(dir, 'stages.h'), L.join('\n') + '\n');
}
STAGES.forEach((st, si) => {
  const enemies = st.zones.reduce((s, z) => s + z.parsed.length, 0);
  console.log(`${si + 1} ${st.name}: ${st.nseg} Felder (${(st.nseg * 2.56).toFixed(0)} m), ${st.props.length} Teile, ${st.zones.length} Zonen, ${enemies} Gegner`);
});
