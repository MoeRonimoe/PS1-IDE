'use strict';
// Downloading and unpacking toolchain archives.
const fs = require('fs');
const fsp = fs.promises;
const path = require('path');
const crypto = require('crypto');
const { Readable, Transform } = require('stream');
const { pipeline } = require('stream/promises');
const yauzl = require('yauzl');
const { tr } = require('./i18n');

const USER_AGENT = 'PS1IDE-toolchain-installer';

/**
 * Download url to dest. onProgress({received, total}) is called while streaming.
 * If sha256 is given the file is verified and deleted on mismatch.
 */
async function download(url, dest, opts = {}) {
  let lastErr;
  for (let attempt = 1; attempt <= 3; attempt++) {
    try {
      return await downloadOnce(url, dest, opts);
    } catch (err) {
      lastErr = err;
      if ((opts.signal && opts.signal.aborted) || err.permanent) break;
      await new Promise((r) => setTimeout(r, 1000 * attempt));
    }
  }
  const cause = lastErr && lastErr.cause ? ` (${lastErr.cause.code || ''} ${lastErr.cause.message || ''})`.replace(/\s+\)/, ')') : '';
  throw new Error(`${lastErr.message}${cause}: ${url}`);
}

async function downloadOnce(url, dest, { sha256, onProgress, signal } = {}) {
  const res = await fetch(url, { redirect: 'follow', signal, headers: { 'User-Agent': USER_AGENT } });
  if (!res.ok) {
    const err = new Error(tr('Download fehlgeschlagen (HTTP {status})', { status: res.status }));
    err.permanent = res.status === 404 || res.status === 403;
    throw err;
  }
  const total = Number(res.headers.get('content-length')) || 0;
  await fsp.mkdir(path.dirname(dest), { recursive: true });
  const hash = crypto.createHash('sha256');
  let received = 0;
  let lastReport = 0;
  const meter = new Transform({
    transform(chunk, _enc, cb) {
      received += chunk.length;
      hash.update(chunk);
      const now = Date.now();
      if (onProgress && (now - lastReport > 100 || received === total)) {
        lastReport = now;
        onProgress({ received, total });
      }
      cb(null, chunk);
    },
  });
  const tmp = dest + '.part';
  await pipeline(Readable.fromWeb(res.body), meter, fs.createWriteStream(tmp), { signal });
  if (onProgress) onProgress({ received, total: total || received });
  const digest = hash.digest('hex');
  if (sha256 && digest.toLowerCase() !== sha256.toLowerCase()) {
    await fsp.rm(tmp, { force: true });
    const err = new Error(tr('Prüfsumme stimmt nicht für {path} (erwartet {sha256}, erhalten {digest})', { path: path.basename(dest), sha256, digest }));
    err.permanent = true;
    throw err;
  }
  await fsp.rename(tmp, dest);
  return { file: dest, sha256: digest, size: received };
}

/**
 * Extract a zip archive into destDir (protects against path traversal). filter(name) may skip
 * entries (name with forward slashes, as stored in the archive).
 */
function extractZip(zipFile, destDir, { onProgress, filter } = {}) {
  const root = path.resolve(destDir);
  return new Promise((resolve, reject) => {
    yauzl.open(zipFile, { lazyEntries: true }, (err, zip) => {
      if (err) return reject(err);
      let done = 0;
      const total = zip.entryCount;
      zip.on('error', reject);
      zip.on('end', () => resolve({ entries: done }));
      zip.on('entry', (entry) => {
        const name = entry.fileName.replace(/\\/g, '/');
        const target = path.resolve(root, name);
        if (target !== root && !target.startsWith(root + path.sep)) {
          zip.close();
          reject(new Error(tr('Unsicherer Pfad im Archiv: {name}', { name })));
          return;
        }
        const next = () => {
          done++;
          if (onProgress) onProgress({ done, total });
          zip.readEntry();
        };
        if (filter && !filter(name)) {
          next();
          return;
        }
        if (name.endsWith('/')) {
          fsp.mkdir(target, { recursive: true }).then(next, reject);
          return;
        }
        zip.openReadStream(entry, (err2, stream) => {
          if (err2) return reject(err2);
          fsp
            .mkdir(path.dirname(target), { recursive: true })
            .then(() => pipeline(stream, fs.createWriteStream(target)))
            .then(next, reject);
        });
      });
      zip.readEntry();
    });
  });
}

/** SHA-256 of a file (hex), streamed. */
function sha256File(file) {
  return new Promise((resolve, reject) => {
    const hash = crypto.createHash('sha256');
    fs.createReadStream(file)
      .on('data', (d) => hash.update(d))
      .on('error', reject)
      .on('end', () => resolve(hash.digest('hex')));
  });
}

module.exports = { download, extractZip, sha256File };
