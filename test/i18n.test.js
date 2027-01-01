'use strict';
// Translations: every text of the IDE in every language, with the same placeholders, and the
// rules of src/main/i18n.js (German text as key, fallback, plural forms, language choice).
const test = require('node:test');
const assert = require('node:assert');
const i18nTool = require('../tools/i18n');
const i18n = require('../src/main/i18n');

test('alle Texte sind feste Schlüssel', () => {
  const { keys, dynamic } = i18nTool.uiKeys();
  assert.deepStrictEqual(dynamic, [], 'tr() mit ${} oder + kann nicht im Katalog stehen');
  assert.ok(keys.size > 500, `nur ${keys.size} Texte gefunden`);
});

for (const lang of i18nTool.LANGS) {
  test(`Katalog ${lang} ist vollständig und passt zum Quelltext`, () => {
    const r = i18nTool.check(lang);
    for (const part of i18nTool.PARTS) {
      const { missing, stale, broken } = r[part];
      assert.deepStrictEqual(missing.slice(0, 5), [], `${lang}/${part}: ${missing.length} fehlen (node tools/i18n.js missing ${lang} ${part})`);
      assert.deepStrictEqual(stale.slice(0, 5), [], `${lang}/${part}: veraltet`);
      assert.deepStrictEqual(broken, [], `${lang}/${part}: fehlerhaft`);
    }
  });

  test(`Protokollzeilen in ${lang} werden im Ausgabe-Panel erkannt`, () => {
    // src/renderer/panel.js färbt Zeilen nach den übersetzten Wörtern ein
    const ui = i18nTool.readCatalog(lang, 'ui');
    assert.ok(ui['Fertig in {seconds} s → {path}'].startsWith(ui['Fertig']), 'Fertig-Zeile beginnt mit „Fertig“');
    // Fehler und Warnungen erkennt panel.js ohne Rücksicht auf Groß- und Kleinschreibung
    const has = (line, word) => line.toLowerCase().includes(word.toLowerCase());
    assert.ok(has(ui['Warnung: {message}'], ui['Warnung']), 'Warnung-Zeile enthält „Warnung“');
    for (const k of ['Build fehlgeschlagen', 'Build fehlgeschlagen: Fehler beim Kompilieren.', 'Build fehlgeschlagen: Linker-Fehler.']) {
      assert.ok(has(ui[k], ui['Fehler']) || has(ui[k], ui['fehlgeschlagen']), k);
    }
  });
}

test('tr: Übersetzung, Platzhalter und deutscher Text als Rückfall', () => {
  const before = i18n.language();
  try {
    i18n.setLanguage('en');
    assert.strictEqual(i18n.tr('Es ist kein Projekt geöffnet.'), i18n.catalog('ui')['Es ist kein Projekt geöffnet.']);
    assert.strictEqual(i18n.tr('Gibt es nicht {x}', { x: 1 }), 'Gibt es nicht 1');
    assert.match(i18n.trn('{n} Warnung', '{n} Warnungen', 1), /^1 /);
    assert.match(i18n.trn('{n} Warnung', '{n} Warnungen', 3), /^3 /);
    i18n.setLanguage('de');
    assert.strictEqual(i18n.trn('{n} Warnung', '{n} Warnungen', 1), '1 Warnung');
    assert.strictEqual(i18n.trn('{n} Warnung', '{n} Warnungen', 2), '2 Warnungen');
  } finally {
    i18n.setLanguage(before);
  }
});

test('trn: gleiche deutsche Formen bekommen für die Mehrzahl einen eigenen Schlüssel', () => {
  const before = i18n.language();
  try {
    i18n.setLanguage('de');
    assert.strictEqual(i18n.trn('{n} Fehler', '{n} Fehler', 3), '3 Fehler');
    assert.strictEqual(i18n.trn('{n} Unbekannt', '{n} Unbekannt', 3), '3 Unbekannt');
    for (const l of i18nTool.LANGS) {
      i18n.setLanguage(l);
      const one = i18n.trn('{n} Fehler', '{n} Fehler', 1);
      const many = i18n.trn('{n} Fehler', '{n} Fehler', 5);
      assert.ok(!one.includes(i18n.PLURAL) && !many.includes(i18n.PLURAL), l);
      assert.strictEqual(many, i18n.catalog('ui')['{n} Fehler' + i18n.PLURAL].replace('{n}', '5'), l);
      assert.strictEqual(i18n.trn('{n} Unbekannt', '{n} Unbekannt', 5), '5 Unbekannt', l);
    }
  } finally {
    i18n.setLanguage(before);
  }
});

test('Sprachwahl: Umgebung, Einstellung, System, sonst Englisch', () => {
  const env = process.env.PS1IDE_LANG;
  try {
    delete process.env.PS1IDE_LANG;
    assert.strictEqual(i18n.resolve('fr', ['de-DE']), 'fr');
    assert.strictEqual(i18n.resolve('auto', ['ja-JP', 'en-US']), 'ja');
    assert.strictEqual(i18n.resolve(null, ['es-MX']), 'es');
    assert.strictEqual(i18n.resolve('auto', ['pl-PL', 'de-AT']), 'de');
    assert.strictEqual(i18n.resolve('auto', ['pl-PL']), 'en');
    process.env.PS1IDE_LANG = 'ja';
    assert.strictEqual(i18n.resolve('fr', ['de-DE']), 'ja');
  } finally {
    if (env === undefined) delete process.env.PS1IDE_LANG;
    else process.env.PS1IDE_LANG = env;
  }
});

test('Vorlagen und Snippets kommen übersetzt, IDs und Code bleiben', () => {
  const before = i18n.language();
  try {
    i18n.setLanguage('en');
    const t = i18n.localize('templates', 'psyq-hello', { id: 'psyq-hello', name: 'X', description: 'Y', sdk: 'psyq' }, ['name', 'description']);
    assert.strictEqual(t.id, 'psyq-hello');
    assert.strictEqual(t.sdk, 'psyq');
    assert.notStrictEqual(t.name, 'X');
    const none = i18n.localize('templates', 'gibt-es-nicht', { name: 'X' }, ['name']);
    assert.strictEqual(none.name, 'X');
  } finally {
    i18n.setLanguage(before);
  }
});
