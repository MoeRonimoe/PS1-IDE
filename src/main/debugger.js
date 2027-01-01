'use strict';
// Debug session: PCSX-Redux (GDB server, paused) + gdb-multiarch (MI). The renderer talks to it
// through the debug:* IPC handlers in main.js.

const fs = require('fs');
const net = require('net');
const path = require('path');
const { EventEmitter } = require('events');
const { GdbSession, miQuote } = require('./gdb');
const { readElf, isReturnAddress } = require('./elf');
const { tr } = require('./i18n');

/** A free TCP port on localhost (so a running PCSX-Redux of the user's own is never hit). */
function freePort() {
  return new Promise((resolve, reject) => {
    const srv = net.createServer();
    srv.unref();
    srv.on('error', reject);
    srv.listen(0, '127.0.0.1', () => {
      const { port } = srv.address();
      srv.close(() => resolve(port));
    });
  });
}

/** Wait until something listens on the port. */
async function waitForPort(port, ms) {
  const end = Date.now() + ms;
  while (Date.now() < end) {
    const ok = await new Promise((resolve) => {
      const sock = net.connect({ port, host: '127.0.0.1' });
      sock.once('connect', () => {
        sock.destroy();
        resolve(true);
      });
      sock.once('error', () => resolve(false));
    });
    if (ok) return true;
    await new Promise((r) => setTimeout(r, 250));
  }
  return false;
}

// GDB console lines that only confuse in the IDE
const NOISE = [
  /^PCSX::MIPS>\s*/,
  /GDB is unable to find the start of the function/,
  /and thus can't determine the size of that function's stack frame/,
  /This means that GDB may be unable to access that stack frame/,
  /the frames below it\./,
  /This problem is most likely caused by an invalid program counter/,
  /stack pointer\./,
  /However, if you think GDB should simply search farther back/,
  /for code which looks like the beginning of a/,
  /function, you can increase the range of the search/,
  /heuristic-fence-post' command\./,
];

const isBreakpointHit = (res) => Boolean(res && res.reason === 'breakpoint-hit');

class Debugger extends EventEmitter {
  constructor({ toolchain, runner }) {
    super();
    this.toolchain = toolchain;
    this.runner = runner;
    this.gdb = null;
    this.projectDir = null;
    this.state = 'off';       // off | starting | running | stopped
    this.bps = new Map();     // rel file -> [{ id, line }]
    this.quiet = 0;           // > 0: stops caused by the IDE itself (breakpoint changes while running)
    this.pauseBps = null;     // temporary breakpoints of a running "pause" (ids)
    this.pauseTimer = null;
    this.elfPath = null;
    this.elfInfo = undefined; // readElf() result, null if unreadable
    this.lines = null;        // line table of the project's own sources [{ pc, line }]
    this.unwatch = null;
    this.lineBuf = '';
  }

  get active() {
    return this.state !== 'off';
  }

  setState(state, extra = {}) {
    this.state = state;
    this.emit('state', { state, ...extra });
  }

  /**
   * Start the emulator paused, connect gdb, set the breakpoints and run.
   * breakpoints: { 'src/main.c': [12, 40], ... } (project-relative, 1-based lines)
   */
  async start({ projectDir, elf, cue, exe, mode, discs, breakpoints, onEmuOutput }) {
    if (this.active) await this.stop();
    const gdbPath = this.toolchain.require(['gdb']).gdb;
    this.projectDir = projectDir;
    this.bps = new Map();
    this.elfPath = elf;
    this.elfInfo = undefined;
    this.lines = null;
    this.setState('starting');
    try {
      const port = await freePort();
      const r = this.runner.start({
        mode, cue, exe, projectDir, discs, gdb: true, gdbPort: port,
        onOutput: onEmuOutput,
        onExit: () => this.end(tr('Emulator beendet.')),
      });
      if (!(await waitForPort(port, 20000))) throw new Error(tr('Der GDB-Server des Emulators antwortet nicht.'));
      if (r.configFile) this.watchEmulator(r.configFile);

      const gdb = new GdbSession({ gdbPath, elf, cwd: projectDir });
      this.gdb = gdb;
      gdb.on('console', (t) => this.console(t));
      gdb.on('stopped', (res) => this.onStopped(res));
      gdb.on('running', () => {
        if (!this.quiet && this.state === 'stopped') this.setState('running');
      });
      gdb.on('exit', () => this.end('GDB beendet.'));
      gdb.start();

      await gdb.send('-gdb-set mi-async on');
      await gdb.send('-gdb-set confirm off');
      await gdb.send('-gdb-set print elements 64');
      // the emulator answers one packet per frame: code comes from the file instead (faster
      // stack traces and breakpoints)
      if (this.elf() && this.elf().readOnlyText) await gdb.send('-gdb-set trust-readonly-sections on');
      this.quiet++;
      const stopped = gdb.waitStopped(15000);
      await gdb.send(`-target-select remote 127.0.0.1:${port}`);
      await stopped.catch(() => {});
      this.quiet--;
      const verified = {};
      for (const [file, lines] of Object.entries(breakpoints || {})) verified[file] = await this.insert(file, lines);
      this.setState('running');
      await gdb.send('-exec-continue');
      return { args: r.args, bios: r.bios, breakpoints: verified };
    } catch (err) {
      await this.stop();
      throw err;
    }
  }

