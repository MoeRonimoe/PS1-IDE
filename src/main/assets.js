'use strict';
// Asset pipeline: asset records in ps1project.json -> converted files in build/assets + generated assets.h
const fs = require('fs');
const fsp = fs.promises;
const path = require('path');
const { ensureDir, cIdent, discName, toPosix } = require('./util');
const { decodePng } = require('./convert/png');
const { encodeTim, readTimHeader, halfwordsFor, tpageSpan, rectsOverlap, vramWarnings, VRAM_W, VRAM_H } = require('./convert/tim');
const media = require('./convert/media');
const objconv = require('./convert/obj');
const levelconv = require('./convert/level');
const sf2conv = require('./convert/sf2');
const midiconv = require('./convert/midi');
const { tr, trMark } = require('./i18n');

const CONVERTER_VERSION = 1;
// bump per type when its converter output changes (xa 2: interleaved sectors)
const TYPE_VERSION = { xa: 2 };

const IMAGE_EXT = ['.png', '.jpg', '.jpeg', '.bmp'];
const AUDIO_EXT = ['.wav', '.mp3', '.ogg', '.flac', '.aif', '.aiff', '.m4a', '.opus'];
const VIDEO_EXT = ['.mp4', '.avi', '.mkv', '.mov', '.webm', '.mpg', '.mpeg', '.wmv'];
const MODEL_EXT = ['.obj'];
const SF2_EXT = ['.sf2'];
const MIDI_EXT = ['.mid', '.midi'];

/** Asset types. `passthrough` = source extension that is already in the target format. */
const TYPES = {
  tim: { label: trMark('Bild → TIM'), ext: 'tim', inputs: [...IMAGE_EXT, '.tim'], passthrough: '.tim', embed: true, disc: false },
  vag: { label: trMark('Soundeffekt → VAG'), ext: 'vag', inputs: [...AUDIO_EXT, '.vag'], passthrough: '.vag', embed: true, disc: false },
  xa: { label: trMark('Musik → XA'), ext: 'xa', inputs: [...AUDIO_EXT, '.xa'], passthrough: '.xa', embed: false, disc: true, discOnly: true },
  sfont: { label: trMark('SoundFont (SF2) → Instrumente'), ext: 'sbk', inputs: [...SF2_EXT, '.sbk'], passthrough: '.sbk', embed: true, disc: false },
  midi: { label: trMark('MIDI → Song'), ext: 'sng', inputs: [...MIDI_EXT, '.sng'], passthrough: '.sng', embed: true, disc: false },
  str: { label: trMark('Video → STR'), ext: 'str', inputs: [...VIDEO_EXT, '.str'], passthrough: '.str', embed: false, disc: true, discOnly: true },
  mesh: { label: trMark('3D-Modell (OBJ) → PSM'), ext: 'psm', inputs: [...MODEL_EXT, '.psm'], passthrough: '.psm', embed: true, disc: false },
  level: { label: trMark('Level (OBJ mit Sektoren) → LVL'), ext: 'lvl', inputs: [...MODEL_EXT, '.lvl'], passthrough: '.lvl', embed: true, disc: false },
  raw: { label: trMark('Binärdatei'), ext: null, inputs: [], passthrough: '*', embed: true, disc: false },
};

const DEFAULT_OPTIONS = {
  tim: { bpp: 8, placement: 'auto', x: 320, y: 0, clutX: 0, clutY: 480, transparency: 'alpha', semiTransparent: false, dither: true },
  vag: { rate: 22050, loop: false },
  xa: { rate: 37800, channels: 2, file: 1, channel: 0 },
  sfont: { rate: 22050, presets: 'used', keys: 'all' },
  midi: { bank: '' },
  str: { width: 320, height: 240, fps: 15, speed: 2, rate: 37800, channels: 2, codec: 'v2' },
  mesh: { ...objconv.DEFAULT_MESH_OPTIONS },
  level: { ...levelconv.DEFAULT_LEVEL_OPTIONS },
  raw: {},
};

function suggestType(file) {
  const ext = path.extname(file).toLowerCase();
  if (IMAGE_EXT.includes(ext) || ext === '.tim') return 'tim';
  if (ext === '.vag') return 'vag';
  if (ext === '.xa') return 'xa';
  if (SF2_EXT.includes(ext) || ext === '.sbk') return 'sfont';
  if (MIDI_EXT.includes(ext) || ext === '.sng') return 'midi';
  if (VIDEO_EXT.includes(ext) || ext === '.str') return 'str';
  if (MODEL_EXT.includes(ext) || ext === '.psm') return 'mesh';
  if (ext === '.lvl') return 'level';
  if (AUDIO_EXT.includes(ext)) return 'vag';
  return 'raw';
}

