// Catálogo de mapas y cargador (construye / destruye el mapa activo y aplica su ambiente: niebla, luces, cielo).
import { B } from '../../engine/babylon.js';
import * as kepler from './kepler.js';
import * as foundry from './foundry.js';
import * as glacier from './glacier.js';
import * as garden from './garden.js';
import { createAmbience } from './ambience.js';

export const MAPS = { kepler, foundry, glacier, garden };
export const MAP_IDS = Object.keys(MAPS);
export const DEFAULT_MAP = 'kepler';
export const getMap = (id) => MAPS[id] || MAPS[DEFAULT_MAP];
export const isMapId = (id) => typeof id === 'string' && Object.prototype.hasOwnProperty.call(MAPS, id);
/** Elige un mapa al azar (opción «Aleatorio»). */
export const randomMapId = () => MAP_IDS[(Math.random() * MAP_IDS.length) | 0];

const C3 = (h) => (Array.isArray(h) ? new B.Color3(h[0], h[1], h[2]) : B.Color3.FromHexString(h));

/** Aplica niebla, color de fondo y luces de un mapa. */
export function applyEnv(def, scene, renderer) {
  const e = def.ENV;
  scene.fogColor = C3(e.fog); scene.fogDensity = e.density; scene.clearColor = new B.Color4(e.clear[0], e.clear[1], e.clear[2], 1);
  const hemi = scene.getLightByName('h'), sun = renderer.sun;
  if (hemi) { hemi.intensity = e.hemi.i; hemi.diffuse = C3(e.hemi.d); hemi.groundColor = C3(e.hemi.g); }
  sun.direction = new B.Vector3(...e.sun.dir).normalize(); sun.intensity = e.sun.i; sun.diffuse = C3(e.sun.d);
}

/**
 * Construye el mapa `id` con el ambiente dinámico `amb` ({p,s,t}, ver ambience.js; sin él, aleatorio). Devuelve {id, def, built, dispose()}: dispose elimina las mallas, texturas y el cielo creados.
 * (Los materiales con nombre se cachean en Geometry.mat y se reutilizan si el mapa vuelve a cargarse.)
 */
export function loadMap(id, scene, renderer, TX, amb) {
  const def = getMap(id);
  const m0 = new Set(scene.meshes), t0 = new Set(scene.textures), n0 = new Set(scene.transformNodes);
  const built = def.build(scene, renderer, TX) || {};
  const meshes = scene.meshes.filter((m) => !m0.has(m)), texs = scene.textures.filter((t) => !t0.has(t)), nodes = scene.transformNodes.filter((n) => !n0.has(n));
  for (const m of meshes) m.computeWorldMatrix(true); // los rayos del grafo de navegación necesitan matrices al día antes del primer fotograma
  applyEnv(def, scene, renderer);
  const ambience = createAmbience({ def, built, meshes }, scene, renderer, amb);
  const eng = scene.getEngine();
  const obs = scene.onBeforeRenderObservable.add(() => { if (built.tick) built.tick(); ambience.update(Math.min(0.25, eng.getDeltaTime() / 1000 || 0)); });
  renderer.refreshStaticShadows();
  return {
    id: def.id, def, built, ambience,
    dispose() {
      scene.onBeforeRenderObservable.remove(obs);
      ambience.dispose();
      const rl = renderer.shadows.getShadowMap().renderList;
      for (const m of meshes) { const i = rl ? rl.indexOf(m) : -1; if (i >= 0) rl.splice(i, 1); }
      for (const m of meshes) { if (m.material && /^sky/.test(m.material.name)) m.material.dispose(); m.dispose(); }
      for (const n of nodes) n.dispose();
      for (const t of texs) { if (!t.isDisposed || !t.isDisposed()) try { t.dispose(); } catch (e) { /* ya liberada */ } }
    },
  };
}
