'use strict';
// Self-update of the IDE from its GitHub repository (installations from source).
//
//   git checkout  -> git fetch + fast-forward to the newest commit of the branch
//   plain folder  -> download that commit as ZIP from GitHub and copy the files over
//                    (installed with "Download ZIP", no git needed)
//
// Afterwards the IDE restarts through start.cmd, which installs changed npm dependencies
// and rebuilds the user interface. Never touched: node_modules, .tools, dist, the toolchain
// and everything in the data folder (settings, projects).
const fs = require('fs');
const fsp = fs.promises;
const path = require('path');
const crypto = require('crypto');
const { spawn } = require('child_process');
const { download, extractZip } = require('./download');
const { run, which, exists, walk } = require('./util');
const { tr, trn, language } = require('./i18n');

const VERSION_FILE = '.ps1ide-version.json'; // ZIP installs: installed commit + file list
const STAGING = '.update';
// top-level folders a ZIP update never replaces or deletes
const KEEP_TOP = new Set(['.git', '.tools', STAGING, 'node_modules', 'dist', 'toolchain', '.sentry-native']);
const API = 'https://api.github.com';
const USER_AGENT = 'PS1IDE-updater';

/** "https://github.com/owner/name.git" (also git@github.com:owner/name) -> { owner, name } */
function parseRepo(url) {
  const m = /github\.com[/:]([\w.-]+)\/([\w.-]+?)(?:\.git)?\/?$/.exec(String(url || '').trim());
  return m ? { owner: m[1], name: m[2] } : null;
}

function firstLine(s) {
  return String(s || '').split(/\r?\n/)[0];
}

async function readJson(file) {
  try {
    return JSON.parse(await fsp.readFile(file, 'utf8'));
  } catch {
    return null;
  }
}

class Updater {
  /**
   * appDir: folder with package.json; settings: Settings (key "update": {branch, checkOnStart, repo});
   * packaged: true for an installed build (electron-builder), which cannot update itself this way.
   */
  constructor({ appDir, settings, packaged = false }) {
    this.appDir = appDir;
    this.settings = settings;
    this.packaged = packaged;
    this.busy = false;
  }

  config() {
    const pkg = JSON.parse(fs.readFileSync(path.join(this.appDir, 'package.json'), 'utf8'));
    const u = this.settings.get('update') || {};
    const repoUrl = u.repo || (pkg.repository && (pkg.repository.url || pkg.repository)) || '';
    return {
      version: pkg.version,
      repoUrl,
      repo: parseRepo(repoUrl),
      branch: u.branch || 'main',
      checkOnStart: u.checkOnStart !== false,
    };
  }

  setOptions(opts = {}) {
    const u = { ...(this.settings.get('update') || {}) };
    if ('checkOnStart' in opts) u.checkOnStart = Boolean(opts.checkOnStart);
    if ('branch' in opts) u.branch = String(opts.branch || '').trim() || undefined;
    if ('lastSeen' in opts) u.lastSeen = opts.lastSeen ? String(opts.lastSeen) : undefined;
    if ('lastVersion' in opts) u.lastVersion = opts.lastVersion ? String(opts.lastVersion) : undefined;
    this.settings.set('update', u);
    return this.config();
  }

  gitExe() {
    if (this.git_ !== undefined) return this.git_;
    let exe = which('git');
    if (!exe && process.platform === 'win32') {
      exe = ['ProgramFiles', 'ProgramW6432', 'LOCALAPPDATA']
        .map((k) => process.env[k] && path.join(process.env[k], k === 'LOCALAPPDATA' ? 'Programs/Git' : 'Git', 'cmd', 'git.exe'))
        .find((p) => p && fs.existsSync(p));
    }
    this.git_ = exe || null;
    return this.git_;
  }

  async git(args) {
    const r = await run(this.gitExe(), args, { cwd: this.appDir, env: { GIT_TERMINAL_PROMPT: '0' } });
    if (r.code !== 0) throw new Error(`git ${args[0]}: ${(r.stderr || r.stdout).trim()}`);
    return r.stdout;
  }

  async mode() {
    if (this.packaged) return 'packaged';
    if ((await exists(path.join(this.appDir, '.git'))) && this.gitExe()) return 'git';
    return 'archive';
  }

