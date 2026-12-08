'use strict';
// ELF -> PS-EXE conversion (used for PSn00bSDK projects) and a full PSn00bSDK build of the template.
const test = require('node:test');
const assert = require('node:assert');
const fs = require('fs');
const os = require('os');
const path = require('path');
const { elfToPsExe, readPsExeHeader } = require('../src/main/psexe');
const project = require('../src/main/project');
const { Settings } = require('../src/main/settings');
const { Toolchain } = require('../src/main/toolchain');
const { Builder } = require('../src/main/builder');
const { readElf } = require('../src/main/elf');

const RESOURCES = path.join(__dirname, '..', 'resources');

/** Minimal MIPS ELF32 LE with the given PT_LOAD segments [{ vaddr, data, memsz }]. */
function tinyElf(entry, segments) {
  const phoff = 52;
  const phsize = 32;
  let offset = phoff + phsize * segments.length;
  const placed = segments.map((s) => {
    const p = { ...s, offset };
    offset += s.data.length;
    return p;
  });
  const elf = Buffer.alloc(offset);
  elf.writeUInt32BE(0x7f454c46, 0);
  elf[4] = 1; // ELFCLASS32
  elf[5] = 1; // little endian
  elf[6] = 1;
  elf.writeUInt16LE(2, 16); // ET_EXEC
  elf.writeUInt16LE(8, 18); // EM_MIPS
  elf.writeUInt32LE(1, 20);
  elf.writeUInt32LE(entry, 0x18);
  elf.writeUInt32LE(phoff, 0x1c);
  elf.writeUInt16LE(52, 0x28);
  elf.writeUInt16LE(phsize, 0x2a);
  elf.writeUInt16LE(segments.length, 0x2c);
  placed.forEach((s, i) => {
    const o = phoff + i * phsize;
    elf.writeUInt32LE(1, o); // PT_LOAD
    elf.writeUInt32LE(s.offset, o + 4);
    elf.writeUInt32LE(s.vaddr, o + 8);
    elf.writeUInt32LE(s.vaddr, o + 12);
    elf.writeUInt32LE(s.data.length, o + 16);
    elf.writeUInt32LE(s.memsz || s.data.length, o + 20);
    s.data.copy(elf, s.offset);
  });
  return elf;
}

test('psexe: ladbare Segmente landen hinter dem 2-KB-Kopf an ihrer Adresse', () => {
  const text = Buffer.from([1, 2, 3, 4, 5, 6, 7, 8]);
  const data = Buffer.from('daten', 'latin1');
  const bss = Buffer.alloc(0);
  const elf = tinyElf(0x80010004, [
    { vaddr: 0x80010000, data: text },
    { vaddr: 0x80010800, data },
    { vaddr: 0x80011000, data: bss, memsz: 0x400 }, // only .bss: nothing to copy
  ]);
  const exe = elfToPsExe(elf, { stack: 0x801ffff0 });
  const h = readPsExeHeader(exe);
  assert.deepStrictEqual(h, { pc0: 0x80010004, gp0: 0, tAddr: 0x80010000, tSize: 0x1000, sAddr: 0x801ffff0 });
  assert.strictEqual(exe.length, 2048 + 0x1000, 'auf ganze CD-Sektoren aufgefüllt');
  assert.deepStrictEqual([...exe.subarray(2048, 2056)], [...text]);
  assert.strictEqual(exe.toString('latin1', 2048 + 0x800, 2048 + 0x805), 'daten');
  assert.match(exe.toString('latin1', 0x4c, 0x4c + 40), /^Sony Computer Entertainment Inc\./);
});

