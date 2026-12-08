// Toolchain page: status of every external tool, one-click installs and custom paths.
import { h, icon, formatBytes } from '../dom.js';
import { api, bus, state, onMain, errorMessage } from '../api.js';
import { openPage } from '../workbench.js';
import { toast, modal } from '../dialogs.js';

const progress = new Map(); // id -> {phase, received, total, done}
const installing = new Set();

export async function refreshToolchain() {
  try {
    state.toolchain = await api('toolchain:status');
  } catch {
    state.toolchain = [];
  }
  bus.emit('toolchain', state.toolchain);
}

export function initToolchainEvents() {
  onMain('toolchain:progress', (p) => {
    progress.set(p.id, p);
    bus.emit('toolchainProgress', p);
  });
}

export async function install(id) {
  if (installing.has(id)) return;
  installing.add(id);
  bus.emit('toolchain', state.toolchain);
  try {
    const r = await api('toolchain:install', id);
    toast(`${state.toolchain.find((c) => c.id === id)?.name || id} installiert${r && r.installedFrom ? ` (${r.installedFrom})` : ''}`, 'success');
  } catch (err) {
    modal({
      title: 'Installation fehlgeschlagen',
      width: 620,
      body: h('pre', { class: 'error-text' }, errorMessage(err)),
    });
  } finally {
    installing.delete(id);
    progress.delete(id);
    await refreshToolchain();
  }
}

export async function installMissing({ includeOptional = true } = {}) {
  const todo = state.toolchain.filter((c) => !c.found && c.installable && (includeOptional || c.required));
  for (const c of todo) await install(c.id);
}

export function openToolchainPage() {
  openPage('toolchain', 'Toolchain', render, 'tools');
}

function sourceLabel(c) {
  if (!c.found) return c.error ? `Fehler: ${c.error}` : 'nicht gefunden';
  return { ide: 'von der IDE installiert', custom: 'eigener Pfad', system: 'im System gefunden' }[c.source] || '';
}

function progressText(p) {
  if (!p) return 'Starte …';
  if (p.phase === 'resolve') return p.message || 'Suche Version …';
  if (p.phase === 'download') return p.total ? `Download ${Math.floor((p.received / p.total) * 100)} % (${formatBytes(p.received)} / ${formatBytes(p.total)})` : `Download ${formatBytes(p.received)}`;
  if (p.phase === 'extract') return p.total > 1 ? `Entpacken ${Math.floor((p.done / p.total) * 100)} %` : 'Entpacken …';
  return 'Fertig';
}

async function installArchive(c) {
  installing.add(c.id);
  bus.emit('toolchain', state.toolchain);
  try {
    const r = await api('toolchain:installArchive', c.id);
    if (r) toast(`${c.name} installiert aus ${r.installedFrom}${r.verified ? '' : ' (unbekannte Version)'}`, 'success');
  } catch (err) {
    modal({ title: 'Installation fehlgeschlagen', body: h('pre', { class: 'error-text' }, errorMessage(err)) });
  } finally {
    installing.delete(c.id);
    progress.delete(c.id);
    await refreshToolchain();
  }
}

async function exportOffline() {
  try {
    const r = await api('toolchain:exportOffline');
    if (!r) return;
    modal({
      title: 'Offline-Paket gespeichert',
      body: h('div', null,
        h('p', null, `${r.components.length} Archive liegen jetzt in:`),
        h('pre', { class: 'code-box' }, r.dir),
        h('ul', null, r.components.map((c) => h('li', null, `${c.label} – ${formatBytes(c.size)}`))),
        h('p', { class: 'muted' }, 'Mit „Offline-Paket importieren“ lässt sich die Toolchain daraus auf jedem Rechner ohne Internet einrichten. Die Datei ps1ide-toolchain.json enthält die Prüfsummen.')),
    });
  } catch (err) {
    toast(errorMessage(err), 'error', 8000);
  }
}

