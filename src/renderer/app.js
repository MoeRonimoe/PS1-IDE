// Renderer entry: layout, toolbar, status bar, commands and the build/run flow.
import './styles.css';
import { h, clear, icon, formatBytes, debounce, psLogo } from './dom.js';
import { api, onMain, bus, state, errorMessage, projectSdk } from './api.js';
import { modal, confirm, toast, newProjectDialog } from './dialogs.js';
import {
  initWorkbench, getEditor, saveActive, saveAll, dirtyTabs, closeTab, closeAllForProjectSwitch,
  reloadChanged, openFile, activeTab,
} from './workbench.js';
import { initSidebar, showView, currentView, refreshFiles, importAssets, newFile } from './sidebar.js';
import { initPanel, show as showPanelTab, log, emuLog, clearOutput, setDiagnostics, addDiagnostics, panelBody } from './panel.js';
import { initDebug, debugToolbar, debugCommand, startDebugging, onDebugState, debug } from './debug.js';
import { registerLanguageFeatures, loadIndex, loadAssetMacros } from './lang.js';
import { openWelcome } from './pages/welcome.js';
import { openToolchainPage, refreshToolchain, initToolchainEvents } from './pages/toolchain.js';
import { openVramPage } from './pages/vram.js';
import { openSettingsPage } from './pages/settings.js';
import { updateInfo, checkOnStart, showUpdateDialog } from './update.js';
import { tr, trn, num, lang } from './i18n.js';

const $id = (id) => document.getElementById(id);
const ui = {};
let settings = {};
let lastBuild = null; // { ok, stats, errors, warnings }
let liveDiagnostics = false; // accept streamed diagnostics only while our build call is pending
let sidebarVisible = true;
let panelVisible = true;

// ------------------------------------------------------------------------------------------
// layout
// ------------------------------------------------------------------------------------------

function initLayout() {
  const layout = settings.layout || {};
  document.documentElement.style.setProperty('--sidebar-w', (layout.sidebar || 280) + 'px');
  document.documentElement.style.setProperty('--panel-h', (layout.panel || 220) + 'px');
  panelVisible = layout.panelVisible !== false;
  applyPanelVisibility();

  const saveLayout = debounce(() => {
    const cs = getComputedStyle(document.documentElement);
    settings.layout = {
      sidebar: parseInt(cs.getPropertyValue('--sidebar-w'), 10),
      panel: parseInt(cs.getPropertyValue('--panel-h'), 10),
      panelVisible,
    };
    api('settings:set', 'layout', settings.layout);
  }, 400);

  const drag = (sash, onMove) => {
    sash.addEventListener('mousedown', (e) => {
      e.preventDefault();
      sash.classList.add('dragging');
      document.body.classList.add('resizing');
      const move = (ev) => onMove(ev);
      const up = () => {
        sash.classList.remove('dragging');
        document.body.classList.remove('resizing');
        window.removeEventListener('mousemove', move);
        window.removeEventListener('mouseup', up);
        saveLayout();
      };
      window.addEventListener('mousemove', move);
      window.addEventListener('mouseup', up);
    });
  };
  drag($id('sash-sidebar'), (ev) => {
    const left = $id('activitybar').getBoundingClientRect().right;
    const w = Math.max(180, Math.min(600, ev.clientX - left));
    document.documentElement.style.setProperty('--sidebar-w', w + 'px');
  });
  drag($id('sash-panel'), (ev) => {
    const bottom = $id('statusbar').getBoundingClientRect().top;
    const hgt = Math.max(80, Math.min(window.innerHeight - 200, bottom - ev.clientY));
    document.documentElement.style.setProperty('--panel-h', hgt + 'px');
  });
  ui.saveLayout = saveLayout;
}

function applyPanelVisibility() {
  document.body.classList.toggle('panel-hidden', !panelVisible);
}

function togglePanel(force) {
  panelVisible = typeof force === 'boolean' ? force : !panelVisible;
  applyPanelVisibility();
  ui.saveLayout && ui.saveLayout();
}

function showPanel(tab) {
  if (!panelVisible) togglePanel(true);
  if (tab) showPanelTab(tab);
}

function setSidebar(view) {
  if (sidebarVisible && currentView() === view) {
    sidebarVisible = false;
  } else {
    sidebarVisible = true;
    showView(view);
  }
  document.body.classList.toggle('sidebar-hidden', !sidebarVisible);
  renderActivityBar();
}

