// Modal dialogs and toast notifications.
import { h, clear } from './dom.js';
import { api, errorMessage } from './api.js';

/**
 * Show a modal. `buttons`: [{ label, value, primary, danger }]. Resolves with the clicked value
 * (or null on Escape / backdrop). `onMount(el)` may wire up form fields.
 */
export function modal({ title, body, buttons = [{ label: 'OK', value: true, primary: true }], width = 480, onMount }) {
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
      { label: 'Abbrechen', value: null },
      { label: 'OK', value: () => input.value.trim() || null, primary: true },
    ],
  });
}

export function confirm(title, message, okLabel = 'OK', danger = false) {
  return modal({
    title,
    body: h('p', null, message),
    buttons: [
      { label: 'Abbrechen', value: false },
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

/** "Neues Projekt" dialog with template cards. Resolves with the created project or null. */
export async function newProjectDialog() {
  const templates = await api('project:templates');
  const settings = await api('settings:get');
  let chosen = templates[0] ? templates[0].id : null;
  const name = h('input', { class: 'ui-input', type: 'text', value: 'Mein Spiel' });
  const location = h('input', { class: 'ui-input', type: 'text', value: settings.lastProjectParent || '' , placeholder: 'Ordner wählen …' });
  const browse = h('button', {
    class: 'btn',
    onclick: async () => {
      const dir = await api('dialog:pickFolder', 'Speicherort für das Projekt');
      if (dir) location.value = dir;
    },
  }, 'Durchsuchen …');
  const cards = h('div', { class: 'template-cards' });
  const renderCards = () => {
    clear(cards);
    for (const t of templates) {
      cards.append(
        h(
          'div',
          { class: `template-card ${t.id === chosen ? 'selected' : ''}`, onclick: () => { chosen = t.id; renderCards(); } },
          h('div', { class: 'template-name' }, t.name),
          h('div', { class: 'template-desc' }, t.description),
          h('div', { class: 'template-sdk' }, t.sdk === 'psyq' ? 'PSYQ' : t.sdk),
        ),
      );
    }
    cards.append(
      h('div', { class: 'template-card disabled', title: 'Folgt in einer späteren Version' },
        h('div', { class: 'template-name' }, 'PSn00bSDK-Projekt'),
        h('div', { class: 'template-desc' }, 'Open-Source-SDK als Alternative zu PSYQ. Kommt in einer späteren Version.'),
        h('div', { class: 'template-sdk' }, 'bald')),
    );
  };
  renderCards();
  const error = h('div', { class: 'form-error' });

  for (;;) {
    const ok = await modal({
      title: 'Neues Projekt',
      width: 680,
      body: h(
        'div',
        { class: 'form' },
        h('label', { class: 'field' }, h('span', null, 'Name'), name),
        h('label', { class: 'field' }, h('span', null, 'Speicherort'), h('div', { class: 'row' }, location, browse)),
        h('div', { class: 'field' }, h('span', null, 'Vorlage'), cards),
        error,
      ),
      buttons: [
        { label: 'Abbrechen', value: false },
        { label: 'Projekt anlegen', value: true, primary: true },
      ],
    });
    if (!ok) return null;
    if (!name.value.trim() || !location.value.trim()) {
      error.textContent = 'Bitte Name und Speicherort angeben.';
      continue;
    }
    try {
      const project = await api('project:create', { parentDir: location.value.trim(), name: name.value.trim(), template: chosen });
      await api('settings:set', 'lastProjectParent', location.value.trim());
      return project;
    } catch (err) {
      error.textContent = errorMessage(err);
    }
  }
}
