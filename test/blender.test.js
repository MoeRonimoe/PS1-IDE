'use strict';
// Blender integration: finding the scene and the exporter, filtering Blender's output, locating
// blender.exe, and (when Blender is available) a real data-only export of the horror template.
const test = require('node:test');
const assert = require('node:assert');
const fs = require('fs');
const os = require('os');
const path = require('path');
const blender = require('../src/main/blender');
const project = require('../src/main/project');
const { Settings } = require('../src/main/settings');
const { Toolchain } = require('../src/main/toolchain');

const RESOURCES = path.join(__dirname, '..', 'resources');
const EXE = process.platform === 'win32' ? '.exe' : '';

function tmp(prefix) {
  return fs.mkdtempSync(path.join(os.tmpdir(), prefix));
}

test('Blender: Szene und Export-Skript finden', () => {
  const dir = tmp('blscene-');
  try {
    assert.strictEqual(blender.findScene(dir), null);
    fs.mkdirSync(path.join(dir, 'blender'));
    fs.writeFileSync(path.join(dir, 'blender', 'b.blend'), '');
    fs.writeFileSync(path.join(dir, 'blender', 'a.blend'), '');
    fs.writeFileSync(path.join(dir, 'blender', 'a.blend1'), '');      // Blenders Sicherungskopie zaehlt nicht
    assert.strictEqual(path.basename(blender.findScene(dir)), 'a.blend');
    fs.writeFileSync(path.join(dir, 'blender', 'level.blend'), '');
    assert.strictEqual(path.basename(blender.findScene(dir)), 'level.blend');

    // ohne eigenes Skript: das der IDE; mit eigenem (vielleicht angepasstem): dieses
    assert.strictEqual(blender.findScript(dir, RESOURCES), path.join(RESOURCES, 'templates', 'psyq-horror', 'blender', 'ps1_export.py'));
    fs.writeFileSync(path.join(dir, 'blender', 'ps1_export.py'), '# eigenes');
    assert.strictEqual(blender.findScript(dir, RESOURCES), path.join(dir, 'blender', 'ps1_export.py'));
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
});

test('Blender: Ausgabe ohne Render-Geplauder, Fehler bleiben sichtbar', () => {
  const shown = [];
  const f = blender.lineFilter((l) => shown.push(l));
  f.push('00:00.610  blend            | Read blend: "C:\\x\\level.blend"\r\nPS1-Export: level.blend -> C:\\x\r\n  Kamera 1/6: Haus / Fl');
  f.push('ur  2 Verdecker, 3.4 s\n00:14.171  render           | Saved: \'C:\\t\\maske.png\'\nFra:1 Mem:12M\n\n');
  f.push('Traceback (most recent call last):\n  File "ps1_export.py", line 3\n00:01.000  python  | ERROR something\n');
  f.push('Blender 5.2.2 LTS (hash d13f752e3b9c)\nBlender quit\nFEHLER: Kamera ohne Zone');
  f.end();
  assert.deepStrictEqual(shown, [
    'PS1-Export: level.blend -> C:\\x\n',
    '  Kamera 1/6: Haus / Flur  2 Verdecker, 3.4 s\n',
    'Traceback (most recent call last):\n',
    '  File "ps1_export.py", line 3\n',
    '00:01.000  python  | ERROR something\n',
    'FEHLER: Kamera ohne Zone\n',
  ]);
});

test('Blender: Versionen vergleichen, Version am Ordner ablesen', async () => {
  assert.ok(blender.compareVersions('4.2', '4.10') < 0);
  assert.ok(blender.compareVersions('5.2', '4.10') > 0);
  const dir = tmp('blver-');
  try {
    fs.writeFileSync(path.join(dir, 'blender' + EXE), '');
    fs.mkdirSync(path.join(dir, '4.10'));
    fs.mkdirSync(path.join(dir, '4.2'));
    fs.mkdirSync(path.join(dir, 'license'));
    assert.strictEqual(await blender.versionOf(path.join(dir, 'blender' + EXE)), 'Blender 4.10');
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
});

test('Toolchain: Blender ist optional, nicht installierbar, Pfad auch über den Launcher', async () => {
  const data = tmp('bltc-');
  try {
    const tc = new Toolchain(new Settings(data));
    const c = tc.components().find((x) => x.id === 'blender');
    assert.ok(c && !c.required && !c.installable && /^https:\/\//.test(c.homepage));
    const inst = path.join(data, 'Blender 5.2');
    fs.mkdirSync(path.join(inst, '5.2'), { recursive: true });
    fs.writeFileSync(path.join(inst, 'blender' + EXE), '');
    fs.writeFileSync(path.join(inst, 'blender-launcher' + EXE), '');
    // der Launcher liegt neben blender.exe: wer ihn auswaehlt, bekommt blender.exe
    let r = tc.setCustomPath('blender', path.join(inst, 'blender-launcher' + EXE));
    assert.ok(r.found);
    assert.strictEqual(r.path, path.join(inst, 'blender' + EXE));
    r = tc.setCustomPath('blender', inst);
    assert.strictEqual(r.path, path.join(inst, 'blender' + EXE));
    const st = (await tc.status()).find((x) => x.id === 'blender');
    assert.strictEqual(st.version, 'Blender 5.2');

    // zu alt fuer den Exporter (z. B. ein vergessenes 2.83): abgelehnt, mit Begruendung
    const old = path.join(data, 'Blender 2.83');
    fs.mkdirSync(path.join(old, '2.83'), { recursive: true });
    fs.writeFileSync(path.join(old, 'blender' + EXE), '');
    r = tc.setCustomPath('blender', path.join(old, 'blender' + EXE));
    assert.ok(!r.found);
    assert.match(r.error, /2\.83 ist zu alt.*4\.2/);
    assert.match(tc.setCustomPath('blender', old).error, /zu alt/);
    assert.strictEqual(tc.setCustomPath('blender', path.join(data, 'gibtsnicht')).error, 'Pfad ungültig');
  } finally {
    fs.rmSync(data, { recursive: true, force: true });
  }
});

// Echter Export, wenn Blender da ist (Toolchain-Einstellung oder PS1IDE_BLENDER=Pfad zu blender.exe)
function findBlender() {
  if (process.env.PS1IDE_BLENDER && fs.existsSync(process.env.PS1IDE_BLENDER)) return process.env.PS1IDE_BLENDER;
  const r = new Toolchain(new Settings()).resolve('blender');
  return r.found ? r.path : null;
}
const BLENDER = findBlender();

test('Blender: Horror-Vorlage exportiert ohne Rendern dieselben Daten', { skip: BLENDER ? false : 'Blender nicht gefunden (PS1IDE_BLENDER setzen)', timeout: 120000 }, async () => {
  const parent = tmp('blexp-');
  try {
    const p = await project.createProject({ resourcesDir: RESOURCES, parentDir: parent, name: 'Kulisse', template: 'psyq-horror' });
    const before = {
      c: fs.readFileSync(path.join(p.dir, 'src', 'level.c'), 'utf8'),
      h: fs.readFileSync(path.join(p.dir, 'src', 'level.h'), 'utf8'),
      assets: JSON.parse(fs.readFileSync(p.file, 'utf8')).assets,
    };
    fs.rmSync(path.join(p.dir, 'src', 'level.c'));
    let log = '';
    const r = await blender.exportScene({ blender: BLENDER, projectDir: p.dir, resourcesDir: RESOURCES, noRender: true, log: (t) => (log += t) });
    assert.ok(r.ok, log);
    assert.match(log, /2 Raeume, 6 Kameras/);
    assert.doesNotMatch(log, /\| Saved:|Blender quit/);
    assert.strictEqual(fs.readFileSync(path.join(p.dir, 'src', 'level.c'), 'utf8'), before.c);
    assert.strictEqual(fs.readFileSync(path.join(p.dir, 'src', 'level.h'), 'utf8'), before.h);
    assert.deepStrictEqual(JSON.parse(fs.readFileSync(p.file, 'utf8')).assets, before.assets);
  } finally {
    fs.rmSync(parent, { recursive: true, force: true });
  }
});
