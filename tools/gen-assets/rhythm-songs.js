// Songs and note charts of the rhythm game template PULSAR. Music and charts come from the same score,
// so every note on the highway sits exactly on a sound of the song.
//   node tools/gen-assets/rhythm-songs.js <template-dir> [--wav] [--ffmpeg <path>]
//   node tools/gen-assets/rhythm-songs.js --check          (only print the charts' statistics)
// Writes <dir>/assets/song1..3.ogg and takt.ogg (with --wav: .wav) and <dir>/src/charts.h.
// OGG needs ffmpeg (--ffmpeg, the environment variable FFMPEG or ffmpeg in PATH); the IDE turns the
// files into XA when building.
//
// A song is a list of sections. Each section has chords (one per bar), an optional melody (per bar a
// list of [MIDI note or null for a rest, length in 16th notes]), a drum style and for each difficulty
// the part the notes are taken from:
//   melody  the tune (lanes follow its pitch: higher = further right, long notes become holds)
//   bass    the bass line          beat  kick and snare          kick  only the kick
//   roll    the snare roll of a build-up                          null  no notes
//   melody+beat  the tune, kick and snare fill its gaps (for SCHWER)
'use strict';
const fs = require('fs');
const path = require('path');
const { spawnSync } = require('child_process');
const { midi, pulse, tri, saw0, bell, createSynth } = require('./synth');

// ---- the songs --------------------------------------------------------------------------------------
const _ = null; // rest

// 1: calm and spacey, A minor, bell lead over pads
const KONTAKT = {
  id: 'song1', name: 'ERSTER KONTAKT', info: 'RUHIG, GLOCKEN UND FLAECHEN', bpm: 104, style: 'kontakt',
  chords: {
    Am: [45, [57, 60, 64, 69]], F: [41, [53, 57, 60, 65]], C: [48, [55, 60, 64, 67]], G: [43, [55, 59, 62, 67]],
    Em: [40, [55, 59, 64, 67]], E: [40, [56, 59, 64, 68]], Dm: [38, [57, 62, 65, 69]],
  },
  sections: [
    { chords: ['Am', 'F'], drums: 'soft', mood: 0, chart: [null, null, null] },
    { chords: ['Am', 'F', 'C', 'G', 'Am', 'F', 'C', 'G'], drums: 'beat', mood: 1, chart: ['melody', 'melody', 'melody+beat'],
      melody: [
        [[76, 4], [74, 2], [72, 2], [71, 4], [69, 4]],
        [[72, 6], [69, 2], [72, 4], [74, 4]],
        [[76, 4], [79, 4], [76, 2], [74, 2], [72, 4]],
        [[74, 8], [71, 4], [67, 4]],
        [[76, 4], [74, 2], [72, 2], [71, 4], [69, 4]],
        [[72, 6], [69, 2], [72, 2], [74, 2], [76, 4]],
        [[79, 4], [76, 4], [74, 4], [72, 4]],
        [[71, 12], [_, 4]],
      ] },
    { chords: ['F', 'G', 'Am', 'Am', 'F', 'G', 'C', 'E'], drums: 'full', mood: 2, chart: ['melody', 'melody', 'melody+beat'],
      melody: [
        [[81, 4], [79, 4], [77, 4], [76, 4]],
        [[74, 6], [76, 2], [79, 8]],
        [[76, 4], [72, 4], [74, 4], [76, 4]],
        [[69, 12], [_, 4]],
        [[81, 4], [79, 4], [77, 4], [76, 4]],
        [[74, 6], [76, 2], [79, 4], [83, 4]],
        [[84, 8], [83, 4], [79, 4]],
        [[80, 12], [_, 4]],
      ] },
    { chords: ['Dm', 'Am', 'F', 'E'], drums: 'soft', mood: 0, chart: ['melody', 'melody', 'melody'],
      melody: [
        [[77, 8], [76, 8]],
        [[72, 8], [76, 8]],
        [[77, 4], [76, 4], [74, 4], [72, 4]],
        [[71, 16]],
      ] },
    { ref: 2 },
    { chords: ['Am', 'Am'], drums: 'end', mood: 1, chart: ['melody', 'melody', 'melody'],
      melody: [[[69, 12], [_, 4]], [[_, 16]]] },
  ],
};

