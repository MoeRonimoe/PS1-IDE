// Project settings page (edits ps1project.json through a form).
import { h, debounce } from '../dom.js';
import { api, bus, state, errorMessage } from '../api.js';
import { openPage, openFile } from '../workbench.js';

export function openSettingsPage() {
  openPage('settings', 'Projekteinstellungen', render, 'settings');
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

function render(el) {
  if (!state.project) {
    el.append(h('div', { class: 'page' }, h('p', null, 'Kein Projekt geöffnet.')));
    return;
  }
  const cfg = JSON.parse(JSON.stringify(state.project.config));
  const status = h('div', { class: 'muted' });
  const save = debounce(async () => {
    try {
      state.project = await api('project:save', cfg);
      bus.emit('projectUpdated');
      status.textContent = 'Gespeichert.';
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
      h('div', { class: 'page-head' }, h('h1', null, 'Projekteinstellungen'), h('div', { class: 'spacer' }),
        h('button', { class: 'btn', onclick: () => openFile('ps1project.json') }, 'ps1project.json bearbeiten')),
      h('div', { class: 'form wide' },
        h('h3', null, 'Allgemein'),
        h('div', { class: 'grid2' },
          field('Projektname', text(() => cfg.name, (v) => (cfg.name = v))),
          field('SDK', sel(cfg.sdk, [['psyq', 'PSYQ 4.7 (konvertiert)'], ['psn00bsdk', 'PSn00bSDK 0.24']], (v) => {
            if (sameList(cfg.libraries, SDK_LIBS[cfg.sdk]) && SDK_LIBS[v]) {
              cfg.libraries = SDK_LIBS[v].slice();
              libraries.value = cfg.libraries.join(', ');
            }
            cfg.sdk = v;
          }), 'Die Bibliotheken der SDKs unterscheiden sich: der Code muss beim Wechsel angepasst werden.')),
        h('h3', null, 'Compiler'),
        h('div', { class: 'grid2' },
          field('Quelldateien', list(cfg.sources, (v) => (cfg.sources = v)), 'Muster, durch Komma getrennt, z. B. src/**/*.c, levels/*.c'),
          field('Include-Ordner', list(cfg.includeDirs, (v) => (cfg.includeDirs = v)))),
        h('div', { class: 'grid2' },
          field('Defines', list(cfg.defines, (v) => (cfg.defines = v)), 'z. B. USECD, MAX_ENEMIES=8'),
          field('Warnungen', sel(cfg.compiler.warnings, [['default', 'Standard'], ['all', 'Alle (-Wall -Wextra)'], ['none', 'Keine']], (v) => (cfg.compiler.warnings = v)))),
        h('div', { class: 'grid2' },
          field('Optimierung Debug', sel(cfg.compiler.optimize.debug, [['-Og', '-Og (debugfreundlich)'], ['-O0', '-O0 (keine)'], ['-Os', '-Os (klein)'], ['-O2', '-O2 (schnell)']], (v) => (cfg.compiler.optimize.debug = v))),
          field('Optimierung Release', sel(cfg.compiler.optimize.release, [['-Os', '-Os (klein)'], ['-O2', '-O2 (schnell)'], ['-O3', '-O3']], (v) => (cfg.compiler.optimize.release = v)))),
        field('Zusätzliche Compiler-Flags', text(() => cfg.compiler.extraFlags, (v) => (cfg.compiler.extraFlags = v))),
        field('Bibliotheken', libraries, 'Ohne „lib“, z. B. gpu, gte, etc (PSYQ) oder psxgpu, psxgte, c (PSn00bSDK)'),
        h('h3', null, 'CD-Image'),
        h('div', { class: 'grid2' },
          field('EXE-Name auf der CD', text(() => cfg.disc.exe, (v) => (cfg.disc.exe = v.toUpperCase())), 'z. B. MAIN.EXE oder SLUS_123.45'),
          field('Volume-Name', text(() => cfg.disc.volume, (v) => (cfg.disc.volume = v.toUpperCase())))),
        h('div', { class: 'grid2' },
          field('Publisher', text(() => cfg.disc.publisher, (v) => (cfg.disc.publisher = v))),
          field('Lizenzdatei (optional)', text(() => cfg.disc.licenseFile, (v) => (cfg.disc.licenseFile = v)), 'LICENSEx.DAT für echte Hardware, relativ zum Projekt')),
        h('div', { class: 'grid2' },
          field('Anzahl CDs', sel(String(cfg.disc.count || 1), [['1', '1 CD'], ['2', '2 CDs'], ['3', '3 CDs'], ['4', '4 CDs']], (v) => (cfg.disc.count = Number(v))),
            'Bei mehreren CDs liegen EXE und alle Dateien ohne eigene Angabe auf jeder CD, die übrigen nur auf ihrer (Asset-Seite › Auf CD). Die Volume-Namen sind dann NAME_1, NAME_2 …; ps1lib disc_poll(DISC_VOLUME) erkennt daran die CD, im Emulator wechselt Build › CD wechseln.')),
        h('h3', null, 'Starten'),
        h('div', { class: 'grid2' },
          field('Standard beim Starten (F5)', sel(cfg.run.mode, [['iso', 'CD-Image (wie auf echter Hardware)'], ['exe', 'Nur EXE mit PCdrv (schneller)']], (v) => (cfg.run.mode = v)))),
        h('h3', null, 'VRAM'),
        h('div', { class: 'grid2' },
          field('Bildpuffer [x, y, Breite, Höhe]', text(() => (cfg.vram.framebuffer || []).join(', '), (v) => (cfg.vram.framebuffer = v.split(',').map((n) => Number(n.trim()) || 0))), 'Bereich, der für automatische Texturplatzierung gesperrt ist (Standard 0, 0, 320, 480 = zwei 320×240-Puffer).')),
        status,
      ),
    ),
  );
}
