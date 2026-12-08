'use strict';
// Launches PCSX-Redux with the built disc image or EXE and streams its TTY output.
const fs = require('fs');
const path = require('path');
const { spawn, spawnSync } = require('child_process');

class Runner {
  constructor({ toolchain, settings }) {
    this.toolchain = toolchain;
    this.settings = settings;
    this.child = null;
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
   * opts: { mode: 'iso'|'exe', cue, exe, projectDir, gdb, gdbPort, extraArgs, onOutput(text), onExit(code) }
   * With gdb the emulator waits paused for the debugger and uses the interpreter (the dynarec
   * ignores breakpoints).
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
    if (opts.gdb) {
      args.push('-gdb', '-gdb-port', String(opts.gdbPort || 3333), '-debugger', '-interpreter');
      restore = rememberDebugSettings(cfgFile);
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
      if (opts.onOutput) opts.onOutput(`Emulator konnte nicht gestartet werden: ${err.message}\n`);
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

  stop() {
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

module.exports = { Runner, rememberDebugSettings, restorePendingDebugSettings, skipUpdatePrompt };
