// Debugging in the IDE: breakpoints in the editor margin, the current line, the debug panel
// (call stack, variables, expressions), values on hover and the debug buttons of the toolbar.
import { h, clear, icon } from './dom.js';
import { api, bus, state, errorMessage } from './api.js';
import { getEditor, openFile, relPath, monaco } from './workbench.js';
import { toast } from './dialogs.js';
import { tr } from './i18n.js';

export const debug = {
  state: 'off',     // off | starting | running | stopped
  reason: null,
  frames: [],
  frame: 0,         // index into frames
  pausing: false,   // "Anhalten" waits for the next line of own code
  locals: [],
  expanded: new Map(), // variable name -> text (or null while loading)
  watches: [],      // { expr, value, error }
};

const bpStore = new Map();   // project-relative file -> Set(line)
const bpDecos = new Map();   // model uri -> decoration ids
let hoverDeco = { model: null, ids: [] };
let lineDeco = { model: null, ids: [] };
let panelEl = null;

// ------------------------------------------------------------------------------------------
// breakpoints
// ------------------------------------------------------------------------------------------

function storeKey() {
  return 'ps1ide.breakpoints:' + (state.project ? state.project.dir : '');
}

function saveBreakpoints() {
  if (!state.project) return;
  const obj = {};
  for (const [file, lines] of bpStore) if (lines.size) obj[file] = [...lines].sort((a, b) => a - b);
  localStorage.setItem(storeKey(), JSON.stringify(obj));
}

function loadBreakpoints() {
  bpStore.clear();
  if (state.project) {
    try {
      const obj = JSON.parse(localStorage.getItem(storeKey()) || '{}');
      for (const [file, lines] of Object.entries(obj)) bpStore.set(file, new Set(lines));
    } catch {
      /* broken entry: start without breakpoints */
    }
  }
  for (const m of monaco.editor.getModels()) decorate(m);
}

/** All breakpoints as { file: [lines] } for debug:start. */
export function allBreakpoints() {
  const out = {};
  for (const [file, lines] of bpStore) if (lines.size) out[file] = [...lines].sort((a, b) => a - b);
  return out;
}

function relOf(model) {
  return state.project && model && !model.isDisposed() ? relPath(model.uri.fsPath) : null;
}

function modelsOf(rel) {
  return monaco.editor.getModels().filter((m) => relOf(m) === rel);
}

function decorate(model) {
  const rel = relOf(model);
  if (!rel) return;
  const lines = [...(bpStore.get(rel) || [])].filter((l) => l <= model.getLineCount());
  const key = model.uri.toString();
  const decos = lines.map((line) => ({
    range: new monaco.Range(line, 1, line, 1),
    options: {
      glyphMarginClassName: 'dbg-bp',
      glyphMarginHoverMessage: { value: tr('Haltepunkt – Klick oder F9 entfernt ihn') },
      stickiness: monaco.editor.TrackedRangeStickiness.NeverGrowsWhenTypingAtEdges,
    },
  }));
  bpDecos.set(key, model.deltaDecorations(bpDecos.get(key) || [], decos));
}

/** Breakpoints follow edits: read the lines back from the decorations. */
function syncFromDecorations(model) {
  const rel = relOf(model);
  const ids = bpDecos.get(model.uri.toString());
  if (!rel || !ids || !ids.length) return;
  const lines = new Set();
  for (const id of ids) {
    const r = model.getDecorationRange(id);
    if (r) lines.add(r.startLineNumber);
  }
  bpStore.set(rel, lines);
  saveBreakpoints();
}

export function toggleBreakpoint(model, line) {
  const rel = relOf(model);
  if (!rel) {
    toast(tr('Haltepunkte gehen nur in Dateien des Projekts.'), 'warn');
    return;
  }
  const set = bpStore.get(rel) || new Set();
  if (set.has(line)) set.delete(line);
  else set.add(line);
  bpStore.set(rel, set);
  for (const m of modelsOf(rel)) decorate(m);
  saveBreakpoints();
  pushBreakpoints(rel);
}