// ------------------------------------------------------------------------------------------
// activity bar, toolbar, status bar
// ------------------------------------------------------------------------------------------

function renderActivityBar() {
  const el = $id('activitybar');
  clear(el);
  const item = (name, title, active, onclick, extra) =>
    h('button', { class: `activity ${active ? 'active' : ''}`, title, onclick }, icon(name, 22), extra || null);
  const view = sidebarVisible ? currentView() : null;
  el.append(
    item('files', tr('Explorer (Strg+Umschalt+E)'), view === 'explorer', () => setSidebar('explorer')),
    item('assets', tr('Assets (Strg+Umschalt+A)'), view === 'assets', () => setSidebar('assets')),
    item('snippets', tr('Snippets (Strg+Umschalt+J)'), view === 'snippets', () => setSidebar('snippets')),
    item('vram', tr('VRAM-Belegung'), false, () => state.project ? openVramPage() : toast(tr('Öffne zuerst ein Projekt.'), 'warn')),
    h('div', { class: 'spacer' }),
    item('tools', tr('Toolchain'), false, () => openToolchainPage(), toolchainIncomplete() ? h('span', { class: 'dot' }) : null),
    item('settings', tr('Einstellungen (Projekt und IDE)'), false, () => openSettingsPage()),
  );
}

function toolchainIncomplete() {
  return state.toolchain.some((c) => c.required && !c.found);
}

function renderToolbar() {
  const el = $id('toolbar');
  clear(el);
  const has = Boolean(state.project);
  const btn = (name, label, title, onclick, opts = {}) =>
    h('button', { class: `tb-btn ${opts.cls || ''}`, title, onclick, disabled: opts.disabled }, icon(name, 16), label ? h('span', null, label) : null);
  const cfgSelect = h('select', {
    class: 'tb-select',
    title: tr('Build-Konfiguration'),
    disabled: !has,
    onchange: (e) => setBuildConfig(e.target.value),
  }, h('option', { value: 'debug', selected: state.buildConfig === 'debug' }, 'Debug'), h('option', { value: 'release', selected: state.buildConfig === 'release' }, 'Release'));

  el.append(
    h('div', { class: 'tb-brand', title: 'PS1 IDE' }, psLogo()),
    h('div', { class: 'tb-project', title: has ? state.project.dir : '' }, has ? state.project.name : tr('Kein Projekt')),
    h('div', { class: 'tb-group' },
      btn('plus', null, tr('Neues Projekt (Strg+Umschalt+N)'), () => runCommand('newProject')),
      btn('folder', null, tr('Projekt öffnen (Strg+O)'), () => runCommand('openProject')),
      btn('check', null, tr('Alles speichern (Strg+Umschalt+S)'), () => saveAll(), { disabled: !has })),
    h('div', { class: 'spacer' }),
    h('div', { class: 'tb-group' },
      cfgSelect,
      state.building
        ? btn('x', tr('Abbrechen'), tr('Build abbrechen'), () => api('build:cancel'), { cls: 'danger' })
        : btn('build', tr('Bauen'), tr('Bauen (F7)'), () => build(), { disabled: !has }),
      btn('play', tr('Starten'), tr('Bauen & im Emulator starten (F5)'), () => build({ run: true }), { cls: 'primary', disabled: !has || state.building }),
      btn('bug', tr('Debuggen'), tr('Bauen & mit Debugger starten: Haltepunkte, Einzelschritte, Variablen (F6)'), () => debugStart(), { disabled: !has || state.building || debug.state !== 'off' }),
      btn('disc', null, tr('Nur EXE starten, ohne CD-Image (Strg+F5)'), () => build({ run: true, mode: 'exe' }), { disabled: !has || state.building }),
      btn('stop', null, debug.state !== 'off' ? tr('Debuggen beenden (Umschalt+F5)') : tr('Emulator beenden (Umschalt+F5)'), () => stopEmu(), { disabled: !state.emuRunning && debug.state === 'off', cls: state.emuRunning ? 'danger' : '' }),
      discSelect()),
    debugToolbar(btn) || '',
  );
}

/** Projects with several discs: which disc is in the emulator; choosing another one swaps it. */
function discCount() {
  const d = state.project && state.project.config.disc;
  return Math.max(1, Math.floor(Number(d && d.count) || 1));
}