function outExt(asset) {
  return TYPES[asset.type].ext || path.extname(asset.source).slice(1).toLowerCase() || 'bin';
}

function isPassthrough(asset) {
  const t = TYPES[asset.type];
  return t.passthrough === '*' || path.extname(asset.source).toLowerCase() === t.passthrough;
}

/** Symbol base used for objcopy: _binary_<symbol>_start / _end / _size */
function symbolOf(asset) {
  return asset.symbol || cIdent(`${asset.id}_${outExt(asset)}`);
}

function macroOf(asset) {
  return cIdent(asset.id).toUpperCase();
}

/** Create a new asset record for a project-relative source path. */
function createAsset(config, relSource, type = suggestType(relSource)) {
  if (!TYPES[type]) throw new Error(`Unbekannter Asset-Typ: ${type}`);
  const base = cIdent(path.basename(relSource, path.extname(relSource)).toLowerCase());
  const taken = new Set(config.assets.map((a) => a.id));
  let id = base;
  for (let i = 2; taken.has(id); i++) id = `${base}_${i}`;
  const asset = {
    id,
    type,
    source: toPosix(relSource),
    embed: TYPES[type].embed,
    disc: TYPES[type].disc,
    discName: discName(id, TYPES[type].ext || path.extname(relSource).slice(1)),
    options: { ...DEFAULT_OPTIONS[type] },
  };
  return asset;
}

function buildAssetDir(projectDir) {
  return path.join(projectDir, 'build', 'assets');
}

function outputPath(projectDir, asset) {
  if (isPassthrough(asset)) return path.join(projectDir, asset.source);
  return path.join(buildAssetDir(projectDir), `${asset.id}.${outExt(asset)}`);
}

async function readMeta(projectDir, asset) {
  try {
    return JSON.parse(await fsp.readFile(path.join(buildAssetDir(projectDir), `${asset.id}.meta.json`), 'utf8'));
  } catch {
    return null;
  }
}

async function writeMeta(projectDir, asset, meta) {
  await ensureDir(buildAssetDir(projectDir));
  await fsp.writeFile(path.join(buildAssetDir(projectDir), `${asset.id}.meta.json`), JSON.stringify(meta, null, 2));
}

/** Decode any supported image. `fallbackDecoder` (Electron nativeImage) handles JPEG/BMP. */
async function decodeImage(file, fallbackDecoder) {
  const buf = await fsp.readFile(file);
  if (buf.length > 8 && buf.readUInt32BE(0) === 0x89504e47) {
    try {
      return decodePng(buf);
    } catch (err) {
      if (!fallbackDecoder) throw err;
    }
  }
  if (fallbackDecoder) return fallbackDecoder(file);
  throw new Error(tr('{path}: Nur PNG wird ohne die IDE-Oberfläche unterstützt.', { path: path.basename(file) }));
}

// ---------------------------------------------------------------------------------------------
// VRAM allocation for TIMs with placement "auto"
// ---------------------------------------------------------------------------------------------

/**
 * First-fit allocation. Pixel data stays inside one texture page when it fits;
 * CLUTs go to the strip below the framebuffer (y >= 480) first.
 * @param {Array} items [{asset, width, height, bpp}]
 * @param {Array} fixed rects already taken [[x,y,w,h]...]
 */
function allocateVram(items, fixed) {
  const used = fixed.slice();
  const free = (r) => r[0] >= 0 && r[1] >= 0 && r[0] + r[2] <= VRAM_W && r[1] + r[3] <= VRAM_H && !used.some((u) => rectsOverlap(u, r));
  const result = new Map();
  // place large images first: fewer fragmentation problems
  const order = items.slice().sort((a, b) => halfwordsFor(b.width, b.bpp) * b.height - halfwordsFor(a.width, a.bpp) * a.height);
  for (const it of order) {
    const hw = halfwordsFor(it.width, it.bpp);
    const span = tpageSpan(it.bpp);
    let pos = null;
    if (hw <= span && it.height <= 256) {
      // try inside a single texture page
      outer: for (const py of [0, 256]) {
        for (let px = 0; px < VRAM_W; px += 64) {
          for (let y = py; y + it.height <= py + 256; y += 16) {
            for (let x = px; x + hw <= Math.min(px + span, VRAM_W); x += 16) {
              if (free([x, y, hw, it.height])) {
                pos = [x, y];
                break outer;
              }
            }
          }
        }
      }
    }
    if (!pos) {
      outer2: for (let y = 0; y + it.height <= VRAM_H; y += 16) {
        for (let x = 0; x + hw <= VRAM_W; x += 16) {
          if (free([x, y, hw, it.height])) {
            pos = [x, y];
            break outer2;
          }
        }
      }
    }
    if (!pos) throw new Error(tr('Kein Platz im VRAM für {id} ({width}×{height}, {bpp} bpp).', { id: it.asset.id, width: it.width, height: it.height, bpp: it.bpp }));
    used.push([pos[0], pos[1], hw, it.height]);
    let clut = null;
    if (it.bpp !== 16) {
      const cw = it.bpp === 4 ? 16 : 256;
      const rows = [];
      for (let y = 480; y < VRAM_H; y++) rows.push(y);
      for (let y = 479; y >= 0; y--) rows.push(y);
      search: for (const y of rows) {
        for (let x = 0; x + cw <= VRAM_W; x += 16) {
          if (free([x, y, cw, 1])) {
            clut = [x, y];
            break search;
          }
        }
      }
      if (!clut) throw new Error(tr('Kein Platz im VRAM für die CLUT von {id}.', { id: it.asset.id }));
      used.push([clut[0], clut[1], cw, 1]);
    }
    result.set(it.asset.id, { x: pos[0], y: pos[1], clutX: clut ? clut[0] : 0, clutY: clut ? clut[1] : 0 });
  }
  return result;
}

