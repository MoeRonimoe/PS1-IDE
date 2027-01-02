// Generates the chiptune music loops used by the project templates (22050 Hz, mono, 16 bit WAV).
//   node tools/gen-assets/music.js <out.wav> [catcher|valley|neon|stones|bolz|sturm|laterne|kristall|nordwind|eisen]
// catcher (Spiel-Grundgeruest): 8 bars in A minor at 160 BPM, pulse-wave lead, triangle bass,
//   arpeggio and noise drums.
// valley (Top-Down-RPG): 8 bars in C major at 112 BPM, softer lead and light drums.
// neon (Arena-Shooter): 8 bars in D minor at 138 BPM, driving octave bass, lead with echo.
// stones (Prügelspiel): 8 bars in E minor at 132 BPM, drone on E and B, folk lead like a
//   wooden flute, big drums like taiko.
// bolz (Fußball): 8 bars in A major at 128 BPM, driving bass, power-chord stabs, a brassy
//   lead like a terrace chant, rock drums.
// sturm (Ego-Shooter): 8 bars in D minor at 100 BPM, a march: dotted brass bass, held strings,
//   a horn melody, snare rolls and big drums.
// laterne (the first music of the Jump'n'Run, which now plays jump-music.js from a SoundFont):
//   8 bars in F major at 144 BPM, a night-time music box: pizzicato bass,
//   celesta lead, music-box arpeggio and light drums.
// kristall (Puzzle): 8 bars in D major at 92 BPM, calm and spacious: soft pad chords, a slow
//   glockenspiel melody, rippling bell arpeggio, deep bass and only quiet hats.
// nordwind (Shoot'em-up, Stufen): 8 bars in E minor at 150 BPM, heroic and driving: galloping
//   octave bass, 16th arpeggio, a bright lead with echo, rock drums.
// eisen (Shoot'em-up, Boss): 8 bars in C minor at 168 BPM, heavy: 16th bass with grit, power-chord
//   stabs, a dark saw lead, double kicks.
'use strict';
const fs = require('fs');
const { midi, pulse, tri, saw0, bell, createSynth } = require('./synth');

const SONG = process.argv[3] || 'catcher';
if (!['catcher', 'valley', 'neon', 'stones', 'bolz', 'sturm', 'laterne', 'kristall', 'nordwind', 'eisen'].includes(SONG)) {
  console.error(`Unbekanntes Stück „${SONG}“ (catcher, valley, neon, stones, bolz, sturm, laterne, kristall, nordwind, eisen)`);
  process.exit(1);
}
const BPM = { valley: 112, neon: 138, stones: 132, bolz: 128, sturm: 100, laterne: 144, kristall: 92, nordwind: 150, eisen: 168 }[SONG] || 160;
const BARS = 8;
const STEPS = BARS * 16;

// chord per bar: root and the notes of the arpeggio (MIDI numbers)
const CATCHER_CHORDS = [
  [45, [57, 60, 64, 69]], // Am
  [41, [53, 57, 60, 65]], // F
  [48, [55, 60, 64, 67]], // C
  [43, [55, 59, 62, 67]], // G
  [45, [57, 60, 64, 69]], // Am
  [41, [53, 57, 60, 65]], // F
  [43, [55, 59, 62, 67]], // G
  [40, [56, 59, 64, 68]], // E
];

// melody: [note, length in 16ths] per bar, every bar adds up to 16
const CATCHER_MELODY = [
  [[76, 4], [81, 4], [79, 2], [76, 2], [72, 4]],
  [[77, 4], [81, 4], [84, 4], [81, 2], [79, 2]],
  [[79, 6], [76, 2], [72, 4], [76, 4]],
  [[74, 4], [79, 4], [83, 6], [81, 2]],
  [[81, 4], [84, 4], [83, 2], [81, 2], [76, 4]],
  [[77, 4], [76, 2], [74, 2], [72, 4], [69, 4]],
  [[71, 4], [74, 4], [79, 4], [77, 2], [74, 2]],
  [[76, 6], [74, 2], [72, 2], [71, 2], [68, 4]],
];

