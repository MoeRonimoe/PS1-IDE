'use strict';
// Toolchain management: which external tools the IDE needs, where they are, and how to install them.
const fs = require('fs');
const fsp = fs.promises;
const path = require('path');
const { IS_WIN, EXE, which, findFile, run, exists } = require('./util');
const { download, extractZip, sha256File } = require('./download');
const blenderLib = require('./blender');
const { tr, trMark } = require('./i18n');

/**
 * Component definitions. `marker` is the file whose presence identifies an install;
 * `root(markerPath)` maps it to the path the builder uses (a bin dir, an SDK dir or an exe).
 * `download.sources` lists the archives that can provide the component, best first. Every source is
 * pinned by sha256, so it may be fetched from any mirror (the user's own ones included) and is
 * verified before use. `resolveUrl` is used for rolling releases (the emulator nightly).
 */
const COMPONENTS = [
  {
    id: 'gcc',
    name: 'MIPS GCC',
    installs: '14.2.0',
    description: trMark('C/C++-Compiler, Assembler und Linker für die PS1-CPU (mipsel-none-elf).'),
    required: true,
    marker: 'mipsel-none-elf-gcc' + EXE,
    root: (m) => path.dirname(m), // bin directory
    systemCandidates: () => [
      which('mipsel-none-elf-gcc'),
      IS_WIN && process.env.APPDATA && path.join(process.env.APPDATA, 'mips', 'mips', 'bin', 'mipsel-none-elf-gcc.exe'),
    ],
    download: IS_WIN && {
      sources: [
        {
          label: trMark('GCC 14.2.0 (pcsx-redux-Projekt)'),
          url: 'https://static.grumpycoder.net/pixel/mips/g++-mipsel-none-elf-14.2.0.zip',
          file: 'g++-mipsel-none-elf-14.2.0.zip',
          sha256: '9bd9ce3c7de3d7d6bea77872da3c800f46a7158435c1937c53ce0970c37fef06',
          size: 80236857,
        },
        {
          // fallback from a second, independent host (GitHub release of PSn00bSDK)
          label: trMark('GCC 12.3.0 (PSn00bSDK-Release)'),
          url: 'https://github.com/Lameguy64/PSn00bSDK/releases/download/v0.24/gcc-mipsel-none-elf-12.3.0-windows.zip',
          file: 'gcc-mipsel-none-elf-12.3.0-windows.zip',
          sha256: '51df48145d5ef4b396d3932b72ccba538cc605c7c7745b32c58c277aa00523c5',
          size: 63077446,
        },
      ],
    },
    version: async (bin) => firstLine((await run(path.join(bin, 'mipsel-none-elf-gcc' + EXE), ['--version'])).stdout),
    license: 'GPL-3.0 (GCC/Binutils)',
  },
  {
    id: 'psyq',
    name: 'PSYQ SDK',
    installs: '4.7 (konvertiert)',
    description: trMark('Original-Bibliotheken von Sony (libgpu, libgte, libcd, libspu …) im GCC-Format. Proprietär, wird deshalb nur heruntergeladen und nicht mitgeliefert.'),
    required: true,
    sdk: 'psyq',
    marker: 'libgpu.h',
    // <root>/include/libgpu.h -> <root>
    root: (m) => path.dirname(path.dirname(m)),
    validate: (dir) => fs.existsSync(path.join(dir, 'lib', 'libgpu.a')),
    systemCandidates: () => [],
    download: {
      sources: [
        {
          label: trMark('PSYQ 4.7 konvertiert (psx.arthus.net)'),
          url: 'https://psx.arthus.net/sdk/Psy-Q/psyq-4_7-converted-light.zip',
          file: 'psyq-4_7-converted-light.zip',
          sha256: '10ffdcd912feffddebe6955ea346bbd5de2f912ce952bfc703994cde49180c2a',
          size: 675811,
        },
      ],
    },
    license: trMark('Sony Computer Entertainment (proprietär)'),
  },
  {
    id: 'psn00bsdk',
    name: 'PSn00bSDK',
    installs: '0.24',
    description: trMark('Freies Open-Source-SDK (libpsxgpu, libpsxgte, libpsxcd, libpsxspu …) als Alternative zu PSYQ. Nur für Projekte, die mit PSn00bSDK angelegt werden.'),
    required: false,
    sdk: 'psn00bsdk',
    // <root>/include/libpsn00b/psxgpu.h -> <root>
    marker: 'psxgpu.h',
    root: (m) => path.dirname(path.dirname(path.dirname(m))),
    validate: (dir) => fs.existsSync(path.join(dir, 'lib', 'libpsn00b', 'ldscripts', 'exe.ld')),
    systemCandidates: () => [
      // the SDK's own convention: PSN00BSDK_LIBS points to <root>/lib/libpsn00b
      process.env.PSN00BSDK_LIBS && path.resolve(process.env.PSN00BSDK_LIBS, '..', '..'),
      which('elf2x') && path.dirname(path.dirname(which('elf2x'))),
    ],
    download: {
      sources: [
        {
          label: 'PSn00bSDK 0.24 (GitHub)',
          url: 'https://github.com/Lameguy64/PSn00bSDK/releases/download/v0.24/PSn00bSDK-0.24-win32.zip',
          file: 'PSn00bSDK-0.24-win32.zip',
          sha256: '13a355afa89ecb2505882388841c42d9d231d40bbbe9ae22eb5e16abe19b2ea7',
          size: 75100474,
        },
      ],
      // the archive brings its own GCC (170 MB unpacked); the IDE's compiler is used instead
      // (with or without a top folder, for archives packed by hand)
      extract: (name) => /(^|\/)(include\/libpsn00b|lib\/libpsn00b|share\/psn00bsdk)(\/|$)/.test(name),
    },
    version: async (dir) => {
      const info = JSON.parse(await fsp.readFile(path.join(dir, 'lib', 'libpsn00b', 'build.json'), 'utf8'));
      return `PSn00bSDK ${info.version}`;
    },
    license: 'MPL-2.0',
  },
  {
    id: 'mkpsxiso',
    name: 'mkpsxiso',
    installs: '2.30',
    description: trMark('Erzeugt das CD-Image (.bin/.cue) mit SYSTEM.CNF, EXE, XA- und STR-Dateien.'),
    required: true,
    marker: 'mkpsxiso' + EXE,
    root: (m) => m,
    systemCandidates: () => [which('mkpsxiso')],
    download: IS_WIN && {
      sources: [
        {
          label: 'mkpsxiso 2.30 (GitHub)',
          url: 'https://github.com/Lameguy64/mkpsxiso/releases/download/v2.30/mkpsxiso-2.30-win64.zip',
          file: 'mkpsxiso-2.30-win64.zip',
          sha256: '7d3963cd322df365766cee1dbc3e405ea103bbe4e11c0db86c9688b32f5a1017',
          size: 688613,
        },
      ],
    },
    version: async (exe) => firstLine((await run(exe, ['--help'])).stdout),
    license: 'GPL-2.0',
  },
  {
    id: 'psxavenc',
    name: 'psxavenc',
    installs: '0.3.1',
    description: trMark('Wandelt Audio in VAG (Soundeffekte) und XA (Musik) sowie Videos in STR um.'),
    required: false,
    marker: 'psxavenc' + EXE,
    root: (m) => m,
    systemCandidates: () => [which('psxavenc')],
    download: IS_WIN && {
      sources: [
        {
          label: 'psxavenc 0.3.1 (GitHub)',
          url: 'https://github.com/WonderfulToolchain/psxavenc/releases/download/v0.3.1/psxavenc-windows.zip',
          file: 'psxavenc-0.3.1-windows.zip',
          sha256: 'b44a4cf5a8c293a27182cddcca513428b26f0e143189ad53e29e6729b3d9a7a5',
          size: 4650713,
        },
      ],
    },
    version: async (exe) => {
      const r = await run(exe, ['-V']);
      return firstLine(r.stdout + r.stderr);
    },
    license: 'MIT',
  },
  {
    id: 'pcsxredux',
    name: 'PCSX-Redux',
    installs: 'Nightly',
    description: trMark('Emulator mit Debugger, GDB-Server und TTY-Ausgabe zum Testen deiner Spiele.'),
    required: false,
    marker: 'pcsx-redux' + EXE,
    root: (m) => m,
    systemCandidates: () => [which('pcsx-redux')],
    download: IS_WIN && {
      // Rolling nightly build, resolved through the same manifest the emulator's own updater uses.
      // If that service is unreachable, the newest archive in the download cache is used instead.
      cachePattern: /^pcsx-redux.*\.zip$/i,
      resolveUrl: async () => {
        const base = 'https://distrib.app/storage/manifests/pcsx-redux/dev-win-x64/';
        const catalog = await (await fetch(base + 'manifest.json')).json();
        const latest = catalog.builds.reduce((a, b) => (b.id > a.id ? b : a));
        const info = await (await fetch(base + `manifest-${latest.id}.json`)).json();
        return { label: `PCSX-Redux Nightly ${latest.id}`, url: 'https://distrib.app' + info.path, file: path.basename(info.path), size: Number(info.size) };
      },
    },
    license: 'MIT',
  },
  {
    id: 'gdb',
    name: trMark('GDB (Debugger)'),
    installs: '12.1',
    description: trMark('Debugger für Haltepunkte, Einzelschritte und Variablen. Verbindet sich mit dem GDB-Server von PCSX-Redux.'),
    required: false,
    marker: 'gdb-multiarch' + EXE,
    root: (m) => m,
    systemCandidates: () => [
      which('gdb-multiarch'),
      IS_WIN && process.env.APPDATA && path.join(process.env.APPDATA, 'mips', 'mips', 'bin', 'gdb-multiarch.exe'),
    ],
    download: IS_WIN && {
      sources: [
        {
          label: trMark('GDB 12.1 (pcsx-redux-Projekt)'),
          url: 'https://static.grumpycoder.net/pixel/gdb-multiarch-windows/gdb-multiarch-12.1.zip',
          file: 'gdb-multiarch-12.1.zip',
          sha256: '27ecf4a283128be446e7dfd8863f9b033f91d4ea6d8dc9c060ffe94d4eea4b07',
          size: 25352096,
        },
      ],
    },
    version: async (exe) => firstLine((await run(exe, ['--version'])).stdout),
    license: 'GPL-3.0',
  },
  {
    // not downloaded by the IDE (several hundred MB, the user usually has it already)
    id: 'blender',
    name: 'Blender',
    description: trMark('Für Projekte mit vorgerenderten Hintergründen (Survival-Horror): rendert die Kamerabilder und schreibt Kameras, Boden und Auslöser als C-Code. Kostenlos von blender.org, ab Version 4.2. Wird nicht von der IDE installiert: gib den Pfad zu blender.exe an.'),
    required: false,
    homepage: 'https://www.blender.org/download/',
    marker: 'blender' + EXE,
    root: (m) => m,
    systemCandidates: () => [which('blender'), ...(IS_WIN ? blenderLib.windowsCandidates() : ['/Applications/Blender.app/Contents/MacOS/Blender'])],
    // an old Blender (e.g. 2.83 left over in Program Files) cannot run the exporter: skip it
    validate: (exe) => !blenderLib.tooOld(exe),
    whyInvalid: (p) => blenderLib.whyInvalid(p),
    version: (exe) => blenderLib.versionOf(exe),
    license: 'GPL-2.0+',
  },
];

