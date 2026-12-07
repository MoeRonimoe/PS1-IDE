// Thin wrapper around the preload bridge plus a tiny event bus for UI modules.
export const api = (channel, ...args) => window.ps1.invoke(channel, ...args);
export const onMain = (channel, fn) => window.ps1.on(channel, fn);

const listeners = new Map();
export const bus = {
  on(evt, fn) {
    if (!listeners.has(evt)) listeners.set(evt, new Set());
    listeners.get(evt).add(fn);
    return () => listeners.get(evt).delete(fn);
  },
  emit(evt, payload) {
    // iterate over a snapshot: a listener may (un)subscribe while handling the event, e.g. a page
    // that re-renders itself; iterating the live Set would call the new listener again (endless loop)
    for (const fn of [...(listeners.get(evt) || [])]) {
      try {
        fn(payload);
      } catch (err) {
        console.error(err);
      }
    }
  },
};

/** Shared UI state. Modules read it directly and announce changes through the bus. */
export const state = {
  project: null, // { dir, file, config, name }
  files: [], // project-relative paths
  buildConfig: 'debug',
  building: false,
  emuRunning: false,
  diagnostics: [],
  toolchain: [],
  psyq: null,
  snippets: [],
  assetTypes: {},
};

export function errorMessage(err) {
  const msg = String((err && err.message) || err);
  // strip Electron's "Error invoking remote method 'x': Error: " prefix
  return msg.replace(/^Error invoking remote method '[^']+': (?:Error: )?/, '');
}