// 2: funky, D dorian, syncopated bass and riffs
const DOPPEL = {
  id: 'song2', name: 'DOPPELSTERN', info: 'FUNKIG, VIELE SYNKOPEN', bpm: 118, style: 'doppel',
  chords: {
    Dm7: [38, [62, 65, 69, 72]], G7: [43, [59, 62, 65, 69]], Bb: [46, [58, 62, 65, 69]], Am7: [45, [60, 64, 67, 72]],
    Gm7: [43, [58, 62, 65, 70]], A7: [45, [61, 64, 67, 73]],
  },
  sections: [
    { chords: ['Dm7', 'G7'], drums: 'funk', mood: 0, chart: [null, null, null] },
    { chords: ['Dm7', 'G7', 'Dm7', 'G7', 'Dm7', 'G7', 'Dm7', 'G7'], drums: 'funk', mood: 1, chart: ['beat', 'melody', 'melody'],
      melody: [
        [[74, 2], [_, 1], [77, 1], [_, 2], [74, 2], [72, 2], [74, 2], [_, 2], [69, 2]],
        [[71, 3], [72, 1], [74, 4], [_, 2], [77, 2], [76, 2], [74, 2]],
        [[74, 2], [_, 1], [77, 1], [_, 2], [79, 2], [81, 4], [79, 2], [77, 2]],
        [[76, 2], [74, 2], [72, 2], [71, 2], [74, 6], [_, 2]],
        [[74, 2], [_, 1], [77, 1], [_, 2], [74, 2], [72, 2], [74, 2], [_, 2], [69, 2]],
        [[71, 3], [72, 1], [74, 4], [_, 2], [77, 2], [76, 2], [74, 2]],
        [[74, 2], [_, 1], [77, 1], [_, 2], [79, 2], [81, 4], [79, 2], [77, 2]],
        [[76, 2], [77, 2], [79, 2], [81, 2], [84, 4], [81, 4]],
      ] },
    { chords: ['Bb', 'Am7', 'Gm7', 'A7', 'Bb', 'Am7', 'Gm7', 'A7'], drums: 'funkfull', mood: 2, chart: ['melody', 'melody', 'melody'],
      melody: [
        [[81, 4], [_, 2], [79, 2], [77, 4], [74, 4]],
        [[76, 2], [_, 2], [76, 2], [77, 2], [79, 8]],
        [[77, 4], [_, 2], [74, 2], [70, 4], [74, 4]],
        [[73, 8], [76, 4], [79, 4]],
        [[81, 4], [_, 2], [79, 2], [77, 4], [74, 4]],
        [[76, 2], [_, 2], [76, 2], [77, 2], [79, 4], [81, 4]],
        [[82, 4], [81, 4], [79, 4], [77, 4]],
        [[76, 12], [_, 4]],
      ] },
    { chords: ['Dm7', 'Dm7', 'Dm7', 'Dm7'], drums: 'break', mood: 0, chart: ['kick', 'bass', 'bass'] },
    { ref: 2 },
    { chords: ['Dm7', 'Dm7'], drums: 'end', mood: 1, chart: ['melody', 'melody', 'melody'],
      melody: [[[74, 2], [_, 2], [77, 2], [_, 2], [81, 8]], [[_, 16]]] },
  ],
};