function srcStamp(file) {
  const st = fs.statSync(file);
  return { mtime: Math.floor(st.mtimeMs), size: st.size };
}

/** OBJ files of a vertex animation: none, a numbered sequence next to the source or an explicit list. */
function meshFrameFiles(projectDir, asset) {
  const src = path.join(projectDir, asset.source);
  const frames = asset.options && asset.options.frames;
  if (Array.isArray(frames) && frames.length) return [src, ...frames.map((f) => path.join(projectDir, f)).filter((f) => f !== src)];
  if (frames !== 'sequence') return [src];
  const m = /^(.*?)(\d+)\.obj$/i.exec(path.basename(src));
  if (!m) return [src];
  const dir = path.dirname(src);
  const re = new RegExp('^' + m[1].replace(/[.*+?^${}()|[\]\\]/g, '\\$&') + '(\\d+)\\.obj$', 'i');
  const list = fs
    .readdirSync(dir)
    .map((f) => ({ f, m: re.exec(f) }))
    .filter((x) => x.m)
    .sort((a, b) => Number(a.m[1]) - Number(b.m[1]))
    .map((x) => path.join(dir, x.f));
  return list.length ? list : [src];
}

/** Files a mesh depends on besides its source: frames, MTL files and the texture source. */
function meshDeps(projectDir, asset, config) {
  const src = path.join(projectDir, asset.source);
  const deps = meshFrameFiles(projectDir, asset).filter((f) => f !== src);
  try {
    const text = fs.readFileSync(path.join(projectDir, asset.source), 'utf8');
    for (const m of text.matchAll(/^\s*mtllib\s+(.+?)\s*$/gm)) deps.push(path.join(path.dirname(path.join(projectDir, asset.source)), m[1]));
  } catch {
    /* missing source is reported later */
  }
  const texId = asset.options && asset.options.texture;
  const tex = texId ? config.assets.find((a) => a.id === texId && a.type === 'tim') : null;
  if (tex) deps.push(path.join(projectDir, tex.source));
  return deps;
}

/** Convert an OBJ asset to PSM1. */
async function convertMesh(project, asset, options, out, ctx) {
  const { dir, config } = project;
  const files = meshFrameFiles(dir, asset);
  const frames = [];
  for (const f of files) frames.push(objconv.parseObj(await fsp.readFile(f, 'utf8')));
  const materials = {};
  for (const lib of frames[0].mtllibs) {
    const file = path.join(path.dirname(files[0]), lib);
    if (fs.existsSync(file)) Object.assign(materials, objconv.parseMtl(await fsp.readFile(file, 'utf8')));
  }
  let texture = null;
  if (options.texture) {
    const t = config.assets.find((a) => a.id === options.texture);
    if (!t || t.type !== 'tim') throw new Error(tr('Textur „{texture}“ ist kein Bild-Asset (TIM) dieses Projekts.', { texture: options.texture }));
    const file = path.join(dir, t.source);
    if (isPassthrough(t)) {
      const meta = timMetaFromFile(await fsp.readFile(file));
      texture = { width: meta.width, height: meta.height };
    } else {
      texture = await decodeImage(file, ctx.decodeImage);
    }
  }
  const { buffer, info } = objconv.buildPsm(frames, options, { materials, texture });
  await fsp.writeFile(out, buffer);
  if (files.length > 1) info.frameFiles = files.map((f) => toPosix(path.relative(dir, f)));
  return info;
}

