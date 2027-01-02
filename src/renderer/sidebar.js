// Sidebar views: file explorer, asset list and snippet catalogue.
import { h, clear, icon } from './dom.js';
import { api, bus, state, errorMessage, projectSnippets, projectSdk } from './api.js';
import { prompt, confirm, toast } from './dialogs.js';
import { openFile, isBinaryPath, renameOpenFile, closeFilesUnder, getEditor, insertSnippetAtCursor, activeTab, focusLastFile } from './workbench.js';
import { prepareSnippet, ensureModules, snippetModules } from './lang.js';
import { openAssetPage } from './pages/asset.js';
import { tr, trn } from './i18n.js';

let root = null;
let view = 'explorer';
const expanded = new Set(['src', 'assets', 'include']);
let contextMenu = null;

export function initSidebar(el) {
  root = el;
  document.addEventListener('mousedown', (e) => {
    if (contextMenu && !contextMenu.contains(e.target)) closeContextMenu();
  });
  bus.on('project', () => render());
  bus.on('filesChanged', () => refreshFiles());
  bus.on('assetsChanged', () => view === 'assets' && render());
}

export function showView(name) {
  view = name;
  bus.emit('sidebarView', name);
  render();
}

export function currentView() {
  return view;
}

export async function refreshFiles() {
  if (!state.project) {
    state.files = [];
  } else {
    try {
      state.files = await api('fs:tree');
    } catch {
      state.files = [];
    }
  }
  if (view === 'explorer') render();
}

function render() {
  if (!root) return;
  clear(root);
  if (view === 'explorer') renderExplorer();
  else if (view === 'assets') renderAssets();
  else if (view === 'snippets') renderSnippets();
}

function header(title, ...actions) {
  return h('div', { class: 'side-header' }, h('span', { class: 'side-title' }, title), h('div', { class: 'side-actions' }, actions));
}

function iconButton(name, title, onclick) {
  return h('button', { class: 'icon-btn', title, onclick }, icon(name, 16));
}

function noProject() {
  return h('div', { class: 'side-empty' }, tr('Kein Projekt geöffnet.'), h('br'), h('button', { class: 'btn small', onclick: () => bus.emit('command', 'newProject') }, tr('Neues Projekt')));
}

// ------------------------------------------------------------------------------------------
// explorer
// ------------------------------------------------------------------------------------------

function buildTree(files) {
  const rootNode = { name: '', path: '', dirs: new Map(), files: [] };
  for (const f of files) {
    const parts = f.split('/');
    let node = rootNode;
    for (let i = 0; i < parts.length - 1; i++) {
      const p = parts.slice(0, i + 1).join('/');
      if (!node.dirs.has(parts[i])) node.dirs.set(parts[i], { name: parts[i], path: p, dirs: new Map(), files: [] });
      node = node.dirs.get(parts[i]);
    }
    node.files.push({ name: parts[parts.length - 1], path: f });
  }
  return rootNode;
}

function fileIcon(name) {
  if (/\.(png|jpe?g|bmp|tim)$/i.test(name)) return 'image';
  if (/\.(wav|mp3|ogg|flac|vag)$/i.test(name)) return 'sound';
  if (/\.xa$/i.test(name)) return 'music';
  if (/\.(sf2|sbk)$/i.test(name)) return 'keys';
  if (/\.(mid|midi|sng)$/i.test(name)) return 'notes';
  if (/\.(mp4|avi|mkv|mov|webm|str)$/i.test(name)) return 'video';
  if (/\.(c|h|s)$/i.test(name)) return 'code';
  return 'file';
}

