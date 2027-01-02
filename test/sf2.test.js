// SoundFont and MIDI import: SPU ADPCM, loops, envelopes, banks (SBK1), songs (SNG1), assets.h.
'use strict';
const test = require('node:test');
const assert = require('node:assert');
const spu = require('../src/main/convert/spu');
const sf2 = require('../src/main/convert/sf2');
const midi = require('../src/main/convert/midi');
const assets = require('../src/main/assets');
const { writeSf2, writeMidi } = require('../tools/gen-assets/sf2write');

function sine(n, period, amp = 12000) {
  const out = new Int16Array(n);
  for (let i = 0; i < n; i++) out[i] = Math.round(amp * Math.sin((2 * Math.PI * i) / period));
  return out;
}

function snr(a, b) {
  let s = 0, e = 0;
  for (let i = 0; i < a.length; i++) { s += a[i] * a[i]; e += (a[i] - b[i]) * (a[i] - b[i]); }
  return 10 * Math.log10(s / Math.max(1, e));
}

/** A small SoundFont: a looped tone (root 69), a one-shot drum and a kit with an exclusive class. */
function testFont() {
  const tone = sine(2800 + 4096, 4096 / 56);
  const hit = new Int16Array(3000).map((_, i) => Math.round(16000 * Math.exp(-i / 400) * Math.sin(i / 3)));
  return writeSf2({
    name: 'Test',
    samples: [
      { name: 'tone', pcm: tone, rate: 32000, root: 69, correction: 10, loop: [2800, 2800 + 4096] },
      { name: 'hit', pcm: hit, rate: 22050, root: 60 },
    ],
    instruments: [
      { name: 'Ton', zones: [{ sample: 0, key: [0, 71], loop: true, attack: 0.01, decay: 0.5, sustain: 6, release: 0.3 }, { sample: 0, key: [72, 127], loop: true, tune: 50 }] },
      { name: 'Kit', zones: [{ sample: 1, key: [42, 42], root: 42, exclusive: 1 }, { sample: 1, key: [46, 46], root: 46, exclusive: 1, release: 0.5 }, { sample: 1, key: [36, 36], root: 36, volume: -6, pan: -0.5 }] },
    ],
    presets: [
      { name: 'Ton', program: 0, instrument: 0 },
      { name: 'Ton 2', program: 5, instrument: 0 },
      { name: 'Kit', bank: 128, program: 0, instrument: 1 },
    ],
  });
}

test('SPU-ADPCM: Kodieren und Dekodieren mit gutem Rauschabstand', () => {
  const pcm = sine(28 * 200, 50.1);
  const adpcm = spu.encodeAdpcm(pcm);
  assert.strictEqual(adpcm.length, 200 * 16);
  const back = spu.decodeAdpcm(adpcm);
  assert.ok(snr(pcm, back) > 30, `SNR ${snr(pcm, back).toFixed(1)} dB`);
  assert.strictEqual(adpcm[1], 0);
  assert.strictEqual(adpcm[(200 - 1) * 16 + 1], 1, 'Ende ohne Schleife: Stimme verstummt');
  assert.strictEqual(adpcm[0] >> 4, 0, 'erster Block ohne Filter');
});

test('SPU-ADPCM: Schleife mit Startmarke und Sprung am Ende', () => {
  const adpcm = spu.encodeAdpcm(sine(28 * 10, 28), 4);
  assert.strictEqual(adpcm[4 * 16 + 1], 4);
  assert.strictEqual(adpcm[4 * 16] >> 4, 0, 'Schleifenanfang ohne Filter');
  assert.strictEqual(adpcm[9 * 16 + 1], 3);
});

test('Samples: Schleife auf Blockgrenzen, Länge in ganzen Blöcken, Rate passend', () => {
  const pcm = sine(3000, 100);
  const r = spu.prepareSample(pcm, 44100, { start: 1000, end: 2000 }, 22050);
  assert.strictEqual(r.pcm.length % 28, 0);
  assert.ok(r.loopBlock > 0);
  const loopLen = r.pcm.length - r.loopBlock * 28;
  assert.strictEqual(loopLen % 28, 0);
  // the loop keeps its length in seconds: 1000 samples at 44.1 kHz
  assert.ok(Math.abs(loopLen / r.rate - 1000 / 44100) < 1e-9);
  assert.ok(Math.abs(r.rate - 22050) < 22050 * 0.03);
  // one-shot without resampling
  const o = spu.prepareSample(pcm, 11025, null, 22050);
  assert.strictEqual(o.loopBlock, -1);
  assert.strictEqual(o.rate, 11025);
  assert.strictEqual(o.pcm[10], pcm[10]);
});