/** Convert an OBJ with one object/group per sector to LVL1 (meshes, collision, PVS). */
async function convertLevel(project, asset, options, out, ctx) {
  const { dir, config } = project;
  const src = path.join(dir, asset.source);
  const obj = objconv.parseObj(await fsp.readFile(src, 'utf8'));
  const materials = {};
  for (const lib of obj.mtllibs) {
    const file = path.join(path.dirname(src), lib);
    if (fs.existsSync(file)) Object.assign(materials, objconv.parseMtl(await fsp.readFile(file, 'utf8')));
  }
  let texture = null;
  if (options.texture) {
    const t = config.assets.find((a) => a.id === options.texture);
    if (!t || t.type !== 'tim') throw new Error(tr('Textur „{texture}“ ist kein Bild-Asset (TIM) dieses Projekts.', { texture: options.texture }));
    const file = path.join(dir, t.source);
    if (isPassthrough(t)) {
      const meta = timMetaFromFile(await fsp.readFile(file));
      texture = { width: meta.width, height: meta.height };
    } else {
      texture = await decodeImage(file, ctx.decodeImage);
    }
  }
  const { buffer, info } = await levelconv.buildLevel(obj, options, { materials, texture, signal: ctx.signal });
  await fsp.writeFile(out, buffer);
  return info;
}

function levelMetaFromFile(buf) {
  const lv = levelconv.readLevel(buf);
  return {
    sectors: lv.sectors.map((s, i) => ({ name: `sektor${i}`, faces: s.faces, vertices: Math.max(0, ...s.chunks.map((c) => (c.mesh.frames[0] || []).length)), chunks: s.chunks.length, radius: s.radius, visible: s.visible.length })),
    faces: lv.sectors.reduce((n, s) => n + s.faces, 0),
    floors: lv.floors.length,
    walls: lv.walls.length,
    warnings: [],
  };
}

/** The songs whose instruments come from this bank (option bank, or no bank and it is the first one). */
function songsOfBank(config, bank) {
  const first = config.assets.find((a) => a.type === 'sfont');
  return config.assets.filter((a) => a.type === 'midi' && (a.options && a.options.bank ? a.options.bank === bank.id : first === bank));
}

/** Notes per instrument of all songs of a bank (for 'used' presets); unreadable songs are skipped. */
async function bankNotes(dir, config, bank, log) {
  const used = new Map();
  for (const song of songsOfBank(config, bank)) {
    if (isPassthrough(song)) continue;
    try {
      for (const [k, notes] of midiconv.usedNotes(await fsp.readFile(path.join(dir, song.source)))) {
        if (!used.has(k)) used.set(k, new Set());
        for (const n of notes) used.get(k).add(n);
      }
    } catch (e) {
      log('  ' + tr('Warnung ({id}): {warning}', { id: song.id, warning: e.message }) + '\n');
    }
  }
  return used;
}

function psmMetaFromFile(buf) {
  const m = objconv.readPsm(buf);
  return { vertices: m.frames[0] ? m.frames[0].length : 0, faces: m.faces.length, frames: m.frames.length, bones: m.bones.map((b, i) => ({ name: `bone${i}`, ...b })), radius: m.radius, warnings: [] };
}

/**
 * Convert every asset whose inputs or options changed.
 * ctx: { tools: {psxavenc}, log(text), decodeImage, signal, force }
 * Returns a list of { asset, file, meta } in project order.
 */
