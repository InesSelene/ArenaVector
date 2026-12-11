// Soldado procedural personalizable + animaciones en tercera persona.
import { B } from '../engine/babylon.js';
import { bev, limb, mat, mergeChildren, casts, C3 } from '../engine/Geometry.js';
import { buildWeapon } from './weapons.js';

const V3 = B.Vector3, MB = B.MeshBuilder;

export const COLORS = [
  ['Cobalto', '#2f6fd6'], ['Carmesí', '#c8323c'], ['Ámbar', '#e39a1f'], ['Jade', '#1f9d74'], ['Violeta', '#7b4fd0'],
  ['Nieve', '#d9dee3'], ['Grafito', '#4a525c'], ['Coral', '#ef6f5b'], ['Arena', '#b59a6a'], ['Turquesa', '#1fb5c4'],
];
export const VISORS = [['Cian', '#3fd8f2'], ['Ámbar', '#ffb052'], ['Verde', '#5cff9d'], ['Magenta', '#ff5ad9'], ['Rojo', '#ff5a5a'], ['Blanco', '#f0f6ff']];
export const HELMETS = ['Halcón', 'Bastión', 'Espectro'];
export const SHOULDERS = ['Estándar', 'Pesadas', 'Ligeras'];
export const PACKS = ['Celdas', 'Antena'];
export const EMBLEMS = ['Anillo', 'Triángulo', 'Rombo', 'Chevrón', 'Cruz', 'Estrella'];

export const defaultLoadout = () => ({ c1: COLORS[0][1], c2: COLORS[6][1], visor: VISORS[0][1], helmet: 0, shoulder: 0, pack: 0, emblem: 0 });
const HEX = /^#[0-9a-f]{6}$/i;
export function sanitizeLoadout(l) {
  const d = defaultLoadout(); l = l && typeof l === 'object' ? l : {};
  const pick = (v, def) => (typeof v === 'string' && HEX.test(v) ? v.toLowerCase() : def);
  const num = (v, n) => { v = Math.floor(Number(v)); return v >= 0 && v < n ? v : 0; };
  return { c1: pick(l.c1, d.c1), c2: pick(l.c2, d.c2), visor: pick(l.visor, d.visor), helmet: num(l.helmet, 3), shoulder: num(l.shoulder, 3), pack: num(l.pack, 2), emblem: num(l.emblem, 6) };
}

/* ---------- emblemas (dibujados en canvas) ---------- */
export function drawEmblem(g, i, s, color) {
  const c = s / 2;
  g.save(); g.fillStyle = color; g.strokeStyle = color; g.lineWidth = s * 0.1; g.lineJoin = 'round'; g.lineCap = 'round';
  g.beginPath();
  if (i === 0) { g.arc(c, c, s * 0.3, 0, 7); g.stroke(); g.beginPath(); g.arc(c, c, s * 0.09, 0, 7); g.fill(); }
  else if (i === 1) { g.moveTo(c, s * 0.16); g.lineTo(s * 0.86, s * 0.8); g.lineTo(s * 0.14, s * 0.8); g.closePath(); g.stroke(); }
  else if (i === 2) { g.moveTo(c, s * 0.12); g.lineTo(s * 0.88, c); g.lineTo(c, s * 0.88); g.lineTo(s * 0.12, c); g.closePath(); g.fill(); }
  else if (i === 3) { for (const o of [0, 0.22]) { g.moveTo(s * 0.18, s * (0.3 + o)); g.lineTo(c, s * (0.52 + o)); g.lineTo(s * 0.82, s * (0.3 + o)); } g.stroke(); }
  else if (i === 4) { g.moveTo(c, s * 0.14); g.lineTo(c, s * 0.86); g.moveTo(s * 0.14, c); g.lineTo(s * 0.86, c); g.stroke(); }
  else { for (let k = 0; k < 10; k++) { const a = -Math.PI / 2 + (k * Math.PI) / 5, r = k % 2 ? s * 0.18 : s * 0.42; g[k ? 'lineTo' : 'moveTo'](c + Math.cos(a) * r, c + Math.sin(a) * r); } g.closePath(); g.fill(); }
  g.restore();
}