test('Hüllkurve: SoundFont-Zeiten in ADSR-Register', () => {
  const flat = spu.adsrRegs({ attack: 0, hold: 0, decay: 1, sustain: 0, release: 0.2 });
  assert.strictEqual(flat.adsr1 & 15, 15, 'voller Sustain-Pegel');
  assert.strictEqual(flat.adsr1 >> 10, 0, 'sofortiger Anschlag');
  assert.strictEqual(flat.adsr2 & 0x8000, 0, 'Sustain linear und flach');
  assert.ok(flat.adsr2 & 0x20, 'Release exponentiell');
  const half = spu.adsrRegs({ attack: 0.1, hold: 0, decay: 1, sustain: 60, release: 0.2 });
  assert.strictEqual(half.adsr1 & 15, 7, '-6 dB: Pegel 8/16');
  assert.ok(half.adsr1 >> 10 > 0);
  const pluck = spu.adsrRegs({ attack: 0, hold: 0, decay: 2, sustain: 1440, release: 0.2 });
  assert.strictEqual(pluck.adsr1 & 15, 0);
  assert.strictEqual(pluck.adsr2 & 0xc000, 0xc000, 'klingt im Sustain weiter ab');
  const slow = spu.adsrRegs({ attack: 0, hold: 0, decay: 1, sustain: 0, release: 3 });
  assert.ok((slow.adsr2 & 31) > (flat.adsr2 & 31), 'langes Release: größerer Shift');
  // the exponential fall of 96 dB: tau = 2^(shift+1) samples
  const sh = spu.expShift(1, 31);
  const t = (Math.pow(2, sh + 1) * Math.log(Math.pow(10, 96 / 20))) / 44100;
  assert.ok(t > 0.5 && t < 2, `${t} s`);
});

test('SoundFont: Presets, Zonen, Grundton und Stimmung', () => {
  const font = testFont();
  assert.deepStrictEqual(sf2.listPresets(font).map((p) => `${p.bank}:${p.program} ${p.name}`), ['0:0 Ton', '0:5 Ton 2', '128:0 Kit']);
  const sf = sf2.parseSf2(font);
  const ton = sf2.resolvePreset(sf, sf.presets.find((p) => p.name === 'Ton'));
  assert.strictEqual(ton.length, 2);
  assert.deepStrictEqual(ton[0].key, [0, 71]);
  assert.strictEqual(ton[0].root, 69);
  assert.strictEqual(ton[0].tune, 10);
  assert.strictEqual(ton[1].tune, 60);
  assert.ok(ton[0].loop);
  assert.ok(Math.abs(ton[0].env.release - 0.3) < 0.01);
  const kit = sf2.resolvePreset(sf, sf.presets.find((p) => p.name === 'Kit'));
  assert.deepStrictEqual(kit.map((z) => z.exclusive), [1, 1, 0]);
  assert.strictEqual(kit[2].root, 36);
  assert.ok(Math.abs(kit[2].pan + 250) < 1);
  assert.ok(Math.abs(kit[2].attenuation - 60) < 1, '6 dB Dämpfung');
  assert.strictEqual(sf2.findPreset([{ bank: 0, program: 3 }, { bank: 128, program: 0 }], 128, 7).bank, 128);
  assert.strictEqual(sf2.findPreset([{ bank: 0, program: 3 }, { bank: 0, program: 9 }], 8, 9).program, 9);
});

