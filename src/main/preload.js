'use strict';
// Exposes a narrow, allow-listed IPC API to the renderer (window.ps1).
const { contextBridge, ipcRenderer, webUtils } = require('electron');

const EVENTS = new Set([
  'menu',
  'fs:changed',
  'build:log',
  'build:diagnostics',
  'build:state',
  'emu:output',
  'emu:state',
  'debug:state',
  'debug:output',
  'toolchain:progress',
  'update:log',
]);

contextBridge.exposeInMainWorld('ps1', {
  invoke: (channel, ...args) => ipcRenderer.invoke(channel, ...args),
  on: (channel, fn) => {
    if (!EVENTS.has(channel)) throw new Error(`Unknown event: ${channel}`);
    const listener = (_e, payload) => fn(payload);
    ipcRenderer.on(channel, listener);
    return () => ipcRenderer.removeListener(channel, listener);
  },
  // absolute path of a dropped file (File.path no longer exists in current Electron)
  pathForFile: (file) => webUtils.getPathForFile(file),
  platform: process.platform,
  testing: process.argv.includes('--ps1ide-testing'),
  // texts of the current language, fetched once before the page starts (src/renderer/i18n.js)
  i18n: ipcRenderer.sendSync('i18n:catalog'),
});
