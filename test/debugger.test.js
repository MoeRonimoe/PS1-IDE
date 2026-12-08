// GDB/MI parser, the ELF reader and the emulator settings a debug run changes.
'use strict';
const test = require('node:test');
const assert = require('node:assert');
const fs = require('fs');
const os = require('os');
const path = require('path');
const { parseMiLine, parseCString, miQuote } = require('../src/main/gdb');
const { readElf, isReturnAddress } = require('../src/main/elf');
const { rememberDebugSettings, restorePendingDebugSettings } = require('../src/main/runner');

test('MI: Ergebnis mit Token, Tupel und Listen', () => {
  const r = parseMiLine('12^done,bkpt={number="1",type="breakpoint",addr="0x80010350",func="main",file="src/main.c",line="88",thread-groups=["i1"]}');
  assert.strictEqual(r.token, 12);
  assert.strictEqual(r.type, '^');
  assert.strictEqual(r.cls, 'done');
  assert.strictEqual(r.results.bkpt.line, '88');
  assert.deepStrictEqual(r.results.bkpt['thread-groups'], ['i1']);
});

test('MI: Liste von Ergebnissen verliert die Namen (stack=[frame={…},…])', () => {
  const r = parseMiLine('3^done,stack=[frame={level="0",addr="0x80000080",func="??"},frame={level="1",func="main",line="113"}]');
  assert.strictEqual(r.results.stack.length, 2);
  assert.strictEqual(r.results.stack[1].func, 'main');
});

test('MI: asynchrone Halt-Meldung und Fehler', () => {
  const s = parseMiLine('*stopped,reason="breakpoint-hit",disp="keep",bkptno="1",frame={func="main",args=[]}');
  assert.strictEqual(s.type, '*');
  assert.strictEqual(s.cls, 'stopped');
  assert.strictEqual(s.results.reason, 'breakpoint-hit');
  assert.deepStrictEqual(s.results.frame.args, []);
  const e = parseMiLine('7^error,msg="No symbol \\"x\\" in current context."');
  assert.strictEqual(e.cls, 'error');
  assert.strictEqual(e.results.msg, 'No symbol "x" in current context.');
});

test('MI: Stream-Ausgaben und C-Strings', () => {
  const pick = ({ type, text }) => ({ type, text });
  assert.deepStrictEqual(pick(parseMiLine('~"Hallo\\n"')), { type: '~', text: 'Hallo\n' });
  assert.deepStrictEqual(pick(parseMiLine('&"warning\\t1"')), { type: '&', text: 'warning\t1' });
  assert.strictEqual(parseMiLine('(gdb) '), null);
  assert.strictEqual(parseCString('"a\\\\b\\"c"', 0).value, 'a\\b"c');
});

test('MI: Quoting für Pfade mit Leerzeichen und Backslashes', () => {
  assert.strictEqual(miQuote('C:/Mein Projekt/src/main.c:12'), '"C:/Mein Projekt/src/main.c:12"');
  assert.strictEqual(miQuote('a\\b"c'), '"a\\\\b\\"c"');
});

/** A small MIPS ELF: .text with a call, a function symbol and the string tables. */
function tinyElf() {
  const text = Buffer.alloc(32);
  text.writeUInt32LE(0x0c000000 | ((0x80010010 >>> 2) & 0x3ffffff), 0); // jal 0x80010010
  text.writeUInt32LE(0, 4);                                             // nop (delay slot)
  text.writeUInt32LE(0x03e00008, 8);                                    // jr ra  (addr 0x80010008)
  text.writeUInt32LE(0x0040f809, 16);                                   // jalr v0 (addr 0x80010010)
  const shstr = Buffer.from('\0.text\0.symtab\0.strtab\0.shstrtab\0', 'latin1');
  const strtab = Buffer.from('\0main\0', 'latin1');
  const sym = Buffer.alloc(32);
  sym.writeUInt32LE(1, 16);            // name "main"
  sym.writeUInt32LE(0x80010000, 20);   // value
  sym.writeUInt32LE(32, 24);           // size
  sym[28] = 0x12;                      // GLOBAL FUNC
  sym.writeUInt16LE(1, 30);            // section .text

  const parts = [text, sym, strtab, shstr];
  const offs = [];
  let off = 52;
  for (const p of parts) {
    offs.push(off);
    off += p.length;
  }
  const shoff = (off + 3) & ~3;
  const buf = Buffer.alloc(shoff + 5 * 40);
  buf.writeUInt32BE(0x7f454c46, 0);
  buf[4] = 1; buf[5] = 1; buf[6] = 1;
  buf.writeUInt16LE(2, 16);
  buf.writeUInt16LE(8, 18);
  buf.writeUInt32LE(shoff, 0x20);
  buf.writeUInt16LE(52, 0x28);
  buf.writeUInt16LE(40, 0x2e);
  buf.writeUInt16LE(5, 0x30);
  buf.writeUInt16LE(4, 0x32);
  parts.forEach((p, i) => p.copy(buf, offs[i]));
  const sh = (i, name, type, flags, addr, o, size, link, entsize) => {
    const b = shoff + i * 40;
    buf.writeUInt32LE(name, b);
    buf.writeUInt32LE(type, b + 4);
    buf.writeUInt32LE(flags, b + 8);
    buf.writeUInt32LE(addr, b + 12);
    buf.writeUInt32LE(o, b + 16);
    buf.writeUInt32LE(size, b + 20);
    buf.writeUInt32LE(link, b + 24);
    buf.writeUInt32LE(entsize, b + 36);
  };
  sh(1, 1, 1, 6, 0x80010000, offs[0], text.length, 0, 0);   // .text  (ALLOC|EXEC)
  sh(2, 7, 2, 0, 0, offs[1], sym.length, 3, 16);            // .symtab -> .strtab
  sh(3, 15, 3, 0, 0, offs[2], strtab.length, 0, 0);         // .strtab
  sh(4, 23, 3, 0, 0, offs[3], shstr.length, 0, 0);          // .shstrtab
  return buf;
}

