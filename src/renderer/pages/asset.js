// Asset editor page: conversion options per type, preview and ready-to-use code.
import { h, icon, formatBytes, debounce } from '../dom.js';
import { api, bus, state, errorMessage } from '../api.js';
import { openPage, closePage, refreshPage, insertIntoLastFile } from '../workbench.js';
import { confirm, toast } from '../dialogs.js';
import { tr, num } from '../i18n.js';

export function openAssetPage(id) {
  openPage('asset:' + id, id, (el) => render(el, id), 'assets');
}

function field(label, control, hint) {
  return h('label', { class: 'field' }, h('span', null, label), control, hint ? h('small', { class: 'muted' }, hint) : null);
}

function select(value, options, onchange) {
  return h('select', { class: 'ui-input', onchange: (e) => onchange(e.target.value) },
    options.map(([v, l]) => h('option', { value: v, selected: String(v) === String(value) }, l)));
}

function number(value, onchange, attrs = {}) {
  return h('input', { class: 'ui-input', type: 'number', value, ...attrs, oninput: (e) => onchange(Number(e.target.value)) });
}

function checkbox(checked, label, onchange) {
  return h('label', { class: 'check' }, h('input', { type: 'checkbox', checked, onchange: (e) => onchange(e.target.checked) }), h('span', null, label));
}

function macroName(id) {
  return id.replace(/[^A-Za-z0-9_]/g, '_').toUpperCase();
}

function usageCode(a) {
  const M = macroName(a.id);
  if (a.type === 'tim' && a.embed) {
    const icon = a.options && Number(a.options.bpp) === 4
      ? `\n/* Bei 16x16 Pixeln auch als Memory-Card-Icon: CardSave s = { "BESLES-99999NAME", "TITEL", (u_long *)ASSET_${M} }; */`
      : '';
    return `static GfxTexture ${a.id}Tex;\ngfx_load_tim(ASSET_${M}, &${a.id}Tex);      /* einmal laden */\ngfx_sprite(&${a.id}Tex, 100, 80, 2);        /* jeden Frame zeichnen */${icon}`;
  }
  if (a.type === 'tim') return `/* Auf der CD als ${a.discName}: mit disc_load(DISC_${M}, buf, sizeof buf) laden (ps1lib disc.h), dann gfx_load_tim() */`;
  if (a.type === 'vag') return `static SoundSample ${a.id}Snd;\nsound_init();                                       /* einmal */\nsound_load_vag((u_char *)ASSET_${M}, &${a.id}Snd);  /* einmal */\nsound_play(&${a.id}Snd, 0, 0x3fff);                  /* abspielen */`;
  if (a.type === 'xa') return `static const XaTrack ${a.id}Track = XATRACK_${M};   /* ps1lib/music.h */\nmusic_init();                     /* einmal */\nmusic_play(&${a.id}Track, 1);     /* 1 = endlos wiederholen */\nmusic_update();                   /* jeden Frame */`;
  if (a.type === 'sfont') return `#include "ps1lib/seq.h"\nstatic SeqBank ${a.id};\nsound_init();                                      /* einmal */\nseq_load_bank((const u_char *)ASSET_${M}, &${a.id});   /* Samples in den Soundspeicher */\n/* die Instrumente (Bank, Programm) stehen in assets.h bei ASSET_${M} */`;
  if (a.type === 'midi') {
    const bank = (a.options && a.options.bank) || (state.project.config.assets.find((x) => x.type === 'sfont') || { id: 'bank' }).id;
    return `#include "ps1lib/seq.h"\nseq_play((const u_char *)ASSET_${M}, &${bank}, 1);   /* 1 = endlos wiederholen */\nseq_update();                                  /* jeden Frame */\n/* im Takt: if (seq_events() & SEQ_EV_BEAT) ...  Marker: seq_mark() == ASSET_${M}_MARK_... */`;
  }
  if (a.type === 'mesh' && a.embed) {
    const tex = a.options.texture ? `\nmesh_set_texture(&${a.id}Mesh, &${a.options.texture}Tex);   /* Textur vorher mit gfx_load_tim laden */` : '';
    const draw = a.options.frames && a.options.frames !== 'none'
      ? `r3d_draw_mesh_anim(&${a.id}Mesh, bild, naechstes, t, &pos, &rot);  /* Vertex-Animation, t = 0..4096 */`
      : a.options.bones
        ? `skel_draw(&${a.id}Skel, &pos, &rot);   /* Bones: siehe Snippet „Skelett-Animation“ */`
        : `r3d_draw_mesh(&${a.id}Mesh, &pos, &rot);         /* jeden Frame */`;
    return `#include "ps1lib/r3d.h"\nstatic Mesh ${a.id}Mesh;\nmesh_load(&${a.id}Mesh, ASSET_${M});              /* einmal */${tex}\n${draw}`;
  }
  if (a.type === 'level' && a.embed) {
    const tex = a.options.texture ? `&${a.options.texture}Tex` : '0';
    return `#include "ps1lib/level.h"\nstatic Level ${a.id};\nlevel_load(&${a.id}, ASSET_${M}, ${tex});   /* einmal; Textur vorher mit gfx_load_tim laden */\nlevel_move(&${a.id}, &body, dx, dz);          /* Bewegung mit Kollision, body.sector = Sektor */\nlevel_draw(&${a.id}, body.sector);            /* jeden Frame: nur die von dort sichtbaren Sektoren */`;
  }
  if (a.type === 'str') return `static const VideoFile ${a.id}Video = VIDEO_${M};   /* ps1lib/video.h, Größe und Bildanzahl automatisch */\nvideo_play(&${a.id}Video, PADRdown | PADstart);    /* X oder START bricht ab */`;
  return a.embed ? `extern: ASSET_${M} (Daten), ASSET_${M}_SIZE (Größe in Byte)` : `/* Auf der CD: DISC_${M} */`;
}