async function processAssets(project, ctx = {}) {
  const { dir, config } = project;
  const log = ctx.log || (() => {});
  await ensureDir(buildAssetDir(dir));
  const fb = (config.vram && config.vram.framebuffer) || [0, 0, 320, 480];
  const reserved = (config.vram && config.vram.reserved) || [];

  // 1) gather sizes of TIM sources and fixed VRAM rects
  const timInfo = new Map();
  const fixed = [fb, ...reserved];
  for (const asset of config.assets) {
    if (asset.type !== 'tim') continue;
    const src = path.join(dir, asset.source);
    if (!fs.existsSync(src)) throw new Error(tr('Asset-Quelle fehlt: {source}', { source: asset.source }));
    if (isPassthrough(asset)) {
      const h = readTimHeader(await fsp.readFile(src));
      fixed.push(h.rect);
      if (h.clutRect) fixed.push(h.clutRect);
      continue;
    }
    const o = { ...DEFAULT_OPTIONS.tim, ...asset.options };
    const stamp = srcStamp(src);
    const meta = await readMeta(dir, asset);
    let width;
    let height;
    if (meta && meta.source && meta.source.mtime === stamp.mtime && meta.source.size === stamp.size && meta.width) {
      ({ width, height } = meta);
    } else {
      const img = await decodeImage(src, ctx.decodeImage);
      ({ width, height } = img);
      timInfo.set(asset.id + ':img', img);
    }
    timInfo.set(asset.id, { asset, width, height, bpp: Number(o.bpp) });
    if (o.placement !== 'auto') {
      fixed.push([o.x, o.y, halfwordsFor(width, Number(o.bpp)), height]);
      if (Number(o.bpp) !== 16) fixed.push([o.clutX, o.clutY, Number(o.bpp) === 4 ? 16 : 256, 1]);
    }
  }
  const autoItems = [...timInfo.entries()]
    .filter(([k, v]) => !k.endsWith(':img') && (v.asset.options.placement || 'auto') === 'auto')
    .map(([, v]) => v);
  const placement = allocateVram(autoItems, fixed);

  // 2) convert
  const results = [];
  for (const asset of config.assets) {
    if (ctx.signal && ctx.signal.aborted) throw new Error(tr('Abgebrochen'));
    const type = TYPES[asset.type];
    if (!type) throw new Error(`Asset ${asset.id}: unbekannter Typ ${asset.type}`);
    const src = path.join(dir, asset.source);
    if (!fs.existsSync(src)) throw new Error(tr('Asset-Quelle fehlt: {source}', { source: asset.source }));
    const out = outputPath(dir, asset);
    const stamp = srcStamp(src);
    let options = { ...DEFAULT_OPTIONS[asset.type], ...asset.options };
    if (asset.type === 'tim' && !isPassthrough(asset) && placement.has(asset.id)) {
      options = { ...options, ...placement.get(asset.id) };
    }
    let deps = (asset.type === 'mesh' || asset.type === 'level') && !isPassthrough(asset) ? meshDeps(dir, asset, config).map((f) => (fs.existsSync(f) ? [toPosix(path.relative(dir, f)), srcStamp(f)] : [f, null])) : undefined;
    if (asset.type === 'sfont' && !isPassthrough(asset) && options.presets !== 'all') {
      deps = songsOfBank(config, asset).map((a) => path.join(dir, a.source)).map((f) => (fs.existsSync(f) ? [toPosix(path.relative(dir, f)), srcStamp(f)] : [f, null]));
    }
    const key = JSON.stringify({ v: TYPE_VERSION[asset.type] || CONVERTER_VERSION, type: asset.type, options, stamp, deps });
    const old = await readMeta(dir, asset);

    if (isPassthrough(asset)) {
      const meta = { key, source: stamp, passthrough: true, size: stamp.size };
      if (asset.type === 'tim') Object.assign(meta, timMetaFromFile(await fsp.readFile(src)));
      if (asset.type === 'str') Object.assign(meta, media.inspectStr(await fsp.readFile(src), guessStrSector(stamp.size)));
      if (asset.type === 'mesh') Object.assign(meta, psmMetaFromFile(await fsp.readFile(src)));
      if (asset.type === 'level') Object.assign(meta, levelMetaFromFile(await fsp.readFile(src)));
      if (asset.type === 'sfont') Object.assign(meta, sf2conv.bankInfo(await fsp.readFile(src)));
      if (asset.type === 'midi') Object.assign(meta, midiconv.songInfo(await fsp.readFile(src)));
      results.push({ asset, file: out, meta });
      continue;
    }

    if (!ctx.force && old && old.key === key && fs.existsSync(out)) {
      results.push({ asset, file: out, meta: old });
      continue;
    }

    log('  ' + tr('Konvertiere {source} → {target}', { source: asset.source, target: path.basename(out) }) + '\n');
    let meta = { key, source: stamp };
    if (asset.type === 'tim') {
      const img = timInfo.get(asset.id + ':img') || (await decodeImage(src, ctx.decodeImage));
      const { buffer, info } = encodeTim(img, options);
      await fsp.writeFile(out, buffer);
      meta = { ...meta, ...info };
      for (const w of info.warnings) log('  ' + tr('Warnung ({id}): {warning}', { id: asset.id, warning: w }) + '\n');
    } else if (asset.type === 'mesh') {
      const info = await convertMesh(project, asset, options, out, ctx);
      meta = { ...meta, ...info };
      for (const w of info.warnings) log('  ' + tr('Warnung ({id}): {warning}', { id: asset.id, warning: w }) + '\n');
    } else if (asset.type === 'level') {
      const info = await convertLevel(project, asset, options, out, ctx);
      meta = { ...meta, ...info };
      const pvs = info.pvs ? tr(', PVS: im Schnitt {avg} von {n} Sektoren sichtbar ({samples} Blickpunkte)', { avg: info.pvs.avg, n: info.sectors.length, samples: info.pvs.samples }) : '';
      log('    ' + tr('{n} Sektoren, {faces} Flächen, {floors} Boden- und {walls} Wandstücke{pvs}, {seconds} s', { n: info.sectors.length, faces: info.faces, floors: info.floors, walls: info.walls, pvs, seconds: (info.ms / 1000).toFixed(1) }) + '\n');
      for (const w of info.warnings) log('  ' + tr('Warnung ({id}): {warning}', { id: asset.id, warning: w }) + '\n');
    } else if (asset.type === 'sfont') {
      const used = options.presets === 'all' ? null : await bankNotes(dir, config, asset, log);
      const { buffer, info } = sf2conv.buildBank(await fsp.readFile(src), options, used);
      await fsp.writeFile(out, buffer);
      meta = { ...meta, ...info };
      log('    ' + tr('{presets} Instrumente, {samples} Samples, {kb} KB Soundspeicher', { presets: info.presets.length, samples: info.samples, kb: Math.round(info.spuBytes / 1024) }) + '\n');
      for (const w of info.warnings) log('  ' + tr('Warnung ({id}): {warning}', { id: asset.id, warning: w }) + '\n');
    } else if (asset.type === 'midi') {
      const { buffer, info } = midiconv.buildSong(await fsp.readFile(src));
      await fsp.writeFile(out, buffer);
      const { used, ...rest } = info;
      meta = { ...meta, ...rest, instruments: [...used.keys()] };
      const bank = config.assets.find((a) => a.type === 'sfont' && (options.bank ? a.id === options.bank : true));
      if (options.bank && !bank) rest.warnings.push(tr('Die Instrumentenbank „{bank}“ gibt es nicht.', { bank: options.bank }));
      log('    ' + tr('{seconds} s, Schleife ab {loop} s, bis zu {notes} Noten gleichzeitig', { seconds: (info.lengthMs / 1000).toFixed(1), loop: (info.loopStartMs / 1000).toFixed(1), notes: info.maxNotes }) + '\n');
      for (const w of rest.warnings) log('  ' + tr('Warnung ({id}): {warning}', { id: asset.id, warning: w }) + '\n');
    } else {
      const exe = ctx.tools && ctx.tools.psxavenc;
      if (!exe) throw new Error(tr('Für {source} wird psxavenc benötigt. Installiere es unter „Toolchain“.', { source: asset.source }));
      const opts = { log: (t) => log('    ' + t), signal: ctx.signal };
      if (asset.type === 'vag') meta = { ...meta, ...(await media.convertVag(exe, src, out, options, opts)) };
      else if (asset.type === 'xa') meta = { ...meta, ...(await media.convertXa(exe, src, out, options, opts)) };
      else if (asset.type === 'str') meta = { ...meta, ...(await media.convertStr(exe, src, out, options, opts)) };
    }
    meta.options = options;
    await writeMeta(dir, asset, meta);
    results.push({ asset, file: out, meta });
  }
  return results;
}

