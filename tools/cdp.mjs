// Drive a running IDE window through the Chrome DevTools Protocol (for UI smoke tests).
// Start the IDE with:  electron . --remote-debugging-port=9333
// Usage:
//   node tools/cdp.mjs eval "<js expression>"     evaluate in the page (awaits promises), print JSON
//   node tools/cdp.mjs shot <file.png>            screenshot of the window
//   node tools/cdp.mjs reload                     reload the page without cache (after a renderer build)
//   node tools/cdp.mjs logs                       console messages and exceptions so far
//   node tools/cdp.mjs key <key> [ctrl|shift|alt…] send a key press (e.g. F7, s ctrl)
//   node tools/cdp.mjs click "<css selector>"     click the first matching element
//   node tools/cdp.mjs clickxy <x> <y>             click at window coordinates
//   node tools/cdp.mjs hover <x> <y>               move the mouse there (hover tooltips)
//   node tools/cdp.mjs wheel <x> <y> <deltaY>      scroll with the mouse wheel at x/y
//   node tools/cdp.mjs type <text>                insert text at the focus
// Env: CDP_PORT (default 9333)
import fs from 'node:fs';

const port = process.env.CDP_PORT || 9333;
// never hang a test script forever (e.g. when the page is busy)
setTimeout(() => {
  console.error('Zeitüberschreitung: das Fenster antwortet nicht.');
  process.exit(2);
}, Number(process.env.CDP_TIMEOUT || 30000)).unref();

async function connect() {
  const list = await (await fetch(`http://127.0.0.1:${port}/json/list`)).json();
  const page = list.find((t) => t.type === 'page' && t.url.startsWith('app://'));
  if (!page) throw new Error('IDE-Fenster nicht gefunden: ' + JSON.stringify(list.map((t) => t.url)));
  const ws = new WebSocket(page.webSocketDebuggerUrl);
  await new Promise((res, rej) => {
    ws.onopen = res;
    ws.onerror = rej;
  });
  let id = 0;
  const pending = new Map();
  const events = [];
  ws.onmessage = (m) => {
    const msg = JSON.parse(m.data);
    if (msg.id && pending.has(msg.id)) {
      const { resolve, reject } = pending.get(msg.id);
      pending.delete(msg.id);
      if (msg.error) reject(new Error(msg.error.message));
      else resolve(msg.result);
    } else if (msg.method) events.push(msg);
  };
  const send = (method, params = {}) =>
    new Promise((resolve, reject) => {
      const i = ++id;
      pending.set(i, { resolve, reject });
      ws.send(JSON.stringify({ id: i, method, params }));
    });
  return { send, events, close: () => ws.close() };
}

async function evaluate(c, expr) {
  const r = await c.send('Runtime.evaluate', { expression: expr, awaitPromise: true, returnByValue: true, userGesture: true });
  if (r.exceptionDetails) throw new Error((r.exceptionDetails.exception && r.exceptionDetails.exception.description) || r.exceptionDetails.text);
  return r.result.value;
}

const MOD = { alt: 1, ctrl: 2, meta: 4, shift: 8 };
const KEYCODES = { F1: 112, F2: 113, F5: 116, F6: 117, F7: 118, F8: 119, F9: 120, F10: 121, F11: 122, Escape: 27, Enter: 13, Tab: 9, Space: 32, ArrowDown: 40, ArrowUp: 38, End: 35, Home: 36, Backspace: 8 };

const [cmd, ...args] = process.argv.slice(2);
const c = await connect();
try {
  if (cmd === 'eval') {
    const v = await evaluate(c, args.join(' '));
    console.log(typeof v === 'string' ? v : JSON.stringify(v, null, 2));
  } else if (cmd === 'reload') {
    // after scripts/build-renderer.mjs: location.reload() may keep the cached bundle
    await c.send('Page.reload', { ignoreCache: true });
    console.log('neu geladen');
  } else if (cmd === 'shot') {
    const r = await c.send('Page.captureScreenshot', { format: 'png' });
    fs.writeFileSync(args[0], Buffer.from(r.data, 'base64'));
    console.log('gespeichert:', args[0]);
  } else if (cmd === 'logs') {
    await c.send('Runtime.enable');
    await c.send('Log.enable');
    await new Promise((r) => setTimeout(r, 400));
    for (const e of c.events) {
      if (e.method === 'Runtime.consoleAPICalled') console.log(`[console.${e.params.type}]`, e.params.args.map((a) => a.value ?? a.description).join(' '));
      else if (e.method === 'Runtime.exceptionThrown') console.log('[exception]', e.params.exceptionDetails.exception?.description || e.params.exceptionDetails.text);
      else if (e.method === 'Log.entryAdded') console.log(`[log.${e.params.entry.level}]`, e.params.entry.text, e.params.entry.url || '');
    }
  } else if (cmd === 'key') {
    const [key, ...mods] = args;
    const modifiers = mods.reduce((m, k) => m | (MOD[k] || 0), 0);
    const code = KEYCODES[key] || key.toUpperCase().charCodeAt(0);
    const base = { modifiers, key: key === 'Space' ? ' ' : key, windowsVirtualKeyCode: code, code: key.length === 1 ? 'Key' + key.toUpperCase() : key };
    await c.send('Input.dispatchKeyEvent', { type: 'rawKeyDown', ...base });
    await c.send('Input.dispatchKeyEvent', { type: 'keyUp', ...base });
  } else if (cmd === 'drop') {
    // drag files from "outside" onto the middle of the window
    const data = { items: [], files: args, dragOperationsMask: 1 };
    const pos = await evaluate(c, '({ x: innerWidth / 2, y: innerHeight / 2 })');
    for (const type of ['dragEnter', 'dragOver', 'drop']) await c.send('Input.dispatchDragEvent', { type, x: pos.x, y: pos.y, data });
  } else if (cmd === 'type') {
    await c.send('Input.insertText', { text: args.join(' ') });
  } else if (cmd === 'click') {
    const rect = await evaluate(c, `(() => { const el = document.querySelector(${JSON.stringify(args[0])}); if (!el) return null; const r = el.getBoundingClientRect(); return { x: r.x + r.width / 2, y: r.y + r.height / 2 }; })()`);
    if (!rect) throw new Error('Element nicht gefunden: ' + args[0]);
    for (const type of ['mousePressed', 'mouseReleased']) await c.send('Input.dispatchMouseEvent', { type, x: rect.x, y: rect.y, button: 'left', clickCount: 1 });
  } else if (cmd === 'clickxy') {
    const [x, y] = args.map(Number);
    for (const type of ['mousePressed', 'mouseReleased']) await c.send('Input.dispatchMouseEvent', { type, x, y, button: 'left', clickCount: 1 });
  } else if (cmd === 'wheel') {
    const [x, y, deltaY] = args.map(Number);
    await c.send('Input.dispatchMouseEvent', { type: 'mouseWheel', x, y, deltaX: 0, deltaY });
  } else if (cmd === 'hover') {
    const [x, y] = args.map(Number);
    await c.send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y });
  } else {
    console.log('Befehle: eval, shot, logs, key, click, clickxy, hover, type, drop');
  }
} finally {
  c.close();
}
