'use strict';
// Translations for the main process and the CLI (the renderer gets its catalog through preload.js).
//
// The German text in the code is the key: tr('Projekt öffnen') returns the text in the current
// language, or the German text itself if the catalog has no entry. Catalogs live in
// resources/i18n/<lang>/: ui.json (texts of the IDE), templates.json and snippets.json (names
// and descriptions, by id) and ps1lib.json (hover help, by function name). German has none.
//
//   tr('Datei {name} fehlt.', { name })       placeholders in braces
//   trn('{n} Fehler', '{n} Fehler', n)       singular / plural form, chosen by Intl.PluralRules
//                                             (same German forms: the plural gets its own key,
//                                             the text with PLURAL appended, see trn)
//   trMark('Bilder')                          only marks a text for the catalog (translated later)
const fs = require('fs');
const path = require('path');

const LANGUAGES = [
  { id: 'de', name: 'Deutsch' },
  { id: 'en', name: 'English' },
  { id: 'fr', name: 'Français' },
  { id: 'es', name: 'Español' },
  { id: 'ja', name: '日本語' },
];
const SOURCE = 'de';
const PARTS = ['ui', 'templates', 'snippets', 'ps1lib'];

let dir = path.join(__dirname, '..', '..', 'resources', 'i18n');
const cache = new Map();

function normalize(id) {
  const l = String(id || '').toLowerCase().slice(0, 2);
  return LANGUAGES.some((x) => x.id === l) ? l : null;
}

/** First supported language of a list of locales ('de-DE', 'fr', …); English if none fits. */
function systemLanguage(locales) {
  for (const l of locales || []) {
    const n = normalize(l);
    if (n) return n;
  }
  return 'en';
}

function defaultLocales() {
  try {
    return [Intl.DateTimeFormat().resolvedOptions().locale];
  } catch {
    return [];
  }
}

/** Language to use: PS1IDE_LANG beats the setting ('auto' or a language id), then the system. */
function resolve(setting, locales) {
  return normalize(process.env.PS1IDE_LANG) || (setting && setting !== 'auto' && normalize(setting)) || systemLanguage(locales || defaultLocales());
}

let lang = resolve(null);

function load(l) {
  if (!cache.has(l)) {
    const c = {};
    for (const part of PARTS) {
      try {
        c[part] = JSON.parse(fs.readFileSync(path.join(dir, l, part + '.json'), 'utf8'));
      } catch {
        c[part] = {};
      }
    }
    cache.set(l, c);
  }
  return cache.get(l);
}

function format(text, params) {
  if (!params) return text;
  return text.replace(/\{(\w+)\}/g, (m, k) => (Object.prototype.hasOwnProperty.call(params, k) ? String(params[k]) : m));
}

// Marks the plural key of a trn() whose two German forms are the same ('{n} Fehler'): other
// languages need two entries there ('{n} error' / '{n} errors'). It never shows up in the text.
const PLURAL = '\u0004';

function lookup(catalog, key) {
  const s = catalog && catalog[key];
  return typeof s === 'string' && s ? s : key;
}

function tr(key, params) {
  const text = lang === SOURCE ? key : lookup(load(lang).ui, key);
  return format(text.endsWith(PLURAL) ? text.slice(0, -PLURAL.length) : text, params);
}

function trn(one, other, n, params) {
  let single;
  try {
    single = new Intl.PluralRules(lang).select(n) === 'one';
  } catch {
    single = n === 1;
  }
  return tr(single ? one : one === other ? other + PLURAL : other, { n, ...params });
}

function trMark(key) {
  return key;
}

function setLanguage(l) {
  lang = normalize(l) || SOURCE;
  return lang;
}

function language() {
  return lang;
}

/** Folder of the catalogs (the packaged app keeps resources/ outside the archive). */
function setDir(d) {
  dir = d;
  cache.clear();
}

/** A part of the current language's catalog ({} for German). */
function catalog(part) {
  return lang === SOURCE ? {} : load(lang)[part] || {};
}

/** Template or snippet with name/label and description in the current language. */
function localize(part, id, obj, fields) {
  const entry = catalog(part)[id];
  if (!entry) return obj;
  const out = { ...obj };
  for (const f of fields) if (typeof entry[f] === 'string' && entry[f]) out[f] = entry[f];
  return out;
}

module.exports = { LANGUAGES, SOURCE, PARTS, PLURAL, tr, trn, trMark, resolve, systemLanguage, setLanguage, language, setDir, catalog, localize, format };