function guessStrSector(size) {
  if (size % 2336 === 0) return 2336;
  if (size % 2352 === 0) return 2352;
  return 2048;
}

function timMetaFromFile(buf) {
  const h = readTimHeader(buf);
  const width = h.bpp === 4 ? h.rect[2] * 4 : h.bpp === 8 ? h.rect[2] * 2 : h.rect[2];
  const meta = { bpp: h.bpp, x: h.rect[0], y: h.rect[1], width, height: h.rect[3], halfwords: h.rect[2] };
  if (h.clutRect) Object.assign(meta, { clutX: h.clutRect[0], clutY: h.clutRect[1] });
  meta.warnings = vramWarnings({ bpp: h.bpp, x: meta.x, y: meta.y, clutX: meta.clutX || 0, clutY: meta.clutY || 0 }, width, meta.height);
  return meta;
}

/**
 * Contents of build/gen/assets.h. discs = { count, base } from builder.discLayout (optional):
 * DISC_COUNT and DISC_VOLUME for ps1lib disc_poll, DISC_<NAME>_CD = the disc a file is on.
 */
function generateHeader(results, discs) {
  const L = [];
  L.push('/* assets.h - generated by PS1 IDE from ps1project.json. Do not edit: changes are overwritten. */');
  L.push('#ifndef PS1IDE_ASSETS_H');
  L.push('#define PS1IDE_ASSETS_H');
  L.push('');
  const embedded = results.filter((r) => r.asset.embed);
  const onDisc = results.filter((r) => r.asset.disc || TYPES[r.asset.type].discOnly);
  if (embedded.length) {
    L.push('/* ---- Assets linked into the EXE ---- */');
    for (const { asset, meta } of embedded) {
      const sym = symbolOf(asset);
      const M = 'ASSET_' + macroOf(asset);
      L.push(`/* ${asset.id}: ${asset.source}${describe(asset, meta)} */`);
      L.push(`extern unsigned long _binary_${sym}_start[];`);
      L.push(`extern unsigned long _binary_${sym}_end[];`);
      L.push(`#define ${M} _binary_${sym}_start`);
      L.push(`#define ${M}_SIZE ((unsigned long)((char *)_binary_${sym}_end - (char *)_binary_${sym}_start))`);
      if (asset.type === 'tim' && meta.width) {
        L.push(`#define ${M}_WIDTH ${meta.width}`);
        L.push(`#define ${M}_HEIGHT ${meta.height}`);
        L.push(`#define ${M}_X ${meta.x}`);
        L.push(`#define ${M}_Y ${meta.y}`);
        if (meta.bpp !== 16) {
          L.push(`#define ${M}_CLUT_X ${meta.clutX}`);
          L.push(`#define ${M}_CLUT_Y ${meta.clutY}`);
        }
      }
      if (asset.type === 'mesh' && meta.faces !== undefined) {
        L.push(`#define ${M}_VERTS ${meta.vertices}`);
        L.push(`#define ${M}_FACES ${meta.faces}`);
        L.push(`#define ${M}_FRAMES ${meta.frames}`);
        L.push(`#define ${M}_RADIUS ${meta.radius}`);
        L.push(`#define ${M}_BONES ${(meta.bones || []).length}`);
        const names = new Set();
        (meta.bones || []).forEach((b, i) => {
          let n = cIdent(b.name).toUpperCase();
          while (names.has(n)) n += '_';
          names.add(n);
          L.push(`#define ${M}_BONE_${n} ${i}`);
        });
      }
      if (asset.type === 'sfont' && meta.presets) {
        L.push(`#define ${M}_SPU ${meta.spuBytes}   /* Byte im Soundspeicher */`);
        L.push(`/* SeqBank bank;  seq_load_bank((const u_char *)${M}, &bank);  (ps1lib seq.h) */`);
        for (const p of meta.presets.slice(0, 48)) L.push(`/*   ${p.bank === 128 ? 'Schlagzeug' : 'Bank ' + p.bank} ${p.program}: ${String(p.name || '').replace(/\*\//g, '').replace(/[^\x20-\x7e]/g, '?')} */`);
      }
      if (asset.type === 'midi' && meta.lengthMs !== undefined) {
        L.push(`#define ${M}_MS ${meta.lengthMs}`);
        L.push(`#define ${M}_LOOP_MS ${meta.loopStartMs}`);
        L.push(`#define ${M}_BPM ${meta.bpm}`);
        const names = new Set();
        (meta.marks || []).forEach((name, i) => {
          let n = cIdent(name).toUpperCase();
          while (names.has(n)) n += '_';
          names.add(n);
          L.push(`#define ${M}_MARK_${n} ${i}`);
        });
        L.push(`/* seq_play((const u_char *)${M}, &bank, 1);  (ps1lib seq.h) */`);
      }
      if (asset.type === 'level' && meta.sectors) {
        L.push(`#define ${M}_SECTORS ${meta.sectors.length}`);
        const names = new Set();
        meta.sectors.forEach((s, i) => {
          let n = cIdent(s.name).toUpperCase();
          while (names.has(n)) n += '_';
          names.add(n);
          L.push(`#define ${M}_SECTOR_${n} ${i}`);
        });
      }
      L.push('');
    }
  }
  if (discs) {
    L.push('/* ---- The CD ---- */');
    L.push(`#define DISC_COUNT ${discs.count}`);
    L.push(`#define DISC_VOLUME "${discs.base}"${discs.count > 1 ? `   /* CD n heisst "${discs.base}_n": disc_poll(DISC_VOLUME) liefert n (ps1lib disc.h) */` : ''}`);
    L.push('');
  }
  if (onDisc.length) {
    L.push('/* ---- Files on the CD (ps1lib disc_find / disc_load, or CdSearchFile) ---- */');
    for (const { asset, meta } of onDisc) {
      const M = macroOf(asset);
      const name = `\\\\${asset.discName};1`;
      L.push(`/* ${asset.id}: ${asset.source}${describe(asset, meta)} */`);
      L.push(`#define DISC_${M} "${name}"`);
      if (discs && discs.count > 1) L.push(`#define DISC_${M}_CD ${Math.max(0, Math.floor(Number(asset.discNumber) || 0))}   /* 0 = auf jeder CD */`);
      if (asset.type === 'xa') {
        const o = asset.options;
        L.push(`#define XA_${M}_FILE ${o.file ?? 1}`);
        L.push(`#define XA_${M}_CHANNEL ${o.channel ?? 0}`);
        L.push(`#define XA_${M}_SECTORS ${meta.sectors || 0}`);
        L.push(`/* XaTrack music = XATRACK_${M};  music_play(&music, 1);  (ps1lib music.h) */`);
        L.push(`#define XATRACK_${M} { "${name}", ${o.file ?? 1}, ${o.channel ?? 0}, ${meta.sectors || 0} }`);
      }
      if (asset.type === 'str') {
        L.push(`#define STR_${M}_WIDTH ${meta.width || asset.options.width}`);
        L.push(`#define STR_${M}_HEIGHT ${meta.height || asset.options.height}`);
        L.push(`#define STR_${M}_FRAMES ${meta.frames || 0}`);
        L.push(`/* VideoFile intro = VIDEO_${M};  video_play(&intro, PADRdown | PADstart);  (ps1lib video.h) */`);
        L.push(`#define VIDEO_${M} { "${name}", ${meta.width || asset.options.width}, ${meta.height || asset.options.height}, ${meta.frames || 0} }`);
        L.push(`/* fuer andere Player (strplay.c): STRFILE intro = STRFILE_${M}; */`);
        L.push(`#define STRFILE_${M} { "${name}", ${meta.width || asset.options.width}, ${meta.height || asset.options.height}, ${meta.frames || 0} }`);
      }
      L.push('');
    }
  }
  L.push('#endif /* PS1IDE_ASSETS_H */');
  L.push('');
  return L.join('\n');
}

