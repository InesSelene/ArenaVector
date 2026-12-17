// "Vestido" de los mapas: detalle decorativo SIN colisión (no cambia la jugabilidad ni el grafo de los bots).
// Paneles y consolas con pantalla en los muros, tuberías y bandejas de cables, rejillas, luces, señales de sector,
// cajas y bidones pegados a la pared, y en el suelo juntas de losas, bandas de peligro y flechas pintadas.
// Todo se fusiona por material al final: ~7 llamadas de dibujo más por mapa.
import { B } from '../../engine/babylon.js';
import { mat } from '../../engine/Geometry.js';
import { rng } from './kit.js';

const MB = B.MeshBuilder;

/** Textura de canvas cacheada por clave. */
const TC = {};
function canvasTex(scene, key, w, h, paint) {
  if (TC[key] && !TC[key].isDisposed && TC[key].getScene() === scene) return TC[key];
  const t = new B.DynamicTexture(key, { width: w, height: h }, scene, true), g = t.getContext();
  paint(g, w, h); t.update(); t.wrapU = t.wrapV = B.Texture.WRAP_ADDRESSMODE;
  return (TC[key] = t);
}
function mats(scene, accent, tag) {
  const hz = canvasTex(scene, 'dHazard', 128, 32, (g, w, h) => { g.fillStyle = '#e8b21c'; g.fillRect(0, 0, w, h); g.fillStyle = '#16181b'; for (let x = -h; x < w + h; x += 32) { g.beginPath(); g.moveTo(x, h); g.lineTo(x + 16, h); g.lineTo(x + 16 + h, 0); g.lineTo(x + h, 0); g.fill(); } });
  const sg = canvasTex(scene, 'dSign' + tag + accent, 256, 128, (g, w, h) => {
    g.fillStyle = '#0b1116'; g.fillRect(0, 0, w, h); g.strokeStyle = accent; g.lineWidth = 3; g.strokeRect(6, 6, w - 12, h - 12);
    g.fillStyle = accent; g.font = 'bold 44px sans-serif'; g.textBaseline = 'middle'; g.fillText(tag, 20, 46);
    for (let i = 0; i < 6; i++) { g.globalAlpha = 0.35 + ((i * 37) % 60) / 100; g.fillRect(20 + i * 36, 84, 26, 22 - ((i * 7) % 14)); }
    g.globalAlpha = 1; g.fillRect(w - 52, 24, 30, 30);
  });
  const sc = canvasTex(scene, 'dScreen' + accent, 128, 64, (g, w, h) => {
    g.fillStyle = '#071015'; g.fillRect(0, 0, w, h); g.strokeStyle = accent; g.globalAlpha = 0.9; g.lineWidth = 2;
    g.beginPath(); for (let x = 0; x <= w; x += 4) g.lineTo(x, h * 0.55 + Math.sin(x * 0.15) * 10 + Math.sin(x * 0.05) * 6); g.stroke();
    g.globalAlpha = 0.5; g.fillStyle = accent; for (let i = 0; i < 4; i++) g.fillRect(6, 6 + i * 7, 20 + ((i * 29) % 40), 3);
  });
  const vt = canvasTex(scene, 'dVent', 64, 64, (g, w, h) => { g.fillStyle = '#2a2f35'; g.fillRect(0, 0, w, h); g.fillStyle = '#0d0f12'; for (let y = 6; y < h - 4; y += 8) g.fillRect(5, y, w - 10, 4); });
  const mk = (k, hex, o) => mat(k, hex, o);
  const hzm = mk('dHazM', '#ffffff', { spec: 0.15 }); hzm.diffuseTexture = hz;
  sg.uScale = sg.vScale = -1; // la cara de la caja que mira hacia dentro tiene la UV girada 180°: sin esto el rótulo sale del revés
  const sgm = mk('dSignM' + tag + accent, '#000000', { noLight: 1 }); sgm.emissiveTexture = sg;
  const scm = mk('dScrM' + accent, '#000000', { noLight: 1 }); scm.emissiveTexture = sc;
  const vtm = mk('dVentM', '#ffffff', { spec: 0.2 }); vtm.diffuseTexture = vt;
  return {
    panel: mk('dPanel', '#4c535c', { spec: 0.45, pow: 60 }), dark: mk('dDark', '#1b1f24', { spec: 0.3 }), pipe: mk('dPipe', '#7d858e', { spec: 0.7, pow: 90 }),
    paint: mk('dPaint', '#d9dde2', { spec: 0.05 }), seam: mk('dSeam', '#000000', { spec: 0, alpha: 0.35 }),
    glow: mk('dGlow' + accent, '#000000', { em: accent, noLight: 1 }), crate: mk('dCrate', '#6b5a43', { spec: 0.12 }), drum: mk('dDrum', '#8a3b2c', { spec: 0.4, pow: 40 }),
    hazard: hzm, sign: sgm, screen: scm, vent: vtm,
  };
}

