// Arnés de exportación (solo herramienta, NO forma parte del bundle del juego).
// Lo sirve Vite con root = raíz del repo y lo maneja tools/export-data.mjs con Chromium sin cabeza.
// Expone window.AVEXPORT = { weapons(), map(id) } con datos JSON-puros y el .glb en base64.
import { B } from '../../client/src/engine/babylon.js';
import 'babylonjs-serializers'; // añade BABYLON.GLTF2Export (solo en esta herramienta)
import { Renderer } from '../../client/src/engine/Renderer.js';
import { initGeometry } from '../../client/src/engine/Geometry.js';
import { createTextures } from '../../client/src/engine/Textures.js';
import { WEAPONS, RC_PAT, START, iconURL, WKEYS } from '../../client/src/game/weapons.js';
import { MAPS, MAP_IDS, loadMap } from '../../client/src/game/maps/index.js';
import { buildWeapon } from '../../client/src/game/weapons.js';
import { mat } from '../../client/src/engine/Geometry.js';
import { buildWorkshop, TY } from '../../client/src/game/armoryScene.js';
import { COLORS, VISORS, HELMETS, CHESTS, SHOULDERS, KNEES, PACKS, EMBLEMS, FINISHES, defaultLoadout, drawEmblem } from '../../client/src/game/soldier.js';
import { SLOTS as ATT_SLOTS, SLOT_NAMES, CATALOG, ALLOWED, DEFAULTS } from '../../client/src/game/attachments.js';
import { WEATHERS, DAY_SECONDS, ambAt } from '../../client/src/game/maps/ambience.js';

/** Copia profunda a JSON puro; falla si hay funciones u otros valores no serializables (la lógica no se puede portar a ciegas). */
function plain(v, path) {
  if (typeof v === 'function') throw new Error(`Valor no serializable (función) en ${path}`);
  if (typeof v === 'number') { if (!Number.isFinite(v)) throw new Error(`Número no finito en ${path}`); return v; }
  if (v === null || typeof v === 'string' || typeof v === 'boolean') return v;
  if (v === undefined) throw new Error(`Valor undefined en ${path}`);
  if (Array.isArray(v)) return v.map((x, i) => plain(x, `${path}[${i}]`));
  if (typeof v === 'object') { const o = {}; for (const k of Object.keys(v)) o[k] = plain(v[k], `${path}.${k}`); return o; }
  throw new Error(`Tipo no soportado (${typeof v}) en ${path}`);
}

const b64 = (blob) => new Promise((res, rej) => { const r = new FileReader(); r.onload = () => res(String(r.result).split(',')[1]); r.onerror = rej; r.readAsDataURL(blob); });

let HID = null;
/** Material mínimo para las piezas de colisión sin material (el exportador las omite si no tienen). */
const hidMat = (scene) => HID && HID.getScene() === scene ? HID : (HID = new B.StandardMaterial('hidCol', scene));

let boot = null;
function setup() {
  if (boot) return boot;
  const renderer = new Renderer(document.getElementById('c'), { quality: 'bajo' });
  initGeometry(renderer.scene, renderer.shadows, false);
  // texturas de 512 px como Medio/Alto de la web (se exportan a data/textures/; el nativo las reduce a 256 en Baja y genera el mapa de normales al cargar); Math.random sembrado para que la exportación sea reproducible
  const rnd0 = Math.random; let seed = 12345;
  Math.random = () => ((seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0) / 4294967296);
  const TX = createTextures(renderer.scene, { size: 512, bump: false });
  Math.random = rnd0;
  return (boot = { renderer, TX });
}

/** Clima por mapa: frecuencias con que ambience.js elige cada tipo (se muestrea ambAt con muchas semillas; MAP_WX no se exporta). */
function weatherWeights(id) {
  const n = {};
  for (let s = 1; s <= 3000; s++) { const w = ambAt(id, { p: 0, s: s * 2654435761 >>> 0, t: 0 }, 30 + (s % 7) * 70).w; n[w] = (n[w] || 0) + 1; }
  const out = {}; for (const k in n) out[k] = Math.round(n[k] / 30) / 100;
  return out;
}
const rgb = (c) => [+c.r.toFixed(4), +c.g.toFixed(4), +c.b.toFixed(4)];