function describe(asset, meta) {
  if (asset.type === 'tim' && meta.width) {
    return ` -> TIM ${meta.bpp}bpp ${meta.width}x${meta.height} @ ${meta.x},${meta.y}` + (meta.bpp !== 16 ? ` CLUT ${meta.clutX},${meta.clutY}` : '');
  }
  if (asset.type === 'vag') return ` -> VAG ${asset.options.rate || ''} Hz`;
  if (asset.type === 'sfont' && meta.presets) return ` -> SBK ${meta.presets.length} presets, ${meta.samples} samples, ${Math.round(meta.spuBytes / 1024)} KB SPU`;
  if (asset.type === 'midi' && meta.lengthMs !== undefined) return ` -> SNG ${(meta.lengthMs / 1000).toFixed(1)} s, loop ${(meta.loopStartMs / 1000).toFixed(1)}-${(meta.loopEndMs / 1000).toFixed(1)} s, ${meta.bpm} BPM`;
  if (asset.type === 'xa') return ` -> XA ${asset.options.rate} Hz, ${asset.options.channels} ch, file ${asset.options.file}, channel ${asset.options.channel}` + (meta.seconds ? `, ${meta.seconds} s` : '');
  if (asset.type === 'str') return ` -> STR ${meta.width || asset.options.width}x${meta.height || asset.options.height}, ${meta.frames || '?'} frames`;
  if (asset.type === 'level' && meta.sectors) {
    return ` -> LVL ${meta.sectors.length} sectors, ${meta.faces} faces, ${meta.floors} floors, ${meta.walls} walls`;
  }
  if (asset.type === 'mesh' && meta.faces !== undefined) {
    return ` -> PSM ${meta.faces} faces, ${meta.vertices} vertices` + (meta.frames > 1 ? `, ${meta.frames} frames` : '') + ((meta.bones || []).length ? `, ${meta.bones.length} bones` : '');
  }
  return '';
}

