'use strict';
// Windows installer scripts: they must parse, and agree with the self-update about which folders
// belong to the machine rather than to the IDE version.
const test = require('node:test');
const assert = require('node:assert');
const fs = require('fs');
const path = require('path');
const { spawnSync } = require('child_process');

const ROOT = path.join(__dirname, '..');
const SCRIPTS = ['scripts/install.ps1', 'scripts/uninstall.ps1', 'scripts/get-node.ps1'];
const windows = process.platform === 'win32' ? false : 'nur unter Windows';

test('Installer-Skripte sind gültiges PowerShell', { skip: windows }, () => {
  for (const rel of SCRIPTS) {
    const file = path.join(ROOT, rel);
    const cmd = `$e = $null; [void][System.Management.Automation.Language.Parser]::ParseFile('${file.replace(/'/g, "''")}', [ref]$null, [ref]$e); $e | ForEach-Object { $_.ToString() }`;
    const r = spawnSync('powershell.exe', ['-NoProfile', '-NonInteractive', '-Command', cmd], { encoding: 'utf8' });
    assert.strictEqual(r.status, 0, r.stderr);
    assert.strictEqual(r.stdout.trim(), '', `${rel}:\n${r.stdout}`);
  }
});

test('Installer-Skripte: nur ASCII (PowerShell 5 liest sie als ANSI)', () => {
  for (const rel of SCRIPTS) {
    const text = fs.readFileSync(path.join(ROOT, rel), 'utf8');
    const bad = text.split('\n').findIndex((l) => /[^\x00-\x7f]/.test(l));
    assert.strictEqual(bad, -1, `${rel}, Zeile ${bad + 1}`);
  }
});

test('install.ps1 und Updater lassen dieselben Ordner aus', () => {
  const ps = fs.readFileSync(path.join(ROOT, 'scripts', 'install.ps1'), 'utf8');
  const js = fs.readFileSync(path.join(ROOT, 'src', 'main', 'updater.js'), 'utf8');
  const psDirs = /\$LocalDirs = @\(([^)]*)\)/.exec(ps)[1].match(/'[^']+'/g).map((s) => s.slice(1, -1)).sort();
  const stage = /const STAGING = '([^']+)'/.exec(js)[1];
  const jsDirs = /const KEEP_TOP = new Set\(\[([^\]]*)\]\)/.exec(js)[1]
    .split(',')
    .map((s) => s.trim())
    .map((s) => (s === 'STAGING' ? stage : s.slice(1, -1)))
    .sort();
  assert.deepStrictEqual(psDirs, jsDirs);
});

test('.cmd-Dateien haben im Repository CRLF-Zeilenenden', () => {
  const attrs = fs.readFileSync(path.join(ROOT, '.gitattributes'), 'utf8');
  assert.match(attrs, /^\*\.cmd text eol=crlf$/m);
  for (const f of ['start.cmd', 'install.cmd']) assert.ok(fs.existsSync(path.join(ROOT, f)), f);
});

test('start.cmd startet Electron (Fenstertitel "" und Programm getrennt)', () => {
  const lines = fs.readFileSync(path.join(ROOT, 'start.cmd'), 'utf8').split(/\r?\n/);
  // "start" nimmt das erste Wort in Anführungszeichen als Fenstertitel: ohne das Leerzeichen
  // nach "" wird der Programmpfad zum Titel und Windows öffnet nur den Ordner im Explorer.
  assert.ok(lines.includes('start "" "node_modules\\electron\\dist\\electron.exe" .'), 'Startzeile fehlt oder ist kaputt');
  for (const l of lines.filter((x) => /^\s*start\s/i.test(x))) assert.match(l, /^\s*start "" \S/i, l);
  // --setup (Installer) muss vor dem Start der IDE enden
  const setup = lines.findIndex((l) => /--setup.*exit \/b 0/.test(l));
  const launch = lines.findIndex((l) => /^start /.test(l));
  assert.ok(setup >= 0 && setup < launch, '--setup endet nicht vor dem Start');
});
