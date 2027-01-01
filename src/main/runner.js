'use strict';
// Launches PCSX-Redux with the built disc image or EXE and streams its TTY output.
const fs = require('fs');
const path = require('path');
const net = require('net');
const { spawn, spawnSync } = require('child_process');
const { tr } = require('./i18n');

class Runner {
  constructor({ toolchain, settings }) {
    this.toolchain = toolchain;
    this.settings = settings;
    this.child = null;
    this.discs = null;     // multi-disc build: [{ n, cue }], swapped through the GDB server
    this.swapPort = 0;
    this.disc = 0;         // the disc in the emulator
    this.configDir = null;
  }

  get running() {
    return Boolean(this.child);
  }

  /** BIOS to use: user choice -> OpenBIOS shipped with the emulator -> OpenBIOS of the IDE-managed emulator. */
  findBios(emuExe) {
    const emu = this.settings.get('emulator') || {};
    if (emu.bios && fs.existsSync(emu.bios)) return emu.bios;
    const candidates = [
      path.join(path.dirname(emuExe), 'openbios.bin'),
      path.join(this.toolchain.dir, 'pcsxredux', 'openbios.bin'),
    ];
    return candidates.find((c) => fs.existsSync(c)) || null;
  }

  /**
   * Start the emulator.
   * opts: { mode: 'iso'|'exe', cue, exe, projectDir, gdb, gdbPort, discs, swapPort, extraArgs, onOutput(text), onExit(code) }
   * With gdb the emulator waits paused for the debugger and uses the interpreter (the dynarec
   * ignores breakpoints).
   * discs (several discs) with swapPort: the GDB server runs without the debugger, so swapDisc()
   * can put another disc in (with gdb the debugger's port is used for that).
   */
  start(opts) {
    this.stop();
    const emu = this.toolchain.require(['pcsxredux']).pcsxredux;
    const emuSettings = this.settings.get('emulator') || {};
    const configDir = path.join(this.settings.dataDir, 'emulator');
    fs.mkdirSync(configDir, { recursive: true });

    // -portable keeps the IDE's emulator settings separate from a personal PCSX-Redux setup.
    const args = ['-portable', configDir];
    if (!opts.gdb) args.push('-run');
    const bios = this.findBios(emu);
    if (bios) args.push('-bios', bios);
    if (emuSettings.fastboot !== false) args.push('-fastboot');
    if (emuSettings.stdout !== false) args.push('-stdout');
    let restore = null;
    const cfgFile = path.join(configDir, 'pcsx.json');
    const multi = opts.mode !== 'exe' && Array.isArray(opts.discs) && opts.discs.length > 1;
    this.discs = multi ? opts.discs : null;
    this.disc = multi ? 1 : 0;
    this.configDir = configDir;
    this.swapPort = 0;
    if (opts.gdb) {
      args.push('-gdb', '-gdb-port', String(opts.gdbPort || 3333), '-debugger', '-interpreter');
      restore = rememberDebugSettings(cfgFile);
      if (multi) this.swapPort = opts.gdbPort || 3333;
    } else if (multi && opts.swapPort) {
      // only the GDB server (for "monitor mountcd"), still with the fast dynarec
      args.push('-gdb', '-gdb-port', String(opts.swapPort));
      restore = rememberDebugSettings(cfgFile);
      this.swapPort = opts.swapPort;
    } else {
      restorePendingDebugSettings(cfgFile);
    }
    skipUpdatePrompt(cfgFile);
    if (opts.mode === 'exe') {
      args.push('-loadexe', opts.exe);
      // PCdrv lets the program read files from the project folder without a CD image.
      if (opts.projectDir) args.push('-pcdrv', '-pcdrvbase', opts.projectDir);
    } else {
      args.push('-iso', opts.cue);
    }
    if (opts.extraArgs) args.push(...opts.extraArgs);

    const child = spawn(emu, args, { cwd: configDir, windowsHide: false });
    this.child = child;
    const forward = (d) => opts.onOutput && opts.onOutput(d.toString('utf8'));
    child.stdout.on('data', forward);
    child.stderr.on('data', forward);
    child.on('error', (err) => {
      if (opts.onOutput) opts.onOutput(tr('Emulator konnte nicht gestartet werden: {message}', { message: err.message }) + '\n');
    });
    child.on('exit', (code) => {
      if (restore) restore();
      const wasCurrent = this.child === child;
      if (wasCurrent) this.child = null;
      // an old instance replaced by a restart must not report "stopped" for the new one
      if (opts.onExit && (wasCurrent || !this.child)) opts.onExit(code);
    });
    return { args, bios, configFile: cfgFile };
  }

