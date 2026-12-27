'use strict';
// Where inserted snippets put their globals: a snippet that builds on another ("requires") must land
// after that one's globals, or the file does not compile top to bottom.
const test = require('node:test');
const assert = require('node:assert');
const fs = require('fs');
const path = require('path');

const SNIPPET_DIR = path.join(__dirname, '..', 'resources', 'snippets');
const all = fs.readdirSync(SNIPPET_DIR).filter((f) => f.endsWith('.json'))
  .flatMap((f) => JSON.parse(fs.readFileSync(path.join(SNIPPET_DIR, f), 'utf8')));
const HEADERS = { gfx: 'ps1lib/gfx.h', pad: 'ps1lib/pad.h', r3d: 'ps1lib/r3d.h', hud: 'ps1lib/hud.h' };
const MAIN = '#include <sys/types.h>\n#include "ps1lib/gfx.h"\n\nstatic int score;\n\nint main(void)\n{\n    gfx_init(0);\n    while (1) {\n        gfx_frame_end();\n    }\n    return 0;\n}\n';

let plan;
test.before(async () => {
  plan = await import('../src/renderer/snippet-plan.js');
});

// what Monaco does with the edits (text after line `after`), plus the body at the frame end
function insert(text, snippet, snippets) {
  const p = plan.planSnippet(text, snippet, snippets, HEADERS);
  const lines = text.split('\n');
  for (const ins of [...p.inserts].sort((a, b) => b.after - a.after)) lines.splice(ins.after, 0, ...ins.text.replace(/\n$/, '').split('\n'));
  let out = lines.join('\n');
  const body = (p.setup ? p.setup + '\n' : '') + plan.expandPlaceholders(snippet.body.join('\n'));
  out = out.replace('        gfx_frame_end();', body.split('\n').map((l) => '        ' + l).join('\n') + '\n        gfx_frame_end();');
  return { text: out, added: p.added };
}

const A = { id: 'a', globals: '/* A (base) */\nstatic int aValue;\nstatic void a_step(void) { aValue++; }', setup: 'aValue = 1;', body: ['a_step();'], modules: ['gfx'] };
const B = { id: 'b', requires: 'a', globals: '/* B */\nstatic int b_twice(void) { return aValue * 2; }', setup: 'aValue = 5;', body: ['score = b_twice();'], modules: ['hud'] };
const C = { id: 'c', requires: 'b', globals: '/* C */\nstatic int c_more(void) { return b_twice() + 1; }', body: ['score = c_more();'] };

test('Snippet-Einfügen: Grundlage zuerst, das aufbauende dahinter', () => {
  let t = insert(MAIN, A, [A, B, C]).text;
  t = insert(t, B, [A, B, C]).text;
  assert.ok(t.indexOf('/* A (base) */') < t.indexOf('/* B */'), t);
  assert.ok(t.indexOf('/* B */') < t.indexOf('int main'), t);
  assert.ok(t.includes('#include "ps1lib/hud.h"'), t);
  assert.strictEqual(t.split('/* A (base) */').length, 2, 'A nur einmal');
  t = insert(t, C, [A, B, C]).text;
  assert.ok(t.indexOf('/* B */') < t.indexOf('/* C */') && t.indexOf('/* C */') < t.indexOf('int main'), t);
});

test('Snippet-Einfügen: fehlende Grundlage kommt mit (globale Teile und Einrichtung)', () => {
  const r = insert(MAIN, C, [A, B, C]);
  assert.deepStrictEqual(r.added, ['a', 'b']);
  const t = r.text;
  assert.ok(t.indexOf('/* A (base) */') < t.indexOf('/* B */') && t.indexOf('/* B */') < t.indexOf('/* C */'), t);
  assert.ok(t.includes('aValue = 1;\n') && t.indexOf('aValue = 1;') < t.indexOf('aValue = 5;'), t);
  assert.ok(t.includes('#include "ps1lib/hud.h"'), 'Module der Grundlage');
  assert.deepStrictEqual(plan.chainModules(C, [A, B, C]), ['gfx', 'hud']);
});

test('Snippet-Einfügen: geänderte Grundlage wird trotzdem gefunden', () => {
  let t = insert(MAIN, A, [A, B]).text;
  t = t.replace('static int aValue;', 'static int aValue;   /* mein Zaehler */\nstatic int extra;');
  t = insert(t, B, [A, B]).text;
  assert.ok(t.indexOf('static void a_step(void)') < t.indexOf('/* B */'), t);
  assert.ok(t.indexOf('/* B */') < t.indexOf('int main'), t);
});

test('Snippet-Einfügen: echte Ketten aus resources/snippets in der richtigen Reihenfolge', () => {
  const byId = new Map(all.map((s) => [s.id, s]));
  let chains = 0;
  for (const s of all.filter((x) => x.requires && x.globals && x.context !== 'file')) {
    const chain = plan.snippetChain(s, all);
    assert.strictEqual(chain[0].requires, undefined, `${s.id}: Kette endet bei einer Grundlage`);
    // one after the other, as a user would insert them, and the last one alone into an empty file
    let t = MAIN;
    for (const c of chain) t = insert(t, c, all).text;
    const alone = insert(MAIN, s, all).text;
    for (const text of [t, alone]) {
      let pos = -1;
      for (const c of chain.filter((x) => x.globals)) {
        const at = text.indexOf(plan.expandPlaceholders(c.globals).split('\n')[0]);
        assert.ok(at > pos, `${s.id}: ${c.id} steht an der falschen Stelle`);
        pos = at;
      }
      assert.ok(pos < text.indexOf('int main'), `${s.id}: globale Teile vor main()`);
    }
    chains++;
    assert.ok(byId.has(s.requires));
  }
  assert.ok(chains >= 5, 'es gibt aufbauende Snippets');
});
