'use strict';
// Persistent IDE settings (tool paths, recent projects, UI prefs) stored as JSON in the data dir.
const fs = require('fs');
const path = require('path');
const os = require('os');

/** Data directory shared by the Electron app and the CLI. */
function defaultDataDir() {
  if (process.env.PS1IDE_DATA) return process.env.PS1IDE_DATA;
  if (process.platform === 'win32') {
    return path.join(process.env.APPDATA || path.join(os.homedir(), 'AppData', 'Roaming'), 'PS1IDE');
  }
  if (process.platform === 'darwin') return path.join(os.homedir(), 'Library', 'Application Support', 'PS1IDE');
  return path.join(process.env.XDG_CONFIG_HOME || path.join(os.homedir(), '.config'), 'ps1ide');
}

const DEFAULTS = {
  toolPaths: {}, // component id -> user-chosen path (overrides detection)
  downloadMirrors: [], // own mirror base URLs: <mirror>/<archive file name> is tried after the official source
  recentProjects: [],
  emulator: { fastboot: true, stdout: true },
  editor: { fontSize: 14, minimap: true },
};

class Settings {
  constructor(dataDir = defaultDataDir()) {
    this.dataDir = dataDir;
    this.file = path.join(dataDir, 'settings.json');
    this.data = JSON.parse(JSON.stringify(DEFAULTS));
    try {
      const raw = JSON.parse(fs.readFileSync(this.file, 'utf8'));
      this.data = { ...this.data, ...raw, toolPaths: { ...raw.toolPaths } };
    } catch {
      /* first start or unreadable: keep defaults */
    }
  }

  get(key) {
    return this.data[key];
  }

  set(key, value) {
    this.data[key] = value;
    this.save();
  }

  save() {
    fs.mkdirSync(this.dataDir, { recursive: true });
    const tmp = this.file + '.tmp';
    fs.writeFileSync(tmp, JSON.stringify(this.data, null, 2));
    fs.renameSync(tmp, this.file);
  }

  addRecent(projectFile) {
    const list = (this.data.recentProjects || []).filter((p) => p.toLowerCase() !== projectFile.toLowerCase());
    list.unshift(projectFile);
    this.set('recentProjects', list.slice(0, 10));
  }
}

module.exports = { Settings, defaultDataDir };
