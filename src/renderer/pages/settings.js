// Settings page: IDE settings (language) and, with a project open, the project settings
// (edits ps1project.json through a form).
import { h, debounce } from '../dom.js';
import { api, bus, state, errorMessage } from '../api.js';
import { openPage, openFile, refreshPage } from '../workbench.js';
import { confirm } from '../dialogs.js';
import { tr, lang } from '../i18n.js';

export function openSettingsPage() {
  openPage('settings', tr('Einstellungen'), render, 'settings');
}

// default library lists (src/main/project.js); switching the SDK swaps an unchanged list
const SDK_LIBS = {
  psyq: ['api', 'c', 'c2', 'card', 'comb', 'ds', 'etc', 'gpu', 'gs', 'gte', 'gun', 'hmd', 'math', 'mcrd', 'mcx', 'pad', 'press', 'sio', 'snd', 'spu', 'tap', 'cd'],
  psn00bsdk: ['psxgpu', 'psxgte', 'psxspu', 'psxcd', 'psxpress', 'psxsio', 'psxetc', 'psxapi', 'smd', 'lzp', 'c'],
};
const sameList = (a, b) => Array.isArray(a) && Array.isArray(b) && a.length === b.length && a.every((x, i) => x === b[i]);

function field(label, control, hint) {
  return h('label', { class: 'field' }, h('span', null, label), control, hint ? h('small', { class: 'muted' }, hint) : null);
}

/** IDE settings: the language of the interface (a change reloads the window). */
function ideSection() {
  const select = h('select', { class: 'ui-input', 'aria-label': tr('Sprache'), disabled: true });
  const status = h('small', { class: 'muted' });
  api('i18n:languages').then((info) => {
    const options = [['auto', tr('Automatisch (Systemsprache)')], ...info.languages.map((l) => [l.id, l.name])];
    for (const [v, l] of options) select.append(h('option', { value: v, selected: v === info.setting }, l));
    select.disabled = false;
  });
  select.addEventListener('change', async () => {
    try {
      await api('settings:set', 'language', select.value);
      const info = await api('i18n:languages');
      if (info.current === lang) {
        status.textContent = tr('Gespeichert.');
        return;
      }
      const ok = await confirm(tr('Sprache'), tr('Die neue Sprache gilt, sobald die Oberfläche neu geladen ist. Jetzt neu laden?'), tr('Neu laden'));
      if (ok) bus.emit('command', 'reloadUi');
      else status.textContent = tr('Die Sprache wechselt beim nächsten Start.');
    } catch (err) {
      status.textContent = errorMessage(err);
    }
  });
  return h('div', { class: 'form wide' },
    h('h3', null, tr('IDE')),
    h('div', { class: 'grid2' },
      field(tr('Sprache'), select, tr('Menüs, Meldungen, Vorlagen, Snippets und die Hilfe zu ps1lib. Der Code der Vorlagen bleibt deutsch kommentiert.')),
      h('div', null)),
    status);
}