/** VRAM usage map for the UI: framebuffer plus every TIM's pixel and CLUT rect. */
async function vramMap(project) {
  const items = [];
  const fb = (project.config.vram && project.config.vram.framebuffer) || [0, 0, 320, 480];
  items.push({ id: 'framebuffer', kind: 'fb', rect: fb });
  for (const r of (project.config.vram && project.config.vram.reserved) || []) {
    items.push({ id: 'reserviert', kind: 'reserved', rect: r });
  }
  for (const asset of project.config.assets) {
    if (asset.type !== 'tim') continue;
    let meta = await readMeta(project.dir, asset);
    if (isPassthrough(asset)) {
      try {
        meta = timMetaFromFile(await fsp.readFile(path.join(project.dir, asset.source)));
      } catch {
        meta = null;
      }
    }
    if (!meta || meta.x === undefined) continue;
    items.push({ id: asset.id, kind: 'tim', bpp: meta.bpp, rect: [meta.x, meta.y, halfwordsFor(meta.width, meta.bpp), meta.height] });
    if (meta.bpp !== 16 && meta.clutX !== undefined) {
      items.push({ id: asset.id, kind: 'clut', rect: [meta.clutX, meta.clutY, meta.bpp === 4 ? 16 : 256, 1] });
    }
  }
  return items;
}

module.exports = {
  TYPES,
  DEFAULT_OPTIONS,
  IMAGE_EXT,
  AUDIO_EXT,
  VIDEO_EXT,
  MODEL_EXT,
  SF2_EXT,
  MIDI_EXT,
  suggestType,
  createAsset,
  outputPath,
  symbolOf,
  isPassthrough,
  processAssets,
  generateHeader,
  allocateVram,
  decodeImage,
  readMeta,
  vramMap,
};