function discSelect() {
  const n = discCount();
  if (n < 2) return '';
  const running = state.emuRunning && state.emuDisc > 0;
  return h('select', {
    class: 'tb-select',
    title: running ? tr('CD im Emulator wechseln (wie Deckel auf, andere CD rein, Deckel zu)') : tr('CD wechseln: geht, sobald das Spiel im Emulator läuft'),
    disabled: !running,
    onchange: (e) => swapDisc(Number(e.target.value)),
  }, Array.from({ length: n }, (_, i) => h('option', { value: i + 1, selected: (state.emuDisc || 1) === i + 1 }, `CD ${i + 1}`)));
}

async function swapDisc(n) {
  if (!state.emuRunning) {
    toast(tr('CD wechseln geht nur, während das Spiel im Emulator läuft.'), 'info');
    return;
  }
  try {
    await api('emu:swapDisc', n);
  } catch (err) {
    toast(tr('CD wechseln: {message}', { message: errorMessage(err) }), 'error', 7000);
    renderChrome();
  }
}

function renderStatus() {
  const el = $id('statusbar');
  clear(el);
  const left = h('div', { class: 'sb-left' });
  const right = h('div', { class: 'sb-right' });
  if (state.building) left.append(h('span', { class: 'sb-item busy' }, h('span', { class: 'spinner' }), tr('Baue …')));
  else if (lastBuild) {
    if (lastBuild.ok) {
      left.append(h('span', { class: 'sb-item ok', title: tr('Letzter Build'), onclick: () => showPanel('output') }, icon('check', 14), tr('Build ok ({seconds} s)', { seconds: num(lastBuild.stats.ms / 1000, 1) })));
    } else {
      left.append(h('span', { class: 'sb-item err', onclick: () => showPanel(lastBuild.errors ? 'problems' : 'output') }, icon('x', 14), lastBuild.errors ? trn('{n} Fehler', '{n} Fehler', lastBuild.errors) : tr('Build fehlgeschlagen')));
    }
    if (lastBuild.warnings) left.append(h('span', { class: 'sb-item warn', onclick: () => showPanel('problems') }, icon('warn', 14), trn('{n} Warnung', '{n} Warnungen', lastBuild.warnings)));
  }
  if (debug.state === 'stopped') left.append(h('span', { class: 'sb-item debug', onclick: () => showPanel('debug') }, icon('pause', 12), tr('Debugger: angehalten')));
  else if (debug.state !== 'off') left.append(h('span', { class: 'sb-item debug', onclick: () => showPanel('debug') }, icon('bug', 12), debug.state === 'starting' ? tr('Debugger startet …') : tr('Debugger: läuft')));
  else if (state.emuRunning) left.append(h('span', { class: 'sb-item emu' }, icon('play', 12), state.emuDisc > 0 ? tr('Emulator läuft (CD {n})', { n: state.emuDisc }) : tr('Emulator läuft')));
  if (updateInfo.available) {
    left.append(h('span', { class: 'sb-item update', title: tr('Neue Version der IDE – Details anzeigen'), onclick: () => runCommand('checkUpdates') }, icon('refresh', 13), tr('Update verfügbar')));
  }
  if (toolchainIncomplete()) {
    left.append(h('span', { class: 'sb-item err', onclick: () => openToolchainPage() }, icon('warn', 14), tr('Toolchain unvollständig – hier klicken')));
  }

  if (lastBuild && lastBuild.ok && lastBuild.stats.ramUsed) {
    const total = 2 * 1024 * 1024;
    const pct = Math.round((lastBuild.stats.ramUsed / total) * 100);
    right.append(
      h('span', { class: 'sb-item', title: tr('EXE {exe}, BSS {bss}, frei {free}', { exe: formatBytes(lastBuild.stats.exeSize), bss: formatBytes(lastBuild.stats.bss), free: formatBytes(lastBuild.stats.ramFree) }) },
        'RAM ', h('span', { class: 'ram-bar' }, h('i', { style: { width: Math.min(100, pct) + '%' } })), ` ${formatBytes(lastBuild.stats.ramUsed)} / 2 MB`),
    );
  }
  if (state.project) right.append(h('span', { class: 'sb-item' }, ({ psyq: 'PSYQ', psn00bsdk: 'PSn00bSDK' })[projectSdk()] || projectSdk()), h('span', { class: 'sb-item' }, state.buildConfig === 'release' ? 'Release' : 'Debug'));
  const t = activeTab();
  if (t && t.kind === 'file' && ui.cursor) right.append(h('span', { class: 'sb-item' }, tr('Zeile {line}, Spalte {column}', { line: ui.cursor.lineNumber, column: ui.cursor.column })));
  if (t && t.kind === 'file') right.append(h('span', { class: 'sb-item' }, t.model.getLanguageId().toUpperCase()));
  el.append(left, right);
}