// 3: trance, B minor, driving and fast
const NOVA = {
  id: 'song3', name: 'SUPERNOVA', info: 'SCHNELL, TRANCE MIT AUFBAU', bpm: 148, style: 'nova',
  chords: {
    Bm: [35, [59, 62, 66, 71]], G: [43, [59, 62, 67, 71]], D: [38, [62, 66, 69, 74]], A: [45, [61, 64, 69, 73]],
    Em: [40, [64, 67, 71, 76]],
  },
  sections: [
    { chords: ['Bm', 'G', 'D', 'A'], drums: 'four', mood: 0, chart: ['kick', 'kick', 'kick'], introKicks: true },
    { chords: ['Bm', 'G', 'D', 'A', 'Bm', 'G', 'D', 'A'], drums: 'four', mood: 1, chart: ['kick', 'melody', 'melody'],
      melody: [
        [[78, 2], [74, 2], [71, 2], [74, 2], [78, 2], [81, 2], [78, 2], [74, 2]],
        [[79, 2], [74, 2], [71, 2], [74, 2], [79, 2], [83, 2], [79, 2], [74, 2]],
        [[78, 2], [74, 2], [69, 2], [74, 2], [78, 2], [81, 2], [86, 4]],
        [[85, 4], [81, 4], [76, 4], [73, 4]],
        [[78, 2], [74, 2], [71, 2], [74, 2], [78, 2], [81, 2], [78, 2], [74, 2]],
        [[79, 2], [74, 2], [71, 2], [74, 2], [79, 2], [83, 2], [79, 2], [74, 2]],
        [[78, 2], [81, 2], [86, 2], [81, 2], [78, 2], [74, 2], [78, 4]],
        [[76, 8], [73, 4], [69, 4]],
      ] },
    { chords: ['Em', 'G', 'A', 'A'], drums: 'build', mood: 1, chart: ['roll', 'roll', 'roll'] },
    { chords: ['Bm', 'G', 'D', 'A', 'Bm', 'G', 'D', 'A'], drums: 'drop', mood: 2, chart: ['melody', 'melody', 'melody'],
      melody: [
        [[83, 6], [81, 2], [78, 8]],
        [[79, 6], [78, 2], [74, 8]],
        [[78, 4], [81, 4], [86, 4], [85, 4]],
        [[85, 12], [81, 4]],
        [[83, 6], [81, 2], [78, 8]],
        [[79, 6], [81, 2], [83, 8]],
        [[86, 4], [85, 4], [83, 4], [81, 4]],
        [[81, 8], [85, 8]],
      ] },
    { ref: 1, bars: 4 },
    { ref: 3 },
    { chords: ['Bm', 'Bm'], drums: 'end', mood: 1, chart: ['melody', 'melody', 'melody'],
      melody: [[[83, 16]], [[_, 16]]] },
  ],
};

const SONGS = [KONTAKT, DOPPEL, NOVA];

// ---- rendering --------------------------------------------------------------------------------------
/** Expands { ref } sections; every section gets its start step and its index. */
function layout(song) {
  const out = [];
  let step = 0;
  for (const sec of song.sections) {
    let s = sec;
    if (sec.ref !== undefined) {
      const src = song.sections[sec.ref];
      s = { ...src };
      if (sec.bars) {
        s.chords = src.chords.slice(0, sec.bars);
        if (src.melody) s.melody = src.melody.slice(0, sec.bars);
      }
    }
    out.push({ ...s, start: step, index: out.length });
    step += s.chords.length * 16;
  }
  return { sections: out, steps: step };
}