async function importOffline() {
  for (const c of state.toolchain) if (c.installable) installing.add(c.id);
  bus.emit('toolchain', state.toolchain);
  try {
    const results = await api('toolchain:importOffline');
    if (!results) return;
    modal({
      title: 'Offline-Paket importiert',
      body: h('ul', null, results.map((r) => h('li', null, `${r.ok ? '✓' : '–'} ${r.name}: ${r.message}`))),
    });
  } catch (err) {
    toast(errorMessage(err), 'error', 8000);
  } finally {
    installing.clear();
    progress.clear();
    await refreshToolchain();
  }
}

function sourcesSection() {
  const mirrors = h('textarea', { class: 'ui-input mirrors', rows: 3, placeholder: 'https://mein-server.de/ps1ide/' });
  const status = h('span', { class: 'muted text-small' });
  api('toolchain:mirrors').then((list) => (mirrors.value = list.join('\n')));
  const save = async () => {
    const list = mirrors.value.split(/\s+/).map((x) => x.trim()).filter(Boolean);
    const stored = await api('toolchain:mirrors', list);
    mirrors.value = stored.join('\n');
    status.textContent = stored.length ? `${stored.length} Spiegel gespeichert.` : 'Keine eigenen Spiegel.';
  };
  const rows = [];
  for (const c of state.toolchain) {
    for (const s of c.sources || []) rows.push(h('tr', null, h('td', null, c.name), h('td', null, s.label), h('td', { class: 'mono' }, s.file), h('td', { class: 'mono', title: s.sha256 }, s.sha256 ? s.sha256.slice(0, 12) + '…' : '–')));
  }
  return h('details', { class: 'sources' },
    h('summary', null, 'Download-Quellen und Ausfallsicherheit'),
    h('p', { class: 'muted' },
      'Jedes Archiv ist über seine SHA-256-Prüfsumme festgelegt. Ist eine Quelle nicht erreichbar, versucht die IDE die nächste: weitere offizielle Quellen, dann deine eigenen Spiegel, dann den lokalen Download-Cache. ',
      'Für einen eigenen Spiegel reicht ein Webserver-Ordner mit den Archiven unter ihrem Dateinamen (z. B. aus einem Offline-Paket).'),
    h('table', { class: 'kv sources-table' }, h('tr', null, h('td', null, 'Komponente'), h('td', null, 'Quelle'), h('td', null, 'Datei'), h('td', null, 'SHA-256')), rows),
    h('label', { class: 'field' }, h('span', null, 'Eigene Download-Spiegel (eine Adresse pro Zeile)'), mirrors),
    h('div', { class: 'row' }, h('button', { class: 'btn small', onclick: save }, 'Spiegel speichern'), status));
}

