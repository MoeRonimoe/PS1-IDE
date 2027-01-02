'use strict';
// Project model: ps1project.json in the project root, plus template instantiation.
const fs = require('fs');
const fsp = fs.promises;
const path = require('path');
const crypto = require('crypto');
const { exists, ensureDir, discName } = require('./util');
const { tr } = require('./i18n');

const PROJECT_FILE = 'ps1project.json';

const PSYQ_LIBS = [
  'api', 'c', 'c2', 'card', 'comb', 'ds', 'etc', 'gpu', 'gs', 'gte', 'gun', 'hmd',
  'math', 'mcrd', 'mcx', 'pad', 'press', 'sio', 'snd', 'spu', 'tap', 'cd',
];

// PSn00bSDK libraries in link order (lib/libpsn00b/cmake/internal_setup.cmake)
const PSN00B_LIBS = ['psxgpu', 'psxgte', 'psxspu', 'psxcd', 'psxpress', 'psxsio', 'psxetc', 'psxapi', 'smd', 'lzp', 'c'];

const SDK_NAMES = { psyq: 'PSYQ', psn00bsdk: 'PSn00bSDK' };

function defaults(name = 'Mein Spiel', sdk = 'psyq') {
  return {
    format: 1,
    name,
    sdk,
    sources: ['src/**/*.c', 'src/**/*.s', 'src/**/*.S'],
    includeDirs: ['include', 'src'],
    defines: [],
    libraries: (sdk === 'psn00bsdk' ? PSN00B_LIBS : PSYQ_LIBS).slice(),
    compiler: {
      // lib: ps1lib (src/ps1lib) is engine code - always optimized, so a debug build stays fast
      optimize: { debug: '-Og', release: '-Os', lib: '-O2' },
      warnings: 'default', // default | all | none
      extraFlags: '',
    },
    assets: [],
    vram: {
      // [x, y, w, h] in 16-bit VRAM units; kept free when textures are placed automatically
      framebuffer: [0, 0, 320, 480],
      reserved: [[960, 0, 64, 130]], // debug font loaded by FntLoad(960, 0)
    },
    disc: {
      exe: 'MAIN.EXE',
      volume: discName(name, '').replace(/\..*$/, '') || 'PS1GAME',
      publisher: 'PS1IDE',
      licenseFile: '', // optional licensee data (LICENSEx.DAT) for real hardware
      files: [], // extra files: { source, name }
    },
    run: { mode: 'iso' }, // iso | exe
  };
}

/** Deep-merge loaded config over defaults so older project files keep working. */
function withDefaults(cfg) {
  const d = defaults(cfg.name, cfg.sdk || 'psyq');
  return {
    ...d,
    ...cfg,
    compiler: { ...d.compiler, ...(cfg.compiler || {}), optimize: { ...d.compiler.optimize, ...((cfg.compiler || {}).optimize || {}) } },
    disc: { ...d.disc, ...(cfg.disc || {}) },
    vram: { ...d.vram, ...(cfg.vram || {}) },
    run: { ...d.run, ...(cfg.run || {}) },
    assets: Array.isArray(cfg.assets) ? cfg.assets : [],
  };
}

async function findProjectFile(p) {
  const stat = await fsp.stat(p);
  if (stat.isFile()) return p;
  const f = path.join(p, PROJECT_FILE);
  if (await exists(f)) return f;
  return null;
}

async function loadProject(p) {
  const file = await findProjectFile(p);
  if (!file) throw new Error(tr('Kein {file} in {path} gefunden.', { file: PROJECT_FILE, path: p }));
  const raw = JSON.parse(await fsp.readFile(file, 'utf8'));
  return { dir: path.dirname(file), file, config: withDefaults(raw) };
}

async function saveProject(project) {
  const tmp = project.file + '.tmp';
  await fsp.writeFile(tmp, JSON.stringify(project.config, null, 2) + '\n');
  await fsp.rename(tmp, project.file);
  return project;
}

/** Turn an existing folder (e.g. an old Makefile project) into an IDE project. */
async function initProjectInFolder(dir, name = path.basename(dir)) {
  const file = path.join(dir, PROJECT_FILE);
  if (await exists(file)) return loadProject(file);
  const project = { dir, file, config: defaults(name) };
  await saveProject(project);
  return project;
}

const TEMPLATE_PREVIEW = 'preview.png';

