'use strict';
// Build engine: C sources + assets -> ELF -> PS-EXE -> CD image. Replaces Makefile + mkpsxiso XML.
const fs = require('fs');
const fsp = fs.promises;
const os = require('os');
const path = require('path');
const crypto = require('crypto');
const { EXE, run, pool, glob, mtime, ensureDir, toPosix, cIdent, formatBytes, exists } = require('./util');
const assets = require('./assets');
const { elfToPsExe } = require('./psexe');

const ARCH_FLAGS = [
  '-march=mips1', '-mabi=32', '-EL', '-fno-pic', '-mno-shared', '-mno-abicalls', '-mfp32',
  '-fno-stack-protector', '-nostdlib', '-ffreestanding',
];
const C_FLAGS = [
  '-ffunction-sections', '-fdata-sections', '-mno-gpopt', '-fomit-frame-pointer',
  '-fno-builtin', '-fno-strict-aliasing', '-Wno-attributes', '-g',
];
// PSn00bSDK (lib/libpsn00b/cmake/flags.cmake, executables with $gp-relative addressing)
const PSN00B_ARCH_FLAGS = [
  '-march=r3000', '-mtune=r3000', '-mabi=32', '-EL', '-msoft-float', '-mno-mt', '-mno-llsc',
  '-fno-pic', '-mno-abicalls', '-G8',
];
const PSN00B_C_FLAGS = [
  '-ffreestanding', '-fno-builtin', '-nostdlib', '-fdata-sections', '-ffunction-sections', '-fsigned-char', '-fno-strict-aliasing',
  '-fno-strict-overflow', '-mgpopt', '-mno-extern-sdata', '-Wa,--strip-local-absolute', '-g',
];
const SDKS = ['psyq', 'psn00bsdk'];
const RAM_BASE = 0x80010000;
const RAM_TOP = 0x801fff00; // initial stack pointer used by ps-exe.ld

