// Pantalla de personalización con vista 3D del soldado (arrastra para girarlo).
import { h, UI } from '../engine/UI.js';
import { Storage } from '../engine/Storage.js';
import { COLORS, VISORS, HELMETS, SHOULDERS, PACKS, EMBLEMS, drawEmblem, sanitizeLoadout } from './soldier.js';

function swatches(list, current, onPick) {
  const box = h('div', { class: 'sw' });
  const render = (cur) => { for (const b of box.children) b.setAttribute('aria-pressed', b.dataset.c === cur); };
  for (const [n, hex] of list) box.append(h('button', { type: 'button', style: `background:${hex}`, title: n, 'aria-label': n, 'data-c': hex, onclick: () => { onPick(hex); render(hex); } }));
  render(current);
  return { el: box, render };
}
function choices(names, current, onPick, iconFn) {
  const box = h('div', { class: 'ch' });
  const render = (cur) => { [...box.children].forEach((b, i) => b.setAttribute('aria-pressed', i === cur)); };
  names.forEach((n, i) => {
    const b = h('button', { type: 'button', onclick: () => { onPick(i); render(i); } });
    if (iconFn) { const c = h('canvas', { width: 40, height: 40 }); iconFn(c.getContext('2d'), i); b.append(c); }
    b.append(h('span', {}, n)); box.append(b);
  });
  render(current);
  return { el: box, render };
}

export function initCustomize(game, { onDone }) {
  const root = h('section', { id: 'customize' });
  UI.register('customize', root);
  const lo = () => game.lo;
  const set = (k, v) => { game.lo = sanitizeLoadout({ ...game.lo, [k]: v }); game.settings.lo = game.lo; Storage.set('settings', game.settings); game.setShowcase(game.lo); };
  const group = (title, ctl) => h('div', { class: 'grp' }, h('label', {}, title), ctl.el);
  const c1 = swatches(COLORS, lo().c1, (v) => set('c1', v)), c2 = swatches(COLORS, lo().c2, (v) => set('c2', v)), vz = swatches(VISORS, lo().visor, (v) => set('visor', v));
  const hel = choices(HELMETS, lo().helmet, (i) => set('helmet', i)), sho = choices(SHOULDERS, lo().shoulder, (i) => set('shoulder', i)), pk = choices(PACKS, lo().pack, (i) => set('pack', i));
  const emb = choices(EMBLEMS, lo().emblem, (i) => set('emblem', i), (g, i) => drawEmblem(g, i, 40, '#47e6ff'));
  const nm = h('input', { id: 'cname', maxlength: 14, value: game.name, 'aria-label': 'Tu nombre', oninput: () => { game.name = nm.value.trim().slice(0, 14) || 'Soldado'; game.settings.name = game.name; Storage.set('settings', game.settings); } });
  root.append(h('div', { class: 'cpanel' },
    h('h2', {}, 'Personalizar'), h('label', {}, 'Nombre'), nm,
    group('Color primario', c1), group('Color secundario', c2), group('Color del visor', vz),
    group('Casco', hel), group('Hombreras', sho), group('Mochila', pk), group('Emblema', emb),
    h('button', { class: 'btn pri', type: 'button', onclick: onDone }, 'LISTO')));
  h('div');
  root.refresh = () => { c1.render(lo().c1); c2.render(lo().c2); vz.render(lo().visor); hel.render(lo().helmet); sho.render(lo().shoulder); pk.render(lo().pack); emb.render(lo().emblem); nm.value = game.name; };
  // arrastrar para girar
  const cv = game.renderer.canvas; let drag = null;
  cv.addEventListener('pointerdown', (e) => { if (UI.current === 'customize') { drag = { id: e.pointerId, x: e.clientX }; game.spin = 0; } });
  addEventListener('pointermove', (e) => { if (drag && e.pointerId === drag.id) { game.showCam.alpha -= (e.clientX - drag.x) * 0.012; drag.x = e.clientX; } });
  addEventListener('pointerup', (e) => { if (drag && e.pointerId === drag.id) drag = null; });
  return root;
}