function render(el, id) {
  const project = state.project;
  const original = project && project.config.assets.find((a) => a.id === id);
  if (!original) {
    el.append(h('div', { class: 'page' }, h('p', null, tr('Dieses Asset existiert nicht mehr.'))));
    return;
  }
  const a = JSON.parse(JSON.stringify(original));
  const types = state.assetTypes;
  const preview = h('div', { class: 'asset-preview' }, h('div', { class: 'muted' }, tr('Lade Vorschau …')));
  const status = h('div', { class: 'asset-status muted' });
  let currentId = a.id;

  const save = debounce(async () => {
    try {
      const p = await api('assets:update', { ...a, originalId: currentId });
      state.project = p;
      if (a.id !== currentId) {
        const oldId = currentId;
        currentId = a.id;
        bus.emit('projectUpdated');
        closePage('asset:' + oldId);
        openAssetPage(a.id);
        return;
      }
      bus.emit('projectUpdated');
      status.textContent = tr('Gespeichert. Wird beim nächsten Build konvertiert.');
      codeBox.textContent = usageCode(a);
    } catch (err) {
      status.textContent = errorMessage(err);
    }
  }, 400);

  const discCount = Math.max(1, Math.floor(Number(state.project && state.project.config.disc && state.project.config.disc.count) || 1));
  const set = (path, value) => {
    if (path.startsWith('options.')) a.options[path.slice(8)] = value;
    else a[path] = value;
    save();
  };

  const opts = a.options;
  const typeFields = [];
  if (a.type === 'tim') {
    const manual = opts.placement === 'manual';
    const posFields = h('div', { class: 'grid4', style: { display: manual ? '' : 'none' } },
      field('X (VRAM)', number(opts.x, (v) => set('options.x', v), { min: 0, max: 1023, step: 16 })),
      field('Y (VRAM)', number(opts.y, (v) => set('options.y', v), { min: 0, max: 511 })),
      field('CLUT X', number(opts.clutX, (v) => set('options.clutX', v), { min: 0, max: 1008, step: 16 })),
      field('CLUT Y', number(opts.clutY, (v) => set('options.clutY', v), { min: 0, max: 511 })));
    typeFields.push(
      h('div', { class: 'grid2' },
        field(tr('Farbtiefe'), select(opts.bpp, [[4, tr('4 bpp – 16 Farben (sparsam)')], [8, tr('8 bpp – 256 Farben')], [16, tr('16 bpp – Direktfarbe')]], (v) => set('options.bpp', Number(v)))),
        field(tr('Transparenz'), select(opts.transparency, [['alpha', tr('Alpha-Kanal des Bildes')], ['black', tr('Schwarz = durchsichtig')], ['magenta', tr('Magenta (#FF00FF) = durchsichtig')], ['none', tr('keine')]], (v) => set('options.transparency', v)))),
      h('div', { class: 'grid2' },
        field(tr('VRAM-Platzierung'), select(opts.placement || 'auto', [['auto', tr('Automatisch (empfohlen)')], ['manual', tr('Manuell')]], (v) => { set('options.placement', v); posFields.style.display = v === 'manual' ? '' : 'none'; })),
        h('div', { class: 'checks' },
          checkbox(Boolean(opts.dither), tr('Dithering bei Farbreduktion'), (v) => set('options.dither', v)),
          checkbox(Boolean(opts.semiTransparent), tr('Halbtransparent (STP-Bit)'), (v) => set('options.semiTransparent', v)))),
      posFields,
    );
  } else if (a.type === 'vag') {
    typeFields.push(h('div', { class: 'grid2' },
      field(tr('Abtastrate'), select(opts.rate, [[44100, tr('44100 Hz (beste Qualität)')], [32000, '32000 Hz'], [22050, tr('22050 Hz (empfohlen)')], [11025, tr('11025 Hz (klein)')], [8000, '8000 Hz']], (v) => set('options.rate', Number(v))), tr('Niedriger = weniger Soundspeicher (512 KB gesamt).')),
      h('div', { class: 'checks' }, checkbox(Boolean(opts.loop), tr('In Schleife abspielen'), (v) => set('options.loop', v)))));
  } else if (a.type === 'xa') {
    typeFields.push(h('div', { class: 'grid4' },
      field(tr('Abtastrate'), select(opts.rate, [[37800, '37800 Hz'], [18900, '18900 Hz']], (v) => set('options.rate', Number(v)))),
      field(tr('Kanäle'), select(opts.channels, [[2, tr('Stereo')], [1, tr('Mono')]], (v) => set('options.channels', Number(v)))),
      field('XA-File', number(opts.file, (v) => set('options.file', v), { min: 0, max: 255 })),
      field('XA-Channel', number(opts.channel, (v) => set('options.channel', v), { min: 0, max: 31 }))));
  } else if (a.type === 'sfont' && !/\.sbk$/i.test(a.source)) {
    typeFields.push(
      h('div', { class: 'grid4' },
        field(tr('Abtastrate höchstens'), select(opts.rate, [[44100, tr('44100 Hz (beste Qualität)')], [32000, '32000 Hz'], [22050, tr('22050 Hz (empfohlen)')], [16000, '16000 Hz'], [11025, tr('11025 Hz (klein)')]], (v) => set('options.rate', Number(v))), tr('Niedriger = weniger Soundspeicher (512 KB gesamt).')),
        field(tr('Instrumente'), select(opts.presets || 'used', [['used', tr('nur die aus den MIDI-Songs (empfohlen)')], ['all', tr('alle')]], (v) => set('options.presets', v))),
        field(tr('Tasten'), select(opts.keys || 'all', [['all', tr('alle Tasten')], ['used', tr('nur gespielte Tasten')]], (v) => set('options.keys', v)), tr('Nur gespielte Tasten spart bei großen SoundFonts viel Platz.'))),
      h('small', { class: 'muted' }, tr('Die IDE liest die MIDI-Songs des Projekts, die diese Bank benutzen, und baut nur die Instrumente ein, die darin spielen. Übernommen werden Tastenbereiche, Grundton und Stimmung, Lautstärke, Panorama, Schleifen, die Lautstärke-Hüllkurve (als ADSR des Soundchips) und Exklusiv-Gruppen; Filter, LFOs, Modulatoren und Effekte eines SoundFonts nicht. Gespielt wird mit ps1lib/seq (Snippets unter „Audio“).')),
    );
  } else if (a.type === 'midi' && !/\.sng$/i.test(a.source)) {
    const banks = project.config.assets.filter((x) => x.type === 'sfont');
    typeFields.push(
      h('div', { class: 'grid2' },
        field(tr('Instrumentenbank'), select(opts.bank || '', [['', tr('die erste im Projekt')], ...banks.map((b) => [b.id, b.id])], (v) => set('options.bank', v)), tr('Bestimmt, welche Instrumente die Bank für diesen Song enthält.'))),
      h('small', { class: 'muted' }, tr('Schleife: Marker „loopStart“ und „loopEnd“ im MIDI (oder Controller 111 als Anfang), sonst wiederholt sich das ganze Stück. Andere Marker stehen in assets.h als ASSET_…_MARK_… und melden sich im Spiel mit SEQ_EV_MARK. Übernommen werden Noten, Programmwechsel, Lautstärke (7), Expression (11), Panorama (10), Sustain (64), Pitch Bend samt Bereich, Tempo und Taktart; Kanal 10 ist das Schlagzeug.')),
    );
  } else if (a.type === 'str') {
    const preset = `${opts.width}x${opts.height}`;
    typeFields.push(
      h('div', { class: 'grid4' },
        field(tr('Auflösung'), select(preset, [['320x240', '320 × 240'], ['256x240', '256 × 240'], ['320x224', '320 × 224'], ['160x120', '160 × 120'], ['640x480', tr('640 × 480 (nicht mit ps1lib/video)')]], (v) => { const [w, hh] = v.split('x').map(Number); a.options.width = w; set('options.height', hh); })),
        field(tr('Bilder/s'), select(opts.fps, [[15, '15'], [20, '20'], [24, '24'], [25, '25'], [30, '30']], (v) => set('options.fps', Number(v)))),
        field(tr('CD-Geschwindigkeit'), select(opts.speed, [[2, tr('2× (empfohlen)')], [1, '1×']], (v) => set('options.speed', Number(v)))),
        field(tr('Audio'), select(`${opts.rate}/${opts.channels}`, [['37800/2', tr('37800 Hz Stereo')], ['37800/1', tr('37800 Hz Mono')], ['18900/2', tr('18900 Hz Stereo')], ['18900/1', tr('18900 Hz Mono')]], (v) => { const [r, c] = v.split('/').map(Number); a.options.rate = r; set('options.channels', c); }))),
      h('small', { class: 'muted' }, tr('Höhere Auflösung oder Bildrate braucht mehr Datenrate; 2× CD-Geschwindigkeit erlaubt ca. 300 KB/s. Abspielen mit ps1lib/video (bis 320 × 240).')),
      h('small', { class: 'muted' }, tr('Farben: psxavenc liest jedes Video im vollen Farbbereich (0–255). Normale MP4-Dateien nutzen den TV-Bereich (16–235), dann wirkt Schwarz grau. Abhilfe beim Export, z. B. ffmpeg -i ein.mp4 -vf scale=out_range=pc -pix_fmt yuvj420p aus.mp4')),
    );
  } else if (a.type === 'mesh' && !/\.psm$/i.test(a.source)) {
    const textures = project.config.assets.filter((x) => x.type === 'tim');
    typeFields.push(
      h('div', { class: 'grid4' },
        field(tr('Skalierung'), number(opts.scale, (v) => set('options.scale', v), { min: 0.01, step: 1 }), tr('OBJ-Einheit → PS1-Einheiten')),
        field(tr('Achsen'), select(opts.axis, [['y-up', tr('Y oben (Blender u. a.)')], ['none', tr('unverändert')]], (v) => set('options.axis', v))),
        field(tr('Ursprung'), select(opts.origin, [['keep', tr('wie in der Datei')], ['center', tr('Mittelpunkt')], ['bottom', tr('Mitte, auf dem Boden')]], (v) => set('options.origin', v))),
        field(tr('Textur'), select(opts.texture || '', [['', tr('keine (Materialfarben)')], ...textures.map((t) => [t.id, t.id])], (v) => set('options.texture', v)))),
      h('div', { class: 'grid4' },
        field(tr('Beleuchtung'), select(opts.lighting, [['baked', tr('eingebacken')], ['none', tr('keine')]], (v) => set('options.lighting', v))),
        field(tr('Schattierung'), select(opts.shading, [['smooth', tr('weich (Gouraud)')], ['flat', tr('flach')]], (v) => set('options.shading', v))),
        field(tr('Umgebungslicht %'), number(opts.ambient, (v) => set('options.ambient', v), { min: 0, max: 100 })),
        field(tr('Vertex-Animation'), select(Array.isArray(opts.frames) ? 'list' : opts.frames || 'none',
          [['none', tr('keine')], ['sequence', tr('Bildfolge (name_0001.obj …)')], ...(Array.isArray(opts.frames) ? [['list', tr('Liste ({n} Dateien)', { n: opts.frames.length })]] : [])],
          (v) => { if (v !== 'list') set('options.frames', v); }))),
      h('div', { class: 'grid4' },
        field(tr('Flächen unterteilen'), number(opts.subdivide || 0, (v) => set('options.subdivide', v), { min: 0, step: 50 }), tr('max. Kantenlänge, 0 = aus'))),
      h('div', { class: 'checks' },
        checkbox(Boolean(opts.doubleSided), tr('Beidseitig (keine Rückseiten-Entfernung)'), (v) => set('options.doubleSided', v)),
        checkbox(Boolean(opts.bones), tr('OBJ-Objekte/Gruppen als Bones'), (v) => set('options.bones', v))),
      h('small', { class: 'muted' }, tr('Bildfolge: weitere OBJ-Dateien mit fortlaufender Nummer im selben Ordner werden zu Animationsbildern (gleiche Topologie). Bones: jedes Objekt/jede Gruppe der OBJ wird ein Knochen; die Gelenkpunkte legst du im Code fest. Unterteilen: große Flächen (Böden, Plattformen) werden zu Stücken mit höchstens dieser Kantenlänge – sonst verschwindet eine Fläche ganz, sobald eine Ecke hinter der Kamera liegt, und Texturen verziehen sich stärker.')),
    );
  }

  if (a.type === 'level' && !/\.lvl$/i.test(a.source)) {
    const textures = project.config.assets.filter((x) => x.type === 'tim');
    typeFields.push(
      h('div', { class: 'grid4' },
        field(tr('Skalierung'), number(opts.scale, (v) => set('options.scale', v), { min: 0.01, step: 1 }), tr('OBJ-Einheit → PS1-Einheiten (128 = 1 m)')),
        field(tr('Achsen'), select(opts.axis, [['y-up', tr('Y oben (Blender u. a.)')], ['none', tr('unverändert')]], (v) => set('options.axis', v))),
        field(tr('Textur'), select(opts.texture || '', [['', tr('keine (Materialfarben)')], ...textures.map((t) => [t.id, t.id])], (v) => set('options.texture', v))),
        field(tr('Flächen unterteilen'), number(opts.subdivide || 0, (v) => set('options.subdivide', v), { min: 0, step: 64 }), tr('max. Kantenlänge, 0 = aus'))),
      h('div', { class: 'grid4' },
        field(tr('Beleuchtung'), select(opts.lighting, [['baked', tr('eingebacken')], ['none', tr('keine (Vertex-Farben)')]], (v) => set('options.lighting', v))),
        field(tr('Schattierung'), select(opts.shading, [['smooth', tr('weich (Gouraud)')], ['flat', tr('flach')]], (v) => set('options.shading', v))),
        field(tr('Umgebungslicht %'), number(opts.ambient, (v) => set('options.ambient', v), { min: 0, max: 100 })),
        field(tr('Augenhöhe'), number(opts.eyeHeight, (v) => set('options.eyeHeight', v), { min: 16, step: 8 }), tr('PS1-Einheiten über dem Boden'))),
      h('div', { class: 'grid4' },
        field(tr('Sichtbarkeit'), select(opts.quality, [['fast', tr('schnell')], ['normal', tr('normal')], ['fine', tr('genau')]], (v) => set('options.quality', v)), tr('Blickpunkte und Auflösung')),
        field(tr('Sichtweite'), number(opts.viewDistance || 0, (v) => set('options.viewDistance', v), { min: 0, step: 512 }), tr('0 = unbegrenzt')),
        field(tr('Teilstücke'), number(opts.chunk ?? 1024, (v) => set('options.chunk', v), { min: 0, step: 256 }), tr('Kantenlänge, 0 = ganze Sektoren'))),
      h('div', { class: 'checks' },
        checkbox(opts.pvs !== false, tr('Sichtbarkeit vorberechnen (PVS)'), (v) => set('options.pvs', v)),
        checkbox(Boolean(opts.doubleSided), tr('Beidseitig (keine Rückseiten-Entfernung)'), (v) => set('options.doubleSided', v))),
      h('small', { class: 'muted' }, tr('Jedes Objekt bzw. jede Gruppe der OBJ wird ein Sektor (Raum, Gang, Hof …). Beim Konvertieren rechnet die IDE von vielen Punkten jedes Sektors aus, welche anderen Sektoren man von dort sehen kann; im Spiel werden nur diese gezeichnet. Flächen mit nach oben zeigender Normale sind Boden, steile Flächen Wände. Materialnamen: „collision…“ = unsichtbar, aber fest; „deko…“ = sichtbar, aber nicht fest; durchsichtige Materialien verdecken nichts.')),
    );
  }

  const discOnly = types[a.type] && types[a.type].discOnly;
  const codeBox = h('pre', { class: 'code-box' }, usageCode(a));

  // types that can be made from this source file (e.g. a WAV can become a VAG sound effect or XA music)
  const srcExt = (/\.[^./\\]+$/.exec(a.source) || [''])[0].toLowerCase();
  const typeChoices = Object.entries(types).filter(([k, t]) => k === a.type || k === 'raw' || (t.inputs || []).includes(srcExt));
  const changeType = async (v) => {
    if (v === a.type) return;
    try {
      const defaults = await api('assets:defaults');
      const t = types[v];
      a.type = v;
      a.options = { ...(defaults[v] || {}) };
      a.embed = Boolean(t.embed) && !t.discOnly;
      a.disc = Boolean(t.disc) || Boolean(t.discOnly);
      const ext = t.ext || srcExt.slice(1) || 'BIN';
      a.discName = a.discName.replace(/\.[^.]*$/, '') + '.' + ext.toUpperCase();
      state.project = await api('assets:update', { ...a, originalId: currentId });
      bus.emit('projectUpdated');
      refreshPage('asset:' + currentId);
    } catch (err) {
      status.textContent = errorMessage(err);
    }
  };

  el.append(
    h('div', { class: 'page asset-page' },
      h('div', { class: 'page-head' },
        h('h1', null, a.id),
        h('span', { class: 'chip' }, (types[a.type] || {}).label || a.type),
        h('div', { class: 'spacer' }),
        h('button', { class: 'btn', onclick: () => bus.emit('command', 'convertAssets') }, icon('refresh'), tr('Jetzt konvertieren')),
        h('button', { class: 'btn danger', onclick: async () => {
          if (!(await confirm(tr('Asset entfernen'), tr('{id} aus dem Projekt entfernen? Die Quelldatei bleibt erhalten.', { id: a.id }), tr('Entfernen'), true))) return;
          state.project = await api('assets:remove', currentId);
          bus.emit('projectUpdated');
          closePage('asset:' + currentId);
        } }, icon('trash'), tr('Entfernen'))),
      h('div', { class: 'asset-layout' },
        h('div', { class: 'form' },
          h('div', { class: 'grid2' },
            field(tr('Name (ID im Code)'), h('input', { class: 'ui-input', value: a.id, onchange: (e) => { const v = e.target.value.trim().replace(/[^A-Za-z0-9_]/g, '_'); if (v) set('id', v); } }), tr('Im Code: {names}', { names: `ASSET_${macroName(a.id)} / DISC_${macroName(a.id)}` })),
            field(tr('Quelle'), h('input', { class: 'ui-input', value: a.source, readonly: true }))),
          typeChoices.length > 1
            ? h('div', { class: 'grid2' },
              field(tr('Verwenden als'), select(a.type, typeChoices.map(([k, t]) => [k, t.label]), changeType),
                a.type === 'vag' ? tr('Kurze Effekte liegen im Soundspeicher (SPU). Für lange Musik „Musik → XA“ wählen.') : a.type === 'sfont' ? tr('Die Instrumente liegen im Soundspeicher (SPU), die Songs kommen als MIDI dazu und brauchen nur wenige KB.') : a.type === 'midi' ? tr('Ein Song ist nur eine Notenliste von wenigen KB; die Töne kommen aus einer SoundFont-Bank im Projekt.') : a.type === 'xa' ? tr('XA wird während des Spiels von der CD gestreamt und braucht keinen Soundspeicher. Die IDE verteilt die Sektoren beim Bauen passend auf der CD (Interleaving), abgespielt wird mit ps1lib/music (Snippet „Musik (XA) von CD abspielen“). Auf der CD belegt eine Sekunde Musik etwa 340 KB, unabhängig von der Qualität.') : null))
            : null,
          h('div', { class: 'grid2' },
            h('div', { class: 'checks' },
              checkbox(Boolean(a.embed) && !discOnly, tr('In die EXE einbetten'), (v) => set('embed', v)),
              checkbox(Boolean(a.disc) || discOnly, tr('Als Datei auf die CD'), (v) => set('disc', v))),
            field(tr('Dateiname auf der CD'), h('input', { class: 'ui-input', value: a.discName, maxlength: 12, onchange: (e) => set('discName', e.target.value.toUpperCase()) }), tr('8.3-Format, z. B. INTRO.STR'))),
          discOnly ? h('small', { class: 'muted' }, tr('{type}: wird immer von der CD gestreamt.', { type: (types[a.type] || {}).label })) : null,
          discCount > 1 && (a.disc || discOnly)
            ? h('div', { class: 'grid2' },
              field(tr('Auf CD'), select(a.discNumber || 0, [[0, tr('Auf jeder CD')], ...Array.from({ length: discCount }, (_, i) => [i + 1, tr('Nur auf CD {n}', { n: i + 1 })])], (v) => set('discNumber', Number(v))),
                tr('Das Projekt hat {n} CDs (Projekteinstellungen). Im Code: {name}.', { n: discCount, name: `DISC_${macroName(a.id)}_CD` })))
            : null,
          h('h3', null, tr('Konvertierung')),
          typeFields,
          status,
          h('h3', null, tr('So verwendest du es')),
          codeBox,
          h('div', { class: 'row' },
            h('button', { class: 'btn small', onclick: () => { navigator.clipboard.writeText(codeBox.textContent); toast(tr('Kopiert'), 'success', 1500); } }, tr('Kopieren')),
            h('button', { class: 'btn small', onclick: () => insertIntoLastFile(codeBox.textContent.replace(/[$}\\]/g, '\\$&')) }, tr('In zuletzt geöffnete Datei einfügen'))),
        ),
        preview,
      ),
    ),
  );

  api('assets:preview', currentId).then((p) => {
    preview.textContent = '';
    if (!p.sourceExists) {
      preview.append(h('div', { class: 'warn-box' }, icon('warn'), tr('Quelldatei fehlt: {path}', { path: a.source })));
      return;
    }
    const m = p.meta || {};
    if (a.type === 'tim') {
      const imgs = h('div', { class: 'img-compare' });
      if (p.source) imgs.append(h('figure', null, h('img', { src: p.source, class: 'pixelated' }), h('figcaption', null, tr('Original'))));
      if (p.output) imgs.append(h('figure', null, h('img', { src: p.output, class: 'pixelated' }), h('figcaption', null, `PS1 (${p.tim.bpp} bpp)`)));
      preview.append(imgs);
      if (p.tim) {
        preview.append(h('table', { class: 'kv' },
          h('tr', null, h('td', null, tr('Größe')), h('td', null, `${m.width || p.tim.width} × ${m.height || p.tim.height} px`)),
          h('tr', null, h('td', null, 'VRAM'), h('td', null, `${p.tim.x}, ${p.tim.y}` + (p.tim.bpp !== 16 ? `  ·  CLUT ${p.tim.clutX}, ${p.tim.clutY}` : ''))),
          m.colors !== undefined ? h('tr', null, h('td', null, tr('Farben')), h('td', null, m.reduced ? tr('{from} → {to} (reduziert)', { from: m.sourceColors, to: m.colors }) : `${m.colors}`)) : null,
          m.size ? h('tr', null, h('td', null, tr('Dateigröße')), h('td', null, formatBytes(m.size))) : null));
      } else {
        preview.append(h('div', { class: 'muted' }, tr('Noch nicht konvertiert. Klicke auf „Jetzt konvertieren“ oder baue das Projekt.')));
      }
      for (const w of m.warnings || []) preview.append(h('div', { class: 'warn-box' }, icon('warn'), w));
    } else if (a.type === 'mesh') {
      if (!p.mesh) {
        preview.append(h('div', { class: 'muted' }, tr('Noch nicht konvertiert. Klicke auf „Jetzt konvertieren“ oder baue das Projekt.')));
        return;
      }
      preview.append(meshViewer(p.mesh));
      const rows = [
        [tr('Flächen'), tr('{faces} ({quads} Vierecke, {triangles} Dreiecke)', { faces: m.faces, quads: m.quads ?? '?', triangles: m.triangles ?? '?' })],
        [tr('Vertices'), String(m.vertices)],
      ];
      if (m.textured !== undefined) rows.push([tr('Texturiert'), m.texture ? tr('{n} Flächen, Textur {w} × {h}', { n: m.textured, w: m.texture.width, h: m.texture.height }) : tr('nein')]);
      if (m.frames > 1) rows.push([tr('Animationsbilder'), String(m.frames)]);
      if ((m.bones || []).length) rows.push([tr('Bones'), m.bones.map((b, i) => `${i} ${b.name} (${b.count})`).join(', ')]);
      rows.push([tr('Radius'), String(m.radius)]);
      if (m.bbox) rows.push([tr('Begrenzung'), `${m.bbox[0].join(', ')} … ${m.bbox[1].join(', ')}`]);
      if (m.size || p.size) rows.push([tr('Dateigröße'), formatBytes(m.size || p.size)]);
      preview.append(h('table', { class: 'kv' }, rows.map(([k, v]) => h('tr', null, h('td', null, k), h('td', null, v)))));
      for (const w of m.warnings || []) preview.append(h('div', { class: 'warn-box' }, icon('warn'), w));
    } else if (a.type === 'level') {
      if (!p.level) {
        preview.append(h('div', { class: 'muted' }, tr('Noch nicht konvertiert. Klicke auf „Jetzt konvertieren“ oder baue das Projekt.')));
        return;
      }
      preview.append(levelMap(p.level));
      const rows = [
        [tr('Sektoren'), String(p.level.sectors.length)],
        [tr('Flächen'), String(m.faces ?? p.level.sectors.reduce((n, s) => n + s.faces, 0))],
        [tr('Kollision'), tr('{floors} Bodendreiecke, {walls} Wandstücke', { floors: m.floors ?? p.level.floors.length, walls: m.walls ?? p.level.walls.length }) + (m.grid ? tr(', Raster {w} × {h} ({cell})', { w: m.grid.w, h: m.grid.h, cell: m.grid.cell }) : '')],
      ];
      if (m.pvs) rows.push([tr('Sichtbarkeit'), tr('im Schnitt {avg}, höchstens {max} Sektoren ({samples} Blickpunkte)', { avg: m.pvs.avg, max: m.pvs.max, samples: m.pvs.samples })]);
      if (m.ms) rows.push([tr('Rechenzeit'), `${num(m.ms / 1000, 1)} s`]);
      preview.append(h('table', { class: 'kv' }, rows.map(([k, v]) => h('tr', null, h('td', null, k), h('td', null, v)))));
      const big = (m.sectors || []).filter((s) => s.vertices > 1536);
      if (big.length) preview.append(h('div', { class: 'warn-box' }, icon('warn'), tr('Mehr als 1536 Vertices: {list}', { list: big.map((s) => s.name).join(', ') })));
      for (const w of m.warnings || []) preview.append(h('div', { class: 'warn-box' }, icon('warn'), w));
    } else if (a.type === 'sfont' || a.type === 'midi') {
      if (m.presets === undefined && m.lengthMs === undefined) {
        preview.append(h('div', { class: 'muted' }, tr('Noch nicht konvertiert. Klicke auf „Jetzt konvertieren“ oder baue das Projekt.')));
        return;
      }
      const rows = [];
      if (a.type === 'sfont') {
        rows.push([tr('Instrumente'), m.presets.map((x) => `${x.bank === 128 ? tr('Schlagzeug') : x.bank} ${x.program}${x.name ? ' ' + x.name : ''}`).join(', ') || '–']);
        rows.push([tr('Samples'), tr('{samples} in {zones} Zonen', { samples: m.samples, zones: m.zones })]);
        rows.push([tr('Soundspeicher'), `${formatBytes(m.spuBytes)} · ${tr('{percent} % von 512 KB', { percent: num((m.spuBytes / (512 * 1024)) * 100, 1) })}`]);
      } else {
        rows.push([tr('Länge'), `${num(m.lengthMs / 1000, 1)} s`]);
        rows.push([tr('Schleife'), m.loopMarkers ? tr('{from} s bis {to} s', { from: num(m.loopStartMs / 1000, 1), to: num(m.loopEndMs / 1000, 1) }) : tr('das ganze Stück')]);
        rows.push([tr('Tempo'), tr('{bpm} BPM, {beats} Schläge im Takt', { bpm: m.bpm, beats: m.beatsPerBar })]);
        if (m.maxNotes) rows.push([tr('Noten gleichzeitig'), tr('bis zu {n} (Kanäle: {channels})', { n: m.maxNotes, channels: m.channels })]);
        if ((m.instruments || []).length) rows.push([tr('Instrumente'), m.instruments.map((k) => (k.startsWith('128:') ? tr('Schlagzeug') + ' ' + k.slice(4) : k.replace(':', ' '))).join(', ')]);
        if ((m.marks || []).length) rows.push([tr('Marker'), m.marks.join(', ')]);
      }
      if (m.size) rows.push([tr('Dateigröße'), formatBytes(m.size)]);
      preview.append(h('table', { class: 'kv' }, rows.map(([k, v]) => h('tr', null, h('td', null, k), h('td', null, v)))));
      for (const w of m.warnings || []) preview.append(h('div', { class: 'warn-box' }, icon('warn'), w));
    } else {
      const rows = [];
      if (m.size) rows.push([tr('Größe'), formatBytes(m.size)]);
      if (m.frames) rows.push([tr('Bilder'), `${m.frames} (${num(m.frames / (a.options.fps || 15), 1)} s)`]);
      if (m.width) rows.push([tr('Video'), `${m.width} × ${m.height}`]);
      if (a.type === 'vag' && m.size) rows.push([tr('Soundspeicher'), tr('{percent} % von 512 KB', { percent: num((m.size / (512 * 1024)) * 100, 1) })]);
      preview.append(rows.length ? h('table', { class: 'kv' }, rows.map(([k, v]) => h('tr', null, h('td', null, k), h('td', null, v)))) : h('div', { class: 'muted' }, tr('Noch nicht konvertiert.')));
    }
  }).catch((err) => {
    preview.textContent = errorMessage(err);
  });

  const off = bus.on('assetsConverted', () => refreshPage('asset:' + currentId));
  return off;
}