  /**
   * Closing the emulator window while gdb holds the program leaves PCSX-Redux hanging for half a
   * minute (it waits for gdb). Its config is written on closing: then ask the emulator for a
   * word of memory, and end the session if it no longer answers.
   */
  watchEmulator(file) {
    let checking = false;
    const onChange = async (cur, prev) => {
      if (cur.mtimeMs === prev.mtimeMs || checking || this.state !== 'stopped' || !this.gdb) return;
      checking = true;
      try {
        const gdb = this.gdb;
        const alive = await Promise.race([
          gdb.send('-data-read-memory-bytes 0x80000000 4').then(() => true, () => false),
          new Promise((resolve) => setTimeout(() => resolve(false), 3000)),
        ]);
        if (!alive && this.gdb === gdb) this.end(tr('Emulator geschlossen.'));
      } finally {
        checking = false;
      }
    };
    fs.watchFile(file, { interval: 1000 }, onChange);
    this.unwatch = () => fs.unwatchFile(file, onChange);
  }

  /** Console output of gdb, line by line, without known noise. */
  console(text) {
    this.lineBuf += text;
    let nl;
    while ((nl = this.lineBuf.indexOf('\n')) >= 0) {
      const line = this.lineBuf.slice(0, nl);
      this.lineBuf = this.lineBuf.slice(nl + 1);
      const clean = line.replace(/PCSX::MIPS>\s*/g, '');
      if (!clean.trim() || NOISE.some((re) => re.test(clean))) continue;
      this.emit('output', clean + '\n');
    }
  }

  rel(fullname) {
    if (!fullname || !this.projectDir) return null;
    const r = path.relative(this.projectDir, fullname);
    if (!r || r.startsWith('..') || path.isAbsolute(r)) return null;
    return r.replace(/\\/g, '/');
  }

  frameOf(f) {
    return {
      level: Number(f.level || 0),
      func: f.func && f.func !== '??' ? f.func : null,
      addr: f.addr,
      file: this.rel(f.fullname),
      fullname: f.fullname || null,
      line: f.line ? Number(f.line) : null,
    };
  }

  onStopped(res) {
    if (this.quiet) return;
    this.handleStop(res);
  }

  /** A stop to show: reason from gdb, a pause's temporary breakpoints cleared up. */
  async handleStop(res) {
    if (!this.gdb) return;
    let reason = (res && res.reason) || 'signal-received';
    let bkptno = res && res.bkptno ? Number(res.bkptno) : null;
    this.state = 'stopped';
    if (this.pauseBps) {
      const ids = this.pauseBps;
      this.pauseBps = null;
      clearTimeout(this.pauseTimer);
      if (ids.includes(bkptno)) {
        reason = 'pause';
        bkptno = null;
      }
      // the one that hit is gone already (temporary)
      await this.dropBreakpoints(ids.filter((id) => id !== Number(res && res.bkptno)));
    }
    await this.report({ reason, bkptno });
  }

  async report(info) {
    const gdb = this.gdb;
    if (!gdb) return;
    this.state = 'stopped';
    try {
      info.frames = await this.stack();
      info.locals = info.frames.length ? await this.locals(0) : [];
    } catch (err) {
      info.frames = info.frames || [];
      info.locals = [];
      info.error = err.message;
    }
    if (this.gdb !== gdb) return;   // the session ended meanwhile
    this.emit('state', { state: 'stopped', ...info });
  }

  async stack() {
    const r = await this.gdb.send('-stack-list-frames 0 40');
    return (r.stack || []).map((f) => this.frameOf(f));
  }

  /** Arguments and locals of a frame. Composite values come without value; use evaluate(). */
  async locals(level) {
    const r = await this.gdb.send(`-stack-list-variables --thread 1 --frame ${Number(level) || 0} --simple-values`);
    return (r.variables || []).map((v) => ({
      name: v.name,
      type: v.type || '',
      value: v.value ?? null,
      arg: v.arg === '1',
    }));
  }

