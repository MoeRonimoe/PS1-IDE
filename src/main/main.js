'use strict';
// Electron main process: window, menu and the IPC API used by the renderer.
const { app, BrowserWindow, ipcMain, dialog, Menu, shell, nativeImage, protocol, net } = require('electron');
const fs = require('fs');
const fsp = fs.promises;
const path = require('path');
const { pathToFileURL } = require('url');
const { Settings, defaultDataDir } = require('./settings');
const { Toolchain } = require('./toolchain');
const { Builder } = require('./builder');
const { Runner } = require('./runner');
const { Debugger, freePort } = require('./debugger');
const projectLib = require('./project');
const blenderLib = require('./blender');
const assetsLib = require('./assets');
const { decodeTim } = require('./convert/tim');
const { encodePng } = require('./convert/png');
const { readPsm, FACE_TEX } = require('./convert/obj');
const { readLevel } = require('./convert/level');
const { indexPsyq } = require('./psyqindex');
const { Updater } = require('./updater');
const { walk, exists, toPosix } = require('./util');
const i18n = require('./i18n');
const { tr } = i18n;

const ROOT = path.join(__dirname, '..', '..');
const RESOURCES = app.isPackaged ? path.join(process.resourcesPath, 'resources') : path.join(ROOT, 'resources');
const RENDERER_DIR = path.join(ROOT, 'dist', 'renderer');
i18n.setDir(path.join(RESOURCES, 'i18n'));

// The UI is served from app://ide/ instead of file:// so that ES modules, web workers (Monaco)
// and a strict Content-Security-Policy ('self') work as in a normal web page.
protocol.registerSchemesAsPrivileged([
  { scheme: 'app', privileges: { standard: true, secure: true, supportFetchAPI: true, corsEnabled: true } },
]);

app.setPath('userData', defaultDataDir());
const settings = new Settings(app.getPath('userData'));
const toolchain = new Toolchain(settings);
const builder = new Builder({ toolchain, resourcesDir: RESOURCES });
const runner = new Runner({ toolchain, settings });
const debugSession = new Debugger({ toolchain, runner });
const updater = new Updater({ appDir: ROOT, settings, packaged: app.isPackaged });

let win = null;
let current = null; // { dir, file, config }
let watcher = null;
let buildAbort = null;
let buildConfig = settings.get('buildConfig') || 'debug';

function send(channel, payload) {
  if (win && !win.isDestroyed()) win.webContents.send(channel, payload);
}

debugSession.on('state', (s) => {
  send('debug:state', s);
  if (s.state === 'off') send('emu:state', { running: false });
});
debugSession.on('output', (t) => send('debug:output', t));

// --------------------------------------------------------------------------------------------
// helpers
// --------------------------------------------------------------------------------------------

function currentSdk() {
  return (current && current.config.sdk) || 'psyq';
}

/** Include folder of an SDK's headers, or null if the SDK is not installed. */
function sdkIncludeDir(sdk) {
  const st = toolchain.resolve(sdk === 'psn00bsdk' ? 'psn00bsdk' : 'psyq');
  if (!st.found) return null;
  return sdk === 'psn00bsdk' ? path.join(st.path, 'include', 'libpsn00b') : path.join(st.path, 'include');
}

function requireProject() {
  if (!current) throw new Error(tr('Es ist kein Projekt geöffnet.'));
  return current;
}

/** Resolve a project-relative path and refuse anything outside the project folder. */
function inProject(rel) {
  const p = requireProject();
  const abs = path.resolve(p.dir, rel);
  if (abs !== p.dir && !abs.startsWith(p.dir + path.sep)) throw new Error(tr('Pfad liegt außerhalb des Projekts: {path}', { path: rel }));
  return abs;
}

function requireBlender() {
  const r = toolchain.resolve('blender');
  if (r.found) return r.path;
  const err = new Error(tr('Blender wurde nicht gefunden. Gib unter Ansicht › Toolchain den Pfad zu blender.exe an.'));
  err.code = 'TOOLCHAIN_MISSING';
  throw err;
}

function projectInfo() {
  if (!current) return null;
  return { dir: current.dir, file: current.file, config: current.config, name: current.config.name };
}

async function decodeWithNativeImage(file) {
  const img = nativeImage.createFromPath(file);
  if (img.isEmpty()) throw new Error(tr('Bild kann nicht gelesen werden: {file}', { file: path.basename(file) }));
  const { width, height } = img.getSize(1);
  const bgra = img.toBitmap({ scaleFactor: 1 });
  const rgba = new Uint8Array(width * height * 4);
  for (let i = 0; i < width * height; i++) {
    rgba[i * 4] = bgra[i * 4 + 2];
    rgba[i * 4 + 1] = bgra[i * 4 + 1];
    rgba[i * 4 + 2] = bgra[i * 4];
    rgba[i * 4 + 3] = bgra[i * 4 + 3];
  }
  return { width, height, rgba };
}

function updateTitle() {
  if (!win) return;
  win.setTitle(current ? `${current.config.name} – PS1 IDE` : 'PS1 IDE');
}