/** Top-down map of a level: floors per sector, walls; hovering a sector shows what is visible from there. */
function levelMap(lv) {
  const S = 360;
  const canvas = h('canvas', { width: S, height: S, class: 'level-map', title: tr('Maus über einen Sektor: sichtbare Sektoren') });
  const label = h('div', { class: 'muted' }, tr('Maus über einen Sektor bewegen: hell = von dort sichtbar (PVS).'));
  const ctx = canvas.getContext('2d');
  let x0 = Infinity;
  let z0 = Infinity;
  let x1 = -Infinity;
  let z1 = -Infinity;
  for (const f of lv.floors) {
    for (const [x, z] of f.v) {
      x0 = Math.min(x0, x);
      x1 = Math.max(x1, x);
      z0 = Math.min(z0, z);
      z1 = Math.max(z1, z);
    }
  }
  if (!Number.isFinite(x0)) return h('div', { class: 'muted' }, tr('Keine Bodenflächen.'));
  const scale = (S - 16) / Math.max(x1 - x0, z1 - z0, 1);
  // PS1 z points away from the viewer: north (= -OBJ z) up
  const px = (x) => 8 + (x - x0) * scale;
  const pz = (z) => 8 + (z1 - z) * scale;
  const hue = (i) => (i * 137.5) % 360;
  let hover = -1;
  const draw = () => {
    ctx.fillStyle = '#101418';
    ctx.fillRect(0, 0, S, S);
    const vis = hover >= 0 ? new Set(lv.sectors[hover].visible) : null;
    for (const f of lv.floors) {
      const lit = !vis || vis.has(f.s);
      ctx.fillStyle = `hsl(${hue(f.s)}, ${lit ? 45 : 10}%, ${f.s === hover ? 62 : lit ? 42 : 16}%)`;
      ctx.beginPath();
      ctx.moveTo(px(f.v[0][0]), pz(f.v[0][1]));
      ctx.lineTo(px(f.v[1][0]), pz(f.v[1][1]));
      ctx.lineTo(px(f.v[2][0]), pz(f.v[2][1]));
      ctx.closePath();
      ctx.fill();
      ctx.strokeStyle = ctx.fillStyle;
      ctx.lineWidth = 0.6;
      ctx.stroke();
    }
    ctx.strokeStyle = '#e8e2d0';
    ctx.lineWidth = 1.2;
    ctx.beginPath();
    for (const [ax, az, bx, bz] of lv.walls) {
      ctx.moveTo(px(ax), pz(az));
      ctx.lineTo(px(bx), pz(bz));
    }
    ctx.stroke();
  };
  const inside = (f, x, z) => {
    const [a, b, c] = f.v;
    const e = (p, q) => (q[0] - p[0]) * (z - p[1]) - (q[1] - p[1]) * (x - p[0]);
    return e(a, b) >= 0 && e(b, c) >= 0 && e(c, a) >= 0;
  };
  canvas.addEventListener('pointermove', (e) => {
    const r = canvas.getBoundingClientRect();
    const cx = ((e.clientX - r.left) / r.width) * S;
    const cy = ((e.clientY - r.top) / r.height) * S;
    const x = (cx - 8) / scale + x0;
    const z = z1 - (cy - 8) / scale;
    const f = lv.floors.find((fl) => inside(fl, x, z));
    const s = f ? f.s : -1;
    if (s === hover) return;
    hover = s;
    label.textContent = s >= 0 ? tr('{name}: sieht {visible} von {total} Sektoren, {faces} Flächen', { name: lv.sectors[s].name, visible: lv.sectors[s].visible.length, total: lv.sectors.length, faces: lv.sectors[s].faces }) : tr('Maus über einen Sektor bewegen: hell = von dort sichtbar (PVS).');
    draw();
  });
  canvas.addEventListener('pointerleave', () => {
    hover = -1;
    draw();
  });
  draw();
  return h('div', null, canvas, label);
}