test('ELF: Funktionen, Code-Wörter und Rücksprungadressen', (t) => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'ps1ide-elf-'));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  const file = path.join(dir, 'a.elf');
  fs.writeFileSync(file, tinyElf());
  const elf = readElf(file);
  assert.deepStrictEqual(elf.functions.map((f) => f.name), ['main']);
  assert.strictEqual(elf.readOnlyText, true);
  assert.strictEqual(elf.word(0x80010008), 0x03e00008);
  assert.strictEqual(elf.word(0x80020000), null);
  assert.strictEqual(elf.functionAt(0x8001001c).name, 'main');
  assert.strictEqual(elf.functionAt(0x80010020), null);
  assert.strictEqual(isReturnAddress(elf, 0x80010008), true, 'nach jal');
  assert.strictEqual(isReturnAddress(elf, 0x80010018), true, 'nach jalr');
  assert.strictEqual(isReturnAddress(elf, 0x8001000c), false);
  assert.strictEqual(isReturnAddress(elf, 0x80010009), false);
  assert.throws(() => readElf(__filename));
});

function emuConfig(dir, emulator) {
  const file = path.join(dir, 'pcsx.json');
  fs.writeFileSync(file, JSON.stringify({ emulator }));
  return file;
}
const settingsOf = (file) => {
  const { emulator } = JSON.parse(fs.readFileSync(file, 'utf8'));
  return { Dynarec: emulator.Dynarec, Debug: emulator.Debug.Debug, GdbServer: emulator.Debug.GdbServer, port: emulator.Debug.GdbServerPort };
};

test('Debug-Lauf: Emulator-Einstellungen werden zurückgesetzt', (t) => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'ps1ide-emu-'));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  const file = emuConfig(dir, { Dynarec: true, Debug: { Debug: false, GdbServer: false, GdbServerPort: 3333 } });
  const restore = rememberDebugSettings(file);
  // what PCSX-Redux writes when it closes after -gdb -debugger -interpreter
  emuConfig(dir, { Dynarec: false, Debug: { Debug: true, GdbServer: true, GdbServerPort: 50720 } });
  restore();
  assert.deepStrictEqual(settingsOf(file), { Dynarec: true, Debug: false, GdbServer: false, port: 50720 });
  assert.strictEqual(fs.existsSync(`${file}.ps1ide-debug`), false);
});

test('Debug-Lauf: nach einem Absturz der IDE setzt der nächste Start zurück', (t) => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'ps1ide-emu-'));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  const file = emuConfig(dir, { Dynarec: true, Debug: { Debug: false, GdbServer: false } });
  rememberDebugSettings(file);   // the IDE ends before the emulator: restore never runs
  emuConfig(dir, { Dynarec: false, Debug: { Debug: true, GdbServer: true } });

  // a second debug run must not take the changed settings as "before"
  const restore = rememberDebugSettings(file);
  emuConfig(dir, { Dynarec: false, Debug: { Debug: true, GdbServer: true } });
  restore();
  assert.deepStrictEqual(settingsOf(file), { Dynarec: true, Debug: false, GdbServer: false, port: undefined });

  // and a normal run cleans up as well
  rememberDebugSettings(file);
  emuConfig(dir, { Dynarec: false, Debug: { Debug: true, GdbServer: true } });
  restorePendingDebugSettings(file);
  assert.deepStrictEqual(settingsOf(file), { Dynarec: true, Debug: false, GdbServer: false, port: undefined });
});
