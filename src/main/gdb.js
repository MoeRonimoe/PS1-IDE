'use strict';
// GDB/MI client: drives gdb-multiarch against the GDB server of PCSX-Redux.
// Only what the IDE needs: breakpoints, run control, call stack, variables and expressions.

const { spawn } = require('child_process');
const { EventEmitter } = require('events');
const { tr } = require('./i18n');

// ------------------------------------------------------------------------------------------
// MI output parser
// ------------------------------------------------------------------------------------------

/** Parse a C string starting at s[i] === '"'. Returns { value, end } (end = index after the closing quote). */
function parseCString(s, i) {
  let out = '';
  i++;
  while (i < s.length) {
    const c = s[i];
    if (c === '"') return { value: out, end: i + 1 };
    if (c === '\\') {
      const n = s[i + 1];
      if (n >= '0' && n <= '7') {
        let j = i + 1;
        let oct = '';
        while (j < s.length && oct.length < 3 && s[j] >= '0' && s[j] <= '7') oct += s[j++];
        out += String.fromCharCode(parseInt(oct, 8));
        i = j;
        continue;
      }
      out += { n: '\n', t: '\t', r: '\r', '"': '"', '\\': '\\', e: '\x1b', a: '\x07', b: '\b', f: '\f', v: '\v' }[n] ?? n;
      i += 2;
      continue;
    }
    out += c;
    i++;
  }
  return { value: out, end: i };
}

function parseValue(s, i) {
  const c = s[i];
  if (c === '"') return parseCString(s, i);
  if (c === '{') {
    const obj = {};
    i++;
    if (s[i] === '}') return { value: obj, end: i + 1 };
    for (;;) {
      const r = parseResult(s, i);
      obj[r.name] = r.value;
      i = r.end;
      if (s[i] === ',') { i++; continue; }
      if (s[i] === '}') return { value: obj, end: i + 1 };
      throw new Error(tr('MI: \'}\' erwartet bei {i}', { i }));
    }
  }
  if (c === '[') {
    const arr = [];
    i++;
    if (s[i] === ']') return { value: arr, end: i + 1 };
    for (;;) {
      // a list holds either values or name=value results; the names are dropped
      const named = /^[A-Za-z_][\w-]*=/.exec(s.slice(i, i + 64));
      const r = named ? parseResult(s, i) : parseValue(s, i);
      arr.push(r.value);
      i = r.end;
      if (s[i] === ',') { i++; continue; }
      if (s[i] === ']') return { value: arr, end: i + 1 };
      throw new Error(tr('MI: \']\' erwartet bei {i}', { i }));
    }
  }
  throw new Error(tr('MI: Wert erwartet bei {i}', { i }));
}

function parseResult(s, i) {
  const eq = s.indexOf('=', i);
  if (eq < 0) throw new Error(tr('MI: \'=\' erwartet bei {i}', { i }));
  const name = s.slice(i, eq);
  const v = parseValue(s, eq + 1);
  return { name, value: v.value, end: v.end };
}

/** Parse one line of MI output. Returns null for the "(gdb)" prompt and unknown lines. */
function parseMiLine(line) {
  const m = /^(\d*)([\^*+=~@&])(.*)$/.exec(line);
  if (!m) return null;
  const token = m[1] ? Number(m[1]) : null;
  const type = m[2];
  const rest = m[3];
  if (type === '~' || type === '@' || type === '&') {
    return { token, type, text: rest.startsWith('"') ? parseCString(rest, 0).value : rest };
  }
  const comma = rest.indexOf(',');
  const cls = comma < 0 ? rest : rest.slice(0, comma);
  const results = {};
  let i = comma < 0 ? rest.length : comma + 1;
  while (i < rest.length) {
    const r = parseResult(rest, i);
    results[r.name] = r.value;
    i = r.end;
    if (rest[i] === ',') i++;
    else break;
  }
  return { token, type, cls, results };
}

