// XA interleaving (sector layout, EDC) and the XA macros in assets.h.
'use strict';
const test = require('node:test');
const assert = require('node:assert');
const media = require('../src/main/convert/media');
const assets = require('../src/main/assets');

const S = 2336;

/** n audio sectors like psxavenc writes them (submode 0x64, EOF on the last one). */
function fakeXa(n, coding = 0x01) {
  const buf = Buffer.alloc(n * S);
  for (let i = 0; i < n; i++) {
    const p = i * S;
    const sub = i === n - 1 ? 0xe4 : 0x64;
    buf.set([1, 0, sub, coding, 1, 0, sub, coding], p);
    buf.fill(i + 1, p + 8, p + 8 + 2304);
  }
  return buf;
}

test('XA-Abstand: 4 Bit, doppelte Geschwindigkeit', () => {
  assert.strictEqual(media.xaStride(37800, 2), 8);
  assert.strictEqual(media.xaStride(37800, 1), 16);
  assert.strictEqual(media.xaStride(18900, 2), 16);
  assert.strictEqual(media.xaStride(18900, 1), 32);
});

test('EDC wie im CD-Standard (Prüfwert aus psxavenc)', () => {
  const sector = Buffer.alloc(S);
  sector.set([1, 0, 0x64, 1, 1, 0, 0x64, 1]);
  const a = media.sectorEdc(sector, 0);
  sector[100] = 1;
  assert.notStrictEqual(media.sectorEdc(sector, 0), a);
  assert.strictEqual(media.sectorEdc(Buffer.alloc(S), 0), 0);
});

test('XA-Interleaving: Audio-Sektor alle <stride> Sektoren, Füller, Ende-Markierung', () => {
  const src = fakeXa(3);
  const { buffer, stride, sectors, audioSectors } = media.interleaveXa(src, { rate: 37800, channels: 2, file: 1, channel: 2 });
  assert.strictEqual(stride, 8);
  assert.strictEqual(audioSectors, 3);
  assert.strictEqual(sectors, (3 + 2) * 8);
  assert.strictEqual(buffer.length, sectors * S);
  const sub = (s) => [...buffer.subarray(s * S, s * S + 4)];
  for (let s = 0; s < sectors; s++) {
    const [file, chan, mode, coding] = sub(s);
    assert.strictEqual(buffer.readUInt32LE(s * S + S - 4), media.sectorEdc(buffer, s * S), `EDC Sektor ${s}`);
    assert.strictEqual(file, 1);
    if (s % 8 === 0 && s / 8 < 3) {
      assert.strictEqual(mode, 0x64, 'Audio ohne EOF');
      assert.strictEqual(buffer[s * S + 8], s / 8 + 1, 'Audiodaten in Reihenfolge');
    } else if (s === 24) {
      assert.deepStrictEqual([chan, mode], [2, 0xa8], 'Daten-Sektor mit EOF am Ende');
    } else {
      assert.deepStrictEqual([chan, mode, coding], [31, 0x64, 1], `Füller ${s}`);
      assert.strictEqual(buffer[s * S + 8], 0, 'Füller ist still');
    }
  }
  // channel 31 needs another filler channel
  const c31 = media.interleaveXa(fakeXa(1), { rate: 37800, channels: 1, channel: 31 });
  assert.strictEqual(c31.stride, 16);
  assert.strictEqual(c31.buffer[S + 1], 30);
});

test('assets.h: XA-Makros für ps1lib/music', () => {
  const asset = { id: 'music', type: 'xa', source: 'assets/music.wav', embed: false, disc: true, discName: 'MUSIC.XA', options: { rate: 37800, channels: 1, file: 1, channel: 0 } };
  const header = assets.generateHeader([{ asset, meta: { sectors: 1840, seconds: 12 } }]);
  assert.match(header, /#define DISC_MUSIC "\\\\MUSIC\.XA;1"/);
  assert.match(header, /#define XA_MUSIC_SECTORS 1840/);
  assert.match(header, /#define XATRACK_MUSIC \{ "\\\\MUSIC\.XA;1", 1, 0, 1840 \}/);
  assert.match(header, /12 s \*\//);
});

test('assets.h: VIDEO-Makro für ps1lib/video', () => {
  const asset = { id: 'intro', type: 'str', source: 'assets/intro.mp4', embed: false, disc: true, discName: 'INTRO.STR', options: { width: 320, height: 240 } };
  const header = assets.generateHeader([{ asset, meta: { width: 320, height: 240, frames: 45 } }]);
  assert.match(header, /#define VIDEO_INTRO \{ "\\\\INTRO\.STR;1", 320, 240, 45 \}/);
  assert.match(header, /#define STRFILE_INTRO /);
});