window.AVEXPORT = {
  ids: () => MAP_IDS.slice(),
  /** Texturas procedurales compartidas (PNG base64) */
  textures() {
    const { TX } = setup(), out = {};
    for (const k of Object.keys(TX)) { const t = TX[k].t; out[k] = t.getContext().canvas.toDataURL('image/png').split(',')[1]; }
    return out;
  },
  weapons() { return plain({ version: 1, WEAPONS, RC_PAT, START }, 'weapons'); },
  async map(id) {
    const { renderer, TX } = setup(), { scene } = renderer;
    const m = loadMap(id, scene, renderer, TX, { p: 0, s: 0, t: 0 }), def = m.def;
    const skyMesh = scene.meshes.find((x) => x.name === 'sky'), skyM = skyMesh && skyMesh.material;
    const skyTex = skyM && (skyM.diffuseTexture || skyM.emissiveTexture);
    const skyPng = skyTex ? skyTex.getContext().canvas.toDataURL('image/png').split(',')[1] : null;
    // --- JSON de datos ---
    const data = { id: def.id, name: def.name, desc: def.desc, size: def.size, ENV: def.ENV, SPAWNS: def.SPAWNS, PICKS: def.PICKS, PADS: def.PADS, WAYPOINTS: def.WAYPOINTS };
    if (def.LINKS) data.LINKS = def.LINKS;
    if (typeof def.navNodes === 'function') data.navNodes = def.navNodes();
    data.PREVIEW = def.PREVIEW;
    if (skyTex) data.sky = { file: `maps/${id}_sky.png`, rotY: +skyMesh.rotation.y.toFixed(4) };
    data.AMB = { daySeconds: DAY_SECONDS, weatherSeconds: 70, weights: weatherWeights(id), weathers: WEATHERS };
    const json = plain(data, id);
    // --- geometría ---
    const keep = [];
    for (const mesh of scene.meshes) {
      if (!mesh.getTotalVertices || mesh.getTotalVertices() === 0) continue;
      if (!mesh.isEnabled()) continue;
      const hidCol = !mesh.isVisible && mesh.checkCollisions; // piezas de colisión tras mergeLevel (pueden no tener material)
      if (!mesh.material && !hidCol) continue;
      if (/^sky/i.test(mesh.name) || (mesh.material && /^sky/i.test(mesh.material.name))) continue; // cielo: no es geometría de nivel
      if (!mesh.isVisible && !hidCol) continue; // invisible sin colisión: nada que exportar
      if (hidCol && !mesh.material) mesh.material = hidMat(scene);
      keep.push(mesh);
    }
    const mats = new Set();
    let i = 0;
    for (const mesh of keep) {
      // prefijo que lee el nativo: col_ = se dibuja y choca, vis_ = solo se dibuja, hid_ = colisión invisible (piezas tras mergeLevel)
      mesh.name = (!mesh.isVisible ? 'hid_' : mesh.checkCollisions ? 'col_' : 'vis_') + (i++);
      mesh.isVisible = true; // el exportador de Babylon omite mallas invisibles
      if (mesh.material !== HID) mats.add(mesh.material);
    }
    // Tabla de materiales (valores tal cual los ve Babylon, en gamma): el .glb solo aporta geometría, normales y UV.
    const texKey = new Map(Object.keys(TX).map((k) => [TX[k].t, k]));
    const tbl = {};
    for (const mt of mats) {
      const e0 = mt._amb0 || mt.emissiveColor, d = mt.diffuseColor;
      const e = { base: rgb(d), emit: rgb(e0), alpha: +(mt.alpha ?? 1).toFixed(3), unlit: !!mt.disableLighting, spec: +(mt.specularColor ? mt.specularColor.r : 0).toFixed(3) };
      if (mt.diffuseTexture && texKey.has(mt.diffuseTexture)) { e.tex = texKey.get(mt.diffuseTexture); e.u = mt.diffuseTexture.uScale; e.v = mt.diffuseTexture.vScale; }
      if (mt.name === 'fLava') e.pulse = [0.82, 0.12, 500]; // «la lava respira» (foundry.js: tick)
      tbl[mt.name] = e;
      mt.diffuseTexture = null; mt.bumpTexture = null; mt.emissiveTexture = null;
    }
    json.mats = plain(tbl, id + ".mats");
    const keepSet = new Set(keep);
    const data2 = await B.GLTF2Export.GLBAsync(scene, 'map', { shouldExportNode: (n) => (n instanceof B.AbstractMesh ? keepSet.has(n) : n.getClassName() === 'TransformNode'), exportUnusedUVs: true });
    const file = Object.keys(data2.files).find((k) => k.endsWith('.glb'));
    const glb = await b64(data2.files[file]);
    return { json, glb, sky: skyPng, meshes: keep.length };
  },
};

