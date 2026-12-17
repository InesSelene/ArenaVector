// Arnés de exportación (solo herramienta, NO forma parte del bundle del juego).
// Lo sirve Vite con root = raíz del repo y lo maneja tools/export-data.mjs con Chromium sin cabeza.
// Expone window.AVEXPORT = { weapons(), map(id) } con datos JSON-puros y el .glb en base64.
import { B } from '../../client/src/engine/babylon.js';
import 'babylonjs-serializers'; // añade BABYLON.GLTF2Export (solo en esta herramienta)
import { Renderer } from '../../client/src/engine/Renderer.js';
import { initGeometry } from '../../client/src/engine/Geometry.js';
import { createTextures } from '../../client/src/engine/Textures.js';
import { WEAPONS, RC_PAT, START } from '../../client/src/game/weapons.js';
import { MAPS, MAP_IDS, loadMap } from '../../client/src/game/maps/index.js';
import { buildWeapon } from '../../client/src/game/weapons.js';
import { mat } from '../../client/src/engine/Geometry.js';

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

/** Color medio de una textura dinámica (canvas 2D): sustituye a la textura en el .glb (el nativo aún no usa texturas). */
function avgColor(tex) {
  try {
    const g = tex.getContext(), s = tex.getSize(), d = g.getImageData(0, 0, s.width, s.height).data;
    let r = 0, gg = 0, b = 0, n = 0;
    for (let i = 0; i < d.length; i += 16) { r += d[i]; gg += d[i + 1]; b += d[i + 2]; n++; }
    return new B.Color3(r / n / 255, gg / n / 255, b / n / 255);
  } catch (e) { return null; }
}

let HID = null;
/** Material mínimo para las piezas de colisión sin material (el exportador las omite si no tienen). */
const hidMat = (scene) => HID && HID.getScene() === scene ? HID : (HID = new B.StandardMaterial('hidCol', scene));

let boot = null;
function setup() {
  if (boot) return boot;
  const renderer = new Renderer(document.getElementById('c'), { quality: 'bajo' });
  initGeometry(renderer.scene, renderer.shadows, false);
  const TX = createTextures(renderer.scene, { size: 64, bump: false });
  return (boot = { renderer, TX });
}

window.AVEXPORT = {
  ids: () => MAP_IDS.slice(),
  weapons() { return plain({ version: 1, WEAPONS, RC_PAT, START }, 'weapons'); },
  async map(id) {
    const { renderer, TX } = setup(), { scene } = renderer;
    const m = loadMap(id, scene, renderer, TX), def = m.def;
    // --- JSON de datos ---
    const data = { id: def.id, name: def.name, desc: def.desc, size: def.size, ENV: def.ENV, SPAWNS: def.SPAWNS, PICKS: def.PICKS, PADS: def.PADS, WAYPOINTS: def.WAYPOINTS };
    if (def.LINKS) data.LINKS = def.LINKS;
    if (typeof def.navNodes === 'function') data.navNodes = def.navNodes();
    data.PREVIEW = def.PREVIEW;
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
    for (const mt of mats) {
      if (mt.diffuseTexture) { const c = avgColor(mt.diffuseTexture); if (c) mt.diffuseColor = c.multiply(mt.diffuseColor); mt.diffuseTexture = null; }
      mt.bumpTexture = null; mt.emissiveTexture = null;
      if (mt.name.startsWith('mCore') || mt.disableLighting) { /* emisivos: se conserva emissiveColor */ }
    }
    const keepSet = new Set(keep);
    const data2 = await B.GLTF2Export.GLBAsync(scene, 'map', { shouldExportNode: (n) => (n instanceof B.AbstractMesh ? keepSet.has(n) : n.getClassName() === 'TransformNode'), exportUnusedUVs: false });
    const file = Object.keys(data2.files).find((k) => k.endsWith('.glb'));
    const glb = await b64(data2.files[file]);
    return { json, glb, meshes: keep.length };
  },
};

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
window.AVEXPORT_READY = true;
