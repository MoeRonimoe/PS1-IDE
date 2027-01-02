// Writes SoundFont 2 files (.sf2) and standard MIDI files (.mid) from plain JavaScript data.
// Used by the music generators of the templates and by the tests of the SoundFont converter.
//
//   writeSf2({ name, samples: [{ name, pcm: Int16Array, rate, root, correction, loop: [start, end] }],
//              instruments: [{ name, zones: [{ sample, key: [lo, hi], vel: [lo, hi], root, loop,
//                attack, hold, decay, sustain (dB below full), release (seconds), volume (dB),
//                pan (-1..1), exclusive, tune (cents), scale (cents per key) }] }],
//              presets: [{ name, bank, program, instrument }] })  -> Buffer
//   writeMidi({ ppq, bpm, sig: [4, 4], markers: [[tick, text]], tracks: [{ name, channel,
//               program, bank, volume, pan, events: [[tick, 'on'|'off'|'cc'|'bend', a, b]] }],
//               end })  -> Buffer
'use strict';

function fourcc(s) {
  return Buffer.from(s, 'latin1');
}

function chunk(id, data) {
  const head = Buffer.alloc(8);
  head.write(id, 0, 'latin1');
  head.writeUInt32LE(data.length, 4);
  return Buffer.concat([head, data, data.length & 1 ? Buffer.alloc(1) : Buffer.alloc(0)]);
}

function list(type, parts) {
  return chunk('LIST', Buffer.concat([fourcc(type), ...parts]));
}

function zstr(s, n) {
  const b = Buffer.alloc(n);
  b.write(String(s).slice(0, n - 1), 0, 'latin1');
  return b;
}

const tc = (s) => (s <= 0.001 ? -12000 : Math.round(1200 * Math.log2(s)));

function writeSf2({ name = 'PS1 IDE', samples, instruments, presets }) {
  // sample data: every sample is followed by 46 zero points
  const parts = [];
  const shdr = [];
  let pos = 0;
  for (const s of samples) {
    const pcm = Buffer.alloc(s.pcm.length * 2);
    for (let i = 0; i < s.pcm.length; i++) pcm.writeInt16LE(Math.max(-32768, Math.min(32767, Math.round(s.pcm[i]))), i * 2);
    parts.push(pcm, Buffer.alloc(46 * 2));
    const loop = s.loop || [0, 0];
    shdr.push({ name: s.name, start: pos, end: pos + s.pcm.length, loopStart: pos + loop[0], loopEnd: pos + loop[1], rate: s.rate, root: s.root ?? 60, correction: s.correction || 0 });
    pos += s.pcm.length + 46;
  }
  const smpl = Buffer.concat(parts);

  const gen = (op, v) => { const b = Buffer.alloc(4); b.writeUInt16LE(op, 0); b.writeInt16LE(v, 2); return b; };
  const genRange = (op, lo, hi) => { const b = Buffer.alloc(4); b.writeUInt16LE(op, 0); b[2] = lo; b[3] = hi; return b; };

  const inst = [], ibag = [], igen = [];
  for (const ins of instruments) {
    const r = Buffer.alloc(22);
    zstr(ins.name, 20).copy(r);
    r.writeUInt16LE(ibag.length, 20);
    inst.push(r);
    for (const z of ins.zones) {
      const b = Buffer.alloc(4);
      b.writeUInt16LE(igen.length, 0);
      ibag.push(b);
      if (z.key) igen.push(genRange(43, z.key[0], z.key[1]));
      if (z.vel) igen.push(genRange(44, z.vel[0], z.vel[1]));
      if (z.volume) igen.push(gen(48, Math.round(-z.volume * 10 / 0.4)));
      if (z.pan) igen.push(gen(17, Math.round(z.pan * 500)));
      if (z.tune) { igen.push(gen(51, Math.trunc(z.tune / 100))); igen.push(gen(52, Math.round(z.tune % 100))); }
      if (z.scale !== undefined) igen.push(gen(56, z.scale));
      igen.push(gen(34, tc(z.attack || 0)));
      if (z.hold) igen.push(gen(35, tc(z.hold)));
      igen.push(gen(36, tc(z.decay ?? 1)));
      igen.push(gen(37, Math.round((z.sustain || 0) * 10)));
      igen.push(gen(38, tc(z.release ?? 0.1)));
      if (z.exclusive) igen.push(gen(57, z.exclusive));
      if (z.root !== undefined) igen.push(gen(58, z.root));
      igen.push(gen(54, z.loop ? 1 : 0));
      igen.push(gen(53, z.sample));
    }
  }
  inst.push(Buffer.concat([zstr('EOI', 20), (() => { const b = Buffer.alloc(2); b.writeUInt16LE(ibag.length); return b; })()]));
  { const b = Buffer.alloc(4); b.writeUInt16LE(igen.length, 0); ibag.push(b); }
  igen.push(Buffer.alloc(4));

  const phdr = [], pbag = [], pgen = [];
  for (const p of presets) {
    const r = Buffer.alloc(38);
    zstr(p.name, 20).copy(r);
    r.writeUInt16LE(p.program, 20);
    r.writeUInt16LE(p.bank || 0, 22);
    r.writeUInt16LE(pbag.length, 24);
    phdr.push(r);
    const b = Buffer.alloc(4);
    b.writeUInt16LE(pgen.length, 0);
    pbag.push(b);
    pgen.push(gen(41, p.instrument));
  }
  { const r = Buffer.alloc(38); zstr('EOP', 20).copy(r); r.writeUInt16LE(pbag.length, 24); phdr.push(r); }
  { const b = Buffer.alloc(4); b.writeUInt16LE(pgen.length, 0); pbag.push(b); }
  pgen.push(Buffer.alloc(4));

  const sh = shdr.map((s) => {
    const r = Buffer.alloc(46);
    zstr(s.name, 20).copy(r);
    r.writeUInt32LE(s.start, 20);
    r.writeUInt32LE(s.end, 24);
    r.writeUInt32LE(s.loopStart, 28);
    r.writeUInt32LE(s.loopEnd, 32);
    r.writeUInt32LE(s.rate, 36);
    r[40] = s.root;
    r.writeInt8(Math.max(-99, Math.min(99, Math.round(s.correction))), 41);
    r.writeUInt16LE(0, 42);
    r.writeUInt16LE(1, 44);
    return r;
  });
  sh.push(Buffer.concat([zstr('EOS', 20), Buffer.alloc(26)]));

  const ifil = Buffer.alloc(4);
  ifil.writeUInt16LE(2, 0);
  ifil.writeUInt16LE(1, 2);
  const info = list('INFO', [chunk('ifil', ifil), chunk('isng', zstr('EMU8000', 8)), chunk('INAM', zstr(name, name.length + 2 - (name.length & 1))), chunk('ISFT', zstr('PS1 IDE', 8))]);
  const sdta = list('sdta', [chunk('smpl', smpl)]);
  const pdta = list('pdta', [
    chunk('phdr', Buffer.concat(phdr)), chunk('pbag', Buffer.concat(pbag)), chunk('pmod', Buffer.alloc(10)), chunk('pgen', Buffer.concat(pgen)),
    chunk('inst', Buffer.concat(inst)), chunk('ibag', Buffer.concat(ibag)), chunk('imod', Buffer.alloc(10)), chunk('igen', Buffer.concat(igen)),
    chunk('shdr', Buffer.concat(sh)),
  ]);
  return chunk('RIFF', Buffer.concat([fourcc('sfbk'), info, sdta, pdta]));
}

