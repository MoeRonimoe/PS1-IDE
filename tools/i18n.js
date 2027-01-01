#!/usr/bin/env node
'use strict';
/*
 * Translation catalogs: collects the German texts from the code and compares them with
 * resources/i18n/<lang>/*.json.
 *
 *   node tools/i18n.js check [lang]          missing, stale and broken entries (all languages)
 *   node tools/i18n.js missing <lang> [part] missing entries as JSON with the German text, to translate
 *   node tools/i18n.js merge <lang> <part> <file.json>   adds translated entries to a catalog
 *
 * Parts: ui (tr/trn/trMark in src/), templates (template.json), snippets (resources/snippets),
 * ps1lib (hover help in src/renderer/ps1lib-docs.js). The German text is the key of ui.json;
 * templates.json / snippets.json / ps1lib.json are keyed by id or function name.
 */
const fs = require('fs');
const path = require('path');

const ROOT = path.join(__dirname, '..');
const I18N = path.join(ROOT, 'resources', 'i18n');
const { LANGUAGES, SOURCE, PARTS, PLURAL } = require('../src/main/i18n');
const LANGS = LANGUAGES.map((l) => l.id).filter((id) => id !== SOURCE);

function jsFiles(dir, out = []) {
  for (const e of fs.readdirSync(dir, { withFileTypes: true })) {
    const p = path.join(dir, e.name);
    if (e.isDirectory()) jsFiles(p, out);
    else if (/\.(js|mjs)$/.test(e.name) && e.name !== 'ps1lib-docs.js') out.push(p);
  }
  return out;
}

/** A JS string literal (without quotes) as its value; null for template literals with ${}. */
function unquote(q, body) {
  if (q === '`' && body.includes('${')) return null;
  let s = '';
  for (let i = 0; i < body.length; i++) {
    const c = body[i];
    if (c !== '\\') { s += c; continue; }
    const n = body[++i];
    if (n === 'n') s += '\n';
    else if (n === 't') s += '\t';
    else if (n === 'u') { s += String.fromCharCode(parseInt(body.substr(i + 1, 4), 16)); i += 4; }
    else if (n === 'x') { s += String.fromCharCode(parseInt(body.substr(i + 1, 2), 16)); i += 2; }
    else s += n;
  }
  return s;
}

const STR = String.raw`(['"\x60])((?:\\.|(?!\1)[^\\])*)\1`;

