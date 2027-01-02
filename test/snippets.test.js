'use strict';
// Compiles every snippet (with default placeholder values) against its SDK (PSYQ + ps1lib or
// PSn00bSDK) using the real toolchain.
const test = require('node:test');
const assert = require('node:assert');
const fs = require('fs');
const os = require('os');
const path = require('path');
const { Settings } = require('../src/main/settings');
const { Toolchain } = require('../src/main/toolchain');
const { run, EXE } = require('../src/main/util');

const ROOT = path.join(__dirname, '..');
const SNIPPET_DIR = path.join(ROOT, 'resources', 'snippets');
const snippets = fs
  .readdirSync(SNIPPET_DIR)
  .filter((f) => f.endsWith('.json'))
  .flatMap((f) => JSON.parse(fs.readFileSync(path.join(SNIPPET_DIR, f), 'utf8')).map((s) => ({ sdk: /^psn00b/.test(f) ? 'psn00bsdk' : 'psyq', ...s })));

// stand-in for the generated build/gen/assets.h (names used by the snippets' default values)
const ASSET_NAMES = ['player_tim', 'tiles_tim', 'jump_vag', 'car_psm', 'crate_psm', 'crate_tex_tim', 'flag_psm', 'hero_psm', 'tree_psm',
  'tree_low_psm', 'plane_psm', 'prop_psm', 'cloud_tex_tim', 'engine_vag', 'sky_tim', 'atlas_tim', 'level_lvl', 'gun_psm', 'hero_low_psm',
  'far_tim', 'near_tim', 'band_sbk', 'titel_sng'];
const ASSETS_H = [
  '#ifndef ASSETS_H',
  '#define ASSETS_H',
  ...ASSET_NAMES.map((n) =>
    `extern unsigned long _binary_${n}_start[];\n#define ASSET_${n.replace(/_(tim|vag|psm|lvl|sbk|sng)$/, '').toUpperCase()} _binary_${n}_start`),
  '#define XATRACK_MUSIC { "\\\\MUSIC.XA;1", 1, 0, 1840 }',
  '#define VIDEO_INTRO { "\\\\INTRO.STR;1", 320, 240, 100 }',
  '#define DISC_LEVEL1 "\\\\LEVEL1.BIN;1"',
  '#define DISC_COUNT 2',
  '#define DISC_VOLUME "MYGAME"',
  '#endif',
  '',
].join('\n');

function expand(text) {
  // ${1:default} -> default, $0 / ${1} -> ''
  let prev;
  do {
    prev = text;
    text = text.replace(/\$\{\d+:([^{}]*)\}/g, '$1');
  } while (text !== prev);
  return text.replace(/\$\{\d+\}/g, '').replace(/\$\d+/g, '');
}

// "requires": the snippet uses the globals of another one (e.g. ps1levelshot needs lvl and eye
// from ps1level), so compile it together with that one's globals and setup. The other one may
// itself require a third (ps1tacai -> ps1damage -> ps1danger -> ps1reach -> ps1board).
const byId = new Map(snippets.map((s) => [s.id, s]));
function chainOf(s) {
  const chain = [];
  for (let c = s; c && !chain.includes(c); c = c.requires ? byId.get(c.requires) : null) chain.unshift(c);
  return chain;
}
function globalsOf(s) {
  return chainOf(s).map((c) => (c.globals ? expand(c.globals) + '\n' : '')).join('');
}
function setupOf(s) {
  return chainOf(s).map((c) => c.setup).filter(Boolean).map(expand).join('\n');
}

test('Snippets: "requires" nennt vorhandene Snippets', () => {
  for (const s of snippets) if (s.requires) assert.ok(byId.has(s.requires), `${s.id} braucht unbekanntes ${s.requires}`);
});