/** Personalización del soldado (paletas, nombres de piezas, valores por defecto) y accesorios de armas (CATALOG/ALLOWED/DEFAULTS con sus modificadores) como datos planos. */
window.AVEXPORT.customize = () => plain({
  version: 1,
  colors: COLORS, visors: VISORS, helmets: HELMETS, chests: CHESTS, shoulders: SHOULDERS, knees: KNEES, packs: PACKS, emblems: EMBLEMS, finishes: FINISHES,
  defaults: defaultLoadout(),
}, 'customize');
window.AVEXPORT.attachments = () => plain({ version: 1, slots: ATT_SLOTS, slotNames: SLOT_NAMES, catalog: CATALOG, allowed: ALLOWED, defaults: DEFAULTS }, 'attachments');

/* ---------- armas: vista previa lateral y exportación .glb ---------- */
let WP = null;
const TEAM = '#2a6bd6';
function mountWeapon(key, cfg) {
  const { renderer } = setup(), { scene } = renderer;
  if (WP) { WP.dispose(false, false); WP = null; }
  const root = new B.TransformNode('wroot', scene);
  const tc = mat('tcPrev', TEAM, { spec: 0.4, pow: 40 });
  WP = buildWeapon(key, TEAM, root, B.Vector3.Zero(), tc, { forView: false, glass: true, cfg });
  return WP;
}
window.AVEXPORT.preview = async function (key, cfg, yaw = -Math.PI / 2, pitch = 0.12, w = 1000, h = 520, dist = 1.35) {
  const { renderer } = setup(), { scene, engine } = renderer, g = mountWeapon(key, cfg);
  const c = renderer.canvas; c.style.width = w + 'px'; c.style.height = h + 'px'; engine.setSize(w, h); engine.setHardwareScalingLevel(1);
  scene.clearColor = new B.Color4(0.16, 0.19, 0.23, 1); scene.fogMode = 0;
  const cam = new B.FreeCamera('pv', B.Vector3.Zero(), scene), tgt = new B.Vector3(0.12, 0, 0.12);
  cam.position = tgt.add(new B.Vector3(Math.sin(yaw) * Math.cos(pitch), Math.sin(pitch), Math.cos(yaw) * Math.cos(pitch)).scale(dist)); cam.setTarget(tgt); cam.fov = 0.55; cam.minZ = 0.02;
  scene.activeCamera = cam;
  scene.autoClear = true;
  await new Promise((r) => scene.executeWhenReady(r));
  for (let i = 0; i < 4; i++) { scene.render(); await new Promise((r) => setTimeout(r, 60)); }
  const url = c.toDataURL('image/png'); cam.dispose(); return url;
};
window.AVEXPORT.stats = function (key, cfg) {
  const g = mountWeapon(key, cfg);
  const meshes = g.getChildMeshes(false).filter((m) => m.getTotalVertices && m.getTotalVertices() > 0 && m.name !== 'keep');
  let tris = 0, calls = 0; for (const m of meshes) { tris += m.getTotalIndices() / 3; calls += m.subMeshes ? m.subMeshes.length : 1; }
  return { meshes: meshes.length, tris: Math.round(tris), calls };
};