const VALLEY_CHORDS = [
  [48, [60, 64, 67, 72]], // C
  [45, [57, 60, 64, 69]], // Am
  [41, [57, 60, 65, 69]], // F
  [43, [55, 59, 62, 67]], // G
  [48, [60, 64, 67, 72]], // C
  [40, [55, 59, 64, 67]], // Em
  [41, [57, 60, 65, 69]], // F
  [43, [55, 59, 62, 67]], // G (leads back to the start)
];
const VALLEY_MELODY = [
  [[76, 4], [79, 4], [77, 2], [76, 2], [72, 4]],
  [[72, 4], [76, 4], [74, 6], [72, 2]],
  [[69, 4], [72, 4], [77, 4], [76, 2], [74, 2]],
  [[74, 6], [71, 2], [67, 8]],
  [[76, 4], [79, 4], [84, 4], [83, 2], [81, 2]],
  [[79, 6], [76, 2], [71, 4], [76, 4]],
  [[77, 4], [76, 2], [74, 2], [72, 4], [69, 4]],
  [[71, 4], [74, 4], [79, 6], [77, 2]],
];

const NEON_CHORDS = [
  [38, [62, 65, 69, 74]], // Dm
  [34, [58, 62, 65, 70]], // Bb
  [36, [60, 64, 67, 72]], // C
  [33, [57, 60, 64, 69]], // Am
  [38, [62, 65, 69, 74]], // Dm
  [34, [58, 62, 65, 70]], // Bb
  [41, [57, 60, 65, 69]], // F
  [33, [57, 61, 64, 69]], // A (leads back to Dm)
];
const NEON_MELODY = [
  [[74, 3], [72, 1], [74, 2], [77, 2], [76, 4], [74, 4]],
  [[70, 4], [74, 2], [77, 2], [82, 4], [81, 4]],
  [[79, 3], [77, 1], [76, 4], [72, 4], [76, 4]],
  [[76, 6], [74, 2], [72, 4], [69, 4]],
  [[74, 2], [77, 2], [81, 4], [79, 2], [77, 2], [74, 4]],
  [[82, 4], [81, 2], [79, 2], [77, 4], [74, 4]],
  [[77, 3], [79, 1], [81, 4], [84, 4], [81, 4]],
  [[85, 6], [81, 2], [76, 4], [73, 4]],
];