const PRELUDE = `#include <sys/types.h>
#include <libgte.h>
#include <libgpu.h>
#include <libetc.h>
#include <libcd.h>
#include <libspu.h>
#include "ps1lib/gfx.h"
#include "ps1lib/pad.h"
#include "ps1lib/menu.h"
#include "ps1lib/sound.h"
#include "ps1lib/r3d.h"
#include "ps1lib/skel.h"
#include "ps1lib/hud.h"
#include "ps1lib/music.h"
#include "ps1lib/seq.h"
#include "ps1lib/video.h"
#include "ps1lib/card.h"
#include "ps1lib/pano.h"
#include "ps1lib/level.h"
#include "ps1lib/disc.h"
#include "assets.h"
typedef struct { char FileName[32]; int Xres; int Yres; int NumFrames; } STRFILE;
extern int PlayStr(int xres, int yres, int xpos, int ypos, STRFILE *str);
#define STRFILE_INTRO { "\\\\INTRO.STR;1", 320, 240, 100 }
`;

// PSn00bSDK snippets: the headers, plus what the "Hauptschleife" snippet defines for the others
const PN_PRELUDE = `#include <stdint.h>
#include <stdio.h>
#include <psxgpu.h>
#include <psxgte.h>
#include <psxapi.h>
#include <psxpad.h>
#include <psxspu.h>
#include <psxcd.h>
#include <inline_c.h>
#include "assets.h"
`;
const PN_SKELETON = `#define SCREEN_W 320
#define SCREEN_H 240
#define OT_LEN 16
static uint32_t ot[2][OT_LEN];
static uint8_t *nextpri;
static int db;
`;
const PN_TEXTURE = `typedef struct { uint16_t tpage, clut; uint8_t u, v; uint16_t w, h; } Texture;
static Texture tex;
`;

const settings = new Settings();
const toolchain = new Toolchain(settings);
const gcc = toolchain.resolve('gcc');
const psyq = toolchain.resolve('psyq');
const psn00b = toolchain.resolve('psn00bsdk');

for (const s of snippets.filter((x) => x.sdk === 'psn00bsdk')) {
  const skip = !gcc.found || !psn00b.found ? 'gcc oder PSn00bSDK nicht installiert' : false;
  test(`Snippet ${s.id} kompiliert (PSn00bSDK)`, { skip }, async () => {
    const body = expand(s.body.join('\n'));
    let src;
    if (s.context === 'file') {
      // a complete main.c brings everything itself
      src = PN_PRELUDE + (/\bint main\(/.test(body) ? '' : PN_SKELETON) + body + '\n';
    } else {
      src = PN_PRELUDE + PN_SKELETON + PN_TEXTURE +
        'void snippet_test(void)\n{\n    int x = 0, y = 0;\n' +
        '    ' + body.split('\n').join('\n    ') + '\n    (void)x; (void)y;\n}\n';
    }
    const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'pnsnip-'));
    const file = path.join(dir, `${s.id}.c`);
    fs.writeFileSync(file, src);
    fs.writeFileSync(path.join(dir, 'assets.h'), ASSETS_H);
    const res = await run(path.join(gcc.path, 'mipsel-none-elf-gcc' + EXE), [
      '-fsyntax-only', '-march=r3000', '-msoft-float', '-ffreestanding', '-fno-builtin', '-DPSN00BSDK=1',
      '-Wall', '-Wno-unused-function', '-Wno-unused-variable', '-Werror',
      '-I' + path.join(psn00b.path, 'include', 'libpsn00b'),
      file,
    ], { pathPrepend: [gcc.path] });
    fs.rmSync(dir, { recursive: true, force: true });
    assert.strictEqual(res.code, 0, `${s.id}:\n${res.stderr}\n--- Quelltext ---\n${src}`);
  });
}