/** Arma como .glb: mallas fusionadas por material + nodos con nombre (muzzle, grip, fore, mag, charge, optic_eye) en coordenadas del arma. */
window.AVEXPORT.weaponGlb = async function (key, cfg) {
  const { renderer } = setup(), { scene } = renderer, g = mountWeapon(key, cfg);
  const mk = (name, pos, parent) => { const n = new B.TransformNode(name, scene); n.parent = parent || g; n.position.copyFrom(pos); return n; };
  g.muzzle.name = 'muzzle';
  mk('grip', g.grip); mk('fore', g.fore); mk('charge', g.charge);
  mk('optic_eye', new B.Vector3(0, g.optic.eye[0], g.optic.eye[1]));
  if (g.magNode) g.magNode.name = 'mag';
  if (g.bolt) g.bolt.name = 'bolt';
  if (g.slide) g.slide.name = 'slide';
  const keep = new Set();
  for (const m of g.getChildMeshes(false)) {
    if (!m.getTotalVertices || m.getTotalVertices() === 0 || m.name === 'keep' || !m.material) continue;
    const mt = m.material; mt.diffuseTexture = null; mt.specularTexture = null; mt.bumpTexture = null; mt.emissiveTexture = null;
    m.name = 'mesh_' + mt.name; m.isVisible = true; keep.add(m);
  }
  g.name = key;
  const out = await B.GLTF2Export.GLBAsync(scene, 'w', { shouldExportNode: (n) => n === g || (n instanceof B.AbstractMesh ? keep.has(n) : n.getClassName() === 'TransformNode' && n.isDescendantOf(g)), exportUnusedUVs: false });
  const file = Object.keys(out.files).find((k) => k.endsWith('.glb'));
  const buf = new Uint8Array(await out.files[file].arrayBuffer()); let bin = ''; for (let i = 0; i < buf.length; i += 0x8000) bin += String.fromCharCode.apply(null, buf.subarray(i, i + 0x8000));
  return btoa(bin);
};
/** Captura de referencia de la versión web (para comparar con --shot del nativo). Cámara en coordenadas de Babylon; yaw/pitch en grados como `--yaw/--pitch` del nativo.
 *  amb = {p: fase del día 0..1, s: semilla del clima, t: segundos}. 1280x720, tamaño CSS fijo. */
window.AVEXPORT.shot = async function (id, pos, yawDeg, pitchDeg, amb, w = 1280, h = 720) {
  const { renderer, TX } = setup(), { scene, engine } = renderer;
  const c = renderer.canvas; c.style.width = w + 'px'; c.style.height = h + 'px'; engine.setSize(w, h); engine.setHardwareScalingLevel(1);
  const m = loadMap(id, scene, renderer, TX, amb || { p: 0, s: 1, t: 0 });
  // ambience.js pasa la textura del cielo a diffuseTexture con disableLighting (sale negro en headless): para la referencia se vuelve a emisiva (sin tinte)
  { const sk = scene.getMeshByName('sky'), sm = sk && sk.material; if (sm && sm.diffuseTexture) { sm.emissiveTexture = sm.diffuseTexture; sm.diffuseTexture = null; sm.emissiveColor = B.Color3.Black(); } }
  const cam = new B.FreeCamera('shotcam', new B.Vector3(pos[0], pos[1], pos[2]), scene);
  cam.rotation.y = -yawDeg * Math.PI / 180; cam.rotation.x = -pitchDeg * Math.PI / 180; cam.fov = 72 * Math.PI / 180; cam.minZ = 0.08; cam.maxZ = 600;
  scene.activeCamera = cam; scene.autoClear = true;
  await new Promise((r) => scene.executeWhenReady(r));
  for (let i = 0; i < 12; i++) { scene.render(); await new Promise((r) => setTimeout(r, 50)); }
  const url = c.toDataURL('image/png'); cam.dispose(); m.dispose(); return url;
};
/** Mesa de trabajo del armero (armoryScene.js) como .glb: una sola malla estática con 8 materiales (slot = tipo, ver data/README.md), con la cara superior del tapete en y = 0
 *  y sin texturas, luces ni sombra falsa (el nativo ilumina con su hemisférica + sol). Las balas sueltas (instancias) se convierten en mallas normales. */
