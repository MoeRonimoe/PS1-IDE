'use strict';
// MIDI (.mid, format 0 and 1) -> song for ps1lib seq (.sng).
//
// The song is a compact stream of events in milliseconds, tempo changes are already applied.
// Loop points come from markers or texts "loopStart" / "loopEnd" (also "loop start", "[" and
// "]") or controller 111 (loop start); without them the whole song loops. At the loop start
// the song repeats the state of every channel, so a jump back sounds the same as the first
// pass. Every beat of the time signature becomes a beat event (for music-synced game play),
// other markers become numbered marks.
//
// Layout (little endian): 'SNG1', u16 flags (1 = loop markers), u16 marks, u32 offset of the
// events, u32 loop offset (relative to the events), u32 loop start ms, u32 loop end ms, u32
// length ms, u16 tempo in BPM at the start, u16 beats per bar at the start; then the events:
// a variable-length delta in ms (7 bits per byte, high bit = more) and a status byte:
//   0x0c key           note off           0x5c pan            pan (0..127)
//   0x1c key vel       note on            0x6c on             sustain pedal (0/1)
//   0x2c bank program  instrument         0x7c lo hi          pitch bend in cents (s16)
//   0x3c vol           volume (CC 7)      0x8c                all notes of the channel off
//   0x4c expr          expression (CC 11)
//   0xf0 beat beats    beat in the bar (0 = first), beats per bar
//   0xf1 id            mark               0xf2  loop start    0xf3  loop end    0xff  end
// (c = channel 0..15; channel 10 plays drums, bank 128)
const { tr } = require('../i18n');

const EV = { OFF: 0x00, ON: 0x10, PROGRAM: 0x20, VOLUME: 0x30, EXPR: 0x40, PAN: 0x50, SUSTAIN: 0x60, BEND: 0x70, ALLOFF: 0x80, BEAT: 0xf0, MARK: 0xf1, LOOPSTART: 0xf2, LOOPEND: 0xf3, END: 0xff };

function readVar(buf, o, end) {
  let v = 0, b;
  do {
    if (o >= end) throw new Error(tr('MIDI-Datei beschädigt (Spur endet mitten in einem Ereignis).'));
    b = buf[o++];
    v = v * 128 + (b & 127);
  } while (b & 128);
  return [v, o];
}

/** Parse a standard MIDI file: { format, ppq, events } with events of all tracks by tick. */
function parseMidi(buf) {
  if (buf.length < 14 || buf.toString('latin1', 0, 4) !== 'MThd') throw new Error(tr('Keine MIDI-Datei (MThd fehlt).'));
  const hlen = buf.readUInt32BE(4);
  const format = buf.readUInt16BE(8);
  const ntrks = buf.readUInt16BE(10);
  const division = buf.readUInt16BE(12);
  if (division & 0x8000) throw new Error(tr('MIDI-Dateien mit SMPTE-Zeit werden nicht unterstützt.'));
  const events = [];
  let o = 8 + hlen, seq = 0;
  for (let t = 0; t < ntrks && o + 8 <= buf.length; t++) {
    const id = buf.toString('latin1', o, o + 4);
    const len = buf.readUInt32BE(o + 4);
    const start = o + 8, end = Math.min(buf.length, start + len);
    o = start + len;
    if (id !== 'MTrk') { t--; continue; }
    let p = start, tick = 0, status = 0;
    while (p < end) {
      let d;
      [d, p] = readVar(buf, p, end);
      tick += d;
      let b = buf[p];
      if (b & 0x80) { status = b; p++; } else if (status < 0x80 || status >= 0xf0) throw new Error(tr('MIDI-Datei beschädigt (Daten ohne Status).'));
      const s = b & 0x80 ? b : status;
      if (s === 0xff) {
        const type = buf[p++];
        let n;
        [n, p] = readVar(buf, p, end);
        events.push({ tick, track: t, seq: seq++, meta: type, data: buf.subarray(p, p + n) });
        p += n;
        status = 0;
        if (type === 0x2f) break;
      } else if (s === 0xf0 || s === 0xf7) {
        let n;
        [n, p] = readVar(buf, p, end);
        p += n;
        status = 0;
      } else {
        const type = s & 0xf0, ch = s & 15;
        const a = buf[p++] & 127;
        const two = type !== 0xc0 && type !== 0xd0;
        const bb = two ? buf[p++] & 127 : 0;
        events.push({ tick, track: t, seq: seq++, type, ch, a, b: bb });
      }
    }
  }
  // same tick: note offs first, note ons last (a repeated note is not cut by its own end)
  const prio = (e) => (e.meta !== undefined ? 1 : e.type === 0x80 || (e.type === 0x90 && e.b === 0) ? 0 : e.type === 0x90 ? 3 : 2);
  events.sort((x, y) => x.tick - y.tick || prio(x) - prio(y) || x.seq - y.seq);
  return { format, ppq: division || 96, events };
}

