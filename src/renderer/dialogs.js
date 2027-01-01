// Modal dialogs and toast notifications.
import { h, clear } from './dom.js';
import { api, errorMessage } from './api.js';
import { tr } from './i18n.js';

/**
 * Show a modal. `buttons`: [{ label, value, primary, danger }]. Resolves with the clicked value
 * (or null on Escape / backdrop). `onMount(el)` may wire up form fields.
 */
export function modal({ title, body, buttons = [{ label: tr('OK'), value: true, primary: true }], width = 480, onMount }) {
  return new Promise((resolve) => {
    const root = document.getElementById('modal-root');
    let done = false;
    const close = (value) => {
      if (done) return;
      done = true;
      document.removeEventListener('keydown', onKey, true);
      backdrop.remove();
      resolve(value);
    };
    const onKey = (e) => {
      if (e.key === 'Escape') {
        e.stopPropagation();
        close(null);
      } else if (e.key === 'Enter' && e.target.tagName !== 'TEXTAREA') {
        const primary = buttons.find((b) => b.primary);
        if (primary) {
          e.preventDefault();
          close(typeof primary.value === 'function' ? primary.value() : primary.value);
        }
      }
    };
    const dialog = h(
      'div',
      { class: 'modal', style: { width: width + 'px' }, role: 'dialog' },
      h('div', { class: 'modal-title' }, title),
      h('div', { class: 'modal-body' }, body),
      h(
        'div',
        { class: 'modal-buttons' },
        buttons.map((b) =>
          h(
            'button',
            { class: `btn ${b.primary ? 'primary' : ''} ${b.danger ? 'danger' : ''}`, onclick: () => close(typeof b.value === 'function' ? b.value() : b.value) },
            b.label,
          ),
        ),
      ),
    );
    const backdrop = h('div', { class: 'modal-backdrop', onmousedown: (e) => e.target === backdrop && close(null) }, dialog);
    root.append(backdrop);
    document.addEventListener('keydown', onKey, true);
    if (onMount) onMount(dialog, close);
    // focus the first text field, never a checkbox: Enter would press the main button right away
    const first = dialog.querySelector('input:not([type=checkbox]):not([type=radio]), select, textarea');
    if (first) setTimeout(() => first.focus(), 0);
  });
}

export async function prompt(title, label, value = '') {
  const input = h('input', { class: 'ui-input', type: 'text', value });
  setTimeout(() => input.select(), 0);
  return modal({
    title,
    body: h('label', { class: 'field' }, h('span', null, label), input),
    buttons: [
      { label: tr('Abbrechen'), value: null },
      { label: tr('OK'), value: () => input.value.trim() || null, primary: true },
    ],
  });
}

export function confirm(title, message, okLabel = tr('OK'), danger = false) {
  return modal({
    title,
    body: h('p', null, message),
    buttons: [
      { label: tr('Abbrechen'), value: false },
      { label: okLabel, value: true, primary: !danger, danger },
    ],
  });
}

export function alertError(title, err) {
  return modal({ title, body: h('pre', { class: 'error-text' }, errorMessage(err)) });
}

export function toast(message, kind = 'info', ms = 3500) {
  const root = document.getElementById('toasts');
  const el = h('div', { class: `toast ${kind}` }, message);
  root.append(el);
  setTimeout(() => {
    el.classList.add('hide');
    setTimeout(() => el.remove(), 300);
  }, ms);
}

const SDK_LABEL = { psyq: 'PSYQ', psn00bsdk: 'PSn00bSDK' };

/**
 * "Neues Projekt" dialog: template list on the left, screenshot and description of the
 * selected example on the right. Resolves with the created project or null.
 */