/** Quote a string for an MI command argument. */
function miQuote(s) {
  return '"' + String(s).replace(/\\/g, '\\\\').replace(/"/g, '\\"') + '"';
}

// ------------------------------------------------------------------------------------------
// session
// ------------------------------------------------------------------------------------------

/**
 * One gdb process. Events:
 *   stopped(results)  - target stopped (reason, frame, bkptno ...)
 *   running()         - target runs again
 *   console(text)     - text gdb prints for the user (also target output)
 *   exit(code)        - gdb ended
 */
class GdbSession extends EventEmitter {
  constructor({ gdbPath, elf, cwd }) {
    super();
    this.gdbPath = gdbPath;
    this.elf = elf;
    this.cwd = cwd;
    this.child = null;
    this.token = 1;
    this.pending = new Map();
    this.buffer = '';
    this.state = 'idle';   // idle | running | stopped | exited
  }

  start() {
    // -nx: ignore a user .gdbinit; mi2 is understood by every gdb from 7.x on
    this.child = spawn(this.gdbPath, ['--interpreter=mi2', '-q', '-nx', this.elf], { cwd: this.cwd, windowsHide: true });
    this.child.stdout.setEncoding('utf8');
    this.child.stdout.on('data', (d) => this.onData(d));
    this.child.stderr.setEncoding('utf8');
    this.child.stderr.on('data', (d) => this.emit('console', d));
    this.child.on('error', (err) => this.finish(err));
    this.child.on('exit', (code) => this.finish(null, code));
  }

  finish(err, code) {
    if (this.state === 'exited') return;
    this.state = 'exited';
    for (const p of this.pending.values()) p.reject(err || new Error(tr('GDB wurde beendet.')));
    this.pending.clear();
    this.emit('exit', err ? -1 : code);
  }

  onData(chunk) {
    this.buffer += chunk;
    let nl;
    while ((nl = this.buffer.indexOf('\n')) >= 0) {
      const line = this.buffer.slice(0, nl).replace(/\r$/, '');
      this.buffer = this.buffer.slice(nl + 1);
      this.onLine(line);
    }
  }

  onLine(line) {
    let rec;
    try {
      rec = parseMiLine(line);
    } catch (err) {
      this.emit('console', `[MI] ${line}\n`);
      return;
    }
    if (!rec) return;
    if (rec.type === '~' && this.captureFor()) this.captureFor().push(rec.text);
    else if (rec.type === '~' || rec.type === '@') this.emit('console', rec.text);
    else if (rec.type === '&') this.emit('log', rec.text);
    else if (rec.type === '^') {
      const p = rec.token != null ? this.pending.get(rec.token) : null;
      if (rec.cls === 'running') this.setRunning();
      if (p) {
        this.pending.delete(rec.token);
        if (rec.cls === 'error') p.reject(new Error(rec.results.msg || 'GDB-Fehler'));
        else p.resolve(p.capture ? p.capture.join('') : rec.results);
      }
    } else if (rec.type === '*') {
      if (rec.cls === 'stopped') {
        this.state = 'stopped';
        this.emit('stopped', rec.results);
      } else if (rec.cls === 'running') this.setRunning();
    }
  }

  setRunning() {
    if (this.state === 'running') return;
    this.state = 'running';
    this.emit('running');
  }

  /** Send an MI command (without token); resolves with the result record's fields. */
  send(command) {
    if (!this.child || this.state === 'exited') return Promise.reject(new Error(tr('GDB läuft nicht.')));
    const token = this.token++;
    return new Promise((resolve, reject) => {
      this.pending.set(token, { resolve, reject });
      this.child.stdin.write(`${token}${command}\n`);
    });
  }

  /**
   * Run a CLI command (e.g. "output/d arr") and resolve with the text it prints. gdb works
   * through its commands in order, so console output belongs to the oldest pending one.
   */
  capture(cli) {
    if (!this.child || this.state === 'exited') return Promise.reject(new Error(tr('GDB läuft nicht.')));
    const token = this.token++;
    return new Promise((resolve, reject) => {
      this.pending.set(token, { resolve, reject, capture: [] });
      this.child.stdin.write(`${token}-interpreter-exec console ${miQuote(cli)}
`);
    });
  }

  captureFor() {
    const first = this.pending.values().next();
    return first.done ? null : first.value.capture || null;
  }

  /** Wait for the next stop (or reject after ms). */
  waitStopped(ms = 10000) {
    return new Promise((resolve, reject) => {
      const t = setTimeout(() => {
        this.off('stopped', on);
        reject(new Error(tr('Zeitüberschreitung: das Programm hält nicht an.')));
      }, ms);
      const on = (r) => {
        clearTimeout(t);
        resolve(r);
      };
      this.once('stopped', on);
    });
  }

  kill() {
    if (!this.child || this.state === 'exited') return;
    try {
      this.child.stdin.write('-gdb-exit\n');
    } catch {
      /* ignore */
    }
    const child = this.child;
    setTimeout(() => {
      if (this.state !== 'exited') child.kill();
    }, 1000);
  }
}

module.exports = { GdbSession, parseMiLine, parseCString, miQuote };