/** Renders one song; returns the WAV and the events (melody, bass, kick, snare, roll) for the charts. */
function render(song) {
  const { sections, steps } = layout(song);
  const { note, drum, render: toWav } = createSynth({ bpm: song.bpm, steps, seed: 777 });
  const events = [];
  const ev = (step, kind, pitch, len, sec) => events.push({ step, kind, pitch, len, sec });

  function lead(pos, len, n, mood) {
    if (song.style === 'kontakt') {
      note(pos, len, midi(n), bell, 0.2, { vibrato: 0.004, release: 0.08 });
      if (pos + 3 < steps) note(pos + 3, Math.min(len, steps - pos - 3), midi(n), bell, 0.06, { release: 0.08 }); // echo
    } else if (song.style === 'doppel') {
      note(pos, len, midi(n), pulse(0.25), 0.13, { vibrato: 0.006, release: 0.03 });
      note(pos, len, midi(n - 12), tri, 0.06, { release: 0.03 });
    } else {
      // supersaw: three detuned saws plus a square an octave down
      for (const d of [0.994, 1, 1.006]) note(pos, len, midi(n) * d, saw0, mood === 2 ? 0.055 : 0.045, { vibrato: 0.004, release: 0.04 });
      note(pos, len, midi(n - 12), pulse(0.5), 0.04, { release: 0.04 });
    }
  }

  function drums(base, sec, b, endBar) {
    const style = sec.drums;
    if (b === 0 && (style === 'full' || style === 'funkfull' || style === 'drop')) drum(base, 'crash');
    if (endBar) {
      drum(base, 'kick');
      drum(base, 'crash');
      ev(base, 'kick', 0, 1, sec.index);
      return;
    }
    for (let k = 0; k < 16; k++) {
      const s = base + k;
      let kick = false;
      let snare = false;
      if (style === 'soft' || style === 'end') kick = k === 0;
      else if (style === 'beat') { kick = k === 0 || k === 8; snare = k === 4 || k === 12; }
      else if (style === 'full') { kick = k === 0 || k === 6 || k === 8; snare = k === 4 || k === 12; }
      else if (style === 'funk' || style === 'funkfull' || style === 'break') { kick = k === 0 || k === 7 || k === 10; snare = k === 4 || k === 12; }
      else if (style === 'four' || style === 'drop') { kick = k % 4 === 0 && !(sec.introKicks && b < 2); snare = (k === 4 || k === 12) && !(sec.introKicks && b < 2); }
      else if (style === 'build') {
        kick = k % 4 === 0;
        if (k % [4, 2, 1, 1][b] === 0) {   // the snare roll gets faster bar by bar
          drum(s, 'snare');
          ev(s, 'roll', 0, 1, sec.index);
        }
      }
      if (kick) {
        drum(s, 'kick');
        ev(s, 'kick', 0, 1, sec.index);
      }
      if (snare) {
        drum(s, song.style === 'doppel' ? 'snare' : 'clap');
        ev(s, 'snare', 0, 1, sec.index);
      }
      if (style === 'soft' || style === 'beat' || style === 'end') { if (k % 2 === 0) drum(s, 'hat'); }
      else if (style === 'break') { if (k % 2 === 1) drum(s, 'hat'); }
      else drum(s, 'hat');
      if ((style === 'funk' || style === 'funkfull' || style === 'break') && (k === 3 || k === 9 || k === 15)) drum(s, 'rim'); // ghost notes
    }
  }

  function kontaktBar(base, root, arp, sec, b, endBar) {
    // soft pad: the chord with a slow attack, a slightly detuned pair
    for (const k of [0, 1, 2]) {
      note(base, 16, midi(arp[k]), tri, 0.04, { attack: 0.35, release: 0.3 });
      note(base, 16, midi(arp[k]) * 1.004, tri, 0.025, { attack: 0.35, release: 0.3 });
    }
    if (endBar) note(base, 12, midi(root), tri, 0.24, { release: 0.3 });
    else {
      // pulsing 8th bass, bell arpeggio in quiet 16ths
      for (let k = 0; k < 8; k++) note(base + k * 2, 2, midi(root + (k % 4 === 3 ? 12 : 0)), tri, 0.22, { release: 0.03 });
      for (let k = 0; k < 16; k++) note(base + k, 1, midi(arp[[0, 1, 2, 3, 2, 1, 2, 3][k % 8]] + 12), bell, 0.03, { release: 0.03 });
    }
    drums(base, sec, b, endBar);
  }

  function doppelBar(base, root, arp, sec, b, endBar) {
    // funk bass: root, ghost, octave pop and so on
    const bass = endBar ? [[0, 4, 0]] : [[0, 2, 0], [3, 1, 0], [4, 1, 12], [6, 1, 0], [7, 1, 7], [10, 2, 0], [12, 1, 12], [14, 1, 10]];
    for (const [o, l, iv] of bass) {
      note(base + o, l, midi(root + iv), pulse(0.5), 0.1, { release: 0.015 });
      note(base + o, l, midi(root + iv), tri, 0.18, { release: 0.015 });
      ev(base + o, 'bass', root + iv, l, sec.index);
    }
    // clavinet-like stabs on the off-beats
    if (!endBar && sec.drums !== 'break') for (const k of [2, 6, 10, 14]) for (const n of arp.slice(0, 3)) note(base + k, 1, midi(n), pulse(0.125), 0.028, { release: 0.01 });
    drums(base, sec, b, endBar);
  }

  function novaBar(base, root, arp, sec, b, endBar) {
    const drop = sec.drums === 'drop';
    if (!endBar) {
      // off-beat bass (classic trance) and a 16th arpeggio
      for (const k of [2, 6, 10, 14]) {
        note(base + k, 2, midi(root + 12), pulse(0.5), 0.09, { release: 0.01 });
        note(base + k, 2, midi(root + 12), saw0, 0.06, { release: 0.01 });
      }
      for (let k = 0; k < 16; k++) note(base + k, 1, midi(arp[[0, 1, 2, 3, 2, 3, 1, 2][k % 8]] + 12), pulse(0.125), drop ? 0.035 : 0.03, { release: 0.01 });
    } else note(base, 16, midi(root + 12), tri, 0.25, { release: 0.4 });
    if (drop || endBar) for (const n of arp.slice(0, 3)) note(base, 16, midi(n), saw0, 0.018, { attack: 0.1, release: 0.2 }); // saw pad
    drums(base, sec, b, endBar);
  }

  for (const sec of sections) {
    sec.chords.forEach((name, b) => {
      const [root, arp] = song.chords[name];
      const base = sec.start + b * 16;
      const endBar = sec.drums === 'end' && b === sec.chords.length - 1;
      ({ kontakt: kontaktBar, doppel: doppelBar, nova: novaBar })[song.style](base, root, arp, sec, b, endBar);
      if (!sec.melody) return;
      let pos = base;
      for (const [n, len] of sec.melody[b]) {
        if (n !== null) {
          lead(pos, len, n, sec.mood);
          ev(pos, 'melody', n, len, sec.index);
        }
        pos += len;
      }
    });
  }
  return { wav: toWav(), events, sections, steps };
}

