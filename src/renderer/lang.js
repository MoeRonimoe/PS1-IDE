// C language support: PSYQ/ps1lib completions, hover, signature help and smart snippet insertion.
import { monaco } from './workbench.js';
import { api, state, bus, errorMessage, projectSnippets } from './api.js';
import { confirm, toast } from './dialogs.js';
import { planSnippet, chainModules, expandPlaceholders } from './snippet-plan.js';

const LIB_HEADERS = {
  gfx: 'ps1lib/gfx.h', pad: 'ps1lib/pad.h', menu: 'ps1lib/menu.h', sound: 'ps1lib/sound.h',
  r3d: 'ps1lib/r3d.h', skel: 'ps1lib/skel.h', hud: 'ps1lib/hud.h', music: 'ps1lib/music.h', video: 'ps1lib/video.h', card: 'ps1lib/card.h',
  disc: 'ps1lib/disc.h', stage: 'ps1lib/stage.h', pano: 'ps1lib/pano.h', level: 'ps1lib/level.h',
};
// keep in sync with MODULE_DEPS in src/main/project.js
const MODULE_DEPS = { sdk: [], gfx: ['sdk'], pad: ['sdk'], menu: ['gfx', 'pad'], sound: ['sdk'], r3d: ['gfx'], skel: ['r3d', 'gfx'], hud: ['gfx'], music: ['sound'], video: ['gfx', 'pad', 'music'], card: ['sdk'], disc: ['sdk'], stage: ['r3d', 'disc'], pano: ['r3d'], level: ['r3d'] };

let index = { functions: [], macros: [], types: [] };
let byName = new Map();
let assetMacros = [];

