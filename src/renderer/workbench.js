// Editor area: Monaco, tabs for files and pages, saving and diagnostics markers.
import * as monaco from 'monaco-editor';
import { h, clear, icon } from './dom.js';
import { api, bus, state, errorMessage } from './api.js';
import { toast, modal } from './dialogs.js';
import { tr } from './i18n.js';

self.MonacoEnvironment = {
  getWorker(_id, label) {
    const file =
      label === 'json' ? 'json.worker.js'
      : label === 'css' || label === 'scss' || label === 'less' ? 'css.worker.js'
      : label === 'html' || label === 'handlebars' || label === 'razor' ? 'html.worker.js'
      : label === 'typescript' || label === 'javascript' ? 'ts.worker.js'
      : 'editor.worker.js';
    return new Worker(new URL(file, location.href));
  },
};

monaco.editor.defineTheme('ps1-dark', {
  base: 'vs-dark',
  inherit: true,
  rules: [
    { token: 'comment', foreground: '6f7a99', fontStyle: 'italic' },
    { token: 'keyword', foreground: 'c792ea' },
    { token: 'number', foreground: 'f7a35c' },
    { token: 'string', foreground: '9ad17c' },
    { token: 'type', foreground: '7fd3e8' },
    { token: 'keyword.directive', foreground: 'ff8fb3' },
  ],
  colors: {
    'editor.background': '#17151f',
    'editor.lineHighlightBackground': '#211e2d',
    'editorLineNumber.foreground': '#4a4560',
    'editorLineNumber.activeForeground': '#a49fc0',
    'editor.selectionBackground': '#3d3466',
    'editorCursor.foreground': '#ffd166',
    'editorWidget.background': '#1f1c2b',
    'editorSuggestWidget.background': '#1f1c2b',
    'editorSuggestWidget.selectedBackground': '#3d3466',
  },
});

const LANG_BY_EXT = {
  '.c': 'c', '.h': 'c', '.cpp': 'cpp', '.hpp': 'cpp', '.cc': 'cpp',
  '.s': 'mips', '.S': 'mips', '.asm': 'mips',
  '.json': 'json', '.md': 'markdown', '.txt': 'plaintext', '.lua': 'lua',
  '.xml': 'xml', '.ld': 'plaintext', '.mk': 'plaintext', '.cnf': 'ini', '.ini': 'ini',
  '.js': 'javascript', '.html': 'html', '.css': 'css', '.yml': 'yaml', '.yaml': 'yaml',
};
const BINARY_EXT = new Set(['.png', '.jpg', '.jpeg', '.bmp', '.gif', '.tim', '.vag', '.xa', '.str', '.wav', '.mp3', '.ogg', '.flac', '.mp4', '.avi', '.mkv', '.mov', '.webm', '.bin', '.iso', '.exe', '.o', '.elf', '.ps-exe', '.zip']);

let editor = null;
let tabsEl = null;
let pageEl = null;
let editorEl = null;
const tabs = [];
let active = null;
let lastFile = null;
let pageCleanup = null;

function ext(p) {
  const m = /\.[^./\\]+$/.exec(p);
  return m ? m[0] : '';
}

export function isBinaryPath(p) {
  return BINARY_EXT.has(ext(p).toLowerCase());
}

function normPath(p) {
  return p.replace(/\\/g, '/').toLowerCase();
}

export function absPath(rel) {
  return state.project.dir.replace(/\\/g, '/') + '/' + rel;
}

export function relPath(abs) {
  if (!state.project) return null;
  const root = normPath(state.project.dir) + '/';
  const n = normPath(abs);
  return n.startsWith(root) ? abs.replace(/\\/g, '/').slice(root.length) : null;
}

export function getEditor() {
  return editor;
}