function clearBreakpoints() {
  const files = [...bpStore.keys()];
  bpStore.clear();
  for (const m of monaco.editor.getModels()) decorate(m);
  saveBreakpoints();
  for (const f of files) pushBreakpoints(f);
}

async function pushBreakpoints(rel) {
  if (debug.state !== 'running' && debug.state !== 'stopped') return;
  try {
    const res = await api('debug:setBreakpoints', { file: rel, lines: [...(bpStore.get(rel) || [])] });
    applyVerified(rel, res);
  } catch (err) {
    toast(tr('Haltepunkt: {message}', { message: errorMessage(err) }), 'error');
  }
}

/** gdb moves a breakpoint to the next line with code; show it where it really is. */
function applyVerified(rel, list) {
  if (!list) return;
  const set = bpStore.get(rel) || new Set();
  let moved = false;
  const failed = [];
  for (const b of list) {
    if (!b.verified) failed.push(b.line);
    else if (b.actual !== b.line && set.has(b.line)) {
      set.delete(b.line);
      set.add(b.actual);
      moved = true;
    }
  }
  if (moved) {
    bpStore.set(rel, set);
    for (const m of modelsOf(rel)) decorate(m);
    saveBreakpoints();
  }
  if (failed.length) toast(tr('{file}: Haltepunkt in Zeile {lines} ohne Code – wird ignoriert.', { file: rel, lines: failed.join(', ') }), 'warn', 6000);
}

// ------------------------------------------------------------------------------------------
// session
// ------------------------------------------------------------------------------------------

const REASONS = {
  'breakpoint-hit': tr('Haltepunkt'),
  'end-stepping-range': tr('Schritt'),
  'function-finished': tr('Rücksprung'),
  'signal-received': tr('Angehalten'),
  pause: tr('Angehalten'),
  'location-reached': tr('Ziel erreicht'),
};

export async function startDebugging({ mode, buildConfig }) {
  debug.state = 'starting';
  debug.frames = [];
  debug.locals = [];
  debug.expanded.clear();
  render();
  bus.emit('debugState');
  const r = await api('debug:start', { mode, buildConfig, breakpoints: allBreakpoints() });
  for (const [file, list] of Object.entries(r.breakpoints || {})) applyVerified(file, list);
  return r;
}

export function onDebugState(s) {
  debug.state = s.state;
  debug.pausing = s.state === 'running' && Boolean(s.pausing);
  if (s.state === 'stopped') {
    debug.reason = s.reason;
    debug.frames = s.frames || [];
    debug.locals = s.locals || [];
    debug.expanded.clear();
    // in library code without line info (VSync, BIOS): show the first frame of the own code
    const own = debug.frames.findIndex((f) => f.file && f.line);
    debug.frame = own < 0 ? 0 : own;
    if (debug.frame > 0) loadLocals();
    showCurrentLine(true);
    evaluateWatches();
    bus.emit('showPanel', 'debug');
  } else {
    clearCurrentLine();
    if (s.state === 'off') {
      debug.frames = [];
      debug.locals = [];
      if (s.message) bus.emit('emuLog', `${s.message}\n`);
    }
  }
  render();
  bus.emit('debugState');
}

async function loadLocals() {
  const f = debug.frames[debug.frame];
  if (!f) return;
  try {
    debug.locals = await api('debug:locals', f.level);
  } catch (err) {
    debug.locals = [];
    toast(errorMessage(err), 'error');
  }
  debug.expanded.clear();
  render();
}

function selectFrame(i) {
  debug.frame = i;
  showCurrentLine(true);
  loadLocals();
  evaluateWatches();
}

async function evaluateWatches() {
  const f = debug.frames[debug.frame];
  for (const w of debug.watches) {
    try {
      w.value = await api('debug:evaluate', { expr: w.expr, frame: f ? f.level : 0 });
      w.error = null;
    } catch (err) {
      w.value = null;
      w.error = errorMessage(err);
    }
  }
  render();
}