  /** Installed state: { mode, version, branch, repo, commit, date, dirty[] } */
  async current() {
    const cfg = this.config();
    const mode = await this.mode();
    const info = {
      mode,
      version: cfg.version,
      branch: cfg.branch,
      repo: cfg.repoUrl,
      commit: null,
      date: null,
      dirty: [],
      checkOnStart: cfg.checkOnStart,
      lastSeen: (this.settings.get('update') || {}).lastSeen || null, // commit of the previous start
      lastVersion: (this.settings.get('update') || {}).lastVersion || null, // its version number
    };
    if (mode === 'git') {
      const head = (await this.git(['log', '-1', '--format=%H%x1f%cI']).catch(() => '')).trim();
      if (head) [info.commit, info.date] = head.split('\x1f');
      const st = await this.git(['status', '--porcelain', '--untracked-files=no']).catch(() => '');
      info.dirty = st.split(/\r?\n/).filter(Boolean).map((l) => l.slice(3));
      info.localBranch = (await this.git(['rev-parse', '--abbrev-ref', 'HEAD']).catch(() => '')).trim();
    } else if (mode === 'archive') {
      const v = await readJson(path.join(this.appDir, VERSION_FILE));
      if (v) {
        info.commit = v.commit || null;
        info.date = v.date || null;
      }
    }
    return info;
  }

  /**
   * Ask GitHub for the newest commit of the branch.
   * -> { current, latest: {commit, date, message}, behind, commits[], upToDate, canInstall, reason }
   */
  async check() {
    const cfg = this.config();
    const cur = await this.current();
    if (cur.mode === 'packaged') {
      return { current: cur, latest: null, behind: 0, commits: [], upToDate: true, canInstall: false, reason: tr('Installierte Version: Updates kommen über den Installer.') };
    }
    if (!cfg.repo) throw new Error(tr('Kein GitHub-Repository eingetragen (package.json → repository).'));
    const res = cur.mode === 'git' ? await this.checkGit(cfg, cur) : await this.checkArchive(cfg, cur);
    if (!res.upToDate) res.latest.version = await this.versionAt(cfg, res.latest.commit, cur.mode);
    this.last = res;
    return res;
  }

  /** Version number in package.json at a commit of the repository (null if unknown). */
  async versionAt(cfg, sha, mode) {
    try {
      if (mode === 'git') return JSON.parse(await this.git(['show', `${sha}:package.json`])).version || null;
      const url = `https://raw.githubusercontent.com/${cfg.repo.owner}/${cfg.repo.name}/${sha}/package.json`;
      const res = await fetch(url, { headers: { 'User-Agent': USER_AGENT } });
      return res.ok ? (await res.json()).version || null : null;
    } catch {
      return null;
    }
  }

  async checkGit(cfg, cur) {
    const url = `https://github.com/${cfg.repo.owner}/${cfg.repo.name}.git`;
    try {
      await this.git(['fetch', '--quiet', url, cfg.branch]);
    } catch (err) {
      throw new Error(tr('GitHub nicht erreichbar oder Zweig „{branch}“ fehlt ({message})', { branch: cfg.branch, message: err.message.replace(/^git fetch: /, '') }));
    }
    const latest = (await this.git(['rev-parse', 'FETCH_HEAD'])).trim();
    let ahead = 0;
    let behind = 0;
    if (cur.commit) {
      [ahead, behind] = (await this.git(['rev-list', '--left-right', '--count', `HEAD...${latest}`])).trim().split(/\s+/).map(Number);
    }
    const range = cur.commit ? `HEAD..${latest}` : latest;
    const log = await this.git(['log', '--format=%H%x1f%an%x1f%cI%x1f%s', '-n', '100', range]);
    const commits = log
      .split(/\r?\n/)
      .filter(Boolean)
      .map((l) => {
        const [sha, author, date, message] = l.split('\x1f');
        return { sha, author, date, message };
      });
    const head = (await this.git(['log', '-1', '--format=%cI%x1f%s', latest])).trim().split('\x1f');
    let reason = null;
    if (behind > 0 && ahead > 0) {
      reason = tr('Dieser Ordner hat {ahead} eigene Commits, die nicht im Repository sind. Bitte selbst zusammenführen (git pull).', { ahead });
    } else if (behind > 0 && cur.dirty.length) {
      reason = tr('Lokal geänderte Dateien ({list}). Bitte erst committen oder verwerfen.', { list: cur.dirty.slice(0, 5).join(', ') + (cur.dirty.length > 5 ? ', …' : '') });
    } else if (behind > 0 && cur.localBranch && cur.localBranch !== cfg.branch) {
      reason = tr('Ausgecheckt ist der Zweig „{localBranch}“, Updates kommen von „{branch}“.', { localBranch: cur.localBranch, branch: cfg.branch });
    }
    return {
      current: cur,
      latest: { commit: latest, date: head[0], message: head[1] },
      ahead,
      behind,
      commits,
      upToDate: behind === 0,
      canInstall: behind > 0 && !reason,
      reason,
    };
  }