/** ps1lib API (documented here so hover works even before the module is in the project). */
const PS1LIB = [
  ['gfx_init', 'void', 'int pal', 'Grafik initialisieren: Double-Buffer, Ordering Table, Debug-Font. pal: 0 = NTSC, 1 = PAL.', 'ps1lib/gfx.h'],
  ['gfx_set_clear_color', 'void', 'u_char r, u_char g, u_char b', 'Hintergrundfarbe, mit der jeder Frame gelöscht wird.', 'ps1lib/gfx.h'],
  ['gfx_frame_end', 'void', 'void', 'Frame abschließen: zeichnen, auf VSync warten, Puffer tauschen.', 'ps1lib/gfx.h'],
  ['gfx_ot', 'u_long *', 'void', 'Ordering Table des aktuellen Frames (für eigene Primitive mit addPrim).', 'ps1lib/gfx.h'],
  ['gfx_alloc', 'void *', 'int size', 'Speicher für ein Primitive im aktuellen Frame reservieren.', 'ps1lib/gfx.h'],
  ['gfx_frame_count', 'int', 'void', 'Anzahl der bisher gezeichneten Frames.', 'ps1lib/gfx.h'],
  ['gfx_text_open', 'int', 'int x, int y, int w, int h', 'Eigenen Textbereich öffnen; Rückgabe = Stream-ID für FntPrint(id, …).', 'ps1lib/gfx.h'],
  ['gfx_load_tim', 'int', 'u_long *tim, GfxTexture *tex', 'TIM aus dem Speicher (z. B. ASSET_PLAYER) in den VRAM laden.', 'ps1lib/gfx.h'],
  ['gfx_load_image', 'void', 'RECT *rect, u_long *data', 'Pixeldaten in den VRAM kopieren und warten (wie LoadImage + DrawSync). Mit PSn00bSDK für jede Bildgröße sicher: LoadImage schickt dort sonst bei manchen Größen Bytes hinter den Daten mit.', 'ps1lib/gfx.h'],
  ['gfx_rect', 'void', 'int x, int y, int w, int h, u_char r, u_char g, u_char b, int z', 'Einfarbiges Rechteck. z: 0 = vorne.', 'ps1lib/gfx.h'],
  ['gfx_rect_alpha', 'void', 'int x, int y, int w, int h, u_char r, u_char g, u_char b, int z', 'Halbtransparentes Rechteck (50 %).', 'ps1lib/gfx.h'],
  ['gfx_sprite', 'void', 'const GfxTexture *t, int x, int y, int z', 'Textur 1:1 als Sprite zeichnen.', 'ps1lib/gfx.h'],
  ['gfx_sprite_part', 'void', 'const GfxTexture *t, int x, int y, int u, int v, int w, int h, int z', 'Ausschnitt einer Textur zeichnen (Spritesheets).', 'ps1lib/gfx.h'],
  ['gfx_sprite_scaled', 'void', 'const GfxTexture *t, int x, int y, int w, int h, u_char r, u_char g, u_char b, int z', 'Skaliert und eingefärbt zeichnen (128 = Originalfarbe).', 'ps1lib/gfx.h'],
  ['pad_init', 'void', 'void', 'Controller initialisieren.', 'ps1lib/pad.h'],
  ['pad_update', 'void', 'void', 'Controller einlesen, einmal pro Frame aufrufen.', 'ps1lib/pad.h'],
  ['pad_held', 'int', 'int port, u_short mask', 'Taste wird gehalten.', 'ps1lib/pad.h'],
  ['pad_pressed', 'int', 'int port, u_short mask', 'Taste wurde in diesem Frame gedrückt.', 'ps1lib/pad.h'],
  ['pad_released', 'int', 'int port, u_short mask', 'Taste wurde in diesem Frame losgelassen.', 'ps1lib/pad.h'],
  ['pad_repeat', 'int', 'int port, u_short mask', 'Gedrückt mit Tastenwiederholung (für Menüs).', 'ps1lib/pad.h'],
  ['menu_init', 'void', 'Menu *m, const char *title, const MenuItem *items, int count, int x, int y, int w', 'Menü einrichten (einmal).', 'ps1lib/menu.h'],
  ['menu_update', 'int', 'Menu *m', 'Eingabe auswerten. Rückgabe: Index des gewählten Eintrags, MENU_NONE oder MENU_BACK.', 'ps1lib/menu.h'],
  ['menu_draw', 'void', 'Menu *m', 'Menü zeichnen (jeden Frame).', 'ps1lib/menu.h'],
  ['sound_init', 'void', 'void', 'Soundchip (SPU) initialisieren.', 'ps1lib/sound.h'],
  ['sound_load_vag', 'int', 'const u_char *vag, SoundSample *out', 'VAG-Sample in den Soundspeicher laden.', 'ps1lib/sound.h'],
  ['sound_play', 'void', 'const SoundSample *s, int voice, int volume', 'Sample auf Stimme 0–23 abspielen (Lautstärke bis 0x3fff).', 'ps1lib/sound.h'],
  ['sound_stop', 'void', 'int voice', 'Stimme stoppen.', 'ps1lib/sound.h'],
  ['music_init', 'void', 'void', 'CD-Laufwerk und XA-Wiedergabe vorbereiten (ruft sound_init mit auf).', 'ps1lib/music.h'],
  ['music_play', 'int', 'const XaTrack *t, int loop', 'XA-Musik von der CD starten. loop = 1: endlos wiederholen. Track mit XATRACK_<NAME> aus assets.h anlegen.', 'ps1lib/music.h'],
  ['music_update', 'void', 'void', 'Einmal pro Bild aufrufen: erkennt das Ende des Stücks und springt zum Anfang zurück.', 'ps1lib/music.h'],
  ['music_stop', 'void', 'void', 'Musik anhalten (vor dem Laden von Dateien von der CD aufrufen).', 'ps1lib/music.h'],
  ['music_pause', 'void', 'void', 'Musik pausieren, music_resume setzt an derselben Stelle fort.', 'ps1lib/music.h'],
  ['music_resume', 'void', 'void', 'Pausierte Musik fortsetzen.', 'ps1lib/music.h'],
  ['music_volume', 'void', 'int volume', 'Musiklautstärke 0–0x3fff.', 'ps1lib/music.h'],
  ['music_playing', 'int', 'void', '1, solange Musik läuft.', 'ps1lib/music.h'],
  ['music_position', 'long', 'void', 'Gespielte Sektoren seit dem Start des Stücks.', 'ps1lib/music.h'],
  ['music_time', 'long', 'void', 'Zeit im laufenden Stück in Millisekunden, aus der Position des CD-Laufwerks (zwischen zwei Messungen mit dem Bildzähler fortgeschrieben). Bleibt 0, bis die CD wirklich liest, läuft nie rückwärts und steht bei Pause still. Die Uhr für Rhythmusspiele und Zwischensequenzen im Takt.', 'ps1lib/music.h'],
  ['video_play', 'int', 'const VideoFile *v, int skipButtons', 'STR-Video von der CD abspielen (wartet bis zum Ende). skipButtons z. B. PADRdown | PADstart bricht ab. Ergebnis: VIDEO_DONE, VIDEO_SKIPPED oder VIDEO_NOT_FOUND. Video mit VIDEO_<NAME> aus assets.h anlegen.', 'ps1lib/video.h'],
  ['card_init', 'void', 'void', 'Memory-Card-Treiber starten (einmal, nach pad_init).', 'ps1lib/card.h'],
  ['card_save', 'int', 'int slot, const CardSave *s, const void *data, int size', 'Spielstand speichern (legt die Datei bei Bedarf an). Ergebnis CARD_OK oder ein Fehlercode, Text dazu mit card_message().', 'ps1lib/card.h'],
  ['card_load', 'int', 'int slot, const CardSave *s, void *data, int size', 'Spielstand laden. CARD_NOT_FOUND = noch nichts gespeichert, CARD_NO_CARD = keine Karte.', 'ps1lib/card.h'],
  ['card_exists', 'int', 'int slot, const CardSave *s', '1, wenn der Spielstand auf der Karte liegt.', 'ps1lib/card.h'],
  ['card_free_blocks', 'int', 'int slot', 'Freie Blöcke auf der Karte (0..15) oder ein Fehlercode < 0.', 'ps1lib/card.h'],
  ['card_format', 'int', 'int slot', 'Karte formatieren - löscht ALLE Spielstände darauf. Für CARD_UNFORMATTED, nur nach Rückfrage.', 'ps1lib/card.h'],
  ['card_message', 'const char *', 'int result', 'Kurzer Text zu einem Ergebnis von card_save/card_load (für FntPrint).', 'ps1lib/card.h'],
  ['disc_init', 'void', 'void', 'CD-Laufwerk für disc_load vorbereiten (einmal beim Start; music_init macht das auch).', 'ps1lib/disc.h'],
  ['disc_find', 'int', 'const char *name, CdlFILE *fp', 'Datei im Verzeichnis der CD suchen wie CdSearchFile, merkt aber einen CD-Wechsel. 1 = gefunden (fp->pos, fp->size).', 'ps1lib/disc.h'],
  ['disc_poll', 'int', 'const char *volume', 'Welche CD liegt im Laufwerk? Einmal pro Bild aufrufen, wartet nie. volume = DISC_VOLUME aus assets.h. Liefert die Nummer der CD (1, 2, …), DISC_NONE, DISC_OTHER oder DISC_OPEN. Musik vorher anhalten.', 'ps1lib/disc.h'],
  ['disc_number', 'int', 'const char *volume', 'Wie disc_poll, wartet aber auf die Antwort. Für den Start: mit welcher CD wurde gebootet?', 'ps1lib/disc.h'],
  ['disc_changed', 'void', 'void', 'Verzeichnis der CD beim nächsten disc_find neu lesen (disc_poll macht das selbst).', 'ps1lib/disc.h'],
  ['disc_size', 'long', 'const char *name', 'Größe einer Datei auf der CD in Bytes oder DISC_NOT_FOUND.', 'ps1lib/disc.h'],
  ['disc_load', 'long', 'const char *name, void *buf, long bufBytes', 'Datei von der CD laden (z. B. DISC_LEVEL aus assets.h). Puffer mit DISC_BUFFER_WORDS(bytes) anlegen. Liefert die Größe oder < 0.', 'ps1lib/disc.h'],
  ['stage_init', 'void', 'const Stage *s, u_long *pool, long poolBytes', 'Kulisse aus Blender (level.h) vorbereiten; pool nimmt die Kamerabilder eines Raums auf (LEVEL_POOL_WORDS).', 'ps1lib/stage.h'],
  ['stage_load_room', 'int', 'int room', 'Alle Kamerabilder eines Raums von der CD laden. 0 = ok, < 0 = Fehler (DISC_…).', 'ps1lib/stage.h'],
  ['stage_set_camera', 'void', 'int cam', 'Feste Kamera einstellen: Hintergrundbild in den VRAM, r3d-Kamera und Brennweite setzen.', 'ps1lib/stage.h'],
  ['stage_follow', 'int', 'const VECTOR *pos', 'Kamera nach der Kamerazone unter pos wählen. 1 = Kameraschnitt.', 'ps1lib/stage.h'],
  ['stage_draw', 'void', 'void', 'Hintergrundbild und Verdecker in die Ordering Table einsortieren.', 'ps1lib/stage.h'],
  ['stage_floor', 'int', 'long x, long y, long z, long *floorY', 'Boden unter (x, z) suchen, der y am nächsten liegt. 1 = gefunden.', 'ps1lib/stage.h'],
  ['stage_move', 'int', 'VECTOR *pos, long dx, long dz, int r', 'Figur mit Radius r über den Boden bewegen, gleitet an Kanten. 0 = frei, 1 = Kante, 2 = blockiert.', 'ps1lib/stage.h'],
  ['stage_trigger', 'int', 'const VECTOR *pos', 'Auslöser (LEVEL_TRIG_…) unter pos oder -1.', 'ps1lib/stage.h'],
  ['stage_door', 'int', 'const VECTOR *pos', 'Ziel-Marke (LEVEL_MARK_…) der Tür unter pos oder -1.', 'ps1lib/stage.h'],
  ['stage_mark', 'const StageMark *', 'int id', 'Marke aus Blender (Empty): Position, Blickrichtung und Raum.', 'ps1lib/stage.h'],
  ['stage_debug', 'void', 'int what', 'Hilfslinien: 1 = Boden, 2 = Kamerazonen, 4 = Auslöser und Türen.', 'ps1lib/stage.h'],
  ['r3d_camera_matrix', 'void', 'const MATRIX *view', 'Welt→Kamera-Matrix direkt setzen (z. B. feste Kamera aus Blender).', 'ps1lib/r3d.h'],
  ['pano_init', 'int', 'Pano *p, u_long *tim, int bands, int horizonRow', 'Rundum-Panorama laden: TIM mit bands Bändern untereinander, horizonRow = Zeile des Horizonts im Band. 0 = ok.', 'ps1lib/pano.h'],
  ['pano_projection', 'int', 'const Pano *p', 'Brennweite für r3d_set_projection, bei der Panorama und 3D-Szene gleich schnell drehen (Breite / 2π).', 'ps1lib/pano.h'],
  ['pano_draw', 'void', 'Pano *p', 'Panorama passend zur aktuellen r3d-Kamera ganz hinten in die OT legen (nach dem Setzen der Kamera).', 'ps1lib/pano.h'],
  ['pano_fill_colors', 'void', 'Pano *p, u_char tr, u_char tg, u_char tb, u_char br, u_char bg, u_char bb', 'Farben über und unter dem Bild festlegen (sonst Mittel der obersten/untersten Zeile).', 'ps1lib/pano.h'],
  ['pano_horizon_y', 'int', 'void', 'Höhe des Horizonts auf dem Bildschirm für die aktuelle Kamera.', 'ps1lib/pano.h'],
  ['level_load', 'int', 'Level *l, u_long *data, const GfxTexture *tex', 'Level-Asset (OBJ mit Sektoren, z. B. ASSET_KARTE) laden. tex = Textur aller Sektoren oder 0. 0 = ok.', 'ps1lib/level.h'],
  ['level_draw', 'int', 'Level *l, int sector', 'Nur die Sektoren zeichnen, die man von sector aus sehen kann (PVS). sector < 0: alle. Liefert die Flächenzahl.', 'ps1lib/level.h'],
  ['level_sector_visible', 'int', 'const Level *l, int from, int to', 'Ist von Sektor from aus etwas in Sektor to sichtbar? (vorberechnet) – z. B. Gegner nur dann zeichnen.', 'ps1lib/level.h'],
  ['level_floor', 'int', 'const Level *l, long x, long z, long ymin, long *floorY', 'Höchster Boden unter (x, z), der nicht über ymin liegt (y nach unten). Liefert den Sektor oder -1.', 'ps1lib/level.h'],
  ['level_sector_at', 'int', 'const Level *l, const VECTOR *feet', 'Sektor unter einem Fußpunkt oder -1.', 'ps1lib/level.h'],
  ['level_place', 'void', 'const Level *l, LevelBody *b', 'Figur auf den Boden unter b->pos stellen.', 'ps1lib/level.h'],
  ['level_move', 'void', 'const Level *l, LevelBody *b, long dx, long dz', 'Figur bewegen: gleitet an Wänden entlang, geht Stufen bis b->step hinauf, fällt über Kanten. Setzt b->sector.', 'ps1lib/level.h'],
  ['level_raycast', 'int', 'const Level *l, const VECTOR *a, const VECTOR *b, VECTOR *hit', 'Strecke a → b gegen Wände, Böden und Decken. 1 = getroffen, *hit = Trefferpunkt (darf 0 sein).', 'ps1lib/level.h'],
  ['level_line_of_sight', 'int', 'const Level *l, const VECTOR *a, const VECTOR *b', 'Freie Sicht von a nach b? (Makro: !level_raycast)', 'ps1lib/level.h'],
  ['r3d_set_near', 'void', 'int z', 'Nahebene: Flächen mit einer Ecke näher als z fallen weg (Standard 16), außer mit r3d_set_clip(1).', 'ps1lib/r3d.h'],
  ['r3d_set_clip', 'void', 'int on', 'Flächen an der Nahebene und am Bildrand zuschneiden statt weglassen (Ego-Perspektive, enge Räume). Kostet etwas Rechenzeit.', 'ps1lib/r3d.h'],
  ['r3d_projection', 'int', 'void', 'Aktuelle Brennweite (r3d_set_projection).', 'ps1lib/r3d.h'],
  ['r3d_set_shade', 'void', 'int amount, u_char r, u_char g, u_char b', 'Dunkelt alles danach Gezeichnete gleichmäßig ab, unabhängig von der Tiefe: amount/4096 Richtung Farbe (r, g, b). Z. B. Figuren im Schatten: r3d_set_shade(2600, 4, 6, 14). Ersetzt den Nebel, 0 schaltet aus.', 'ps1lib/r3d.h'],
  ['r3d_set_center', 'void', 'int x, int y', 'Bildmitte der Projektion (Standard 160, 120). Z. B. für ein 3D-Bild über einer HUD-Leiste: r3d_set_center(160, 96). Zuschneiden und Sichtprüfung richten sich danach.', 'ps1lib/r3d.h'],
  ['r3d_ot_index', 'int', 'int depth', 'OT-Eintrag für eine Kameratiefe (2D-Sprites zwischen 3D-Flächen einsortieren).', 'ps1lib/r3d.h'],
  ['r3d_set_ot_range', 'void', 'int first, int last', 'Bereich der OT, in den die folgenden Flächen kommen. Z. B. die Waffe in der Ego-Perspektive vor allem anderen: r3d_set_ot_range(2, R3D_OT_FIRST - 1), zeichnen, dann r3d_set_ot_range(R3D_OT_FIRST, GFX_OT_LEN - 2).', 'ps1lib/r3d.h'],
].map(([name, ret, params, doc, header]) => ({ name, ret, params, doc, header, lib: true }));