test('psexe: ungeeignete Dateien werden mit einer Meldung abgelehnt', () => {
  assert.throws(() => elfToPsExe(Buffer.from('kein elf, nur text, aber lang genug für den kopf der datei')), /Keine ELF-Datei/);
  const big = tinyElf(0x80010000, [
    { vaddr: 0x80010000, data: Buffer.alloc(4) },
    { vaddr: 0x80300000, data: Buffer.alloc(4) },
  ]);
  assert.throws(() => elfToPsExe(big), /passt nicht in die 2 MB/);
  const arm = tinyElf(0x80010000, [{ vaddr: 0x80010000, data: Buffer.alloc(4) }]);
  arm.writeUInt16LE(40, 18);
  assert.throws(() => elfToPsExe(arm), /nicht für MIPS/);
  assert.throws(() => readPsExeHeader(Buffer.alloc(2048)), /Keine PS-EXE/);
});

test('Projekt: Bibliotheken passend zum SDK', () => {
  assert.deepStrictEqual(project.defaults('x', 'psn00bsdk').libraries, project.PSN00B_LIBS);
  assert.ok(project.defaults('x').libraries.includes('gpu'), 'PSYQ bleibt der Standard');
  assert.strictEqual(project.withDefaults({ name: 'x', sdk: 'psn00bsdk' }).libraries.join(), project.PSN00B_LIBS.join());
});

const toolchain = new Toolchain(new Settings());
const ready = toolchain.resolve('gcc').found && toolchain.resolve('psn00bsdk').found;

test('PSn00bSDK: alle ps1lib-Vorlagen bauen ohne Warnung', { skip: ready ? false : 'gcc oder PSn00bSDK nicht installiert' }, async () => {
  const parent = fs.mkdtempSync(path.join(os.tmpdir(), 'pnlib-'));
  try {
    const builder = new Builder({ toolchain, resourcesDir: RESOURCES });
    for (const t of (await project.listTemplates(RESOURCES)).filter((x) => x.sdks.includes('psn00bsdk') && x.sdks.length > 1)) {
      const p = await project.createProject({ resourcesDir: RESOURCES, parentDir: parent, name: 'PN ' + t.id, template: t.id, sdk: 'psn00bsdk' });
      let log = '';
      const res = await builder.build(p, { buildConfig: 'debug', disc: false, log: (x) => (log += x) });
      assert.ok(res.ok, `${t.id}:\n${log}`);
      assert.doesNotMatch(log, /warning:/, `${t.id}:\n${log}`);
      // psxapi's _bu_init (BIOS A(55h)) and _card_clear (A(AFh)) halt older OpenBIOS builds:
      // ps1lib calls the entries PSYQ uses instead
      const names = readElf(res.outputs.elf).functions.map((x) => x.name);
      for (const bad of ['_bu_init', '_card_clear']) assert.ok(!names.includes(bad), `${t.id}: ${bad} aus psxapi gelinkt`);
    }
  } finally {
    fs.rmSync(parent, { recursive: true, force: true });
  }
});

test('PSn00bSDK: Vorlage baut zu einer gültigen PS-EXE',{ skip: ready ? false : 'gcc oder PSn00bSDK nicht installiert' }, async () => {
  const parent = fs.mkdtempSync(path.join(os.tmpdir(), 'pnbuild-'));
  try {
    const p = await project.createProject({ resourcesDir: RESOURCES, parentDir: parent, name: 'Noob Build', template: 'psn00b-hello' });
    assert.strictEqual(p.config.sdk, 'psn00bsdk');
    assert.ok(!fs.existsSync(path.join(p.dir, 'src', 'ps1lib')), 'keine ps1lib in PSn00bSDK-Projekten');
    const builder = new Builder({ toolchain, resourcesDir: RESOURCES });
    for (const buildConfig of ['debug', 'release']) {
      let log = '';
      const res = await builder.build(p, { buildConfig, disc: false, log: (t) => (log += t) });
      assert.ok(res.ok, `${buildConfig}:\n${log}`);
      const h = readPsExeHeader(fs.readFileSync(res.outputs.exe));
      assert.strictEqual(h.tAddr, 0x80010000);
      assert.ok(h.pc0 >= h.tAddr && h.pc0 < h.tAddr + h.tSize, 'Einsprung liegt im Programm');
      assert.strictEqual(h.tSize % 2048, 0);
    }
  } finally {
    fs.rmSync(parent, { recursive: true, force: true });
  }
});
