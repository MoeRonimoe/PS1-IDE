'use strict';
// Audio/video conversion through psxavenc (VAG, XA, STR).
const fs = require('fs');
const { run } = require('../util');
const { tr } = require('../i18n');

const VAG_RATES = [44100, 32000, 22050, 18900, 11025, 8000];

function vagArgs(opts) {
  const args = ['-t', 'vag', '-f', String(opts.rate || 22050)];
  if (opts.loop) args.push('-l', '0');
  return args;
}

function xaArgs(opts) {
  return [
    '-t', 'xa',
    '-f', String(opts.rate || 37800),
    '-c', String(opts.channels || 2),
    '-b', '4',
    '-F', String(opts.file ?? 1),
    '-C', String(opts.channel ?? 0),
  ];
}

function strArgs(opts) {
  const w = opts.width || 320;
  const h = opts.height || 240;
  const args = [
    '-t', 'str',
    '-v', opts.codec || 'v2',
    '-s', `${w}x${h}`,
    '-r', String(opts.fps || 15),
    '-x', String(opts.speed || 2),
    '-f', String(opts.rate || 37800),
    '-c', String(opts.channels || 2),
    '-b', '4',
  ];
  if (opts.stretch) args.push('-I');
  return args;
}

/**
 * Count video frames and read the frame size of a .str file with 2336-byte sectors
 * (8-byte CD-XA subheader followed by the sector payload).
 */
function inspectStr(buf, sectorSize = 2336) {
  const headerOffset = sectorSize === 2352 ? 24 : sectorSize === 2336 ? 8 : 0;
  let maxFrame = 0;
  let width = 0;
  let height = 0;
  let videoSectors = 0;
  let audioSectors = 0;
  for (let pos = 0; pos + sectorSize <= buf.length; pos += sectorSize) {
    const submode = sectorSize === 2048 ? 0x08 : buf[pos + (sectorSize === 2352 ? 18 : 2)];
    if (submode & 0x04) {
      audioSectors++;
      continue;
    }
    const d = pos + headerOffset;
    if (buf.readUInt16LE(d) !== 0x0160) continue; // not an MDEC video chunk
    videoSectors++;
    const frame = buf.readUInt32LE(d + 8);
    if (frame > maxFrame) maxFrame = frame;
    width = buf.readUInt16LE(d + 16);
    height = buf.readUInt16LE(d + 18);
  }
  return { frames: maxFrame, width, height, videoSectors, audioSectors };
}

async function psxavenc(exe, args, src, out, { log, signal } = {}) {
  const res = await run(exe, [...args, src, out], {
    signal,
    onStderr: (t) => log && log(t),
    onStdout: (t) => log && log(t),
  });
  if (res.code !== 0) {
    throw new Error(tr('psxavenc ist mit Code {code} fehlgeschlagen:\n{output}', { code: res.code, output: (res.stderr || res.stdout).trim() }));
  }
}

async function convertVag(exe, src, out, opts, ctx) {
  await psxavenc(exe, vagArgs(opts), src, out, ctx);
  return { size: fs.statSync(out).size };
}

const XA_SECTOR = 2336; // 8-byte subheader + 2324 bytes payload + 4-byte EDC (Mode 2 Form 2)

const EDC_TABLE = (() => {
  const t = new Uint32Array(256);
  for (let i = 0; i < 256; i++) {
    let e = i;
    for (let k = 0; k < 8; k++) e = (e >>> 1) ^ (e & 1 ? 0xd8018001 : 0);
    t[i] = e >>> 0;
  }
  return t;
})();

/** CD-ROM EDC (CRC32 variant) over subheader + payload of a 2336-byte sector. */
function sectorEdc(buf, start) {
  let e = 0;
  for (let i = start; i < start + XA_SECTOR - 4; i++) e = (e >>> 8) ^ EDC_TABLE[(e ^ buf[i]) & 0xff];
  return e >>> 0;
}

/**
 * Distance between two audio sectors of one XA stream when the drive reads at double speed
 * (150 sectors/s). A 4-bit sector holds 4032 samples (mono) or 2016 per channel (stereo).
 * 37800 Hz stereo = 8, mono = 16; 18900 Hz stereo = 16, mono = 32.
 */
function xaStride(rate = 37800, channels = 2) {
  const samples = channels === 1 ? 4032 : 2016;
  return Math.max(1, Math.round((150 * samples) / rate));
}

function writeSubheader(buf, pos, file, channel, submode, coding) {
  for (const o of [0, 4]) {
    buf[pos + o] = file;
    buf[pos + o + 1] = channel;
    buf[pos + o + 2] = submode;
    buf[pos + o + 3] = coding;
  }
}

/**
 * psxavenc writes the audio sectors back to back. The drive however plays one sector every
 * <stride> sectors, so the stream gets spread out: audio sector, then stride-1 silent filler
 * sectors on another channel (skipped by the CdlSetfilter filter). The end of the stream gets a
 * data sector (EOF), which the drive hands to the CPU: ps1lib music notices it and loops/stops.
 * After that one more stride of filler gives the player time before the next file starts.
 */
function interleaveXa(buf, { rate, channels, file = 1, channel = 0 } = {}) {
  const count = Math.floor(buf.length / XA_SECTOR);
  if (!count) throw new Error(tr('psxavenc hat keine XA-Sektoren erzeugt.'));
  const stride = xaStride(rate, channels);
  const total = (count + 2) * stride;
  const out = Buffer.alloc(total * XA_SECTOR);
  const coding = buf[3];
  const filler = channel === 31 ? 30 : 31;
  for (let s = 0; s < total; s++) {
    const pos = s * XA_SECTOR;
    const audio = s % stride === 0 ? s / stride : -1;
    if (audio >= 0 && audio < count) {
      buf.copy(out, pos, audio * XA_SECTOR, (audio + 1) * XA_SECTOR);
      out[pos + 2] &= ~0x81; // clear EOF/EOR: the player decides where the stream ends
      out[pos + 6] &= ~0x81;
    } else if (s === count * stride) {
      writeSubheader(out, pos, file, channel, 0x80 | 0x20 | 0x08, 0); // EOF | Form 2 | data
    } else {
      writeSubheader(out, pos, file, filler, 0x40 | 0x20 | 0x04, coding); // real-time audio, silent
    }
    out.writeUInt32LE(sectorEdc(out, pos), pos + XA_SECTOR - 4);
  }
  return { buffer: out, stride, sectors: total, audioSectors: count };
}

async function convertXa(exe, src, out, opts, ctx) {
  await psxavenc(exe, xaArgs(opts), src, out, ctx);
  const { buffer, stride, sectors, audioSectors } = interleaveXa(fs.readFileSync(out), opts);
  fs.writeFileSync(out, buffer);
  const seconds = (audioSectors * (opts.channels === 1 ? 4032 : 2016)) / (opts.rate || 37800);
  return { size: buffer.length, stride, sectors, audioSectors, seconds: Math.round(seconds * 10) / 10 };
}

async function convertStr(exe, src, out, opts, ctx) {
  await psxavenc(exe, strArgs(opts), src, out, ctx);
  const buf = fs.readFileSync(out);
  return { size: buf.length, ...inspectStr(buf, 2336) };
}

module.exports = { VAG_RATES, vagArgs, xaArgs, strArgs, inspectStr, xaStride, interleaveXa, sectorEdc, convertVag, convertXa, convertStr };