  async api(p) {
    let res;
    try {
      res = await fetch(API + p, {
        headers: { Accept: 'application/vnd.github+json', 'User-Agent': USER_AGENT, 'X-GitHub-Api-Version': '2022-11-28' },
      });
    } catch (err) {
      throw new Error(tr('GitHub nicht erreichbar ({message})', { message: (err.cause && err.cause.code) || err.message }));
    }
    if (res.ok) return res.json();
    if ((res.status === 403 || res.status === 429) && res.headers.get('x-ratelimit-remaining') === '0') {
      const reset = new Date(Number(res.headers.get('x-ratelimit-reset')) * 1000);
      throw new Error(tr('GitHub-Anfragelimit erreicht – wieder möglich ab {time} Uhr.', { time: reset.toLocaleTimeString(language(), { hour: '2-digit', minute: '2-digit' }) }));
    }
    const err = new Error(res.status === 404 ? tr('Repository, Zweig oder Commit auf GitHub nicht gefunden') : tr('GitHub antwortet mit HTTP {status}', { status: res.status }));
    err.status = res.status;
    throw err;
  }

  async checkArchive(cfg, cur) {
    const repo = `/repos/${cfg.repo.owner}/${cfg.repo.name}`;
    const head = await this.api(`${repo}/commits/${encodeURIComponent(cfg.branch)}`);
    const latest = { commit: head.sha, date: head.commit.committer.date, message: firstLine(head.commit.message) };
    const toCommit = (c) => ({ sha: c.sha, author: c.commit.author.name, date: c.commit.committer.date, message: firstLine(c.commit.message) });
    if (cur.commit === latest.commit) {
      return { current: cur, latest, behind: 0, commits: [], upToDate: true, canInstall: false, reason: null };
    }
    let commits = [];
    let behind = null; // unknown: installed from a ZIP without version file, or history rewritten
    if (cur.commit) {
      try {
        const cmp = await this.api(`${repo}/compare/${cur.commit}...${latest.commit}`);
        behind = cmp.ahead_by;
        commits = cmp.commits.map(toCommit).reverse();
      } catch {
        /* unknown local commit: simply offer the newest state */
      }
    }
    if (!commits.length) commits = (await this.api(`${repo}/commits?sha=${encodeURIComponent(cfg.branch)}&per_page=15`)).map(toCommit);
    return { current: cur, latest, behind, commits, upToDate: behind === 0, canInstall: behind !== 0, reason: null };
  }

  /** Fingerprint of the npm dependencies (not the version number): is "npm install" needed? */
  async depsHash() {
    const pkg = (await readJson(path.join(this.appDir, 'package.json'))) || {};
    const lock = (await readJson(path.join(this.appDir, 'package-lock.json'))) || {};
    const packages = { ...(lock.packages || {}) };
    delete packages['']; // the IDE itself: name and version
    const deps = ['dependencies', 'devDependencies', 'optionalDependencies', 'overrides', 'allowScripts'].map((k) => pkg[k] || null);
    return crypto.createHash('sha1').update(JSON.stringify([deps, packages])).digest('hex');
  }

  /** Install the newest version. -> { commit, depsChanged } (restart() afterwards) */
  async install({ log = () => {} } = {}) {
    if (this.busy) throw new Error(tr('Das Update läuft bereits.'));
    this.busy = true;
    try {
      const res = await this.check();
      if (!res.canInstall) throw new Error(res.reason || tr('Die IDE ist bereits auf dem neuesten Stand.'));
      const before = await this.depsHash();
      if (res.current.mode === 'git') {
        log(`git merge --ff-only ${res.latest.commit.slice(0, 7)}\n`);
        await this.git(['merge', '--ff-only', res.latest.commit]);
      } else {
        await this.installArchive(res.latest, log);
      }
      const depsChanged = (await this.depsHash()) !== before;
      log(depsChanged ? tr('Die npm-Abhängigkeiten haben sich geändert und werden beim Neustart installiert.') + '\n' : '');
      return { commit: res.latest.commit, depsChanged };
    } finally {
      this.busy = false;
    }
  }

  async installArchive(latest, log) {
    const cfg = this.config();
    const sha = latest.commit;
    const stage = path.join(this.appDir, STAGING);
    await fsp.rm(stage, { recursive: true, force: true });
    const zip = path.join(stage, `${sha}.zip`);
    log(tr('Lade {repo} @ {commit} …', { repo: cfg.repo.owner + '/' + cfg.repo.name, commit: sha.slice(0, 7) }) + '\n');
    const got = await download(`https://codeload.github.com/${cfg.repo.owner}/${cfg.repo.name}/zip/${sha}`, zip);
    log('  ' + tr('{size} KB geladen', { size: Math.max(1, Math.round(got.size / 1024)) }) + '\n');
    const out = path.join(stage, 'files');
    await extractZip(zip, out);
    const tops = await fsp.readdir(out);
    const root = tops.length === 1 ? path.join(out, tops[0]) : out; // GitHub: "<name>-<sha>/..."
    await this.applyTree(root, latest, log);
    await fsp.rm(stage, { recursive: true, force: true });
  }