function renderChrome() {
  renderToolbar();
  renderActivityBar();
  renderStatus();
}

// ------------------------------------------------------------------------------------------
// projects
// ------------------------------------------------------------------------------------------

/** Ask what to do with unsaved files (question: the sentence above the list). Resolves false if the user cancels. */
async function resolveDirty(question) {
  const dirty = dirtyTabs();
  if (!dirty.length) return true;
  const r = await modal({
    title: tr('Ungespeicherte Änderungen'),
    body: h('div', null, h('p', null, question || tr('Es gibt ungespeicherte Dateien:')), h('ul', null, dirty.map((t) => h('li', null, t.title)))),
    buttons: [
      { label: tr('Abbrechen'), value: 'cancel' },
      { label: tr('Verwerfen'), value: 'discard', danger: true },
      { label: tr('Alle speichern'), value: 'save', primary: true },
    ],
  });
  if (!r || r === 'cancel') return false;
  if (r === 'save') {
    await saveAll();
    if (dirtyTabs().length) return false;
  }
  return true;
}

async function enterProject(p) {
  if (!p) return;
  closeAllForProjectSwitch();
  state.project = p;
  state.diagnostics = [];
  setDiagnostics([]);
  lastBuild = null;
  clearOutput();
  await refreshFiles();
  await loadAssetMacros();
  // completion and hover come from the headers of the project's SDK
  if (!state.psyq || state.psyq.sdk !== projectSdk()) loadIndex();
  bus.emit('project');
  renderChrome();
  const main = state.files.find((f) => /^src\/main\.c$/i.test(f)) || state.files.find((f) => /\.c$/i.test(f));
  if (main) await openFile(main);
  else openWelcome();
  offerLibUpdate();
}

/** The project's copy of ps1lib is older than the IDE's: offer to update it (with backup). */
async function offerLibUpdate() {
  let status;
  try {
    status = await api('project:libStatus');
  } catch {
    return;
  }
  if (!status.length) return;
  const modified = status.filter((s) => s.state === 'modified').map((s) => s.file);
  const outdated = status.filter((s) => s.state !== 'modified').map((s) => s.file);
  const ok = await modal({
    title: tr('ps1lib aktualisieren?'),
    body: h('div', null,
      h('p', null, tr('Die IDE bringt eine neuere ps1lib mit als dieses Projekt: Fehlerbehebungen und neue Funktionen.')),
      outdated.length ? h('p', null, tr('Unverändert, werden ersetzt: {files}.', { files: outdated.join(', ') })) : null,
      modified.length
        ? h('p', null, tr('Weichen vom bekannten Stand ab (eigene Änderungen oder mit einer älteren IDE angelegt): {files}. Eigene Änderungen müssten danach neu eingetragen werden.', { files: modified.join(', ') }))
        : null,
      h('p', null, tr('Die bisherigen Dateien werden vorher nach .ps1lib-backup/ gesichert.'))),
    buttons: [
      { label: tr('Später'), value: false },
      { label: tr('Aktualisieren'), value: true, primary: true },
    ],
  });
  if (!ok) return;
  try {
    const res = await api('project:updateLib');
    await refreshFiles();
    bus.emit('filesChanged');
    const done = trn('ps1lib aktualisiert ({n} Datei)', 'ps1lib aktualisiert ({n} Dateien)', res.updated.length);
    toast(res.backup ? `${done} – ${tr('Sicherung: {path}', { path: res.backup.replace(/\\/g, '/') })}` : done, 'success', 6000);
  } catch (err) {
    toast(tr('Aktualisieren fehlgeschlagen: {message}', { message: errorMessage(err) }), 'error', 7000);
  }
}

async function switchProject(loader) {
  if (state.project && !(await resolveDirty(tr('Vor dem Projektwechsel gibt es ungespeicherte Dateien:')))) return;
  try {
    const p = await loader();
    if (p) await enterProject(p);
  } catch (err) {
    toast(tr('Projekt kann nicht geöffnet werden: {message}', { message: errorMessage(err) }), 'error', 7000);
  }
}

async function closeProject() {
  if (!(await resolveDirty(tr('Vor dem Schließen gibt es ungespeicherte Dateien:')))) return;
  await api('project:close');
  closeAllForProjectSwitch();
  state.project = null;
  state.files = [];
  state.diagnostics = [];
  setDiagnostics([]);
  lastBuild = null;
  bus.emit('project');
  renderChrome();
  openWelcome();
}