export function initWorkbench({ tabs: tEl, editor: eEl, page: pEl }) {
  tabsEl = tEl;
  editorEl = eEl;
  pageEl = pEl;
  editor = monaco.editor.create(editorEl, {
    theme: 'ps1-dark',
    automaticLayout: true,
    fontFamily: "'Cascadia Code', 'JetBrains Mono', Consolas, monospace",
    fontSize: 14,
    fontLigatures: true,
    minimap: { enabled: true, scale: 1 },
    renderWhitespace: 'selection',
    smoothScrolling: true,
    cursorBlinking: 'smooth',
    bracketPairColorization: { enabled: true },
    guides: { bracketPairs: true, indentation: true },
    tabSize: 4,
    insertSpaces: true,
    scrollBeyondLastLine: false,
    padding: { top: 8 },
    'semanticHighlighting.enabled': true,
  });
  editor.onDidChangeCursorPosition((e) => bus.emit('cursor', e.position));
  editor.addAction({
    id: 'ps1.save',
    label: tr('Speichern'),
    keybindings: [monaco.KeyMod.CtrlCmd | monaco.KeyCode.KeyS],
    run: () => saveActive(),
  });
  renderTabs();
  if (window.ps1.testing) window.__ps1ide = { editor, monaco };   // for tools/cdp.mjs UI tests
}

// ------------------------------------------------------------------------------------------
// tabs
// ------------------------------------------------------------------------------------------

function renderTabs() {
  clear(tabsEl);
  for (const t of tabs) {
    const close = h('span', {
      class: 'tab-close',
      title: tr('Schließen'),
      onclick: (e) => {
        e.stopPropagation();
        closeTab(t);
      },
    }, t.dirty ? '●' : '×');
    const el = h(
      'div',
      {
        class: `tab ${t === active ? 'active' : ''} ${t.dirty ? 'dirty' : ''} ${t.kind}`,
        title: t.path || t.title,
        onclick: () => activate(t),
        onauxclick: (e) => e.button === 1 && closeTab(t),
      },
      icon(t.kind === 'file' ? 'file' : t.icon || 'home', 14),
      h('span', { class: 'tab-title' }, t.title),
      t.readOnly ? h('span', { class: 'tab-badge' }, tr('nur lesen')) : null,
      close,
    );
    tabsEl.append(el);
  }
  bus.emit('tabs', { tabs, active });
}

function activate(t) {
  if (active === t) return;
  if (active && active.kind === 'file') active.viewState = editor.saveViewState();
  if (pageCleanup) {
    pageCleanup();
    pageCleanup = null;
  }
  active = t;
  if (!t) {
    editorEl.style.display = 'none';
    pageEl.style.display = 'none';
  } else if (t.kind === 'file') {
    lastFile = t;
    pageEl.style.display = 'none';
    clear(pageEl);
    editorEl.style.display = '';
    editor.setModel(t.model);
    editor.updateOptions({ readOnly: Boolean(t.readOnly) });
    if (t.viewState) editor.restoreViewState(t.viewState);
    editor.focus();
  } else {
    editorEl.style.display = 'none';
    pageEl.style.display = '';
    clear(pageEl);
    const cleanup = t.render(pageEl, t);
    pageCleanup = typeof cleanup === 'function' ? cleanup : null;
  }
  renderTabs();
  bus.emit('activeTab', t);
}

export function activeTab() {
  return active;
}

export async function closeTab(t = active) {
  if (!t) return;
  if (t.dirty) {
    const r = await modal({
      title: tr('Ungespeicherte Änderungen'),
      body: h('p', null, tr('{name} wurde geändert. Speichern?', { name: t.title })),
      buttons: [
        { label: tr('Abbrechen'), value: 'cancel' },
        { label: tr('Nicht speichern'), value: 'discard' },
        { label: tr('Speichern'), value: 'save', primary: true },
      ],
    });
    if (!r || r === 'cancel') return;
    if (r === 'save' && !(await saveTab(t))) return;
  }
  const i = tabs.indexOf(t);
  tabs.splice(i, 1);
  if (lastFile === t) lastFile = null;
  if (t.kind === 'file' && t.model) {
    t.model.dispose();
  }
  if (active === t) {
    active = null;
    if (pageCleanup) {
      pageCleanup();
      pageCleanup = null;
    }
    activate(tabs[Math.min(i, tabs.length - 1)] || null);
    if (!tabs.length) bus.emit('noTabs');
  }
  renderTabs();
}

