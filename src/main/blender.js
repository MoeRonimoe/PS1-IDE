'use strict';
// Blender integration: export a project's Blender scene (pre-rendered backgrounds, cameras, collision)
// with the exporter script that lives in the project (blender/ps1_export.py), or open it in Blender.
const fs = require('fs');
const fsp = fs.promises;
const path = require('path');
const { spawn } = require('child_process');
const { run, findFile } = require('./util');
const { tr } = require('./i18n');

const SCRIPT = 'ps1_export.py';

/** The scene of a project: blender/level.blend, else the only/first .blend in blender/. */
function findScene(projectDir) {
  const dir = path.join(projectDir, 'blender');
  let files;
  try {
    files = fs.readdirSync(dir).filter((f) => /\.blend$/i.test(f)).sort();
  } catch {
    return null;
  }
  if (!files.length) return null;
  const pick = files.find((f) => f.toLowerCase() === 'level.blend') || files[0];
  return path.join(dir, pick);
}

/** The exporter: the project's own copy (it may have been changed), else the one shipped with the IDE. */
function findScript(projectDir, resourcesDir) {
  const own = path.join(projectDir, 'blender', SCRIPT);
  if (fs.existsSync(own)) return own;
  const shipped = path.join(resourcesDir, 'templates', 'psyq-horror', 'blender', SCRIPT);
  return fs.existsSync(shipped) ? shipped : null;
}

/**
 * Blender's own chatter (log lines with a time stamp, render progress, banner) is dropped;
 * the exporter's lines, Python errors and anything mentioning an error or warning stay.
 */
function keepLine(line) {
  const l = line.trimEnd();
  if (!l) return false;
  if (/error|warn|fehler|traceback/i.test(l)) return true;
  if (/^\d\d:\d\d\.\d+\s+\S+\s+\|/.test(l)) return false;   // "00:14.171  render  | Saved: ..."
  if (/^Fra:\d+/.test(l)) return false;
  if (/^Blender (quit|\d+\.\d+)/.test(l)) return false;
  return true;
}

/** Splits streamed chunks into lines and passes the ones worth showing to `log`. */
function lineFilter(log) {
  let rest = '';
  return {
    push(chunk) {
      rest += chunk;
      const lines = rest.split(/\r?\n/);
      rest = lines.pop();
      for (const l of lines) if (keepLine(l)) log(l.trimEnd() + '\n');
    },
    end() {
      if (rest && keepLine(rest)) log(rest.trimEnd() + '\n');
      rest = '';
    },
  };
}

/**
 * Runs the exporter headless: renders the camera images, writes src/level.c/.h and updates the
 * assets in ps1project.json. Resolves to { ok, code }.
 */
async function exportScene({ blender, projectDir, resourcesDir, noRender = false, camera = null, log = () => {}, signal }) {
  const scene = findScene(projectDir);
  if (!scene) throw new Error(tr('Das Projekt hat keine Blender-Szene (blender/*.blend).'));
  const script = findScript(projectDir, resourcesDir);
  if (!script) throw new Error(tr('Das Export-Skript blender/{SCRIPT} fehlt.', { SCRIPT }));
  const args = ['-b', scene, '--python', script, '--', '--project', projectDir];
  if (noRender) args.push('--no-render');
  if (camera) args.push('--camera', camera);
  const out = lineFilter(log);
  const r = await run(blender, args, {
    cwd: projectDir,
    signal,
    onStdout: (d) => out.push(d),
    onStderr: (d) => out.push(d),
  });
  out.end();
  if (signal && signal.aborted) return { ok: false, code: r.code, aborted: true };
  return { ok: r.code === 0, code: r.code };
}

/** Opens the scene in Blender's window; the IDE does not wait for it. */
function openScene({ blender, projectDir }) {
  const scene = findScene(projectDir);
  if (!scene) throw new Error(tr('Das Projekt hat keine Blender-Szene (blender/*.blend).'));
  const child = spawn(blender, [scene], { cwd: projectDir, detached: true, stdio: 'ignore' });
  child.on('error', () => {});
  child.unref();
  return scene;
}

/** The exporter uses Object.is_holdout (3.0) and was tested with 5.2; 4.2 LTS is the oldest offered. */
const MIN_VERSION = '4.2';

/** "5.2" from the version folder next to blender.exe (starting Blender just for that is slow), or null. */
function versionSync(exe) {
  let dirs = [];
  try {
    dirs = fs.readdirSync(path.dirname(exe));
  } catch {
    return null;
  }
  return dirs.filter((d) => /^\d+\.\d+$/.test(d)).sort(compareVersions).pop() || null;
}

async function versionOf(exe) {
  const v = versionSync(exe);
  return v ? `Blender ${v}` : 'Blender';
}

/** The version, if it is known and too old for the exporter. */
function tooOld(exe) {
  const v = versionSync(exe);
  return v && compareVersions(v, MIN_VERSION) < 0 ? v : null;
}

/** Why a path the user picked is refused (for the toolchain page), or null. */
function whyInvalid(p) {
  const marker = 'blender' + (process.platform === 'win32' ? '.exe' : '');
  let exe = p;
  try {
    if (fs.statSync(p).isDirectory()) exe = findFile(p, marker, 4);
    else if (path.basename(p).toLowerCase() !== marker) exe = path.join(path.dirname(p), marker);
  } catch {
    return null;
  }
  const old = exe && tooOld(exe);
  return old ? tr('Blender {old} ist zu alt, der Export braucht Blender {MIN_VERSION} oder neuer.', { old, MIN_VERSION }) : null;
}

/** "4.2" < "4.10" < "5.2" */
function compareVersions(a, b) {
  const x = a.split('.').map(Number);
  const y = b.split('.').map(Number);
  return x[0] - y[0] || x[1] - y[1];
}

/** Usual install places on Windows: Program Files\Blender Foundation\Blender X.Y, newest first. */
function windowsCandidates() {
  const out = [];
  for (const base of [process.env.ProgramFiles, process.env['ProgramFiles(x86)']].filter(Boolean)) {
    const dir = path.join(base, 'Blender Foundation');
    let subs = [];
    try {
      subs = fs.readdirSync(dir).filter((d) => /^Blender/i.test(d));
    } catch {
      continue;
    }
    const ver = (d) => (d.match(/\d+\.\d+/) || ['0.0'])[0];
    subs.sort((a, b) => compareVersions(ver(b), ver(a)));
    for (const s of subs) out.push(path.join(dir, s, 'blender.exe'));
  }
  return out;
}

module.exports = {
  MIN_VERSION,
  findScene,
  findScript,
  keepLine,
  lineFilter,
  exportScene,
  openScene,
  versionOf,
  tooOld,
  whyInvalid,
  compareVersions,
  windowsCandidates,
};