function renderExplorer() {
  root.append(
    header(
      state.project ? state.project.name : tr('Explorer'),
      state.project && iconButton('plus', tr('Neue Datei'), () => newFile('')),
      state.project && iconButton('folder', tr('Neuer Ordner'), () => newFolder('')),
      state.project && iconButton('refresh', tr('Aktualisieren'), () => refreshFiles()),
    ),
  );
  if (!state.project) {
    root.append(noProject());
    return;
  }
  const tree = buildTree(state.files);
  const list = h('div', { class: 'side-tree', oncontextmenu: (e) => { if (e.target === list) showContext(e, null); } });
  const activePath = activeTab() && activeTab().rel;
  const renderNode = (node, depth) => {
    const dirs = [...node.dirs.values()].sort((a, b) => a.name.localeCompare(b.name));
    for (const d of dirs) {
      const open = expanded.has(d.path);
      list.append(
        h(
          'div',
          {
            class: 'tree-item dir',
            style: { paddingLeft: 8 + depth * 14 + 'px' },
            onclick: () => {
              if (open) expanded.delete(d.path);
              else expanded.add(d.path);
              render();
            },
            oncontextmenu: (e) => showContext(e, { path: d.path, dir: true }),
          },
          h('span', { class: `chev ${open ? 'open' : ''}` }, icon('chevron', 12)),
          icon('folder', 15),
          h('span', null, d.name),
        ),
      );
      if (open) renderNode(d, depth + 1);
    }
    for (const f of node.files.sort((a, b) => a.name.localeCompare(b.name))) {
      list.append(
        h(
          'div',
          {
            class: `tree-item file ${f.path === activePath ? 'selected' : ''}`,
            style: { paddingLeft: 22 + depth * 14 + 'px' },
            onclick: () => openPath(f.path),
            oncontextmenu: (e) => showContext(e, { path: f.path, dir: false }),
            title: f.path,
          },
          icon(fileIcon(f.name), 15),
          h('span', null, f.name),
        ),
      );
    }
  };
  renderNode(tree, 0);
  root.append(list);
}

async function openPath(rel) {
  if (isBinaryPath(rel)) {
    const asset = state.project.config.assets.find((a) => a.source === rel);
    if (asset) return openAssetPage(asset.id);
    const ok = await confirm(tr('Binärdatei'), tr('{path} ist keine Textdatei. Als Asset ins Projekt aufnehmen (wird beim Bauen konvertiert)?', { path: rel }), tr('Als Asset hinzufügen'));
    if (ok) await importAssets([state.project.dir.replace(/\\/g, '/') + '/' + rel]);
    return;
  }
  openFile(rel);
}

function closeContextMenu() {
  if (contextMenu) contextMenu.remove();
  contextMenu = null;
}

function showContext(e, target) {
  e.preventDefault();
  e.stopPropagation();
  closeContextMenu();
  const dir = target ? (target.dir ? target.path : target.path.split('/').slice(0, -1).join('/')) : '';
  const items = [
    [tr('Neue Datei …'), () => newFile(dir)],
    [tr('Neuer Ordner …'), () => newFolder(dir)],
  ];
  if (target) {
    items.push(null, [tr('Umbenennen …'), () => renameEntry(target)], [tr('Löschen'), () => deleteEntry(target)]);
    if (!target.dir && isBinaryPath(target.path)) items.push(null, [tr('Als Asset hinzufügen'), () => importAssets([state.project.dir.replace(/\\/g, '/') + '/' + target.path])]);
  }
  items.push(null, [tr('Im Explorer zeigen'), () => api('fs:reveal', target ? target.path : '')]);
  contextMenu = h(
    'div',
    { class: 'context-menu', style: { left: e.clientX + 'px', top: e.clientY + 'px' } },
    items.map((it) =>
      it ? h('div', { class: 'context-item', onclick: () => { closeContextMenu(); it[1](); } }, it[0]) : h('div', { class: 'context-sep' }),
    ),
  );
  document.body.append(contextMenu);
}