let TX = null, S = {};
export function initSoldier(scene, textures) {
  TX = textures;
  S.suit = mat('sSuit', '#ffffff', { tx: TX.suit, spec: 0.05, pow: 16 });
  S.dark = mat('sDark', '#363c44', { tx: TX.armor, spec: 0.45, pow: 60, bl: 0.4 });
  S.scene = scene;
}
export const teamMat = (hex) => mat('team' + hex, hex, { tx: TX.armor, spec: 0.6, pow: 80, bl: 0.5 });
export const team2Mat = (hex) => mat('team2' + hex, C3(hex).scale(0.7).toHexString(), { tx: TX.armor, spec: 0.5, pow: 70, bl: 0.5 });
const glowMat = (hex) => mat('glow' + hex, '#000000', { em: hex, noLight: true });
const visorMat = (hex) => mat('vis' + hex, '#081c24', { em: C3(hex).scale(0.75).toHexString(), spec: 1, pow: 160 });
function emblemMat(i, hex) {
  const key = 'emb' + i + hex;
  const t = new B.DynamicTexture(key, { width: 64, height: 64 }, S.scene, true), g = t.getContext();
  g.fillStyle = '#05090c'; g.fillRect(0, 0, 64, 64); drawEmblem(g, i, 64, hex); t.update();
  return mat(key, '#000000', { emTex: t, noLight: true });
}

