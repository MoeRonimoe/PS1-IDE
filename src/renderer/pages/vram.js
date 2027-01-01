// VRAM map: where framebuffers, textures and CLUTs live in the 1024x512 video memory.
import { h, icon } from '../dom.js';
import { api, bus, state, errorMessage } from '../api.js';
import { openPage } from '../workbench.js';
import { openAssetPage } from './asset.js';
import { tr, trn } from '../i18n.js';

const COLORS = {
  fb: ['rgba(90,120,255,0.25)', '#6f8cff'],
  reserved: ['rgba(160,160,160,0.25)', '#9a9a9a'],
  4: ['rgba(62,207,142,0.35)', '#3ecf8e'],
  8: ['rgba(247,163,92,0.35)', '#f7a35c'],
  16: ['rgba(227,123,217,0.35)', '#e37bd9'],
  clut: ['rgba(255,209,102,0.9)', '#ffd166'],
};

export function openVramPage() {
  openPage('vram', tr('VRAM'), render, 'vram');
}

function render(el) {
  const canvas = h('canvas', { width: 1024, height: 512, class: 'vram-canvas' });
  const tip = h('div', { class: 'vram-tip' });
  const info = h('div', { class: 'muted' });
  el.append(
    h('div', { class: 'page' },
      h('div', { class: 'page-head' }, h('h1', null, tr('VRAM-Belegung')), h('div', { class: 'spacer' }),
        h('button', { class: 'btn', onclick: () => bus.emit('command', 'convertAssets') }, icon('refresh'), tr('Assets konvertieren'))),
      h('p', { class: 'muted' }, tr('Die PS1 hat 1 MB Video-RAM (1024 × 512 Halbwörter). Darin liegen die Bildpuffer, Texturen und Farbtabellen (CLUTs). Texturen mit automatischer Platzierung verteilt die IDE beim Bauen selbst. Raster = Texture Pages (64 × 256).')),
      h('div', { class: 'legend' },
        [['fb', tr('Bildpuffer')], ['reserved', tr('Reserviert (Debug-Font)')], [4, tr('4-bpp-Textur')], [8, tr('8-bpp-Textur')], [16, tr('16-bpp-Textur')], ['clut', 'CLUT']].map(([k, l]) =>
          h('span', null, h('i', { style: { background: COLORS[k][0], borderColor: COLORS[k][1] } }), l))),
      h('div', { class: 'vram-wrap' }, canvas, tip),
      info),
  );

  let items = [];
  const ctx = canvas.getContext('2d');
  const draw = () => {
    ctx.clearRect(0, 0, 1024, 512);
    ctx.fillStyle = '#0f0e15';
    ctx.fillRect(0, 0, 1024, 512);
    ctx.strokeStyle = 'rgba(255,255,255,0.06)';
    ctx.lineWidth = 1;
    for (let x = 0; x <= 1024; x += 64) {
      ctx.beginPath();
      ctx.moveTo(x + 0.5, 0);
      ctx.lineTo(x + 0.5, 512);
      ctx.stroke();
    }
    ctx.beginPath();
    ctx.moveTo(0, 256.5);
    ctx.lineTo(1024, 256.5);
    ctx.stroke();
    ctx.font = '12px Segoe UI, sans-serif';
    for (const it of items) {
      const key = it.kind === 'tim' ? it.bpp : it.kind;
      const [fill, stroke] = COLORS[key] || COLORS.reserved;
      const [x, y, w, hh] = it.rect;
      ctx.fillStyle = fill;
      ctx.fillRect(x, y, w, Math.max(hh, it.kind === 'clut' ? 2 : hh));
      ctx.strokeStyle = stroke;
      ctx.strokeRect(x + 0.5, y + 0.5, w - 1, Math.max(hh, 1) - 1);
      if (it.kind !== 'clut' && w > 24 && hh > 14) {
        ctx.fillStyle = '#fff';
        const label = it.kind === 'fb' ? tr('Bildpuffer') : it.kind === 'reserved' ? 'Font' : it.others && it.others.length ? `${it.id} +${it.others.length}` : it.id;
        ctx.fillText(label, x + 4, y + 14, w - 8);
      }
    }
  };
  const hit = (mx, my) => items.filter((it) => {
    const [x, y, w, hh] = it.rect;
    return mx >= x && mx < x + w && my >= y - (it.kind === 'clut' ? 2 : 0) && my < y + Math.max(hh, 3);
  }).pop();
  const toVram = (e) => {
    const r = canvas.getBoundingClientRect();
    return [((e.clientX - r.left) / r.width) * 1024, ((e.clientY - r.top) / r.height) * 512];
  };
  canvas.addEventListener('mousemove', (e) => {
    const [mx, my] = toVram(e);
    const it = hit(mx, my);
    if (!it) {
      tip.style.display = 'none';
      canvas.style.cursor = 'default';
      return;
    }
    const [x, y, w, hh] = it.rect;
    const shared = it.others && it.others.length ? tr('{list} (teilen sich die Stelle, immer nur eines geladen)', { list: [it.id, ...it.others].join(', ') }) : it.id;
    tip.textContent = `${it.kind === 'fb' ? tr('Bildpuffer') : it.kind === 'reserved' ? tr('Reserviert') : shared}${it.kind === 'tim' ? ` · ${it.bpp} bpp` : it.kind === 'clut' ? ' · CLUT' : ''} · x ${x}, y ${y}, ${w} × ${hh}`;
    tip.style.display = 'block';
    const wr = canvas.parentElement.getBoundingClientRect();
    tip.style.left = Math.max(0, Math.min(e.clientX - wr.left + 12, wr.width - tip.offsetWidth - 4)) + 'px';   // nicht ueber den Rand
    tip.style.top = e.clientY - wr.top + 12 + 'px';
    canvas.style.cursor = it.kind === 'tim' || it.kind === 'clut' ? 'pointer' : 'default';
  });
  canvas.addEventListener('mouseleave', () => (tip.style.display = 'none'));
  canvas.addEventListener('click', (e) => {
    const it = hit(...toVram(e));
    if (it && (it.kind === 'tim' || it.kind === 'clut')) openAssetPage(it.id);
  });

  const load = async () => {
    try {
      // images loaded one after another into the same place (e.g. the camera images of a scene)
      // are drawn as one entry, the highest of them, with all names in the tooltip
      items = [];
      for (const it of await api('assets:vram')) {
        const same = (it.kind === 'tim' || it.kind === 'clut') && items.find((m) => m.kind === it.kind && m.rect[0] === it.rect[0] && m.rect[1] === it.rect[1] && m.rect[2] === it.rect[2]);
        if (same) {
          same.others.push(it.id);
          same.rect = [...same.rect.slice(0, 3), Math.max(same.rect[3], it.rect[3])];
        } else items.push({ ...it, others: [] });
      }
      const tims = items.filter((i) => i.kind === 'tim').flatMap((i) => [i.id, ...i.others]);
      const used = items.reduce((s, i) => s + i.rect[2] * Math.max(1, i.rect[3]), 0);
      info.textContent = trn('{n} Textur · ca. {percent} % belegt. Klick auf eine Textur öffnet sie.', '{n} Texturen · ca. {percent} % belegt. Klick auf eine Textur öffnet sie.', tims.length, { percent: Math.round((used / (1024 * 512)) * 100) }) +
        (state.project.config.assets.some((a) => a.type === 'tim') && !tims.length ? ' ' + tr('Noch nichts konvertiert – baue das Projekt einmal.') : '');
      draw();
    } catch (err) {
      info.textContent = errorMessage(err);
    }
  };
  draw();
  load();
  return bus.on('assetsConverted', load);
}
