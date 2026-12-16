// Pantalla ARMADURA (estilo taquilla): pestañas de categoría a la izquierda, fichas a la derecha, vitrina 3D que enfoca cada zona.
import { h, UI } from '../engine/UI.js';
import { Storage } from '../engine/Storage.js';
import { COLORS, VISORS, HELMETS, CHESTS, SHOULDERS, KNEES, PACKS, EMBLEMS, FINISHES, drawEmblem, sanitizeLoadout, defaultLoadout } from './soldier.js';

// categorías: clave de loadout, lista de nombres, zona de cámara
const CATS = [
  { id: 'helmet', name: 'CASCO', list: HELMETS, cam: 'head' }, { id: 'chest', name: 'PECHO', list: CHESTS, cam: 'torso' },
  { id: 'shoulderL', name: 'HOMBRO IZQ.', list: SHOULDERS, cam: 'torso' }, { id: 'shoulder', name: 'HOMBRO DER.', list: SHOULDERS, cam: 'torso' },
  { id: 'knee', name: 'RODILLAS', list: KNEES, cam: 'legs' }, { id: 'pack', name: 'MOCHILA', list: PACKS, cam: 'torso' },
  { id: 'emblem', name: 'EMBLEMA', list: EMBLEMS, cam: 'torso' }, { id: 'colors', name: 'COLORES', cam: 'full' }, { id: 'name', name: 'NOMBRE', cam: 'full' },
];
// vistas de la cámara: radio y altura relativa a los pies de la vitrina
const VIEWS = { head: { r: 1.6, y: 1.62 }, torso: { r: 2.1, y: 1.2 }, legs: { r: 2.3, y: 0.45 }, full: { r: 4.3, y: 0.9 } };
const pick = (a) => a[Math.floor(Math.random() * a.length)];