export function buildSoldier(scene, lo, pid, wkey = 'rifle') {
  lo = sanitizeLoadout(lo);
  const root = new B.TransformNode('soldier' + pid, scene); root.scaling.setAll(0.94);
  const A = teamMat(lo.c1), A2 = teamMat(lo.c2), D = S.dark, Su = S.suit, G = glowMat(lo.visor), Vz = visorMat(lo.visor);
  const P = (m, parent, x, y, z, mt, rx = 0, ry = 0, rz = 0, sc) => { m.parent = parent; m.position.set(x, y, z); m.rotation.set(rx, ry, rz); if (sc) m.scaling.set(...sc); m.material = mt; m.isPickable = false; return m; };
  const tessel = casts() ? 14 : 8;
  const Sp = (d, s = 14) => MB.CreateSphere('p', { diameter: d, segments: Math.min(s, tessel + 6) }, scene);
  const Cp = (r, h) => MB.CreateCapsule('p', { radius: r, height: h, tessellation: 10, subdivisions: 1 }, scene);
  const Cy = (d, h, t = 12) => MB.CreateCylinder('p', { diameter: d, height: h, tessellation: t }, scene);
  const J = (parent, x, y, z) => { const t = new B.TransformNode('j', scene); t.parent = parent; t.position.set(x, y, z); return t; };
  const hips = J(root, 0, 0.98, 0);
  P(bev(0.38, 0.2, 0.26, 0.05), hips, 0, 0, 0, Su); P(bev(0.44, 0.07, 0.3, 0.02), hips, 0, 0.07, 0, D); P(bev(0.17, 0.17, 0.08, 0.05, 0.8), hips, 0, -0.03, 0.13, A);
  for (const s of [-1, 1]) { P(bev(0.07, 0.25, 0.22, 0.03), hips, s * 0.22, -0.07, 0, A2, 0, 0, s * 0.14); P(Cy(0.07, 0.04), hips, s * 0.23, 0.07, 0.08, G, Math.PI / 2); }
  P(bev(0.2, 0.16, 0.07, 0.04), hips, 0, -0.02, -0.14, A2);
  const legs = [];
  for (const s of [-1, 1]) {
    const hip = J(hips, s * 0.115, -0.06, 0);
    P(Cp(0.1, 0.48), hip, 0, -0.22, 0, Su); P(bev(0.19, 0.28, 0.1, 0.04, 0.85), hip, s * 0.005, -0.2, 0.075, A, 0.06); P(bev(0.06, 0.26, 0.17, 0.02), hip, s * 0.1, -0.2, 0, A2);
    P(bev(0.12, 0.06, 0.06, 0.02), hip, s * 0.1, -0.12, 0.08, D);
    const knee = J(hip, 0, -0.44, 0);
    P(bev(0.16, 0.14, 0.12, 0.05, 0.8), knee, 0, 0, 0.08, A2, -0.1);
    P(Cp(0.09, 0.42), knee, 0, -0.21, 0, Su); P(bev(0.18, 0.32, 0.13, 0.05, 0.85), knee, 0, -0.19, 0.045, A, -0.05); P(bev(0.025, 0.17, 0.02, 0.008), knee, 0, -0.18, 0.115, G, -0.05);
    P(bev(0.13, 0.2, 0.06, 0.03), knee, 0, -0.2, -0.08, A2);
    P(bev(0.19, 0.14, 0.34, 0.05), knee, 0, -0.415, 0.05, D); P(bev(0.18, 0.08, 0.13, 0.035, 0.85), knee, 0, -0.37, 0.17, A); P(bev(0.2, 0.04, 0.36, 0.015), knee, 0, -0.47, 0.05, Su);
    legs.push({ hip, knee });
  }
  const torso = J(hips, 0, 0.1, 0);
  P(bev(0.36, 0.3, 0.26, 0.08), torso, 0, 0.13, 0, Su);
  P(bev(0.27, 0.08, 0.06, 0.025), torso, 0, 0.1, 0.15, A2); P(bev(0.3, 0.08, 0.06, 0.025), torso, 0, 0.19, 0.155, A2);
  P(bev(0.56, 0.36, 0.34, 0.08, 0.9), torso, 0, 0.43, 0, A);
  for (const s of [-1, 1]) { P(bev(0.25, 0.21, 0.08, 0.05), torso, s * 0.125, 0.46, 0.17, A2, -0.1, -s * 0.18); P(bev(0.06, 0.22, 0.22, 0.03), torso, s * 0.3, 0.38, 0, D); P(bev(0.1, 0.035, 0.03, 0.01), torso, s * 0.13, 0.36, 0.2, G, -0.1, -s * 0.18); }
  P(bev(0.05, 0.09, 0.03, 0.015), torso, 0, 0.36, 0.21, G);
  // emblema (insignia en el pecho, lado izquierdo del soldado)
  const em = MB.CreatePlane('p', { size: 0.13 }, scene); P(em, torso, 0.125, 0.5, 0.222, emblemMat(lo.emblem, lo.visor), -0.1, Math.PI + 0.18, 0);
  P(bev(0.38, 0.1, 0.3, 0.035), torso, 0, 0.63, 0, D);
  // mochila
  if (lo.pack === 0) {
    P(bev(0.44, 0.44, 0.18, 0.07), torso, 0, 0.42, -0.24, D); P(bev(0.38, 0.1, 0.08, 0.03), torso, 0, 0.62, -0.3, A2); P(bev(0.3, 0.12, 0.06, 0.03), torso, 0, 0.3, -0.33, A2);
    for (const s of [-1, 1]) { P(Cy(0.08, 0.3), torso, s * 0.11, 0.44, -0.33, G); P(Cy(0.1, 0.05), torso, s * 0.11, 0.61, -0.33, D); P(Cy(0.1, 0.05), torso, s * 0.11, 0.27, -0.33, D); }
  } else {
    P(bev(0.34, 0.32, 0.16, 0.06), torso, 0, 0.44, -0.23, D); P(bev(0.3, 0.08, 0.06, 0.02), torso, 0, 0.3, -0.32, A2);
    P(Cy(0.016, 0.62, 6), torso, 0.14, 0.86, -0.27, D, -0.12); P(Sp(0.045, 6), torso, 0.14, 1.17, -0.3, G);
    P(Cy(0.2, 0.025, 12), torso, -0.1, 0.5, -0.34, A2, Math.PI / 2 - 0.25); P(Cy(0.03, 0.06, 6), torso, -0.1, 0.5, -0.31, G, Math.PI / 2);
  }
  P(Cy(0.13, 0.12), torso, 0, 0.7, 0, Su);
  for (const s of [-1, 1]) {
    const sh = J(torso, s * 0.35, 0.55, 0);
    if (lo.shoulder === 0) { P(bev(0.27, 0.1, 0.3, 0.045), sh, s * 0.04, 0.07, 0, A, 0, 0, s * 0.38); P(bev(0.24, 0.08, 0.27, 0.035), sh, s * 0.1, -0.02, 0, A2, 0, 0, s * 0.6); P(bev(0.2, 0.02, 0.02, 0.006), sh, s * 0.1, -0.06, 0.135, G, 0, 0, s * 0.6); }
    else if (lo.shoulder === 1) { P(bev(0.34, 0.15, 0.37, 0.06), sh, s * 0.06, 0.09, 0, A, 0, 0, s * 0.3); P(bev(0.3, 0.1, 0.33, 0.045), sh, s * 0.12, -0.03, 0, A2, 0, 0, s * 0.55); P(bev(0.06, 0.12, 0.06, 0.02), sh, s * 0.17, 0.2, 0, D, 0, 0, s * 0.3); P(bev(0.24, 0.025, 0.025, 0.008), sh, s * 0.12, -0.09, 0.17, G, 0, 0, s * 0.55); }
    else { P(bev(0.2, 0.05, 0.24, 0.03), sh, s * 0.05, 0.06, 0, A, 0, 0, s * 0.25); P(bev(0.12, 0.02, 0.02, 0.006), sh, s * 0.07, 0.03, 0.11, G, 0, 0, s * 0.25); }
  }
  const head = J(torso, 0, 0.82, 0);
  if (lo.helmet === 0) { // Halcón: cúpula con rendija horizontal
    P(Sp(0.3, 20), head, 0, 0, -0.01, A, 0, 0, 0, [0.94, 1.02, 1.12]); P(bev(0.3, 0.07, 0.2, 0.03, 0.9), head, 0, 0.1, 0.05, A2, -0.25); P(bev(0.05, 0.08, 0.3, 0.02), head, 0, 0.155, -0.03, A2);
    P(bev(0.25, 0.13, 0.12, 0.05, 0.7), head, 0, -0.085, 0.1, D, 0.15); P(bev(0.17, 0.06, 0.05, 0.018), head, 0, 0.025, 0.155, Vz);
    for (const s of [-1, 1]) { P(bev(0.09, 0.058, 0.045, 0.016), head, s * 0.11, 0.025, 0.12, Vz, 0, s * 0.75); P(bev(0.05, 0.12, 0.12, 0.02), head, s * 0.14, -0.06, 0.06, A2, 0, s * 0.3); P(Cy(0.08, 0.05), head, s * 0.158, 0, -0.03, D, 0, 0, Math.PI / 2); P(bev(0.03, 0.03, 0.04, 0.008), head, s * 0.06, -0.1, 0.17, G, 0.15); }
    P(Cy(0.014, 0.26, 6), head, 0.165, 0.16, -0.08, D, -0.35); P(Sp(0.03, 6), head, 0.165, 0.28, -0.13, G);
  } else if (lo.helmet === 1) { // Bastión: visor en T invertida, mandíbula pesada
    P(Sp(0.31, 20), head, 0, -0.01, -0.01, A, 0, 0, 0, [1.0, 0.9, 1.12]); P(bev(0.32, 0.06, 0.26, 0.025), head, 0, 0.125, 0.0, A2); P(bev(0.1, 0.05, 0.28, 0.02), head, 0, 0.16, -0.01, D);
    P(bev(0.3, 0.17, 0.15, 0.05, 0.8), head, 0, -0.085, 0.09, D, 0.1); P(bev(0.24, 0.05, 0.05, 0.02), head, 0, 0.045, 0.16, Vz); P(bev(0.06, 0.12, 0.05, 0.02), head, 0, -0.02, 0.165, Vz);
    for (const s of [-1, 1]) { P(bev(0.07, 0.2, 0.2, 0.03), head, s * 0.16, -0.03, 0.02, A2, 0, s * 0.2); P(bev(0.04, 0.03, 0.06, 0.01), head, s * 0.1, -0.12, 0.175, G); }
    P(bev(0.1, 0.03, 0.03, 0.01), head, 0, -0.14, 0.17, G);
  } else { // Espectro: visor en V y crestas afiladas
    P(Sp(0.29, 20), head, 0, 0, -0.03, A, 0, 0, 0, [0.9, 1.0, 1.25]); P(bev(0.24, 0.05, 0.2, 0.02, 0.8), head, 0, 0.115, 0.06, A2, -0.3);
    for (const s of [-1, 1]) { P(bev(0.1, 0.045, 0.05, 0.015), head, s * 0.052, 0.035, 0.158, Vz, 0, s * 0.2, -s * 0.5); P(bev(0.025, 0.1, 0.24, 0.008), head, s * 0.085, 0.16, -0.12, A2, -0.6, 0, s * 0.15); P(bev(0.05, 0.1, 0.1, 0.02), head, s * 0.14, -0.06, 0.04, A2, 0, s * 0.3); P(bev(0.02, 0.1, 0.06, 0.006), head, s * 0.06, -0.12, 0.16, D, 0.2); }
    P(bev(0.17, 0.1, 0.1, 0.04, 0.6), head, 0, -0.09, 0.1, D, 0.25); P(bev(0.04, 0.12, 0.2, 0.01), head, 0, 0.16, -0.06, G, -0.2);
  }
  const sold = { root, hips, torso, head, legs, phase: 0, lo, armsNode: null, weapon: null, wkey: null, reload: 0, ads: 0, reloadK: 0 };
  const cs = casts();
  for (const n of [hips, torso, head, ...legs.flatMap((l) => [l.hip, l.knee]), ...torso.getChildTransformNodes(true).filter((t) => t.name === 'j' && t !== head)]) mergeChildren(n, cs);
  setSoldierWeapon(sold, wkey);
  const hb = MB.CreateCapsule('hb', { radius: 0.36, height: 1.55 }, scene); hb.parent = root; hb.position.y = 0.8;
  const hh = MB.CreateSphere('hh', { diameter: 0.36, segments: 6 }, scene); hh.parent = root; hh.position.y = 1.78;
  for (const [m, hd] of [[hb, 0], [hh, 1]]) { m.visibility = 0; m.isPickable = true; m.metadata = { pid, head: hd }; }
  if (!cs) { const b = MB.CreateDisc('blob', { radius: 0.45, tessellation: 12 }, scene); b.rotation.x = Math.PI / 2; b.parent = root; b.position.y = 0.03; b.material = mat('blobM', '#000000', { alpha: 0.35 }); b.isPickable = false; }
  return sold;
}