/**
 * spec: {shape:'rect', hw, hd} o {shape:'circle', r}: cara interior de los muros. h: altura de muro a vestir.
 * floor: lista de rectángulos [x0,x1,z0,z1] donde pintar juntas y marcas (suelo a y=0). accent: color de luces. tag: rótulo.
 * skip(x,z): true donde no colocar nada pegado al muro (rampas, puertas). seed: semilla.
 */
export function dressMap(scene, renderer, spec) {
  const LOW = !renderer.q.bump, R = rng(spec.seed || 1), M = mats(scene, spec.accent || '#47e6ff', spec.tag || 'SEC');
  const L = {}; const add = (k, m) => { m.isPickable = false; (L[k] = L[k] || []).push(m); return m; };
  const box = (k, x, y, z, w, h, d, ry = 0) => { const b = MB.CreateBox('dr', { width: w, height: h, depth: d }, scene); b.position.set(x, y + h / 2, z); b.rotation.y = ry; return add(k, b); };
  const cylH = (k, x, y, z, dia, len, ry) => { const c = MB.CreateCylinder('dr', { diameter: dia, height: len, tessellation: LOW ? 8 : 12 }, scene); c.rotation.z = Math.PI / 2; c.rotation.y = ry; c.position.set(x, y, z); return add(k, c); };
  const cylV = (k, x, y, z, dia, h) => { const c = MB.CreateCylinder('dr', { diameter: dia, height: h, tessellation: LOW ? 8 : 14 }, scene); c.position.set(x, y + h / 2, z); return add(k, c); };
  const H = spec.h || 8, skip = spec.skip || (() => false);

  // ---- tramos de muro: lista de segmentos {x,z (centro), len, ry (giro: la cara mira hacia +n), nx,nz (normal hacia dentro)} ----
  const segs = [];
  if (spec.shape === 'circle') {
    const n = Math.round((2 * Math.PI * spec.r) / 8);
    for (let i = 0; i < n; i++) { const a = (i + 0.5) * (2 * Math.PI / n), nx = -Math.cos(a), nz = -Math.sin(a); segs.push({ x: -nx * spec.r, z: -nz * spec.r, len: (2 * Math.PI * spec.r) / n - 0.3, ry: Math.atan2(nx, nz), nx, nz }); }
  } else {
    const { hw, hd } = spec, step = spec.step || 8, len = spec.segLen || step - 0.3;
    const x0 = spec.x0 ?? -hw + step / 2, z0 = spec.z0 ?? -hd + step / 2;
    for (const s of [-1, 1]) {
      for (let x = x0; x <= -x0 + 0.01; x += step) segs.push({ x, z: s * hd, len, ry: s < 0 ? 0 : Math.PI, nx: 0, nz: -s });
      for (let z = z0; z <= -z0 + 0.01; z += step) segs.push({ x: s * hw, z, len, ry: s < 0 ? Math.PI / 2 : -Math.PI / 2, nx: -s, nz: 0 });
    }
  }
  const at = (sg, along, out) => { const tx = -sg.nz, tz = sg.nx; return [sg.x + tx * along + sg.nx * out, sg.z + tz * along + sg.nz * out]; };
  segs.forEach((sg, i) => {
    if (skip(sg.x, sg.z)) return;
    const kind = i % 4;
    // zócalo oscuro con rejilla y banda de luz
    { const [x, z] = at(sg, 0, 0.12); box('dark', x, 0, z, sg.len, 0.35, 0.24, sg.ry); }
    if (spec.strip !== false) { const [x, z] = at(sg, 0, 0.05); box('glow', x, 2.3, z, sg.len * 0.92, 0.06, 0.1, sg.ry); }
    // dos tuberías horizontales y bandeja de cables
    if (spec.upper !== false) {
      for (const [y, d] of [[H * 0.62, 0.32], [H * 0.62 + 0.42, 0.2]]) { const [x, z] = at(sg, 0, 0.3 + d / 2); cylH('pipe', x, y, z, d, sg.len + 0.3, sg.ry); }
      { const [x, z] = at(sg, 0, 0.25); box('dark', x, H * 0.78, z, sg.len, 0.08, 0.5, sg.ry); }
    }
    if (kind === 0) { // consola con pantalla
      const [x, z] = at(sg, (R() - 0.5) * 2, 0.22); box('panel', x, 0.35, z, 1.6, 1.0, 0.44, sg.ry);
      const [x2, z2] = at(sg, 0, 0.03); box('screen', x2, 1.55, z2, 1.8, 0.9, 0.06, sg.ry); box('panel', x2, 1.48, z2, 2.0, 1.05, 0.05, sg.ry);
    } else if (kind === 1) { // rejillas de ventilación y paneles
      for (const o of [-1.8, 1.8]) { const [x, z] = at(sg, o, 0.04); box('vent', x, 0.5, z, 1.2, 1.2, 0.08, sg.ry); }
      const [x, z] = at(sg, 0, 0.06); box('panel', x, 3.1, z, sg.len * 0.8, 0.9, 0.12, sg.ry);
    } else if (kind === 2) { // señal del sector
      const [x, z] = at(sg, 0, 0.04); box('sign', x, 2.55, z, 2.4, 1.2, 0.06, sg.ry); box('panel', x, 2.47, z, 2.6, 1.36, 0.04, sg.ry);
    } else { // cajas y bidones pegados al muro
      const o = (R() - 0.5) * 3, [x, z] = at(sg, o, 0.45); box('crate', x, 0, z, 0.9, 0.9, 0.8, sg.ry + (R() - 0.5) * 0.2);
      if (R() < 0.6) { const [x2, z2] = at(sg, o + 0.15, 0.45); box('crate', x2, 0.9, z2, 0.7, 0.6, 0.6, sg.ry + (R() - 0.5) * 0.4); }
      for (const d of [1.2, 1.85]) { const [bx, bz] = at(sg, o + d, 0.38); cylV('drum', bx, 0, bz, 0.58, 0.9); }
    }
  });
  // ---- suelo: juntas de losas cada 4 m, banda de peligro junto al muro y flechas ----
  for (const [x0, x1, z0, z1] of spec.floor || []) {
    for (let x = Math.ceil(x0 / 4) * 4; x <= x1; x += 4) if (x > x0 && x < x1) box('seam', x, 0.006, (z0 + z1) / 2, 0.05, 0.004, z1 - z0);
    for (let z = Math.ceil(z0 / 4) * 4; z <= z1; z += 4) if (z > z0 && z < z1) box('seam', (x0 + x1) / 2, 0.006, z, x1 - x0, 0.004, 0.05);
  }
  if (spec.shape !== 'circle' && spec.floor) {
    const { hw, hd } = spec, inset = spec.bandIn || 1.4;
    const inFloor = (x, z) => spec.floor.some(([a, b, c, d]) => x > a && x < b && z > c && z < d);
    const band = (x, z, w, d) => { if (inFloor(x, z)) box('hazard', x, 0.008, z, w, 0.004, d); };
    for (let x = -hw + 2; x < hw - 2; x += 4) for (const s of [-1, 1]) band(x + 2, s * (hd - inset), 3.6, 0.35);
    for (let z = -hd + 2; z < hd - 2; z += 4) for (const s of [-1, 1]) band(s * (hw - inset), z + 2, 0.35, 3.6);
    // flechas de carril pintadas hacia el centro
    for (const [x, z] of spec.arrows || []) {
      if (!inFloor(x, z)) continue; const a = Math.atan2(-x, -z);
      box('paint', x, 0.008, z, 0.5, 0.004, 2.2, a);
      for (const s of [-1, 1]) { const b = box('paint', x + Math.sin(a) * 1.0 + Math.cos(a) * s * 0.35, 0.008, z + Math.cos(a) * 1.0 - Math.sin(a) * s * 0.35, 0.3, 0.004, 1.1, a + s * 0.6); b.position.y = 0.012; }
    }
  }
  const out = [];
  for (const k in L) {
    const m = B.Mesh.MergeMeshes(L[k], true, true, undefined, false, false);
    if (!m) continue; m.name = 'dress_' + k; m.material = M[k]; m.isPickable = false; m.receiveShadows = k !== 'glow' && k !== 'screen' && k !== 'sign';
    m.freezeWorldMatrix(); out.push(m);
  }
  return out;
}