/** Short German notes for the most used PSYQ functions (shown in hover). */
const PSYQ_DOCS = {
  ResetGraph: 'Setzt die GPU zurück. 0 = kompletter Reset (am Programmstart).',
  SetDefDispEnv: 'Standard-Anzeigebereich festlegen (welcher VRAM-Ausschnitt angezeigt wird).',
  SetDefDrawEnv: 'Standard-Zeichenbereich festlegen.',
  PutDispEnv: 'Anzeigebereich aktivieren.',
  PutDrawEnv: 'Zeichenbereich aktivieren (löscht ihn, wenn isbg = 1).',
  DrawSync: 'Wartet, bis die GPU alle Zeichenbefehle ausgeführt hat (0 = warten).',
  VSync: 'Wartet auf den nächsten vertikalen Bildaufbau (0 = warten).',
  DrawOTag: 'Zeichnet alle Primitive einer Ordering Table.',
  ClearOTagR: 'Leert eine Ordering Table (rückwärts verkettet, für DrawOTag(&ot[len-1])).',
  FntLoad: 'Lädt den Debug-Font in den VRAM.',
  FntOpen: 'Öffnet einen Textbereich (max. 8, zusammen max. 1024 Zeichen).',
  FntPrint: 'Gibt Text in einen Textbereich aus (printf-ähnlich). Optional erst die Stream-ID.',
  FntFlush: 'Zeichnet den gesammelten Text.',
  LoadImage: 'Kopiert Pixeldaten aus dem RAM in den VRAM.',
  PadInit: 'Initialisiert die einfache Controller-Abfrage (libetc).',
  PadRead: 'Liest beide Controller. Controller 1 = untere 16 Bit, Controller 2 = obere 16 Bit.',
  CdInit: 'Initialisiert das CD-Laufwerk.',
  CdSearchFile: 'Sucht eine Datei auf der CD, z. B. "\\\\DATA.BIN;1".',
  CdRead: 'Liest Sektoren von der CD (asynchron, mit CdReadSync warten).',
  SpuInit: 'Initialisiert den Soundchip.',
  SpuSetKey: 'Startet (SpuOn) oder stoppt (SpuOff) Stimmen.',
  OpenTIM: 'Öffnet TIM-Daten im Speicher zum Lesen mit ReadTIM.',
  ReadTIM: 'Liest die Infos (Position, CLUT) einer TIM-Datei.',
  GetTPage: 'Berechnet die Texture-Page-ID aus Farbtiefe, Mischmodus und VRAM-Position.',
  GetClut: 'Berechnet die CLUT-ID aus der VRAM-Position.',
  RotMatrix: 'Erzeugt eine Rotationsmatrix aus Winkeln (4096 = 360°).',
  TransMatrix: 'Setzt den Verschiebungsanteil einer Matrix.',
  SetRotMatrix: 'Lädt die Rotationsmatrix in die GTE.',
  SetTransMatrix: 'Lädt den Verschiebungsvektor in die GTE.',
  RotTransPers: 'Transformiert einen 3D-Punkt und projiziert ihn auf den Bildschirm (GTE).',
  InitGeom: 'Initialisiert die Geometrie-Einheit (GTE).',
  SetGeomOffset: 'Bildschirmmitte für die Projektion.',
  SetGeomScreen: 'Abstand zur Projektionsebene (Brennweite).',
};