export async function newProjectDialog() {
  const templates = await api('project:templates');
  const settings = await api('settings:get');
  let chosen = templates[0] ? templates[0].id : null;
  // SDK for templates that build with both; remembered across templates and dialogs
  let sdkChoice = settings.lastProjectSdk || 'psyq';
  const sdksOf = (t) => (t.sdks && t.sdks.length ? t.sdks : [t.sdk || 'psyq']);
  const sdkFor = (t) => (sdksOf(t).includes(sdkChoice) ? sdkChoice : sdksOf(t)[0]);
  const name = h('input', { class: 'ui-input', type: 'text', value: tr('Mein Spiel') });
  const location = h('input', { class: 'ui-input', type: 'text', value: settings.lastProjectParent || '' , placeholder: tr('Ordner wählen …') });
  const browse = h('button', {
    class: 'btn',
    onclick: async () => {
      const dir = await api('dialog:pickFolder', tr('Speicherort für das Projekt'));
      if (dir) location.value = dir;
    },
  }, tr('Durchsuchen …'));

  let closeDialog = null;
  const list = h('div', { class: 'tpl-list', role: 'listbox', tabindex: '0', 'aria-label': tr('Vorlagen') });
  const detail = h('div', { class: 'tpl-detail' });
  const select = (id, focus) => {
    chosen = id;
    for (const el of list.querySelectorAll('.tpl-item')) el.classList.toggle('selected', el.dataset.id === id);
    const item = list.querySelector(`.tpl-item[data-id="${id}"]`);
    if (item && focus) item.scrollIntoView({ block: 'nearest' });
    renderDetail();
  };
  const renderDetail = () => {
    clear(detail);
    const t = templates.find((x) => x.id === chosen);
    if (!t) return;
    detail.append(
      t.preview
        ? h('img', { class: 'tpl-preview', src: t.preview, alt: tr('Bildschirmfoto: {name}', { name: t.name }) })
        : h('div', { class: 'tpl-preview empty' }, tr('Keine Vorschau')),
      h('div', { class: 'tpl-title' }, t.name),
      h('div', { class: 'tpl-desc' }, t.description),
      h('div', { class: 'tpl-meta' },
        sdksOf(t).length > 1
          ? h('label', { class: 'tpl-sdk-pick' }, 'SDK',
            h('select', {
              class: 'ui-input',
              'aria-label': tr('SDK für das neue Projekt'),
              onchange: (e) => { sdkChoice = e.target.value; },
            }, sdksOf(t).map((s) => h('option', { value: s, selected: s === sdkFor(t) }, SDK_LABEL[s] || s))))
          : h('span', { class: 'tpl-sdk' }, SDK_LABEL[t.sdk] || t.sdk),
        t.modules && t.modules.length ? h('span', null, 'ps1lib: ' + t.modules.join(', ')) : null),
    );
  };
  for (const t of templates) {
    list.append(
      h('div', {
        class: 'tpl-item',
        role: 'option',
        'data-id': t.id,
        onclick: () => select(t.id),
        ondblclick: () => { select(t.id); if (closeDialog) closeDialog(true); },
      },
      h('div', { class: 'tpl-item-name' }, t.name),
      h('div', { class: 'tpl-item-sdk' }, sdksOf(t).map((s) => SDK_LABEL[s] || s).join(' · '))),
    );
  }
  // arrow keys move through the list
  list.addEventListener('keydown', (e) => {
    if (e.key !== 'ArrowDown' && e.key !== 'ArrowUp') return;
    e.preventDefault();
    const i = templates.findIndex((t) => t.id === chosen) + (e.key === 'ArrowDown' ? 1 : -1);
    if (templates[i]) select(templates[i].id, true);
  });
  select(chosen);
  const error = h('div', { class: 'form-error' });

  for (;;) {
    const ok = await modal({
      title: tr('Neues Projekt'),
      width: 860,
      body: h(
        'div',
        { class: 'form' },
        h('div', { class: 'grid2' },
          h('label', { class: 'field' }, h('span', null, tr('Name')), name),
          h('label', { class: 'field' }, h('span', null, tr('Speicherort')), h('div', { class: 'row' }, location, browse))),
        h('div', { class: 'field' }, h('span', null, tr('Vorlage')), h('div', { class: 'tpl-picker' }, list, detail)),
        error,
      ),
      buttons: [
        { label: tr('Abbrechen'), value: false },
        { label: tr('Projekt anlegen'), value: true, primary: true },
      ],
      onMount: (_el, close) => { closeDialog = close; },
    });
    if (!ok) return null;
    if (!name.value.trim() || !location.value.trim()) {
      error.textContent = tr('Bitte Name und Speicherort angeben.');
      continue;
    }
    try {
      const t = templates.find((x) => x.id === chosen);
      const sdk = t ? sdkFor(t) : undefined;
      const project = await api('project:create', { parentDir: location.value.trim(), name: name.value.trim(), template: chosen, sdk });
      await api('settings:set', 'lastProjectParent', location.value.trim());
      if (t && sdksOf(t).length > 1) await api('settings:set', 'lastProjectSdk', sdk);
      return project;
    } catch (err) {
      error.textContent = errorMessage(err);
    }
  }
}