async function evaluate(expr) {
  const f = debug.frames[debug.frame];
  return api('debug:evaluate', { expr, frame: f ? f.level : 0 });
}

export async function debugCommand(cmd) {
  const ed = getEditor();
  if (cmd === 'toggleBreakpoint') {
    const model = ed && ed.getModel();
    const pos = ed && ed.getPosition();
    if (model && pos) toggleBreakpoint(model, pos.lineNumber);
    return;
  }
  if (cmd === 'clearBreakpoints') return clearBreakpoints();
  if (debug.state === 'off') return;
  const map = { continue: 'debug:continue', pause: 'debug:pause', stepOver: 'debug:stepOver', stepInto: 'debug:stepInto', stepOut: 'debug:stepOut' };
  if (!map[cmd]) return;
  if (cmd === 'pause' ? debug.state !== 'running' : debug.state !== 'stopped') return;
  try {
    await api(map[cmd]);
  } catch (err) {
    toast(errorMessage(err), 'error');
  }
}

// ------------------------------------------------------------------------------------------
// editor: current line, margin clicks, hover values
// ------------------------------------------------------------------------------------------

function clearCurrentLine() {
  if (lineDeco.model && !lineDeco.model.isDisposed()) lineDeco.model.deltaDecorations(lineDeco.ids, []);
  lineDeco = { model: null, ids: [] };
}

async function showCurrentLine(reveal) {
  clearCurrentLine();
  const f = debug.frames[debug.frame];
  if (debug.state !== 'stopped' || !f || !f.file || !f.line) return;
  const t = reveal ? await openFile(f.file, { line: f.line }) : null;
  const model = t ? t.model : modelsOf(f.file)[0];
  if (!model) return;
  const top = debug.frame === 0 || !debug.frames.slice(0, debug.frame).some((x) => x.file);
  lineDeco = {
    model,
    ids: model.deltaDecorations([], [{
      range: new monaco.Range(f.line, 1, f.line, 1),
      options: { isWholeLine: true, className: top ? 'dbg-line' : 'dbg-line-frame', glyphMarginClassName: top ? 'dbg-arrow' : 'dbg-arrow-frame' },
    }]),
  };
}

/** Identifier or member chain (a.b->c) under the cursor, nothing with side effects. */
function exprAt(model, pos) {
  const word = model.getWordAtPosition(pos);
  if (!word) return null;
  const text = model.getLineContent(pos.lineNumber);
  const before = text.slice(0, word.endColumn - 1);
  const m = /[A-Za-z_]\w*(?:\s*(?:\.|->)\s*[A-Za-z_]\w*)*$/.exec(before);
  if (!m) return null;
  return { expr: m[0].replace(/\s+/g, ''), range: new monaco.Range(pos.lineNumber, m.index + 1, pos.lineNumber, word.endColumn) };
}

const C_KEYWORDS = new Set(['if', 'else', 'for', 'while', 'do', 'return', 'switch', 'case', 'break', 'continue', 'static', 'const', 'int', 'char', 'short', 'long', 'void', 'unsigned', 'signed', 'struct', 'typedef', 'sizeof', 'u_char', 'u_short', 'u_long', 'u_int']);