export function initCustomize(game, { onDone }) {
  const root = h('section', { id: 'customize' });
  UI.register('customize', root);
  const snd = (k) => { game.audio.resume(); game.audio.play(k, 1); };
  let rebuildT = 0;
  const save = () => { game.settings.lo = game.lo; Storage.set('settings', game.settings); clearTimeout(rebuildT); rebuildT = setTimeout(() => game.setShowcase(game.lo), 120); };
  const set = (patch) => { game.lo = sanitizeLoadout({ ...game.lo, ...patch }); save(); paint(); };
  const lo = () => game.lo;
  const catName = h('div', { class: 'catname' }), pane = h('div', { class: 'pane' }), tabs = h('div', { class: 'tabs', role: 'tablist' });
  let cat = CATS[0];

  /* ---- cámara de vitrina: transición suave con rAF propio que termina al llegar ---- */
  let anim = 0;
  function focus(view, instant) {
    const v = VIEWS[view] || VIEWS.full, cam = game.showCam, y0 = game.showcase ? game.showcase.root.position.y : 3.6, k = v.r / 4.3;
    const tgt = { r: v.r, y: y0 + v.y, x: (game.touch ? -1.5 : -1.0) * k };
    cancelAnimationFrame(anim);
    const step = () => {
      const f = instant ? 1 : 0.18, dr = tgt.r - cam.radius, dy = tgt.y - cam.target.y, dx = tgt.x - cam.targetScreenOffset.x;
      cam.radius += dr * f; cam.target.y += dy * f; cam.targetScreenOffset.x += dx * f;
      if (Math.abs(dr) + Math.abs(dy) + Math.abs(dx) > 0.01 && !instant) anim = requestAnimationFrame(step); else { cam.radius = tgt.r; cam.target.y = tgt.y; cam.targetScreenOffset.x = tgt.x; }
    };
    step();
  }
  game.focusArmor = focus;

  /* ---- contenido de cada categoría ---- */
  const tile = (part, i, label, on, extra) => h('button', { type: 'button', class: 'tile', 'data-part': part, 'data-i': i, 'aria-pressed': on, onclick: () => { snd('ui_ok'); set({ [part]: i }); } }, extra, h('span', {}, label));
  const swatches = (key, list, label) => h('div', { class: 'grp' }, h('label', {}, label), h('div', { class: 'sw' }, list.map(([n, hex]) => h('button', { type: 'button', style: `background:${hex}`, title: n, 'aria-label': n, 'data-color': key, 'data-c': hex, 'aria-pressed': lo()[key] === hex, onclick: () => { snd('ui_tab'); set({ [key]: hex }); } }))));
  function fill() {
    pane.replaceChildren(); catName.textContent = cat.name;
    if (cat.list && cat.id !== 'emblem') pane.append(h('div', { class: 'tiles' }, cat.list.map((n, i) => tile(cat.id, i, n, lo()[cat.id] === i))));
    else if (cat.id === 'emblem') {
      pane.append(h('div', { class: 'tiles' }, EMBLEMS.map((n, i) => { const c = h('canvas', { width: 40, height: 40 }); drawEmblem(c.getContext('2d'), i, 40, lo().ec); return tile('emblem', i, n, lo().emblem === i, c); })), swatches('ec', VISORS, 'Color del emblema'));
    } else if (cat.id === 'colors') {
      pane.append(swatches('c1', COLORS, 'Color primario'), swatches('c2', COLORS, 'Color secundario'), swatches('visor', VISORS, 'Color del visor'),
        h('div', { class: 'grp' }, h('label', {}, 'Acabado'), h('div', { class: 'tiles' }, FINISHES.map((n, i) => tile('fin', i, n, lo().fin === i)))));
    } else pane.append(h('label', { for: 'cname' }, 'Nombre del soldado'), nm);
  }
  // pinta el estado "elegido" sin reconstruir el DOM (así no se pierde el foco ni el scroll)
  function paint() {
    for (const b of pane.querySelectorAll('[data-part]')) b.setAttribute('aria-pressed', lo()[b.dataset.part] === +b.dataset.i);
    for (const b of pane.querySelectorAll('[data-color]')) b.setAttribute('aria-pressed', lo()[b.dataset.color] === b.dataset.c);
    for (const c of pane.querySelectorAll('.tile canvas')) { const i = +c.parentNode.dataset.i, g = c.getContext('2d'); g.clearRect(0, 0, 40, 40); drawEmblem(g, i, 40, lo().ec); }
    if (game.onLoadoutChange) game.onLoadoutChange(lo());
  }
  const nm = h('input', { id: 'cname', maxlength: 14, value: game.name, 'aria-label': 'Tu nombre', oninput: () => { game.name = nm.value.trim().slice(0, 14) || 'Soldado'; game.settings.name = game.name; Storage.set('settings', game.settings); const m = document.getElementById('nm'); if (m) m.value = game.name; if (game.onLoadoutChange) game.onLoadoutChange(lo()); } });
  function select(c, instant) { cat = c; for (const b of tabs.children) b.setAttribute('aria-selected', b.dataset.cat === c.id); fill(); focus(c.cam, instant); }
  for (const c of CATS) tabs.append(h('button', { type: 'button', role: 'tab', class: 'tab', 'data-cat': c.id, onclick: () => { snd('ui_tab'); select(c); } }, c.name));

  const bRand = h('button', { class: 'btn', id: 'bRand', type: 'button', onclick: () => { snd('ui_ok'); set({ c1: pick(COLORS)[1], c2: pick(COLORS)[1], visor: pick(VISORS)[1], ec: pick(VISORS)[1], helmet: Math.floor(Math.random() * HELMETS.length), chest: Math.floor(Math.random() * CHESTS.length), shoulder: Math.floor(Math.random() * SHOULDERS.length), shoulderL: Math.floor(Math.random() * SHOULDERS.length), knee: Math.floor(Math.random() * KNEES.length), pack: Math.floor(Math.random() * PACKS.length), emblem: Math.floor(Math.random() * EMBLEMS.length), fin: Math.floor(Math.random() * FINISHES.length) }); fill(); } }, 'ALEATORIO');
  const bReset = h('button', { class: 'btn', id: 'bReset', type: 'button', onclick: () => { snd('ui_back'); set(defaultLoadout()); fill(); } }, 'RESTABLECER');
  const bDone = h('button', { class: 'btn pri', id: 'bCustDone', type: 'button', onclick: () => { snd('ui_back'); clearTimeout(rebuildT); game.setShowcase(game.lo); if (game.sendLoadout) game.sendLoadout(); onDone(); } }, 'LISTO');
  root.append(h('div', { class: 'cpanel locker' }, h('div', { class: 'lkhead' }, h('h2', {}, 'ARMADURA'), catName), h('div', { class: 'lkbody' }, tabs, pane), h('div', { class: 'lkfoot' }, bRand, bReset, bDone)));
  root.refresh = () => { nm.value = game.name; select(cat, true); };
  select(cat, true);
  // arrastrar para girar
  const cv = game.renderer.canvas; let drag = null;
  cv.addEventListener('pointerdown', (e) => { if (UI.current === 'customize') { drag = { id: e.pointerId, x: e.clientX }; game.spin = 0; } });
  addEventListener('pointermove', (e) => { if (drag && e.pointerId === drag.id) { game.showCam.alpha -= (e.clientX - drag.x) * 0.012; drag.x = e.clientX; } });
  addEventListener('pointerup', (e) => { if (drag && e.pointerId === drag.id) drag = null; });
  return root;
}