/** The click track for measuring the delay: 120 BPM, a click on every beat, beat 1 higher. */
function renderTakt() {
  const { note, drum, render: toWav } = createSynth({ bpm: 120, steps: 128, seed: 99 });
  for (let k = 0; k < 32; k++) {
    note(k * 4, 1, midi(k % 4 === 0 ? 88 : 83), bell, 0.5, { release: 0.02 });
    drum(k * 4, 'rim');
    drum(k * 4, 'kick');
  }
  return toWav();
}

// ---- charts -----------------------------------------------------------------------------------------
const DIFF = ['LEICHT', 'NORMAL', 'SCHWER'];
const RULES = [
  { grid: 2, gap: 4, hold: 8, cut: 4 },   // LEICHT: at most one note per beat, holds from half notes on
  { grid: 1, gap: 2, hold: 6, cut: 2 },   // NORMAL: at most 8ths
  { grid: 1, gap: 1, hold: 6, cut: 2 },   // SCHWER: everything, plus doubles in the refrains
];
const HOLD_MIN = 4;   // shorter holds are just fiddly


function chart(r, d) {
  const R = RULES[d];
  const notes = [];
  const busy = [-1, -1, -1, -1];      // last step a hold occupies, per lane
  let holdEnd = -1;
  for (const sec of r.sections) {
    const src = sec.chart[d];
    if (!src) continue;
    const fill = src === 'melody+beat';
    const main = fill ? 'melody' : src;
    const kinds = main === 'beat' ? ['kick', 'snare'] : [main];
    let evs = r.events.filter((e) => e.sec === sec.index && kinds.includes(e.kind));
    if (fill) {
      // kick and snare where the tune leaves room: in its rests and while a long note is held
      const mel = evs.slice();
      const drums = r.events.filter((e) => e.sec === sec.index && (e.kind === 'kick' || e.kind === 'snare'));
      for (const e of drums) if (!mel.some((m) => Math.abs(m.step - e.step) < 2 || (e.step > m.step && e.step < m.step + m.len && m.len < R.hold))) evs.push(e);
    }
    evs.sort((a, b) => a.step - b.step);
    const pitched = main === 'melody' || main === 'bass';
    const secEnd = sec.start + sec.chords.length * 16;
    const tones = evs.filter((e) => e.kind === 'melody' || e.kind === 'bass');
    const lo = Math.min(...tones.map((e) => e.pitch));
    const hi = Math.max(...tones.map((e) => e.pitch));
    let prev = null;
    let k = 0;
    for (const e of evs) {
      if (e.step % R.grid) continue;
      const last = notes[notes.length - 1];
      if (last && e.step - last.step < R.gap) continue;
      // SCHWER: the roll of a build-up in 8ths, only its last half bar in 16ths
      if (main === 'roll' && last && secEnd - e.step > 8 && e.step - last.step < 2) continue;
      if (d === 0 && e.step <= holdEnd) continue;            // LEICHT: nothing while a hold runs
      let lane;
      if (e.kind === 'kick' || e.kind === 'snare') {
        lane = fill ? (prev ? (prev.lane < 2 ? 3 - (k % 2) : k % 2) : 1) : e.kind === 'kick' ? [0, 1][k % 2] : [3, 2][k % 2];
        if (main !== 'beat' && !fill) lane = [1, 2][k % 2];
      } else if (pitched) {
        lane = hi > lo ? Math.round(((e.pitch - lo) / (hi - lo)) * 3) : 1;
        if (prev && e.pitch !== prev.pitch && lane === prev.lane) lane = Math.max(0, Math.min(3, lane + Math.sign(e.pitch - prev.pitch)));
      } else lane = d === 2 ? [0, 1, 2, 3, 2, 1][k % 6] : [1, 2][k % 2];   // roll
      if (busy[lane] >= e.step) {                           // lane still held: take the nearest free one
        const free = [lane - 1, lane + 1, lane - 2, lane + 2, lane - 3, lane + 3].filter((l) => l >= 0 && l < 4 && busy[l] < e.step);
        if (!free.length) continue;
        lane = free[0];
      }
      let len = 0;
      if (pitched && e.kind !== 'kick' && e.kind !== 'snare' && e.len >= R.hold && e.len - R.cut >= HOLD_MIN) len = e.len - R.cut;
      const n = { step: e.step, lane, len };
      notes.push(n);
      if (len) {
        busy[lane] = e.step + len;
        holdEnd = Math.max(holdEnd, e.step + len);
      }
      // SCHWER: a second note on the first beat of every refrain bar
      if (d === 2 && sec.mood === 2 && e.step % 16 === 0 && busy[3 - lane] < e.step && 3 - lane !== lane) notes.push({ step: e.step, lane: 3 - lane, len: 0 });
      if (e.kind === 'melody' || e.kind === 'bass' || !pitched) prev = { pitch: e.pitch, lane };
      k++;
    }
  }
  return notes.sort((a, b) => a.step - b.step || a.lane - b.lane);
}