/** Small software renderer for PSM meshes: painter's algorithm, baked colours, drag to rotate, plays vertex animation. */
function meshViewer(mesh) {
  const W = 360;
  const H = 280;
  const canvas = h('canvas', { width: W, height: H, class: 'mesh-view', title: tr('Ziehen zum Drehen') });
  const ctx = canvas.getContext('2d');
  let yaw = 0.6;
  let pitch = 0.35;
  let drag = null;
  let auto = true;
  let wire = false;
  canvas.addEventListener('pointerdown', (e) => {
    drag = { x: e.clientX, y: e.clientY, yaw, pitch };
    auto = false;
    canvas.setPointerCapture(e.pointerId);
  });
  canvas.addEventListener('pointermove', (e) => {
    if (!drag) return;
    yaw = drag.yaw + (e.clientX - drag.x) * 0.01;
    pitch = Math.max(-1.5, Math.min(1.5, drag.pitch + (e.clientY - drag.y) * 0.01));
  });
  canvas.addEventListener('pointerup', () => (drag = null));
  canvas.addEventListener('dblclick', () => (wire = !wire));
  const radius = Math.max(1, mesh.radius);
  const dist = radius * 2.6;
  const focal = (H / 2) / Math.tan(0.45);
  const start = performance.now();
  const frame = () => {
    if (!canvas.isConnected) {
      if (performance.now() - start > 2000) return;
      requestAnimationFrame(frame);
      return;
    }
    if (auto) yaw += 0.01;
    const t = (performance.now() - start) / 1000;
    const nf = mesh.frames.length;
    const ft = nf > 1 ? (t * 10) % nf : 0;
    const fa = mesh.frames[Math.floor(ft)];
    const fb = mesh.frames[(Math.floor(ft) + 1) % nf];
    const k = ft - Math.floor(ft);
    const cy = Math.cos(yaw);
    const sy = Math.sin(yaw);
    const cp = Math.cos(pitch);
    const sp = Math.sin(pitch);
    // PS1 axes (y down, z forward): rotate around y, then tilt around x, camera looks along +z
    const pts = fa.map((a, i) => {
      const b = fb[i];
      const x0 = a[0] + (b[0] - a[0]) * k;
      const y0 = a[1] + (b[1] - a[1]) * k;
      const z0 = a[2] + (b[2] - a[2]) * k;
      const x1 = x0 * cy - z0 * sy;
      const z1 = x0 * sy + z0 * cy;
      const y2 = y0 * cp - z1 * sp;
      const z2 = y0 * sp + z1 * cp + dist;
      return [W / 2 + (x1 * focal) / z2, H / 2 + (y2 * focal) / z2, z2];
    });
    const list = [];
    for (const f of mesh.faces) {
      const q = f.v.map((i) => pts[i]);
      const nclip = (q[1][0] - q[0][0]) * (q[2][1] - q[0][1]) - (q[1][1] - q[0][1]) * (q[2][0] - q[0][0]);
      if (nclip <= 0 && !(f.flags & 8) && !wire) continue;
      list.push({ f, q, z: q.reduce((s, p) => s + p[2], 0) / q.length });
    }
    list.sort((p1, p2) => p2.z - p1.z);
    ctx.fillStyle = '#1b1d23';
    ctx.fillRect(0, 0, W, H);
    for (const { f, q } of list) {
      const c = f.col.reduce((s, x) => [s[0] + x[0], s[1] + x[1], s[2] + x[2]], [0, 0, 0]).map((x) => Math.round(x / f.col.length));
      ctx.beginPath();
      // PS1 quad order 0 1 3 2 around the outline
      const outline = q.length === 4 ? [q[0], q[1], q[3], q[2]] : q;
      outline.forEach((p, i) => (i ? ctx.lineTo(p[0], p[1]) : ctx.moveTo(p[0], p[1])));
      ctx.closePath();
      if (wire) {
        ctx.strokeStyle = `rgb(${c[0]},${c[1]},${c[2]})`;
        ctx.stroke();
      } else {
        ctx.fillStyle = `rgb(${c[0]},${c[1]},${c[2]})`;
        ctx.fill();
        ctx.strokeStyle = ctx.fillStyle;
        ctx.lineWidth = 0.6;
        ctx.stroke();
      }
    }
    requestAnimationFrame(frame);
  };
  requestAnimationFrame(frame);
  return h('figure', { class: 'mesh-figure' }, canvas, h('figcaption', null, tr('Vorschau mit eingebackenen Farben – ziehen zum Drehen, Doppelklick: Drahtgitter')));
}
