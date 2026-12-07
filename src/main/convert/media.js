'use strict';
// Audio/video conversion through psxavenc (VAG, XA, STR).
const fs = require('fs');
const { run } = require('../util');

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
    throw new Error(`psxavenc ist mit Code ${res.code} fehlgeschlagen:\n${(res.stderr || res.stdout).trim()}`);
  }
}

async function convertVag(exe, src, out, opts, ctx) {
  await psxavenc(exe, vagArgs(opts), src, out, ctx);
  return { size: fs.statSync(out).size };
}

async function convertXa(exe, src, out, opts, ctx) {
  await psxavenc(exe, xaArgs(opts), src, out, ctx);
  return { size: fs.statSync(out).size };
}

async function convertStr(exe, src, out, opts, ctx) {
  await psxavenc(exe, strArgs(opts), src, out, ctx);
  const buf = fs.readFileSync(out);
  return { size: buf.length, ...inspectStr(buf, 2336) };
}

module.exports = { VAG_RATES, vagArgs, xaArgs, strArgs, inspectStr, convertVag, convertXa, convertStr };