export function setSoldierWeapon(s, key) {
  if (s.wkey === key) return;
  s.wkey = key;
  const scene = s.root.getScene();
  if (s.armsNode) s.armsNode.dispose();
  const an = new B.TransformNode('arms', scene); an.parent = s.torso; s.armsNode = an;
  const W = new V3(0.1, 0.4, 0.24), A = teamMat(s.lo.c1), A2 = teamMat(s.lo.c2), G = glowMat(s.lo.visor);
  const wp = buildWeapon(key, s.lo.c1, an, W, A);
  s.weapon = wp;
  const rh = W.add(wp.grip), lh = W.add(wp.fore);
  for (const [sx, hand, elb] of [[1, rh, new V3(0.33, 0.3, -0.04)], [-1, lh, new V3(-0.24, 0.27, 0.17)]]) {
    const sh = new V3(sx * 0.35, 0.53, 0);
    limb(an, sh, elb, 0.085, S.suit, A2); limb(an, elb, hand.add(new V3(0, 0, -0.03)), 0.08, S.suit, A, G);
    const h = bev(0.1, 0.11, 0.12, 0.03); h.parent = an; h.position.copyFrom(hand); h.material = S.dark; h.isPickable = false;
  }
  an.getChildTransformNodes(true).filter((n) => n.name === 'lb').forEach((n) => mergeChildren(n, casts()));
  mergeChildren(an, casts());
}

