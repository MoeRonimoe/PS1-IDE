// C language support: PSYQ/ps1lib completions, hover, signature help and smart snippet insertion.
import { monaco } from './workbench.js';
import { api, state, bus, errorMessage, projectSnippets } from './api.js';
import { confirm, toast } from './dialogs.js';
import { planSnippet, chainModules, expandPlaceholders } from './snippet-plan.js';
import { PS1LIB, PSYQ_DOCS } from './ps1lib-docs.js';
import { tr } from './i18n.js';

const LIB_HEADERS = {
  gfx: 'ps1lib/gfx.h', pad: 'ps1lib/pad.h', menu: 'ps1lib/menu.h', sound: 'ps1lib/sound.h',
  r3d: 'ps1lib/r3d.h', skel: 'ps1lib/skel.h', hud: 'ps1lib/hud.h', music: 'ps1lib/music.h', video: 'ps1lib/video.h', card: 'ps1lib/card.h',
  disc: 'ps1lib/disc.h', stage: 'ps1lib/stage.h', pano: 'ps1lib/pano.h', level: 'ps1lib/level.h',
};
// keep in sync with MODULE_DEPS in src/main/project.js
const MODULE_DEPS = { sdk: [], gfx: ['sdk'], pad: ['sdk'], menu: ['gfx', 'pad'], sound: ['sdk'], r3d: ['gfx'], skel: ['r3d', 'gfx'], hud: ['gfx'], music: ['sound', 'disc'], seq: ['sound'], video: ['gfx', 'pad', 'music'], card: ['sdk'], disc: ['sdk'], stage: ['r3d', 'disc'], pano: ['r3d'], level: ['r3d'] };

let index = { functions: [], macros: [], types: [] };
let byName = new Map();
let assetMacros = [];

function signature(f) {
  return `${f.ret} ${f.name}(${f.params || 'void'})`;
}

/** ps1lib functions (the library builds with both SDKs) */
function ps1libFunctions() {
  return PS1LIB;
}

function rebuildLookup() {
  byName = new Map();
  for (const f of [...index.functions, ...ps1libFunctions()]) byName.set(f.name, { kind: 'function', ...f });
  for (const m of index.macros) if (!byName.has(m.name)) byName.set(m.name, { kind: 'macro', ...m });
  for (const t of index.types) if (!byName.has(t.name)) byName.set(t.name, { kind: 'type', ...t });
}

export async function loadIndex() {
  try {
    index = await api('psyq:index');
  } catch {
    index = { functions: [], macros: [], types: [] };
  }
  state.psyq = index;
  rebuildLookup();
}

export async function loadAssetMacros() {
  assetMacros = [];
  if (!state.project) return;
  try {
    const header = await api('assets:header');
    if (!header) return;
    const re = /^#define\s+((?:ASSET|DISC|STR|STRFILE)_\w+)\s+(.*)$/gm;
    let m;
    while ((m = re.exec(header))) assetMacros.push({ name: m[1], value: m[2] });
  } catch {
    /* no header yet */
  }
}

// ------------------------------------------------------------------------------------------
// snippet insertion helpers
// ------------------------------------------------------------------------------------------

function escapeSnippet(text) {
  return text.replace(/\\/g, '\\\\').replace(/\$/g, '\\$').replace(/\}/g, '\\}');
}

function allModules(mods) {
  const out = new Set();
  const add = (m) => {
    if (out.has(m)) return;
    out.add(m);
    (MODULE_DEPS[m] || []).forEach(add);
  };
  (mods || []).forEach(add);
  return [...out];
}

/**
 * Work out what a snippet needs in `model`: missing #includes and globals go after the last
 * #include, globals of a snippet that builds on another one ("requires") after that one's globals
 * (missing base snippets come along); one-time setup code is wrapped in a static guard so the
 * snippet works where it is.
 */
