// Renders the intro video of the game template (320x240, 15 fps, ~3 s, with a jingle) from the
// template's own sprites and encodes it with ffmpeg as MP4. The IDE turns it into STR when building.
//   node tools/gen-assets/intro.js <out.mp4> [--ffmpeg <path to ffmpeg>]
'use strict';
const fs = require('fs');
const os = require('os');
const path = require('path');
const { spawnSync } = require('child_process');
const { decodePng } = require('../../src/main/convert/png');

const W = 320;
const H = 240;
const FPS = 15;
const FRAMES = 48;
const BG = [18, 14, 44]; // same as gfx_set_clear_color() in the template
const ASSETS = path.join(__dirname, '..', '..', 'resources', 'templates', 'psyq-game', 'assets');

const player = decodePng(fs.readFileSync(path.join(ASSETS, 'player.png')));
const star = decodePng(fs.readFileSync(path.join(ASSETS, 'star.png')));

// 5x7 pixel font, only the letters of the title
const FONT = {
  S: ['.###.', '#...#', '#....', '.###.', '....#', '#...#', '.###.'],
  T: ['#####', '..#..', '..#..', '..#..', '..#..', '..#..', '..#..'],
  A: ['.###.', '#...#', '#...#', '#####', '#...#', '#...#', '#...#'],
  R: ['####.', '#...#', '#...#', '####.', '#.#..', '#..#.', '#...#'],
  C: ['.###.', '#...#', '#....', '#....', '#....', '#...#', '.###.'],
  H: ['#...#', '#...#', '#...#', '#####', '#...#', '#...#', '#...#'],
  E: ['#####', '#....', '#....', '####.', '#....', '#....', '#####'],
};
const TITLE = 'STAR CATCHER';

let seed = 777;
const rnd = () => (seed = (seed * 1103515245 + 12345) & 0x7fffffff) / 0x7fffffff;

/** Draws an RGBA sprite scaled (nearest neighbour) with its centre at (cx, cy). */
function blit(frame, img, cx, cy, scale, alpha = 1) {
  const w = Math.round(img.width * scale);
  const h = Math.round(img.height * scale);
  const x0 = Math.round(cx - w / 2);
  const y0 = Math.round(cy - h / 2);
  for (let y = 0; y < h; y++) {
    const py = y0 + y;
    if (py < 0 || py >= H) continue;
    const sy = Math.min(img.height - 1, Math.floor(y / scale));
    for (let x = 0; x < w; x++) {
      const px = x0 + x;
      if (px < 0 || px >= W) continue;
      const sx = Math.min(img.width - 1, Math.floor(x / scale));
      const s = (sy * img.width + sx) * 4;
      const a = (img.rgba[s + 3] / 255) * alpha;
      if (a <= 0) continue;
      const d = (py * W + px) * 3;
      for (let c = 0; c < 3; c++) frame[d + c] = Math.round(frame[d + c] * (1 - a) + img.rgba[s + c] * a);
    }
  }
}

function text(frame, str, cx, cy, scale, visible, color) {
  const width = str.length * 6 * scale - scale;
  let x = Math.round(cx - width / 2);
  for (let i = 0; i < str.length && i < visible; i++, x += 6 * scale) {
    const glyph = FONT[str[i]];
    if (!glyph) continue;
    glyph.forEach((row, gy) => {
      for (let gx = 0; gx < 5; gx++) {
        if (row[gx] !== '#') continue;
        for (let yy = 0; yy < scale; yy++) {
          for (let xx = 0; xx < scale; xx++) {
            // drop shadow, then the letter
            for (const [ox, oy, col] of [[scale, scale, [60, 20, 90]], [0, 0, color]]) {
              const px = x + gx * scale + xx + ox;
              const py = Math.round(cy) + gy * scale + yy + oy;
              if (px < 0 || px >= W || py < 0 || py >= H) continue;
              frame.set(col, (py * W + px) * 3);
            }
          }
        }
      }
    });
  }
}

// stars fly out of the centre
const stars = Array.from({ length: 70 }, () => ({ a: rnd() * Math.PI * 2, z: 0.15 + rnd() * 1.6, s: 0.5 + rnd() * 0.5 }));