function firstLine(s) {
  return String(s || '').split(/\r?\n/).find((l) => l.trim()) || '';
}

class Toolchain {
  constructor(settings) {
    this.settings = settings;
    this.dir = path.join(settings.dataDir, 'toolchain');
    this.downloadDir = path.join(settings.dataDir, 'downloads');
    this.cache = null;
  }

  components() {
    return COMPONENTS.map(({ id, name, installs, description, required, license, download: dl, sdk, homepage }) => ({
      sources: dl && dl.sources ? dl.sources.map((x) => ({ label: tr(x.label), url: x.url, file: x.file, sha256: x.sha256, size: x.size })) : [],
      id,
      name: tr(name),
      installs: installs || null,
      description: tr(description),
      required,
      license: license && tr(license),
      sdk: sdk || null,
      homepage: homepage || null,
      installable: Boolean(dl),
    }));
  }

  def(id) {
    const d = COMPONENTS.find((c) => c.id === id);
    if (!d) throw new Error(tr('Unbekannte Toolchain-Komponente: {id}', { id }));
    return d;
  }

  /** Accepts a marker file, a directory containing it, or the root itself. */
  _fromPath(def, p) {
    if (!p) return null;
    let stat;
    try {
      stat = fs.statSync(p);
    } catch {
      return null;
    }
    let marker = null;
    if (stat.isFile()) {
      if (path.basename(p).toLowerCase() === def.marker.toLowerCase()) marker = p;
      // another file next to it (e.g. blender-launcher.exe instead of blender.exe)
      else if (fs.existsSync(path.join(path.dirname(p), def.marker))) marker = path.join(path.dirname(p), def.marker);
      else return null;
    } else {
      marker = findFile(p, def.marker, def.id === 'psyq' ? 3 : 4);
    }
    if (!marker) return null;
    const root = def.root(marker);
    if (def.validate && !def.validate(root)) return null;
    return root;
  }

