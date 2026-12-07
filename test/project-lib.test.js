'use strict';
// Keeping a project's copy of ps1lib up to date: status detection, backup and update.
const test = require('node:test');
const assert = require('node:assert');
const fs = require('fs');
const os = require('os');
const path = require('path');
const project = require('../src/main/project');

const RESOURCES = path.join(__dirname, '..', 'resources');
const LIB = path.join(RESOURCES, 'lib', 'ps1lib');

test('ps1lib: veraltete und geänderte Dateien erkennen, sichern und aktualisieren', async () => {
  const parent = fs.mkdtempSync(path.join(os.tmpdir(), 'ps1lib-'));
  try {
    const p = await project.createProject({ resourcesDir: RESOURCES, parentDir: parent, name: 'Lib Test', template: 'psyq-game' });
    const lib = path.join(p.dir, 'src', 'ps1lib');
    assert.deepStrictEqual(await project.libStatus(RESOURCES, p.dir), [], 'frisches Projekt ist aktuell');
    const record = JSON.parse(fs.readFileSync(path.join(lib, '.ps1lib.json'), 'utf8'));
    assert.ok(record['gfx.c'] && record['pad.h'], 'Hashes der kopierten Dateien werden gemerkt');

    // simulate an older, unchanged copy (hash recorded) and a file edited by the user (not recorded)
    const crypto = require('crypto');
    const old = '/* alte Version */\n';
    fs.writeFileSync(path.join(lib, 'gfx.c'), old);
    record['gfx.c'] = crypto.createHash('sha1').update(old).digest('hex');
    fs.writeFileSync(path.join(lib, '.ps1lib.json'), JSON.stringify(record));
    fs.appendFileSync(path.join(lib, 'pad.c'), '\n/* eigene Aenderung */\n');

    const status = await project.libStatus(RESOURCES, p.dir);
    assert.deepStrictEqual(status, [
      { file: 'gfx.c', state: 'outdated' },
      { file: 'pad.c', state: 'modified' },
    ]);

    const res = await project.updateLib(RESOURCES, p.dir);
    assert.deepStrictEqual(res.updated, ['gfx.c', 'pad.c']);
    assert.ok(res.backup.startsWith('.ps1lib-backup'), 'Sicherung ausserhalb von src/');
    assert.strictEqual(fs.readFileSync(path.join(p.dir, res.backup, 'gfx.c'), 'utf8'), old);
    assert.match(fs.readFileSync(path.join(p.dir, res.backup, 'pad.c'), 'utf8'), /eigene Aenderung/);
    for (const f of ['gfx.c', 'pad.c']) {
      assert.ok(fs.readFileSync(path.join(lib, f)).equals(fs.readFileSync(path.join(LIB, f))), `${f} ist aktuell`);
    }
    assert.deepStrictEqual(await project.libStatus(RESOURCES, p.dir), []);
  } finally {
    fs.rmSync(parent, { recursive: true, force: true });
  }
});

test('ps1lib: Update ergänzt fehlende Abhängigkeiten (skel braucht r3d und gfx)', async () => {
  const parent = fs.mkdtempSync(path.join(os.tmpdir(), 'ps1lib-'));
  try {
    const p = await project.createProject({ resourcesDir: RESOURCES, parentDir: parent, name: 'Dep Test', template: 'psyq-hello' });
    const lib = path.join(p.dir, 'src', 'ps1lib');
    fs.mkdirSync(lib, { recursive: true });
    fs.copyFileSync(path.join(LIB, 'skel.c'), path.join(lib, 'skel.c'));
    fs.copyFileSync(path.join(LIB, 'skel.h'), path.join(lib, 'skel.h'));
    const res = await project.updateLib(RESOURCES, p.dir);
    for (const f of ['r3d.c', 'r3d.h', 'gfx.c', 'gfx.h']) assert.ok(fs.existsSync(path.join(lib, f)), `${f} ergänzt`);
    assert.ok(res.added.some((f) => f.endsWith('r3d.c')));
  } finally {
    fs.rmSync(parent, { recursive: true, force: true });
  }
});

test('Vorlagen: Module, Assets und Includes passen zusammen', async () => {
  const templates = await project.listTemplates(RESOURCES);
  assert.ok(templates.some((t) => t.id === 'psyq-3d-race') && templates.some((t) => t.id === 'psyq-3d-flight') && templates.some((t) => t.id === 'psyq-3d-platformer'));
  for (const t of templates) {
    const dir = path.join(RESOURCES, 'templates', t.id);
    const meta = JSON.parse(fs.readFileSync(path.join(dir, 'template.json'), 'utf8'));
    for (const m of meta.modules || []) assert.ok(project.MODULE_DEPS[m], `${t.id}: unbekanntes Modul ${m}`);
    const cfgFile = path.join(dir, 'ps1project.json');
    if (fs.existsSync(cfgFile)) {
      const cfg = JSON.parse(fs.readFileSync(cfgFile, 'utf8'));
      for (const a of cfg.assets || []) assert.ok(fs.existsSync(path.join(dir, a.source)), `${t.id}: Asset fehlt: ${a.source}`);
    }
    const main = path.join(dir, 'src', 'main.c');
    if (!fs.existsSync(main)) continue;
    const src = fs.readFileSync(main, 'utf8');
    for (const [, m] of src.matchAll(/#include "ps1lib\/(\w+)\.h"/g)) {
      assert.ok((meta.modules || []).includes(m), `${t.id}: main.c nutzt ps1lib/${m}.h, aber das Modul fehlt in template.json`);
    }
  }
});

test('Vorlagen: Vorschaubild für die Auswahl, wird nicht ins Projekt kopiert', async () => {
  const templates = await project.listTemplates(RESOURCES);
  for (const t of templates) {
    assert.match(t.preview || '', /^data:image\/png;base64,iVBORw0KGgo/, `${t.id}: preview.png fehlt`);
  }
  const parent = fs.mkdtempSync(path.join(os.tmpdir(), 'ps1tpl-'));
  try {
    const p = await project.createProject({ resourcesDir: RESOURCES, parentDir: parent, name: 'Preview Test', template: 'psyq-hello' });
    assert.ok(!fs.existsSync(path.join(p.dir, 'preview.png')));
    assert.ok(fs.existsSync(path.join(p.dir, 'src', 'main.c')));
  } finally {
    fs.rmSync(parent, { recursive: true, force: true });
  }
});