export async function newFile(dir = 'src') {
  const name = await prompt(tr('Neue Datei'), dir ? tr('Dateiname (in {dir}/)', { dir }) : tr('Dateiname'), (dir === '' ? 'src/' : '') + tr('neu.c'));
  if (!name) return;
  const rel = (dir ? dir + '/' : '') + name.replace(/\\/g, '/');
  try {
    await api('fs:create', rel, false);
    if (/\.h$/i.test(rel)) {
      const guard = rel.split('/').pop().replace(/[^A-Za-z0-9]/g, '_').toUpperCase();
      await api('fs:write', rel, `#ifndef ${guard}\n#define ${guard}\n\n\n\n#endif\n`);
    } else if (/\.c$/i.test(rel)) {
      await api('fs:write', rel, `#include <sys/types.h>\n#include <libgte.h>\n#include <libgpu.h>\n#include <libetc.h>\n\n`);
    }
    rel.split('/').slice(0, -1).forEach((_, i, arr) => expanded.add(arr.slice(0, i + 1).join('/')));
    await refreshFiles();
    openFile(rel);
  } catch (err) {
    toast(errorMessage(err), 'error');
  }
}

async function newFolder(dir) {
  const name = await prompt(tr('Neuer Ordner'), tr('Ordnername'), '');
  if (!name) return;
  const rel = (dir ? dir + '/' : '') + name;
  try {
    await api('fs:create', rel, true);
    expanded.add(rel);
    await refreshFiles();
  } catch (err) {
    toast(errorMessage(err), 'error');
  }
}

async function renameEntry(target) {
  const parts = target.path.split('/');
  const name = await prompt(tr('Umbenennen'), tr('Neuer Name'), parts[parts.length - 1]);
  if (!name || name === parts[parts.length - 1]) return;
  const to = [...parts.slice(0, -1), name].join('/');
  try {
    await api('fs:rename', target.path, to);
    renameOpenFile(target.path, to);
    await refreshFiles();
  } catch (err) {
    toast(errorMessage(err), 'error');
  }
}

async function deleteEntry(target) {
  const ok = await confirm(tr('Löschen'), tr('{path} in den Papierkorb verschieben?', { path: target.path }), tr('Löschen'), true);
  if (!ok) return;
  try {
    await api('fs:delete', target.path);
    closeFilesUnder(target.path);
    await refreshFiles();
  } catch (err) {
    toast(errorMessage(err), 'error');
  }
}

// ------------------------------------------------------------------------------------------
// assets
// ------------------------------------------------------------------------------------------

const TYPE_ICON = { tim: 'image', vag: 'sound', xa: 'music', sfont: 'keys', midi: 'notes', str: 'video', mesh: 'cube', level: 'cube', raw: 'data' };

export async function importAssets(files) {
  if (!state.project || !files.length) return;
  try {
    const r = await api('assets:import', files);
    state.project = r.project;
    bus.emit('projectUpdated');
    await refreshFiles();
    toast(trn('{n} Asset hinzugefügt', '{n} Assets hinzugefügt', r.added.length), 'success');
    showView('assets');
    if (r.added.length === 1) openAssetPage(r.added[0].id);
  } catch (err) {
    toast(errorMessage(err), 'error');
  }
}

function renderAssets() {
  root.append(
    header(
      tr('Assets'),
      state.project && iconButton('plus', tr('Dateien importieren'), async () => importAssets(await api('dialog:pickFiles', tr('Assets importieren'), 'assets'))),
      state.project && iconButton('refresh', tr('Alle konvertieren'), () => bus.emit('command', 'convertAssets')),
      state.project && iconButton('vram', tr('VRAM-Belegung'), () => bus.emit('command', 'view:vram')),
    ),
  );
  if (!state.project) {
    root.append(noProject());
    return;
  }
  const assets = state.project.config.assets;
  if (!assets.length) {
    root.append(
      h('div', { class: 'side-empty' },
        tr('Noch keine Assets.'), h('br'),
        tr('Ziehe Bilder, Sounds oder Videos ins Fenster oder klicke auf +.'), h('br'), h('br'),
        h('span', { class: 'muted' }, tr('PNG/JPG → TIM · WAV/MP3 → VAG oder XA · SF2 + MIDI → Musik · MP4 → STR'))),
    );
    return;
  }
  const groups = [['tim', tr('Bilder')], ['vag', tr('Soundeffekte')], ['xa', tr('Musik (XA)')], ['sfont', tr('Instrumente (SoundFont)')], ['midi', tr('Songs (MIDI)')], ['str', tr('Videos (STR)')], ['mesh', tr('3D-Modelle')], ['level', tr('Level')], ['raw', tr('Binärdateien')]];
  const list = h('div', { class: 'side-tree' });
  for (const [type, label] of groups) {
    const items = assets.filter((a) => a.type === type);
    if (!items.length) continue;
    list.append(h('div', { class: 'tree-group' }, label));
    for (const a of items) {
      list.append(
        h(
          'div',
          { class: 'tree-item file asset', style: { paddingLeft: '12px' }, onclick: () => openAssetPage(a.id), title: a.source },
          icon(TYPE_ICON[a.type], 15),
          h('span', { class: 'asset-name' }, a.id),
          h('span', { class: 'asset-flags' }, a.embed ? h('span', { class: 'chip', title: tr('In die EXE eingebettet') }, 'EXE') : null, a.disc || ['xa', 'str'].includes(a.type) ? h('span', { class: 'chip disc', title: tr('Auf der CD') }, 'CD') : null),
        ),
      );
    }
  }
  root.append(list);
  root.append(h('div', { class: 'side-footer' }, h('button', { class: 'btn small', onclick: () => bus.emit('command', 'showAssetsHeader') }, tr('assets.h anzeigen'))));
}