  /**
   * Put disc n of a multi-disc build into the running emulator, as if the player swapped it.
   * PCSX-Redux's GDB server takes "monitor mountcd <path>" (path without spaces); the game sees
   * the new disc on its next read (ps1lib disc_poll).
   */
  async swapDisc(n) {
    if (!this.child) throw new Error(tr('Der Emulator läuft nicht.'));
    if (!this.discs || !this.swapPort) throw new Error(tr('Das Projekt hat nur eine CD (Projekteinstellungen › Anzahl CDs).'));
    const d = this.discs.find((x) => x.n === n);
    if (!d) throw new Error(tr('Das Projekt hat keine CD {n}.', { n }));
    if (!fs.existsSync(d.cue)) throw new Error(tr('CD {n} fehlt ({path}). Bitte neu bauen.', { n, path: path.basename(d.cue) }));
    const answer = await gdbMonitor(this.swapPort, `mountcd ${mountPath(d.cue, this.configDir)}`);
    // PCSX-Redux ends every monitor command with OK, a wrong call only shows in the text (Usage: ...)
    if (!/OK/.test(answer) || /usage/i.test(answer)) throw new Error(tr('Der Emulator hat die CD nicht genommen: {answer}', { answer: answer || tr('keine Antwort') }));
    this.disc = n;
    return n;
  }

  stop() {
    this.discs = null;
    this.disc = 0;
    if (this.child) {
      const child = this.child;
      this.child = null;
      try {
        if (process.platform === 'win32' && child.pid) {
          // pcsx-redux.exe is only a launcher for pcsx-redux.main: end the whole process tree,
          // otherwise the emulator window stays open and keeps the disc image locked
          spawnSync('taskkill', ['/PID', String(child.pid), '/T', '/F'], { windowsHide: true, stdio: 'ignore' });
        } else {
          child.kill();
        }
      } catch {
        /* already gone */
      }
    }
  }
}

/**
 * PCSX-Redux writes command-line switches into its config when it closes. Remember the debugger
 * settings before a debug run and put them back afterwards, so later normal runs keep the fast
 * dynarec and no GDB server. The snapshot is also kept in a file next to the config: if the IDE
 * ends before the emulator (crash, closed while debugging), the next run puts them back.
 */
function rememberDebugSettings(file) {
  restorePendingDebugSettings(file);
  const before = pickDebugSettings(readJson(file));
  try {
    fs.writeFileSync(snapshotFile(file), JSON.stringify(before));
  } catch {
    /* restoring after this run still works */
  }
  return () => {
    applyDebugSettings(file, before);
    fs.rmSync(snapshotFile(file), { force: true });
  };
}

/** Put back the settings of a debug run whose emulator outlived the IDE. */
function restorePendingDebugSettings(file) {
  const before = readJson(snapshotFile(file));
  if (!before) return;
  applyDebugSettings(file, before);
  fs.rmSync(snapshotFile(file), { force: true });
}

/**
 * The IDE updates the emulator itself (toolchain page): no question about PCSX-Redux's own
 * auto update on the first start. A missing config gets just these keys; PCSX-Redux fills in
 * the rest.
 */
function skipUpdatePrompt(file) {
  let cfg = {};
  if (fs.existsSync(file)) {
    cfg = readJson(file);
    if (!cfg || (cfg.emulator && cfg.emulator.ShownAutoUpdateConfig)) return;
  }
  cfg.emulator = { ...(cfg.emulator || {}), ShownAutoUpdateConfig: true, AutoUpdate: false };
  try {
    fs.writeFileSync(file, JSON.stringify(cfg, null, 2));
  } catch {
    /* only a question less */
  }
}

