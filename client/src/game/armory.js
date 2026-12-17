// Armero estilo mesa de trabajo: lista de armas (izq.), el arma tumbada sobre la mesa (centro) y una tarjeta compacta con ranuras, opciones y estadísticas (der.).
import { B } from '../engine/babylon.js';
import { h, UI } from '../engine/UI.js';
import { WKEYS, WEAPONS, iconURL, buildWeapon } from './weapons.js';
import { SLOT_NAMES, CATALOG, slotsOf, optionsOf, getCfg, saveCfg, sanitizeCfg, defaultCfg, applyAttachments, statBars, getLoadout, saveLoadout, GRENADE_TYPES } from './attachments.js';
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
  // vistas: 'home' (tarjetas PRINCIPAL / SECUNDARIA / GRANADA), 'pick' (lista de armas para una ranura) y 'bench' (mesa de trabajo con accesorios)
  let view = 'home', target = 'p', pickFor = 'p', lo3d = false;
  const SLOTNAME = { p: 'Principal', s: 'Secundaria' };
  const back = h('button', { type: 'button', class: 'aw-back', id: 'bArmoryBack', onclick: () => (view === 'home' ? close() : setView('home')) }, '‹ Volver');
  const title = h('span', { class: 'aw-title' }), sub = h('span', { class: 'dim' });
  const equip = h('button', { type: 'button', class: 'aw-equip', id: 'bEquip', onclick: () => equipHere() }, 'Equipar');
  const bar = h('div', { class: 'aw-bar' }, back, h('i'), title, sub, h('span', { class: 'sp' }), equip);
  // --- inicio ---
  const home = h('div', { class: 'aw-home' });
  const pickT = h('h2', {}), pickG = h('div', { class: 'aw-grid' }), pick_ = h('div', { class: 'aw-pick' }, pickT, pickG);
  // --- mesa ---
  const head = h('div', { class: 'aw-head' }, h('h2', {}, 'Personalizar'));
  const list = h('div', { class: 'aw-left', role: 'listbox', 'aria-label': 'Armas' });
  const wbtn = {};
  for (const k of WKEYS) {
    const b = h('button', { type: 'button', class: 'aw-w', 'data-k': k, onclick: () => pick(k) }, h('img', { src: iconURL(k, '#ffffff'), alt: '' }), h('span', {}, WEAPONS[k].short, h('small', {}, slotsOf(k).length + (slotsOf(k).length === 1 ? ' ranura' : ' ranuras'))));
    wbtn[k] = b; list.append(b);
  }
  const cap = h('div', { class: 'aw-cap' });
  const cTitle = h('div', { class: 'ac-t' }), stats = h('div', { class: 'aw-stats' }), slotsEl = h('div', { class: 'slots' }), optsEl = h('div', { class: 'opts' });
  const slotName = h('div', { class: 'ac-s' });
  const reset = h('button', { class: 'aw-reset', type: 'button', onclick: () => { cfg = defaultCfg(key); commit(); } }, 'Restaurar');
  const card = h('div', { class: 'aw-card' }, cTitle, stats, slotsEl, slotName, optsEl, reset);
  const bench = h('div', { class: 'aw-bench' }, head, list, cap, card);
  root.append(bar, home, pick_, bench);

  const GREN = '<svg viewBox="0 0 64 64" aria-hidden="true"><g fill="currentColor"><rect x="24" y="6" width="16" height="7" rx="2"/><rect x="38" y="9" width="12" height="3" rx="1.5"/><path d="M19 26a13 15 0 0 1 26 0v18a13 15 0 0 1-26 0z"/></g><g stroke="#0c1218" stroke-width="2.4" fill="none"><path d="M19 30h26M19 38h26M32 20v36"/></g></svg>';
  const chips = (k) => {
    const c = getCfg(k), d = defaultCfg(k), out = [];
    for (const sl of slotsOf(k)) { const mod = sl === 'optic' ? c[sl] !== d.optic : !['none', 'std'].includes(c[sl]); if (mod) out.push((CATALOG[sl][c[sl]] || {}).name); }
    return out.length ? out.slice(0, 3).map((n) => h('span', { class: 'chip' }, n)).concat(out.length > 3 ? [h('span', { class: 'chip' }, '+' + (out.length - 3))] : []) : [h('span', { class: 'chip off' }, 'Sin accesorios')];
  };
  function renderHome() {
    const L = getLoadout();
    const wcard = (sl) => {
      const k = L[sl], W = WEAPONS[k];
      return h('div', { class: 'hc', 'data-slot': sl, role: 'button', tabindex: '0', onclick: () => openPick(sl) },
        h('div', { class: 'hc-l' }, SLOTNAME[sl]),
        h('div', { class: 'hc-i' }, h('img', { src: iconURL(k, '#ffffff', 640), alt: '' })),
        h('div', { class: 'hc-n' }, W.name, h('small', {}, TYPE[W.type] || '')),
        h('div', { class: 'hc-c' }, ...chips(k)),
        h('div', { class: 'hc-b' }, h('button', { type: 'button', class: 'hb', onclick: (e) => { e.stopPropagation(); openPick(sl); } }, 'Cambiar'), h('button', { type: 'button', class: 'hb pri', onclick: (e) => { e.stopPropagation(); openBench(sl, k); } }, 'Personalizar')));
    };
    const G = GRENADE_TYPES[L.g];
    const gc = h('div', { class: 'hc gr', 'data-slot': 'g' }, h('div', { class: 'hc-l' }, 'Granada'), h('div', { class: 'hc-i', html: 1 }), h('div', { class: 'hc-n' }, G.name, h('small', {}, G.desc)), h('div', { class: 'hc-c' }, h('span', { class: 'chip off' }, 'Tipo único')), h('div', { class: 'hc-b' }));
    gc.querySelector('.hc-i').innerHTML = GREN;
    home.replaceChildren(wcard('p'), wcard('s'), gc);
  }
  function openPick(sl) {
    pickFor = sl; pickT.textContent = 'Elegir arma ' + SLOTNAME[sl].toLowerCase();
    const L = getLoadout(), bars = (k) => { const b = statBars(applyAttachments(k, getCfg(k))); return ['Daño', 'Alcance', 'Cadencia'].map((n) => h('div', { class: 'pb' }, h('em', {}, n), h('div', { class: 'bar' }, h('u', { style: `width:${Math.round(b[n])}%` })))); };
    pickG.replaceChildren(...WKEYS.map((k) => h('button', { type: 'button', class: 'pt', 'data-k': k, 'aria-pressed': String(L[sl] === k), onclick: () => { setSlot(sl, k); setView('home'); } },
      h('img', { src: iconURL(k, '#ffffff', 320), alt: '' }), h('b', {}, WEAPONS[k].name), h('small', {}, (TYPE[WEAPONS[k].type] || '') + (L[sl === 'p' ? 's' : 'p'] === k ? ' · en ' + SLOTNAME[sl === 'p' ? 's' : 'p'].toLowerCase() : '')), ...bars(k))));
    setView('pick');
  }
  /** Pone el arma k en la ranura sl; si ya estaba en la otra se intercambian (siempre dos armas distintas). */
  function setSlot(sl, k) {
    const L = getLoadout(), o = sl === 'p' ? 's' : 'p', n = { ...L, [sl]: k };
    if (L[o] === k) n[o] = L[sl];
    saveLoadout(n); game.refreshLoadout && game.refreshLoadout();
  }
  function openBench(sl, k) { target = sl; if (k) { key = k; cfg = getCfg(k); yawOff = 0; if (!slotsOf(k).includes(slot)) slot = slotsOf(k)[0]; } setView('bench'); }
  function equipHere() { setSlot(target, key); UI.toast(WEAPONS[key].name + ' equipada como ' + SLOTNAME[target].toLowerCase()); setView('home'); }

  function setView(v) {
    view = v; root.dataset.view = v;
    home.hidden = v !== 'home'; pick_.hidden = v !== 'pick'; bench.hidden = v !== 'bench'; equip.hidden = v !== 'bench';
    title.textContent = v === 'home' ? 'Equipamiento' : 'Equipamiento';
    sub.textContent = v === 'home' ? 'Elige qué llevas a la partida' : v === 'bench' ? 'Accesorios y estadísticas' : '';
    back.textContent = v === 'home' ? '‹ Volver' : '‹ Atrás';
    if (v === 'bench') { equip.textContent = 'Equipar como ' + SLOTNAME[target].toLowerCase(); if (!lo3d) enter3d(); cfg = getCfg(key); build(); render(); requestAnimationFrame(fit); }
    else { if (lo3d) leave3d(); if (v === 'home') renderHome(); }
  }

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

  function enter3d() {
    lo3d = true;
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
  }
  function leave3d() {
    lo3d = false;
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
  function close() { if (lo3d) leave3d(); (game.backToMain && game.backToMain()) || UI.show('main'); }

  // arrastrar con el dedo / ratón gira el arma un poco sobre la mesa
  const cv = game.renderer.canvas;
  cv.addEventListener('pointerdown', (e) => { if (UI.current === 'armory') drag = { id: e.pointerId, x: e.clientX }; });
  addEventListener('pointermove', (e) => { if (drag && e.pointerId === drag.id) { yawOff = clamp(yawOff + (e.clientX - drag.x) * 0.006, -0.9, 0.9); drag.x = e.clientX; } });
  addEventListener('pointerup', (e) => { if (drag && e.pointerId === drag.id) drag = null; });
  addEventListener('pointercancel', () => { drag = null; });

  game.openArmory = () => { UI.show('armory'); setView('home'); };
  game.armory = { setCfg: (c) => { if (view !== 'bench') openBench('p', key); cfg = { ...cfg, ...c }; commit(); }, pick: (k) => { if (view !== 'bench') openBench('p', k); pick(k); }, setView, openPick, openBench, setSlot, get view() { return view; }, get key() { return key; }, get cfg() { return cfg; } };
  return root;
}