  /** Locate one component. Order: user override -> IDE-managed install -> system. */
  resolve(id) {
    const def = this.def(id);
    const custom = (this.settings.get('toolPaths') || {})[id];
    if (custom) {
      const p = this._fromPath(def, custom);
      if (p) return { id, found: true, path: p, source: 'custom' };
      return { id, found: false, path: custom, source: 'custom', error: (def.whyInvalid && def.whyInvalid(custom)) || tr('Pfad ungültig') };
    }
    const managed = this._fromPath(def, path.join(this.dir, id));
    if (managed) return { id, found: true, path: managed, source: 'ide' };
    for (const c of def.systemCandidates().filter(Boolean)) {
      const p = this._fromPath(def, c);
      if (p) return { id, found: true, path: p, source: 'system' };
    }
    return { id, found: false, path: null, source: null };
  }

  /** Status of all components, including version strings where cheap to obtain. */
  async status({ versions = true } = {}) {
    const out = [];
    for (const c of this.components()) {
      const r = this.resolve(c.id);
      const def = this.def(c.id);
      if (versions && r.found && def.version) {
        try {
          r.version = await def.version(r.path);
        } catch {
          r.version = '';
        }
      }
      out.push({ ...c, ...r });
    }
    return out;
  }

  /** Paths the builder needs; throws a readable error if something essential is missing. */
  require(ids) {
    const res = {};
    const missing = [];
    for (const id of ids) {
      const r = this.resolve(id);
      if (r.found) res[id] = r.path;
      else missing.push(tr(this.def(id).name));
    }
    if (missing.length) {
      const err = new Error(tr('Fehlende Toolchain-Komponenten: {list}. Öffne „Toolchain“ und installiere sie.', { list: missing.join(', ') }));
      err.code = 'TOOLCHAIN_MISSING';
      throw err;
    }
    return res;
  }

