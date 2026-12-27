'use strict';
// Games on several discs: disc layout and output names, the assets.h disc section, and the
// disc swap through the emulator's GDB server (mountcd).
const test = require('node:test');
const assert = require('node:assert');
const fs = require('fs');
const net = require('net');
const os = require('os');
const path = require('path');
const { Builder, discLayout, MAX_DISCS } = require('../src/main/builder');
const { generateHeader } = require('../src/main/assets');
const { gdbMonitor, mountPath } = require('../src/main/runner');

test('CD-Aufteilung: Anzahl, Volume-Namen und Grenzen', () => {
  const one = discLayout({ disc: { volume: 'mygame' } });
  assert.strictEqual(one.count, 1);
  assert.strictEqual(one.base, 'MYGAME');
  assert.strictEqual(one.volume(1), 'MYGAME', 'eine CD behaelt den Namen ohne Nummer');

  const two = discLayout({ disc: { volume: 'Saga', count: 2 } });
  assert.strictEqual(two.count, 2);
  assert.strictEqual(two.base, 'SAGA');
  assert.strictEqual(two.volume(2), 'SAGA_2');

  const long = discLayout({ disc: { volume: 'X'.repeat(40), count: 3 } });
  assert.strictEqual(long.volume(3).length, 32, 'Volume-Name bleibt bei 32 Zeichen');
  assert.strictEqual(discLayout({ disc: { count: 99 } }).count, MAX_DISCS);
  assert.strictEqual(discLayout({ disc: { count: 'abc' } }).count, 1);
  assert.strictEqual(discLayout({}).base, 'PS1GAME');
});

test('CD-Aufteilung: Ausgabedateien je CD und Wiedergabeliste', () => {
  const b = new Builder({ toolchain: null, resourcesDir: path.join(__dirname, '..', 'resources') });
  const single = b.outputs({ dir: 'D:/p', config: { name: 'Mein Spiel' } });
  assert.strictEqual(single.discs.length, 1);
  assert.strictEqual(single.m3u, null);
  assert.strictEqual(path.basename(single.cue), 'mein_spiel.cue');

  const multi = b.outputs({ dir: 'D:/p', config: { name: 'Mein Spiel', disc: { count: 2 } } }, 'release');
  assert.deepStrictEqual(multi.discs.map((d) => path.basename(d.cue)), ['mein_spiel_cd1.cue', 'mein_spiel_cd2.cue']);
  assert.strictEqual(multi.cue, multi.discs[0].cue, 'cue/bin zeigen auf CD 1');
  assert.strictEqual(path.basename(multi.m3u), 'mein_spiel.m3u');
  assert.ok(multi.outDir.endsWith('release'));
});

test('assets.h: DISC_COUNT, DISC_VOLUME und die CD jeder Datei', () => {
  const results = [
    { asset: { id: 'intro', type: 'xa', source: 'a.wav', disc: true, discName: 'INTRO.XA', discNumber: 0, options: {} }, meta: { sectors: 10 } },
    { asset: { id: 'chapter2', type: 'raw', source: 'c2.dat', disc: true, discName: 'CHAP2.DAT', discNumber: 2, options: {} }, meta: {} },
  ];
  const multi = generateHeader(results, { count: 2, base: 'SAGA' });
  assert.match(multi, /#define DISC_COUNT 2/);
  assert.match(multi, /#define DISC_VOLUME "SAGA"/);
  assert.match(multi, /#define DISC_INTRO_CD 0/);
  assert.match(multi, /#define DISC_CHAPTER2_CD 2/);

  const single = generateHeader(results, { count: 1, base: 'SAGA' });
  assert.match(single, /#define DISC_COUNT 1/);
  assert.doesNotMatch(single, /_CD \d/, 'eine CD: keine CD-Nummern');
});

test('CD wechseln: Pfad fuer mountcd ohne Leerzeichen', () => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'disc-'));
  try {
    const plain = path.join(root, 'plain');
    fs.mkdirSync(plain);
    fs.writeFileSync(path.join(plain, 'g_cd2.cue'), 'FILE "g_cd2.bin" BINARY\n  TRACK 01 MODE2/2352\n');
    assert.strictEqual(mountPath(path.join(plain, 'g_cd2.cue'), root), path.join(plain, 'g_cd2.cue').replace(/\\/g, '/'));

    // a project folder with spaces: a copy of the cue in the emulator's folder, with the absolute .bin path
    const spaced = path.join(root, 'mein projekt');
    fs.mkdirSync(spaced);
    fs.writeFileSync(path.join(spaced, 'g_cd2.cue'), 'FILE "g_cd2.bin" BINARY\n  TRACK 01 MODE2/2352\n');
    const cfg = path.join(root, 'emu');
    const got = mountPath(path.join(spaced, 'g_cd2.cue'), cfg);
    assert.doesNotMatch(got, /\s/);
    const copy = path.isAbsolute(got) ? got : path.join(cfg, got);
    assert.ok(fs.readFileSync(copy, 'utf8').includes(`FILE "${path.join(spaced, 'g_cd2.bin')}"`));

    // the emulator's folder itself has spaces: a path relative to it (its working directory)
    const cfgSpaced = path.join(root, 'emu daten');
    const rel = mountPath(path.join(spaced, 'g_cd2.cue'), cfgSpaced);
    assert.strictEqual(rel, 'discs/g_cd2.cue');
    assert.ok(fs.existsSync(path.join(cfgSpaced, rel)));
  } finally {
    fs.rmSync(root, { recursive: true, force: true });
  }
});

test('CD wechseln: monitor-Befehl ueber das GDB-Protokoll', async () => {
  let received = '';
  const server = net.createServer((sock) => {
    sock.on('data', (d) => {
      received += d.toString('latin1');
      // answer like pcsx-redux: ack, text as $O<hex>, then $OK
      const text = Buffer.from('Mounting CD image OK\n').toString('hex');
      sock.write(`+$O${text}#00$OK#9a`);
    });
  });
  await new Promise((r) => server.listen(0, '127.0.0.1', r));
  try {
    const answer = await gdbMonitor(server.address().port, 'mountcd C:/g/g_cd2.cue');
    assert.strictEqual(answer, 'Mounting CD image OK OK');
    const m = /^\$qRcmd,([0-9a-f]+)#([0-9a-f]{2})$/.exec(received);
    assert.ok(m, 'Paket im Format $qRcmd,<hex>#<pruefsumme>');
    assert.strictEqual(Buffer.from(m[1], 'hex').toString(), 'mountcd C:/g/g_cd2.cue');
    const sum = [...('qRcmd,' + m[1])].reduce((s, c) => (s + c.charCodeAt(0)) & 255, 0);
    assert.strictEqual(parseInt(m[2], 16), sum);
  } finally {
    server.close();
  }
  await assert.rejects(gdbMonitor(1, 'mountcd x', 1000), /GDB-Server/);
});
