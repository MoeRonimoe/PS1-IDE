'use strict';
// SoundFont 2 (.sf2) -> instrument bank for ps1lib seq (.sbk).
//
// Only what the sound chip can play is kept: samples (resampled, as SPU ADPCM with loops),
// key and velocity ranges, tuning, volume, pan, the volume envelope (as ADSR registers) and
// exclusive classes. Filters, LFOs, modulation envelopes and modulators are left out. Stereo
// pairs become one centered mono sample. By default only the presets the songs of the project
// use go into the bank, so a large General MIDI SoundFont still fits the 512 KB sound memory.
//
// Bank layout (little endian, all offsets from the start of the file):
//   0  'SBK1'
//   4  u16 presets, u16 zones, u16 samples, u16 0
//   12 u32 offset of the ADPCM data (multiple of 64), u32 size of the ADPCM data
//   20 presets: u8 bank (128 = drums), u8 program, u16 first zone, u16 zone count, u16 0
//      zones (20 bytes): u8 keyLo, keyHi, velLo, velHi, u16 sample, s16 tune (cents),
//        u16 scale (cents per key), u16 adsr1, u16 adsr2, u8 volume (255 = full), s8 pan
//        (-64..63), u8 root key, u8 exclusive class, u8 flags, u8 0
//      samples (16 bytes): u32 offset in the ADPCM data, u32 size, u32 pitch * 16
//        (SPU pitch register at the root key: 4096 = 44100 Hz), u32 flags (1 = loop)
//   ADPCM data
const spu = require('./spu');
const { tr } = require('../i18n');

const GEN = {
  startAddrsOffset: 0, endAddrsOffset: 1, startloopAddrsOffset: 2, endloopAddrsOffset: 3,
  startAddrsCoarseOffset: 4, endAddrsCoarseOffset: 12, pan: 17, delayVolEnv: 33, attackVolEnv: 34,
  holdVolEnv: 35, decayVolEnv: 36, sustainVolEnv: 37, releaseVolEnv: 38, keynumToVolEnvHold: 39,
  keynumToVolEnvDecay: 40, instrument: 41, keyRange: 43, velRange: 44, startloopAddrsCoarseOffset: 45,
  initialAttenuation: 48, endloopAddrsCoarseOffset: 50, coarseTune: 51, fineTune: 52, sampleID: 53,
  sampleModes: 54, scaleTuning: 56, exclusiveClass: 57, overridingRootKey: 58,
};
const INST_DEFAULTS = {
  [GEN.delayVolEnv]: -12000, [GEN.attackVolEnv]: -12000, [GEN.holdVolEnv]: -12000, [GEN.decayVolEnv]: -12000,
  [GEN.releaseVolEnv]: -12000, [GEN.scaleTuning]: 100, [GEN.overridingRootKey]: -1,
};
const ATTEN_FACTOR = 0.4;      // like FluidSynth: SoundFonts are made for the EMU chips
const SPU_LIMIT = 448 * 1024;  // of 512 KB, some is left for the sound effects

function fourcc(buf, o) {
  return buf.toString('latin1', o, o + 4);
}

function chunks(buf, start, end) {
  const out = [];
  let o = start;
  while (o + 8 <= end) {
    const id = fourcc(buf, o);
    const size = buf.readUInt32LE(o + 4);
    out.push({ id, start: o + 8, size, type: id === 'LIST' || id === 'RIFF' ? fourcc(buf, o + 8) : null });
    o += 8 + size + (size & 1);
  }
  return out;
}

function cstr(buf, o, n) {
  const s = buf.toString('latin1', o, o + n);
  const z = s.indexOf('\0');
  return (z >= 0 ? s.slice(0, z) : s).trim();
}

