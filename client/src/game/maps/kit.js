// Utilidades comunes de los mapas: bloques por material (fusionados al final), rampas, cielo, ayudas de colocación.
import { B } from '../../engine/babylon.js';

const MB = B.MeshBuilder;
export const rnd = (a, b) => a + Math.random() * (b - a);
/** Generador pseudoaleatorio determinista: el mismo mapa en todos los clientes (la decoración no afecta a la física, pero sí al aspecto). */
export function rng(seed) { let s = seed >>> 0; return () => ((s = (s * 1664525 + 1013904223) >>> 0) / 4294967296); }

/**
 * Crea el "kit" de construcción de un mapa.
 * blk(x,yBase,z,w,h,d,mat,ry): caja con colisión (y = base). deco(): sin colisión. Al terminar, finish(M) fusiona por material.
 */
export function makeKit(scene, renderer, LOW) {
  const LV = {};
  const add = (k, m) => ((LV[k] = LV[k] || []).push(m), m);
  const T = 4, u = (a, b) => new B.Vector4(0, 0, a / T, b / T);
  function blk(x, y, z, w, h, d, k = 'wall', ry = 0) {
    const b = MB.CreateBox('lv', { width: w, height: h, depth: d, faceUV: [u(w, h), u(w, h), u(d, h), u(d, h), u(w, d), u(w, d)] }, scene);
    b.position.set(x, y + h / 2, z); b.rotation.y = ry; return add(k, b);
  }
  function deco(k, m) { m.isPickable = false; return add('d_' + k, m); }
  /** Caja decorativa (sin colisión) con la base en y. */
  function dbox(x, y, z, w, h, d, k, ry = 0) {
    const b = MB.CreateBox('l', { width: w, height: h, depth: d }, scene); b.position.set(x, y + h / 2, z); b.rotation.y = ry; return deco(k, b);
  }
  /** Cilindro con colisión (base en y). */
  function cyl(x, y, z, dia, h, k = 'wall', tess = LOW ? 10 : 16, diaTop = dia) {
    const c = MB.CreateCylinder('lv', { diameterTop: diaTop, diameterBottom: dia, height: h, tessellation: tess }, scene); c.position.set(x, y + h / 2, z); return add(k, c);
  }
  function dcyl(x, y, z, dia, h, k, tess = LOW ? 10 : 16, diaTop = dia) {
    const c = MB.CreateCylinder('l', { diameterTop: diaTop, diameterBottom: dia, height: h, tessellation: tess }, scene); c.position.set(x, y + h / 2, z); return deco(k, c);
  }
  /** Rampa: sube `rise` a lo largo de `len`; s = +1 sube hacia +eje, -1 hacia -eje. */
  function ramp(cx, cz, len, rise, wid, axis, s, k = 'metal') {
    const L = Math.hypot(len, rise), a = Math.atan2(rise, len);
    const r = axis === 'x' ? blk(cx, 0, cz, L, 0.4, wid, k) : blk(cx, 0, cz, wid, 0.4, L, k);
    r.position.y = rise / 2 - 0.12; if (axis === 'x') r.rotation.z = s * a; else r.rotation.x = s * a; return r;
  }
  /** Fusiona por material y deja las mallas listas (colisión, sombras). M: {clave: material}. */
  function finish(M, { shadow = true } = {}) {
    for (const k in LV) {
      if (k.startsWith('d_')) { const mesh = B.Mesh.MergeMeshes(LV[k], true, true); mesh.material = M[k.slice(2)]; mesh.isPickable = false; mesh.freezeWorldMatrix(); continue; }
      mergeLevel(LV[k], M[k], shadow ? renderer.shadows : null);
    }
  }
  return { LV, add, blk, deco, dbox, cyl, dcyl, ramp, finish };
}

/**
 * Fusiona piezas con colisión: la malla fusionada solo se DIBUJA (1 llamada por material) y las piezas originales quedan
 * invisibles como colisión y blanco de rayos. Así los rayos y el movimiento solo prueban los triángulos de las piezas
 * cercanas (descarte por caja) en vez de todos los del mapa.
 */
export function mergeLevel(list, material, shadows) {
  const mesh = B.Mesh.MergeMeshes(list, false, true);
  mesh.material = material; mesh.isPickable = false; mesh.receiveShadows = true; mesh.freezeWorldMatrix();
  if (shadows) shadows.addShadowCaster(mesh);
  for (const m of list) { m.isVisible = false; m.checkCollisions = true; m.metadata = { level: 1 }; m.computeWorldMatrix(true); m.freezeWorldMatrix(); m.doNotSyncBoundingInfo = true; }
  return mesh;
}

/** Suelo plano con colisión (UV 0..1: la textura del suelo se repite según la escala de la textura). */
export function floorMesh(scene, w, d, material, y = 0) {
  const fl = MB.CreateGround('floor', { width: w, height: d }, scene);
  fl.position.y = y; fl.material = material; fl.checkCollisions = true; fl.receiveShadows = true; fl.metadata = { level: 1 }; fl.freezeWorldMatrix();
  return fl;
}

/** Cielo: esfera interior con textura dibujada en canvas. paint(g, W, H) dibuja con el origen abajo (y hacia arriba = cielo). */
export function makeSky(scene, paint, rotY = 0) {
  const W = 1024, H = 512, t = new B.DynamicTexture('sky', { width: W, height: H }, scene, true), g = t.getContext();
  g.translate(0, H); g.scale(1, -1);
  paint(g, W, H); t.update();
  const sky = MB.CreateSphere('sky', { diameter: 900, segments: 24, sideOrientation: B.Mesh.BACKSIDE }, scene);
  const m = new B.StandardMaterial('skyM', scene); m.emissiveTexture = t; m.disableLighting = true; m.fogEnabled = false;
  sky.material = m; sky.isPickable = false; sky.infiniteDistance = true; sky.rotation.y = rotY;
  return sky;
}