const STONES_CHORDS = [
  [40, [64, 67, 71, 76]], // Em
  [38, [62, 66, 69, 74]], // D
  [36, [60, 64, 67, 72]], // C
  [38, [62, 66, 69, 74]], // D
  [40, [64, 67, 71, 76]], // Em
  [43, [62, 67, 71, 74]], // G
  [45, [64, 69, 72, 76]], // Am
  [47, [63, 66, 71, 75]], // B (leads back to Em)
];
const STONES_MELODY = [
  [[76, 3], [74, 1], [71, 2], [74, 2], [76, 4], [79, 2], [78, 2]],
  [[76, 2], [74, 2], [69, 4], [74, 3], [72, 1], [71, 4]],
  [[72, 3], [71, 1], [67, 2], [72, 2], [76, 4], [74, 2], [72, 2]],
  [[71, 6], [69, 2], [66, 4], [69, 4]],
  [[76, 2], [79, 2], [83, 4], [81, 2], [79, 2], [76, 4]],
  [[79, 3], [78, 1], [74, 2], [79, 2], [83, 4], [81, 4]],
  [[81, 2], [79, 2], [76, 2], [72, 2], [76, 3], [74, 1], [72, 4]],
  [[71, 4], [75, 4], [78, 4], [83, 2], [75, 2]],
];
const BOLZ_CHORDS = [
  [45, [57, 61, 64, 69]], // A
  [40, [56, 59, 64, 68]], // E
  [42, [54, 57, 61, 66]], // F#m
  [38, [57, 62, 66, 69]], // D
  [45, [57, 61, 64, 69]], // A
  [40, [56, 59, 64, 68]], // E
  [38, [57, 62, 66, 69]], // D
  [40, [56, 59, 64, 68]], // E (leads back to A)
];
const BOLZ_MELODY = [
  [[76, 4], [76, 2], [73, 2], [76, 4], [78, 4]],
  [[76, 6], [73, 2], [71, 4], [68, 4]],
  [[73, 4], [73, 2], [76, 2], [78, 4], [81, 4]],
  [[78, 6], [76, 2], [74, 4], [73, 4]],
  [[76, 2], [81, 2], [81, 2], [80, 2], [81, 4], [76, 4]],
  [[83, 4], [80, 2], [76, 2], [80, 4], [83, 4]],
  [[81, 4], [78, 2], [74, 2], [78, 3], [76, 1], [74, 4]],
  [[76, 6], [73, 2], [71, 4], [68, 4]],
];
const STURM_CHORDS = [
  [38, [62, 65, 69]], // Dm
  [34, [62, 65, 70]], // Bb
  [41, [60, 65, 69]], // F
  [36, [60, 64, 67]], // C
  [38, [62, 65, 69]], // Dm
  [43, [62, 67, 70]], // Gm
  [33, [61, 64, 69]], // A
  [33, [61, 64, 69]], // A (leads back to Dm)
];
const STURM_MELODY = [
  [[62, 4], [65, 2], [69, 6], [67, 2], [65, 2]],
  [[70, 6], [69, 2], [67, 4], [65, 4]],
  [[65, 4], [69, 4], [72, 6], [70, 2]],
  [[69, 8], [67, 4], [64, 4]],
  [[62, 4], [65, 2], [69, 6], [74, 4]],
  [[74, 6], [72, 2], [70, 4], [67, 4]],
  [[69, 4], [73, 4], [76, 4], [73, 4]],
  [[73, 8], [69, 4], [64, 4]],
];
const LATERNE_CHORDS = [
  [41, [65, 69, 72, 77]], // F
  [38, [62, 65, 69, 74]], // Dm
  [46, [62, 65, 70, 74]], // Bb
  [48, [64, 67, 72, 76]], // C
  [41, [65, 69, 72, 77]], // F
  [45, [64, 69, 72, 76]], // Am
  [43, [62, 67, 70, 74]], // Gm
  [48, [64, 67, 70, 76]], // C7 (leads back to F)
];
const LATERNE_MELODY = [
  [[77, 2], [76, 2], [77, 2], [81, 4], [79, 2], [77, 4]],
  [[74, 6], [72, 2], [74, 4], [77, 4]],
  [[74, 2], [72, 2], [70, 2], [74, 4], [77, 2], [79, 4]],
  [[79, 6], [77, 2], [76, 8]],
  [[77, 2], [76, 2], [77, 2], [81, 4], [84, 2], [81, 4]],
  [[81, 4], [79, 2], [76, 2], [72, 4], [76, 4]],
  [[74, 4], [77, 2], [79, 2], [82, 4], [79, 4]],
  [[76, 4], [79, 4], [77, 8]],
];
const KRISTALL_CHORDS = [
  [38, [62, 66, 69, 74]], // D
  [35, [59, 62, 66, 71]], // Bm
  [43, [59, 62, 67, 71]], // G
  [45, [61, 64, 69, 73]], // A
  [38, [62, 66, 69, 74]], // D
  [42, [61, 66, 69, 73]], // F#m
  [43, [62, 67, 71, 74]], // G
  [45, [61, 64, 67, 69]], // A7 (leads back to D)
];
const KRISTALL_MELODY = [
  [[78, 8], [76, 4], [74, 4]],
  [[74, 6], [73, 2], [71, 8]],
  [[71, 4], [74, 4], [79, 8]],
  [[76, 12], [73, 4]],
  [[78, 4], [81, 4], [83, 8]],
  [[81, 6], [78, 2], [76, 8]],
  [[74, 4], [76, 4], [79, 4], [83, 4]],
  [[81, 8], [76, 8]],
];
const NORDWIND_CHORDS = [
  [40, [64, 67, 71, 76]], // Em
  [36, [60, 64, 67, 72]], // C
  [38, [62, 66, 69, 74]], // D
  [35, [59, 62, 66, 71]], // Bm
  [40, [64, 67, 71, 76]], // Em
  [36, [60, 64, 67, 72]], // C
  [33, [57, 60, 64, 69]], // Am
  [35, [59, 63, 66, 71]], // B (leads back to Em)
];
const NORDWIND_MELODY = [
  [[76, 2], [79, 2], [83, 4], [81, 2], [79, 2], [78, 4]],
  [[79, 4], [76, 2], [72, 2], [74, 4], [76, 4]],
  [[78, 2], [81, 2], [86, 4], [85, 2], [83, 2], [81, 4]],
  [[83, 6], [81, 2], [78, 4], [74, 4]],
  [[76, 2], [79, 2], [83, 4], [86, 4], [88, 4]],
  [[84, 4], [83, 2], [81, 2], [79, 4], [76, 4]],
  [[81, 3], [79, 1], [76, 4], [72, 4], [76, 4]],
  [[78, 6], [75, 2], [71, 4], [75, 4]],
];
const EISEN_CHORDS = [
  [36, [60, 63, 67, 72]], // Cm
  [32, [56, 60, 63, 68]], // Ab
  [34, [58, 62, 65, 70]], // Bb
  [31, [55, 59, 62, 67]], // G
  [36, [60, 63, 67, 72]], // Cm
  [32, [56, 60, 63, 68]], // Ab
  [29, [53, 56, 60, 65]], // Fm
  [31, [55, 59, 62, 67]], // G
];
const EISEN_MELODY = [
  [[72, 4], [75, 4], [79, 6], [78, 2]],
  [[80, 4], [79, 2], [75, 2], [72, 8]],
  [[74, 4], [77, 4], [82, 6], [80, 2]],
  [[79, 8], [74, 4], [71, 4]],
  [[84, 4], [82, 2], [79, 2], [75, 4], [79, 4]],
  [[80, 6], [79, 2], [77, 4], [75, 4]],
  [[77, 4], [80, 4], [84, 4], [82, 2], [80, 2]],
  [[79, 4], [83, 4], [86, 8]],
];
const SONGS = {
  nordwind: [NORDWIND_CHORDS, NORDWIND_MELODY],
  eisen: [EISEN_CHORDS, EISEN_MELODY],
  kristall: [KRISTALL_CHORDS, KRISTALL_MELODY],
  laterne: [LATERNE_CHORDS, LATERNE_MELODY],
  sturm: [STURM_CHORDS, STURM_MELODY],
  valley: [VALLEY_CHORDS, VALLEY_MELODY],
  neon: [NEON_CHORDS, NEON_MELODY],
  stones: [STONES_CHORDS, STONES_MELODY],
  bolz: [BOLZ_CHORDS, BOLZ_MELODY],
};
const [CHORDS, MELODY] = SONGS[SONG] || [CATCHER_CHORDS, CATCHER_MELODY];