// ------------------------------------------------------------------------------------------
// snippets
// ------------------------------------------------------------------------------------------

let snippetFilter = '';

export async function insertSnippet(s) {
  if (!focusLastFile()) {
    toast(tr('Öffne zuerst eine Quelldatei (.c), um ein Snippet einzufügen.'), 'warn');
    return;
  }
  const modules = snippetModules(s);
  if (modules.length && !(await ensureModules(modules))) return;
  focusLastFile();
  const { body, edits, added } = prepareSnippet(getEditor().getModel(), s);
  insertSnippetAtCursor(body, edits);
  if (added.length) {
    const names = added.map((id) => (projectSnippets().find((x) => x.id === id) || {}).prefix || id);
    toast(tr('Grundlage mit eingefügt: {list} (globale Teile und Einrichtung)', { list: names.join(', ') }), 'info');
  }
}

function renderSnippets() {
  const search = h('input', {
    class: 'ui-input search',
    type: 'search',
    placeholder: tr('Snippets durchsuchen …'),
    value: snippetFilter,
    oninput: (e) => {
      snippetFilter = e.target.value;
      renderList();
    },
  });
  root.append(header(tr('Snippets')), h('div', { class: 'side-search' }, search));
  const list = h('div', { class: 'side-tree snippets' });
  root.append(list, h('div', { class: 'side-footer muted' }, tr('Klicken fügt an der Cursorposition ein. Im Editor auch per Präfix (z. B. {prefix}) + Tab.', { prefix: projectSdk() === 'psn00bsdk' ? 'pnsprite' : 'ps1menu' })));
  const renderList = () => {
    clear(list);
    const f = snippetFilter.toLowerCase();
    const cats = new Map();
    for (const s of projectSnippets()) {
      if (f && !`${s.label} ${s.description} ${s.prefix} ${s.category}`.toLowerCase().includes(f)) continue;
      if (!cats.has(s.category)) cats.set(s.category, []);
      cats.get(s.category).push(s);
    }
    for (const [cat, items] of cats) {
      list.append(h('div', { class: 'tree-group' }, cat));
      for (const s of items) {
        list.append(
          h(
            'div',
            { class: 'snippet-item', onclick: () => insertSnippet(s), title: s.body.join('\n').replace(/\$\{\d+:([^}]*)\}/g, '$1').replace(/\$\d/g, '') },
            h('div', { class: 'snippet-label' }, s.label, s.modules ? h('span', { class: 'chip' }, 'ps1lib') : null),
            h('div', { class: 'snippet-desc' }, s.description),
            h('div', { class: 'snippet-prefix' }, s.prefix),
          ),
        );
      }
    }
    if (!cats.size) list.append(h('div', { class: 'side-empty' }, tr('Keine Treffer.')));
  };
  renderList();
}