/** Anima el soldado. st = {speed,pitch,air,dead}; s.reload (0..1 progreso, 0 = no recarga), s.ads (0..1). */
export function animateSoldier(s, dt, st) {
  const amt = Math.min(1, st.speed / 6);
  s.phase += dt * st.speed * 1.6;
  const sw = Math.sin(s.phase), air = st.air;
  s.legs[0].hip.rotation.x = air ? -0.6 : -sw * 0.65 * amt; s.legs[1].hip.rotation.x = air ? -0.2 : sw * 0.65 * amt;
  s.legs[0].knee.rotation.x = air ? 0.9 : (0.08 + Math.max(0, Math.sin(s.phase + 1.2)) * 0.9) * amt;
  s.legs[1].knee.rotation.x = air ? 0.5 : (0.08 + Math.max(0, -Math.sin(s.phase + 1.2)) * 0.9) * amt;
  s.hips.position.y = 0.98 - Math.abs(Math.cos(s.phase)) * 0.04 * amt - (air ? 0.03 : 0);
  s.torso.rotation.x = st.pitch * 0.45 + 0.06 * amt + s.ads * 0.04;
  s.head.rotation.x = st.pitch * 0.35;
  s.torso.rotation.y = sw * 0.08 * amt * (1 - s.ads * 0.7);
  // brazos: apuntar levanta el arma hacia el rostro; recargar baja y sacude el cargador
  const an = s.armsNode, r = s.reload > 0 ? Math.sin(Math.min(1, s.reload) * Math.PI) : 0;
  if (an) {
    an.position.y += (s.ads * 0.045 - r * 0.04 - an.position.y) * Math.min(1, dt * 12);
    an.position.z += (s.ads * 0.05 - r * 0.02 - an.position.z) * Math.min(1, dt * 12);
    an.rotation.x = -s.ads * 0.05 + r * (0.32 + 0.06 * Math.sin(s.reload * 30));
    an.rotation.z = -r * 0.22;
  }
  const tgt = st.dead ? -Math.PI / 2 : 0;
  s.root.rotation.x += (tgt - s.root.rotation.x) * Math.min(1, dt * 6);
}
export const disposeSoldier = (s) => s.root.dispose(false, false);
