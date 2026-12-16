// Utilidades de malla: biselados, extremidades, fusión por material, caché de materiales.
import { B } from './babylon.js';

const V3 = B.Vector3, MB = B.MeshBuilder;
export const C3 = (h) => B.Color3.FromHexString(h);
const ctx = { scene: null, shadows: null, charShadows: false };
export function initGeometry(scene, shadows, charShadows) { ctx.scene = scene; ctx.shadows = shadows; ctx.charShadows = charShadows; }

const MC = {};
/** Material estándar con caché por clave. */
export function mat(key, hex, o = {}) {
  if (MC[key]) return MC[key];
  const m = new B.StandardMaterial(key, ctx.scene);
  m.diffuseColor = C3(hex);
  const s = o.spec ?? 0.3;
  m.specularColor = new B.Color3(s, s, s); m.specularPower = o.pow ?? 48;
  if (o.em) m.emissiveColor = C3(o.em);
  if (o.tx) {
    m.diffuseTexture = o.tx.t;
    if (o.tx.n) { m.bumpTexture = o.tx.n; m.bumpTexture.level = o.bl ?? 0.7; }
  }
  if (o.emTex) m.emissiveTexture = o.emTex;
  if (o.noLight) m.disableLighting = true;
  if (o.alpha != null) m.alpha = o.alpha;
  return (MC[key] = m);
}
export const hasMat = (k) => !!MC[k];

/** Prisma con bordes biselados (aplanado). */
export function bev(w, h, d, c, taper = 1) {
  const x = w / 2, y = h / 2;
  const sh = [[-x + c, -y], [x - c, -y], [x, -y + c], [x, y - c], [x - c, y], [-x + c, y], [-x, y - c], [-x, -y + c], [-x + c, -y]].map((p) => new V3(p[0], p[1], 0));
  const m = MB.ExtrudeShapeCustom('bv', { shape: sh, path: [new V3(0, 0, -d / 2), new V3(0, 0, d / 2)], scaleFunction: (i) => (i ? taper : 1), rotationFunction: () => 0, cap: B.Mesh.CAP_ALL }, ctx.scene);
  m.convertToFlatShadedMesh();
  return m;
}

const UPV = new V3(0, 1, 0);
/** Segmento cápsula entre dos puntos (con placa de armadura y tira luminosa opcionales). */
export function limb(parent, a, b, r, suit, armor, glowM) {
  const d = b.subtract(a), L = d.length(), n = new B.TransformNode('lb', ctx.scene);
  n.parent = parent; n.position = V3.Center(a, b);
  n.rotationQuaternion = new B.Quaternion();
  B.Quaternion.FromUnitVectorsToRef(UPV, d.normalize(), n.rotationQuaternion);
  const c = MB.CreateCapsule('p', { radius: r, height: L + r, tessellation: 10, subdivisions: 1 }, ctx.scene);
  c.parent = n; c.material = suit;
  if (armor) { const p = bev(r * 2.1, L * 0.62, r * 2.1, r * 0.5, 0.85); p.parent = n; p.material = armor; p.position.y = L * 0.05; }
  if (glowM) { const s = bev(0.02, L * 0.4, 0.02, 0.006); s.parent = n; s.material = glowM; s.position.set(0, L * 0.05, r * 1.06); }
  return n;
}

/** Fusiona los hijos directos (malla) de un nodo en una sola malla multimaterial. */
export function mergeChildren(node, shadow = false) {
  const list = node.getChildMeshes(true).filter((m) => !m.metadata && m.name !== 'blob' && m.name !== 'keep');
  if (!list.length) return null;
  if (list.length === 1) { if (shadow && ctx.shadows) ctx.shadows.addShadowCaster(list[0]); return list[0]; }
  node.computeWorldMatrix(true);
  list.forEach((m) => m.computeWorldMatrix(true));
  // ordenar por material: así las piezas del mismo material quedan contiguas y se dibujan en UNA sola llamada
  const mats = [...new Set(list.map((m) => m.material))];
  list.sort((a, b) => mats.indexOf(a.material) - mats.indexOf(b.material));
  const mm = B.Mesh.MergeMeshes(list, true, true, undefined, true, true);
  coalesceSubMeshes(mm);
  mm.isPickable = false; mm.setParent(node);
  if (shadow && ctx.shadows) ctx.shadows.addShadowCaster(mm);
  return mm;
}
/** Une submallas consecutivas que usan el mismo material (MergeMeshes crea una por pieza = una llamada de dibujo por pieza). */
export function coalesceSubMeshes(mm) {
  const subs = mm.subMeshes; if (!subs || subs.length < 2) return mm;
  const nv = mm.getTotalVertices(), out = [];
  for (const s of subs) {
    const l = out[out.length - 1];
    if (l && l.mi === s.materialIndex && l.is + l.ic === s.indexStart) l.ic += s.indexCount;
    else out.push({ mi: s.materialIndex, is: s.indexStart, ic: s.indexCount });
  }
  if (out.length === subs.length) return mm;
  mm.releaseSubMeshes();
  for (const o of out) new B.SubMesh(o.mi, 0, nv, o.is, o.ic, mm);
  return mm;
}
export const casts = () => ctx.charShadows;
/** Añade una malla al generador de sombras (solo si la calidad lo permite). */
export const addCaster = (m) => { if (ctx.charShadows && ctx.shadows) ctx.shadows.addShadowCaster(m); };
export const tess = () => (ctx.charShadows ? 12 : 8);
