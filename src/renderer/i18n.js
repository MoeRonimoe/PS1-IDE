// Translations in the renderer: same rules as src/main/i18n.js (the German text is the key).
// preload.js fetches the catalog of the current language from the main process before the page
// starts, so tr() works everywhere, also in constants at module level. A change of language
// reloads the window.
const data = (typeof window !== 'undefined' && window.ps1 && window.ps1.i18n) || { lang: 'de', languages: [], ui: {}, ps1lib: {} };

/** Current language ('de', 'en', 'fr', 'es', 'ja'). */
export const lang = data.lang || 'de';
/** All languages of the IDE: [{ id, name }]. */
export const languages = data.languages || [];

function format(text, params) {
  if (!params) return text;
  return text.replace(/\{(\w+)\}/g, (m, k) => (Object.prototype.hasOwnProperty.call(params, k) ? String(params[k]) : m));
}

// Plural key of a trn() with the same German forms, as in src/main/i18n.js.
const PLURAL = '\u0004';

export function tr(key, params) {
  const s = data.ui && data.ui[key];
  const text = typeof s === 'string' && s ? s : key;
  return format(text.endsWith(PLURAL) ? text.slice(0, -PLURAL.length) : text, params);
}

export function trn(one, other, n, params) {
  let single;
  try {
    single = new Intl.PluralRules(lang).select(n) === 'one';
  } catch {
    single = n === 1;
  }
  return tr(single ? one : one === other ? other + PLURAL : other, { n, ...params });
}

/** Marks a text for the catalog; translate it later with tr(). */
export const trMark = (key) => key;

/** Hover help of a ps1lib function in the current language (German text as fallback). */
export function ps1libDoc(name, german) {
  const s = data.ps1lib && data.ps1lib[name];
  return typeof s === 'string' && s ? s : german;
}

/** Numbers with the decimal separator of the language (1,5 / 1.5). */
export function num(value, digits) {
  return Number(value).toLocaleString(lang, { minimumFractionDigits: digits, maximumFractionDigits: digits });
}
