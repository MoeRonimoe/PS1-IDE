// Self-update: look for a newer IDE version in the GitHub repository, show what changed and
// install it (the main process does the work, see src/main/updater.js).
import { h, clear, icon } from './dom.js';
import { api, onMain, bus, errorMessage } from './api.js';
import { modal, toast } from './dialogs.js';
import { tr, trn, lang } from './i18n.js';

/** Result of the last check if it found something newer (for the status bar), else null. */
export const updateInfo = { available: null };

const MODE_LABEL = {
  git: tr('Git-Arbeitskopie (git pull)'),
  archive: tr('Ordner ohne Git (lädt das ZIP von GitHub)'),
  packaged: tr('Installierte Version'),
};

const short = (sha) => (sha ? sha.slice(0, 7) : '–');

function fmtDate(iso) {
  if (!iso) return '';
  return new Date(iso).toLocaleString(lang, { day: '2-digit', month: '2-digit', year: 'numeric', hour: '2-digit', minute: '2-digit' });
}

function changes(res) {
  if (!res.behind) return tr('neuer Stand');
  return trn('{n} Änderung', '{n} Änderungen', res.behind);
}

function remember(res) {
  updateInfo.available = res && !res.upToDate ? res : null;
  bus.emit('update');
}

/** After start: say if the IDE was updated since the last start, then look quietly for news. */
export async function checkOnStart() {
  try {
    const st = await api('update:status');
    if (st.commit && (st.lastSeen !== st.commit || st.lastVersion !== st.version)) {
      if (st.lastSeen && st.lastSeen !== st.commit) {
        const range = { from: short(st.lastSeen), to: short(st.commit), version: st.version };
        toast(st.lastVersion && st.lastVersion !== st.version
          ? tr('PS1 IDE wurde auf Version {version} aktualisiert: {from} → {to}', range)
          : tr('PS1 IDE wurde aktualisiert: {from} → {to}', range), 'success', 8000);
      }
      api('update:setOptions', { lastSeen: st.commit, lastVersion: st.version });
    }
    if (!st.checkOnStart || st.mode === 'packaged') return;
    const res = await api('update:check');
    remember(res);
    if (!res.upToDate) toast(tr('Update verfügbar ({changes}) – unten in der Statusleiste anklicken.', { changes: changes(res) }), 'info', 8000);
  } catch {
    /* offline or GitHub not reachable: next start tries again */
  }
}

function renderResult(el, res) {
  clear(el);
  if (res.upToDate) {
    el.append(h('p', { class: 'update-ok' }, icon('check', 14), ' ', tr('Die IDE ist auf dem neuesten Stand.')));
    if (res.reason) el.append(h('p', { class: 'muted' }, res.reason));
    return;
  }
  const latest = { version: res.latest.version, commit: short(res.latest.commit), date: fmtDate(res.latest.date) };
  const headline = res.latest.version && res.latest.version !== res.current.version
    ? tr('Neu: Version {version} · {commit} vom {date}', latest)
    : tr('Neu: {commit} vom {date}', latest);
  el.append(h('p', null, h('b', null, headline), ` – ${changes(res)}`));
  if (!res.current.commit) {
    el.append(h('p', { class: 'muted' }, tr('Der installierte Stand ist unbekannt (z. B. aus einem ZIP entpackt). Das Update installiert den neuesten Stand.')));
  }
  if (res.commits.length) {
    el.append(
      h('ul', { class: 'update-commits' },
        res.commits.slice(0, 40).map((c) =>
          h('li', null, h('span', null, c.message), h('small', null, `${short(c.sha)} · ${fmtDate(c.date)}`)))),
    );
  }
  if (res.reason) el.append(h('p', { class: 'update-warn' }, icon('warn', 14), ' ', res.reason));
}

/** Dialog: installed version, check result with the list of changes, install button. */
export async function showUpdateDialog({ resolveDirty }) {
  let st;
  try {
    st = await api('update:status');
  } catch (err) {
    toast(errorMessage(err), 'error', 7000);
    return;
  }
  const result = h('div', { class: 'update-result' }, h('p', { class: 'muted' }, h('span', { class: 'spinner' }), ' ', tr('Suche nach Updates …')));
  const source = String(st.repo || '').replace(/^https:\/\/github\.com\//, '').replace(/\.git$/, '');
  const body = h('div', { class: 'update' },
    h('table', { class: 'kv' },
      h('tr', null, h('td', null, tr('Installiert')), h('td', null, st.date
        ? tr('Version {version} · {commit} vom {date}', { version: st.version, commit: short(st.commit), date: fmtDate(st.date) })
        : tr('Version {version} · {commit}', { version: st.version, commit: short(st.commit) }))),
      h('tr', null, h('td', null, tr('Quelle')), h('td', null, tr('{source} · Zweig {branch}', { source: source || '–', branch: st.branch }))),
      h('tr', null, h('td', null, tr('Art')), h('td', null, MODE_LABEL[st.mode] || st.mode))),
    result,
    h('label', { class: 'check' },
      h('input', { type: 'checkbox', checked: st.checkOnStart, onchange: (e) => api('update:setOptions', { checkOnStart: e.target.checked }) }),
      h('span', null, tr('Beim Start automatisch nach Updates suchen'))));

  let installBtn = null;
  const closed = modal({
    title: tr('Updates'),
    body,
    width: 600,
    buttons: [
      { label: tr('Schließen'), value: null },
      { label: tr('Aktualisieren & neu starten'), value: 'install', primary: true },
    ],
    onMount: (dlg) => {
      installBtn = dlg.querySelector('.modal-buttons .btn.primary');
      installBtn.disabled = true;
    },
  });

  let res = null;
  try {
    res = await api('update:check');
    remember(res);
    renderResult(result, res);
    if (installBtn) installBtn.disabled = !res.canInstall;
  } catch (err) {
    clear(result);
    result.append(h('p', { class: 'update-warn' }, icon('warn', 14), ' ', errorMessage(err)));
  }
  if ((await closed) !== 'install' || !res || !res.canInstall) return;
  await install(resolveDirty);
}

async function install(resolveDirty) {
  if (!(await resolveDirty(tr('Vor dem Update gibt es ungespeicherte Dateien:')))) return;
  const out = h('pre', { class: 'update-log' });
  let close = null;
  modal({
    title: tr('Update wird installiert'),
    body: h('div', null, h('p', null, tr('Bitte warten – die IDE startet danach von selbst neu.')), out),
    buttons: [],
    width: 560,
    onMount: (_dlg, c) => (close = c),
  });
  const off = onMain('update:log', (t) => {
    out.textContent += t;
    out.scrollTop = out.scrollHeight;
  });
  try {
    await api('update:install');
  } catch (err) {
    off();
    if (close) close(null);
    toast(tr('Update fehlgeschlagen: {message}', { message: errorMessage(err) }), 'error', 10000);
  }
}