test('Instrumentenbank: Aufbau, gemeinsame Samples, nur die benutzten Instrumente', () => {
  const font = testFont();
  const all = sf2.buildBank(font, { rate: 22050, presets: 'all' });
  const b = all.buffer;
  assert.strictEqual(b.toString('latin1', 0, 4), 'SBK1');
  assert.strictEqual(b.readUInt16LE(4), 3);
  assert.strictEqual(b.readUInt16LE(6), 7);
  assert.strictEqual(b.readUInt16LE(8), 2, 'gleiche Samples nur einmal');
  const dataOffset = b.readUInt32LE(12), dataSize = b.readUInt32LE(16);
  assert.strictEqual(dataOffset % 64, 0);
  assert.strictEqual(dataSize % 64, 0);
  assert.strictEqual(b.length, dataOffset + dataSize);
  assert.strictEqual(all.info.spuBytes, dataSize);
  // sample table: offset, size, pitch * 16, loop flag
  const st = 20 + 3 * 8 + 7 * 20;
  assert.strictEqual(b.readUInt32LE(st + 12), 1);
  assert.strictEqual(b.readUInt32LE(st + 16 + 12), 0);
  assert.strictEqual(b.readUInt32LE(st + 16 + 8), Math.round((22050 * 4096 * 16) / 44100));
  // the loop block is marked in the ADPCM data
  const off = b.readUInt32LE(st), size = b.readUInt32LE(st + 4);
  const flags = [];
  for (let o = 0; o < size; o += 16) flags.push(b[dataOffset + off + o + 1]);
  assert.strictEqual(flags.filter((f) => f & 4).length, 1);
  assert.strictEqual(flags[flags.length - 1], 3);
  // zone 0 of the kit: key 42, exclusive class 1
  const z = 20 + 3 * 8 + 4 * 20;
  assert.deepStrictEqual([b[z], b[z + 1], b[z + 16], b[z + 17]], [42, 42, 42, 1]);
  assert.deepStrictEqual(sf2.bankInfo(b).presets.map((p) => `${p.bank}:${p.program}:${p.zones}`), ['0:0:2', '0:5:2', '128:0:3']);

  const used = new Map([['0:0', new Set([60 * 128 + 100])], ['128:0', new Set([36 * 128 + 100])]]);
  const part = sf2.buildBank(font, { rate: 22050, presets: 'used', keys: 'used' }, used);
  assert.deepStrictEqual(part.info.presets.map((p) => `${p.bank}:${p.program}:${p.zones}`), ['0:0:1', '128:0:1']);
  const missing = sf2.buildBank(font, { presets: 'used' }, new Map([['0:9', new Set([60 * 128 + 100])]]));
  assert.strictEqual(missing.info.presets.length, 1);
  assert.match(missing.info.warnings[0], /0:9 fehlt/);
});

function song() {
  const notes = [];
  for (let b = 0; b < 16; b++) notes.push([b * 96, 'on', 60 + (b % 4), 100], [b * 96 + 90, 'off', 60 + (b % 4)]);
  return writeMidi({
    ppq: 96, bpm: 120, sig: [3, 4],
    markers: [[288, 'loopStart'], [576, 'Refrain'], [1440, 'loopEnd']],
    tracks: [
      { channel: 0, program: 5, volume: 90, events: [[0, 'cc', 64, 127], ...notes, [300, 'cc', 11, 80], [320, 'bend', 4096]] },
      { channel: 9, events: [[0, 'on', 36, 120], [10, 'off', 36]] },
    ],
    end: 1536,
  });
}

function events(buf) {
  // [ms, status, ...args] of a SNG1 song; ms counts from the loop start after LOOPSTART
  const out = [];
  let o = buf.readUInt32LE(8), t = 0;
  const arg = { 0x00: 1, 0x10: 2, 0x20: 2, 0x30: 1, 0x40: 1, 0x50: 1, 0x60: 1, 0x70: 2, 0x80: 0 };
  for (let guard = 0; guard < 10000; guard++) {
    let d = 0, c;
    do { c = buf[o++]; d = (d << 7) | (c & 127); } while (c & 128);
    t += d;
    const st = buf[o++];
    const n = st >= 0xf0 ? { 0xf0: 2, 0xf1: 1, 0xf2: 0, 0xf3: 0, 0xff: 0 }[st] : arg[st & 0xf0];
    out.push([t, st, ...buf.subarray(o, o + n)]);
    o += n;
    if (st === 0xff) break;
  }
  return out;
}

test('MIDI-Song: Zeiten, Schleife mit Zustand, Takte und Marker', () => {
  const { buffer, info } = midi.buildSong(song());
  assert.strictEqual(buffer.toString('latin1', 0, 4), 'SNG1');
  assert.strictEqual(buffer.length % 4, 0);
  assert.strictEqual(info.loopStartMs, 1500);
  assert.strictEqual(info.loopEndMs, 7500);
  assert.strictEqual(info.lengthMs, 8000);
  assert.strictEqual(info.bpm, 120);
  assert.strictEqual(info.beatsPerBar, 3);
  assert.deepStrictEqual(info.marks, ['Refrain']);
  assert.ok(info.loopMarkers);
  assert.deepStrictEqual([...info.used.keys()].sort(), ['0:5', '128:0']);
  assert.strictEqual(buffer.readUInt32LE(16), 1500);
  assert.strictEqual(buffer.readUInt16LE(30), 3);
  const ev = events(buffer);
  const loop = ev.findIndex((e) => e[1] === 0xf2);
  assert.strictEqual(ev[loop][0], 1500);
  // the loop offset points behind LOOPSTART, right at the next delta
  const loopOffset = buffer.readUInt32LE(12);
  assert.strictEqual(buffer[32 + loopOffset - 1], 0xf2);
  // channel state at the loop start: program, volume, sustain
  const snap = ev.slice(loop + 1, loop + 7);
  assert.deepStrictEqual(snap.map((e) => e[1]), [0x20, 0x30, 0x40, 0x50, 0x70, 0x60]);
  assert.deepStrictEqual([...snap[0].slice(2)], [0, 5]);
  assert.strictEqual(snap[1][2], 90);
  assert.strictEqual(snap[5][2], 1);
  assert.ok(snap.every((e) => e[0] === 1500));
  // beats every 500 ms, bar every third; a bend of +4096 = +100 cents at the default range
  const beats = ev.filter((e) => e[1] === 0xf0);
  assert.deepStrictEqual(beats.slice(0, 4).map((e) => [e[0], e[2], e[3]]), [[0, 0, 3], [500, 1, 3], [1000, 2, 3], [1500, 0, 3]]);
  const bend = ev.find((e) => e[1] === 0x70 && e[0] > 1500);
  assert.strictEqual(bend[2] | (bend[3] << 8), 100);
  assert.ok(ev.some((e) => e[1] === 0xf1 && e[0] === 3000 && e[2] === 0));
  const end = ev.findIndex((e) => e[1] === 0xf3);
  assert.strictEqual(ev[end][0], 7500);
  assert.ok(ev.slice(end).every((e) => e[1] !== 0x1c || e[0] >= 7500), 'nach dem Schleifenende nur Noten ab 7,5 s');
  assert.strictEqual(ev[ev.length - 1][1], 0xff);
});

