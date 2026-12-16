// Modelo de la granada: cuerpo con franjas luminosas (que parpadean más rápido antes de explotar), palanca y anilla.
import { B } from '../engine/babylon.js';
import { bev, mat, mergeChildren } from '../engine/Geometry.js';

const MB = B.MeshBuilder;
/** Devuelve { n: nodo raíz, bands: nodo de franjas luminosas (se activa/desactiva para parpadear) }. */
export function buildGrenade(scene, parent, scale = 1, forView = false) {
  const n = new B.TransformNode('grenade', scene); n.parent = parent; n.scaling.setAll(scale);
  const body = mat('grBody', '#3b4652', { spec: 0.6, pow: 60 }), dk = mat('grDark', '#1e2329', { spec: 0.5 }), lt = mat('grMetal', '#a9b4bf', { spec: 0.8, pow: 80 });
  const glow = mat('grGlow', '#000000', { em: '#ff7a2a', noLight: true });
  const add = (m, mt, x, y, z, p = n) => { m.parent = p; m.position.set(x, y, z); m.material = mt; m.isPickable = false; return m; };
  add(MB.CreateCylinder('gb', { diameter: 0.1, height: 0.15, tessellation: 12 }, scene), body, 0, 0, 0);
  add(MB.CreateSphere('gb', { diameter: 0.1, segments: 6 }, scene), body, 0, 0.075, 0).scaling.y = 0.45;
  add(MB.CreateSphere('gb', { diameter: 0.1, segments: 6 }, scene), body, 0, -0.075, 0).scaling.y = 0.45;
  add(MB.CreateCylinder('gb', { diameter: 0.045, height: 0.035, tessellation: 8 }, scene), lt, 0, 0.115, 0);
  add(bev(0.016, 0.1, 0.03, 0.004), lt, 0.05, 0.05, 0);          // palanca
  add(MB.CreateTorus('gb', { diameter: 0.04, thickness: 0.005, tessellation: 10 }, scene), lt, 0.03, 0.14, 0).rotation.x = Math.PI / 2; // anilla
  add(MB.CreateTorus('gb', { diameter: 0.105, thickness: 0.012, tessellation: 12 }, scene), dk, 0, -0.045, 0);
  mergeChildren(n, false);
  const bands = new B.TransformNode('grBands', scene); bands.parent = n;
  for (const y of [-0.025, 0.025]) add(MB.CreateTorus('gl', { diameter: 0.104, thickness: 0.011, tessellation: 14 }, scene), glow, 0, y, 0, bands);
  for (let i = 0; i < 4; i++) { const s = add(bev(0.012, 0.1, 0.012, 0.003), glow, Math.cos(i * 1.5708) * 0.052, 0, Math.sin(i * 1.5708) * 0.052, bands); s.rotation.y = -i * 1.5708; }
  mergeChildren(bands, false);
  if (forView) n.getChildMeshes().forEach((m) => { m.renderingGroupId = 1; });
  return { n, bands };
}