export function prepareSnippet(model, snippet) {
  const plan = planSnippet(model.getValue(), snippet, projectSnippets(), LIB_HEADERS);
  const count = model.getLineCount();
  const edits = plan.inserts.map(({ after, text }) => {
    if (after >= count) {
      const col = model.getLineMaxColumn(count);
      return { range: new monaco.Range(count, col, count, col), text: '\n' + text };
    }
    return { range: new monaco.Range(after + 1, 1, after + 1, 1), text: text + (after ? '' : '\n') };
  });
  let body = snippet.body.join('\n');
  if (plan.setup) {
    const guard = `${snippet.id.replace(/[^A-Za-z0-9]/g, '_')}_ready`;
    const setup = escapeSnippet(plan.setup)
      .split('\n')
      .map((l) => '    ' + l)
      .join('\n');
    body = `static int ${guard} = 0;\nif (!${guard}) {   /* ${tr('einmalige Einrichtung - kann auch nach main()')} */\n${setup}\n    ${guard} = 1;\n}\n` + body;
  }
  if (snippet.setup && snippet.context === 'file') {
    body = `/* ${tr('Beim Start ausführen: {code}', { code: escapeSnippet(expandPlaceholders(snippet.setup)) })} */\n` + body;
  }
  return { body, edits, added: plan.added };
}

/** ps1lib modules a snippet needs, including those of the snippets it builds on. */
export function snippetModules(snippet) {
  return chainModules(snippet, projectSnippets());
}

/** Copy missing ps1lib modules into the project (asks first). */
export async function ensureModules(modules) {
  if (!state.project || !modules || !modules.length) return true;
  const need = allModules(modules).filter((m) => !state.files.includes(`src/ps1lib/${m}.c`));
  if (!need.length) return true;
  const ok = await confirm(
    tr('Modul hinzufügen'),
    tr('Dieses Snippet nutzt ps1lib ({modules}). Die Dateien werden nach src/ps1lib/ kopiert und automatisch mitgebaut.', { modules: need.join(', ') }),
    tr('Hinzufügen'),
  );
  if (!ok) return false;
  try {
    const added = await api('project:addModules', need);
    bus.emit('filesChanged');
    if (added.length) toast(tr('Hinzugefügt: {list}', { list: added.join(', ') }), 'success');
    return true;
  } catch (err) {
    toast(errorMessage(err), 'error');
    return false;
  }
}

// ------------------------------------------------------------------------------------------
// providers
// ------------------------------------------------------------------------------------------