function initEditor() {
  const ed = getEditor();
  ed.updateOptions({ glyphMargin: true });
  const GLYPH = monaco.editor.MouseTargetType.GUTTER_GLYPH_MARGIN;
  ed.onMouseDown((e) => {
    if (e.target.type === GLYPH && e.target.position && e.event.leftButton) toggleBreakpoint(ed.getModel(), e.target.position.lineNumber);
  });
  const clearHover = () => {
    if (hoverDeco.model && !hoverDeco.model.isDisposed()) hoverDeco.model.deltaDecorations(hoverDeco.ids, []);
    hoverDeco = { model: null, ids: [] };
  };
  ed.onMouseMove((e) => {
    const model = ed.getModel();
    if (e.target.type !== GLYPH || !e.target.position || !relOf(model)) return clearHover();
    const line = e.target.position.lineNumber;
    if (hoverDeco.model === model && hoverDeco.line === line) return;
    clearHover();
    hoverDeco = { model, line, ids: model.deltaDecorations([], [{ range: new monaco.Range(line, 1, line, 1), options: { glyphMarginClassName: 'dbg-bp-hover' } }]) };
  });
  ed.onMouseLeave(clearHover);

  monaco.editor.onDidCreateModel((model) => {
    decorate(model);
    model.onDidChangeContent(() => syncFromDecorations(model));
  });
  for (const m of monaco.editor.getModels()) {
    decorate(m);
    m.onDidChangeContent(() => syncFromDecorations(m));
  }

  monaco.languages.registerHoverProvider('c', {
    provideHover: async (model, pos) => {
      if (debug.state !== 'stopped') return null;
      const at = exprAt(model, pos);
      if (!at || C_KEYWORDS.has(at.expr)) return null;
      try {
        const value = await evaluate(at.expr);
        return { range: at.range, contents: [{ value: '```c\n' + `${at.expr} = ${value}`.slice(0, 2000) + '\n```' }] };
      } catch {
        return null;
      }
    },
  });
}

// ------------------------------------------------------------------------------------------
// toolbar buttons and panel
// ------------------------------------------------------------------------------------------

/** Buttons for the main toolbar while a debug session runs (null otherwise). */
export function debugToolbar(btn) {
  if (debug.state === 'off') return null;
  const stopped = debug.state === 'stopped';
  return h('div', { class: 'tb-group debug-group' },
    stopped
      ? btn('continue', tr('Fortsetzen'), tr('Fortsetzen (F8)'), () => debugCommand('continue'), { cls: 'primary' })
      : btn('pause', tr('Anhalten'), tr('Anhalten (Strg+F8)'), () => debugCommand('pause'), { disabled: debug.state !== 'running' }),
    btn('stepOver', null, tr('Prozedurschritt – Funktionen überspringen (F10)'), () => debugCommand('stepOver'), { disabled: !stopped }),
    btn('stepInto', null, tr('Einzelschritt – in Funktionen hineinspringen (F11)'), () => debugCommand('stepInto'), { disabled: !stopped }),
    btn('stepOut', null, tr('Rücksprung – aus der Funktion heraus (Umschalt+F11)'), () => debugCommand('stepOut'), { disabled: !stopped }));
}

export function initDebug(panelBody) {
  panelEl = panelBody;
  initEditor();
  bus.on('project', () => loadBreakpoints());
  loadBreakpoints();
  render();
}

function statusLine() {
  if (debug.state === 'off') return h('div', { class: 'dbg-status muted' }, tr('Kein Debugging aktiv. F6 baut das Projekt und startet es mit Debugger; F9 oder ein Klick links neben die Zeilennummer setzt einen Haltepunkt.'));
  if (debug.state === 'starting') return h('div', { class: 'dbg-status' }, h('span', { class: 'spinner' }), tr('Starte Emulator und GDB …'));
  if (debug.state === 'running' && debug.pausing) return h('div', { class: 'dbg-status running' }, h('span', { class: 'spinner' }), tr('Hält an der nächsten Zeile deines Codes an … (nochmal „Anhalten“ hält sofort an, auch im BIOS)'));
  if (debug.state === 'running') return h('div', { class: 'dbg-status running' }, icon('play', 12), tr('Programm läuft – Haltepunkte sind aktiv. „Anhalten“ hält bei der nächsten Zeile deines Codes an.'));
  const f = debug.frames.find((x) => x.file && x.line) || debug.frames[0];
  const where = f && f.file ? `${f.func || '?'} – ${f.file}:${f.line}` : f ? tr('{func} @ {addr} (kein Quelltext)', { func: f.func || 'BIOS/Interrupt', addr: f.addr }) : '';
  return h('div', { class: 'dbg-status stopped' }, icon('pause', 12), `${REASONS[debug.reason] || tr('Angehalten')}: ${where}`);
}

