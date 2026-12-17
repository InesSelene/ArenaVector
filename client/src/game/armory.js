// Armero estilo mesa de trabajo: lista de armas (izq.), el arma tumbada sobre la mesa (centro) y una tarjeta compacta con ranuras, opciones y estadísticas (der.).
import { B } from '../engine/babylon.js';
import { h, UI } from '../engine/UI.js';
import { WKEYS, WEAPONS, iconURL, buildWeapon } from './weapons.js';
import { SLOT_NAMES, CATALOG, slotsOf, optionsOf, getCfg, saveCfg, sanitizeCfg, defaultCfg, applyAttachments, statBars } from './attachments.js';
import { teamMat } from './soldier.js';
import { buildWorkshop, TY } from './armoryScene.js';
import './armory.css';

const V3 = B.Vector3;
const TYPE = { auto: 'Automática', burst: 'Ráfaga', beam: 'Rayo continuo', charge: 'Carga', semi: 'Semiautomática' };
const clamp = (x, a, b) => Math.max(a, Math.min(b, x));
function bounds(node) {
  const mn = new V3(1e9, 1e9, 1e9), mx = new V3(-1e9, -1e9, -1e9);
  node.computeWorldMatrix(true);
  for (const m of node.getChildMeshes()) { if (!m.getTotalVertices || m.getTotalVertices() === 0) continue; m.computeWorldMatrix(true); m.refreshBoundingInfo && m.refreshBoundingInfo(); const b = m.getBoundingInfo().boundingBox; mn.minimizeInPlace(b.minimumWorld); mx.maximizeInPlace(b.maximumWorld); }
  return { min: mn, max: mx };
}