function signature(f) {
  return `${f.ret} ${f.name}(${f.params || 'void'})`;
}

/** ps1lib functions (the library builds with both SDKs) */
function ps1libFunctions() {
  return PS1LIB;
}

function rebuildLookup() {
  byName = new Map();
  for (const f of [...index.functions, ...ps1libFunctions()]) byName.set(f.name, { kind: 'function', ...f });
  for (const m of index.macros) if (!byName.has(m.name)) byName.set(m.name, { kind: 'macro', ...m });
  for (const t of index.types) if (!byName.has(t.name)) byName.set(t.name, { kind: 'type', ...t });
}

export async function loadIndex() {
  try {
    index = await api('psyq:index');
  } catch {
    index = { functions: [], macros: [], types: [] };
  }
  state.psyq = index;
  rebuildLookup();
}

export async function loadAssetMacros() {
  assetMacros = [];
  if (!state.project) return;
  try {
    const header = await api('assets:header');
    if (!header) return;
    const re = /^#define\s+((?:ASSET|DISC|STR|STRFILE)_\w+)\s+(.*)$/gm;
    let m;
    while ((m = re.exec(header))) assetMacros.push({ name: m[1], value: m[2] });
  } catch {
    /* no header yet */
  }
}

// ------------------------------------------------------------------------------------------
// snippet insertion helpers
// ------------------------------------------------------------------------------------------