  async evaluate(expr, level = 0) {
    this.requireStopped();
    const frame = `--thread 1 --frame ${Number(level) || 0}`;
    const r = await this.gdb.send(`-data-evaluate-expression ${frame} ${miQuote(expr)}`);
    // gdb shows u_char arrays (colours, CLUTs, buffers) as strings like "ÿPP": numbers say more
    if (/"/.test(r.value || '')) {
      try {
        await this.gdb.send(`-stack-select-frame ${Number(level) || 0}`);
        const type = await this.gdb.capture(`whatis ${expr}`);
        if (/\b(u_char|unsigned char|uint8_t|u8|u_int8_t)\b[^*]*\[/.test(type)) return (await this.gdb.capture(`output/u ${expr}`)).trim();
      } catch { /* keep gdb's own text */ } finally {
        // steps act on the selected frame: give it back to the innermost one
        await this.gdb.send('-stack-select-frame 0').catch(() => {});
      }
    }
    return r.value;
  }

  requireStopped() {
    if (!this.gdb || this.state !== 'stopped') throw new Error(tr('Das Programm läuft gerade – erst anhalten.'));
  }

  async run(cmd) {
    this.requireStopped();
    this.setState('running');
    await this.gdb.send(cmd);
  }

  continue() { return this.run('-exec-continue'); }
  stepOver() { return this.run('-exec-next'); }
  stepInto() { return this.run('-exec-step'); }
  stepOut() { return this.run('-exec-finish'); }

  /**
   * Stop the running program. The emulator pauses at the next exception, so an interrupt lands
   * in the BIOS handler (0x80000080), where gdb knows neither source nor caller. Then the program
   * runs on to the next place in the project's own code, caught by temporary breakpoints: the
   * first line of every own function and every return address into own code on the stack. If
   * none is reached soon (a loop without calls), every line gets one. Pausing again while that
   * waits stops right where the program is.
   */
  async pause() {
    if (!this.gdb || this.state !== 'running') return;
    this.quiet++;
    let res = null;
    let resumed = false;
    try {
      res = await this.interrupt();
      if (this.pauseBps || isBreakpointHit(res)) return;
      const frames = await this.stack().catch(() => []);
      if (frames.some((f) => f.file && f.line)) {
        res = { reason: 'pause' };
        return;
      }
      const ids = await this.insertTemporary(await this.pauseTargets());
      if (!ids.length) return;
      this.pauseBps = ids;
      res = undefined;
      this.emit('state', { state: 'running', pausing: true });
      this.pauseTimer = setTimeout(() => this.widenPause(ids).catch(() => {}), 1500);
      // not quiet any more before resuming: the stop may come right with gdb's answer
      resumed = true;
      this.quiet--;
      await this.gdb.send('-exec-continue');
    } finally {
      if (!resumed) this.quiet--;
      if (res !== undefined && this.gdb) await this.handleStop(res);
    }
  }

  /** The pause found no own code yet: breakpoints on every line. */
  async widenPause(ids) {
    if (this.pauseBps !== ids || this.state !== 'running' || !this.gdb) return;
    this.quiet++;
    let res = null;
    let resumed = false;
    try {
      res = await this.interrupt();
      if (this.pauseBps !== ids || isBreakpointHit(res)) return;
      const more = await this.insertTemporary((await this.userLines()).map((l) => l.pc));
      if (!more.length) return;
      this.pauseBps = ids.concat(more);
      res = undefined;
      resumed = true;
      this.quiet--;
      await this.gdb.send('-exec-continue');
    } finally {
      if (!resumed) this.quiet--;
      if (res !== undefined && this.gdb) await this.handleStop(res);
    }
  }

  /** Interrupt the program and wait for the stop; resolves with gdb's stop record (or null). */
  async interrupt() {
    const stopped = this.gdb.waitStopped(5000);
    await this.gdb.send('-exec-interrupt');
    return stopped.catch(() => null);
  }

  elf() {
    if (this.elfInfo === undefined) {
      try {
        this.elfInfo = readElf(this.elfPath);
      } catch {
        this.elfInfo = null;
      }
    }
    return this.elfInfo;
  }

  /** Line table of the project's own sources (gdb knows it from the ELF; no target traffic). */
  async userLines() {
    if (this.lines) return this.lines;
    const r = await this.gdb.send('-file-list-exec-source-files');
    const files = [...new Set((r.files || []).map((f) => f.fullname).filter((f) => this.rel(f)))];
    const seen = new Set();
    const lines = [];
    for (const file of files) {
      const l = await this.gdb.send(`-symbol-list-lines ${miQuote(file)}`).catch(() => null);
      for (const x of (l && l.lines) || []) {
        const pc = parseInt(x.pc, 16);
        if (Number(x.line) > 0 && !seen.has(pc)) {
          seen.add(pc);
          lines.push({ pc, line: Number(x.line) });
        }
      }
    }
    lines.sort((a, b) => a.pc - b.pc);
    this.lines = lines;
    return lines;
  }

  /** Addresses where the program next enters own code: function starts and return addresses. */
  async pauseTargets() {
    const elf = this.elf();
    const lines = await this.userLines();
    if (!elf) return lines.map((l) => l.pc);
    const own = new Map();   // function -> its lines (by address)
    for (const l of lines) {
      const fn = elf.functionAt(l.pc);
      if (!fn) continue;
      if (!own.has(fn)) own.set(fn, []);
      own.get(fn).push(l);
    }
    const targets = new Set();
    for (const ls of own.values()) {
      // first line after the prologue, where the locals are set up
      targets.add((ls.find((l) => l.line !== ls[0].line) || ls[0]).pc);
    }
    const isOwnReturn = (a) => own.has(elf.functionAt(a)) && isReturnAddress(elf, a);
    try {
      // (gdb numbers the MIPS registers its own way: ask for them by name)
      const reg = async (name) => Number((await this.gdb.send(`-data-evaluate-expression "(unsigned int)${name}"`)).value) >>> 0;
      const ra = await reg('$ra');
      if (isOwnReturn(ra)) targets.add(ra);
      const sp = await reg('$sp');
      if (sp >= 0x80000000 && sp < 0x80200000) {
        const count = Math.min(2048, 0x80200000 - sp) & ~3;
        const m = await this.gdb.send(`-data-read-memory-bytes 0x${sp.toString(16)} ${count}`);
        for (const block of m.memory || []) {
          const buf = Buffer.from(block.contents || '', 'hex');
          for (let o = 0; o + 4 <= buf.length; o += 4) {
            const a = buf.readUInt32LE(o);
            if (isOwnReturn(a)) targets.add(a);
          }
        }
      }
    } catch { /* function starts alone still work */ }
    return [...targets];
  }

  /** Temporary breakpoints at addresses; returns their ids. */
  async insertTemporary(addrs) {
    const ids = [];
    for (const a of addrs.slice(0, 5000)) {
      const b = await this.gdb.send(`-break-insert -t *0x${a.toString(16)}`).catch(() => null);
      if (b && b.bkpt) ids.push(Number(b.bkpt.number));
    }
    return ids;
  }

  async dropBreakpoints(ids) {
    for (let i = 0; i < ids.length; i += 200) {
      await this.gdb.send(`-break-delete ${ids.slice(i, i + 200).join(' ')}`).catch(() => {});
    }
  }

  /** Insert breakpoints for one file; returns the lines gdb actually uses (it moves them to code). */
  async insert(file, lines) {
    const abs = path.join(this.projectDir, file).replace(/\\/g, '/');
    const list = [];
    const out = [];
    for (const line of lines) {
      try {
        const r = await this.gdb.send(`-break-insert -f ${miQuote(`${abs}:${line}`)}`);
        const b = r.bkpt || {};
        const actual = b.line ? Number(b.line) : line;
        list.push({ id: Number(b.number), line: actual, requested: line });
        out.push({ line, actual, verified: Boolean(b.addr && b.addr !== '<PENDING>') });
      } catch (err) {
        out.push({ line, actual: line, verified: false, error: err.message });
      }
    }
    this.bps.set(file, list);
    return out;
  }

  /** Replace the breakpoints of one file during a session (stops briefly if the program runs). */
  async setBreakpoints(file, lines) {
    if (!this.gdb || this.state === 'starting' || this.state === 'off') return null;
    const wasRunning = this.state === 'running';
    let res = null;
    if (wasRunning) {
      this.quiet++;
      res = await this.interrupt();
    }
    try {
      const old = this.bps.get(file) || [];
      if (old.length) await this.gdb.send(`-break-delete ${old.map((b) => b.id).join(' ')}`);
      return await this.insert(file, lines);
    } finally {
      if (wasRunning) {
        this.quiet--;
        if (!this.gdb) { /* session ended meanwhile */ } else if (isBreakpointHit(res)) await this.handleStop(res);
        else await this.gdb.send('-exec-continue').catch(() => {});
      }
    }
  }

  async stop() {
    const gdb = this.gdb;
    this.gdb = null;
    if (gdb) gdb.kill();
    this.runner.stop();
    this.end(tr('Debugging beendet.'));
  }

  end(message) {
    if (this.state === 'off') return;
    if (this.gdb) {
      const gdb = this.gdb;
      this.gdb = null;
      gdb.kill();
      this.runner.stop();
    }
    this.quiet = 0;
    this.pauseBps = null;
    clearTimeout(this.pauseTimer);
    if (this.unwatch) this.unwatch();
    this.unwatch = null;
    this.lineBuf = '';
    this.setState('off', { message });
  }
}

module.exports = { Debugger, freePort, waitForPort };