function watchProject() {
  if (watcher) watcher.close();
  watcher = null;
  if (!current) return;
  let timer = null;
  const changed = new Set();
  try {
    watcher = fs.watch(current.dir, { recursive: true }, (_event, file) => {
      if (!file) return;
      const rel = toPosix(file);
      if (/^(build|node_modules|\.git)(\/|$)/.test(rel)) return;
      changed.add(rel);
      clearTimeout(timer);
      timer = setTimeout(() => {
        send('fs:changed', [...changed]);
        changed.clear();
      }, 200);
    });
  } catch {
    watcher = null; // recursive watch unsupported: the UI still refreshes after its own actions
  }
}

async function setProject(p) {
  current = p;
  settings.addRecent(p.file);
  watchProject();
  updateTitle();
  buildMenu();
  return projectInfo();
}

async function saveConfig(config) {
  const p = requireProject();
  p.config = projectLib.withDefaults(config);
  await projectLib.saveProject(p);
  updateTitle();
  buildMenu();   // e.g. the number of discs (CD wechseln)
  return projectInfo();
}

// --------------------------------------------------------------------------------------------
// IPC
// --------------------------------------------------------------------------------------------

const handlers = {
  'app:info': () => ({
    version: app.getVersion(),
    dataDir: settings.dataDir,
    platform: process.platform,
    buildConfig,
    emulatorRunning: runner.running,
  }),
  'settings:get': () => settings.data,
  'settings:set': (key, value) => {
    settings.set(key, value);
    if (key === 'language') {
      applyLanguage();
      buildMenu();
    }
    return settings.data;
  },
  // languages of the IDE and the one in use (the renderer reloads itself after a change)
  'i18n:languages': () => ({ current: i18n.language(), setting: settings.get('language') || 'auto', languages: i18n.LANGUAGES }),

  // ---- toolchain
  'toolchain:status': () => toolchain.status(),
  'toolchain:install': async (id) => {
    const r = await toolchain.install(id, { onProgress: (p) => send('toolchain:progress', { id, ...p }) });
    return r;
  },
  'toolchain:uninstall': (id) => toolchain.uninstall(id),
  'toolchain:installArchive': async (id) => {
    const def = toolchain.def(id);
    const r = await dialog.showOpenDialog(win, {
      title: tr('{name}: Archiv auswählen', { name: def.name }),
      properties: ['openFile'],
      filters: [{ name: tr('ZIP-Archiv'), extensions: ['zip'] }],
    });
    if (r.canceled || !r.filePaths[0]) return null;
    const onProgress = (p) => send('toolchain:progress', { id, ...p });
    try {
      return await toolchain.installFromArchive(id, r.filePaths[0], { onProgress });
    } catch (err) {
      if (err.code !== 'UNKNOWN_ARCHIVE') throw err;
      const answer = await dialog.showMessageBox(win, {
        type: 'warning',
        message: tr('Unbekanntes Archiv'),
        detail: `${err.message}\n\n${tr('Das kann eine andere Version sein. Die IDE prüft nach dem Entpacken, ob {marker} enthalten ist. Trotzdem installieren?', { marker: def.marker })}`,
        buttons: [tr('Installieren'), tr('Abbrechen')],
        defaultId: 1,
        cancelId: 1,
      });
      if (answer.response !== 0) return null;
      return toolchain.installFromArchive(id, r.filePaths[0], { force: true, onProgress });
    }
  },
  'toolchain:exportOffline': async () => {
    const r = await dialog.showOpenDialog(win, { title: tr('Ordner für das Offline-Paket'), properties: ['openDirectory', 'createDirectory'] });
    if (r.canceled || !r.filePaths[0]) return null;
    const manifest = await toolchain.exportOffline(r.filePaths[0]);
    return { dir: r.filePaths[0], ...manifest };
  },
  'toolchain:importOffline': async () => {
    const r = await dialog.showOpenDialog(win, { title: tr('Offline-Paket (Ordner) auswählen'), properties: ['openDirectory'] });
    if (r.canceled || !r.filePaths[0]) return null;
    return toolchain.importOffline(r.filePaths[0], { onProgress: (p) => send('toolchain:progress', p) });
  },
  'toolchain:mirrors': (list) => {
    if (Array.isArray(list)) settings.set('downloadMirrors', list);
    return toolchain.mirrors();
  },
  'toolchain:setPath': (id, p) => toolchain.setCustomPath(id, p || null),
  'toolchain:browse': async (id) => {
    const def = toolchain.def(id);
    const isFile = def.marker.includes('.') && id !== 'psyq' && id !== 'gcc';
    const r = await dialog.showOpenDialog(win, {
      title: tr('{name}: Ordner oder Programm auswählen', { name: def.name }),
      properties: isFile ? ['openFile'] : ['openDirectory'],
      filters: isFile ? [{ name: def.marker, extensions: [path.extname(def.marker).slice(1) || '*'] }] : undefined,
    });
    if (r.canceled || !r.filePaths[0]) return null;
    return toolchain.setCustomPath(id, r.filePaths[0]);
  },

  // ---- projects
  'project:current': () => projectInfo(),
  'project:templates': async () =>
    (await projectLib.listTemplates(RESOURCES)).map((t) => i18n.localize('templates', t.id, t, ['name', 'description'])),
  'project:recent': async () => {
    const list = settings.get('recentProjects') || [];
    const out = [];
    for (const f of list) out.push({ file: f, dir: path.dirname(f), name: path.basename(path.dirname(f)), exists: await exists(f) });
    return out;
  },
  'project:create': async (opts) => {
    const p = await projectLib.createProject({ resourcesDir: RESOURCES, ...opts });
    return setProject(p);
  },
  'project:open': async (target) => {
    let file = target;
    if (!file) {
      const r = await dialog.showOpenDialog(win, {
        title: tr('Projekt öffnen'),
        properties: ['openFile'],
        filters: [{ name: tr('PS1-IDE-Projekt'), extensions: ['json'] }],
      });
      if (r.canceled || !r.filePaths[0]) return null;
      file = r.filePaths[0];
    }
    return setProject(await projectLib.loadProject(file));
  },
  'project:openFolder': async () => {
    const r = await dialog.showOpenDialog(win, { title: tr('Ordner als Projekt öffnen'), properties: ['openDirectory'] });
    if (r.canceled || !r.filePaths[0]) return null;
    return setProject(await projectLib.initProjectInFolder(r.filePaths[0]));
  },
  'project:close': () => {
    current = null;
    watchProject();
    updateTitle();
    buildMenu();
    return null;
  },
  'project:save': (config) => saveConfig(config),
  'project:addModules': async (modules) => {
    const p = requireProject();
    // ps1lib builds with PSYQ and PSn00bSDK (ps1lib/sdk.h picks the SDK headers)
    return projectLib.addModules(RESOURCES, p.dir, modules);
  },
  'project:libStatus': async () => projectLib.libStatus(RESOURCES, requireProject().dir),
  'project:updateLib': async () => projectLib.updateLib(RESOURCES, requireProject().dir),

  // ---- files
  'fs:tree': async () => {
    const p = requireProject();
    const files = await walk(p.dir, new Set(['build', 'node_modules', '.git']));
    return files;
  },
  'fs:read': (rel) => fsp.readFile(inProject(rel), 'utf8'),
  'fs:write': async (rel, text) => {
    const abs = inProject(rel);
    await fsp.mkdir(path.dirname(abs), { recursive: true });
    await fsp.writeFile(abs, text);
    if (path.resolve(abs) === path.resolve(current.file)) current.config = (await projectLib.loadProject(current.file)).config;
    return true;
  },
  // read-only access to headers outside the project (SDKs, ps1lib), e.g. for "go to definition"
  'fs:readAbs': (abs) => {
    const target = path.resolve(abs);
    const sdks = ['psyq', 'psn00bsdk'].map((id) => toolchain.resolve(id)).filter((r) => r.found).map((r) => r.path);
    const allowed = [current && current.dir, ...sdks, RESOURCES].filter(Boolean).map((d) => path.resolve(d));
    if (!allowed.some((d) => target === d || target.startsWith(d + path.sep))) throw new Error(tr('Zugriff verweigert.'));
    return fsp.readFile(target, 'utf8');
  },
  'fs:create': async (rel, isDir) => {
    const abs = inProject(rel);
    if (await exists(abs)) throw new Error(tr('{path} existiert bereits.', { path: rel }));
    if (isDir) await fsp.mkdir(abs, { recursive: true });
    else {
      await fsp.mkdir(path.dirname(abs), { recursive: true });
      await fsp.writeFile(abs, '');
    }
    return true;
  },
  'fs:rename': async (from, to) => {
    const dst = inProject(to);
    if (await exists(dst)) throw new Error(tr('{path} existiert bereits.', { path: to }));
    await fsp.mkdir(path.dirname(dst), { recursive: true });
    await fsp.rename(inProject(from), dst);
    return true;
  },
  'fs:delete': async (rel) => {
    await shell.trashItem(inProject(rel));
    return true;
  },
  'fs:reveal': (rel) => shell.showItemInFolder(inProject(rel || '.')),
  'shell:openExternal': (url) => {
    if (!/^https:\/\//.test(url)) throw new Error(tr('Nur https-Links werden geöffnet.'));
    return shell.openExternal(url);
  },

  // ---- dialogs
  'dialog:pickFolder': async (title) => {
    const r = await dialog.showOpenDialog(win, { title: title || tr('Ordner wählen'), properties: ['openDirectory', 'createDirectory'] });
    return r.canceled ? null : r.filePaths[0];
  },
  'dialog:pickFiles': async (title, kind) => {
    const filters = {
      assets: [
        { name: tr('Alle unterstützten'), extensions: ['png', 'jpg', 'jpeg', 'bmp', 'tim', 'wav', 'mp3', 'ogg', 'flac', 'vag', 'xa', 'sf2', 'sbk', 'mid', 'midi', 'sng', 'mp4', 'avi', 'mkv', 'mov', 'webm', 'str', 'obj', 'psm'] },
        { name: tr('Bilder'), extensions: ['png', 'jpg', 'jpeg', 'bmp', 'tim'] },
        { name: tr('Audio'), extensions: ['wav', 'mp3', 'ogg', 'flac', 'vag', 'xa'] },
        { name: tr('SoundFont und MIDI'), extensions: ['sf2', 'sbk', 'mid', 'midi', 'sng'] },
        { name: tr('Video'), extensions: ['mp4', 'avi', 'mkv', 'mov', 'webm', 'str'] },
        { name: tr('3D-Modelle'), extensions: ['obj', 'psm'] },
        { name: tr('Alle Dateien'), extensions: ['*'] },
      ],
    }[kind] || [{ name: tr('Alle Dateien'), extensions: ['*'] }];
    const r = await dialog.showOpenDialog(win, { title: title || tr('Dateien wählen'), properties: ['openFile', 'multiSelections'], filters });
    return r.canceled ? [] : r.filePaths;
  },
  'dialog:confirm': async (message, detail, buttons) => {
    const r = await dialog.showMessageBox(win, { type: 'question', message, detail, buttons: buttons || [tr('OK'), tr('Abbrechen')], defaultId: 0, cancelId: (buttons || []).length - 1 || 1 });
    return r.response;
  },

  // ---- assets
  'assets:types': () =>
    Object.fromEntries(Object.entries(assetsLib.TYPES).map(([k, t]) => [k, { label: tr(t.label), inputs: t.inputs, ext: t.ext, embed: t.embed, disc: t.disc, discOnly: Boolean(t.discOnly) }])),
  'assets:defaults': () => assetsLib.DEFAULT_OPTIONS,
  'assets:import': async (files) => {
    const p = requireProject();
    const added = [];
    for (const file of files) {
      let rel = path.relative(p.dir, file);
      if (rel.startsWith('..') || path.isAbsolute(rel)) {
        // copy outside files into assets/<type>/
        const type = assetsLib.suggestType(file);
        const folder = { tim: 'images', vag: 'sounds', xa: 'music', sfont: 'music', midi: 'music', str: 'video', mesh: 'models', level: 'levels' }[type] || 'data';
        let target = path.join(p.dir, 'assets', folder, path.basename(file));
        for (let i = 2; await exists(target); i++) {
          const ext = path.extname(file);
          target = path.join(p.dir, 'assets', folder, `${path.basename(file, ext)}_${i}${ext}`);
        }
        await fsp.mkdir(path.dirname(target), { recursive: true });
        await fsp.copyFile(file, target);
        rel = path.relative(p.dir, target);
      }
      const asset = assetsLib.createAsset(p.config, rel);
      p.config.assets.push(asset);
      added.push(asset);
    }
    await saveConfig(p.config);
    return { project: projectInfo(), added };
  },
  'assets:update': async (asset) => {
    const p = requireProject();
    const i = p.config.assets.findIndex((a) => a.id === asset.originalId || a.id === asset.id);
    if (i < 0) throw new Error(tr('Asset {id} nicht gefunden.', { id: asset.id }));
    const clean = { ...asset };
    delete clean.originalId;
    if (clean.id !== p.config.assets[i].id && p.config.assets.some((a) => a.id === clean.id)) throw new Error(tr('Die ID „{id}“ ist schon vergeben.', { id: clean.id }));
    p.config.assets[i] = clean;
    return saveConfig(p.config);
  },
  'assets:remove': async (id) => {
    const p = requireProject();
    p.config.assets = p.config.assets.filter((a) => a.id !== id);
    return saveConfig(p.config);
  },
  'assets:convert': async () => {
    const p = requireProject();
    const st = toolchain.resolve('psxavenc');
    const results = await assetsLib.processAssets(p, {
      log: (t) => send('build:log', t),
      decodeImage: decodeWithNativeImage,
      tools: { psxavenc: st.found ? st.path : null },
    });
    return results.map((r) => ({ id: r.asset.id, meta: r.meta }));
  },
  // ---- Blender scene (pre-rendered backgrounds): headless export or open it in Blender
  'blender:export': async (opts = {}) => {
    const p = requireProject();
    const exe = requireBlender();
    if (buildAbort) throw new Error(tr('Es läuft bereits ein Build.'));
    buildAbort = new AbortController();
    send('build:state', { running: true });
    try {
      const r = await blenderLib.exportScene({
        blender: exe,
        projectDir: p.dir,
        resourcesDir: RESOURCES,
        noRender: Boolean(opts.noRender),
        log: (t) => send('build:log', t),
        signal: buildAbort.signal,
      });
      // the exporter adds and removes the camera images in ps1project.json
      p.config = (await projectLib.loadProject(p.file)).config;
      return { ...r, project: projectInfo() };
    } finally {
      buildAbort = null;
      send('build:state', { running: false });
    }
  },
  'blender:open': () => blenderLib.openScene({ blender: requireBlender(), projectDir: requireProject().dir }),
  'assets:preview': async (id) => {
    const p = requireProject();
    const asset = p.config.assets.find((a) => a.id === id);
    if (!asset) throw new Error(tr('Asset {id} nicht gefunden.', { id }));
    const meta = await assetsLib.readMeta(p.dir, asset);
    const src = path.join(p.dir, asset.source);
    const out = { meta, sourceExists: await exists(src), output: null, source: null };
    if (asset.type === 'tim') {
      const file = assetsLib.outputPath(p.dir, asset);
      if (await exists(file)) {
        try {
          const tim = decodeTim(await fsp.readFile(file));
          out.output = 'data:image/png;base64,' + encodePng(tim).toString('base64');
          out.tim = { bpp: tim.bpp, width: tim.width, height: tim.height, x: tim.x, y: tim.y, clutX: tim.clutX, clutY: tim.clutY, colors: tim.clut ? tim.clut.length : 0 };
        } catch {
          /* not converted yet */
        }
      }
      const mime = { '.png': 'image/png', '.jpg': 'image/jpeg', '.jpeg': 'image/jpeg', '.bmp': 'image/bmp' }[path.extname(src).toLowerCase()];
      if (out.sourceExists && mime) out.source = `data:${mime};base64,` + (await fsp.readFile(src)).toString('base64');
    }
    if (asset.type === 'mesh') {
      const file = assetsLib.outputPath(p.dir, asset);
      if (await exists(file)) {
        try {
          const m = readPsm(await fsp.readFile(file));
          out.mesh = {
            frames: m.frames.slice(0, 120),
            radius: m.radius,
            bones: m.bones,
            // textured faces: the corner colour modulates the texture (128 = unchanged), so show lod * col / 128
            faces: m.faces.map((f) => ({
              v: f.v,
              flags: f.flags,
              col: f.flags & FACE_TEX ? f.col.map((c) => c.map((x, k) => Math.min(255, Math.round((x * f.lod[k]) / 128)))) : f.col,
            })),
          };
        } catch {
          /* not converted yet */
        }
      }
    }
    if (asset.type === 'level') {
      const file = assetsLib.outputPath(p.dir, asset);
      if (await exists(file)) {
        try {
          const lv = readLevel(await fsp.readFile(file));
          const names = (meta && meta.sectors) || [];
          out.level = {
            sectors: lv.sectors.map((s, i) => ({ name: names[i] ? names[i].name : tr('Sektor {n}', { n: i }), centre: s.centre, visible: s.visible, faces: s.faces })),
            floors: lv.floors.filter((f) => !(f.flags & 1)).map((f) => ({ v: f.v, s: f.sector })),
            walls: lv.walls.map((w) => [w.x0, w.z0, w.x1, w.z1]),
          };
        } catch {
          /* not converted yet */
        }
      }
    }
    return out;
  },
  'assets:vram': () => assetsLib.vramMap(requireProject()),
  'assets:header': async () => {
    const f = path.join(requireProject().dir, 'build', 'gen', 'assets.h');
    return (await exists(f)) ? fsp.readFile(f, 'utf8') : null;
  },

  // ---- build & run
  'build:setConfig': (cfg) => {
    buildConfig = cfg === 'release' ? 'release' : 'debug';
    settings.set('buildConfig', buildConfig);
    buildMenu();
    return buildConfig;
  },
  'build:run': async (opts = {}) => {
    const p = requireProject();
    if (buildAbort) throw new Error(tr('Es läuft bereits ein Build.'));
    buildAbort = new AbortController();
    send('build:state', { running: true });
    if (debugSession.active) await debugSession.stop();
    if (runner.running) {
      // the emulator keeps the disc image open; F5 restarts it after the build anyway
      runner.stop();
      send('emu:state', { running: false });
      send('build:log', tr('Der laufende Emulator wurde beendet, damit das CD-Image neu geschrieben werden kann.') + '\n');
    }
    try {
      const res = await builder.build(p, {
        buildConfig: opts.buildConfig || buildConfig,
        signal: buildAbort.signal,
        decodeImage: decodeWithNativeImage,
        log: (t) => send('build:log', t),
        onDiagnostics: (d) => send('build:diagnostics', d),
      });
      return { ok: res.ok, outputs: res.outputs, stats: res.stats, diagnostics: res.diagnostics };
    } catch (err) {
      send('build:log', `\n${tr('Fehler: {message}', { message: err.message })}\n`);
      return { ok: false, error: err.message, diagnostics: [] };
    } finally {
      buildAbort = null;
      send('build:state', { running: false });
    }
  },
  'build:cancel': () => {
    if (buildAbort) buildAbort.abort();
    return true;
  },
  'build:clean': async () => {
    await builder.clean(requireProject());
    send('build:log', tr('build/ wurde gelöscht.') + '\n');
    return true;
  },
  'emu:start': async (opts = {}) => {
    if (debugSession.active) await debugSession.stop();
    const p = requireProject();
    const out = builder.outputs(p, opts.buildConfig || buildConfig);
    const mode = opts.mode || p.config.run.mode || 'iso';
    if (mode === 'iso' && !fs.existsSync(out.cue)) throw new Error(tr('Kein CD-Image vorhanden. Bitte zuerst bauen.'));
    if (mode === 'exe' && !fs.existsSync(out.exe)) throw new Error(tr('Keine EXE vorhanden. Bitte zuerst bauen.'));
    // several discs: the emulator's GDB server takes the "CD wechseln" command (runner.swapDisc)
    const multi = mode === 'iso' && out.discs.length > 1;
    const r = runner.start({
      mode,
      cue: out.cue,
      exe: out.exe,
      projectDir: p.dir,
      gdb: Boolean(opts.gdb),
      discs: multi ? out.discs : null,
      swapPort: multi ? await freePort() : 0,
      onOutput: (t) => send('emu:output', t),
      onExit: (code) => send('emu:state', { running: false, code }),
    });
    send('emu:state', { running: true, disc: multi ? 1 : 0 });
    return { ...r, biosMissing: !r.bios, discs: multi ? out.discs.length : 1 };
  },
  // put disc n into the running emulator (multi-disc projects)
  'emu:swapDisc': async (n) => {
    await runner.swapDisc(Number(n));
    send('emu:output', tr('CD {n} eingelegt.', { n }) + '\n');
    send('emu:state', { running: true, disc: Number(n) });
    return Number(n);
  },
  'emu:stop': async () => {
    if (debugSession.active) await debugSession.stop();
    runner.stop();
    send('emu:state', { running: false });
    return true;
  },

  // ---- debugging (gdb-multiarch + GDB server of PCSX-Redux, see debugger.js)
  'debug:start': async (opts = {}) => {
    const p = requireProject();
    const out = builder.outputs(p, opts.buildConfig || buildConfig);
    const mode = opts.mode || p.config.run.mode || 'iso';
    if (!fs.existsSync(out.elf)) throw new Error(tr('Keine ELF-Datei vorhanden. Bitte zuerst bauen.'));
    if (mode === 'iso' && !fs.existsSync(out.cue)) throw new Error(tr('Kein CD-Image vorhanden. Bitte zuerst bauen.'));
    if (mode === 'exe' && !fs.existsSync(out.exe)) throw new Error(tr('Keine EXE vorhanden. Bitte zuerst bauen.'));
    send('emu:state', { running: true, disc: mode === 'iso' && out.discs.length > 1 ? 1 : 0 });
    try {
      const r = await debugSession.start({
        projectDir: p.dir, elf: out.elf, cue: out.cue, exe: out.exe, mode,
        discs: mode === 'iso' && out.discs.length > 1 ? out.discs : null,
        breakpoints: opts.breakpoints || {},
        onEmuOutput: (t) => send('emu:output', t),
      });
      return { ...r, biosMissing: !r.bios };
    } catch (err) {
      send('emu:state', { running: false });
      throw err;
    }
  },
  'debug:stop': () => debugSession.stop(),
  'debug:continue': () => debugSession.continue(),
  'debug:pause': () => debugSession.pause(),
  'debug:stepOver': () => debugSession.stepOver(),
  'debug:stepInto': () => debugSession.stepInto(),
  'debug:stepOut': () => debugSession.stepOut(),
  'debug:locals': (frame) => debugSession.locals(frame),
  'debug:evaluate': ({ expr, frame }) => debugSession.evaluate(expr, frame),
  'debug:setBreakpoints': ({ file, lines }) => debugSession.setBreakpoints(file, lines),

  // ---- language support
  // headers of the open project's SDK (PSYQ without a project) for completion and hover help
  'psyq:index': async () => {
    const sdk = currentSdk();
    const dir = sdkIncludeDir(sdk);
    if (!dir) return { functions: [], macros: [], types: [], sdk };
    return { ...(await indexPsyq(dir)), sdk };
  },
  'psyq:includeDir': () => sdkIncludeDir(currentSdk()),
  // ---- self-update from the GitHub repository (see updater.js)
  'update:status': () => updater.current(),
  'update:check': () => updater.check(),
  'update:setOptions': (opts) => updater.setOptions(opts),
  'update:install': async () => {
    const log = (t) => send('update:log', t);
    const res = await updater.install({ log });
    log(tr('Die IDE startet neu …') + '\n');
    runner.stop();
    if (watcher) watcher.close();
    settings.save();
    if (!updater.restart({ depsChanged: res.depsChanged })) {
      await updater.prepareRelaunch({ depsChanged: res.depsChanged, nodeExe: process.execPath, log });
      app.relaunch();
    }
    setTimeout(() => app.exit(0), 500);
    return res;
  },

  'snippets:list': async () => {
    const dir = path.join(RESOURCES, 'snippets');
    const out = [];
    // psyq.json (basics) before psyq-2d.json / psyq-3d.json: compare names without ".json"
    const base = (n) => n.replace(/\.json$/i, '');
    const files = (await fsp.readdir(dir)).filter((n) => n.endsWith('.json')).sort((a, b) => (base(a) < base(b) ? -1 : 1));
    for (const f of files) {
      // psyq*.json / psn00b*.json: the SDK the code is written for (a snippet may name its own)
      const sdk = /^psn00b/i.test(f) ? 'psn00bsdk' : 'psyq';
      for (const s of JSON.parse(await fsp.readFile(path.join(dir, f), 'utf8'))) out.push(i18n.localize('snippets', s.id, { sdk, ...s }, ['label', 'description', 'category']));
    }
    return out;
  },
};

for (const [channel, fn] of Object.entries(handlers)) {
  ipcMain.handle(channel, async (_e, ...args) => fn(...args));
}

// the renderer's texts, synchronously before its scripts run (preload.js)
ipcMain.on('i18n:catalog', (e) => {
  e.returnValue = { lang: i18n.language(), languages: i18n.LANGUAGES, ui: i18n.catalog('ui'), ps1lib: i18n.catalog('ps1lib') };
});

/** Language from the settings ('auto': the system's preferred languages). */
function applyLanguage() {
  const locales = app.isReady() && app.getPreferredSystemLanguages ? app.getPreferredSystemLanguages() : [];
  i18n.setLanguage(i18n.resolve(settings.get('language'), locales.length ? locales : [app.getLocale()]));
}

// --------------------------------------------------------------------------------------------
// menu
// --------------------------------------------------------------------------------------------

function action(name, arg) {
  return () => send('menu', { action: name, arg });
}

function buildMenu() {
  const recent = (settings.get('recentProjects') || []).slice(0, 8);
  const hasProject = Boolean(current);
  const discCount = hasProject ? builder.outputs(current).discs.length : 1;
  const template = [
    {
      label: tr('&Datei'),
      submenu: [
        { label: tr('Neues Projekt …'), accelerator: 'CmdOrCtrl+Shift+N', click: action('newProject') },
        { label: tr('Projekt öffnen …'), accelerator: 'CmdOrCtrl+O', click: action('openProject') },
        { label: tr('Ordner als Projekt öffnen …'), click: action('openFolder') },
        {
          label: tr('Zuletzt geöffnet'),
          enabled: recent.length > 0,
          submenu: recent.map((f) => ({ label: path.dirname(f), click: action('openRecent', f) })),
        },
        { type: 'separator' },
        { label: tr('Neue Datei …'), accelerator: 'CmdOrCtrl+N', enabled: hasProject, click: action('newFile') },
        { label: tr('Speichern'), accelerator: 'CmdOrCtrl+S', enabled: hasProject, click: action('save') },
        { label: tr('Alles speichern'), accelerator: 'CmdOrCtrl+Shift+S', enabled: hasProject, click: action('saveAll') },
        { label: tr('Datei schließen'), accelerator: 'CmdOrCtrl+W', enabled: hasProject, click: action('closeTab') },
        { type: 'separator' },
        { label: tr('Projekt schließen'), enabled: hasProject, click: action('closeProject') },
        { label: tr('Projektordner im Explorer zeigen'), enabled: hasProject, click: action('revealProject') },
        { type: 'separator' },
        { label: tr('Beenden'), role: 'quit' },
      ],
    },
    {
      label: tr('&Bearbeiten'),
      submenu: [
        { label: tr('Rückgängig'), accelerator: 'CmdOrCtrl+Z', registerAccelerator: false, click: action('editor', 'undo') },
        { label: tr('Wiederholen'), accelerator: 'CmdOrCtrl+Y', registerAccelerator: false, click: action('editor', 'redo') },
        { type: 'separator' },
        { role: 'cut', label: tr('Ausschneiden') },
        { role: 'copy', label: tr('Kopieren') },
        { role: 'paste', label: tr('Einfügen') },
        { type: 'separator' },
        { label: tr('Suchen …'), accelerator: 'CmdOrCtrl+F', registerAccelerator: false, click: action('editor', 'actions.find') },
        { label: tr('Ersetzen …'), accelerator: 'CmdOrCtrl+H', registerAccelerator: false, click: action('editor', 'editor.action.startFindReplaceAction') },
        { label: tr('Gehe zu Zeile …'), accelerator: 'CmdOrCtrl+G', registerAccelerator: false, click: action('editor', 'editor.action.gotoLine') },
        { label: tr('Befehlspalette …'), accelerator: 'F1', registerAccelerator: false, click: action('editor', 'editor.action.quickCommand') },
      ],
    },
    {
      label: tr('B&uild'),
      submenu: [
        { label: tr('Bauen'), accelerator: 'F7', enabled: hasProject, click: action('build') },
        { label: tr('Bauen && Starten'), accelerator: 'F5', enabled: hasProject, click: action('buildRun') },
        { label: tr('Nur EXE starten (ohne CD, mit PCdrv)'), accelerator: 'CmdOrCtrl+F5', enabled: hasProject, click: action('buildRunExe') },
        { label: tr('Emulator beenden'), accelerator: 'Shift+F5', click: action('stop') },
        {
          label: tr('CD wechseln'),
          enabled: discCount > 1,
          submenu: Array.from({ length: Math.max(1, discCount) }, (_, i) => ({ label: tr('CD {n} einlegen', { n: i + 1 }), click: action('swapDisc', i + 1) })),
        },
        { label: tr('Build abbrechen'), accelerator: 'CmdOrCtrl+Pause', click: action('cancelBuild') },
        { type: 'separator' },
        { label: tr('Bauen && Debuggen'), accelerator: 'F6', enabled: hasProject, click: action('debugStart') },
        { type: 'separator' },
        { label: 'Debug', type: 'radio', checked: buildConfig === 'debug', click: action('setConfig', 'debug') },
        { label: 'Release', type: 'radio', checked: buildConfig === 'release', click: action('setConfig', 'release') },
        { type: 'separator' },
        { label: tr('Aufräumen (build/ löschen)'), enabled: hasProject, click: action('clean') },
        { label: tr('Assets konvertieren'), enabled: hasProject, click: action('convertAssets') },
        { type: 'separator' },
        {
          label: tr('Blender-Szene'),
          enabled: hasProject,
          submenu: [
            { label: tr('Exportieren (Kamerabilder rendern)'), click: action('blenderExport') },
            { label: tr('Nur Daten exportieren (ohne Rendern)'), click: action('blenderExport', 'noRender') },
            { type: 'separator' },
            { label: tr('In Blender öffnen'), click: action('blenderOpen') },
          ],
        },
      ],
    },
    {
      label: tr('&Debuggen'),
      submenu: [
        { label: tr('Bauen && Debuggen'), accelerator: 'F6', registerAccelerator: false, enabled: hasProject, click: action('debugStart') },
        { label: tr('Fortsetzen'), accelerator: 'F8', click: action('debug', 'continue') },
        { label: tr('Anhalten'), accelerator: 'CmdOrCtrl+F8', click: action('debug', 'pause') },
        { label: tr('Prozedurschritt (überspringen)'), accelerator: 'F10', click: action('debug', 'stepOver') },
        { label: tr('Einzelschritt (hineinspringen)'), accelerator: 'F11', click: action('debug', 'stepInto') },
        { label: tr('Rücksprung (herausspringen)'), accelerator: 'Shift+F11', click: action('debug', 'stepOut') },
        { label: tr('Debuggen beenden'), accelerator: 'Shift+F5', registerAccelerator: false, click: action('stop') },
        { type: 'separator' },
        { label: tr('Haltepunkt ein/aus'), accelerator: 'F9', click: action('debug', 'toggleBreakpoint') },
        { label: tr('Alle Haltepunkte entfernen'), click: action('debug', 'clearBreakpoints') },
      ],
    },
    {
      label: tr('&Ansicht'),
      submenu: [
        { label: tr('Explorer'), accelerator: 'CmdOrCtrl+Shift+E', click: action('view', 'explorer') },
        { label: tr('Assets'), accelerator: 'CmdOrCtrl+Shift+A', click: action('view', 'assets') },
        { label: tr('Snippets'), accelerator: 'CmdOrCtrl+Shift+J', click: action('view', 'snippets') },
        { label: tr('VRAM-Belegung'), click: action('view', 'vram') },
        { label: tr('Toolchain'), click: action('view', 'toolchain') },
        { type: 'separator' },
        { label: tr('Ausgabe-Bereich ein/aus'), accelerator: 'CmdOrCtrl+J', click: action('togglePanel') },
        { type: 'separator' },
        { role: 'zoomIn', label: tr('Vergrößern') },
        { role: 'zoomOut', label: tr('Verkleinern') },
        { role: 'resetZoom', label: tr('Originalgröße') },
        { type: 'separator' },
        { role: 'toggleDevTools', label: tr('Entwicklerwerkzeuge') },
        { role: 'reload', label: tr('Neu laden') },
      ],
    },
    {
      label: tr('&Hilfe'),
      submenu: [
        { label: tr('Willkommen'), click: action('welcome') },
        { type: 'separator' },
        { label: 'PSX-Dev-Wiki (psx-spx)', click: () => shell.openExternal('https://psx-spx.consoledev.net/') },
        { label: tr('PCSX-Redux-Dokumentation'), click: () => shell.openExternal('https://pcsx-redux.consoledev.net/') },
        { label: 'nolibgs Hello Worlds', click: () => shell.openExternal('https://github.com/ABelliqueux/nolibgs_hello_worlds') },
        { type: 'separator' },
        { label: tr('Nach Updates suchen …'), click: action('checkUpdates') },
        { label: tr('Über PS1 IDE'), click: action('about') },
      ],
    },
  ];
  Menu.setApplicationMenu(Menu.buildFromTemplate(template));
}

// --------------------------------------------------------------------------------------------
// window
// --------------------------------------------------------------------------------------------

function createWindow() {
  const bounds = settings.get('windowBounds') || { width: 1440, height: 900 };
  win = new BrowserWindow({
    ...bounds,
    minWidth: 900,
    minHeight: 600,
    backgroundColor: '#14121c',
    title: 'PS1 IDE',
    icon: path.join(RESOURCES, process.platform === 'win32' ? 'icon.ico' : 'icon.png'),
    show: false,
    webPreferences: {
      preload: path.join(__dirname, 'preload.js'),
      contextIsolation: true,
      nodeIntegration: false,
      sandbox: true,
      // UI tests (tools/cdp.mjs) reach the editor through window.__ps1ide; only with a debug port
      additionalArguments: app.commandLine.hasSwitch('remote-debugging-port') ? ['--ps1ide-testing'] : [],
    },
  });
  if (settings.get('windowMaximized')) win.maximize();
  win.once('ready-to-show', () => win.show());
  win.loadURL('app://ide/index.html');

  // links open in the system browser, never inside the IDE
  win.webContents.setWindowOpenHandler(({ url }) => {
    if (/^https:\/\//.test(url)) shell.openExternal(url);
    return { action: 'deny' };
  });
  // the window only ever shows the IDE itself (reloading it is fine)
  win.webContents.on('will-navigate', (e, url) => {
    if (url !== 'app://ide/index.html') e.preventDefault();
  });

  const saveBounds = () => {
    if (!win || win.isDestroyed()) return;
    settings.data.windowMaximized = win.isMaximized();
    if (!win.isMaximized()) settings.data.windowBounds = win.getBounds();
  };
  win.on('resize', saveBounds);
  win.on('move', saveBounds);
  win.on('close', (e) => {
    saveBounds();
    settings.save();
    if (win.__forceClose) return;
    e.preventDefault();
    send('menu', { action: 'requestClose' });
  });
  win.on('closed', () => {
    win = null;
  });
}

ipcMain.handle('app:closeConfirmed', () => {
  if (win) {
    win.__forceClose = true;
    win.close();
  }
});

if (!app.requestSingleInstanceLock()) {
  app.quit();
} else {
  app.on('second-instance', () => {
    if (win) {
      if (win.isMinimized()) win.restore();
      win.focus();
    }
  });
  app.whenReady().then(() => {
    applyLanguage();
    protocol.handle('app', (req) => {
      const { pathname } = new URL(req.url);
      const file = path.normalize(path.join(RENDERER_DIR, decodeURIComponent(pathname)));
      if (!file.startsWith(RENDERER_DIR + path.sep)) return new Response('Not found', { status: 404 });
      return net.fetch(pathToFileURL(file).toString());
    });
    buildMenu();
    createWindow();
  });
  app.on('window-all-closed', () => {
    debugSession.stop();
    runner.stop();
    if (watcher) watcher.close();
    app.quit();
  });
}