async function reloadProjectInfo() {
  const p = await api('project:current');
  if (p) {
    state.project = p;
    bus.emit('project');
    renderChrome();
  }
}

// ------------------------------------------------------------------------------------------
// build & run
// ------------------------------------------------------------------------------------------

async function setBuildConfig(cfg) {
  state.buildConfig = await api('build:setConfig', cfg);
  renderChrome();
}

async function build({ run = false, mode } = {}) {
  if (!state.project || state.building) return null;
  if (toolchainIncomplete()) {
    const ok = await confirm(tr('Toolchain unvollständig'), tr('Compiler oder PSYQ fehlen noch. Jetzt die Toolchain-Seite öffnen und installieren?'), tr('Toolchain öffnen'));
    if (ok) openToolchainPage();
    return null;
  }
  await saveAll();
  clearOutput();
  setDiagnostics([]);
  showPanel('output');
  state.building = true;
  liveDiagnostics = true;
  renderChrome();
  let r;
  try {
    r = await api('build:run', { buildConfig: state.buildConfig });
  } catch (err) {
    r = { ok: false, error: errorMessage(err), diagnostics: [] };
  }
  state.building = false;
  // the result carries the complete list; streamed events may still arrive after it
  liveDiagnostics = false;
  setDiagnostics(r.diagnostics || []);
  const errors = state.diagnostics.filter((d) => d.severity === 'error').length;
  const warnings = state.diagnostics.filter((d) => d.severity === 'warning').length;
  lastBuild = { ok: r.ok, stats: r.stats || { ms: 0 }, errors, warnings };
  await loadAssetMacros();
  bus.emit('assetsConverted');
  renderChrome();

  if (!r.ok) {
    if (errors) showPanel('problems');
    if (r.error && /Toolchain/.test(r.error)) {
      toast(r.error, 'error', 8000);
      openToolchainPage();
    } else if (!errors && r.error) toast(r.error, 'error', 8000);
    else toast(errors ? trn('Build fehlgeschlagen: {n} Fehler', 'Build fehlgeschlagen: {n} Fehler', errors) : tr('Build fehlgeschlagen'), 'error');
    return r;
  }
  if (run) await startEmu(mode);
  return r;
}

async function startEmu(mode) {
  const emu = state.toolchain.find((c) => c.id === 'pcsxredux');
  if (emu && !emu.found) {
    const ok = await confirm(tr('Emulator fehlt'), tr('PCSX-Redux ist noch nicht installiert. Jetzt über die Toolchain-Seite installieren?'), tr('Toolchain öffnen'));
    if (ok) openToolchainPage();
    return;
  }
  try {
    const r = await api('emu:start', { mode: mode || state.project.config.run.mode, buildConfig: state.buildConfig });
    emuLog(`> pcsx-redux ${r.args.map((a) => (/\s/.test(a) ? `"${a}"` : a)).join(' ')}\n`);
    if (r.biosMissing) {
      emuLog(tr('Hinweis: kein BIOS gefunden, der Emulator nutzt sein eingebautes HLE-BIOS.') + '\n');
    }
  } catch (err) {
    toast(`${tr('Emulator')}: ${errorMessage(err)}`, 'error', 7000);
  }
}

async function stopEmu() {
  await api('emu:stop');
}

/** Build, then start the emulator paused with GDB attached (see debug.js / main debugger.js). */
async function debugStart(mode) {
  if (!state.project || state.building) return;
  if (debug.state !== 'off') {
    toast(tr('Es läuft bereits eine Debug-Sitzung.'), 'warn');
    return;
  }
  const missing = ['pcsxredux', 'gdb'].map((id) => state.toolchain.find((c) => c.id === id)).filter((c) => c && !c.found);
  if (missing.length) {
    const ok = await confirm(tr('Werkzeug fehlt'), tr('Zum Debuggen fehlt noch: {tools}. Jetzt über die Toolchain-Seite installieren?', { tools: missing.map((c) => c.name).join(', ') }), tr('Toolchain öffnen'));
    if (ok) openToolchainPage();
    return;
  }
  const r = await build();
  if (!r || !r.ok) return;
  showPanel('debug');
  try {
    const res = await startDebugging({ mode: mode || state.project.config.run.mode, buildConfig: state.buildConfig });
    emuLog(`> pcsx-redux ${res.args.map((a) => (/s/.test(a) ? `"${a}"` : a)).join(' ')}
`);
  } catch (err) {
    onDebugState({ state: 'off' });
    toast(`${tr('Debugger')}: ${errorMessage(err)}`, 'error', 9000);
  }
  renderChrome();
}