function escapeSnippet(text) {
  return text.replace(/\\/g, '\\\\').replace(/\$/g, '\\$').replace(/\}/g, '\\}');
}

function allModules(mods) {
  const out = new Set();
  const add = (m) => {
    if (out.has(m)) return;
    out.add(m);
    (MODULE_DEPS[m] || []).forEach(add);
  };
  (mods || []).forEach(add);
  return [...out];
}

/**
 * Work out what a snippet needs in `model`: missing #includes and globals go after the last
 * #include, globals of a snippet that builds on another one ("requires") after that one's globals
 * (missing base snippets come along); one-time setup code is wrapped in a static guard so the
 * snippet works where it is.
 */
export function prepareSnippet(model, snippet) {
  const plan = planSnippet(model.getValue(), snippet, projectSnippets(), LIB_HEADERS);
  const count = model.getLineCount();
  const edits = plan.inserts.map(({ after, text }) => {
    if (after >= count) {
      const col = model.getLineMaxColumn(count);
      return { range: new monaco.Range(count, col, count, col), text: '\n' + text };
    }
    return { range: new monaco.Range(after + 1, 1, after + 1, 1), text: text + (after ? '' : '\n') };
  });
  let body = snippet.body.join('\n');
  if (plan.setup) {
    const guard = `${snippet.id.replace(/[^A-Za-z0-9]/g, '_')}_ready`;
    const setup = escapeSnippet(plan.setup)
      .split('\n')
      .map((l) => '    ' + l)
      .join('\n');
    body = `static int ${guard} = 0;\nif (!${guard}) {   /* einmalige Einrichtung - kann auch nach main() */\n${setup}\n    ${guard} = 1;\n}\n` + body;
  }
  if (snippet.setup && snippet.context === 'file') {
    body = `/* Beim Start ausführen: ${escapeSnippet(expandPlaceholders(snippet.setup))} */\n` + body;
  }
  return { body, edits, added: plan.added };
}

