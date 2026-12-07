// Welcome page: start actions, recent projects and toolchain summary.
import { h, icon, psLogo } from '../dom.js';
import { api, bus, state } from '../api.js';
import { openPage } from '../workbench.js';

export function openWelcome() {
  openPage('welcome', 'Willkommen', render, 'home');
}

function render(el) {
  const recentBox = h('div', { class: 'welcome-list' }, h('div', { class: 'muted' }, 'Lade …'));
  const toolBox = h('div', { class: 'welcome-tools' });
  el.append(
    h(
      'div',
      { class: 'welcome' },
      h(
        'div',
        { class: 'welcome-hero' },
        psLogo(),
        h('div', null, h('h1', null, 'PS1 IDE'), h('p', { class: 'muted' }, 'PlayStation-Spiele in C schreiben, bauen und im Emulator testen – alles an einem Ort.')),
      ),
      h(
        'div',
        { class: 'welcome-grid' },
        h(
          'section',
          null,
          h('h2', null, 'Start'),
          h('div', { class: 'welcome-actions' },
            h('button', { class: 'btn primary big', onclick: () => bus.emit('command', 'newProject') }, icon('plus'), 'Neues Projekt'),
            h('button', { class: 'btn big', onclick: () => bus.emit('command', 'openProject') }, icon('folder'), 'Projekt öffnen'),
            h('button', { class: 'btn big', onclick: () => bus.emit('command', 'openFolder') }, icon('files'), 'Ordner als Projekt öffnen'),
          ),
          h('h2', null, 'Zuletzt geöffnet'),
          recentBox,
        ),
        h(
          'section',
          null,
          h('h2', null, 'Toolchain'),
          toolBox,
          h('h2', null, 'Tastenkürzel'),
          h('table', { class: 'keys' },
            [['F5', 'Bauen & im Emulator starten'], ['F7', 'Nur bauen'], ['Strg+F5', 'EXE ohne CD-Image starten'], ['Umschalt+F5', 'Emulator beenden'], ['Strg+S', 'Speichern'], ['Strg+Leertaste', 'Autovervollständigung (PSYQ, Snippets, Assets)'], ['Strg+Umschalt+A', 'Assets'], ['Strg+Umschalt+J', 'Snippets'], ['Strg+J', 'Ausgabe ein/aus']]
              .map(([k, v]) => h('tr', null, h('td', null, h('kbd', null, k)), h('td', null, v)))),
        ),
      ),
    ),
  );

  api('project:recent').then((list) => {
    recentBox.textContent = '';
    if (!list.length) recentBox.append(h('div', { class: 'muted' }, 'Noch keine Projekte.'));
    for (const r of list) {
      recentBox.append(
        h('div', { class: `recent ${r.exists ? '' : 'missing'}`, onclick: () => r.exists && bus.emit('command', { name: 'openRecent', arg: r.file }), title: r.file },
          h('span', { class: 'recent-name' }, r.name),
          h('span', { class: 'recent-path' }, r.dir)),
      );
    }
  });

  const renderTools = () => {
    toolBox.textContent = '';
    if (!state.toolchain.length) {
      toolBox.append(h('div', { class: 'muted' }, 'Prüfe Toolchain …'));
      return;
    }
    const missing = state.toolchain.filter((c) => c.required && !c.found);
    for (const c of state.toolchain) {
      toolBox.append(
        h('div', { class: `tool-line ${c.found ? 'ok' : c.required ? 'bad' : 'opt'}` },
          icon(c.found ? 'check' : c.required ? 'x' : 'warn', 16),
          h('span', null, c.name),
          h('span', { class: 'muted' }, c.found ? (c.source === 'ide' ? 'von der IDE installiert' : c.source === 'custom' ? 'eigener Pfad' : 'im System gefunden') : c.required ? 'fehlt' : 'optional, fehlt')),
      );
    }
    toolBox.append(
      h('button', { class: `btn ${missing.length ? 'primary' : ''}`, onclick: () => bus.emit('command', 'view:toolchain') },
        missing.length ? `Toolchain einrichten (${missing.length} fehlen)` : 'Toolchain verwalten'),
    );
  };
  renderTools();
  const off = bus.on('toolchain', renderTools);
  return off;
}