window.AVEXPORT.workshopGlb = async function () {
  const { renderer } = setup(), { scene } = renderer;
  const ws = buildWorkshop(scene, { shadows: false });
  const GROUPS = [/Room|Floor|Wall|Black/, /Wood/, /Felt/, /Olive|Box#4b5240|Box#3f4540/, /Tan|Box#7a|Box#6b|Box#5a/, /Brass|Copper/, /Steel|Shade/, /Bulb/];
  const base = ['#17120f', '#4a3626', '#2a2d31', '#4b5240', '#7a6a47', '#b58a3a', '#5a6068', '#000000'];
  const mats = base.map((c, i) => { const m = new B.StandardMaterial('ws' + i, scene); m.diffuseColor = B.Color3.FromHexString(c); m.specularColor = B.Color3.Black(); if (i === 7) m.emissiveColor = B.Color3.FromHexString('#ffd9a0'); return m; });
  const groupOf = (name) => { const i = GROUPS.findIndex((re) => re.test(name)); return i < 0 ? 3 : i; };
  const meshes = ws.root.getChildMeshes(false);
  const keep = new Set();
  for (const m of meshes.slice()) {
    if (m.name === 'awBlob') { m.dispose(); continue; }
    if (m.getClassName() === 'InstancedMesh') {
      const c = m.sourceMesh.clone('awBulletC', ws.root); c.isVisible = true; c.setEnabled(true);
      c.position.copyFrom(m.position); c.rotation.copyFrom(m.rotation); c.scaling.copyFrom(m.scaling);
      c.material = m.sourceMesh.material; m.dispose(); keep.add(c); continue;
    }
    if (m.getTotalVertices && m.getTotalVertices() > 0 && m.material) keep.add(m);
  }
  for (const m of ws.root.getChildMeshes(false)) { if (m.name === 'awBullet') m.dispose(); }
  for (const m of [...keep]) {
    if (m.isDisposed()) { keep.delete(m); continue; }
    const g = /Bullet/.test(m.name) ? 5 : groupOf(m.material.name);
    m.material = mats[g]; m.isVisible = true; m.name = 'mesh_ws' + g;
  }
  ws.root.position.y = -TY; ws.root.name = 'workshop';
  const out = await B.GLTF2Export.GLBAsync(scene, 'ws', { shouldExportNode: (n) => n === ws.root || (n instanceof B.AbstractMesh ? keep.has(n) : n.getClassName() === 'TransformNode' && n.isDescendantOf(ws.root)), exportUnusedUVs: false });
  const file = Object.keys(out.files).find((k) => k.endsWith('.glb'));
  const buf = new Uint8Array(await out.files[file].arrayBuffer()); let bin = ''; for (let i = 0; i < buf.length; i += 0x8000) bin += String.fromCharCode.apply(null, buf.subarray(i, i + 0x8000));
  return btoa(bin);
};
/** Siluetas de las armas (las mismas del HUD y del armero de la web) en blanco sobre transparente, 256x128 por arma. */
/** Los 10 emblemas de soldier.js (drawEmblem) en un atlas de 5 x 2 celdas, blanco sobre transparente (el color del emblema `ec` se aplica en el nativo). */
window.AVEXPORT.emblems = (cell = 128, cols = 5) => {
  const n = EMBLEMS.length, rows = Math.ceil(n / cols), c = document.createElement('canvas'); c.width = cols * cell; c.height = rows * cell;
  const g = c.getContext('2d');
  for (let i = 0; i < n; i++) { g.save(); g.translate((i % cols) * cell, Math.floor(i / cols) * cell); drawEmblem(g, i, cell, '#ffffff'); g.restore(); }
  return { png: c.toDataURL('image/png').split(',')[1], cell, cols, rows, names: EMBLEMS };
};
window.AVEXPORT.weaponIcons = () => { const o = {}; for (const k of WKEYS) o[k] = iconURL(k, '#ffffff', 256).split(',')[1]; return o; };
window.AVEXPORT_READY = true;