async function listTemplates(resourcesDir) {
  const root = path.join(resourcesDir, 'templates');
  const out = [];
  for (const e of await fsp.readdir(root, { withFileTypes: true })) {
    if (!e.isDirectory()) continue;
    try {
      const meta = JSON.parse(await fsp.readFile(path.join(root, e.name, 'template.json'), 'utf8'));
      const t = { id: e.name, order: 100, ...meta };
      // sdks: every SDK the template builds with, the first one is the default
      t.sdks = meta.sdks && meta.sdks.length ? meta.sdks.slice() : [meta.sdk || 'psyq'];
      t.sdk = t.sdks[0];
      // screenshot of the finished example for the "Neues Projekt" dialog
      const preview = path.join(root, e.name, TEMPLATE_PREVIEW);
      if (await exists(preview)) t.preview = 'data:image/png;base64,' + (await fsp.readFile(preview)).toString('base64');
      out.push(t);
    } catch {
      /* not a template */
    }
  }
  return out.sort((a, b) => a.order - b.order || a.name.localeCompare(b.name));
}

async function copyDir(src, dst, skip) {
  await ensureDir(dst);
  for (const e of await fsp.readdir(src, { withFileTypes: true })) {
    if (skip && skip(e.name)) continue;
    const s = path.join(src, e.name);
    const d = path.join(dst, e.name);
    if (e.isDirectory()) await copyDir(s, d);
    else await fsp.copyFile(s, d);
  }
}

