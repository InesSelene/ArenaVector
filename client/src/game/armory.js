// Armero estilo Warzone: elige arma, cambia ranuras de accesorios y mira las barras de estadísticas.
import { B } from '../engine/babylon.js';
import { h, UI } from '../engine/UI.js';
import { WKEYS, WEAPONS, iconURL } from './weapons.js';
import { SLOTS, SLOT_NAMES, CATALOG, slotsOf, optionsOf, getCfg, saveCfg, sanitizeCfg, defaultCfg, applyAttachments, statBars } from './attachments.js';
import { buildWeapon } from './weapons.js';
import { teamMat } from './soldier.js';
import './armory.css';

const V3 = B.Vector3;

export function initArmory(game) {
  const root = h('section', { id: 'armory' });
  UI.register('armory', root);
  let key = 'rifle', slot = 'optic', cfg = getCfg(key), model = null, node = null, saved = null, drag = null, ry = 0;

  const left = h('div', { class: 'aw-left' }, h('h2', {}, 'Armero'));
  const wbtn = {};
  for (const k of WKEYS) {
    const b = h('button', { type: 'button', class: 'aw-w', 'data-k': k, onclick: () => pick(k) }, h('img', { src: iconURL(k), alt: '' }), h('span', {}, WEAPONS[k].short, h('small', {}, slotsOf(k).length + (slotsOf(k).length === 1 ? ' ranura' : ' ranuras'))));
    wbtn[k] = b; left.append(b);
  }
  const title = h('div', { class: 'aw-title' });
  const mid = h('div', { class: 'aw-mid' }, title, h('div'));
  const stats = h('div', { class: 'aw-stats' });
  const slotsEl = h('div', { class: 'slots' }), optsEl = h('div', { class: 'opts' });
  const reset = h('button', { class: 'btn', type: 'button', onclick: () => { cfg = defaultCfg(key); commit(); } }, 'RESTAURAR');
  const back = h('button', { class: 'btn pri', type: 'button', id: 'bArmoryBack', onclick: () => close() }, 'LISTO');
  const right = h('div', { class: 'aw-right' }, h('h2', {}, 'Accesorios'), slotsEl, optsEl, h('div', { class: 'aw-btns' }, reset, back));
  root.append(left, mid, stats, right);

  function pick(k) { key = k; cfg = getCfg(k); if (!slotsOf(k).includes(slot)) slot = slotsOf(k)[0]; build(); render(); }
  function commit() { cfg = sanitizeCfg(key, cfg); saveCfg(key, cfg); game.refreshAttach && game.refreshAttach(); build(); render(); }
  function build() {
    if (model) { model.dispose(false, true); model = null; }
    if (!node) return;
    const lo = game.lo;
    model = buildWeapon(key, lo.c1, node, V3.Zero(), teamMat(lo.c1), { cfg });
    model.scaling.setAll(1.6);
    model.position.z = -0.27 * 1.6; // centra el arma sobre el eje de giro
    model.getChildMeshes().forEach((m) => { m.isPickable = false; });
  }
  function render() {
    for (const k of WKEYS) wbtn[k].setAttribute('aria-pressed', k === key);
    const W = WEAPONS[key];
    title.replaceChildren(W.name, h('small', {}, W.type === 'auto' ? 'Automática' : W.type === 'burst' ? 'Ráfaga' : W.type === 'beam' ? 'Rayo continuo' : W.type === 'charge' ? 'Carga' : 'Semiautomática'));
    slotsEl.replaceChildren(...slotsOf(key).map((s) => {
      const cur = CATALOG[s][cfg[s]], mod = s === 'optic' ? cfg[s] !== defaultCfg(key).optic : !['none', 'std'].includes(cfg[s]);
      return h('button', { type: 'button', class: 'slot' + (mod ? ' mod' : ''), 'aria-pressed': String(s === slot), onclick: () => { slot = s; render(); } }, SLOT_NAMES[s], h('small', {}, cur ? cur.name : ''));
    }));
    optsEl.replaceChildren(...optionsOf(key, slot).map((o) => h('button', { type: 'button', class: 'opt', 'aria-pressed': String(cfg[slot] === o.id), onclick: () => { cfg = { ...cfg, [slot]: o.id }; commit(); } }, o.name, h('small', {}, o.desc))));
    const base = statBars(applyAttachments(key, defaultCfg(key))), cur = statBars(applyAttachments(key, cfg));
    stats.replaceChildren(...Object.keys(base).map((n) => {
      const a = base[n], c = cur[n], d = Math.round(c - a), lo = Math.min(a, c);
      return h('div', { class: 'st' }, h('b', {}, n, h('i', { class: d > 0 ? 'up' : d < 0 ? 'dn' : '' }, d === 0 ? '' : (d > 0 ? '+' : '−') + Math.abs(d))),
        h('div', { class: 'bar' }, h('u', { style: `width:${lo}%` }), d !== 0 && h('s', { class: d < 0 ? 'dn' : '', style: `left:${lo}%;width:${Math.abs(c - a)}%` })));
    }));
  }

  /* ---- vista 3D: el arma gira en el centro; arrastrar con el dedo la gira ---- */
  function enter() {
    const cam = game.showCam;
    saved = { alpha: cam.alpha, beta: cam.beta, radius: cam.radius, ty: cam.target.y, ox: cam.targetScreenOffset.x, spin: game.spin };
    game.spin = 0; cam.alpha = 0; cam.beta = 1.35; cam.radius = 3.7; cam.targetScreenOffset.x = 0; cam.target.y = Math.max(cam.target.y, 4.5);
    if (game.showcase) game.showcase.root.setEnabled(false);
    node = new B.TransformNode('armoryRoot', game.scene); node.position.set(0, cam.target.y, 0); node.rotation.y = 0.5; ry = 0.5;
    game.armoryTick = (dt) => { if (!drag) { ry += dt * 0.5; } node.rotation.y = ry; };
    pick(key);
  }
  function leave() {
    if (model) { model.dispose(false, true); model = null; }
    if (node) { node.dispose(); node = null; }
    game.armoryTick = null;
    const cam = game.showCam;
    if (saved) { cam.alpha = saved.alpha; cam.beta = saved.beta; cam.radius = saved.radius; cam.target.y = saved.ty; cam.targetScreenOffset.x = saved.ox; game.spin = saved.spin; saved = null; }
    if (game.showcase) game.showcase.root.setEnabled(true);
    game.camFor && game.camFor('main');
  }
  function close() { leave(); (game.backToMain && game.backToMain()) || UI.show('main'); }
  const cv = game.renderer.canvas;
  cv.addEventListener('pointerdown', (e) => { if (UI.current === 'armory') drag = { id: e.pointerId, x: e.clientX }; });
  addEventListener('pointermove', (e) => { if (drag && e.pointerId === drag.id) { ry += (e.clientX - drag.x) * 0.012; drag.x = e.clientX; } });
  addEventListener('pointerup', (e) => { if (drag && e.pointerId === drag.id) drag = null; });
  // el panel central deja pasar el gesto al lienzo
  mid.style.pointerEvents = 'none';

  game.openArmory = () => { if (UI.current !== 'armory') enter(); UI.show('armory'); };
  game.armory = { setCfg: (c) => { cfg = { ...cfg, ...c }; commit(); }, pick, get key() { return key; }, get cfg() { return cfg; } };
  return root;
}
