'use strict';
// Minimal ELF32 little-endian reader (MIPS executables of the PS1 build): sections, function
// symbols and the code bytes. Used by the debugger to answer questions without asking the
// emulator, whose GDB server answers only once per frame.

const fs = require('fs');
const { tr } = require('./i18n');

const SHT_SYMTAB = 2;
const SHT_NOBITS = 8;
const SHF_WRITE = 1;
const SHF_ALLOC = 2;
const STT_FUNC = 2;

function readElf(file) {
  const b = fs.readFileSync(file);
  if (b.readUInt32BE(0) !== 0x7f454c46) throw new Error('Keine ELF-Datei.');
  if (b[4] !== 1 || b[5] !== 1) throw new Error(tr('Nur ELF32 little endian wird unterstützt.'));
  const shoff = b.readUInt32LE(0x20);
  const shentsize = b.readUInt16LE(0x2e);
  const shnum = b.readUInt16LE(0x30);
  const shstrndx = b.readUInt16LE(0x32);

  const raw = [];
  for (let i = 0; i < shnum; i++) {
    const o = shoff + i * shentsize;
    raw.push({
      nameOff: b.readUInt32LE(o),
      type: b.readUInt32LE(o + 4),
      flags: b.readUInt32LE(o + 8),
      addr: b.readUInt32LE(o + 12),
      offset: b.readUInt32LE(o + 16),
      size: b.readUInt32LE(o + 20),
      link: b.readUInt32LE(o + 24),
      entsize: b.readUInt32LE(o + 36),
    });
  }
  const str = (sec, off) => {
    const start = sec.offset + off;
    const end = b.indexOf(0, start);
    return b.toString('latin1', start, end < 0 ? start : end);
  };
  const names = raw[shstrndx];
  const sections = raw.map((s) => ({ ...s, name: names ? str(names, s.nameOff) : '' }));

  const functions = [];
  for (const s of sections) {
    if (s.type !== SHT_SYMTAB || !s.entsize) continue;
    const strtab = sections[s.link];
    for (let o = s.offset; o + 16 <= s.offset + s.size; o += s.entsize) {
      const info = b[o + 12];
      const value = b.readUInt32LE(o + 4);
      if ((info & 0xf) !== STT_FUNC || !value) continue;
      functions.push({ name: str(strtab, b.readUInt32LE(o)), addr: value, size: b.readUInt32LE(o + 8) });
    }
  }
  functions.sort((x, y) => x.addr - y.addr);

  // code/data that is loaded and not written: what the program cannot change
  const code = sections.filter((s) => s.flags & SHF_ALLOC && s.type !== SHT_NOBITS && s.size);
  return {
    sections,
    functions,
    /** Whether all loaded, non-empty sections are read-only (then gdb may trust the file). */
    readOnlyText: code.some((s) => s.name === '.text' && !(s.flags & SHF_WRITE)),
    /** 32-bit word at a memory address from the file, or null outside the loaded sections. */
    word(addr) {
      for (const s of code) {
        if (addr >= s.addr && addr + 4 <= s.addr + s.size) return b.readUInt32LE(s.offset + (addr - s.addr));
      }
      return null;
    },
    /** The function containing addr. */
    functionAt(addr) {
      let lo = 0;
      let hi = functions.length - 1;
      let hit = null;
      while (lo <= hi) {
        const mid = (lo + hi) >> 1;
        if (functions[mid].addr <= addr) {
          hit = functions[mid];
          lo = mid + 1;
        } else hi = mid - 1;
      }
      return hit && addr < hit.addr + Math.max(hit.size, 4) ? hit : null;
    },
  };
}

/** Whether the instruction at addr - 8 is a call (jal / jalr), i.e. addr is a return address. */
function isReturnAddress(elf, addr) {
  if (addr & 3) return false;
  const ins = elf.word(addr - 8);
  if (ins == null) return false;
  const op = ins >>> 26;
  return op === 3 || (op === 0 && (ins & 0x3f) === 9);
}

module.exports = { readElf, isReturnAddress };
