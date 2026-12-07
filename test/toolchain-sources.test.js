// Download fallbacks: own mirrors, the download cache and archives picked by the user.
'use strict';
const test = require('node:test');
const assert = require('node:assert');
const fs = require('fs');
const os = require('os');
const path = require('path');
const http = require('http');
const zlib = require('zlib');
const crypto = require('crypto');
const { Settings } = require('../src/main/settings');
const { Toolchain } = require('../src/main/toolchain');

/** Minimal ZIP writer (stored, no compression) for test archives. */
function makeZip(files) {
  const locals = [];
  const centrals = [];
  let offset = 0;
  for (const [name, content] of Object.entries(files)) {
    const data = Buffer.from(content);
    const nameBuf = Buffer.from(name);
    const crc = zlib.crc32(data);
    const local = Buffer.alloc(30);
    local.writeUInt32LE(0x04034b50, 0);
    local.writeUInt16LE(20, 4);
    local.writeUInt32LE(crc, 14);
    local.writeUInt32LE(data.length, 18);
    local.writeUInt32LE(data.length, 22);
    local.writeUInt16LE(nameBuf.length, 26);
    const central = Buffer.alloc(46);
    central.writeUInt32LE(0x02014b50, 0);
    central.writeUInt16LE(20, 4);
    central.writeUInt16LE(20, 6);
    central.writeUInt32LE(crc, 16);
    central.writeUInt32LE(data.length, 20);
    central.writeUInt32LE(data.length, 24);
    central.writeUInt16LE(nameBuf.length, 28);
    central.writeUInt32LE(offset, 42);
    locals.push(local, nameBuf, data);
    centrals.push(central, nameBuf);
    offset += local.length + nameBuf.length + data.length;
  }
  const cd = Buffer.concat(centrals);
  const end = Buffer.alloc(22);
  end.writeUInt32LE(0x06054b50, 0);
  end.writeUInt16LE(Object.keys(files).length, 8);
  end.writeUInt16LE(Object.keys(files).length, 10);
  end.writeUInt32LE(cd.length, 12);
  end.writeUInt32LE(offset, 16);
  return Buffer.concat([...locals, cd, end]);
}

const sha = (buf) => crypto.createHash('sha256').update(buf).digest('hex');

function serve(files) {
  return new Promise((resolve) => {
    const server = http.createServer((req, res) => {
      const body = files[decodeURIComponent(req.url.slice(1))];
      if (!body) {
        res.writeHead(404).end();
        return;
      }
      res.writeHead(200, { 'Content-Length': body.length }).end(body);
    });
    server.listen(0, '127.0.0.1', () => resolve(server));
  });
}

function freshToolchain() {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'ps1ide-tc-'));
  return new Toolchain(new Settings(dir));
}

test('fällt auf einen eigenen Spiegel zurück, wenn die offizielle Quelle nicht erreichbar ist', async () => {
  const zip = makeZip({ 'bin/mkpsxiso.exe': 'fake' });
  const server = await serve({ 'tool.zip': zip });
  try {
    const tc = freshToolchain();
    tc.settings.set('downloadMirrors', [`http://127.0.0.1:${server.address().port}/`]);
    const src = { url: 'http://127.0.0.1:9/tool.zip', file: 'tool.zip', sha256: sha(zip) };
    const file = await tc._fetchArchive(src, { onProgress: () => {} });
    assert.strictEqual(sha(fs.readFileSync(file)), sha(zip));
  } finally {
    server.close();
  }
});

test('verwirft einen Spiegel mit falscher Prüfsumme', async () => {
  const zip = makeZip({ 'a.txt': 'original' });
  const server = await serve({ 'tool.zip': makeZip({ 'a.txt': 'manipuliert' }) });
  try {
    const tc = freshToolchain();
    tc.settings.set('downloadMirrors', [`http://127.0.0.1:${server.address().port}`]);
    const src = { url: null, file: 'tool.zip', sha256: sha(zip) };
    await assert.rejects(tc._fetchArchive(src, { onProgress: () => {} }), /Prüfsumme/);
    assert.ok(!fs.existsSync(path.join(tc.downloadDir, 'tool.zip')));
  } finally {
    server.close();
  }
});

test('nutzt den Download-Cache, wenn die Versionssuche ausfällt', async () => {
  const tc = freshToolchain();
  fs.mkdirSync(tc.downloadDir, { recursive: true });
  fs.writeFileSync(path.join(tc.downloadDir, 'pcsx-redux-nightly-1-x64.zip'), 'alt');
  fs.writeFileSync(path.join(tc.downloadDir, 'pcsx-redux-nightly-2-x64.zip'), 'neu');
  const now = Date.now() / 1000;
  fs.utimesSync(path.join(tc.downloadDir, 'pcsx-redux-nightly-1-x64.zip'), now - 100, now - 100);
  const def = {
    download: {
      cachePattern: /^pcsx-redux.*\.zip$/i,
      resolveUrl: async () => {
        throw new Error('offline');
      },
    },
  };
  const sources = await tc._sources(def, () => {});
  assert.strictEqual(sources.length, 1);
  assert.strictEqual(sources[0].file, 'pcsx-redux-nightly-2-x64.zip');
  assert.ok(sources[0].cacheOnly);
});

test('installiert ein selbst gewähltes Archiv nur nach Bestätigung, wenn die Prüfsumme unbekannt ist', async () => {
  const tc = freshToolchain();
  const file = path.join(tc.settings.dataDir, 'mkpsxiso-eigen.zip');
  fs.writeFileSync(file, makeZip({ ['mkpsxiso/bin/mkpsxiso' + (process.platform === 'win32' ? '.exe' : '')]: 'fake' }));
  await assert.rejects(tc.installFromArchive('mkpsxiso', file), (err) => err.code === 'UNKNOWN_ARCHIVE');
  const r = await tc.installFromArchive('mkpsxiso', file, { force: true });
  assert.strictEqual(r.verified, false);
  assert.strictEqual(r.found, true);
  assert.strictEqual(r.source, 'ide');
});

test('lehnt ein Archiv ab, in dem das Werkzeug fehlt', async () => {
  const tc = freshToolchain();
  const file = path.join(tc.settings.dataDir, 'leer.zip');
  fs.writeFileSync(file, makeZip({ 'readme.txt': 'nichts' }));
  await assert.rejects(tc.installFromArchive('mkpsxiso', file, { force: true }), /nicht gefunden/);
  assert.ok(!fs.existsSync(path.join(tc.dir, 'mkpsxiso')));
});