/**
 * Path for "mountcd": the GDB server splits the command at spaces. A cue path with spaces gets a
 * copy in <configDir>/discs that names the .bin with its full path (PCSX-Redux accepts that), and
 * if even that folder has spaces, the copy is given relative to the emulator's working folder.
 */
function mountPath(cue, configDir) {
  const abs = path.resolve(cue);
  if (!/\s/.test(abs)) return abs.replace(/\\/g, '/');
  const dir = path.join(configDir, 'discs');
  fs.mkdirSync(dir, { recursive: true });
  const text = fs.readFileSync(abs, 'utf8').replace(/FILE\s+"([^"]+)"/gi, (m, f) => `FILE "${path.resolve(path.dirname(abs), f)}"`);
  const copy = path.join(dir, path.basename(abs).replace(/\s+/g, '_'));
  fs.writeFileSync(copy, text);
  return /\s/.test(copy) ? path.relative(configDir, copy).replace(/\\/g, '/') : copy.replace(/\\/g, '/');
}

/** Send one "monitor" command to a GDB server (remote protocol: $qRcmd,<hex>#<sum>); resolves with its answer. */
function gdbMonitor(port, command, ms = 5000) {
  const body = 'qRcmd,' + Buffer.from(command, 'utf8').toString('hex');
  let sum = 0;
  for (const c of body) sum = (sum + c.charCodeAt(0)) & 255;
  const packet = '$' + body + '#' + sum.toString(16).padStart(2, '0');
  return new Promise((resolve, reject) => {
    const sock = net.connect({ port, host: '127.0.0.1' });
    let got = '';
    const done = (fn, v) => {
      clearTimeout(timer);
      sock.destroy();
      fn(v);
    };
    const timer = setTimeout(() => done(reject, new Error(tr('Der GDB-Server des Emulators antwortet nicht.'))), ms);
    sock.once('connect', () => sock.write(packet));
    sock.on('data', (d) => {
      got += d.toString('latin1');
      // output packets ($O<hex>) are the server's text, $OK / $Enn ends the command
      const end = /\$(OK|E[0-9a-fA-F]{2})#/.exec(got);
      if (!end) return;
      const text = [...got.matchAll(/\$O([0-9a-fA-F]+)#/g)].map((m) => Buffer.from(m[1], 'hex').toString('utf8')).join('');
      done(resolve, `${text.trim()} ${end[1]}`.trim());
    });
    sock.once('error', (err) => done(reject, new Error(tr('Keine Verbindung zum GDB-Server des Emulators ({message}).', { message: err.message }))));
  });
}

const snapshotFile = (file) => `${file}.ps1ide-debug`;

function readJson(file) {
  try {
    return JSON.parse(fs.readFileSync(file, 'utf8'));
  } catch {
    return null;
  }
}

function pickDebugSettings(cfg) {
  const emu = (cfg && cfg.emulator) || {};
  const dbg = emu.Debug || {};
  return { Debug: dbg.Debug ?? false, GdbServer: dbg.GdbServer ?? false, Dynarec: emu.Dynarec ?? true };
}

function applyDebugSettings(file, before) {
  const cfg = readJson(file);
  if (!cfg || !cfg.emulator) return;
  const now = pickDebugSettings(cfg);
  if (now.Debug === before.Debug && now.GdbServer === before.GdbServer && now.Dynarec === before.Dynarec) return;
  cfg.emulator.Debug = { ...(cfg.emulator.Debug || {}), Debug: before.Debug, GdbServer: before.GdbServer };
  cfg.emulator.Dynarec = before.Dynarec;
  try {
    fs.writeFileSync(file, JSON.stringify(cfg, null, 2));
  } catch {
    /* the emulator may still hold it; not worth an error */
  }
}

module.exports = { Runner, rememberDebugSettings, restorePendingDebugSettings, skipUpdatePrompt, gdbMonitor, mountPath };