function stats(song, notes) {
  const ms = (s) => (s * 15000) / song.bpm;
  const secs = (ms(notes[notes.length - 1].step) - ms(notes[0].step)) / 1000;
  let peak = 0;   // most notes within 2 seconds
  for (let i = 0, j = 0; i < notes.length; i++) {
    while (ms(notes[i].step) - ms(notes[j].step) > 2000) j++;
    peak = Math.max(peak, i - j + 1);
  }
  const nps = notes.length / secs;
  const level = Math.max(1, Math.min(10, Math.round(nps * 1.4 + peak * 0.25 - 0.5)));
  return { count: notes.length, holds: notes.filter((n) => n.len).length, nps, peak, level };
}

// ---- output -----------------------------------------------------------------------------------------
function header(results) {
  const lines = [];
  lines.push(`/* charts.h - Lieder und Noten von PULSAR.
 * Erzeugt von tools/gen-assets/rhythm-songs.js aus derselben Partitur wie die Musik: jede Note liegt
 * genau auf einem Ton des Liedes. Von Hand aendern geht auch (dann passt sie nur nicht mehr zum Ton).
 *
 * Eine Note: step = Zeitpunkt in 16tel-Noten ab dem Liedanfang (Millisekunden = step * 15000 / bpm),
 * lane = Spur 0..3 (links nach rechts), len = 0 tippen, sonst so viele 16tel halten.
 * mood: Stimmung pro Takt (0 ruhig, 1 normal, 2 Refrain), der Hintergrund richtet sich danach.
 */
#ifndef CHARTS_H
#define CHARTS_H

#define SONGS 3
#define LANES 4

typedef struct { short step; u_char lane, len; } Note;
typedef struct {
    const char   *name, *info;
    short         bpm, steps;      /* Tempo in Schlaegen pro Minute, Laenge in 16teln         */
    const u_char *mood;            /* pro Takt                                                */
    const Note   *notes[3];        /* LEICHT, NORMAL, SCHWER                                  */
    short         count[3];
    u_char        level[3];        /* Schwierigkeit 1..10                                     */
} Song;
`);
  results.forEach(({ song, r, charts }, i) => {
    const mood = [];
    for (const s of r.sections) for (let b = 0; b < s.chords.length; b++) mood.push(s.mood);
    lines.push(`/* ---- ${i + 1}: ${song.name}, ${song.bpm} BPM, ${(r.steps * 15 / song.bpm).toFixed(1)} s */`);
    lines.push(`static const u_char mood${i + 1}[] = { ${mood.join(', ')} };`);
    charts.forEach((c, d) => {
      lines.push(`static const Note song${i + 1}_${d}[] = {   /* ${DIFF[d]}: ${c.st.count} Noten, ${c.st.holds} zum Halten */`);
      for (let j = 0; j < c.notes.length; j += 6) lines.push('    ' + c.notes.slice(j, j + 6).map((n) => `{ ${n.step}, ${n.lane}, ${n.len} }`).join(', ') + ',');
      lines.push('};');
    });
  });
  lines.push('');
  lines.push('static const Song songs[SONGS] = {');
  results.forEach(({ song, r, charts }, i) => {
    lines.push(`    { "${song.name}", "${song.info}", ${song.bpm}, ${r.steps}, mood${i + 1},`);
    lines.push(`      { song${i + 1}_0, song${i + 1}_1, song${i + 1}_2 }, { ${charts.map((c) => c.st.count).join(', ')} }, { ${charts.map((c) => c.st.level).join(', ')} } },`);
  });
  lines.push('};');
  lines.push('');
  lines.push('#endif');
  return lines.join('\n') + '\n';
}