export function registerLanguageFeatures() {
  monaco.editor.registerCommand('ps1.ensureModules', (_accessor, modules) => ensureModules(modules));

  for (const lang of ['c', 'cpp']) {
    monaco.languages.registerCompletionItemProvider(lang, {
      triggerCharacters: ['_'],
      provideCompletionItems(model, position) {
        const word = model.getWordUntilPosition(position);
        const range = new monaco.Range(position.lineNumber, word.startColumn, position.lineNumber, word.endColumn);
        const prefix = word.word.toLowerCase();
        const items = [];
        const K = monaco.languages.CompletionItemKind;

        for (const s of projectSnippets()) {
          const prep = prepareSnippet(model, s);
          items.push({
            label: { label: s.prefix, description: s.label },
            kind: K.Snippet,
            detail: `Snippet · ${s.category}`,
            documentation: { value: s.description + '\n\n```c\n' + expandPlaceholders(s.body.join('\n')) + '\n```' },
            insertText: prep.body,
            insertTextRules: monaco.languages.CompletionItemInsertTextRule.InsertAsSnippet,
            additionalTextEdits: prep.edits,
            range,
            sortText: '0' + s.prefix,
            command: snippetModules(s).length ? { id: 'ps1.ensureModules', title: tr('Module'), arguments: [snippetModules(s)] } : undefined,
          });
        }
        if (prefix.length < 1) return { suggestions: items };

        const add = (name, kind, detail, doc, insertText, isSnippet) => {
          if (!name.toLowerCase().startsWith(prefix) && !name.toLowerCase().includes(prefix)) return;
          items.push({
            label: name,
            kind,
            detail,
            documentation: doc ? { value: doc } : undefined,
            insertText: insertText || name,
            insertTextRules: isSnippet ? monaco.languages.CompletionItemInsertTextRule.InsertAsSnippet : undefined,
            range,
            sortText: (name.toLowerCase().startsWith(prefix) ? '1' : '2') + name,
          });
        };
        for (const f of [...ps1libFunctions(), ...index.functions]) {
          add(f.name, K.Function, `${signature(f)}  — ${f.header}`, f.doc || PSYQ_DOCS[f.name], `${f.name}($0)`, true);
        }
        for (const m of assetMacros) add(m.name, K.Constant, `${m.value}  — assets.h`, tr('Aus deinen Assets erzeugt (build/gen/assets.h).'));
        for (const m of index.macros) add(m.name, m.params ? K.Function : K.Constant, `#define ${m.name}${m.params || ''} ${m.value}  — ${m.header}`);
        for (const t of index.types) add(t.name, K.Struct, `typedef — ${t.header}`);
        for (const t of ['GfxTexture', 'Menu', 'MenuItem', 'SoundSample', 'XaTrack', 'VideoFile', 'CardSave', 'Mesh', 'Skeleton', 'Stage', 'StageMark', 'StageCamera', 'Pano']) add(t, K.Struct, 'ps1lib');
        return { suggestions: items.slice(0, 400) };
      },
    });

    monaco.languages.registerHoverProvider(lang, {
      provideHover(model, position) {
        const word = model.getWordAtPosition(position);
        if (!word) return null;
        const asset = assetMacros.find((m) => m.name === word.word);
        if (asset) return { contents: [{ value: `**${asset.name}** = \`${asset.value}\`` }, { value: tr('Aus deinen Assets erzeugt (build/gen/assets.h).') }] };
        const e = byName.get(word.word);
        if (!e) return null;
        const contents = [];
        if (e.kind === 'function') contents.push({ value: '```c\n' + signature(e) + '\n```' });
        else if (e.kind === 'macro') contents.push({ value: '```c\n#define ' + e.name + (e.params || '') + ' ' + e.value + '\n```' });
        else contents.push({ value: '```c\ntypedef ' + e.name + '\n```' });
        const doc = e.doc || PSYQ_DOCS[e.name];
        if (doc) contents.push({ value: doc });
        contents.push({ value: `_${e.header}_` });
        return { range: new monaco.Range(position.lineNumber, word.startColumn, position.lineNumber, word.endColumn), contents };
      },
    });

    monaco.languages.registerSignatureHelpProvider(lang, {
      signatureHelpTriggerCharacters: ['(', ','],
      signatureHelpRetriggerCharacters: [','],
      provideSignatureHelp(model, position) {
        const before = model.getValueInRange(new monaco.Range(Math.max(1, position.lineNumber - 5), 1, position.lineNumber, position.column));
        let depth = 0;
        let commas = 0;
        for (let i = before.length - 1; i >= 0; i--) {
          const c = before[i];
          if (c === ')') depth++;
          else if (c === '(') {
            if (depth === 0) {
              const m = /([A-Za-z_]\w*)\s*$/.exec(before.slice(0, i));
              const f = m && byName.get(m[1]);
              if (!f || f.kind !== 'function') return null;
              const params = (f.params || '').split(',').map((p) => p.trim()).filter((p) => p && p !== 'void');
              return {
                value: {
                  signatures: [{
                    label: signature(f),
                    documentation: f.doc || PSYQ_DOCS[f.name] || f.header,
                    parameters: params.map((p) => ({ label: p })),
                  }],
                  activeSignature: 0,
                  activeParameter: Math.min(commas, Math.max(0, params.length - 1)),
                },
                dispose() {},
              };
            }
            depth--;
          } else if (c === ',' && depth === 0) commas++;
          else if (c === ';' || c === '{' || c === '}') break;
        }
        return null;
      },
    });
  }
}