function render(n) {
  const t = n / FPS;
  const frame = Buffer.alloc(W * H * 3);
  for (let i = 0; i < W * H; i++) frame.set(BG, i * 3);
  for (const s of stars) {
    s.z -= 0.045;
    if (s.z < 0.08) s.z += 1.7;
    const r = 18 / s.z;
    const x = W / 2 + Math.cos(s.a) * r * 4;
    const y = H / 2 + Math.sin(s.a) * r * 3;
    blit(frame, star, x, y, Math.min(2.2, s.s * (0.25 + 0.5 / s.z)), Math.min(1, (1.8 - s.z) * 1.2));
  }
  // the hero zooms in with a small bounce, then bobs like on the title screen
  const zt = Math.min(1, Math.max(0, (t - 0.3) / 0.9));
  const zoom = zt < 1 ? 4.2 * (1 - Math.pow(1 - zt, 3)) * (1 + 0.15 * Math.sin(zt * Math.PI)) : 4;
  if (zoom > 0.05) blit(frame, player, W / 2, 100 + (t > 1.4 ? ((n >> 2) & 1) * 3 : 0), zoom);
  // title letter by letter
  const letters = Math.floor((t - 1.3) * 14);
  if (letters > 0) text(frame, TITLE, W / 2, 176, 3, letters, [255, 214, 64]);
  // fade in from black
  const fade = Math.min(1, n / 4);
  if (fade < 1) for (let i = 0; i < frame.length; i++) frame[i] = Math.round(frame[i] * fade);
  return frame;
}

// jingle: rising arpeggio, then a held chord (pulse waves like the music loop)
function jingle(seconds) {
  const RATE = 22050;
  const out = new Float32Array(Math.round(seconds * RATE));
  const midi = (m) => 440 * Math.pow(2, (m - 69) / 12);
  const note = (start, len, m, gain, duty) => {
    let ph = 0;
    const s0 = Math.round(start * RATE);
    for (let i = 0; i < len * RATE && s0 + i < out.length; i++) {
      const t = i / RATE;
      ph += midi(m) / RATE;
      const env = Math.min(1, t / 0.005) * Math.exp(-t * (len > 1 ? 1.2 : 6)) * Math.min(1, (len - t) / 0.05);
      out[s0 + i] += (ph % 1 < duty ? 1 : -1) * env * gain;
    }
  };
  [69, 72, 76, 81, 84, 88].forEach((m, i) => note(0.3 + i * 0.12, 0.25, m, 0.18, 0.25));
  [57, 64, 69, 72, 76].forEach((m) => note(1.1, 2.0, m, 0.09, 0.5));
  [45].forEach((m) => note(1.1, 2.0, m, 0.2, 0.5));
  let peak = 0;
  for (const v of out) peak = Math.max(peak, Math.abs(v));
  const data = Buffer.alloc(out.length * 2);
  out.forEach((v, i) => data.writeInt16LE(Math.round((v / peak) * 0.8 * 32767), i * 2));
  const h = Buffer.alloc(44);
  h.write('RIFF', 0);
  h.writeUInt32LE(36 + data.length, 4);
  h.write('WAVEfmt ', 8);
  h.writeUInt32LE(16, 16);
  h.writeUInt16LE(1, 20);
  h.writeUInt16LE(1, 22);
  h.writeUInt32LE(RATE, 24);
  h.writeUInt32LE(RATE * 2, 28);
  h.writeUInt16LE(2, 32);
  h.writeUInt16LE(16, 34);
  h.write('data', 36);
  h.writeUInt32LE(data.length, 40);
  return Buffer.concat([h, data]);
}

const out = process.argv[2];
if (!out) {
  console.error('Aufruf: node tools/gen-assets/intro.js <out.mp4> [--ffmpeg <pfad>]');
  process.exit(1);
}
const fi = process.argv.indexOf('--ffmpeg');
const ffmpeg = fi > 0 ? process.argv[fi + 1] : process.env.FFMPEG || 'ffmpeg';
const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'ps1intro-'));
try {
  const frames = Buffer.concat(Array.from({ length: FRAMES }, (_, n) => render(n)));
  fs.writeFileSync(path.join(tmp, 'frames.rgb'), frames);
  fs.writeFileSync(path.join(tmp, 'jingle.wav'), jingle(FRAMES / FPS));
  const res = spawnSync(ffmpeg, [
    '-v', 'error', '-y',
    '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-s', `${W}x${H}`, '-r', String(FPS), '-i', path.join(tmp, 'frames.rgb'),
    '-i', path.join(tmp, 'jingle.wav'),
    // full range (0-255): psxavenc 0.3 ignores the range flag and reads every video as full range,
    // a normal TV-range MP4 would come out with grey blacks and pale colours
    '-vf', 'scale=out_range=pc', '-c:v', 'libx264', '-crf', '16', '-pix_fmt', 'yuvj420p', '-color_range', 'pc',
    '-c:a', 'aac', '-b:a', '96k', '-shortest', out,
  ], { stdio: 'inherit' });
  if (res.status !== 0) throw new Error('ffmpeg ist fehlgeschlagen' + (res.error ? ': ' + res.error.message : ''));
  console.log(`${out}: ${FRAMES} Bilder, ${(FRAMES / FPS).toFixed(1)} s`);
} finally {
  fs.rmSync(tmp, { recursive: true, force: true });
}