const { note, drum, flute, render } = createSynth({ bpm: BPM, steps: STEPS });

function valleyBar(bar) {
  const base = bar * 16;
  const [root, arp] = CHORDS[bar];
  // bass: quarter notes root - fifth - octave - fifth
  [0, 7, 12, 7].forEach((step, k) => note(base + k * 4, 4, midi(root + step), tri, 0.3, { release: 0.05 }));
  // arpeggio: 8ths, quiet
  for (let k = 0; k < 8; k++) note(base + k * 2, 2, midi(arp[k % 4] + 12), pulse(0.25), 0.045, { release: 0.04 });
  // lead: triangle with a thin pulse an octave below for some bite
  let pos = base;
  for (const [n, len] of MELODY[bar]) {
    note(pos, len, midi(n), tri, 0.24, { vibrato: 0.008, release: 0.06 });
    note(pos, len, midi(n - 12), pulse(0.125), 0.035, { release: 0.06 });
    pos += len;
  }
  // light drums: kick on 1 and the "and" of 3, soft hats on the off-beats
  for (let k = 0; k < 16; k++) {
    if (k === 0 || k === 10) drum(base + k, 'kick');
    if (k % 4 === 2) drum(base + k, 'hat');
  }
}

function neonBar(bar) {
  const base = bar * 16;
  const [root, arp] = CHORDS[bar];
  // bass: driving 16ths, root and octave in turn, short and punchy
  for (let k = 0; k < 16; k++) note(base + k, 1, midi(root + (k % 2 ? 12 : 0)), pulse(0.5), k % 2 ? 0.1 : 0.16, { release: 0.015 });
  // arpeggio: 16ths up and down the chord, two octaves up, thin pulse
  const order = [0, 1, 2, 3, 2, 1];
  for (let k = 0; k < 16; k++) note(base + k, 1, midi(arp[order[k % 6]] + 12), pulse(0.125), 0.045, { release: 0.01 });
  // lead: square with vibrato, plus a quieter echo three 16ths later
  let pos = base;
  for (const [n, len] of MELODY[bar]) {
    note(pos, len, midi(n), pulse(0.5), 0.13, { vibrato: 0.007, release: 0.04 });
    if (pos + 3 < STEPS) note(pos + 3, Math.min(len, STEPS - pos - 3), midi(n), pulse(0.25), 0.045, { release: 0.04 });
    pos += len;
  }
  // drums: four on the floor, snare on 2 and 4, 16th hats
  for (let k = 0; k < 16; k++) {
    if (k % 4 === 0) drum(base + k, 'kick');
    if (k === 4 || k === 12) drum(base + k, 'snare');
    drum(base + k, 'hat');
  }
}