/** Create a new project folder from a template. Returns the loaded project. */
async function createProject({ resourcesDir, parentDir, name, template = 'psyq-hello', sdk }) {
  const folder = name.trim().replace(/[<>:"/\\|?*]/g, '_') || 'PS1Projekt';
  const dir = path.join(parentDir, folder);
  if (await exists(dir)) {
    const entries = await fsp.readdir(dir);
    if (entries.length) throw new Error(tr('Der Ordner {dir} existiert bereits und ist nicht leer.', { dir }));
  }
  const tdir = path.join(resourcesDir, 'templates', template);
  if (!(await exists(tdir))) throw new Error(tr('Vorlage nicht gefunden: {template}', { template }));
  let meta = {};
  try {
    meta = JSON.parse(await fsp.readFile(path.join(tdir, 'template.json'), 'utf8'));
  } catch {
    /* template without metadata */
  }
  const sdks = meta.sdks && meta.sdks.length ? meta.sdks : [meta.sdk || 'psyq'];
  if (sdk && !sdks.includes(sdk)) {
    throw new Error(tr('Die Vorlage „{name}“ gibt es nur für {list}.', { name: meta.name || template, list: sdks.map((s) => SDK_NAMES[s] || s).join(' / ') }));
  }
  const useSdk = sdk || sdks[0];
  await copyDir(tdir, dir, (n) => n === 'template.json' || n === TEMPLATE_PREVIEW || n === PROJECT_FILE);
  if (meta.modules && meta.modules.length) await addModules(resourcesDir, dir, meta.modules);

  let cfg = defaults(name, useSdk);
  const tplProject = path.join(tdir, PROJECT_FILE);
  if (await exists(tplProject)) {
    const t = JSON.parse(await fsp.readFile(tplProject, 'utf8'));
    cfg = withDefaults({ ...t, sdk: useSdk, name, disc: { ...(t.disc || {}), volume: cfg.disc.volume } });
  }
  const project = { dir, file: path.join(dir, PROJECT_FILE), config: cfg };
  await saveProject(project);
  return project;
}

/** Library modules (resources/lib/ps1lib) and the modules each one needs. */
const MODULE_DEPS = { sdk: [], gfx: ['sdk'], pad: ['sdk'], menu: ['gfx', 'pad'], sound: ['sdk'], r3d: ['gfx'], skel: ['r3d', 'gfx'], hud: ['gfx'], music: ['sound', 'disc'], seq: ['sound'], video: ['gfx', 'pad', 'music'], card: ['sdk'], disc: ['sdk'], stage: ['r3d', 'disc'], pano: ['r3d'], level: ['r3d'] };

/**
 * Copy ps1lib modules (plus dependencies) into <project>/src/ps1lib.
 * Existing files are kept so user changes survive. Returns the files that were added.
 */
async function addModules(resourcesDir, projectDir, modules) {
  const want = new Set();
  const add = (m) => {
    if (want.has(m)) return;
    if (!MODULE_DEPS[m]) throw new Error(tr('Unbekanntes Modul: {name}', { name: m }));
    want.add(m);
    MODULE_DEPS[m].forEach(add);
  };
  modules.forEach(add);
  const src = path.join(resourcesDir, 'lib', 'ps1lib');
  const dst = path.join(projectDir, 'src', 'ps1lib');
  await ensureDir(dst);
  const added = [];
  const record = await readLibRecord(dst);
  for (const m of want) {
    for (const ext of ['.h', '.c']) {
      const target = path.join(dst, m + ext);
      if (await exists(target)) continue;
      await fsp.copyFile(path.join(src, m + ext), target);
      record[m + ext] = await fileHash(target);
      added.push(path.relative(projectDir, target));
    }
  }
  if (added.length) await writeLibRecord(dst, record);
  return added;
}

// ---- keeping a project's copy of ps1lib up to date ----------------------------------------
// src/ps1lib/.ps1lib.json remembers the hash of every file as it was copied. A file whose hash
// still matches was not edited by the user and can be replaced without loss; anything else is
// backed up to .ps1lib-backup/<time>/ (outside src/, so it is not compiled) before replacing.

const LIB_RECORD = '.ps1lib.json';

async function fileHash(file) {
  // line endings do not count: a copy with CRLF (editor, git checkout) is not "modified"
  const text = (await fsp.readFile(file, 'latin1')).replace(/\r\n/g, '\n');
  return crypto.createHash('sha1').update(text, 'latin1').digest('hex');
}

async function readLibRecord(dir) {
  try {
    return JSON.parse(await fsp.readFile(path.join(dir, LIB_RECORD), 'utf8'));
  } catch {
    return {};
  }
}

async function writeLibRecord(dir, record) {
  await fsp.writeFile(path.join(dir, LIB_RECORD), JSON.stringify(record, null, 2) + '\n');
}

/**
 * Compare the project's src/ps1lib with the bundled version.
 * Returns [{ file, state }] for files that differ: 'outdated' (unchanged copy of an older
 * version, safe to replace) or 'modified' (edited in the project, or origin unknown).
 */
async function libStatus(resourcesDir, projectDir) {
  const src = path.join(resourcesDir, 'lib', 'ps1lib');
  const dst = path.join(projectDir, 'src', 'ps1lib');
  if (!(await exists(dst))) return [];
  const record = await readLibRecord(dst);
  const out = [];
  for (const file of (await fsp.readdir(dst)).sort()) {
    if (!/\.[ch]$/.test(file) || !(await exists(path.join(src, file)))) continue;
    const have = await fileHash(path.join(dst, file));
    if (have === (await fileHash(path.join(src, file)))) continue;
    out.push({ file, state: record[file] === have ? 'outdated' : 'modified' });
  }
  return out;
}

/**
 * Replace the project's ps1lib files with the bundled version (all differing files, so the
 * modules stay consistent with each other). Old files go to .ps1lib-backup/<time>/.
 * Missing dependencies of the present modules are added. Returns { updated, backup, added }.
 */
async function updateLib(resourcesDir, projectDir) {
  const src = path.join(resourcesDir, 'lib', 'ps1lib');
  const dst = path.join(projectDir, 'src', 'ps1lib');
  const changes = await libStatus(resourcesDir, projectDir);
  const record = await readLibRecord(dst);
  let backup = null;
  if (changes.length) {
    const stamp = new Date().toISOString().replace(/[:T]/g, '-').replace(/\..*$/, '');
    backup = path.join(projectDir, '.ps1lib-backup', stamp);
    await ensureDir(backup);
    for (const { file } of changes) {
      await fsp.copyFile(path.join(dst, file), path.join(backup, file));
      await fsp.copyFile(path.join(src, file), path.join(dst, file));
      record[file] = await fileHash(path.join(dst, file));
    }
  }
  // files that are already current but not recorded yet (projects from older IDE versions)
  for (const file of await fsp.readdir(dst)) {
    if (/\.[ch]$/.test(file) && !record[file] && (await exists(path.join(src, file)))) record[file] = await fileHash(path.join(dst, file));
  }
  await writeLibRecord(dst, record);
  const present = (await fsp.readdir(dst)).filter((f) => f.endsWith('.c')).map((f) => f.slice(0, -2)).filter((m) => MODULE_DEPS[m]);
  const added = await addModules(resourcesDir, projectDir, present);
  return { updated: changes.map((c) => c.file), backup: backup && path.relative(projectDir, backup), added };
}

module.exports = {
  PROJECT_FILE,
  MODULE_DEPS,
  addModules,
  libStatus,
  updateLib,
  PSYQ_LIBS,
  PSN00B_LIBS,
  SDK_NAMES,
  defaults,
  withDefaults,
  loadProject,
  saveProject,
  initProjectInFolder,
  listTemplates,
  createProject,
};