test('MIDI-Song: Tempowechsel, Laufstatus, ohne Marker ganz wiederholen', () => {
  // running status: two note ons with one status byte, then note on with velocity 0
  const trk = [0, 0x90, 60, 100, 48, 62, 100, 48, 60, 0, 0, 62, 0, 0, 0xff, 0x2f, 0];
  const mtrk = Buffer.concat([Buffer.from('MTrk'), Buffer.from([0, 0, 0, trk.length]), Buffer.from(trk)]);
  const tempo = [0, 0xff, 0x51, 3, 0x0f, 0x42, 0x40, 0, 0xff, 0x2f, 0];   // 1 000 000 us = 60 BPM
  const ttrk = Buffer.concat([Buffer.from('MTrk'), Buffer.from([0, 0, 0, tempo.length]), Buffer.from(tempo)]);
  const head = Buffer.from([0x4d, 0x54, 0x68, 0x64, 0, 0, 0, 6, 0, 1, 0, 2, 0, 96]);
  const { buffer, info } = midi.buildSong(Buffer.concat([head, ttrk, mtrk]));
  assert.strictEqual(info.bpm, 60);
  assert.strictEqual(info.lengthMs, 1000);
  assert.strictEqual(info.loopStartMs, 0);
  assert.ok(!info.loopMarkers);
  assert.strictEqual(info.maxNotes, 2);
  const ev = events(buffer);
  assert.deepStrictEqual(ev.filter((e) => e[1] === 0x10).map((e) => e[0]), [0, 500]);
  assert.deepStrictEqual(ev.filter((e) => e[1] === 0x00).map((e) => e[0]), [1000, 1000]);
  assert.strictEqual(buffer.readUInt32LE(12), 2, 'Schleife direkt hinter LOOPSTART am Anfang');
  assert.throws(() => midi.buildSong(Buffer.from('RIFF0000')), /MIDI/);
});

test('assets.h: Makros für SoundFont-Bänke und MIDI-Songs', () => {
  const bank = { id: 'band', type: 'sfont', source: 'assets/band.sf2', embed: true, disc: false, discName: 'BAND.SBK', options: { rate: 22050 } };
  const tune = { id: 'titel', type: 'midi', source: 'assets/titel.mid', embed: true, disc: false, discName: 'TITEL.SNG', options: {} };
  const header = assets.generateHeader([
    { asset: bank, meta: { presets: [{ bank: 0, program: 0, name: 'Spieluhr' }, { bank: 128, program: 0, name: 'Kit */ Ä' }], samples: 3, spuBytes: 40960 } },
    { asset: tune, meta: { lengthMs: 32000, loopStartMs: 4000, loopEndMs: 32000, bpm: 144, marks: ['Refrain', 'refrain'] } },
  ]);
  assert.match(header, /#define ASSET_BAND_SPU 40960/);
  assert.match(header, /Schlagzeug 0: Kit  \? \*\//);
  assert.match(header, /#define ASSET_TITEL_MS 32000/);
  assert.match(header, /#define ASSET_TITEL_LOOP_MS 4000/);
  assert.match(header, /#define ASSET_TITEL_BPM 144/);
  assert.match(header, /#define ASSET_TITEL_MARK_REFRAIN 0/);
  assert.match(header, /#define ASSET_TITEL_MARK_REFRAIN_ 1/);
  assert.strictEqual(assets.suggestType('x/a.sf2'), 'sfont');
  assert.strictEqual(assets.suggestType('x/a.MID'), 'midi');
});