async function convertAssets() {
  if (!state.project) return;
  showPanel('output');
  log(`== ${tr('Assets werden konvertiert')} ==\n`);
  try {
    const res = await api('assets:convert');
    log(trn('{n} Asset bereit.', '{n} Assets bereit.', res.length) + '\n');
    await loadAssetMacros();
    bus.emit('assetsConverted');
  } catch (err) {
    log(tr('Fehler: {message}', { message: errorMessage(err) }) + '\n');
    toast(errorMessage(err), 'error', 7000);
  }
}

/** Blender is not installed by the IDE: point to the toolchain page where its path is set. */
async function blenderAvailable() {
  const bl = state.toolchain.find((c) => c.id === 'blender');
  if (!bl || bl.found) return true;
  const ok = await confirm(tr('Blender fehlt'), tr('Für Projekte mit vorgerenderten Hintergründen wird Blender gebraucht (kostenlos von blender.org, ab Version 4.2). Installiere es und gib dann auf der Toolchain-Seite den Pfad zu blender.exe an.'), tr('Toolchain öffnen'));
  if (ok) openToolchainPage();
  return false;
}

async function blenderExport(mode) {
  if (!state.project || !(await blenderAvailable())) return;
  const noRender = mode === 'noRender';
  showPanel('output');
  log(`== ${noRender ? tr('Blender-Szene: nur Daten exportieren') : tr('Blender-Szene wird exportiert (rendert alle Kamerabilder, das dauert etwas)')} ==\n`);
  try {
    const r = await api('blender:export', { noRender });
    if (r.project) {
      state.project = r.project;
      bus.emit('project');
    }
    if (r.aborted) log(tr('Export abgebrochen.') + '\n');
    else if (r.ok) toast(tr('Blender-Szene exportiert. Mit F7 bauen.'), 'success');
    else {
      log(tr('Blender hat mit Code {code} abgebrochen.', { code: r.code }) + '\n');
      toast(tr('Export fehlgeschlagen, Details in der Ausgabe.'), 'error', 7000);
    }
  } catch (err) {
    log(tr('Fehler: {message}', { message: errorMessage(err) }) + '\n');
    toast(errorMessage(err), 'error', 7000);
  }
  renderChrome();
}

async function blenderOpen() {
  if (!state.project || !(await blenderAvailable())) return;
  try {
    await api('blender:open');
    toast(tr('Blender wird gestartet …'), 'info');
  } catch (err) {
    toast(errorMessage(err), 'error', 7000);
  }
}

async function showAssetsHeader() {
  if (!state.project) return;
  const header = await api('assets:header');
  if (!header) {
    toast(tr('assets.h entsteht beim ersten Bauen (F7).'), 'warn');
    return;
  }
  openFile({ abs: state.project.dir.replace(/\\/g, '/') + '/build/gen/assets.h' });
}

function about() {
  Promise.all([api('app:info'), api('update:status').catch(() => null)]).then(([info, upd]) =>
    modal({
      title: tr('Über PS1 IDE'),
      body: h('div', { class: 'about' },
        psLogo(),
        h('p', null, h('b', null, `PS1 IDE ${info.version}`), upd && upd.commit ? h('span', { class: 'muted' }, ` · ${tr('Stand {commit}', { commit: upd.commit.slice(0, 7) })}`) : null),
        h('p', { class: 'muted' }, tr('Entwicklungsumgebung für PlayStation-1-Homebrew: Editor, Build-System, Asset-Konverter und Emulator-Start in einem Programm.')),
        h('table', { class: 'kv' },
          h('tr', null, h('td', null, tr('Datenordner')), h('td', null, info.dataDir)),
          h('tr', null, h('td', null, tr('Editor')), h('td', null, 'Monaco')),
          h('tr', null, h('td', null, tr('Startcode/Linker')), h('td', null, 'nugget (MIT, pcsx-redux)')))),
    }));
}

// ------------------------------------------------------------------------------------------
// commands (menu, buttons, bus)
// ------------------------------------------------------------------------------------------