function stonesBar(bar) {
  const base = bar * 16;
  const [root, arp] = CHORDS[bar];
  // drone: E and B held through the whole bar (bagpipe-like), soft
  note(base, 16, midi(28), saw0, 0.07, { release: 0.01 });
  note(base, 16, midi(35), saw0, 0.05, { release: 0.01 });
  // bass: dotted rhythm on the chord root
  [[0, 3], [3, 3], [6, 2], [8, 3], [11, 3], [14, 2]].forEach(([k, l], i) => note(base + k, l, midi(root + (i === 4 ? 12 : 0)), tri, 0.26, { release: 0.03 }));
  // plucked arpeggio (like a lyre), 8ths
  for (let k = 0; k < 8; k++) note(base + k * 2, 2, midi(arp[[0, 2, 1, 3, 2, 1, 3, 2][k]]), pulse(0.2), 0.04, { release: 0.06 });
  // lead: wooden flute = triangle with vibrato and a little breath
  let pos = base;
  for (const [n, len] of MELODY[bar]) {
    note(pos, len, midi(n), flute, 0.2, { vibrato: 0.01, release: 0.05 });
    pos += len;
  }
  // drums: big drum on 1, the "and" of 2 and 4 (and a double at the end of every 4th bar)
  for (let k = 0; k < 16; k++) {
    if (k === 0 || k === 6 || k === 8) drum(base + k, 'taiko');
    if (k === 12 || (bar % 4 === 3 && k === 14)) drum(base + k, 'taikoHi');
    if (k % 2 === 1) drum(base + k, 'rim');
  }
}