// ---- MIDI --------------------------------------------------------------------------------------

function vlq(v) {
  const out = [v & 127];
  v >>= 7;
  while (v) { out.unshift((v & 127) | 128); v >>= 7; }
  return out;
}

function track(events) {
  // events: [tick, bytes]; sorted by tick (stable), note offs before note ons at the same tick
  const prio = (b) => ((b[0] & 0xf0) === 0x80 ? 0 : (b[0] & 0xf0) === 0x90 ? 2 : 1);
  const ev = events.map((e, i) => ({ t: e[0], b: e[1], i })).sort((x, y) => x.t - y.t || prio(x.b) - prio(y.b) || x.i - y.i);
  const bytes = [];
  let t = 0;
  for (const e of ev) {
    bytes.push(...vlq(Math.max(0, e.t - t)), ...e.b);
    t = Math.max(t, e.t);
  }
  bytes.push(0, 0xff, 0x2f, 0);
  const head = Buffer.alloc(8);
  head.write('MTrk', 0, 'latin1');
  head.writeUInt32BE(bytes.length, 4);
  return Buffer.concat([head, Buffer.from(bytes)]);
}

function meta(type, data) {
  return [0xff, type, ...vlq(data.length), ...data];
}

function writeMidi({ ppq = 96, bpm = 120, sig = [4, 4], markers = [], tracks, end, tempos = [] }) {
  const us = Math.round(60000000 / bpm);
  const conductor = [[0, meta(0x51, [(us >> 16) & 255, (us >> 8) & 255, us & 255])], [0, meta(0x58, [sig[0], Math.log2(sig[1]), 24, 8])]];
  for (const [tick, b] of tempos) { const u = Math.round(60000000 / b); conductor.push([tick, meta(0x51, [(u >> 16) & 255, (u >> 8) & 255, u & 255])]); }
  for (const [tick, text] of markers) conductor.push([tick, meta(0x06, [...Buffer.from(text, 'latin1')])]);
  if (end !== undefined) conductor.push([end, meta(0x01, [...Buffer.from('end', 'latin1')])]);
  const out = [track(conductor)];
  for (const tr of tracks) {
    const c = tr.channel & 15;
    const ev = [];
    if (tr.name) ev.push([0, meta(0x03, [...Buffer.from(tr.name, 'latin1')])]);
    if (tr.bank) ev.push([0, [0xb0 | c, 0, tr.bank]]);
    if (tr.program !== undefined) ev.push([0, [0xc0 | c, tr.program]]);
    ev.push([0, [0xb0 | c, 7, tr.volume ?? 100]]);
    ev.push([0, [0xb0 | c, 10, tr.pan ?? 64]]);
    for (const [tick, kind, a, b] of tr.events) {
      if (kind === 'on') ev.push([tick, [0x90 | c, a, b]]);
      else if (kind === 'off') ev.push([tick, [0x80 | c, a, 0]]);
      else if (kind === 'cc') ev.push([tick, [0xb0 | c, a, b]]);
      else if (kind === 'bend') { const v = Math.max(0, Math.min(16383, 8192 + a)); ev.push([tick, [0xe0 | c, v & 127, v >> 7]]); }
      else if (kind === 'program') ev.push([tick, [0xc0 | c, a]]);
    }
    if (end !== undefined) ev.push([end, meta(0x01, [])]);
    out.push(track(ev));
  }
  const head = Buffer.alloc(14);
  head.write('MThd', 0, 'latin1');
  head.writeUInt32BE(6, 4);
  head.writeUInt16BE(1, 8);
  head.writeUInt16BE(out.length, 10);
  head.writeUInt16BE(ppq, 12);
  return Buffer.concat([head, ...out]);
}

module.exports = { writeSf2, writeMidi };
