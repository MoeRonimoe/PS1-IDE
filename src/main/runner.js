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
   * opts: { mode: 'iso'|'exe', cue, exe, projectDir, gdb, extraArgs, onOutput(text), onExit(code) }
   */
  start(opts) {
    this.stop();
    const emu = this.toolchain.require(['pcsxredux']).pcsxredux;
    const emuSettings = this.settings.get('emulator') || {};
    const configDir = path.join(this.settings.dataDir, 'emulator');
    fs.mkdirSync(configDir, { recursive: true });

    // -portable keeps the IDE's emulator settings separate from a personal PCSX-Redux setup.
    const args = ['-portable', configDir, '-run'];
    const bios = this.findBios(emu);
    if (bios) args.push('-bios', bios);
    if (emuSettings.fastboot !== false) args.push('-fastboot');
    if (emuSettings.stdout !== false) args.push('-stdout');
    if (opts.gdb) args.push('-gdb', '-gdb-port', String(opts.gdbPort || 3333));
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
      const wasCurrent = this.child === child;
      if (wasCurrent) this.child = null;
      // an old instance replaced by a restart must not report "stopped" for the new one
      if (opts.onExit && (wasCurrent || !this.child)) opts.onExit(code);
    });
    return { args, bios };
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

module.exports = { Runner };