function encode(wavBuf, out, ffmpeg) {
  if (out.endsWith('.wav')) return fs.writeFileSync(out, wavBuf);
  const res = spawnSync(ffmpeg, ['-y', '-loglevel', 'error', '-f', 'wav', '-i', 'pipe:0', '-c:a', 'libvorbis', '-q:a', '4', out], { input: wavBuf });
  if (res.status !== 0) throw new Error('ffmpeg ist fehlgeschlagen' + (res.error ? ': ' + res.error.message : ': ' + res.stderr));
}

function main() {
  const args = process.argv.slice(2);
  const check = args.includes('--check');
  const fi = args.indexOf('--ffmpeg');
  const ffmpeg = fi >= 0 ? args[fi + 1] : process.env.FFMPEG || 'ffmpeg';
  const dir = args.find((a, i) => !a.startsWith('--') && args[i - 1] !== '--ffmpeg');
  if (!check && !dir) {
    console.error('Aufruf: node tools/gen-assets/rhythm-songs.js <vorlagen-ordner> [--wav] [--ffmpeg <pfad>]   oder   --check');
    process.exit(1);
  }
  const ext = args.includes('--wav') ? '.wav' : '.ogg';
  const results = SONGS.map((song) => {
    const r = render(song);
    const charts = [0, 1, 2].map((d) => {
      const notes = chart(r, d);
      return { notes, st: stats(song, notes) };
    });
    console.log(`${song.name}: ${(r.steps * 15 / song.bpm).toFixed(1)} s, ` +
      charts.map((c, d) => `${DIFF[d]} ${c.st.count} Noten (${c.st.holds} halten, ${c.st.nps.toFixed(2)}/s, Spitze ${c.st.peak} in 2 s, Stufe ${c.st.level})`).join('; '));
    return { song, r, charts };
  });
  if (check) return;
  fs.mkdirSync(path.join(dir, 'assets'), { recursive: true });
  fs.mkdirSync(path.join(dir, 'src'), { recursive: true });
  results.forEach(({ song, r }) => encode(r.wav, path.join(dir, 'assets', song.id + ext), ffmpeg));
  encode(renderTakt(), path.join(dir, 'assets', 'takt' + ext), ffmpeg);
  fs.writeFileSync(path.join(dir, 'src', 'charts.h'), header(results));
  console.log(`assets/song1..3${ext}, assets/takt${ext} und src/charts.h geschrieben`);
}

if (require.main === module) main();
module.exports = { SONGS, layout, render, chart };