function sturmBar(bar) {
  const base = bar * 16;
  const [root, chord] = CHORDS[bar];
  // strings: the chord held through the bar, soft saw waves
  for (const n of chord) note(base, 16, midi(n - 12), saw0, 0.022, { release: 0.08 });
  // brass bass: dotted march rhythm on the root, the octave on the pick-ups
  [[0, 3], [3, 1], [4, 2], [6, 2], [8, 3], [11, 1], [12, 2], [14, 2]].forEach(([k, l]) => {
    const n = midi(root + (k === 3 || k === 11 ? 12 : 0));
    note(base + k, l, n, saw0, 0.1, { release: 0.03 });
    note(base + k, l, n, tri, 0.2, { release: 0.03 });
  });
  // horn: square with a slow vibrato, a triangle an octave below for body
  let pos = base;
  for (const [n, len] of MELODY[bar]) {
    note(pos, len, midi(n), pulse(0.5), 0.1, { vibrato: 0.009, release: 0.07 });
    note(pos, len, midi(n - 12), tri, 0.12, { vibrato: 0.009, release: 0.07 });
    pos += len;
  }
  // drums: big drum on 1 and 3, snare on 2 and 4 with ghost notes, a roll into every 4th bar
  for (let k = 0; k < 16; k++) {
    if (k === 0 || k === 8) drum(base + k, 'taiko');
    if (k === 4 || k === 12) drum(base + k, 'snare');
    else if (bar % 4 === 3 && k >= 13) drum(base + k, 'snare');
    else if (k % 2 === 1) drum(base + k, 'rim');
  }
}

function bolzBar(bar) {
  const base = bar * 16;
  const [root] = CHORDS[bar];
  // bass: driving 8ths on the root, every fourth one an octave up
  for (let k = 0; k < 8; k++) {
    const n = midi(root + (k % 4 === 3 ? 12 : 0));
    note(base + k * 2, 2, n, tri, 0.22, { release: 0.02 });
    note(base + k * 2, 2, n, saw0, 0.06, { release: 0.02 });
  }
  // power-chord stabs on the off-beats (root, fifth, octave)
  for (let k = 0; k < 8; k++) for (const iv of [12, 19, 24]) note(base + k * 2 + 1, 1, midi(root + iv), saw0, 0.035, { release: 0.01 });
  // lead: brassy pulse with vibrato, a thicker pulse an octave below
  let pos = base;
  for (const [n, len] of MELODY[bar]) {
    note(pos, len, midi(n), pulse(0.25), 0.14, { vibrato: 0.008, release: 0.04 });
    note(pos, len, midi(n - 12), pulse(0.5), 0.045, { release: 0.04 });
    pos += len;
  }
  // drums: kick on 1 and 3 (and the 'and' of 3 in every second bar), snare on 2 and 4, 8th hats,
  // a clap at the end of every second bar like the terraces
  for (let k = 0; k < 16; k++) {
    if (k === 0 || k === 8 || (bar % 2 === 1 && k === 10)) drum(base + k, 'kick');
    if (k === 4 || k === 12 || (bar % 2 === 1 && k === 14)) drum(base + k, 'snare');
    if (k % 2 === 0) drum(base + k, 'hat');
  }
}

// music box / celesta: sine with a quiet third harmonic

function laterneBar(bar) {
  const base = bar * 16;
  const [root, arp] = CHORDS[bar];
  // pizzicato bass: oom-pah, root on 1 and 3, the fifth on 2 and 4, short notes
  [[0, 0], [4, 7], [8, 12], [12, 7]].forEach(([k, iv]) => note(base + k, 2, midi(root + iv), tri, 0.28, { release: 0.04 }));
  // soft chord on the off-beats ("pah")
  for (const k of [2, 6, 10, 14]) for (const n of arp.slice(0, 3)) note(base + k, 1, midi(n - 12), pulse(0.25), 0.018, { release: 0.02 });
  // music-box arpeggio: 8ths two octaves up, very quiet
  for (let k = 0; k < 8; k++) note(base + k * 2, 1, midi(arp[[0, 2, 1, 3, 2, 1, 3, 2][k]] + 12), bell, 0.05, { release: 0.04 });
  // celesta lead with a little vibrato, a triangle an octave below for warmth
  let pos = base;
  for (const [n, len] of MELODY[bar]) {
    note(pos, len, midi(n), bell, 0.2, { vibrato: 0.006, release: 0.05 });
    note(pos, len, midi(n - 12), tri, 0.06, { release: 0.05 });
    pos += len;
  }
  // light drums: kick on 1 and 3, rim on 2 and 4, hats on the off-beat 8ths
  for (let k = 0; k < 16; k++) {
    if (k === 0 || k === 8 || (bar % 4 === 3 && k === 14)) drum(base + k, 'kick');
    if (k === 4 || k === 12) drum(base + k, 'rim');
    if (k % 4 === 2) drum(base + k, 'hat');
  }
}