function render(el) {
  const list = h('div', { class: 'tool-cards' });
  const top = h('div', { class: 'page-actions' });
  const sources = h('div');
  el.append(
    h('div', { class: 'page' },
      h('h1', null, 'Toolchain'),
      h('p', { class: 'muted' }, 'Alle Werkzeuge werden in einen eigenen Ordner der IDE installiert. An deinem System (PATH) wird nichts verändert. Bereits installierte Tools werden automatisch erkannt.'),
      top,
      list,
      sources),
  );
  let sourcesDrawn = false;

  const draw = () => {
    top.textContent = '';
    list.textContent = '';
    const missing = state.toolchain.filter((c) => !c.found && c.installable);
    if (missing.length) {
      top.append(h('button', { class: 'btn primary', disabled: installing.size > 0, onclick: () => installMissing() }, icon('plus'), `Alle fehlenden installieren (${missing.length})`));
    } else if (state.toolchain.length) {
      top.append(h('div', { class: 'ok-banner' }, icon('check'), 'Alles bereit. Du kannst Projekte bauen und starten.'));
    }
    top.append(h('button', { class: 'btn', onclick: () => refreshToolchain() }, icon('refresh'), 'Neu prüfen'));
    top.append(h('div', { class: 'spacer' }));
    top.append(h('button', { class: 'btn', disabled: installing.size > 0, title: 'Alle geladenen Archive mit Prüfsummen in einen Ordner sichern (z. B. USB-Stick)', onclick: exportOffline }, 'Offline-Paket exportieren'));
    top.append(h('button', { class: 'btn', disabled: installing.size > 0, title: 'Toolchain ohne Internet aus einem gesicherten Ordner installieren', onclick: importOffline }, 'Offline-Paket importieren'));
    if (!sourcesDrawn && state.toolchain.length) {
      sources.append(sourcesSection());
      sourcesDrawn = true;
    }

    for (const c of state.toolchain) {
      const busy = installing.has(c.id);
      const p = progress.get(c.id);
      const pct = p && p.phase === 'download' && p.total ? (p.received / p.total) * 100 : p && p.phase === 'extract' && p.total ? (p.done / p.total) * 100 : 0;
      list.append(
        h('div', { class: `tool-card ${c.found ? 'ok' : c.required ? 'bad' : 'opt'}` },
          h('div', { class: 'tool-head' },
            h('span', { class: 'tool-status' }, icon(c.found ? 'check' : c.required ? 'x' : 'warn', 20)),
            h('div', { class: 'tool-title' },
              h('div', null, h('strong', null, c.name), c.required ? h('span', { class: 'chip' }, 'benötigt') : h('span', { class: 'chip opt' }, 'optional')),
              h('div', { class: 'muted text-small' }, c.description)),
          ),
          h('div', { class: 'tool-info' },
            h('div', null, h('span', { class: 'label' }, 'Status'), sourceLabel(c)),
            c.version ? h('div', null, h('span', { class: 'label' }, 'Version'), c.version) : null,
            c.path ? h('div', { class: 'path', title: c.path }, h('span', { class: 'label' }, 'Pfad'), c.path) : null,
            c.installs ? h('div', null, h('span', { class: 'label' }, 'IDE-Version'), c.installs) : null,
            h('div', null, h('span', { class: 'label' }, 'Lizenz'), c.license || ''),
          ),
          busy ? h('div', { class: 'progress' }, h('div', { class: 'progress-bar', style: { width: pct + '%' } }), h('span', null, progressText(p))) : null,
          h('div', { class: 'tool-buttons' },
            c.installable ? h('button', { class: `btn ${!c.found ? 'primary' : ''}`, disabled: busy || installing.size > 0, onclick: () => install(c.id) }, c.found && c.source === 'ide' ? 'Neu installieren' : 'Installieren') : null,
            c.installable ? h('button', { class: 'btn', disabled: busy || installing.size > 0, title: 'Ein selbst heruntergeladenes ZIP-Archiv installieren', onclick: () => installArchive(c) }, 'Archiv wählen …') : null,
            h('button', { class: 'btn', disabled: busy, onclick: async () => { const r = await api('toolchain:browse', c.id); if (r) { toast(r.found ? `${c.name}: ${r.path}` : r.error && r.error !== 'Pfad ungültig' ? r.error : 'Dort wurde nichts gefunden.', r.found ? 'success' : 'warn', r.found ? 3500 : 7000); refreshToolchain(); } } }, 'Pfad wählen …'),
            c.source === 'custom' ? h('button', { class: 'btn', onclick: async () => { await api('toolchain:setPath', c.id, null); refreshToolchain(); } }, 'Zurücksetzen') : null,
            c.homepage && !c.found ? h('button', { class: 'btn', title: c.homepage, onclick: () => api('shell:openExternal', c.homepage) }, 'Download-Seite öffnen') : null,
          ),
        ),
      );
    }
  };
  draw();
  const off1 = bus.on('toolchain', draw);
  const off2 = bus.on('toolchainProgress', draw);
  return () => {
    off1();
    off2();
  };
}