/** All keys used in src/ ({ key -> [file:line] }) and calls whose key is not a plain literal. */
function uiKeys() {
  const keys = new Map();
  const dynamic = [];
  const add = (k, where) => {
    if (!keys.has(k)) keys.set(k, []);
    keys.get(k).push(where);
  };
  for (const file of jsFiles(path.join(ROOT, 'src'))) {
    const src = fs.readFileSync(file, 'utf8');
    const rel = path.relative(ROOT, file).replace(/\\/g, '/');
    const line = (i) => `${rel}:${src.slice(0, i).split('\n').length}`;
    const call = /\b(tr|trn|trMark)\(\s*/g;
    let m;
    while ((m = call.exec(src))) {
      if (/(function|\.)\s*$/.test(src.slice(Math.max(0, m.index - 10), m.index))) continue;   // definition / method
      const count = m[1] === 'trn' ? 2 : 1;
      let pos = call.lastIndex;
      let first = null;
      for (let k = 0; k < count; k++) {
        const lit = new RegExp('^' + STR).exec(src.slice(pos));
        // a variable is fine (its texts carry trMark where they are defined); a template literal
        // with ${} or a text glued together with + can never be in the catalog
        if (!lit) break;
        const val = unquote(lit[1], lit[2]);
        if (val === null || /^\s*\+/.test(src.slice(pos + lit[0].length))) {
          dynamic.push(line(m.index));
          break;
        }
        // trn() with the same German forms: the plural has its own key (see PLURAL in src/main/i18n.js)
        add(k === 1 && val === first ? val + PLURAL : val, line(m.index));
        first = val;
        pos += lit[0].length;
        const comma = /^\s*,\s*/.exec(src.slice(pos));
        if (comma) pos += comma[0].length;
      }
    }
  }
  return { keys, dynamic };
}

function templates() {
  const out = {};
  const dir = path.join(ROOT, 'resources', 'templates');
  for (const d of fs.readdirSync(dir)) {
    const f = path.join(dir, d, 'template.json');
    if (!fs.existsSync(f)) continue;
    const j = JSON.parse(fs.readFileSync(f, 'utf8'));
    out[d] = { name: j.name, description: j.description };
  }
  return out;
}

function snippets() {
  const out = {};
  const dir = path.join(ROOT, 'resources', 'snippets');
  for (const f of fs.readdirSync(dir).filter((n) => n.endsWith('.json')).sort()) {
    for (const s of JSON.parse(fs.readFileSync(path.join(dir, f), 'utf8'))) {
      out[s.id] = { label: s.label, description: s.description, category: s.category };
    }
  }
  return out;
}

function ps1lib() {
  const src = fs.readFileSync(path.join(ROOT, 'src', 'renderer', 'ps1lib-docs.js'), 'utf8');
  const out = {};
  const re = /^\s*\['(\w+)',\s*(?:'(?:\\.|[^'\\])*',\s*){2}'((?:\\.|[^'\\])*)'/gm;
  let m;
  while ((m = re.exec(src))) out[m[1]] = unquote("'", m[2]);
  const psyq = src.slice(src.indexOf('const PSYQ_DOCS_DE = {'));
  const re2 = /^\s+(\w+): '((?:\\.|[^'\\])*)',?$/gm;
  while ((m = re2.exec(psyq))) out[m[1]] = unquote("'", m[2]);
  return out;

}

/** German source of a part: { key -> text } (ui: key = text; others: key = id, value = object). */
function source(part) {
  if (part === 'ui') return Object.fromEntries([...uiKeys().keys.keys()].map((k) => [k, k]));
  if (part === 'templates') return templates();
  if (part === 'snippets') return snippets();
  return ps1lib();
}

function readCatalog(lang, part) {
  const f = path.join(I18N, lang, part + '.json');
  return fs.existsSync(f) ? JSON.parse(fs.readFileSync(f, 'utf8')) : {};
}

function writeCatalog(lang, part, data) {
  fs.mkdirSync(path.join(I18N, lang), { recursive: true });
  const sorted = {};
  const order = Object.keys(source(part));
  for (const k of order) if (k in data) sorted[k] = data[k];
  for (const k of Object.keys(data)) if (!(k in sorted)) sorted[k] = data[k];
  fs.writeFileSync(path.join(I18N, lang, part + '.json'), JSON.stringify(sorted, null, 2) + '\n');
}

const placeholders = (s) => [...String(s).matchAll(/\{(\w+)\}/g)].map((m) => m[1]).sort().join(',');

/** Problems of one language: { missing: [key], stale: [key], broken: [msg] } per part. */
function check(lang) {
  const res = {};
  for (const part of PARTS) {
    const src = source(part);
    const cat = readCatalog(lang, part);
    const missing = [];
    const broken = [];
    for (const [k, v] of Object.entries(src)) {
      const c = cat[k];
      if (part === 'ui' || part === 'ps1lib') {
        if (typeof c !== 'string' || !c) missing.push(k);
        else if (placeholders(c) !== placeholders(part === 'ui' ? k : v)) broken.push(`${k}: Platzhalter {${placeholders(k)}} ≠ {${placeholders(c)}}`);
        else if (/\n$/.test(k) !== /\n$/.test(c)) broken.push(`${k}: Zeilenende fehlt oder ist zu viel`);
      } else {
        const fields = Object.keys(v).filter((f) => v[f]);
        if (!c || fields.some((f) => typeof c[f] !== 'string' || !c[f])) missing.push(k);
      }
    }
    const stale = Object.keys(cat).filter((k) => !(k in src));
    res[part] = { missing, stale, broken };
  }
  return res;
}

function main(argv) {
  const [cmd, a, b, c] = argv;
  if (cmd === 'check') {
    const { dynamic } = uiKeys();
    let bad = dynamic.length;
    if (dynamic.length) console.log(`Schlüssel, die kein fester Text sind:\n  ${dynamic.join('\n  ')}`);
    for (const lang of a ? [a] : LANGS) {
      const r = check(lang);
      for (const part of PARTS) {
        const { missing, stale, broken } = r[part];
        if (missing.length || stale.length || broken.length) console.log(`${lang}/${part}: ${missing.length} fehlen, ${stale.length} veraltet, ${broken.length} fehlerhaft`);
        for (const x of broken) console.log(`  ${x}`);
        bad += missing.length + stale.length + broken.length;
      }
    }
    if (!bad) console.log('Alle Kataloge vollständig.');
    return bad ? 1 : 0;
  }
  if (cmd === 'missing') {
    const src = source(b || 'ui');
    const miss = check(a)[b || 'ui'].missing;
    console.log(JSON.stringify(Object.fromEntries(miss.map((k) => [k, src[k]])), null, 2));
    return 0;
  }
  if (cmd === 'merge') {
    const add = JSON.parse(fs.readFileSync(c, 'utf8'));
    const cat = readCatalog(a, b);
    Object.assign(cat, add);
    const src = source(b);
    for (const k of Object.keys(cat)) if (!(k in src)) delete cat[k];
    writeCatalog(a, b, cat);
    console.log(`${a}/${b}: ${Object.keys(add).length} Einträge übernommen, ${Object.keys(cat).length} insgesamt`);
    return 0;
  }
  console.log('node tools/i18n.js check [lang] | missing <lang> [part] | merge <lang> <part> <file.json>');
  return 1;
}

if (require.main === module) process.exitCode = main(process.argv.slice(2));

module.exports = { uiKeys, source, check, readCatalog, LANGS, PARTS, placeholders };