/** ps1lib modules a snippet needs, including those of the snippets it builds on. */
export function snippetModules(snippet) {
  return chainModules(snippet, projectSnippets());
}

/** Copy missing ps1lib modules into the project (asks first). */
export async function ensureModules(modules) {
  if (!state.project || !modules || !modules.length) return true;
  const need = allModules(modules).filter((m) => !state.files.includes(`src/ps1lib/${m}.c`));
  if (!need.length) return true;
  const ok = await confirm(
    'Modul hinzufügen',
    `Dieses Snippet nutzt ps1lib (${need.join(', ')}). Die Dateien werden nach src/ps1lib/ kopiert und automatisch mitgebaut.`,
    'Hinzufügen',
  );
  if (!ok) return false;
  try {
    const added = await api('project:addModules', need);
    bus.emit('filesChanged');
    if (added.length) toast(`Hinzugefügt: ${added.join(', ')}`, 'success');
    return true;
  } catch (err) {
    toast(errorMessage(err), 'error');
    return false;
  }
}

// ------------------------------------------------------------------------------------------
// providers
// ------------------------------------------------------------------------------------------

export function registerLanguageFeatures() {
  monaco.editor.registerCommand('ps1.ensureModules', (_accessor, modules) => ensureModules(modules));

  for (const lang of ['c', 'cpp']) {
    monaco.languages.registerCompletionItemProvider(lang, {
      triggerCharacters: ['_'],
      provideCompletionItems(model, position) {
        const word = model.getWordUntilPosition(position);
        const range = new monaco.Range(position.lineNumber, word.startColumn, position.lineNumber, word.endColumn);
        const prefix = word.word.toLowerCase();
        const items = [];
        const K = monaco.languages.CompletionItemKind;

        for (const s of projectSnippets()) {
          const prep = prepareSnippet(model, s);
          items.push({
            label: { label: s.prefix, description: s.label },
            kind: K.Snippet,
            detail: `Snippet · ${s.category}`,
            documentation: { value: s.description + '\n\n```c\n' + expandPlaceholders(s.body.join('\n')) + '\n```' },
            insertText: prep.body,
            insertTextRules: monaco.languages.CompletionItemInsertTextRule.InsertAsSnippet,
            additionalTextEdits: prep.edits,
            range,
            sortText: '0' + s.prefix,
            command: snippetModules(s).length ? { id: 'ps1.ensureModules', title: 'Module', arguments: [snippetModules(s)] } : undefined,
          });
        }
        if (prefix.length < 1) return { suggestions: items };

        const add = (name, kind, detail, doc, insertText, isSnippet) => {
          if (!name.toLowerCase().startsWith(prefix) && !name.toLowerCase().includes(prefix)) return;
          items.push({
            label: name,
            kind,
            detail,
            documentation: doc ? { value: doc } : undefined,
            insertText: insertText || name,
            insertTextRules: isSnippet ? monaco.languages.CompletionItemInsertTextRule.InsertAsSnippet : undefined,
            range,
            sortText: (name.toLowerCase().startsWith(prefix) ? '1' : '2') + name,
          });
        };
        for (const f of [...ps1libFunctions(), ...index.functions]) {
          add(f.name, K.Function, `${signature(f)}  — ${f.header}`, f.doc || PSYQ_DOCS[f.name], `${f.name}($0)`, true);
        }
        for (const m of assetMacros) add(m.name, K.Constant, `${m.value}  — assets.h`, 'Aus deinen Assets erzeugt (build/gen/assets.h).');
        for (const m of index.macros) add(m.name, m.params ? K.Function : K.Constant, `#define ${m.name}${m.params || ''} ${m.value}  — ${m.header}`);
        for (const t of index.types) add(t.name, K.Struct, `typedef — ${t.header}`);
        for (const t of ['GfxTexture', 'Menu', 'MenuItem', 'SoundSample', 'XaTrack', 'VideoFile', 'CardSave', 'Mesh', 'Skeleton', 'Stage', 'StageMark', 'StageCamera', 'Pano']) add(t, K.Struct, 'ps1lib');
        return { suggestions: items.slice(0, 400) };
      },
    });

    monaco.languages.registerHoverProvider(lang, {
      provideHover(model, position) {
        const word = model.getWordAtPosition(position);
        if (!word) return null;
        const asset = assetMacros.find((m) => m.name === word.word);
        if (asset) return { contents: [{ value: `**${asset.name}** = \`${asset.value}\`` }, { value: 'Erzeugt aus deinen Assets (build/gen/assets.h).' }] };
        const e = byName.get(word.word);
        if (!e) return null;
        const contents = [];
        if (e.kind === 'function') contents.push({ value: '```c\n' + signature(e) + '\n```' });
        else if (e.kind === 'macro') contents.push({ value: '```c\n#define ' + e.name + (e.params || '') + ' ' + e.value + '\n```' });
        else contents.push({ value: '```c\ntypedef ' + e.name + '\n```' });
        const doc = e.doc || PSYQ_DOCS[e.name];
        if (doc) contents.push({ value: doc });
        contents.push({ value: `_${e.header}_` });
        return { range: new monaco.Range(position.lineNumber, word.startColumn, position.lineNumber, word.endColumn), contents };
      },
    });

    monaco.languages.registerSignatureHelpProvider(lang, {
      signatureHelpTriggerCharacters: ['(', ','],
      signatureHelpRetriggerCharacters: [','],
      provideSignatureHelp(model, position) {
        const before = model.getValueInRange(new monaco.Range(Math.max(1, position.lineNumber - 5), 1, position.lineNumber, position.column));
        let depth = 0;
        let commas = 0;
        for (let i = before.length - 1; i >= 0; i--) {
          const c = before[i];
          if (c === ')') depth++;
          else if (c === '(') {
            if (depth === 0) {
              const m = /([A-Za-z_]\w*)\s*$/.exec(before.slice(0, i));
              const f = m && byName.get(m[1]);
              if (!f || f.kind !== 'function') return null;
              const params = (f.params || '').split(',').map((p) => p.trim()).filter((p) => p && p !== 'void');
              return {
                value: {
                  signatures: [{
                    label: signature(f),
                    documentation: f.doc || PSYQ_DOCS[f.name] || f.header,
                    parameters: params.map((p) => ({ label: p })),
                  }],
                  activeSignature: 0,
                  activeParameter: Math.min(commas, Math.max(0, params.length - 1)),
                },
                dispose() {},
              };
            }
            depth--;
          } else if (c === ',' && depth === 0) commas++;
          else if (c === ';' || c === '{' || c === '}') break;
        }
        return null;
      },
    });
  }
}
