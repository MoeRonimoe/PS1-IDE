// Bottom panel: build output, problem list, emulator messages and the debugger (debug.js fills it).
import { h, clear, icon } from './dom.js';
import { bus, state } from './api.js';
import { openFile, relPath, applyMarkers } from './workbench.js';
import { debug } from './debug.js';
import { tr, trMark } from './i18n.js';

let root = null;
let tabsEl = null;
let bodies = {};
let current = 'output';
const MAX_LINES = 5000;

export function initPanel(el) {
  root = el;
  tabsEl = h('div', { class: 'panel-tabs' });
  bodies = {
    output: h('div', { class: 'panel-body log' }),
    problems: h('div', { class: 'panel-body problems' }),
    emulator: h('div', { class: 'panel-body log' }),
    debug: h('div', { class: 'panel-body debug' }),
  };
  bus.on('debugState', () => renderTabs());
  const actions = h('div', { class: 'panel-actions' },
    h('button', { class: 'icon-btn', title: tr('Leeren'), onclick: () => clearCurrent() }, icon('trash', 15)),
    h('button', { class: 'icon-btn', title: tr('Bereich schließen (Strg+J)'), onclick: () => bus.emit('command', 'togglePanel') }, icon('x', 15)));
  root.append(h('div', { class: 'panel-head' }, tabsEl, actions), ...Object.values(bodies));
  show('output');
}

function renderTabs() {
  clear(tabsEl);
  const errors = state.diagnostics.filter((d) => d.severity === 'error').length;
  const warnings = state.diagnostics.filter((d) => d.severity === 'warning').length;
  const tabs = [
    ['output', tr('Ausgabe'), null],
    ['problems', tr('Probleme'), errors + warnings ? h('span', { class: `badge ${errors ? 'error' : 'warning'}` }, String(errors + warnings)) : null],
    ['emulator', tr('Emulator'), null],
    ['debug', tr('Debug'), debug.state === 'stopped' ? h('span', { class: 'badge stopped' }, '❚❚') : debug.state === 'running' ? h('span', { class: 'badge running' }, '▶') : null],
  ];
  for (const [id, label, badge] of tabs) {
    tabsEl.append(h('div', { class: `panel-tab ${id === current ? 'active' : ''}`, onclick: () => show(id) }, label, badge));
  }
}

export function show(id) {
  current = id;
  for (const [k, el] of Object.entries(bodies)) el.style.display = k === id ? '' : 'none';
  renderTabs();
}

/** Body element of a panel tab (the debugger renders into 'debug'). */
export function panelBody(id) {
  return bodies[id];
}

function clearCurrent() {
  if (current === 'debug') return;
  if (current === 'problems') {
    state.diagnostics = [];
    applyMarkers();
    renderProblems();
  } else clear(bodies[current]);
}

// ------------------------------------------------------------------------------------------
// output
// ------------------------------------------------------------------------------------------

// The IDE writes its own log lines in the current language: the words are matched in German and
// in the translation ('Fertig' must start the translated line "Fertig in … s").
const esc = (s) => s.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');
const anyOf = (...keys) => [...new Set(keys.flatMap((k) => [k, tr(k)]))].map(esc).join('|');
const RE_ERROR = new RegExp(`\\b(error|fatal error)\\b|undefined reference|${anyOf(trMark('Fehler'), trMark('fehlgeschlagen'))}`, 'i');
const RE_WARN = new RegExp(`\\bwarning\\b|${anyOf(trMark('Warnung'))}`, 'i');
const RE_OK = new RegExp(`^(${anyOf(trMark('Fertig'))})|✓`);

function lineClass(line) {
  if (RE_ERROR.test(line)) return 'l-error';
  if (RE_WARN.test(line)) return 'l-warn';
  if (RE_OK.test(line)) return 'l-ok';
  if (/^(==|\[|>)/.test(line)) return 'l-step';
  if (/^\s+(at|note:)/.test(line)) return 'l-dim';
  return '';
}

const pending = { output: '', emulator: '' };

function appendLog(which, text) {
  const el = bodies[which];
  const atBottom = el.scrollTop + el.clientHeight >= el.scrollHeight - 30;
  const parts = (pending[which] + text.replace(/\r\n/g, '\n')).split('\n');
  pending[which] = parts.pop();
  const frag = document.createDocumentFragment();
  for (const line of parts) frag.append(renderLine(line));
  el.append(frag);
  if (pending[which]) {
    // show incomplete lines too, they are replaced when the line completes
    let tail = el.querySelector('.l-tail');
    if (!tail) {
      tail = h('div', { class: 'l-tail' });
      el.append(tail);
    } else el.append(tail);
    tail.textContent = pending[which];
  } else {
    const tail = el.querySelector('.l-tail');
    if (tail) tail.remove();
  }
  while (el.childElementCount > MAX_LINES) el.firstElementChild.remove();
  if (atBottom) el.scrollTop = el.scrollHeight;
}

function renderLine(line) {
  const cls = lineClass(line);
  const m = /^(.*?\.(?:c|h|s|S|cpp)):(\d+)(?::(\d+))?:/.exec(line);
  if (m) {
    const link = h('a', { class: 'file-link', onclick: () => gotoFile(m[1], Number(m[2]), Number(m[3] || 1)) }, m[0]);
    return h('div', { class: cls }, link, line.slice(m[0].length));
  }
  return h('div', { class: cls }, line || ' ');
}

export function log(text) {
  const tail = bodies.output.querySelector('.l-tail');
  if (tail) tail.remove();
  appendLog('output', text);
}

export function emuLog(text) {
  const tail = bodies.emulator.querySelector('.l-tail');
  if (tail) tail.remove();
  appendLog('emulator', text);
}

export function clearOutput() {
  clear(bodies.output);
  pending.output = '';
}

// ------------------------------------------------------------------------------------------
// problems
// ------------------------------------------------------------------------------------------

function gotoFile(file, line, column) {
  if (!state.project) return;
  const isAbs = /^([A-Za-z]:[\\/]|\/)/.test(file);
  const rel = isAbs ? relPath(file) : file.replace(/\\/g, '/');
  if (rel) openFile(rel, { line, column });
  else openFile({ abs: file }, { line, column });
}

export function renderProblems() {
  const el = bodies.problems;
  clear(el);
  renderTabs();
  if (!state.diagnostics.length) {
    el.append(h('div', { class: 'muted pad' }, tr('Keine Probleme gefunden.')));
    return;
  }
  const sorted = [...state.diagnostics].sort((a, b) => (a.severity === b.severity ? 0 : a.severity === 'error' ? -1 : b.severity === 'error' ? 1 : 0));
  for (const d of sorted) {
    const where = d.file ? `${relPath(d.file) || d.file}:${d.line}` : '';
    el.append(
      h('div', { class: `problem ${d.severity}`, onclick: () => d.file && gotoFile(d.file, d.line, d.column) },
        icon(d.severity === 'error' ? 'x' : d.severity === 'warning' ? 'warn' : 'check', 14),
        h('span', { class: 'problem-msg' }, d.message),
        h('span', { class: 'problem-loc' }, where)),
    );
  }
}

export function setDiagnostics(list) {
  state.diagnostics = list;
  applyMarkers();
  renderProblems();
}

export function addDiagnostics(list) {
  state.diagnostics = state.diagnostics.concat(list);
  applyMarkers();
  renderProblems();
}