async function runCommand(name, arg) {
  switch (name) {
    case 'newProject':
      return switchProject(() => newProjectDialog());
    case 'openProject':
      return switchProject(() => api('project:open'));
    case 'openFolder':
      return switchProject(() => api('project:openFolder'));
    case 'openRecent':
      return switchProject(() => api('project:open', arg));
    case 'closeProject':
      return closeProject();
    case 'revealProject':
      return state.project && api('fs:reveal', '');
    case 'newFile':
      return state.project && newFile('src');
    case 'save':
      return saveActive();
    case 'saveAll':
      return saveAll();
    case 'closeTab':
      return closeTab();
    case 'editor': {
      const ed = getEditor();
      const t = activeTab();
      if (!ed || !t || t.kind !== 'file') return;
      ed.focus();
      ed.trigger('menu', arg, null);
      return;
    }
    case 'build':
      return build();
    case 'buildRun':
      if (debug.state === 'stopped') return debugCommand('continue');   // F5 while debugging: go on
      if (debug.state !== 'off') return null;
      return build({ run: true });
    case 'debugStart':
      return debugStart();
    case 'debug':
      return debugCommand(arg);
    case 'buildRunExe':
      return build({ run: true, mode: 'exe' });
    case 'stop':
      return stopEmu();
    case 'swapDisc':
      return swapDisc(arg);
    case 'cancelBuild':
      return api('build:cancel');
    case 'setConfig':
      return setBuildConfig(arg);
    case 'clean':
      if (!state.project) return;
      showPanel('output');
      lastBuild = null;
      renderStatus();
      return api('build:clean').catch((err) => toast(errorMessage(err), 'error'));
    case 'convertAssets':
      return convertAssets();
    case 'blenderExport':
      return blenderExport(arg);
    case 'blenderOpen':
      return blenderOpen();
    case 'view':
      if (arg === 'vram') return runCommand('view:vram');
      if (arg === 'toolchain') return openToolchainPage();
      sidebarVisible = false; // setSidebar toggles: make sure it opens
      return setSidebar(arg);
    case 'view:vram':
      return state.project ? openVramPage() : toast(tr('Öffne zuerst ein Projekt.'), 'warn');
    case 'view:toolchain':
      return openToolchainPage();
    case 'showAssetsHeader':
      return showAssetsHeader();
    case 'togglePanel':
      return togglePanel();
    case 'welcome':
      return openWelcome();
    case 'about':
      return about();
    case 'checkUpdates':
      return showUpdateDialog({ resolveDirty });
    case 'reloadUi':
      // new language: the window loads its texts again (the project stays open in the main process)
      if (await resolveDirty(tr('Vor dem Neuladen gibt es ungespeicherte Dateien:'))) location.reload();
      return;
    case 'requestClose':
      if (await resolveDirty(tr('Vor dem Beenden gibt es ungespeicherte Dateien:'))) {
        if (state.emuRunning) await api('emu:stop');
        api('app:closeConfirmed');
      }
      return;
    default:
      console.warn('Unbekannter Befehl', name);
  }
}

// ------------------------------------------------------------------------------------------
// drag & drop
// ------------------------------------------------------------------------------------------

function initDragDrop() {
  const overlay = $id('drop-overlay');
  overlay.firstElementChild.textContent = tr('Dateien hier ablegen – Bilder, Sounds und Videos werden als Assets aufgenommen');
  document.documentElement.lang = lang;
  let depth = 0;
  const hasFiles = (e) => e.dataTransfer && [...e.dataTransfer.types].includes('Files');
  window.addEventListener('dragenter', (e) => {
    if (!hasFiles(e)) return;
    depth++;
    overlay.classList.add('show');
  });
  window.addEventListener('dragleave', (e) => {
    if (!hasFiles(e)) return;
    depth = Math.max(0, depth - 1);
    if (!depth) overlay.classList.remove('show');
  });
  window.addEventListener('dragover', (e) => {
    if (hasFiles(e)) e.preventDefault();
  }, true);
  window.addEventListener('drop', async (e) => {
    if (!hasFiles(e)) return;
    e.preventDefault();
    e.stopPropagation();
    depth = 0;
    overlay.classList.remove('show');
    const paths = [...e.dataTransfer.files].map((f) => window.ps1.pathForFile(f)).filter(Boolean);
    if (!paths.length) return;
    const projectFile = paths.find((p) => /ps1project\.json$/i.test(p));
    if (projectFile) return runCommand('openRecent', projectFile);
    if (!state.project) {
      toast(tr('Öffne oder erstelle zuerst ein Projekt, dann kannst du Dateien hineinziehen.'), 'warn');
      return;
    }
    const root = state.project.dir.replace(/\\/g, '/').toLowerCase() + '/';
    const code = [];
    const assets = [];
    for (const p of paths) {
      const n = p.replace(/\\/g, '/');
      if (/\.(c|h|s|txt|md|json)$/i.test(n) && n.toLowerCase().startsWith(root)) code.push(n.slice(root.length));
      else assets.push(p);
    }
    for (const rel of code) await openFile(rel);
    if (assets.length) await importAssets(assets);
  }, true);
}

