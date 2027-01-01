// Welcome page: start actions, recent projects and toolchain summary.
import { h, icon, psLogo } from '../dom.js';
import { api, bus, state } from '../api.js';
import { openPage } from '../workbench.js';
import { tr, trn } from '../i18n.js';

export function openWelcome() {
  openPage('welcome', tr('Willkommen'), render, 'home');
}

function render(el) {
  const recentBox = h('div', { class: 'welcome-list' }, h('div', { class: 'muted' }, tr('Lade …')));
  const toolBox = h('div', { class: 'welcome-tools' });
  el.append(
    h(
      'div',
      { class: 'welcome' },
      h(
        'div',
        { class: 'welcome-hero' },
        psLogo(),
        h('div', null, h('h1', null, 'PS1 IDE'), h('p', { class: 'muted' }, tr('PlayStation-Spiele in C schreiben, bauen und im Emulator testen – alles an einem Ort.'))),
      ),
      h(
        'div',
        { class: 'welcome-grid' },
        h(
          'section',
          null,
          h('h2', null, tr('Start')),
          h('div', { class: 'welcome-actions' },
            h('button', { class: 'btn primary big', onclick: () => bus.emit('command', 'newProject') }, icon('plus'), tr('Neues Projekt')),
            h('button', { class: 'btn big', onclick: () => bus.emit('command', 'openProject') }, icon('folder'), tr('Projekt öffnen')),
            h('button', { class: 'btn big', onclick: () => bus.emit('command', 'openFolder') }, icon('files'), tr('Ordner als Projekt öffnen')),
          ),
          h('h2', null, tr('Zuletzt geöffnet')),
          recentBox,
        ),
        h(
          'section',
          null,
          h('h2', null, tr('Toolchain')),
          toolBox,
          h('h2', null, tr('Tastenkürzel')),
          h('table', { class: 'keys' },
            [[tr('F5'), tr('Bauen & im Emulator starten')], [tr('F7'), tr('Nur bauen')], [tr('Strg+F5'), tr('EXE ohne CD-Image starten')], [tr('Umschalt+F5'), tr('Emulator beenden')], [tr('Strg+S'), tr('Speichern')], [tr('Strg+Leertaste'), tr('Autovervollständigung (PSYQ, Snippets, Assets)')], [tr('Strg+Umschalt+A'), tr('Assets')], [tr('Strg+Umschalt+J'), tr('Snippets')], [tr('Strg+J'), tr('Ausgabe ein/aus')]]
              .map(([k, v]) => h('tr', null, h('td', null, h('kbd', null, k)), h('td', null, v)))),
        ),
      ),
    ),
  );

  api('project:recent').then((list) => {
    recentBox.textContent = '';
    if (!list.length) recentBox.append(h('div', { class: 'muted' }, tr('Noch keine Projekte.')));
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
      toolBox.append(h('div', { class: 'muted' }, tr('Prüfe Toolchain …')));
      return;
    }
    const missing = state.toolchain.filter((c) => c.required && !c.found);
    for (const c of state.toolchain) {
      toolBox.append(
        h('div', { class: `tool-line ${c.found ? 'ok' : c.required ? 'bad' : 'opt'}` },
          icon(c.found ? 'check' : c.required ? 'x' : 'warn', 16),
          h('span', null, c.name),
          h('span', { class: 'muted' }, c.found ? (c.source === 'ide' ? tr('von der IDE installiert') : c.source === 'custom' ? tr('eigener Pfad') : tr('im System gefunden')) : c.required ? tr('fehlt') : tr('optional, fehlt'))),
      );
    }
    toolBox.append(
      h('button', { class: `btn ${missing.length ? 'primary' : ''}`, onclick: () => bus.emit('command', 'view:toolchain') },
        missing.length ? trn('Toolchain einrichten ({n} fehlt)', 'Toolchain einrichten ({n} fehlen)', missing.length) : tr('Toolchain verwalten')),
    );
  };
  renderTools();
  const off = bus.on('toolchain', renderTools);
  return off;
}