export function initArmory(game) {
  const root = h('section', { id: 'armory' });
  UI.register('armory', root);
  let key = 'rifle', slot = 'optic', cfg = getCfg(key), model = null, saved = null, ws = null, drag = null, yawOff = 0, size = { x: 2, z: 0.6 }, lights = null;

  /* ---------- interfaz ---------- */
  const bar = h('div', { class: 'aw-bar' }, h('span', {}, 'Arsenal'), h('i'), h('span', { class: 'dim' }, 'Accesorios y estadísticas'));
  const head = h('div', { class: 'aw-head' }, h('h2', {}, 'Armero'));
  const list = h('div', { class: 'aw-left', role: 'listbox', 'aria-label': 'Armas' });
  const wbtn = {};
  for (const k of WKEYS) {
    const b = h('button', { type: 'button', class: 'aw-w', 'data-k': k, onclick: () => pick(k) }, h('img', { src: iconURL(k, '#ffffff'), alt: '' }), h('span', {}, WEAPONS[k].short, h('small', {}, slotsOf(k).length + (slotsOf(k).length === 1 ? ' ranura' : ' ranuras'))));
    wbtn[k] = b; list.append(b);
  }
  const back = h('button', { type: 'button', class: 'aw-back', id: 'bArmoryBack', onclick: () => close() }, '‹ Volver');
  const cap = h('div', { class: 'aw-cap' });
  const cTitle = h('div', { class: 'ac-t' }), stats = h('div', { class: 'aw-stats' }), slotsEl = h('div', { class: 'slots' }), optsEl = h('div', { class: 'opts' });
  const slotName = h('div', { class: 'ac-s' });
  const reset = h('button', { class: 'aw-reset', type: 'button', onclick: () => { cfg = defaultCfg(key); commit(); } }, 'Restaurar');
  const card = h('div', { class: 'aw-card' }, cTitle, stats, slotsEl, slotName, optsEl, reset);
  root.append(bar, head, list, back, cap, card);

  function pick(k) { key = k; cfg = getCfg(k); yawOff = 0; if (!slotsOf(k).includes(slot)) slot = slotsOf(k)[0]; build(); render(); const b = wbtn[k]; if (b && b.scrollIntoView) b.scrollIntoView({ block: 'nearest' }); }
  function commit() { cfg = sanitizeCfg(key, cfg); saveCfg(key, cfg); game.refreshAttach && game.refreshAttach(); build(); render(); }

  function render() {
    for (const k of WKEYS) wbtn[k].setAttribute('aria-pressed', k === key);
    const W = WEAPONS[key];
    cap.replaceChildren(W.name, h('small', {}, TYPE[W.type] || 'Semiautomática'));
    cTitle.replaceChildren(W.short, h('small', {}, TYPE[W.type] || ''));
    const base = statBars(applyAttachments(key, defaultCfg(key))), cur = statBars(applyAttachments(key, cfg));
    stats.replaceChildren(...Object.keys(base).map((n) => {
      const a = base[n], c = cur[n], d = Math.round(c - a), lo = Math.min(a, c);
      return h('div', { class: 'st' }, h('b', {}, n, h('i', { class: d > 0 ? 'up' : d < 0 ? 'dn' : '' }, d === 0 ? '' : (d > 0 ? '+' : '−') + Math.abs(d))),
        h('div', { class: 'bar' }, h('u', { style: `width:${lo}%` }), d !== 0 && h('s', { class: d < 0 ? 'dn' : '', style: `left:${lo}%;width:${Math.abs(c - a)}%` })));
    }));
    slotsEl.replaceChildren(...slotsOf(key).map((s) => {
      const mod = s === 'optic' ? cfg[s] !== defaultCfg(key).optic : !['none', 'std'].includes(cfg[s]);
      return h('button', { type: 'button', class: 'slot' + (mod ? ' mod' : ''), 'aria-pressed': String(s === slot), title: (CATALOG[s][cfg[s]] || {}).name || '', onclick: () => { slot = s; render(); } }, SLOT_NAMES[s]);
    }));
    slotName.replaceChildren(SLOT_NAMES[slot], h('small', {}, (CATALOG[slot][cfg[slot]] || {}).name || ''));
    optsEl.replaceChildren(...optionsOf(key, slot).map((o) => h('button', { type: 'button', class: 'opt', 'aria-pressed': String(cfg[slot] === o.id), onclick: () => { cfg = { ...cfg, [slot]: o.id }; commit(); } }, o.name, h('small', {}, o.desc))));
  }

  /* ---------- vista 3D: mesa de trabajo ---------- */
  const pivot = new B.TransformNode('awPivot', game.scene), lay = new B.TransformNode('awLay', game.scene);
  lay.parent = pivot; pivot.position.set(0, TY, 0); pivot.setEnabled(false);
  // de lado: el flanco derecho arriba y la parte superior (mira) hacia la cámara; el cañón apunta a la izquierda
  lay.rotation.set(0, -Math.PI / 2, -(Math.PI / 2 - 0.05));
  const BASE_YAW = 0.16;

  function build() {
    if (!ws) return;
    if (model) { ws.untrack(model.getChildMeshes()); model.dispose(false, false); model = null; }
    const lo = game.lo;
    try { model = buildWeapon(key, lo.c1, lay, V3.Zero(), teamMat(lo.c1), { cfg, glass: true }); }
    catch (e) { console.warn('armero: fallo al construir con accesorios, uso la config de fábrica', e); cfg = defaultCfg(key); model = buildWeapon(key, lo.c1, lay, V3.Zero(), teamMat(lo.c1), { cfg, glass: true }); }
    model.getChildMeshes().forEach((m) => { m.isPickable = false; m.renderingGroupId = 0; });
    // tamaño normalizado, centrado sobre la mesa y apoyado en el tapete
    pivot.rotation.y = 0; lay.scaling.setAll(1); lay.position.set(0, 0, 0);
    let bb = bounds(lay);
    const len = Math.max(0.3, bb.max.x - bb.min.x), s = clamp(2.1 / len, 1.6, 3.2);
    lay.scaling.setAll(s); bb = bounds(lay);
    lay.position.set(-(bb.min.x + bb.max.x) / 2, TY + 0.004 - bb.min.y, -(bb.min.z + bb.max.z) / 2 + 0.05);
    size = { x: bb.max.x - bb.min.x, z: bb.max.z - bb.min.z };
    ws.track(model.getChildMeshes()); syncSun();
    ws.blob.scaling.set(size.x * 1.08, size.z * 1.5, 1); ws.blob.position.set(0, TY + 0.006, 0.05);
    pivot.rotation.y = BASE_YAW + yawOff;
    fit();
  }
  function syncSun() { if (lights) lights.sun.excludedMeshes = lights.excl.concat(ws.meshes); }
  /** Encuadra el arma en el hueco libre entre la lista (izq.) y la tarjeta (der.), con la cámara inclinada ~40°. */
  function fit() {
    if (!saved || !ws) return;
    const cam = game.showCam, W = innerWidth, H = innerHeight;
    if (!W || !H) return;
    const lr = list.getBoundingClientRect(), cr = card.getBoundingClientRect();
    // si el panel aún no tiene layout (0 de ancho) se usan proporciones por defecto: nunca dejar la cámara lejísimos
    const L = lr.width > 20 ? lr.right : W * 0.2, R = cr.width > 20 ? W - cr.left : W * 0.3;
    const free = Math.max(160, W - L - R - 20), hf = 2 * Math.atan(Math.tan(cam.fov / 2) * (W / H));
    const need = Math.max(size.x * 1.02, 1.6), D = need / (2 * Math.tan(hf / 2) * (free / W));
    cam.radius = clamp(D, 3, 16);
    const wpp = (2 * cam.radius * Math.tan(hf / 2)) / W, dx = (L + (W - R)) / 2 - W / 2;
    cam.alpha = -Math.PI / 2; cam.beta = 0.85;
    cam.target.set(-dx * wpp, TY + 0.1, 0.1);
    cam.targetScreenOffset.set(0, 0);
  }
  addEventListener('resize', () => { if (UI.current === 'armory') requestAnimationFrame(fit); });

  function enter() {
    const cam = game.showCam, sc = game.scene;
    ws = ws || buildWorkshop(sc, { shadows: game.renderer.qname === 'alto' });
    saved = { fov: cam.fov, alpha: cam.alpha, beta: cam.beta, radius: cam.radius, target: cam.target.clone(), ox: cam.targetScreenOffset.clone(), spin: game.spin };
    game.spin = 0;
    if (game.showcase) game.showcase.root.setEnabled(false);
    const hemi = sc.getLightByName('h'), sun = sc.getLightByName('sun');
    lights = { hemi, sun, excl: sun ? sun.excludedMeshes.slice() : [], hi: hemi && hemi.intensity, hd: hemi && hemi.diffuse.clone(), hg: hemi && hemi.groundColor.clone() };
    if (hemi) { hemi.intensity = 0.3; hemi.diffuse = B.Color3.FromHexString('#d6bfa5'); hemi.groundColor = B.Color3.FromHexString('#1c1510'); }
    ws.setEnabled(true); pivot.setEnabled(true);
    game.armoryTick = () => { pivot.rotation.y += (BASE_YAW + yawOff - pivot.rotation.y) * 0.3; };
    cam.fov = 0.55;
    if (!slotsOf(key).includes(slot)) slot = slotsOf(key)[0];
    cfg = getCfg(key); build(); render();
  }
  function leave() {
    if (model) { ws.untrack(model.getChildMeshes()); model.dispose(false, false); model = null; }
    if (ws) ws.setEnabled(false);
    pivot.setEnabled(false);
    game.armoryTick = null;
    if (lights) { const { hemi, sun } = lights; if (sun) sun.excludedMeshes = lights.excl; if (hemi) { hemi.intensity = lights.hi; hemi.diffuse = lights.hd; hemi.groundColor = lights.hg; } lights = null; }
    const cam = game.showCam;
    if (saved) { cam.fov = saved.fov; cam.alpha = saved.alpha; cam.beta = saved.beta; cam.radius = saved.radius; cam.target.copyFrom(saved.target); cam.targetScreenOffset.copyFrom(saved.ox); game.spin = saved.spin; saved = null; }
    if (game.showcase) game.showcase.root.setEnabled(true);
    game.camFor && game.camFor('main');
  }
  function close() { leave(); (game.backToMain && game.backToMain()) || UI.show('main'); }

  // arrastrar con el dedo / ratón gira el arma un poco sobre la mesa
  const cv = game.renderer.canvas;
  cv.addEventListener('pointerdown', (e) => { if (UI.current === 'armory') drag = { id: e.pointerId, x: e.clientX }; });
  addEventListener('pointermove', (e) => { if (drag && e.pointerId === drag.id) { yawOff = clamp(yawOff + (e.clientX - drag.x) * 0.006, -0.9, 0.9); drag.x = e.clientX; } });
  addEventListener('pointerup', (e) => { if (drag && e.pointerId === drag.id) drag = null; });
  addEventListener('pointercancel', () => { drag = null; });

  game.openArmory = () => { if (UI.current !== 'armory') { UI.show('armory'); enter(); } else UI.show('armory'); };
  game.armory = { setCfg: (c) => { cfg = { ...cfg, ...c }; commit(); }, pick, get key() { return key; }, get cfg() { return cfg; } };
  return root;
}