  setCustomPath(id, p) {
    const paths = { ...(this.settings.get('toolPaths') || {}) };
    if (p) paths[id] = p;
    else delete paths[id];
    this.settings.set('toolPaths', paths);
    return this.resolve(id);
  }

  // ------------------------------------------------------------------------------------------
  // installing
  // ------------------------------------------------------------------------------------------

  /** Base URLs of the user's own mirrors; `<mirror>/<file>` is tried after the official source. */
  mirrors() {
    return (this.settings.get('downloadMirrors') || []).map((m) => String(m).trim()).filter((m) => /^https?:\/\//.test(m));
  }

  /** Newest cached archive matching a rolling component (e.g. the emulator nightly). */
  async _cachedRolling(dl) {
    if (!dl.cachePattern || !(await exists(this.downloadDir))) return null;
    const files = (await fsp.readdir(this.downloadDir)).filter((f) => dl.cachePattern.test(f));
    if (!files.length) return null;
    const withTime = files.map((f) => ({ f, t: fs.statSync(path.join(this.downloadDir, f)).mtimeMs }));
    withTime.sort((a, b) => b.t - a.t);
    return { label: tr('{file} (aus dem Download-Cache)', { file: withTime[0].f }), file: withTime[0].f, cacheOnly: true };
  }

  /** Sources to try for a component, best first. */
  async _sources(def, onProgress) {
    const dl = def.download;
    if (!dl.resolveUrl) return dl.sources;
    const list = [];
    try {
      onProgress({ phase: 'resolve', message: tr('Suche aktuelle Version …') });
      list.push(await dl.resolveUrl());
    } catch (err) {
      onProgress({ phase: 'resolve', message: tr('Versionssuche fehlgeschlagen ({message}), nutze Cache …', { message: err.message }) });
    }
    const cached = await this._cachedRolling(dl);
    if (cached && !list.some((x) => x.file === cached.file)) list.push(cached);
    if (!list.length) throw new Error(tr('Die aktuelle Version konnte nicht ermittelt werden und es liegt kein Archiv im Download-Cache.'));
    return list;
  }

  /** Is the archive already in the download cache (and intact)? */
  async _cachedOk(src, file) {
    if (!(await exists(file))) return false;
    if (src.sha256) return (await sha256File(file)) === src.sha256;
    if (src.size) return fs.statSync(file).size === src.size;
    return true;
  }

  /** Get one source's archive into the download cache: cache -> official URL -> user mirrors. */
  async _fetchArchive(src, { onProgress, signal }) {
    const archive = path.join(this.downloadDir, src.file);
    if (await this._cachedOk(src, archive)) return archive;
    if (src.cacheOnly) throw new Error(tr('nicht mehr im Download-Cache'));
    const urls = [src.url, ...this.mirrors().map((m) => m.replace(/\/?$/, '/') + encodeURIComponent(src.file))].filter(Boolean);
    const errors = [];
    for (const url of urls) {
      try {
        await download(url, archive, {
          sha256: src.sha256,
          signal,
          onProgress: ({ received, total }) => onProgress({ phase: 'download', received, total: total || src.size || 0, url }),
        });
        return archive;
      } catch (err) {
        if (signal && signal.aborted) throw err;
        errors.push(`${new URL(url).host}: ${err.message}`);
      }
    }
    throw new Error(errors.join('; '));
  }

  /** Extract an archive into the managed toolchain dir and check that it contains the tool. */
  async _installArchive(def, archive, onProgress) {
    const target = path.join(this.dir, def.id);
    const staging = target + '.tmp';
    await fsp.rm(staging, { recursive: true, force: true });
    onProgress({ phase: 'extract', done: 0, total: 1 });
    await extractZip(archive, staging, {
      filter: def.download && def.download.extract,
      onProgress: ({ done, total }) => onProgress({ phase: 'extract', done, total }),
    });
    if (!this._fromPath(def, staging)) {
      await fsp.rm(staging, { recursive: true, force: true });
      throw new Error(tr('Archiv entpackt, aber {file} wurde darin nicht gefunden.', { file: def.marker }));
    }
    await fsp.rm(target, { recursive: true, force: true });
    await fsp.rename(staging, target);
    // A managed install should win over an old manual path.
    this.setCustomPath(def.id, null);
    this.cache = null;
    onProgress({ phase: 'done' });
    return this.resolve(def.id);
  }

  /** Download + extract a component, trying every known source and mirror in turn. */
  async install(componentId, { onProgress = () => {}, signal } = {}) {
    const def = this.def(componentId);
    if (!def.download) throw new Error(tr('{name} kann auf dieser Plattform nicht automatisch installiert werden.', { name: tr(def.name) }));
    const errors = [];
    let sources;
    try {
      sources = await this._sources(def, onProgress);
    } catch (err) {
      errors.push(err.message);
      sources = [];
    }
    for (const src of sources) {
      try {
        const archive = await this._fetchArchive(src, { onProgress, signal });
        const r = await this._installArchive(def, archive, onProgress);
        return { ...r, installedFrom: src.label ? tr(src.label) : src.file };
      } catch (err) {
        if (signal && signal.aborted) throw err;
        errors.push(`${src.label ? tr(src.label) : src.file}: ${err.message}`);
      }
    }
    const err = new Error(
      tr('{name} konnte aus keiner Quelle geladen werden.', { name: tr(def.name) }) + '\n' + errors.map((e) => '• ' + e).join('\n') + '\n\n' +
        tr('Auswege: die Datei anderswo besorgen und „Archiv wählen …“ benutzen, ein Offline-Paket importieren, einen eigenen Download-Spiegel eintragen oder über „Pfad wählen …“ eine vorhandene Installation angeben.'),
    );
    err.code = 'DOWNLOAD_FAILED';
    throw err;
  }

  /**
   * Install from an archive the user picked. A known checksum is accepted silently; an unknown
   * archive (e.g. a newer version) only with force, and it must still contain the tool.
   */
  async installFromArchive(componentId, file, { force = false, onProgress = () => {} } = {}) {
    const def = this.def(componentId);
    const sum = await sha256File(file);
    const known = (def.download && def.download.sources ? def.download.sources : []).find((x) => x.sha256 === sum);
    if (!known && !force) {
      const err = new Error(tr('Die Prüfsumme von {file} ist der IDE nicht bekannt (SHA-256 {sum}…).', { file: path.basename(file), sum: sum.slice(0, 16) }));
      err.code = 'UNKNOWN_ARCHIVE';
      throw err;
    }
    // keep a copy in the cache so that it also ends up in offline packages
    await fsp.mkdir(this.downloadDir, { recursive: true });
    const cached = path.join(this.downloadDir, known ? known.file : path.basename(file));
    if (path.resolve(cached) !== path.resolve(file)) await fsp.copyFile(file, cached);
    const r = await this._installArchive(def, cached, onProgress);
    return { ...r, installedFrom: known ? tr(known.label) : path.basename(file), verified: Boolean(known) };
  }

  // ------------------------------------------------------------------------------------------
  // offline packages: all downloaded archives + a manifest, e.g. on a USB stick or a NAS
  // ------------------------------------------------------------------------------------------

  async exportOffline(dir) {
    await fsp.mkdir(dir, { recursive: true });
    const manifest = { format: 1, created: new Date().toISOString(), components: [] };
    for (const def of COMPONENTS) {
      if (!def.download) continue;
      const candidates = def.download.sources ? def.download.sources.slice() : [];
      const rolling = await this._cachedRolling(def.download);
      if (rolling) candidates.push(rolling);
      for (const src of candidates) {
        const file = path.join(this.downloadDir, src.file);
        if (!(await exists(file))) continue;
        const sum = await sha256File(file);
        if (src.sha256 && sum !== src.sha256) continue;
        await fsp.copyFile(file, path.join(dir, src.file));
        manifest.components.push({ id: def.id, file: src.file, sha256: sum, size: fs.statSync(file).size, label: src.label || src.file });
        break; // one archive per component is enough
      }
    }
    await fsp.writeFile(path.join(dir, 'ps1ide-toolchain.json'), JSON.stringify(manifest, null, 2));
    return manifest;
  }

  /** Install everything an offline package folder provides. Files are matched by checksum. */
  async importOffline(dir, { onProgress = () => {} } = {}) {
    let manifest = null;
    try {
      manifest = JSON.parse(await fsp.readFile(path.join(dir, 'ps1ide-toolchain.json'), 'utf8'));
    } catch {
      /* a plain folder of archives works too */
    }
    const zips = (await fsp.readdir(dir)).filter((f) => /\.zip$/i.test(f));
    const sums = new Map();
    for (const f of zips) sums.set(await sha256File(path.join(dir, f)), f);
    const results = [];
    for (const def of COMPONENTS) {
      if (!def.download) continue;
      let file = null;
      for (const src of def.download.sources || []) if (sums.has(src.sha256)) file = sums.get(src.sha256);
      const entry = manifest && manifest.components.find((c) => c.id === def.id);
      if (!file && entry && sums.get(entry.sha256) === entry.file) file = entry.file;
      if (!file && def.download.cachePattern) file = zips.find((f) => def.download.cachePattern.test(f)) || null;
      if (!file) {
        results.push({ id: def.id, name: tr(def.name), ok: false, message: tr('nicht im Paket') });
        continue;
      }
      try {
        await this.installFromArchive(def.id, path.join(dir, file), { force: true, onProgress: (p) => onProgress({ id: def.id, ...p }) });
        results.push({ id: def.id, name: tr(def.name), ok: true, message: file });
      } catch (err) {
        results.push({ id: def.id, name: tr(def.name), ok: false, message: err.message });
      }
    }
    return results;
  }

  async uninstall(id) {
    await fsp.rm(path.join(this.dir, id), { recursive: true, force: true });
    return this.resolve(id);
  }
}

module.exports = { Toolchain, COMPONENTS };
