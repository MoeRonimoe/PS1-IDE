'use strict';
// Small, dependency-free helpers shared by the main-process modules.
const fs = require('fs');
const fsp = fs.promises;
const path = require('path');
const { spawn } = require('child_process');

const IS_WIN = process.platform === 'win32';
const EXE = IS_WIN ? '.exe' : '';

function toPosix(p) {
  return p.split(path.sep).join('/');
}

async function exists(p) {
  try {
    await fsp.access(p);
    return true;
  } catch {
    return false;
  }
}

async function mtime(p) {
  try {
    return (await fsp.stat(p)).mtimeMs;
  } catch {
    return 0;
  }
}

async function ensureDir(p) {
  await fsp.mkdir(p, { recursive: true });
}

/** Find an executable on PATH (returns absolute path or null). */
function which(name) {
  const dirs = (process.env.PATH || '').split(path.delimiter).filter(Boolean);
  const names = IS_WIN && !name.toLowerCase().endsWith('.exe') ? [name + '.exe', name] : [name];
  for (const d of dirs) {
    for (const n of names) {
      const full = path.join(d, n);
      try {
        if (fs.statSync(full).isFile()) return full;
      } catch {
        /* not here */
      }
    }
  }
  return null;
}

/** Breadth-first search for a file name below dir, up to maxDepth levels. */
function findFile(dir, fileName, maxDepth = 4) {
  const target = fileName.toLowerCase();
  let level = [dir];
  for (let depth = 0; depth <= maxDepth && level.length; depth++) {
    const next = [];
    for (const d of level) {
      let entries;
      try {
        entries = fs.readdirSync(d, { withFileTypes: true });
      } catch {
        continue;
      }
      for (const e of entries) {
        if (e.isFile() && e.name.toLowerCase() === target) return path.join(d, e.name);
      }
      for (const e of entries) if (e.isDirectory()) next.push(path.join(d, e.name));
    }
    level = next;
  }
  return null;
}

/**
 * Run a process without a shell. Resolves with {code, stdout, stderr}.
 * opts.onStdout / opts.onStderr receive text chunks as they arrive.
 * opts.signal (AbortSignal) kills the process.
 */
function run(cmd, args, opts = {}) {
  return new Promise((resolve, reject) => {
    const env = { ...process.env, ...(opts.env || {}) };
    if (opts.pathPrepend && opts.pathPrepend.length) {
      const key = Object.keys(env).find((k) => k.toUpperCase() === 'PATH') || 'PATH';
      env[key] = [...opts.pathPrepend, env[key] || ''].join(path.delimiter);
    }
    let child;
    try {
      child = spawn(cmd, args, { cwd: opts.cwd, env, windowsHide: true });
    } catch (err) {
      reject(err);
      return;
    }
    let stdout = '';
    let stderr = '';
    child.stdout.setEncoding('utf8');
    child.stderr.setEncoding('utf8');
    child.stdout.on('data', (d) => {
      stdout += d;
      if (opts.onStdout) opts.onStdout(d);
    });
    child.stderr.on('data', (d) => {
      stderr += d;
      if (opts.onStderr) opts.onStderr(d);
    });
    const onAbort = () => child.kill();
    if (opts.signal) {
      if (opts.signal.aborted) child.kill();
      else opts.signal.addEventListener('abort', onAbort, { once: true });
    }
    child.on('error', (err) => {
      if (opts.signal) opts.signal.removeEventListener('abort', onAbort);
      reject(err);
    });
    child.on('close', (code) => {
      if (opts.signal) opts.signal.removeEventListener('abort', onAbort);
      resolve({ code, stdout, stderr });
    });
  });
}

/** Run async tasks with a concurrency limit. Stops scheduling new tasks after the first rejection. */
async function pool(items, limit, worker) {
  const results = new Array(items.length);
  let next = 0;
  let failed = null;
  async function lane() {
    while (next < items.length && !failed) {
      const i = next++;
      try {
        results[i] = await worker(items[i], i);
      } catch (err) {
        failed = failed || err;
      }
    }
  }
  await Promise.all(Array.from({ length: Math.max(1, Math.min(limit, items.length)) }, lane));
  if (failed) throw failed;
  return results;
}

/** Convert a glob ("src/**\/*.c") into a RegExp matching posix relative paths. */
function globToRegExp(glob) {
  let re = '';
  for (let i = 0; i < glob.length; i++) {
    const c = glob[i];
    if (c === '*') {
      if (glob[i + 1] === '*') {
        // "**/" matches zero or more directories
        if (glob[i + 2] === '/') {
          re += '(?:.*/)?';
          i += 2;
        } else {
          re += '.*';
          i += 1;
        }
      } else {
        re += '[^/]*';
      }
    } else if (c === '?') {
      re += '[^/]';
    } else if ('\\^$+.()|{}[]'.includes(c)) {
      re += '\\' + c;
    } else {
      re += c;
    }
  }
  return new RegExp('^' + re + '$', IS_WIN ? 'i' : '');
}

/** List files below root (posix relative paths), skipping ignored directory names. */
async function walk(root, ignoreDirs = new Set(['build', 'node_modules', '.git', '.ps1ide'])) {
  const out = [];
  async function rec(rel) {
    let entries;
    try {
      entries = await fsp.readdir(path.join(root, rel), { withFileTypes: true });
    } catch {
      return;
    }
    for (const e of entries) {
      const r = rel ? rel + '/' + e.name : e.name;
      if (e.isDirectory()) {
        if (!ignoreDirs.has(e.name)) await rec(r);
      } else if (e.isFile()) {
        out.push(r);
      }
    }
  }
  await rec('');
  return out;
}

async function glob(root, patterns) {
  const files = await walk(root);
  const res = patterns.map(globToRegExp);
  return files.filter((f) => res.some((r) => r.test(f))).sort();
}

/** Turn any string into a valid C identifier. */
function cIdent(s) {
  let id = String(s).replace(/[^A-Za-z0-9_]/g, '_');
  if (!id || /^[0-9]/.test(id)) id = '_' + id;
  return id;
}

/** ISO9660 level-1 friendly name: 8.3 upper case. */
function discName(base, ext) {
  const b = String(base).toUpperCase().replace(/[^A-Z0-9_]/g, '_').slice(0, 8) || 'FILE';
  const e = String(ext).toUpperCase().replace(/[^A-Z0-9_]/g, '').slice(0, 3);
  return e ? `${b}.${e}` : b;
}

function formatBytes(n) {
  if (n < 1024) return `${n} B`;
  if (n < 1024 * 1024) return `${(n / 1024).toFixed(1)} KB`;
  return `${(n / 1024 / 1024).toFixed(2)} MB`;
}

module.exports = {
  IS_WIN,
  EXE,
  toPosix,
  exists,
  mtime,
  ensureDir,
  which,
  findFile,
  run,
  pool,
  globToRegExp,
  walk,
  glob,
  cIdent,
  discName,
  formatBytes,
};