export async function closeAllTabs() {
  for (const t of tabs.slice()) {
    await closeTab(t);
    if (tabs.includes(t)) return false;
  }
  return true;
}

/** Open a page tab (welcome, asset editor, toolchain, …). `key` keeps one tab per page. */
export function openPage(key, title, render, iconName) {
  let t = tabs.find((x) => x.kind === 'page' && x.key === key);
  if (!t) {
    t = { id: 'page:' + key, kind: 'page', key, title, render, icon: iconName };
    tabs.push(t);
  } else {
    t.title = title;
    t.render = render;
    if (active === t) {
      active = null;
      activate(t);
      return t;
    }
  }
  activate(t);
  return t;
}

export function refreshPage(key) {
  const t = tabs.find((x) => x.kind === 'page' && x.key === key);
  if (t && active === t) {
    active = null;
    activate(t);
  }
}

export function closePage(key) {
  const t = tabs.find((x) => x.kind === 'page' && x.key === key);
  if (t) closeTab(t);
}

// ------------------------------------------------------------------------------------------
// files
// ------------------------------------------------------------------------------------------

/**
 * Open a file. `target` is project-relative, or { abs } for read-only files outside the project
 * (PSYQ headers). Options: { line, column }.
 */
export async function openFile(target, opts = {}) {
  const outside = typeof target === 'object';
  const abs = outside ? target.abs : absPath(target);
  let t = tabs.find((x) => x.kind === 'file' && normPath(x.path) === normPath(abs));
  if (!t) {
    let text;
    try {
      text = outside ? await api('fs:readAbs', abs) : await api('fs:read', target);
    } catch (err) {
      toast(tr('Datei kann nicht geöffnet werden: {message}', { message: errorMessage(err) }), 'error');
      return null;
    }
    const uri = monaco.Uri.file(abs);
    let model = monaco.editor.getModel(uri);
    if (model) model.setValue(text);
    else model = monaco.editor.createModel(text, LANG_BY_EXT[ext(abs)] || LANG_BY_EXT[ext(abs).toLowerCase()] || 'plaintext', uri);
    t = {
      id: 'file:' + abs,
      kind: 'file',
      path: abs,
      rel: outside ? null : target,
      title: abs.split(/[\\/]/).pop(),
      model,
      readOnly: outside,
      dirty: false,
      savedVersion: model.getAlternativeVersionId(),
    };
    model.onDidChangeContent(() => {
      const dirty = model.getAlternativeVersionId() !== t.savedVersion;
      if (dirty !== t.dirty) {
        t.dirty = dirty;
        renderTabs();
      }
    });
    tabs.push(t);
    applyMarkers();
  }
  activate(t);
  if (opts.line) {
    const pos = { lineNumber: opts.line, column: opts.column || 1 };
    editor.setPosition(pos);
    editor.revealPositionInCenter(pos);
    editor.focus();
  }
  return t;
}

async function saveTab(t) {
  if (!t || t.kind !== 'file' || t.readOnly) return true;
  try {
    await api('fs:write', t.rel, t.model.getValue());
    t.savedVersion = t.model.getAlternativeVersionId();
    t.dirty = false;
    renderTabs();
    if (t.rel === 'ps1project.json') bus.emit('projectFileSaved');
    return true;
  } catch (err) {
    toast(tr('Speichern fehlgeschlagen: {message}', { message: errorMessage(err) }), 'error');
    return false;
  }
}

export function saveActive() {
  return saveTab(active);
}

export async function saveAll() {
  for (const t of tabs) if (t.dirty) await saveTab(t);
}

export function dirtyTabs() {
  return tabs.filter((t) => t.dirty);
}

/** Reload open, unmodified files that changed on disk. */
export async function reloadChanged(relPaths) {
  for (const rel of relPaths) {
    const t = tabs.find((x) => x.kind === 'file' && x.rel && normPath(x.rel) === normPath(rel));
    if (!t || t.dirty) continue;
    try {
      const text = await api('fs:read', rel);
      if (text !== t.model.getValue()) {
        t.model.setValue(text);
        t.savedVersion = t.model.getAlternativeVersionId();
      }
    } catch {
      /* deleted: keep the buffer */
    }
  }
}