/** Parse GCC/LD output lines into diagnostics. */
function parseDiagnostics(text, cwd) {
  const out = [];
  const re = /^(.*?):(\d+):(?:(\d+):)?\s+(fatal error|error|warning|note):\s+(.*)$/;
  for (const raw of text.split(/\r?\n/)) {
    const line = raw.trimEnd();
    const m = re.exec(line);
    if (m) {
      const file = path.resolve(cwd || '.', m[1]);
      out.push({
        file,
        line: Number(m[2]),
        column: m[3] ? Number(m[3]) : 1,
        severity: m[4] === 'note' ? 'info' : m[4] === 'warning' ? 'warning' : 'error',
        message: m[5],
      });
      continue;
    }
    const u = /undefined reference to [`'"](.+?)['"`]/.exec(line);
    if (u) {
      const loc = /^(.*?):(\d+):/.exec(line.replace(/^.*?ld(?:\.bfd)?(?:\.exe)?:\s*/, ''));
      out.push({
        file: loc ? path.resolve(cwd || '.', loc[1]) : null,
        line: loc ? Number(loc[2]) : 0,
        column: 1,
        severity: 'error',
        message: `Undefinierte Referenz auf „${u[1]}“ (Funktion/Variable fehlt oder Bibliothek nicht gelinkt)`,
      });
    } else if (/region `ram' overflowed|will not fit in region/.test(line)) {
      out.push({ file: null, line: 0, column: 1, severity: 'error', message: 'Das Programm passt nicht mehr in den 2 MB RAM der PS1.' });
    }
  }
  return out;
}

/** Dependencies listed in a GCC -MMD .d file. */
function parseDepFile(text) {
  const joined = text.replace(/\\\r?\n/g, ' ');
  const first = joined.split(/\r?\n/)[0] || '';
  const idx = first.search(/:\s/);
  if (idx < 0) return [];
  return first
    .slice(idx + 1)
    .replace(/\\ /g, '\u0000')
    .split(/\s+/)
    .filter(Boolean)
    .map((p) => p.replace(/\u0000/g, ' '));
}

function quoteRsp(arg) {
  return '"' + toPosix(arg).replace(/"/g, '\\"') + '"';
}

function xmlEscape(s) {
  return String(s).replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;').replace(/"/g, '&quot;');
}

class Builder {
  /**
   * @param {object} o
   * @param {import('./toolchain').Toolchain} o.toolchain
   * @param {string} o.resourcesDir
   */
  constructor({ toolchain, resourcesDir }) {
    this.toolchain = toolchain;
    this.resourcesDir = resourcesDir;
    this.nuggetDir = path.join(resourcesDir, 'sdk', 'nugget');
  }

  outputs(project, buildConfig = 'debug') {
    const base = cIdent(project.config.name).toLowerCase() || 'game';
    const outDir = path.join(project.dir, 'build', buildConfig);
    return {
      outDir,
      objDir: path.join(outDir, 'obj'),
      genDir: path.join(project.dir, 'build', 'gen'),
      elf: path.join(outDir, base + '.elf'),
      exe: path.join(outDir, base + '.ps-exe'),
      map: path.join(outDir, base + '.map'),
      bin: path.join(outDir, base + '.bin'),
      cue: path.join(outDir, base + '.cue'),
      discDir: path.join(outDir, 'disc'),
    };
  }

  /**
   * Full build. Options:
   *  buildConfig 'debug'|'release', log(text), onDiagnostics(list), signal, decodeImage, disc (default true)
   * Returns { ok, outputs, diagnostics, stats }.
   */
  async build(project, opts = {}) {
    const started = Date.now();
    const log = opts.log || (() => {});
    const buildConfig = opts.buildConfig === 'release' ? 'release' : 'debug';
    const cfg = project.config;
    const diagnostics = [];
    const report = (list) => {
      if (!list.length) return;
      diagnostics.push(...list);
      if (opts.onDiagnostics) opts.onDiagnostics(list);
    };

    if (!SDKS.includes(cfg.sdk)) throw new Error(`Unbekanntes SDK im Projekt: „${cfg.sdk}“ (möglich: ${SDKS.join(', ')}).`);
    const psn00b = cfg.sdk === 'psn00bsdk';
    const tools = this.toolchain.require(['gcc', cfg.sdk]);
    const sdkDir = tools[cfg.sdk];
    const archFlags = psn00b ? PSN00B_ARCH_FLAGS : ARCH_FLAGS;
    const optional = {
      mkpsxiso: this.toolchain.resolve('mkpsxiso'),
      psxavenc: this.toolchain.resolve('psxavenc'),
    };
    const out = this.outputs(project, buildConfig);
    const gcc = path.join(tools.gcc, 'mipsel-none-elf-gcc' + EXE);
    const objcopy = path.join(tools.gcc, 'mipsel-none-elf-objcopy' + EXE);
    const nm = path.join(tools.gcc, 'mipsel-none-elf-nm' + EXE);
    const runOpts = { cwd: project.dir, pathPrepend: [tools.gcc], signal: opts.signal };

    log(`== Build „${cfg.name}“ (${buildConfig === 'release' ? 'Release' : 'Debug'}) ==\n`);
    await ensureDir(out.objDir);
    await ensureDir(out.genDir);

    // 1) assets ------------------------------------------------------------------------------
    let assetResults = [];
    if (cfg.assets.length) {
      log(`Assets (${cfg.assets.length}) …\n`);
      assetResults = await assets.processAssets(project, {
        log,
        signal: opts.signal,
        decodeImage: opts.decodeImage,
        tools: { psxavenc: optional.psxavenc.found ? optional.psxavenc.path : null },
      });
    }
    const header = assets.generateHeader(assetResults);
    const headerFile = path.join(out.genDir, 'assets.h');
    let oldHeader = null;
    try {
      oldHeader = await fsp.readFile(headerFile, 'utf8');
    } catch {
      /* none yet */
    }
    if (oldHeader !== header) await fsp.writeFile(headerFile, header);

    // 2) compile -----------------------------------------------------------------------------
    const includeDirs = [
      ...cfg.includeDirs.map((d) => path.resolve(project.dir, d)),
      out.genDir,
      ...(psn00b ? [path.join(sdkDir, 'include', 'libpsn00b')] : [this.nuggetDir, path.join(sdkDir, 'include')]),
    ];
    const defines = ['PS1IDE=1', buildConfig === 'debug' ? 'DEBUG=1' : 'NDEBUG=1', ...(psn00b ? ['PSN00BSDK=1'] : []), ...cfg.defines];
    const optimize = cfg.compiler.optimize[buildConfig] || (buildConfig === 'debug' ? '-Og' : '-Os');
    const warn = cfg.compiler.warnings === 'all' ? ['-Wall', '-Wextra'] : cfg.compiler.warnings === 'none' ? ['-w'] : [];
    const extra = (cfg.compiler.extraFlags || '').split(/\s+/).filter(Boolean);
    const cflags = [
      ...archFlags, ...(psn00b ? PSN00B_C_FLAGS : C_FLAGS), optimize, ...warn, ...extra,
      // division by zero stops in the debugger instead of giving garbage (PSn00bSDK debug builds)
      ...(psn00b && buildConfig === 'debug' ? ['-mdivide-breaks'] : []),
      ...defines.map((d) => '-D' + d),
      ...includeDirs.map((d) => '-I' + d),
    ];
    // ps1lib is engine code (3D pipeline, sound, ...): compile it optimized in every configuration,
    // the user's own code keeps the debug-friendly setting
    const libOptimize = cfg.compiler.optimize.lib || '-O2';
    const libCflags = cflags.map((f) => (f === optimize ? libOptimize : f));
    const isLib = (rel) => /^src[\\/]ps1lib[\\/]/.test(rel);
    const asflags = [...archFlags, '-g', ...(psn00b ? [] : ['-I' + this.nuggetDir]), ...includeDirs.map((d) => '-I' + d)];

    const flagsHash = crypto.createHash('sha1').update(JSON.stringify({ sdk: cfg.sdk, sdkDir, cflags, libCflags, asflags, gcc })).digest('hex');
    const flagsFile = path.join(out.objDir, '.flags');
    let flagsChanged = true;
    try {
      flagsChanged = (await fsp.readFile(flagsFile, 'utf8')) !== flagsHash;
    } catch {
      /* first build */
    }

    const rel = await glob(project.dir, cfg.sources);
    if (!rel.length) throw new Error(`Keine Quelldateien gefunden (Muster: ${cfg.sources.join(', ')}).`);
    const units = rel.map((r) => ({
      src: path.join(project.dir, r),
      obj: path.join(out.objDir, r.replace(/\.[^.]+$/, '') + '.o'),
      dep: path.join(out.objDir, r.replace(/\.[^.]+$/, '') + '.d'),
      asm: /\.s$/i.test(r),
      lib: isLib(r),
      label: r,
    }));
    // startup code: nugget's crt0 for PSYQ; PSn00bSDK brings _start in its libc
    for (const r of psn00b ? [] : ['common/crt0/crt0.s', 'common/syscalls/printf.s']) {
      units.push({
        src: path.join(this.nuggetDir, r),
        obj: path.join(out.objDir, '_runtime', path.basename(r, '.s') + '.o'),
        dep: null,
        asm: true,
        label: `(runtime) ${path.basename(r)}`,
        runtime: true,
      });
    }

    const stale = [];
    for (const u of units) {
      if (await this._isStale(u, flagsChanged)) stale.push(u);
    }
    log(stale.length ? `Kompiliere ${stale.length} von ${units.length} Dateien …\n` : 'Alle Quelldateien sind aktuell.\n');

    let compileFailed = false;
    const jobs = Math.max(1, os.cpus().length);
    await pool(stale, jobs, async (u) => {
      if (opts.signal && opts.signal.aborted) return;
      await ensureDir(path.dirname(u.obj));
      const args = u.asm
        ? [...asflags, '-c', u.src, '-o', u.obj]
        : [...(u.lib ? libCflags : cflags), '-MMD', '-MP', '-MF', u.dep, '-c', u.src, '-o', u.obj];
      const res = await run(gcc, args, runOpts);
      const text = (res.stderr + res.stdout).trim();
      if (res.code !== 0) {
        compileFailed = true;
        await fsp.rm(u.obj, { force: true });
        log(`  ✗ ${u.label}\n${indent(text)}\n`);
      } else {
        log(`  ✓ ${u.label}\n${text ? indent(text) + '\n' : ''}`);
      }
      report(parseDiagnostics(text, project.dir));
    });
    if (opts.signal && opts.signal.aborted) throw new Error('Build abgebrochen');
    if (compileFailed) {
      log('\nBuild fehlgeschlagen: Fehler beim Kompilieren.\n');
      return { ok: false, outputs: out, diagnostics, stats: { ms: Date.now() - started } };
    }
    await fsp.writeFile(flagsFile, flagsHash);

    // 3) embedded assets -> objects ----------------------------------------------------------
    const assetObjs = [];
    for (const { asset, file } of assetResults.filter((r) => r.asset.embed)) {
      const obj = path.join(out.objDir, '_assets', asset.id + '.o');
      const sym = assets.symbolOf(asset);
      const symFile = obj + '.sym';
      const relIn = toPosix(path.relative(project.dir, file));
      let upToDate = false;
      try {
        upToDate = (await mtime(obj)) >= (await mtime(file)) && (await fsp.readFile(symFile, 'utf8')) === sym + '|' + relIn;
      } catch {
        upToDate = false;
      }
      if (!upToDate) {
        await ensureDir(path.dirname(obj));
        const mangled = relIn.replace(/[^A-Za-z0-9]/g, '_');
        const args = [
          '-I', 'binary', '--set-section-alignment', '.data=4',
          '--rename-section', '.data=.rodata,alloc,load,readonly,data,contents',
          '-O', 'elf32-littlemips', '-B', 'mips',
          '--redefine-sym', `_binary_${mangled}_start=_binary_${sym}_start`,
          '--redefine-sym', `_binary_${mangled}_end=_binary_${sym}_end`,
          '--redefine-sym', `_binary_${mangled}_size=_binary_${sym}_size`,
          relIn, obj,
        ];
        const res = await run(objcopy, args, runOpts);
        if (res.code !== 0) throw new Error(`objcopy für ${asset.id} fehlgeschlagen:\n${res.stderr}`);
        await fsp.writeFile(symFile, sym + '|' + relIn);
      }
      assetObjs.push(obj);
    }

    // 4) link --------------------------------------------------------------------------------
    const objs = [...units.map((u) => u.obj), ...assetObjs];
    const newestObj = Math.max(...(await Promise.all(objs.map(mtime))));
    const needLink = flagsChanged || (await mtime(out.exe)) < newestObj || (await mtime(out.elf)) < newestObj || !(await exists(out.exe));
    if (needLink || stale.length) {
      log('Linke …\n');
      const rsp = path.join(out.objDir, 'link.rsp');
      await fsp.writeFile(rsp, objs.map(quoteRsp).join('\n'));
      const largs = psn00b
        ? [
          '-g', '-o', out.elf, '@' + rsp,
          '-Wl,-Map=' + out.map,
          '-nostdlib', '-static', '-Wl,--gc-sections',
          ...archFlags,
          optimize,
          '-T' + path.join(sdkDir, 'lib', 'libpsn00b', 'ldscripts', 'exe.ld'),
          // debug libraries check their arguments (assert messages in the TTY)
          '-L' + path.join(sdkDir, 'lib', 'libpsn00b', buildConfig === 'debug' ? 'debug' : 'release'),
          '-Wl,--start-group', ...cfg.libraries.map((l) => `-l${l}_exe_gprel`), '-lgcc', '-Wl,--end-group',
        ]
        : [
          '-g', '-o', out.elf, '@' + rsp,
          '-Wl,-Map=' + out.map,
          '-nostdlib',
          '-T' + path.join(this.nuggetDir, 'default.ld'),
          '-T' + path.join(this.nuggetDir, 'ps-exe.ld'),
          '-static', '-Wl,--gc-sections',
          ...archFlags,
          '-Wl,--oformat=elf32-littlemips',
          optimize,
          '-L' + path.join(sdkDir, 'lib'),
          '-Wl,--start-group', ...cfg.libraries.map((l) => '-l' + l), '-lgcc', '-Wl,--end-group',
        ];
      const res = await run(gcc, largs, runOpts);
      const text = (res.stderr + res.stdout).trim();
      if (text) log(indent(text) + '\n');
      report(parseDiagnostics(text, project.dir));
      if (res.code !== 0) {
        log('\nBuild fehlgeschlagen: Linker-Fehler.\n');
        return { ok: false, outputs: out, diagnostics, stats: { ms: Date.now() - started } };
      }
      if (psn00b) {
        await fsp.writeFile(out.exe, elfToPsExe(await fsp.readFile(out.elf), { stack: RAM_TOP }));
      } else {
        const oc = await run(objcopy, ['-O', 'binary', out.elf, out.exe], runOpts);
        if (oc.code !== 0) throw new Error(`objcopy (ps-exe) fehlgeschlagen:\n${oc.stderr}`);
      }
    } else {
      log('EXE ist aktuell.\n');
    }

    // memory statistics
    const stats = { ms: 0, exeSize: (await fsp.stat(out.exe)).size };
    try {
      const sym = (await run(nm, [out.elf], runOpts)).stdout;
      const get = (n) => {
        const m = new RegExp('^([0-9a-fA-F]+)\\s+\\w\\s+' + n + '$', 'm').exec(sym);
        return m ? parseInt(m[1], 16) : null;
      };
      const bssEnd = get('__bss_end') || get('_end');   // nugget | PSn00bSDK
      const bssStart = get('__bss_start');
      if (bssEnd) {
        stats.ramUsed = bssEnd - RAM_BASE;
        stats.ramFree = RAM_TOP - bssEnd;
        stats.bss = bssStart ? bssEnd - bssStart : 0;
      }
    } catch {
      /* stats are optional */
    }
    if (stats.ramUsed) {
      log(`Speicher: ${formatBytes(stats.ramUsed)} belegt (EXE ${formatBytes(stats.exeSize)}, BSS ${formatBytes(stats.bss)}), ` +
        `${formatBytes(stats.ramFree)} frei für Heap und Stack.\n`);
    }

    // 5) disc image --------------------------------------------------------------------------
    if (opts.disc !== false) {
      if (!optional.mkpsxiso.found) {
        log('Hinweis: mkpsxiso fehlt, es wird nur die EXE gebaut (kein CD-Image).\n');
      } else {
        await this._buildDisc(project, out, assetResults, optional.mkpsxiso.path, runOpts, log);
        stats.discSize = (await fsp.stat(out.bin)).size;
      }
    }

    stats.ms = Date.now() - started;
    log(`\nFertig in ${(stats.ms / 1000).toFixed(1)} s → ${path.relative(project.dir, stats.discSize ? out.cue : out.exe)}\n`);
    return { ok: true, outputs: out, diagnostics, stats };
  }

  async _isStale(u, flagsChanged) {
    if (flagsChanged) return true;
    const objM = await mtime(u.obj);
    if (!objM) return true;
    if ((await mtime(u.src)) > objM) return true;
    if (!u.dep) return false;
    let deps;
    try {
      deps = parseDepFile(await fsp.readFile(u.dep, 'utf8'));
    } catch {
      return true;
    }
    for (const d of deps) {
      const m = await mtime(path.resolve(path.dirname(u.src), d));
      if (!m || m > objM) return true;
    }
    return false;
  }

  async _buildDisc(project, out, assetResults, mkpsxiso, runOpts, log) {
    const cfg = project.config;
    const disc = cfg.disc;
    await ensureDir(out.discDir);
    const exeName = (disc.exe || 'MAIN.EXE').toUpperCase();
    const cnf = path.join(out.discDir, 'SYSTEM.CNF');
    await fsp.writeFile(cnf, `BOOT=cdrom:\\${exeName};1\r\nTCB=4\r\nEVENT=10\r\nSTACK=801FFFF0\r\n`);

    const files = [
      { name: 'SYSTEM.CNF', type: 'data', source: cnf },
      { name: exeName, type: 'data', source: out.exe },
    ];
    for (const { asset, file } of assetResults) {
      const t = assets.TYPES[asset.type];
      if (!(asset.disc || t.discOnly)) continue;
      files.push({ name: asset.discName, type: asset.type === 'xa' ? 'xa' : asset.type === 'str' ? 'str' : 'data', source: file });
    }
    for (const f of disc.files || []) {
      files.push({ name: f.name, type: f.type || 'data', source: path.resolve(project.dir, f.source) });
    }
    const seen = new Set();
    for (const f of files) {
      const key = f.name.toUpperCase();
      if (seen.has(key)) throw new Error(`Dateiname doppelt auf der CD: ${f.name}`);
      seen.add(key);
    }

    const vol = (disc.volume || 'PS1GAME').toUpperCase().slice(0, 32);
    const lic = disc.licenseFile ? `        <license file="${xmlEscape(path.resolve(project.dir, disc.licenseFile))}"/>\n` : '';
    const xml =
      `<?xml version="1.0" encoding="UTF-8"?>\n` +
      `<!-- generated by PS1 IDE -->\n` +
      `<iso_project image_name="${xmlEscape(out.bin)}" cue_sheet="${xmlEscape(out.cue)}">\n` +
      `    <track type="data">\n` +
      `        <identifiers system="PLAYSTATION" application="PLAYSTATION" volume="${xmlEscape(vol)}" volume_set="${xmlEscape(vol)}"\n` +
      `            publisher="${xmlEscape((disc.publisher || '').toUpperCase())}" data_preparer="PS1IDE" copyright="${xmlEscape((disc.copyright || '').toUpperCase())}"/>\n` +
      lic +
      `        <directory_tree>\n` +
      files.map((f) => `            <file name="${xmlEscape(f.name)}" type="${f.type}" source="${xmlEscape(f.source)}"/>\n`).join('') +
      `            <dummy sectors="1024"/>\n` +
      `        </directory_tree>\n` +
      `    </track>\n` +
      `</iso_project>\n`;
    const xmlFile = path.join(out.discDir, 'disc.xml');
    await fsp.writeFile(xmlFile, xml);
    log(`CD-Image (${files.length} Dateien) …\n`);
    const res = await run(mkpsxiso, ['-y', '-q', '-o', out.bin, '-c', out.cue, xmlFile], { ...runOpts, cwd: out.discDir });
    const text = (res.stdout + res.stderr).trim();
    if (text) log(indent(text) + '\n');
    if (res.code !== 0) throw new Error(`mkpsxiso ist fehlgeschlagen (Code ${res.code}).`);
  }

  async clean(project) {
    await fsp.rm(path.join(project.dir, 'build'), { recursive: true, force: true });
  }
}

function indent(text) {
  return text
    .split(/\r?\n/)
    .map((l) => '    ' + l)
    .join('\n');
}

module.exports = { Builder, parseDiagnostics, parseDepFile };
