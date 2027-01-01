'use strict';
// ELF -> PS-EXE, the job of elf2x in PSn00bSDK: all loadable segments as one block at the load
// address, a 2 KB header in front, padded to whole CD sectors. (PSYQ projects get their header from
// nugget's ps-exe.ld instead.)
const { tr } = require('./i18n');

const SECTOR = 2048;
const PT_LOAD = 1;
const EM_MIPS = 8;
const REGION_NA = 'Sony Computer Entertainment Inc. for North America area';

/**
 * Convert an ELF image (Buffer) into a PS-EXE (Buffer).
 * opts.stack: initial stack pointer written to the header (the BIOS takes STACK from SYSTEM.CNF
 * when booting from CD; emulators loading the EXE directly use this one).
 */
function elfToPsExe(elf, { stack = 0x801fff00 } = {}) {
  if (elf.length < 52 || elf.readUInt32BE(0) !== 0x7f454c46) throw new Error('Keine ELF-Datei.');
  if (elf[4] !== 1 || elf[5] !== 1) throw new Error(tr('Nur ELF32 little endian wird unterstützt.'));
  if (elf.readUInt16LE(18) !== EM_MIPS) throw new Error(tr('Die ELF-Datei ist nicht für MIPS gebaut.'));
  const entry = elf.readUInt32LE(0x18);
  const phoff = elf.readUInt32LE(0x1c);
  const phentsize = elf.readUInt16LE(0x2a);
  const phnum = elf.readUInt16LE(0x2c);

  const segments = [];
  for (let i = 0; i < phnum; i++) {
    const o = phoff + i * phentsize;
    if (elf.readUInt32LE(o) !== PT_LOAD) continue;
    const seg = { offset: elf.readUInt32LE(o + 4), vaddr: elf.readUInt32LE(o + 8), filesz: elf.readUInt32LE(o + 16) };
    if (seg.filesz) segments.push(seg);
  }
  if (!segments.length) throw new Error(tr('Die ELF-Datei enthält keine ladbaren Segmente.'));

  const start = Math.min(...segments.map((s) => s.vaddr));
  const end = Math.max(...segments.map((s) => s.vaddr + s.filesz));
  if (end - start > 0x200000) throw new Error(tr('Das Programm ist {value} MB groß und passt nicht in die 2 MB RAM der PS1.', { value: ((end - start) / 1048576).toFixed(1) }));
  const size = Math.ceil((end - start) / SECTOR) * SECTOR;

  const out = Buffer.alloc(SECTOR + size);
  out.write('PS-X EXE', 0, 'latin1');
  out.writeUInt32LE(entry, 0x10);     // pc0
  out.writeUInt32LE(0, 0x14);         // gp0: the SDK's startup code sets $gp itself
  out.writeUInt32LE(start, 0x18);     // t_addr
  out.writeUInt32LE(size, 0x1c);      // t_size
  out.writeUInt32LE(stack, 0x30);     // s_addr
  out.writeUInt32LE(0, 0x34);         // s_size
  out.write(REGION_NA, 0x4c, 'latin1');
  for (const s of segments) elf.copy(out, SECTOR + (s.vaddr - start), s.offset, s.offset + s.filesz);
  return out;
}

/** Header fields of a PS-EXE (for checks and tests). */
function readPsExeHeader(exe) {
  if (exe.toString('latin1', 0, 8) !== 'PS-X EXE') throw new Error(tr('Keine PS-EXE.'));
  return {
    pc0: exe.readUInt32LE(0x10),
    gp0: exe.readUInt32LE(0x14),
    tAddr: exe.readUInt32LE(0x18),
    tSize: exe.readUInt32LE(0x1c),
    sAddr: exe.readUInt32LE(0x30),
  };
}

module.exports = { elfToPsExe, readPsExeHeader };