/** Parse the SoundFont structure (hydra and sample data). Throws on broken files. */
function parseSf2(buf) {
  if (buf.length < 12 || fourcc(buf, 0) !== 'RIFF' || fourcc(buf, 8) !== 'sfbk') throw new Error(tr('Keine SoundFont-2-Datei (RIFF sfbk fehlt).'));
  const top = chunks(buf, 12, Math.min(buf.length, 8 + buf.readUInt32LE(4)));
  const list = (t) => top.find((c) => c.id === 'LIST' && c.type === t);
  const sdta = list('sdta');
  const pdta = list('pdta');
  if (!sdta || !pdta) throw new Error(tr('SoundFont unvollständig ({part} fehlt).', { part: 'sdta/pdta' }));
  const smplChunk = chunks(buf, sdta.start + 4, sdta.start + sdta.size).find((c) => c.id === 'smpl');
  if (!smplChunk) throw new Error(tr('SoundFont unvollständig ({part} fehlt).', { part: 'smpl' }));
  const smpl = new Int16Array(Math.floor(smplChunk.size / 2));
  for (let i = 0; i < smpl.length; i++) smpl[i] = buf.readInt16LE(smplChunk.start + i * 2);
  const sub = {};
  for (const c of chunks(buf, pdta.start + 4, pdta.start + pdta.size)) sub[c.id] = c;
  for (const id of ['phdr', 'pbag', 'pgen', 'inst', 'ibag', 'igen', 'shdr']) if (!sub[id]) throw new Error(tr('SoundFont unvollständig ({part} fehlt).', { part: id }));
  const recs = (id, size, fn) => {
    const c = sub[id];
    const n = Math.floor(c.size / size);
    const out = [];
    for (let i = 0; i < n; i++) out.push(fn(c.start + i * size));
    return out;
  };
  const phdr = recs('phdr', 38, (o) => ({ name: cstr(buf, o, 20), program: buf.readUInt16LE(o + 20), bank: buf.readUInt16LE(o + 22), bag: buf.readUInt16LE(o + 24) }));
  const pbag = recs('pbag', 4, (o) => buf.readUInt16LE(o));
  const gen = (o) => ({ op: buf.readUInt16LE(o), s: buf.readInt16LE(o + 2), u: buf.readUInt16LE(o + 2), lo: buf[o + 2], hi: buf[o + 3] });
  const pgen = recs('pgen', 4, gen);
  const inst = recs('inst', 22, (o) => ({ name: cstr(buf, o, 20), bag: buf.readUInt16LE(o + 20) }));
  const ibag = recs('ibag', 4, (o) => buf.readUInt16LE(o));
  const igen = recs('igen', 4, gen);
  const shdr = recs('shdr', 46, (o) => ({
    name: cstr(buf, o, 20), start: buf.readUInt32LE(o + 20), end: buf.readUInt32LE(o + 24),
    loopStart: buf.readUInt32LE(o + 28), loopEnd: buf.readUInt32LE(o + 32), rate: buf.readUInt32LE(o + 36),
    pitch: buf[o + 40], correction: buf.readInt8(o + 41), link: buf.readUInt16LE(o + 42), type: buf.readUInt16LE(o + 44),
  }));
  // zones: list of generator maps; the first zone is global if it does not end in the
  // terminal generator (instrument / sampleID)
  const zonesOf = (hdrs, bags, gens, terminal) => hdrs.slice(0, -1).map((h, i) => {
    const zones = [];
    for (let b = h.bag; b < hdrs[i + 1].bag; b++) {
      const g = new Map();
      for (let k = bags[b]; k < (b + 1 < bags.length ? bags[b + 1] : gens.length); k++) if (gens[k]) g.set(gens[k].op, gens[k]);
      zones.push(g);
    }
    let global = null;
    if (zones.length && !zones[0].has(terminal)) global = zones.shift();
    return { ...h, global, zones: zones.filter((z) => z.has(terminal)) };
  });
  return {
    presets: zonesOf(phdr, pbag, pgen, GEN.instrument),
    instruments: zonesOf(inst, ibag, igen, GEN.sampleID),
    samples: shdr.slice(0, -1),
    smpl,
  };
}

function range(g, op) {
  const v = g && g.get(op);
  return v ? [v.lo, v.hi] : null;
}