  /** Copy an unpacked version (root) over the installation and record it in VERSION_FILE. */
  async applyTree(root, latest, log = () => {}) {
    const cfg = this.config();
    const sha = latest.commit;
    if (!(await exists(path.join(root, 'package.json'))) || !(await exists(path.join(root, 'src', 'main', 'main.js')))) {
      throw new Error(tr('Das heruntergeladene Archiv enthält keine PS1 IDE.'));
    }
    const files = (await walk(root, new Set())).filter((rel) => !KEEP_TOP.has(rel.split('/')[0])).sort();
    log(tr('Kopiere {n} Dateien …', { n: files.length }) + '\n');
    for (const rel of files) {
      const src = path.join(root, rel);
      const dst = path.join(this.appDir, rel);
      await fsp.mkdir(path.dirname(dst), { recursive: true });
      if (/\.(cmd|bat)$/i.test(rel)) {
        // cmd.exe needs CRLF line endings
        const text = (await fsp.readFile(src, 'latin1')).replace(/\r?\n/g, '\r\n');
        await fsp.writeFile(dst, text, 'latin1');
      } else {
        await fsp.copyFile(src, dst);
      }
    }
    // files the previous update installed that the new version no longer has
    const prev = await readJson(path.join(this.appDir, VERSION_FILE));
    if (prev && Array.isArray(prev.files)) {
      const now = new Set(files);
      const gone = prev.files.filter((rel) => !now.has(rel) && !KEEP_TOP.has(rel.split('/')[0]) && !rel.includes('..'));
      for (const rel of gone) await fsp.rm(path.join(this.appDir, rel), { force: true });
      if (gone.length) log(trn('{n} veraltete Datei entfernt.', '{n} veraltete Dateien entfernt.', gone.length) + '\n');
    }
    const record = { commit: sha, branch: cfg.branch, date: latest.date, installed: new Date().toISOString(), files };
    await fsp.writeFile(path.join(this.appDir, VERSION_FILE), JSON.stringify(record, null, 1));
  }

  /**
   * Restart after an update. Windows: start.cmd waits until this process has ended, installs
   * changed dependencies, rebuilds the UI and starts the IDE. Returns false if the caller has to
   * restart itself (no start.cmd).
   */
  restart({ depsChanged = false, pid = process.pid } = {}) {
    const starter = path.join(this.appDir, 'start.cmd');
    if (process.platform !== 'win32' || !fs.existsSync(starter)) return false;
    // "start" opens a console window of its own: shows npm progress and lets "pause" wait on errors.
    // ".\start.cmd", not "start.cmd": with NoDefaultCurrentDirectoryInExePath set, cmd.exe does not
    // look for bare command names in the current folder.
    const line = `/d /c start "PS1 IDE Update" /D "${this.appDir}" cmd.exe /d /c .\\start.cmd --after-update ${Number(pid)}${depsChanged ? ' --install' : ''}`;
    const child = spawn(process.env.ComSpec || 'cmd.exe', [line], {
      cwd: this.appDir,
      detached: true,
      stdio: 'ignore',
      windowsHide: true,
      windowsVerbatimArguments: true,
    });
    child.unref();
    return true;
  }

  /** Without start.cmd: install dependencies and rebuild the UI before app.relaunch(). */
  async prepareRelaunch({ depsChanged, nodeExe, log = () => {} }) {
    const env = { ELECTRON_RUN_AS_NODE: '1' };
    if (depsChanged) {
      const npm = which(process.platform === 'win32' ? 'npm.cmd' : 'npm');
      if (!npm) throw new Error(tr('npm wurde nicht gefunden: bitte „npm install“ im IDE-Ordner ausführen.'));
      log('npm install …\n');
      const r = await run(npm, ['install', '--no-audit', '--no-fund'], { cwd: this.appDir, onStdout: log, onStderr: log });
      if (r.code !== 0) throw new Error(tr('npm install ist fehlgeschlagen.'));
    }
    const r = await run(nodeExe, [path.join(this.appDir, 'scripts', 'build-renderer.mjs')], { cwd: this.appDir, env, onStderr: log });
    if (r.code !== 0) throw new Error(tr('Die Oberfläche konnte nicht neu gebaut werden.'));
  }
}

module.exports = { Updater, parseRepo, VERSION_FILE };