// ------------------------------------------------------------------------------------------
// boot
// ------------------------------------------------------------------------------------------

async function boot() {
  settings = await api('settings:get');
  const info = await api('app:info');
  state.buildConfig = info.buildConfig;
  state.emuRunning = info.emulatorRunning;

  initLayout();
  initWorkbench({ tabs: $id('tabs'), editor: $id('editor'), page: $id('page') });
  initSidebar($id('sidebar'));
  initPanel($id('panel'));
  initDebug(panelBody('debug'));
  initToolchainEvents();
  registerLanguageFeatures();
  initDragDrop();

  // events from the main process
  onMain('menu', ({ action, arg }) => runCommand(action, arg));
  // UI tests (tools/cdp.mjs) cannot click the native menu: they call the same commands here
  if (window.ps1.testing) window.__ps1ideCommand = (name, arg) => runCommand(name, arg);
  onMain('build:log', (t) => log(t));
  onMain('build:diagnostics', (list) => liveDiagnostics && addDiagnostics(list));
  onMain('build:state', ({ running }) => {
    state.building = running;
    renderChrome();
  });
  onMain('emu:output', (t) => emuLog(t));
  onMain('debug:output', (t) => emuLog(t));
  onMain('debug:state', (s) => onDebugState(s));
  bus.on('debugState', () => renderChrome());
  bus.on('showPanel', (tab) => showPanel(tab));
  bus.on('emuLog', (t) => emuLog(t));
  onMain('emu:state', ({ running, code, disc }) => {
    state.emuRunning = running;
    state.emuDisc = running ? disc || state.emuDisc || 0 : 0;
    if (!running && code !== undefined && code !== null) emuLog(tr('Emulator beendet (Code {code}).', { code }) + '\n');
    renderChrome();
  });
  const refreshTree = debounce(() => refreshFiles(), 250);
  onMain('fs:changed', (list) => {
    refreshTree();
    reloadChanged(list);
    if (list.some((f) => /^ps1project\.json$/i.test(f))) reloadProjectInfo();
  });

  // events between UI modules
  bus.on('command', (c) => (typeof c === 'string' ? runCommand(c) : runCommand(c.name, c.arg)));
  bus.on('projectUpdated', () => {
    bus.emit('project');
    renderChrome();
  });
  bus.on('projectFileSaved', () => reloadProjectInfo());
  bus.on('toolchain', () => {
    renderActivityBar();
    renderStatus();
    // the project's SDK just installed: load its headers for completion and hover help
    const sdk = state.toolchain.find((c) => c.id === projectSdk());
    if (sdk && sdk.found && state.psyq && !state.psyq.functions.length) loadIndex();
  });
  bus.on('sidebarView', () => renderActivityBar());
  bus.on('update', () => renderStatus());
  bus.on('cursor', (pos) => {
    ui.cursor = pos;
    renderStatus();
  });
  bus.on('activeTab', () => renderStatus());
  bus.on('noTabs', () => {
    if (!state.project) openWelcome();
  });

  renderChrome();
  showView('explorer');

  const [snippets, assetTypes] = await Promise.all([api('snippets:list').catch(() => []), api('assets:types').catch(() => ({}))]);
  state.snippets = snippets;
  state.assetTypes = assetTypes;
  await refreshToolchain();
  loadIndex(); // PSYQ header index for completion (runs in the background)

  const current = await api('project:current');
  if (current) await enterProject(current);
  else openWelcome();
  if (toolchainIncomplete()) openToolchainPage();
  renderChrome();
  document.body.classList.add('ready');
  setTimeout(checkOnStart, 3000); // newer IDE version on GitHub? (quiet, see update.js)
}

boot().catch((err) => {
  console.error(err);
  document.body.append(h('pre', { class: 'fatal' }, `${tr('Start fehlgeschlagen:')}\n${err.stack || err}`));
});