/** The zones of a preset, resolved down to samples (instrument values + preset offsets). */
function resolvePreset(sf, p) {
  const out = [];
  for (const pz of p.zones) {
    const instIdx = pz.get(GEN.instrument).u;
    const ins = sf.instruments[instIdx];
    if (!ins) continue;
    const pk = range(pz, GEN.keyRange) || range(p.global, GEN.keyRange) || [0, 127];
    const pv = range(pz, GEN.velRange) || range(p.global, GEN.velRange) || [0, 127];
    const padd = (op) => ((pz.get(op) || (p.global && p.global.get(op)) || { s: 0 }).s);
    for (const iz of ins.zones) {
      const s = sf.samples[iz.get(GEN.sampleID).u];
      if (!s || (s.type & 0x8000)) continue; // ROM samples are not in the file
      const ik = range(iz, GEN.keyRange) || range(ins.global, GEN.keyRange) || [0, 127];
      const iv = range(iz, GEN.velRange) || range(ins.global, GEN.velRange) || [0, 127];
      const key = [Math.max(pk[0], ik[0]), Math.min(pk[1], ik[1])];
      const vel = [Math.max(pv[0], iv[0]), Math.min(pv[1], iv[1])];
      if (key[0] > key[1] || vel[0] > vel[1]) continue;
      const inst = (op) => {
        const v = iz.get(op) || (ins.global && ins.global.get(op));
        return v ? v.s : INST_DEFAULTS[op] || 0;
      };
      const val = (op) => inst(op) + padd(op);
      const sampleIndex = iz.get(GEN.sampleID).u;
      const mid = (key[0] + key[1]) >> 1;
      const root = inst(GEN.overridingRootKey) >= 0 ? inst(GEN.overridingRootKey) : s.pitch <= 127 ? s.pitch : 60;
      out.push({
        name: ins.name,
        key, vel, sampleIndex,
        start: s.start + inst(GEN.startAddrsOffset) + inst(GEN.startAddrsCoarseOffset) * 32768,
        end: s.end + inst(GEN.endAddrsOffset) + inst(GEN.endAddrsCoarseOffset) * 32768,
        loopStart: s.loopStart + inst(GEN.startloopAddrsOffset) + inst(GEN.startloopAddrsCoarseOffset) * 32768,
        loopEnd: s.loopEnd + inst(GEN.endloopAddrsOffset) + inst(GEN.endloopAddrsCoarseOffset) * 32768,
        loop: (inst(GEN.sampleModes) & 1) === 1,
        rate: s.rate,
        root,
        tune: val(GEN.coarseTune) * 100 + val(GEN.fineTune) + s.correction,
        scale: Math.max(0, val(GEN.scaleTuning)),
        attenuation: Math.max(0, val(GEN.initialAttenuation)) * ATTEN_FACTOR,
        pan: Math.max(-500, Math.min(500, val(GEN.pan))),
        env: {
          attack: spu.tc2s(val(GEN.attackVolEnv)),
          hold: spu.tc2s(val(GEN.holdVolEnv) + val(GEN.keynumToVolEnvHold) * (60 - mid)),
          decay: spu.tc2s(val(GEN.decayVolEnv) + val(GEN.keynumToVolEnvDecay) * (60 - mid)),
          sustain: val(GEN.sustainVolEnv),
          release: spu.tc2s(val(GEN.releaseVolEnv)),
        },
        exclusive: inst(GEN.exclusiveClass) & 255,
        sampleType: s.type & 0x7fff,
        link: s.link,
      });
    }
  }
  // stereo pairs: keep the left sample in the middle, drop the right one
  const overlap = (a, b) => a.key[0] <= b.key[1] && b.key[0] <= a.key[1] && a.vel[0] <= b.vel[1] && b.vel[0] <= a.vel[1];
  return out.filter((z) => {
    if (z.sampleType !== 2 && z.sampleType !== 4) return true;
    const other = out.find((o) => o !== z && (o.sampleIndex === z.link || z.sampleIndex === o.link) && overlap(o, z));
    if (!other) return true;
    if (z.sampleType === 2) return false;
    z.pan = 0;
    return true;
  });
}