function kristallBar(bar) {
  const base = bar * 16;
  const [root, arp] = CHORDS[bar];
  // deep bass: root held, the fifth on beat 4
  note(base, 12, midi(root), tri, 0.26, { release: 0.2 });
  note(base + 12, 4, midi(root + 7), tri, 0.18, { release: 0.1 });
  // soft pad: the chord in the middle, two quiet triangle voices each
  for (const n of arp.slice(0, 3)) note(base, 16, midi(n - 12), tri, 0.045, { release: 0.3 });
  // rippling bell arpeggio in 8ths, an octave up
  for (let k = 0; k < 8; k++) note(base + k * 2, 2, midi(arp[[0, 1, 2, 3, 2, 1, 3, 2][k]] + 12), bell, 0.045, { release: 0.08 });
  // slow glockenspiel melody with a warm triangle underneath
  let pos = base;
  for (const [n, len] of MELODY[bar]) {
    note(pos, len, midi(n), bell, 0.19, { vibrato: 0.004, release: 0.12 });
    note(pos, len, midi(n - 12), tri, 0.05, { release: 0.12 });
    pos += len;
  }
  // only quiet hats on the off-beats, a rim at the end of every second bar
  for (let k = 2; k < 16; k += 4) drum(base + k, 'hat');
  if (bar % 2 === 1) drum(base + 14, 'rim');
}

function nordwindBar(bar) {
  const base = bar * 16;
  const [root, arp] = CHORDS[bar];
  // galloping bass: root, root, octave on every beat (8th + two 16ths)
  for (let k = 0; k < 4; k++) {
    [[0, 2, 0], [2, 1, 0], [3, 1, 12]].forEach(([o, l, iv]) => {
      note(base + k * 4 + o, l, midi(root + iv), pulse(0.5), 0.1, { release: 0.015 });
      note(base + k * 4 + o, l, midi(root + iv), tri, 0.18, { release: 0.015 });
    });
  }
  // arpeggio: 16ths up through the chord, quiet thin pulse
  for (let k = 0; k < 16; k++) note(base + k, 1, midi(arp[[0, 1, 2, 3, 2, 1, 2, 3][k % 8]] + 12), pulse(0.125), 0.04, { release: 0.01 });
  // bright lead with vibrato and an echo two 16ths later
  let pos = base;
  for (const [n, len] of MELODY[bar]) {
    note(pos, len, midi(n), pulse(0.25), 0.14, { vibrato: 0.007, release: 0.04 });
    note(pos, len, midi(n - 12), tri, 0.05, { release: 0.04 });
    if (pos + 2 < STEPS) note(pos + 2, Math.min(len, STEPS - pos - 2), midi(n + 12), pulse(0.125), 0.03, { release: 0.04 });
    pos += len;
  }
  // rock drums: kick on 1, the 'and' of 2 and 3, snare on 2 and 4, 16th hats, a fill into bar 1
  for (let k = 0; k < 16; k++) {
    if (k === 0 || k === 6 || k === 8) drum(base + k, 'kick');
    if (k === 4 || k === 12 || (bar === 7 && k >= 13)) drum(base + k, 'snare');
    else drum(base + k, 'hat');
  }
}