export function renameOpenFile(fromRel, toRel) {
  for (const t of tabs) {
    if (t.kind !== 'file' || !t.rel) continue;
    if (normPath(t.rel) === normPath(fromRel) || normPath(t.rel).startsWith(normPath(fromRel) + '/')) {
      const newRel = toRel + t.rel.slice(fromRel.length);
      const text = t.model.getValue();
      const lang = t.model.getLanguageId();
      t.model.dispose();
      t.rel = newRel;
      t.path = absPath(newRel);
      t.title = newRel.split('/').pop();
      t.model = monaco.editor.createModel(text, lang, monaco.Uri.file(t.path));
      t.savedVersion = t.model.getAlternativeVersionId();
      if (active === t) editor.setModel(t.model);
    }
  }
  renderTabs();
}

export function closeFilesUnder(rel) {
  for (const t of tabs.slice()) {
    if (t.kind === 'file' && t.rel && (normPath(t.rel) === normPath(rel) || normPath(t.rel).startsWith(normPath(rel) + '/'))) {
      t.dirty = false;
      closeTab(t);
    }
  }
}

export function closeAllForProjectSwitch() {
  for (const t of tabs.slice()) {
    if (t.kind === 'file' && t.model) t.model.dispose();
  }
  tabs.length = 0;
  active = null;
  lastFile = null;
  if (pageCleanup) {
    pageCleanup();
    pageCleanup = null;
  }
  editorEl.style.display = 'none';
  pageEl.style.display = 'none';
  renderTabs();
}

// ------------------------------------------------------------------------------------------
// diagnostics -> markers
// ------------------------------------------------------------------------------------------

export function applyMarkers() {
  const byFile = new Map();
  for (const d of state.diagnostics) {
    if (!d.file) continue;
    const key = normPath(d.file);
    if (!byFile.has(key)) byFile.set(key, []);
    byFile.get(key).push(d);
  }
  for (const model of monaco.editor.getModels()) {
    const list = byFile.get(normPath(model.uri.fsPath)) || [];
    monaco.editor.setModelMarkers(
      model,
      'gcc',
      list.map((d) => ({
        severity: d.severity === 'error' ? monaco.MarkerSeverity.Error : d.severity === 'warning' ? monaco.MarkerSeverity.Warning : monaco.MarkerSeverity.Info,
        message: d.message,
        startLineNumber: d.line || 1,
        startColumn: d.column || 1,
        endLineNumber: d.line || 1,
        endColumn: model.getLineMaxColumn(Math.min(d.line || 1, model.getLineCount())),
      })),
    );
  }
}

/** Make the most recently used, writable file tab active. Returns it or null. */
export function focusLastFile() {
  if (active && active.kind === 'file' && !active.readOnly) return active;
  if (!lastFile || !tabs.includes(lastFile) || lastFile.readOnly) return null;
  activate(lastFile);
  return lastFile;
}

/** Switch to the most recently used file tab and insert text there (used from pages). */
export function insertIntoLastFile(snippetText) {
  if (!lastFile || !tabs.includes(lastFile) || lastFile.readOnly) {
    toast(tr('Öffne zuerst eine .c-Datei im Editor, dann noch einmal einfügen.'), 'warn');
    return false;
  }
  activate(lastFile);
  return insertSnippetAtCursor(snippetText);
}

/** Insert text (snippet syntax) at the cursor of the active file. */
export function insertSnippetAtCursor(snippetText, additionalEdits = []) {
  if (!active || active.kind !== 'file' || active.readOnly) {
    toast(tr('Öffne zuerst eine Quelldatei, um ein Snippet einzufügen.'), 'warn');
    return false;
  }
  editor.focus();
  if (additionalEdits.length) {
    editor.executeEdits('ps1-snippet', additionalEdits.map((e) => ({ range: e.range, text: e.text, forceMoveMarkers: true })));
  }
  const controller = editor.getContribution('snippetController2');
  if (controller) controller.insert(snippetText);
  else editor.trigger('ps1', 'type', { text: snippetText.replace(/\$\{\d+:([^}]*)\}/g, '$1').replace(/\$\d+/g, '') });
  return true;
}

export { monaco };