for (const s of snippets.filter((x) => x.sdk === 'psyq')) {
  const skip = !gcc.found || !psyq.found ? 'gcc oder PSYQ nicht installiert' : false;
  test(`Snippet ${s.id} kompiliert`, { skip }, async () => {
    const body = expand(s.body.join('\n'));
    let src;
    if (s.context === 'file') {
      src = PRELUDE + globalsOf(s) + body + '\n';
    } else {
      src =
        PRELUDE +
        globalsOf(s) +
        'void snippet_test(void)\n{\n' +
        '    int x = 0, y = 0, score = 0, lives = 3, fadeSteps = 2;\n' +
        '    static GfxTexture tex;\n' +
        (setupOf(s) ? '    ' + setupOf(s).split('\n').join('\n    ') + '\n' : '') +
        '    ' + body.split('\n').join('\n    ') + '\n' +
        '    (void)x; (void)y; (void)score; (void)lives; (void)fadeSteps; (void)tex;\n' +
        '}\n';
    }
    const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'ps1snip-'));
    const file = path.join(dir, `${s.id}.c`);
    fs.writeFileSync(file, src);
    fs.writeFileSync(path.join(dir, 'assets.h'), ASSETS_H);
    const res = await run(path.join(gcc.path, 'mipsel-none-elf-gcc' + EXE), [
      '-fsyntax-only', '-march=mips1', '-msoft-float', '-ffreestanding', '-fno-builtin', '-Werror=implicit-function-declaration',
      '-I' + path.join(psyq.path, 'include'),
      '-I' + path.join(ROOT, 'resources', 'lib'),
      file,
    ], { pathPrepend: [gcc.path] });
    fs.rmSync(dir, { recursive: true, force: true });
    assert.strictEqual(res.code, 0, `${s.id}:\n${res.stderr}\n--- Quelltext ---\n${src}`);
  });
}

// ps1lib snippets marked for both SDKs: also compile them against PSn00bSDK (ps1lib/sdk.h maps the names)
const PN_LIB_PRELUDE = ['gfx', 'pad', 'menu', 'sound', 'r3d', 'skel', 'hud', 'music', 'seq', 'video', 'card', 'pano', 'level', 'disc']
  .map((m) => `#include "ps1lib/${m}.h"`).join('\n') + '\n#include "assets.h"\n';
for (const s of snippets.filter((x) => x.sdk === 'psyq' && (x.sdks || []).includes('psn00bsdk'))) {
  const skip = !gcc.found || !psn00b.found ? 'gcc oder PSn00bSDK nicht installiert' : false;
  test(`Snippet ${s.id} kompiliert auch mit PSn00bSDK`, { skip }, async () => {
    const body = expand(s.body.join('\n'));
    const globals = globalsOf(s);
    const src = s.context === 'file'
      ? PN_LIB_PRELUDE + globals + body + '\n'
      : PN_LIB_PRELUDE + globals +
        'void snippet_test(void)\n{\n' +
        '    int x = 0, y = 0, score = 0, lives = 3, fadeSteps = 2;\n' +
        '    static GfxTexture tex;\n' +
        (setupOf(s) ? '    ' + setupOf(s).split('\n').join('\n    ') + '\n' : '') +
        '    ' + body.split('\n').join('\n    ') + '\n' +
        '    (void)x; (void)y; (void)score; (void)lives; (void)fadeSteps; (void)tex;\n' +
        '}\n';
    const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'pnlibsnip-'));
    const file = path.join(dir, `${s.id}.c`);
    fs.writeFileSync(file, src);
    fs.writeFileSync(path.join(dir, 'assets.h'), ASSETS_H);
    const res = await run(path.join(gcc.path, 'mipsel-none-elf-gcc' + EXE), [
      '-fsyntax-only', '-march=r3000', '-msoft-float', '-ffreestanding', '-fno-builtin', '-DPSN00BSDK=1',
      '-Werror=implicit-function-declaration',
      '-I' + path.join(psn00b.path, 'include', 'libpsn00b'),
      '-I' + path.join(ROOT, 'resources', 'lib'),
      file,
    ], { pathPrepend: [gcc.path] });
    fs.rmSync(dir, { recursive: true, force: true });
    assert.strictEqual(res.code, 0, `${s.id}:\n${res.stderr}\n--- Quelltext ---\n${src}`);
  });
}

test('Snippets haben eindeutige IDs und Prefixe', () => {
  const ids = new Set();
  const prefixes = new Set();
  for (const s of snippets) {
    assert.ok(!ids.has(s.id), `doppelte ID ${s.id}`);
    assert.ok(!prefixes.has(s.prefix), `doppelter Prefix ${s.prefix}`);
    ids.add(s.id);
    prefixes.add(s.prefix);
  }
});