function eisenBar(bar) {
  const base = bar * 16;
  const [root, arp] = CHORDS[bar];
  // 16th bass with grit: root and octave in turn
  for (let k = 0; k < 16; k++) {
    const n = midi(root + (k % 4 === 3 ? 12 : 0));
    note(base + k, 1, n, pulse(0.5), 0.12, { release: 0.01 });
    note(base + k, 1, n, saw0, 0.05, { release: 0.01 });
  }
  // power-chord stabs (root, fifth, octave) on 1, the 'and' of 2 and on 4
  for (const k of [0, 6, 12]) for (const iv of [12, 19, 24]) note(base + k, 2, midi(root + iv), saw0, 0.035, { release: 0.02 });
  // a quiet high arpeggio for tension
  for (let k = 0; k < 8; k++) note(base + k * 2, 1, midi(arp[k % 4] + 12), pulse(0.125), 0.03, { release: 0.01 });
  // dark lead: saw plus a square an octave below
  let pos = base;
  for (const [n, len] of MELODY[bar]) {
    note(pos, len, midi(n), saw0, 0.09, { vibrato: 0.006, release: 0.04 });
    note(pos, len, midi(n - 12), pulse(0.5), 0.06, { release: 0.04 });
    pos += len;
  }
  // double kicks, snare on 2 and 4, 16th hats, a snare roll at the end of every fourth bar
  for (let k = 0; k < 16; k++) {
    if (k === 0 || k === 2 || k === 8 || k === 10 || k === 11) drum(base + k, 'kick');
    if (k === 4 || k === 12 || (bar % 4 === 3 && k >= 14)) drum(base + k, 'snare');
    else drum(base + k, 'hat');
  }
}

for (let bar = 0; bar < BARS; bar++) {
  if (SONG === 'nordwind') {
    nordwindBar(bar);
    continue;
  }
  if (SONG === 'eisen') {
    eisenBar(bar);
    continue;
  }
  if (SONG === 'kristall') {
    kristallBar(bar);
    continue;
  }
  if (SONG === 'laterne') {
    laterneBar(bar);
    continue;
  }
  if (SONG === 'sturm') {
    sturmBar(bar);
    continue;
  }
  if (SONG === 'bolz') {
    bolzBar(bar);
    continue;
  }
  if (SONG === 'stones') {
    stonesBar(bar);
    continue;
  }
  if (SONG === 'valley') {
    valleyBar(bar);
    continue;
  }
  if (SONG === 'neon') {
    neonBar(bar);
    continue;
  }
  const base = bar * 16;
  const [root, arp] = CHORDS[bar];
  // bass: 8th notes, every third one an octave up
  for (let k = 0; k < 8; k++) note(base + k * 2, 2, midi(root + (k % 4 === 2 ? 12 : 0)), tri, 0.32, { release: 0.02 });
  // arpeggio: 16ths through the chord, quiet thin pulse
  for (let k = 0; k < 16; k++) note(base + k, 1, midi(arp[k % 4] + 12), pulse(0.125), 0.06, { release: 0.01 });
  // lead
  let pos = base;
  for (const [n, len] of MELODY[bar]) {
    note(pos, len, midi(n), pulse(0.25), 0.16, { vibrato: 0.006 });
    pos += len;
  }
  // drums
  for (let k = 0; k < 16; k++) {
    if (k === 0 || k === 8 || k === 11) drum(base + k, 'kick');
    if (k === 4 || k === 12) drum(base + k, 'snare');
    if (k % 2 === 0) drum(base + k, 'hat');
  }
}

const out = process.argv[2];
if (!out) {
  console.error('Aufruf: node tools/gen-assets/music.js <out.wav> [catcher|valley|neon|stones|bolz|sturm|laterne|kristall|nordwind|eisen]');
  process.exit(1);
}
const data = render();
fs.writeFileSync(out, data);
console.log(`${out}: ${((data.length - 44) / 2 / 22050).toFixed(1)} s`);