/**
 * Which preset plays bank/program: the same fallback as ps1lib seq_play uses. Drum kits
 * (bank 128) fall back to kit 0, other banks to bank 0, and then to the first preset.
 */
function findPreset(list, bank, program) {
  return list.find((p) => p.bank === bank && p.program === program)
    || (bank === 128 ? list.find((p) => p.bank === 128 && p.program === 0) : list.find((p) => p.bank === 0 && p.program === program))
    || list[0] || null;
}

/** Presets of a SoundFont: [{ bank, program, name }] sorted by bank and program. */
function listPresets(buf) {
  const sf = parseSf2(buf);
  return sf.presets.map((p) => ({ bank: p.bank, program: p.program, name: p.name })).sort((a, b) => a.bank - b.bank || a.program - b.program);
}

/**
 * Build the bank. options = { rate (upper limit in Hz), presets: 'used' | 'all', keys: 'all' |
 * 'used' }. used = Map('bank:program' -> Set of key * 128 + velocity) from the songs (analyze
 * in midi.js), or null. Returns { buffer, info }.
 */
function buildBank(buf, options = {}, used = null) {
  const sf = parseSf2(buf);
  const maxRate = Number(options.rate) || 22050;
  const warnings = [];
  const all = sf.presets.map((p) => ({ p, bank: p.bank > 128 ? 128 : p.bank, program: p.program & 127 }))
    .sort((a, b) => a.bank - b.bank || a.program - b.program);
  // presets to keep, with the notes each must play (null = all)
  const keep = new Map();
  if (options.presets !== 'all' && used && used.size) {
    for (const [k, notes] of used) {
      const [bank, program] = k.split(':').map(Number);
      const hit = findPreset(all, bank, program);
      if (!hit) continue;
      if (hit.bank !== bank || hit.program !== program) {
        warnings.push(tr('Instrument {want} fehlt im SoundFont, es spielt {have} ({name}).', { want: bank + ':' + program, have: hit.bank + ':' + hit.program, name: hit.p.name }));
      }
      const set = keep.get(hit) || new Set();
      for (const n of notes) set.add(n);
      keep.set(hit, set);
    }
  } else {
    for (const a of all) keep.set(a, null);
  }
  const presets = [];
  const zones = [];
  const samples = [];
  const sampleKey = new Map();
  const chunksOut = [];
  let adpcmSize = 0;
  for (const a of all) {
    if (!keep.has(a)) continue;
    const notes = keep.get(a);
    let list = resolvePreset(sf, a.p);
    if (notes && options.keys === 'used') {
      list = list.filter((z) => [...notes].some((n) => {
        const k = n >> 7, v = n & 127;
        return k >= z.key[0] && k <= z.key[1] && v >= z.vel[0] && v <= z.vel[1];
      }));
    }
    const first = zones.length;
    for (const z of list) {
      const loop = z.loop && z.loopEnd > z.loopStart && z.loopStart >= z.start && z.loopEnd <= z.end;
      const k = [z.sampleIndex, z.start, z.end, loop ? z.loopStart : 0, loop ? z.loopEnd : 0].join(':');
      let si = sampleKey.get(k);
      if (si === undefined) {
        const start = Math.max(0, Math.min(z.start, sf.smpl.length));
        const end = Math.max(start, Math.min(z.end, sf.smpl.length));
        const pcm = sf.smpl.subarray(start, end);
        const prep = spu.prepareSample(pcm, z.rate || 22050, loop ? { start: z.loopStart - start, end: z.loopEnd - start } : null, maxRate);
        const data = spu.encodeAdpcm(prep.pcm, prep.loopBlock);
        si = samples.length;
        samples.push({ offset: adpcmSize, size: data.length, pitch16: Math.round((prep.rate * 4096 * 16) / 44100), loop: prep.loopBlock >= 0, name: sf.samples[z.sampleIndex].name });
        chunksOut.push(data);
        adpcmSize += data.length;
        sampleKey.set(k, si);
      }
      const { adsr1, adsr2 } = spu.adsrRegs(z.env);
      zones.push({
        key: z.key, vel: z.vel, sample: si, tune: Math.max(-32768, Math.min(32767, Math.round(z.tune))),
        scale: Math.min(65535, z.scale), adsr1, adsr2,
        volume: Math.max(0, Math.min(255, Math.round(255 * Math.pow(10, -z.attenuation / 200)))),
        pan: Math.max(-64, Math.min(63, Math.round((z.pan * 64) / 500))),
        root: z.root & 127, exclusive: z.exclusive,
      });
    }
    presets.push({ bank: a.bank, program: a.program, name: a.p.name, first, count: zones.length - first });
  }
  if (!presets.length) throw new Error(tr('Der SoundFont enthält keine Instrumente.'));
  if (presets.length > 255 || zones.length > 65535 || samples.length > 65535) throw new Error(tr('Der SoundFont ist zu groß für eine Bank (höchstens 255 Instrumente).'));
  const head = 20 + presets.length * 8 + zones.length * 20 + samples.length * 16;
  const dataOffset = Math.ceil(head / 64) * 64;
  const dataSize = Math.ceil(adpcmSize / 64) * 64;
  const out = Buffer.alloc(dataOffset + dataSize);
  out.write('SBK1', 0, 'latin1');
  out.writeUInt16LE(presets.length, 4);
  out.writeUInt16LE(zones.length, 6);
  out.writeUInt16LE(samples.length, 8);
  out.writeUInt32LE(dataOffset, 12);
  out.writeUInt32LE(dataSize, 16);
  let o = 20;
  for (const p of presets) {
    out[o] = p.bank; out[o + 1] = p.program;
    out.writeUInt16LE(p.first, o + 2);
    out.writeUInt16LE(p.count, o + 4);
    o += 8;
  }
  for (const z of zones) {
    out[o] = z.key[0]; out[o + 1] = z.key[1]; out[o + 2] = z.vel[0]; out[o + 3] = z.vel[1];
    out.writeUInt16LE(z.sample, o + 4);
    out.writeInt16LE(z.tune, o + 6);
    out.writeUInt16LE(z.scale, o + 8);
    out.writeUInt16LE(z.adsr1, o + 10);
    out.writeUInt16LE(z.adsr2, o + 12);
    out[o + 14] = z.volume;
    out.writeInt8(z.pan, o + 15);
    out[o + 16] = z.root;
    out[o + 17] = z.exclusive;
    o += 20;
  }
  for (const s of samples) {
    out.writeUInt32LE(s.offset, o);
    out.writeUInt32LE(s.size, o + 4);
    out.writeUInt32LE(s.pitch16, o + 8);
    out.writeUInt32LE(s.loop ? 1 : 0, o + 12);
    o += 16;
  }
  let d = dataOffset;
  for (const c of chunksOut) { c.copy(out, d); d += c.length; }
  if (dataSize > SPU_LIMIT) warnings.push(tr('Die Instrumente brauchen {kb} KB Soundspeicher (512 KB gesamt): Abtastrate senken oder nur die benutzten Tasten behalten.', { kb: Math.round(dataSize / 1024) }));
  return {
    buffer: out,
    info: {
      presets: presets.map((p) => ({ bank: p.bank, program: p.program, name: p.name, zones: p.count })),
      zones: zones.length,
      samples: samples.length,
      spuBytes: dataSize,
      warnings,
    },
  };
}

/** Read the summary of a finished bank (for passthrough .sbk files). */
function bankInfo(buf) {
  if (buf.length < 20 || fourcc(buf, 0) !== 'SBK1') throw new Error(tr('Keine Instrumentenbank (SBK1).'));
  const n = buf.readUInt16LE(4);
  const presets = [];
  for (let i = 0; i < n; i++) presets.push({ bank: buf[20 + i * 8], program: buf[21 + i * 8], zones: buf.readUInt16LE(24 + i * 8) });
  return { presets, zones: buf.readUInt16LE(6), samples: buf.readUInt16LE(8), spuBytes: buf.readUInt32LE(16), warnings: [] };
}

module.exports = { parseSf2, resolvePreset, findPreset, listPresets, buildBank, bankInfo, GEN, SPU_LIMIT };