function renderFrames() {
  if (!debug.frames.length) return h('div', { class: 'muted pad' }, debug.state === 'stopped' ? tr('Keine Aufrufliste.') : '–');
  return h('div', { class: 'dbg-list' }, debug.frames.map((f, i) =>
    h('div', {
      class: `dbg-frame ${i === debug.frame ? 'active' : ''} ${f.file ? '' : 'nosrc'}`,
      title: f.fullname || f.addr,
      onclick: () => f.file && selectFrame(i),
    },
    h('span', { class: 'dbg-func' }, f.func || f.addr),
    h('span', { class: 'dbg-loc' }, f.file ? `${f.file.split('/').pop()}:${f.line}` : f.addr))));
}

function renderValue(name, value, expandKey) {
  if (value !== null && value !== undefined) return h('span', { class: 'dbg-value' }, value);
  const ex = debug.expanded.get(expandKey);
  if (ex === undefined) {
    return h('a', {
      class: 'dbg-expand',
      title: tr('Inhalt anzeigen'),
      onclick: async () => {
        debug.expanded.set(expandKey, null);
        render();
        try {
          debug.expanded.set(expandKey, await evaluate(name));
        } catch (err) {
          debug.expanded.set(expandKey, `<${errorMessage(err)}>`);
        }
        render();
      },
    }, '{…}');
  }
  return h('span', { class: 'dbg-value long' }, ex === null ? '…' : ex);
}

function renderLocals() {
  if (debug.state !== 'stopped') return h('div', { class: 'muted pad' }, '–');
  if (!debug.locals.length) return h('div', { class: 'muted pad' }, tr('Keine lokalen Variablen.'));
  return h('table', { class: 'dbg-vars' }, h('tbody', null, debug.locals.map((v) =>
    h('tr', { class: v.value === '<optimized out>' ? 'dim' : '' },
      h('td', { class: 'dbg-name', title: v.arg ? tr('Parameter') : tr('lokale Variable') }, v.arg ? h('i', null, v.name) : v.name),
      h('td', null, renderValue(v.name, v.value, 'local:' + v.name)),
      h('td', { class: 'dbg-type' }, v.type)))));
}

function renderWatches() {
  const input = h('input', {
    class: 'dbg-watch-input',
    placeholder: tr('Ausdruck, z. B. player.x oder score * 2 – Enter'),
    onkeydown: (e) => {
      if (e.key !== 'Enter' || !e.target.value.trim()) return;
      debug.watches.push({ expr: e.target.value.trim(), value: null, error: null });
      e.target.value = '';
      if (debug.state === 'stopped') evaluateWatches();
      else render();
    },
  });
  return h('div', null,
    input,
    h('div', { class: 'dbg-list' }, debug.watches.map((w, i) =>
      h('div', { class: 'dbg-watch' },
        h('span', { class: 'dbg-name' }, w.expr),
        h('span', { class: `dbg-value long ${w.error ? 'err' : ''}` }, debug.state !== 'stopped' ? '' : w.error ? w.error : w.value ?? '…'),
        h('button', { class: 'icon-btn', title: tr('Entfernen'), onclick: () => { debug.watches.splice(i, 1); render(); } }, icon('x', 12))))));
}

function render() {
  if (!panelEl) return;
  clear(panelEl);
  panelEl.append(
    statusLine(),
    h('div', { class: 'dbg-grid' },
      h('section', null, h('h4', null, tr('Aufrufliste')), renderFrames()),
      h('section', null, h('h4', null, tr('Variablen')), renderLocals()),
      h('section', null, h('h4', null, tr('Ausdrücke')), renderWatches())),
  );
}