function render(el) {
  // the page follows the project: opened without one, it shows the project part once one is open
  const off = bus.on('project', () => refreshPage('settings'));
  if (!state.project) {
    el.append(h('div', { class: 'page' },
      h('div', { class: 'page-head' }, h('h1', null, tr('Einstellungen'))),
      ideSection(),
      h('p', { class: 'muted' }, tr('Die Projekteinstellungen erscheinen hier, sobald ein Projekt geöffnet ist.'))));
    return off;
  }
  const cfg = JSON.parse(JSON.stringify(state.project.config));
  const status = h('div', { class: 'muted' });
  const save = debounce(async () => {
    try {
      state.project = await api('project:save', cfg);
      bus.emit('projectUpdated');
      status.textContent = tr('Gespeichert.');
    } catch (err) {
      status.textContent = errorMessage(err);
    }
  }, 400);
  const text = (get, set, attrs = {}) => h('input', { class: 'ui-input', value: get() ?? '', ...attrs, oninput: (e) => { set(e.target.value); save(); } });
  const list = (arr, set) => h('input', { class: 'ui-input', value: (arr || []).join(', '), oninput: (e) => { set(e.target.value.split(',').map((s) => s.trim()).filter(Boolean)); save(); } });
  const sel = (value, options, set) => h('select', { class: 'ui-input', onchange: (e) => { set(e.target.value); save(); } }, options.map(([v, l]) => h('option', { value: v, selected: v === value }, l)));

  const libraries = list(cfg.libraries, (v) => (cfg.libraries = v));
  el.append(
    h('div', { class: 'page' },
      h('div', { class: 'page-head' }, h('h1', null, tr('Einstellungen')), h('div', { class: 'spacer' }),
        h('button', { class: 'btn', onclick: () => openFile('ps1project.json') }, tr('ps1project.json bearbeiten'))),
      ideSection(),
      h('div', { class: 'form wide' },
        h('h3', null, tr('Projekt: Allgemein')),
        h('div', { class: 'grid2' },
          field(tr('Projektname'), text(() => cfg.name, (v) => (cfg.name = v))),
          field(tr('SDK'), sel(cfg.sdk, [['psyq', tr('PSYQ 4.7 (konvertiert)')], ['psn00bsdk', 'PSn00bSDK 0.24']], (v) => {
            if (sameList(cfg.libraries, SDK_LIBS[cfg.sdk]) && SDK_LIBS[v]) {
              cfg.libraries = SDK_LIBS[v].slice();
              libraries.value = cfg.libraries.join(', ');
            }
            cfg.sdk = v;
          }), tr('Die Bibliotheken der SDKs unterscheiden sich: der Code muss beim Wechsel angepasst werden.'))),
        h('h3', null, tr('Compiler')),
        h('div', { class: 'grid2' },
          field(tr('Quelldateien'), list(cfg.sources, (v) => (cfg.sources = v)), tr('Muster, durch Komma getrennt, z. B. src/**/*.c, levels/*.c')),
          field(tr('Include-Ordner'), list(cfg.includeDirs, (v) => (cfg.includeDirs = v)))),
        h('div', { class: 'grid2' },
          field(tr('Defines'), list(cfg.defines, (v) => (cfg.defines = v)), tr('z. B. USECD, MAX_ENEMIES=8')),
          field(tr('Warnungen'), sel(cfg.compiler.warnings, [['default', tr('Standard')], ['all', tr('Alle (-Wall -Wextra)')], ['none', tr('Keine')]], (v) => (cfg.compiler.warnings = v)))),
        h('div', { class: 'grid2' },
          field(tr('Optimierung Debug'), sel(cfg.compiler.optimize.debug, [['-Og', tr('-Og (debugfreundlich)')], ['-O0', tr('-O0 (keine)')], ['-Os', tr('-Os (klein)')], ['-O2', tr('-O2 (schnell)')]], (v) => (cfg.compiler.optimize.debug = v))),
          field(tr('Optimierung Release'), sel(cfg.compiler.optimize.release, [['-Os', tr('-Os (klein)')], ['-O2', tr('-O2 (schnell)')], ['-O3', '-O3']], (v) => (cfg.compiler.optimize.release = v)))),
        field(tr('Zusätzliche Compiler-Flags'), text(() => cfg.compiler.extraFlags, (v) => (cfg.compiler.extraFlags = v))),
        field(tr('Bibliotheken'), libraries, tr('Ohne „lib“, z. B. gpu, gte, etc (PSYQ) oder psxgpu, psxgte, c (PSn00bSDK)')),
        h('h3', null, tr('CD-Image')),
        h('div', { class: 'grid2' },
          field(tr('EXE-Name auf der CD'), text(() => cfg.disc.exe, (v) => (cfg.disc.exe = v.toUpperCase())), tr('z. B. MAIN.EXE oder SLUS_123.45')),
          field(tr('Volume-Name'), text(() => cfg.disc.volume, (v) => (cfg.disc.volume = v.toUpperCase())))),
        h('div', { class: 'grid2' },
          field(tr('Publisher'), text(() => cfg.disc.publisher, (v) => (cfg.disc.publisher = v))),
          field(tr('Lizenzdatei (optional)'), text(() => cfg.disc.licenseFile, (v) => (cfg.disc.licenseFile = v)), tr('LICENSEx.DAT für echte Hardware, relativ zum Projekt'))),
        h('div', { class: 'grid2' },
          field(tr('Anzahl CDs'), sel(String(cfg.disc.count || 1), [['1', tr('1 CD')], ['2', tr('{n} CDs', { n: 2 })], ['3', tr('{n} CDs', { n: 3 })], ['4', tr('{n} CDs', { n: 4 })]], (v) => (cfg.disc.count = Number(v))),
            tr('Bei mehreren CDs liegen EXE und alle Dateien ohne eigene Angabe auf jeder CD, die übrigen nur auf ihrer (Asset-Seite › Auf CD). Die Volume-Namen sind dann NAME_1, NAME_2 …; ps1lib disc_poll(DISC_VOLUME) erkennt daran die CD, im Emulator wechselt Build › CD wechseln.'))),
        h('h3', null, tr('Starten')),
        h('div', { class: 'grid2' },
          field(tr('Standard beim Starten (F5)'), sel(cfg.run.mode, [['iso', tr('CD-Image (wie auf echter Hardware)')], ['exe', tr('Nur EXE mit PCdrv (schneller)')]], (v) => (cfg.run.mode = v)))),
        h('h3', null, tr('VRAM')),
        h('div', { class: 'grid2' },
          field(tr('Bildpuffer [x, y, Breite, Höhe]'), text(() => (cfg.vram.framebuffer || []).join(', '), (v) => (cfg.vram.framebuffer = v.split(',').map((n) => Number(n.trim()) || 0))), tr('Bereich, der für automatische Texturplatzierung gesperrt ist (Standard 0, 0, 320, 480 = zwei 320×240-Puffer).'))),
        status,
      ),
    ),
  );
  return off;
}