const LOOP_START = /^\s*(loop[\s_-]*start|loopstart|\[)\s*$/i;
const LOOP_END = /^\s*(loop[\s_-]*end|loopend|\])\s*$/i;

function writeVar(out, v) {
  const bytes = [v & 127];
  v = Math.floor(v / 128);
  while (v > 0) { bytes.unshift((v & 127) | 128); v = Math.floor(v / 128); }
  out.push(...bytes);
}

/**
 * Analyze and convert. Returns { buffer, info } with info = { lengthMs, loopStartMs, loopEndMs,
 * loopMarkers, bpm, beatsPerBar, maxNotes, channels, marks: [names], used: Map('bank:program' ->
 * Set(key * 128 + vel)), warnings }.
 */
function buildSong(buf) {
  const midi = parseMidi(buf);
  const warnings = [];
  // tempo map and time signatures -> ms
  let tempo = 500000, lastTick = 0, lastMs = 0;
  const msOf = (tick) => lastMs + ((tick - lastTick) * tempo) / midi.ppq / 1000;
  const sigs = [{ tick: 0, num: 4, den: 4 }];
  let firstTempo = null;
  for (const e of midi.events) e.ms = 0;
  for (const e of midi.events) {
    e.ms = msOf(e.tick);
    if (e.meta === 0x51 && e.data.length >= 3) {
      lastMs = e.ms;
      lastTick = e.tick;
      tempo = (e.data[0] << 16) | (e.data[1] << 8) | e.data[2] || 500000;
      if (firstTempo === null && e.tick === 0) firstTempo = tempo;
    }
    if (e.meta === 0x58 && e.data.length >= 2) {
      const sig = { tick: e.tick, num: e.data[0] || 4, den: 1 << e.data[1] };
      if (sig.tick === 0) sigs[0] = sig;
      else sigs.push(sig);
    }
  }
  // channel state while walking through the song
  const ch = [];
  for (let c = 0; c < 16; c++) ch.push({ bank: c === 9 ? 128 : 0, bankMsb: 0, program: 0, volume: 100, expr: 127, pan: 64, sustain: 0, bend: 0, bendRange: 200, rpn: [127, 127], used: false, notes: new Set() });
  const out = [];     // [ms, bytes, order]
  const used = new Map();
  const marks = [];
  let loopStartMs = null, loopEndMs = null, endMs = 0, order = 0, sounding = 0, maxNotes = 0;
  const emit = (ms, bytes) => out.push({ ms: Math.round(ms), bytes, order: order++ });
  const noteKey = (c) => `${ch[c].bank}:${ch[c].program}`;
  let snapshot = null; // channel state at the loop start
  const takeSnapshot = () => ch.map((s) => ({ ...s, notes: null }));
  for (const e of midi.events) {
    const ms = e.ms;
    if (e.meta !== undefined) {
      const text = e.data ? e.data.toString('latin1') : '';
      if (e.meta === 0x2f) { endMs = Math.max(endMs, ms); continue; }
      if (e.meta === 0x06 || e.meta === 0x01) {
        if (LOOP_START.test(text)) { if (loopStartMs === null) { loopStartMs = Math.round(ms); snapshot = takeSnapshot(); } continue; }
        if (LOOP_END.test(text)) { if (loopEndMs === null) loopEndMs = Math.round(ms); continue; }
        if (e.meta === 0x06 && text.trim()) {
          // the same name again gets the same number (e.g. a bell that strikes every four bars)
          let id = marks.indexOf(text.trim());
          if (id < 0 && marks.length < 255) { id = marks.length; marks.push(text.trim()); }
          if (id >= 0) emit(ms, [EV.MARK, id]);
        }
      }
      continue;
    }
    const c = e.ch, s = ch[c];
    endMs = Math.max(endMs, ms);
    switch (e.type) {
      case 0x90:
        if (e.b > 0) {
          s.used = true;
          const k = noteKey(c);
          if (!used.has(k)) used.set(k, new Set());
          used.get(k).add(e.a * 128 + e.b);
          if (!s.notes.has(e.a)) { s.notes.add(e.a); sounding++; maxNotes = Math.max(maxNotes, sounding); }
          emit(ms, [EV.ON | c, e.a, e.b]);
          break;
        }
      // fall through: note on with velocity 0 = note off
      case 0x80:
        if (s.notes.delete(e.a)) sounding--;
        emit(ms, [EV.OFF | c, e.a]);
        break;
      case 0xc0:
        s.program = e.a;
        s.bank = c === 9 ? 128 : Math.min(127, s.bankMsb);
        emit(ms, [EV.PROGRAM | c, s.bank, s.program]);
        break;
      case 0xe0: {
        const v = e.a | (e.b << 7);
        const cents = Math.round(((v - 8192) / 8192) * s.bendRange);
        if (cents !== s.bend) { s.bend = cents; emit(ms, [EV.BEND | c, cents & 255, (cents >> 8) & 255]); }
        break;
      }
      case 0xb0:
        switch (e.a) {
          case 0: s.bankMsb = e.b; break;
          case 7: s.volume = e.b; emit(ms, [EV.VOLUME | c, e.b]); break;
          case 10: s.pan = e.b; emit(ms, [EV.PAN | c, e.b]); break;
          case 11: s.expr = e.b; emit(ms, [EV.EXPR | c, e.b]); break;
          case 64: { const on = e.b >= 64 ? 1 : 0; if (on !== s.sustain) { s.sustain = on; emit(ms, [EV.SUSTAIN | c, on]); } break; }
          case 101: s.rpn[0] = e.b; break;
          case 100: s.rpn[1] = e.b; break;
          case 6: if (s.rpn[0] === 0 && s.rpn[1] === 0) s.bendRange = e.b * 100 + (s.bendRange % 100); break;
          case 38: if (s.rpn[0] === 0 && s.rpn[1] === 0) s.bendRange = Math.floor(s.bendRange / 100) * 100 + Math.min(99, e.b); break;
          case 111: if (loopStartMs === null) { loopStartMs = Math.round(ms); snapshot = takeSnapshot(); } break;
          case 121:
            s.expr = 127; s.bend = 0; s.sustain = 0;
            emit(ms, [EV.EXPR | c, 127]); emit(ms, [EV.BEND | c, 0, 0]); emit(ms, [EV.SUSTAIN | c, 0]);
            break;
          case 120: case 123:
            sounding -= s.notes.size; s.notes.clear();
            emit(ms, [EV.ALLOFF | c]);
            break;
          default: break;
        }
        break;
      default: break;
    }
  }
  endMs = Math.round(endMs);
  const hasMarkers = loopStartMs !== null || loopEndMs !== null;
  if (loopStartMs === null) { loopStartMs = 0; snapshot = null; }
  if (loopEndMs === null || loopEndMs <= loopStartMs) loopEndMs = endMs;
  if (loopEndMs <= loopStartMs) loopEndMs = loopStartMs + 1;
  // beats from the time signatures and the tempo map
  let beatsPerBar0 = sigs[0].num;
  {
    let si = 0, tick = 0, beat = 0;
    const tickMs = (t) => {
      // ms of a tick from the tempo events
      let tp = 500000, lt = 0, lm = 0;
      for (const e of midi.events) {
        if (e.tick > t) break;
        if (e.meta === 0x51 && e.data.length >= 3) { lm += ((e.tick - lt) * tp) / midi.ppq / 1000; lt = e.tick; tp = (e.data[0] << 16) | (e.data[1] << 8) | e.data[2] || 500000; }
      }
      return lm + ((t - lt) * tp) / midi.ppq / 1000;
    };
    for (let guard = 0; guard < 20000; guard++) {
      while (si + 1 < sigs.length && sigs[si + 1].tick <= tick) { si++; beat = 0; }
      const sig = sigs[si];
      const ms = tickMs(tick);
      if (ms > Math.max(endMs, loopEndMs)) break;
      emit(ms, [EV.BEAT, beat % sig.num, sig.num]);
      beat = (beat + 1) % sig.num;
      tick += Math.max(1, Math.round((midi.ppq * 4) / sig.den));
    }
  }
  // the events in time order; at the loop start the channel states are repeated
  out.sort((x, y) => x.ms - y.ms || x.order - y.order);
  const bytes = [];
  let t = 0, loopOffset = -1, loopEndDone = false;
  const put = (ms, b) => { writeVar(bytes, Math.max(0, ms - t)); t = Math.max(t, ms); bytes.push(...b); };
  const putSnapshot = () => {
    // the deltas after the loop start count from the loop start (a jump back lands there)
    put(loopStartMs, [EV.LOOPSTART]);
    loopOffset = bytes.length;
    if (!snapshot) return;
    snapshot.forEach((s, c) => {
      if (!ch[c].used) return;
      put(loopStartMs, [EV.PROGRAM | c, s.bank, s.program]);
      put(loopStartMs, [EV.VOLUME | c, s.volume]);
      put(loopStartMs, [EV.EXPR | c, s.expr]);
      put(loopStartMs, [EV.PAN | c, s.pan]);
      put(loopStartMs, [EV.BEND | c, s.bend & 255, (s.bend >> 8) & 255]);
      put(loopStartMs, [EV.SUSTAIN | c, s.sustain]);
    });
  };
  for (const e of out) {
    if (loopOffset < 0 && e.ms >= loopStartMs) putSnapshot();
    if (!loopEndDone && e.ms >= loopEndMs) { put(loopEndMs, [EV.LOOPEND]); loopEndDone = true; }
    put(e.ms, e.bytes);
  }
  if (loopOffset < 0) putSnapshot();
  if (!loopEndDone) put(loopEndMs, [EV.LOOPEND]);
  put(Math.max(endMs, loopEndMs), [EV.END]);
  if (!used.size) warnings.push(tr('Die MIDI-Datei enthält keine Noten.'));
  if (maxNotes > 16) warnings.push(tr('Bis zu {n} Noten klingen gleichzeitig, ps1lib seq spielt standardmäßig 16 (seq_voices).', { n: maxNotes }));
  const head = Buffer.alloc(32);
  head.write('SNG1', 0, 'latin1');
  head.writeUInt16LE(hasMarkers ? 1 : 0, 4);
  head.writeUInt16LE(marks.length, 6);
  head.writeUInt32LE(32, 8);
  head.writeUInt32LE(loopOffset, 12);
  head.writeUInt32LE(loopStartMs, 16);
  head.writeUInt32LE(loopEndMs, 20);
  head.writeUInt32LE(Math.max(endMs, loopEndMs), 24);
  const bpm = Math.round(60000000 / (firstTempo || 500000));
  head.writeUInt16LE(bpm, 28);
  head.writeUInt16LE(beatsPerBar0, 30);
  const body = Buffer.from(bytes);
  const pad = Buffer.alloc((4 - ((32 + body.length) % 4)) % 4);
  return {
    buffer: Buffer.concat([head, body, pad]),
    info: {
      lengthMs: Math.max(endMs, loopEndMs), loopStartMs, loopEndMs, loopMarkers: hasMarkers, bpm, beatsPerBar: beatsPerBar0,
      maxNotes, channels: ch.filter((s) => s.used).length, marks, used, warnings,
    },
  };
}

/** Notes per instrument of a MIDI file (for building a bank with only what the songs use). */
function usedNotes(buf) {
  return buildSong(buf).info.used;
}

/** Summary of a finished song (passthrough .sng files). */
function songInfo(buf) {
  if (buf.length < 32 || buf.toString('latin1', 0, 4) !== 'SNG1') throw new Error(tr('Keine Song-Datei (SNG1).'));
  return {
    lengthMs: buf.readUInt32LE(24), loopStartMs: buf.readUInt32LE(16), loopEndMs: buf.readUInt32LE(20), loopMarkers: (buf.readUInt16LE(4) & 1) === 1,
    bpm: buf.readUInt16LE(28), beatsPerBar: buf.readUInt16LE(30), marks: [], maxNotes: 0, channels: 0, warnings: [],
  };
}

module.exports = { EV, parseMidi, buildSong, usedNotes, songInfo };
