'use strict';
// Self-update: repository parsing, installing an unpacked version over a folder install.
const test = require('node:test');
const assert = require('node:assert');
const fs = require('fs');
const os = require('os');
const path = require('path');
const { Updater, parseRepo, VERSION_FILE } = require('../src/main/updater');

const noSettings = { get: () => undefined, set: () => {} };

function writeTree(root, files) {
  for (const [rel, text] of Object.entries(files)) {
    fs.mkdirSync(path.dirname(path.join(root, rel)), { recursive: true });
    fs.writeFileSync(path.join(root, rel), text);
  }
}

test('updater: GitHub-Adressen erkennen', () => {
  assert.deepStrictEqual(parseRepo('https://github.com/MoeRonimoe/PS1-IDE.git'), { owner: 'MoeRonimoe', name: 'PS1-IDE' });
  assert.deepStrictEqual(parseRepo('git+https://github.com/a/b'), { owner: 'a', name: 'b' });
  assert.deepStrictEqual(parseRepo('git@github.com:a/b.c.git'), { owner: 'a', name: 'b.c' });
  assert.strictEqual(parseRepo('https://example.com/a/b'), null);
  assert.strictEqual(parseRepo(''), null);
});

test('updater: das Repository steht in package.json', () => {
  const pkg = JSON.parse(fs.readFileSync(path.join(__dirname, '..', 'package.json'), 'utf8'));
  const url = pkg.repository && (pkg.repository.url || pkg.repository);
  assert.ok(parseRepo(url), `package.json → repository ist keine GitHub-Adresse: ${url}`);
});

test('updater: neue Version über eine Ordner-Installation kopieren', async () => {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'ps1upd-'));
  try {
    const app = path.join(tmp, 'app');
    const next = path.join(tmp, 'next');
    const pkg = (v, dependencies = {}) => JSON.stringify({ name: 'ps1ide', version: v, repository: { type: 'git', url: 'https://github.com/a/b.git' }, dependencies });
    writeTree(app, {
      'package.json': pkg('0.1.0'),
      'src/main/main.js': '// alt\n',
      'src/old.js': '// in der neuen Version entfernt\n',
      'own-notes.txt': 'gehoert nicht zur IDE\n',
      'node_modules/x/index.js': '// bleibt\n',
      '.tools/node/node.txt': 'bleibt\n',
    });
    fs.writeFileSync(path.join(app, VERSION_FILE), JSON.stringify({ commit: 'a'.repeat(40), files: ['package.json', 'src/main/main.js', 'src/old.js'] }));
    writeTree(next, {
      'package.json': pkg('0.2.0', { yauzl: '^3.4.0' }),
      'src/main/main.js': '// neu\n',
      'src/main/added.js': '// neu dazu\n',
      'start.cmd': '@echo off\necho hallo\n',
      'node_modules/x/index.js': '// darf nicht ueberschreiben\n',
    });

    const u = new Updater({ appDir: app, settings: noSettings });
    assert.strictEqual(await u.mode(), 'archive');
    assert.strictEqual((await u.current()).commit, 'a'.repeat(40));
    const depsBefore = await u.depsHash();

    await u.applyTree(next, { commit: 'b'.repeat(40), date: '2026-12-07T12:00:00Z' });

    const read = (rel) => fs.readFileSync(path.join(app, rel), 'utf8');
    assert.strictEqual(read('src/main/main.js'), '// neu\n');
    assert.strictEqual(read('src/main/added.js'), '// neu dazu\n');
    assert.strictEqual(read('start.cmd'), '@echo off\r\necho hallo\r\n', 'Batchdateien bekommen CRLF');
    assert.ok(!fs.existsSync(path.join(app, 'src/old.js')), 'entfernte Dateien der alten Version werden gelöscht');
    assert.strictEqual(read('own-notes.txt'), 'gehoert nicht zur IDE\n', 'fremde Dateien bleiben');
    assert.strictEqual(read('node_modules/x/index.js'), '// bleibt\n', 'node_modules wird nie angefasst');
    assert.ok(fs.existsSync(path.join(app, '.tools/node/node.txt')));

    const cur = await u.current();
    assert.strictEqual(cur.commit, 'b'.repeat(40));
    assert.strictEqual(cur.version, '0.2.0');
    assert.notStrictEqual(await u.depsHash(), depsBefore, 'neue Abhängigkeit wird erkannt');

    // a new version number or other line endings need no "npm install"
    const before = await u.depsHash();
    fs.writeFileSync(path.join(app, 'package.json'), pkg('0.3.0', { yauzl: '^3.4.0' }).replace(/,/g, ',\r\n'));
    assert.strictEqual(await u.depsHash(), before);

    // without start.cmd (or on other systems) the caller restarts itself
    fs.rmSync(path.join(app, 'start.cmd'));
    assert.strictEqual(u.restart({ depsChanged: false, pid: 1 }), false);

    await assert.rejects(u.applyTree(path.join(tmp, 'leer'), { commit: 'c'.repeat(40) }), /keine PS1 IDE/);
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});

test('updater: Versionsnummer eines Commits aus package.json lesen', async (t) => {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'upd-ver-'));
  try {
    const u = new Updater({ appDir: tmp, settings: noSettings });
    if (!u.gitExe()) return t.skip('git nicht installiert');
    writeTree(tmp, { 'package.json': JSON.stringify({ name: 'ps1ide', version: '1.2.3' }) });
    await u.git(['init', '-q']);
    await u.git(['add', 'package.json']);
    await u.git(['-c', 'user.name=Test', '-c', 'user.email=test@example.invalid', 'commit', '-q', '-m', 'v']);
    const sha = (await u.git(['rev-parse', 'HEAD'])).trim();
    assert.strictEqual(await u.versionAt({}, sha, 'git'), '1.2.3');
    assert.strictEqual(await u.versionAt({}, 'f'.repeat(40), 'git'), null, 'unbekannter Commit');
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});
