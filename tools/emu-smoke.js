#!/usr/bin/env node
'use strict';
/*
 * Smoke test: build a project, boot it in PCSX-Redux (headless), optionally press buttons,
 * and save a screenshot as PNG.
 *
 *   node tools/emu-smoke.js <projekt> <out.png> [--frames 480] [--press 120:14,180:6] [--timeout 90] [--emu path]
 *
 * The BIOS boot takes about 300-400 frames before the program starts.
 *
 * --press frame:button[:frames held] (default 4 frames), e.g. 600:14:400 holds CROSS. Several presses:
 * comma-separated or repeat --press.
 * Button bits: 3 START, 4 UP, 5 RIGHT, 6 DOWN, 7 LEFT, 12 TRIANGLE, 13 CIRCLE, 14 CROSS, 15 SQUARE
 *
 * Debugging: SMOKE_VERBOSE=1 prints the emulator output, SMOKE_ARGS="-logfile C:/x/emu.log" passes extra
 * emulator arguments (the log shows BIOS messages such as "Unimplemented ... syscall").
 */
const fs = require('fs');
const path = require('path');
const { spawn, spawnSync } = require('child_process');
const { Settings } = require('../src/main/settings');
const { Toolchain } = require('../src/main/toolchain');
const { Builder } = require('../src/main/builder');
const { loadProject } = require('../src/main/project');
const { encodePng } = require('../src/main/convert/png');

function arg(name, def) {
  const i = process.argv.indexOf(name);
  return i > 0 ? process.argv[i + 1] : def;
}

async function main() {
  const [projectDir, outPng] = process.argv.slice(2);
  // several screenshots: --frames 450,500,550 -> out-450.png, out-500.png, ... (all in one emulator run)
  const shots = String(arg('--frames', 480)).split(',').map(Number).sort((a, b) => a - b);
  const presses = process.argv
    .flatMap((a, i) => (process.argv[i - 1] === '--press' ? a.split(',') : []))
    .filter(Boolean)
    .map((p) => p.split(':').map(Number))
    .map(([f, b, d]) => [f, b, d || 4]);

  const settings = new Settings();
  const toolchain = new Toolchain(settings);
  const project = await loadProject(path.resolve(projectDir));
  const builder = new Builder({ toolchain, resourcesDir: path.join(__dirname, '..', 'resources') });
  const buildConfig = process.argv.includes('--release') ? 'release' : 'debug';
  const res = await builder.build(project, { log: () => {}, buildConfig });
  if (!res.ok) throw new Error('Build fehlgeschlagen:\n' + res.diagnostics.map((d) => d.message).join('\n'));

  const emu = arg('--emu') || toolchain.require(['pcsxredux']).pcsxredux;
  const work = path.join(settings.dataDir, 'smoke');
  fs.mkdirSync(work, { recursive: true });
  const images = await screenshots(emu, work, res.outputs.cue, shots, presses);
  for (const n of shots) {
    const file = shots.length > 1 ? outPng.replace(/(\.png)?$/i, `-${n}.png`) : outPng;
    const img = images[n];
    if (!img) throw new Error(`Kein Screenshot bei Frame ${n} (Emulator-Exit-Code ${images.code}).`);
    fs.writeFileSync(file, encodePng({ width: img.w, height: img.h, rgba: img.rgba }));
    console.log(`Screenshot ${img.w}x${img.h} (${img.bpp * 8} bpp) → ${file}`);
  }
}

async function screenshots(emu, work, cue, shots, presses) {
  const base = path.join(work, 'shot').replace(/\\/g, '/');
  const last = shots[shots.length - 1];
  // The listener must be global: a local one gets garbage-collected and silently stops firing
  // (or crashes LuaJIT), which looked like PCSX-Redux "hanging".
  const lua = `
local frames = 0
local shots = { ${shots.map((n) => `[${n}] = true`).join(', ')} }
local presses = { ${presses.map(([f, b, d]) => `{${f}, ${b}, ${d}}`).join(', ')} }
local pad = PCSX.SIO0.slots[1].pads[1]
smokeListener = PCSX.Events.createEventListener('GPU::Vsync', function()
  frames = frames + 1
  for _, p in ipairs(presses) do
    if frames == p[1] then pad.setOverride(p[2]) end
    if frames == p[1] + p[3] then pad.clearOverride(p[2]) end
  end
  if shots[frames] then
    local ss = PCSX.GPU.takeScreenShot()
    local f = Support.File.open('${base}-' .. frames .. '.raw', 'TRUNCATE')
    f:write(ss.data)
    f:close()
    local m = Support.File.open('${base}-' .. frames .. '.txt', 'TRUNCATE')
    m:write(tostring(ss.width) .. ' ' .. tostring(ss.height))
    m:close()
  end
  if frames == ${last} then PCSX.quit(0) end
end)
`;
  const luaFile = path.join(work, 'smoke.lua');
  fs.writeFileSync(luaFile, lua);
  for (const n of shots) for (const ext of ['.raw', '.txt']) fs.rmSync(`${base}-${n}${ext}`, { force: true });

  const bios = path.join(path.dirname(emu), 'openbios.bin');
  const args = ['-portable', work, '-cli', '-run', '-fastboot', '-iso', cue, '-dofile', luaFile];
  if (fs.existsSync(bios)) args.push('-bios', bios);
  if (process.env.SMOKE_VERBOSE) args.push('-stdout');
  if (process.env.SMOKE_ARGS) args.push(...process.env.SMOKE_ARGS.split(' '));
  const code = await new Promise((resolve) => {
    const child = spawn(emu, args, { cwd: work });
    let out = '';
    child.stdout.on('data', (d) => (out += d));
    child.stderr.on('data', (d) => (out += d));
    // pcsx-redux.exe is only a launcher: kill the whole tree, or pcsx-redux.main keeps the image locked
    const timer = setTimeout(() => {
      if (process.platform === 'win32') spawnSync('taskkill', ['/PID', String(child.pid), '/T', '/F']);
      else child.kill();
    }, Number(arg('--timeout', 90)) * 1000);
    child.on('exit', (c) => {
      clearTimeout(timer);
      if (process.env.SMOKE_VERBOSE) console.log(out);
      resolve(c);
    });
  });
  const images = { code };
  for (const n of shots) {
    if (!fs.existsSync(`${base}-${n}.raw`) || !fs.existsSync(`${base}-${n}.txt`)) continue;
    const [w, h] = fs.readFileSync(`${base}-${n}.txt`, 'utf8').trim().split(/\s+/).map(Number);
    const raw = fs.readFileSync(`${base}-${n}.raw`);
    const rgba = new Uint8Array(w * h * 4);
    const bpp = raw.length / (w * h);
    for (let i = 0; i < w * h; i++) {
      if (bpp >= 3) {
        rgba.set([raw[i * 3], raw[i * 3 + 1], raw[i * 3 + 2], 255], i * 4);
      } else {
        const c = raw.readUInt16LE(i * 2);
        rgba.set([((c & 31) * 255) / 31, (((c >> 5) & 31) * 255) / 31, (((c >> 10) & 31) * 255) / 31, 255], i * 4);
      }
    }
    images[n] = { w, h, bpp, rgba };
  }
  return images;
}

main().catch((err) => {
  console.error(err.message);
  process.exit(1);
});
