// Soldado procedural personalizable + animaciones en tercera persona.
import { B } from '../engine/babylon.js';
import { bev, mat, hasMat, mergeChildren, casts, addCaster, C3 } from '../engine/Geometry.js';
import { buildWeapon } from './weapons.js';
import { soldierModel, buildSkinned, solveArm } from './soldierModel.js';

const V3 = B.Vector3, MB = B.MeshBuilder;

export const COLORS = [
  ['Cobalto', '#2f6fd6'], ['Carmesí', '#c8323c'], ['Ámbar', '#e39a1f'], ['Jade', '#1f9d74'], ['Violeta', '#7b4fd0'],
  ['Nieve', '#d9dee3'], ['Grafito', '#4a525c'], ['Coral', '#ef6f5b'], ['Arena', '#b59a6a'], ['Turquesa', '#1fb5c4'],
];
export const VISORS = [['Cian', '#3fd8f2'], ['Ámbar', '#ffb052'], ['Verde', '#5cff9d'], ['Magenta', '#ff5ad9'], ['Rojo', '#ff5a5a'], ['Blanco', '#f0f6ff']];
export const HELMETS = ['Halcón', 'Bastión', 'Espectro', 'Centurión', 'Vigía'];
export const CHESTS = ['Estándar', 'Asalto', 'Blindado', 'Explorador'];
export const SHOULDERS = ['Estándar', 'Pesadas', 'Ligeras', 'Tácticas'];
export const KNEES = ['Estándar', 'Pesadas', 'Tácticas'];
export const PACKS = ['Celdas', 'Antena', 'Propulsor'];
export const EMBLEMS = ['Anillo', 'Triángulo', 'Rombo', 'Chevrón', 'Cruz', 'Estrella', 'Ala', 'Rayo', 'Blasón', 'Luna'];
export const FINISHES = ['Mate', 'Satinado', 'Metálico'];
const FIN = [{ spec: 0.18, pow: 24, bl: 0.35 }, { spec: 0.6, pow: 80, bl: 0.5 }, { spec: 1, pow: 200, bl: 0.6 }]; // acabado -> especular

export const defaultLoadout = () => ({ c1: COLORS[0][1], c2: COLORS[6][1], visor: VISORS[0][1], ec: VISORS[0][1], helmet: 0, chest: 0, shoulder: 0, shoulderL: 0, knee: 0, pack: 0, emblem: 0, fin: 1 });
const HEX = /^#[0-9a-f]{6}$/i;
export function sanitizeLoadout(l) {
  const d = defaultLoadout(); l = l && typeof l === 'object' ? l : {};
  const pick = (v, def) => (typeof v === 'string' && HEX.test(v) ? v.toLowerCase() : def);
  const num = (v, n, def = 0) => { v = Math.floor(Number(v)); return v >= 0 && v < n ? v : def; };
  const visor = pick(l.visor, d.visor), shoulder = num(l.shoulder, SHOULDERS.length);
  return { c1: pick(l.c1, d.c1), c2: pick(l.c2, d.c2), visor, ec: pick(l.ec, visor), helmet: num(l.helmet, HELMETS.length), chest: num(l.chest, CHESTS.length), shoulder, shoulderL: l.shoulderL == null ? shoulder : num(l.shoulderL, SHOULDERS.length), knee: num(l.knee, KNEES.length), pack: num(l.pack, PACKS.length), emblem: num(l.emblem, EMBLEMS.length), fin: num(l.fin, FINISHES.length, 1) };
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
  else if (i === 6) { g.moveTo(c, s * 0.5); for (const m of [-1, 1]) { g.moveTo(c, s * 0.52); g.quadraticCurveTo(c + m * s * 0.2, s * 0.5, c + m * s * 0.42, s * 0.2); g.moveTo(c, s * 0.62); g.quadraticCurveTo(c + m * s * 0.18, s * 0.62, c + m * s * 0.34, s * 0.4); g.moveTo(c, s * 0.72); g.quadraticCurveTo(c + m * s * 0.12, s * 0.74, c + m * s * 0.24, s * 0.58); } g.moveTo(c, s * 0.3); g.lineTo(c, s * 0.84); g.stroke(); }
  else if (i === 7) { g.moveTo(s * 0.58, s * 0.08); g.lineTo(s * 0.26, s * 0.54); g.lineTo(s * 0.5, s * 0.54); g.lineTo(s * 0.4, s * 0.92); g.lineTo(s * 0.76, s * 0.4); g.lineTo(s * 0.52, s * 0.4); g.closePath(); g.fill(); }
  else if (i === 8) { g.moveTo(s * 0.18, s * 0.14); g.lineTo(s * 0.82, s * 0.14); g.lineTo(s * 0.82, s * 0.5); g.quadraticCurveTo(s * 0.8, s * 0.78, c, s * 0.9); g.quadraticCurveTo(s * 0.2, s * 0.78, s * 0.18, s * 0.5); g.closePath(); g.stroke(); g.beginPath(); g.moveTo(c, s * 0.26); g.lineTo(c, s * 0.76); g.moveTo(s * 0.3, s * 0.4); g.lineTo(s * 0.7, s * 0.4); g.stroke(); }
  else if (i === 9) { g.arc(c, c, s * 0.36, 0.5, Math.PI * 2 - 0.5); g.arc(c + s * 0.2, c, s * 0.3, Math.PI * 2 - 0.9, 0.9, true); g.closePath(); g.fill(); }
  else { for (let k = 0; k < 10; k++) { const a = -Math.PI / 2 + (k * Math.PI) / 5, r = k % 2 ? s * 0.18 : s * 0.42; g[k ? 'lineTo' : 'moveTo'](c + Math.cos(a) * r, c + Math.sin(a) * r); } g.closePath(); g.fill(); }
  g.restore();
}

let TX = null, S = {}, LOD = 2;
/** Nivel de detalle del modelo .glb según la calidad gráfica (0 bajo, 1 medio, 2 alto). */
export const setSoldierLod = (n) => { LOD = n; };
export function initSoldier(scene, textures, qname) {
  TX = textures; LOD = { bajo: 0, medio: 1, alto: 2 }[qname] ?? 2;
  // capa interior lisa (sin textura: la de tela era un damero que se veía en los brazos de primera persona)
  S.suit = mat('sSuit', '#2b3037', { spec: 0.18, pow: 28 });
  S.dark = mat('sDark', '#363c44', { tx: TX.armor, spec: 0.45, pow: 60, bl: 0.4 });
  S.glove = mat('sGlove', '#1d2126', { spec: 0.3, pow: 36 });
  S.scene = scene;
}
export const suitMat = () => S.suit, darkMat = () => S.dark, gloveMat = () => S.glove;
// fin = acabado (0 mate, 1 satinado [actual], 2 metálico); la clave de caché lo incluye salvo el satinado (compatibilidad con otros módulos)
export const teamMat = (hex, fin = 1) => { const f = FIN[fin] || FIN[1]; return mat('team' + hex + (fin === 1 ? '' : 'f' + fin), hex, { tx: TX.armor, spec: f.spec, pow: f.pow, bl: f.bl }); };
export const team2Mat = (hex, fin = 1) => { const f = FIN[fin] || FIN[1]; return mat('team2' + hex + (fin === 1 ? '' : 'f' + fin), C3(hex).scale(0.7).toHexString(), { tx: TX.armor, spec: f.spec * 0.85, pow: f.pow * 0.9, bl: f.bl }); };
const glowMat = (hex) => mat('glow' + hex, '#000000', { em: hex, noLight: true });
const visorMat = (hex) => mat('vis' + hex, '#081c24', { em: C3(hex).scale(0.75).toHexString(), spec: 1, pow: 160 });
function emblemMat(i, hex) {
  const key = 'emb' + i + hex; if (hasMat(key)) return mat(key);
  const t = new B.DynamicTexture(key, { width: 64, height: 64 }, S.scene, true), g = t.getContext();
  g.fillStyle = '#05090c'; g.fillRect(0, 0, 64, 64); drawEmblem(g, i, 64, hex); t.update();
  return mat(key, '#000000', { emTex: t, noLight: true });
}

/** Soldado en tercera persona: modelo .glb con esqueleto si está cargado; si no, el procedural. opts: {lod, proc}. */
export function buildSoldier(scene, lo, pid, wkey = 'rifle', opts = {}) {
  const M = soldierModel();
  if (M && !opts.proc) { try { return buildSoldierGlb(scene, M, lo, pid, wkey, opts); } catch (e) { console.warn('[soldado] fallo del modelo glb, uso el procedural:', e); } }
  return buildSoldierProc(scene, lo, pid, wkey);
}

function buildSoldierProc(scene, lo, pid, wkey = 'rifle') {
  lo = sanitizeLoadout(lo);
  const root = new B.TransformNode('soldier' + pid, scene); root.scaling.setAll(0.94);
  // materiales (máx. ~7 tras fusionar): capa interior, armadura oscura, color 1, color 2, luz/ribete, visor, emblema
  const A = teamMat(lo.c1, lo.fin), A2 = teamMat(lo.c2, lo.fin), D = S.dark, Su = S.suit, G = glowMat(lo.visor), Vz = visorMat(lo.visor);
  const P = (m, parent, x, y, z, mt, rx = 0, ry = 0, rz = 0, sc) => { m.parent = parent; m.position.set(x, y, z); m.rotation.set(rx, ry, rz); if (sc) m.scaling.set(...sc); m.material = mt; m.isPickable = false; return m; };
  const hq = casts(); // calidad media/alta: más teselación
  const T = hq ? 14 : 8;
  const Sp = (d, s = 12) => MB.CreateSphere('p', { diameter: d, segments: hq ? s : Math.max(5, Math.round(s * 0.55)) }, scene);
  const Ty = (dt, db, h, t = T) => MB.CreateCylinder('p', { diameterTop: dt, diameterBottom: db, height: h, tessellation: t }, scene);
  const Tr = (d, th, t = T + 4) => MB.CreateTorus('p', { diameter: d, thickness: th, tessellation: t }, scene);
  const J = (parent, x, y, z) => { const t = new B.TransformNode('j', scene); t.parent = parent; t.position.set(x, y, z); return t; };
  const hips = J(root, 0, 0.98, 0);
  // pelvis, cinturón con hebilla luminosa y bolsas
  P(Ty(0.33, 0.36, 0.2), hips, 0, 0, 0, Su, 0, 0, 0, [1, 1, 0.78]);
  P(Ty(0.41, 0.41, 0.07), hips, 0, 0.085, 0, D, 0, 0, 0, [1, 1, 0.8]); P(bev(0.09, 0.06, 0.03, 0.015), hips, 0, 0.085, 0.165, A); P(bev(0.05, 0.012, 0.012, 0.004), hips, 0, 0.085, 0.185, G);
  P(bev(0.17, 0.15, 0.05, 0.04, 0.8), hips, 0, -0.06, 0.135, A);
  for (const s of [-1, 1]) {
    P(bev(0.07, 0.22, 0.2, 0.03), hips, s * 0.2, -0.06, 0, A, 0, 0, s * 0.12);
    P(bev(0.09, 0.12, 0.07, 0.03), hips, s * 0.175, -0.01, 0.105, D, 0, s * 0.4); P(bev(0.095, 0.035, 0.078, 0.012), hips, s * 0.175, 0.045, 0.108, A2, 0, s * 0.4);
    P(bev(0.1, 0.1, 0.06, 0.025), hips, s * 0.12, -0.0, -0.14, D, 0, -s * 0.3);
  }
  P(bev(0.2, 0.11, 0.06, 0.03), hips, 0, -0.01, -0.15, D); P(bev(0.2, 0.03, 0.066, 0.01), hips, 0, 0.045, -0.152, A2);
  const legs = [];
  for (const s of [-1, 1]) {
    const hip = J(hips, s * 0.115, -0.06, 0);
    P(Sp(0.17), hip, 0, 0, 0, Su); // articulación de la cadera
    P(Ty(0.21, 0.165, 0.46), hip, 0, -0.23, 0, Su);
    P(bev(0.17, 0.29, 0.09, 0.04, 0.8), hip, 0, -0.2, 0.075, A, 0.05); P(bev(0.05, 0.25, 0.16, 0.025), hip, s * 0.098, -0.2, 0, A2);
    P(bev(0.13, 0.2, 0.05, 0.02), hip, 0, -0.2, -0.085, D); P(bev(0.012, 0.2, 0.01, 0.003), hip, 0, -0.2, 0.123, G, 0.05);
    P(bev(0.08, 0.035, 0.06, 0.012), hip, s * 0.098, -0.07, 0.06, D);
    const knee = J(hip, 0, -0.44, 0);
    P(Sp(0.15), knee, 0, 0, 0, Su); P(Ty(0.17, 0.17, 0.05), knee, 0, 0, 0, D, 0, 0, Math.PI / 2, [1, 1, 1]); // rodilla visible
    if (lo.knee === 1) { P(bev(0.2, 0.18, 0.13, 0.06, 0.8), knee, 0, 0, 0.075, A2, -0.1); P(bev(0.12, 0.03, 0.03, 0.01), knee, 0, 0.0, 0.15, G, -0.1); P(bev(0.17, 0.3, 0.05, 0.03, 0.9), knee, 0, -0.26, 0.085, A2, -0.06); P(bev(0.05, 0.05, 0.1, 0.015), knee, s * 0.11, -0.04, 0.03, D); } // pesadas: rodillera grande + espinillera
    else if (lo.knee === 2) { P(bev(0.12, 0.09, 0.06, 0.03, 0.8), knee, 0, 0, 0.065, A2, -0.1); P(bev(0.13, 0.014, 0.012, 0.004), knee, 0, 0.055, 0.1, G, -0.1); P(bev(0.13, 0.014, 0.012, 0.004), knee, 0, -0.055, 0.1, G, -0.1); P(Tr(0.15, 0.012), knee, 0, 0, 0, G, 0, 0, Math.PI / 2, [1, 1, 1]); } // tácticas: fina con ribete luminoso
    else { P(bev(0.15, 0.13, 0.1, 0.05, 0.8), knee, 0, 0, 0.07, A2, -0.1); P(bev(0.07, 0.02, 0.02, 0.006), knee, 0, 0.0, 0.125, G, -0.1); }
    P(Ty(0.155, 0.12, 0.4), knee, 0, -0.21, 0, Su); P(Sp(0.12), knee, 0, -0.12, -0.05, Su, 0, 0, 0, [1, 1.6, 1]);
    P(bev(0.15, 0.3, 0.1, 0.04, 0.8), knee, 0, -0.2, 0.05, A, -0.04); P(bev(0.04, 0.24, 0.12, 0.02), knee, s * 0.078, -0.2, 0, A2); P(bev(0.012, 0.18, 0.01, 0.003), knee, 0, -0.19, 0.105, G, -0.04);
    P(Ty(0.125, 0.125, 0.04), knee, 0, -0.4, 0, D);
    P(bev(0.17, 0.13, 0.3, 0.05), knee, 0, -0.43, 0.05, D); P(bev(0.16, 0.07, 0.12, 0.03, 0.85), knee, 0, -0.4, 0.17, A); P(bev(0.185, 0.04, 0.34, 0.015), knee, 0, -0.485, 0.05, Su);
    legs.push({ hip, knee });
  }
  const torso = J(hips, 0, 0.1, 0);
  P(Ty(0.3, 0.34, 0.22), torso, 0, 0.07, 0, Su, 0, 0, 0, [1, 1, 0.8]);
  for (let i = 0; i < 3; i++) P(bev(0.24 - i * 0.02, 0.045, 0.04, 0.015), torso, 0, 0.0 + i * 0.07, 0.135, i === 1 ? A2 : D);
  P(bev(0.4, 0.3, 0.28, 0.09), torso, 0, 0.3, 0, Su);
  P(bev(0.56, 0.36, 0.34, 0.09, 0.9), torso, 0, 0.43, 0, A);
  if (lo.chest === 2) { P(bev(0.46, 0.27, 0.1, 0.04, 0.9), torso, 0, 0.46, 0.17, A2, -0.08); P(bev(0.3, 0.05, 0.05, 0.02), torso, 0, 0.61, 0.17, A, -0.2); } // blindado: placa gruesa y ancha
  else if (lo.chest === 3) P(bev(0.2, 0.24, 0.05, 0.025), torso, 0, 0.45, 0.17, A2, -0.08); // explorador: placa estrecha
  else P(bev(0.36, 0.2, 0.06, 0.03), torso, 0, 0.47, 0.17, A2, -0.08);
  if (lo.chest === 1) { // asalto: portacargadores y correa
    for (let i = -1; i <= 1; i++) { P(bev(0.075, 0.12, 0.05, 0.015), torso, i * 0.14, 0.26, 0.2, A2, -0.05); P(bev(0.06, 0.02, 0.012, 0.004), torso, i * 0.14, 0.31, 0.228, D); P(bev(0.05, 0.012, 0.012, 0.004), torso, i * 0.14, 0.2, 0.228, G); }
    P(bev(0.045, 0.52, 0.025, 0.008), torso, -0.12, 0.45, 0.19, D, -0.05, 0, 0.55);
  } else if (lo.chest === 2) { // blindado: gorguera alta y placas laterales
    P(Ty(0.24, 0.3, 0.1), torso, 0, 0.7, 0, A2); P(Tr(0.25, 0.02), torso, 0, 0.75, 0, G, 0, 0, 0, [1, 0.6, 1]);
    for (const s of [-1, 1]) { P(bev(0.05, 0.26, 0.26, 0.02), torso, s * 0.32, 0.4, 0, A2); P(bev(0.012, 0.18, 0.012, 0.004), torso, s * 0.347, 0.4, 0.1, G); }
  } else if (lo.chest === 3) { // explorador: radio, cuchillo y cinturón de bolsas
    P(bev(0.07, 0.11, 0.045, 0.015), torso, -0.17, 0.52, 0.2, D); P(Ty(0.01, 0.01, 0.12, 6), torso, -0.17, 0.62, 0.2, D, 0, 0, 0.1); P(Sp(0.02, 6), torso, -0.18, 0.68, 0.2, G);
    P(bev(0.026, 0.15, 0.02, 0.008), torso, 0.16, 0.32, 0.2, D, 0, 0, -0.2); P(bev(0.03, 0.04, 0.026, 0.008), torso, 0.17, 0.4, 0.2, A);
    for (let i = -2; i <= 2; i++) if (i) P(bev(0.07, 0.075, 0.05, 0.015), hips, i * 0.075, 0.08, 0.17, i % 2 ? A2 : D, 0, i * 0.15);
  }
  for (const s of [-1, 1]) { P(bev(0.1, 0.03, 0.03, 0.01), torso, s * 0.1, 0.36, 0.2, G, -0.1, -s * 0.18); P(bev(0.06, 0.22, 0.22, 0.03), torso, s * 0.3, 0.38, 0, D); P(bev(0.01, 0.16, 0.01, 0.003), torso, s * 0.2, 0.48, 0.2, G, -0.08); }
  P(bev(0.05, 0.09, 0.03, 0.015), torso, 0, 0.36, 0.205, G);
  const em = MB.CreatePlane('p', { size: 0.13 }, scene); P(em, torso, 0.125, 0.5, 0.222, emblemMat(lo.emblem, lo.ec), -0.1, Math.PI + 0.18, 0);
  P(bev(0.38, 0.1, 0.3, 0.035), torso, 0, 0.63, 0, D);
  // sello del cuello
  P(Ty(0.12, 0.14, 0.13), torso, 0, 0.71, 0, Su); P(Ty(0.19, 0.21, 0.05), torso, 0, 0.67, 0, D); P(Tr(0.17, 0.018), torso, 0, 0.7, 0, G, 0, 0, 0, [1, 0.6, 1]);
  // mochila
  if (lo.pack === 0) { // celdas: bloque, dos celdas de energía y piloto de estado
    P(bev(0.44, 0.44, 0.18, 0.07), torso, 0, 0.42, -0.24, D); P(bev(0.38, 0.08, 0.08, 0.03), torso, 0, 0.62, -0.3, A2); P(bev(0.3, 0.1, 0.06, 0.03), torso, 0, 0.28, -0.33, A2);
    for (const s of [-1, 1]) { P(Ty(0.085, 0.085, 0.3), torso, s * 0.11, 0.44, -0.33, G); P(Ty(0.11, 0.11, 0.05), torso, s * 0.11, 0.61, -0.33, D); P(Ty(0.11, 0.11, 0.05), torso, s * 0.11, 0.27, -0.33, D); P(Ty(0.1, 0.07, 0.03), torso, s * 0.11, 0.65, -0.33, A2); P(bev(0.035, 0.22, 0.02, 0.01), torso, s * 0.2, 0.44, -0.3, A); }
    for (let i = 0; i < 3; i++) P(bev(0.26, 0.012, 0.02, 0.004), torso, 0, 0.5 + i * 0.03, -0.152, A2);
    P(Sp(0.05, 8), torso, 0, 0.6, -0.34, G);
  } else if (lo.pack === 2) { // propulsor: bloque, dos toberas con anillo luminoso y aletas
    P(bev(0.42, 0.4, 0.17, 0.07), torso, 0, 0.44, -0.23, D); P(bev(0.3, 0.06, 0.06, 0.02), torso, 0, 0.64, -0.3, A2);
    for (const s of [-1, 1]) { P(Ty(0.1, 0.15, 0.3, 10), torso, s * 0.12, 0.34, -0.38, A2, Math.PI / 2 - 0.35); P(Tr(0.15, 0.022, 14), torso, s * 0.12, 0.28, -0.52, G, Math.PI / 2 - 0.35); P(Ty(0.09, 0.09, 0.03, 10), torso, s * 0.12, 0.275, -0.54, Su, Math.PI / 2 - 0.35); P(bev(0.02, 0.16, 0.14, 0.006), torso, s * 0.27, 0.46, -0.3, A, 0, 0, s * 0.35); P(bev(0.02, 0.1, 0.16, 0.006), torso, s * 0.2, 0.24, -0.3, A, 0, 0, s * 0.5); }
    P(bev(0.06, 0.03, 0.02, 0.008), torso, 0, 0.5, -0.32, G);
  } else { // antena: caja de radio, plato, mástil y baliza
    P(bev(0.34, 0.32, 0.16, 0.06), torso, 0, 0.44, -0.23, D); P(bev(0.3, 0.08, 0.06, 0.02), torso, 0, 0.3, -0.32, A2); P(bev(0.26, 0.05, 0.05, 0.02), torso, 0, 0.58, -0.32, A);
    P(Ty(0.016, 0.016, 0.62, 6), torso, 0.14, 0.86, -0.27, D, -0.12); P(Sp(0.05, 8), torso, 0.14, 1.17, -0.3, G); P(Ty(0.028, 0.028, 0.1, 6), torso, -0.12, 0.74, -0.27, D, -0.12);
    P(Ty(0.2, 0.05, 0.03), torso, -0.1, 0.5, -0.34, A2, Math.PI / 2 - 0.25); P(Ty(0.03, 0.03, 0.06, 6), torso, -0.1, 0.5, -0.31, G, Math.PI / 2);
    P(bev(0.04, 0.04, 0.012, 0.006), torso, 0.08, 0.36, -0.32, G);
  }
  for (const s of [-1, 1]) {
    const sh = J(torso, s * 0.35, 0.55, 0);
    P(Sp(0.16), sh, 0, 0, 0, Su); // hombro
    const so = s > 0 ? lo.shoulder : lo.shoulderL;
    if (so === 0) { P(bev(0.27, 0.1, 0.3, 0.045), sh, s * 0.04, 0.07, 0, A, 0, 0, s * 0.38); P(bev(0.24, 0.08, 0.27, 0.035), sh, s * 0.1, -0.02, 0, A2, 0, 0, s * 0.6); P(bev(0.2, 0.02, 0.02, 0.006), sh, s * 0.1, -0.06, 0.135, G, 0, 0, s * 0.6); P(Tr(0.1, 0.015), sh, s * 0.05, 0.12, 0, D, 0, 0, s * 0.38, [1, 1, 1]); }
    else if (so === 1) { P(bev(0.34, 0.15, 0.37, 0.06), sh, s * 0.06, 0.09, 0, A, 0, 0, s * 0.3); P(bev(0.3, 0.1, 0.33, 0.045), sh, s * 0.12, -0.03, 0, A2, 0, 0, s * 0.55); P(bev(0.06, 0.12, 0.06, 0.02), sh, s * 0.17, 0.2, 0, D, 0, 0, s * 0.3); P(bev(0.24, 0.025, 0.025, 0.008), sh, s * 0.12, -0.09, 0.17, G, 0, 0, s * 0.55); P(bev(0.3, 0.02, 0.02, 0.006), sh, s * 0.07, 0.17, 0.18, G, 0, 0, s * 0.3); }
    else if (so === 2) { P(bev(0.2, 0.05, 0.24, 0.03), sh, s * 0.05, 0.06, 0, A, 0, 0, s * 0.25); P(bev(0.12, 0.02, 0.02, 0.006), sh, s * 0.07, 0.03, 0.11, G, 0, 0, s * 0.25); P(bev(0.15, 0.035, 0.2, 0.02), sh, s * 0.08, 0.02, 0, A2, 0, 0, s * 0.3); }
    else { P(bev(0.24, 0.07, 0.27, 0.035), sh, s * 0.05, 0.07, 0, A, 0, 0, s * 0.32); P(bev(0.2, 0.05, 0.23, 0.025), sh, s * 0.1, -0.01, 0, A2, 0, 0, s * 0.55); P(bev(0.07, 0.07, 0.1, 0.02), sh, s * 0.17, 0.08, 0.12, D, 0, 0, s * 0.3); P(Ty(0.035, 0.035, 0.06, 6), sh, s * 0.17, 0.08, 0.19, G, Math.PI / 2); P(bev(0.08, 0.1, 0.06, 0.02), sh, s * 0.15, 0.09, -0.15, D, 0, 0, s * 0.3); } // tácticas: placa media + linterna + bolsa
  }
  const head = J(torso, 0, 0.82, 0);
  // visor: pieza brillante + marco oscuro (reborde) + reflejo (destello luminoso)
  const visor = (w, h, x, y, z, rx = 0, ry = 0, rz = 0) => { P(Sp(1, 12), head, x, y, z - 0.004, D, rx, ry, rz, [w * 1.1, h * 1.18, w * 0.5]); P(Sp(1, 12), head, x, y, z, Vz, rx, ry, rz, [w, h, w * 0.5]); };
  if (lo.helmet === 0) { // Halcón: cúpula con visor envolvente, aletas y antena
    P(Sp(0.3, 20), head, 0, 0, -0.01, A, 0, 0, 0, [0.94, 1.02, 1.12]); P(bev(0.3, 0.07, 0.2, 0.03, 0.9), head, 0, 0.1, 0.05, A2, -0.25); P(bev(0.05, 0.08, 0.3, 0.02), head, 0, 0.155, -0.03, A2);
    P(bev(0.25, 0.13, 0.12, 0.05, 0.7), head, 0, -0.085, 0.1, D, 0.15);
    visor(0.2, 0.075, 0, 0.025, 0.145); P(bev(0.06, 0.012, 0.01, 0.004), head, -0.05, 0.048, 0.178, G, -0.1);
    for (const s of [-1, 1]) { visor(0.1, 0.064, s * 0.11, 0.025, 0.115, 0, s * 0.75); P(bev(0.05, 0.12, 0.12, 0.02), head, s * 0.14, -0.06, 0.06, A2, 0, s * 0.3); P(Ty(0.085, 0.085, 0.05), head, s * 0.158, 0, -0.03, D, 0, 0, Math.PI / 2); P(Ty(0.045, 0.045, 0.054), head, s * 0.16, 0, -0.03, G, 0, 0, Math.PI / 2); for (let i = 0; i < 3; i++) P(bev(0.012, 0.012, 0.05, 0.003), head, s * 0.12, -0.1 + i * 0.016, 0.145, D, 0.1); }
    P(Ty(0.014, 0.014, 0.26, 6), head, 0.165, 0.16, -0.08, D, -0.35); P(Sp(0.035, 8), head, 0.165, 0.28, -0.13, G);
  } else if (lo.helmet === 1) { // Bastión: visor en T, mandíbula pesada, cresta y orejeras con rejillas
    P(Sp(0.31, 20), head, 0, -0.01, -0.01, A, 0, 0, 0, [1.0, 0.9, 1.12]); P(bev(0.32, 0.06, 0.26, 0.025), head, 0, 0.125, 0.0, A2); P(bev(0.1, 0.05, 0.28, 0.02), head, 0, 0.16, -0.01, D); P(bev(0.02, 0.03, 0.24, 0.006), head, 0, 0.19, -0.01, G);
    P(bev(0.3, 0.17, 0.15, 0.05, 0.8), head, 0, -0.085, 0.09, D, 0.1);
    visor(0.24, 0.06, 0, 0.045, 0.145); visor(0.065, 0.12, 0, -0.02, 0.15); P(bev(0.07, 0.012, 0.01, 0.004), head, -0.07, 0.07, 0.18, G, -0.1);
    for (const s of [-1, 1]) { P(bev(0.07, 0.2, 0.2, 0.03), head, s * 0.16, -0.03, 0.02, A2, 0, s * 0.2); P(bev(0.04, 0.03, 0.06, 0.01), head, s * 0.1, -0.12, 0.175, G); for (let i = 0; i < 4; i++) P(bev(0.012, 0.012, 0.15, 0.003), head, s * 0.2, -0.07 + i * 0.03, 0.02, D, 0, s * 0.2); P(bev(0.05, 0.07, 0.07, 0.02), head, s * 0.12, 0.1, 0.09, A2, 0, s * 0.4); }
    P(bev(0.1, 0.03, 0.03, 0.01), head, 0, -0.14, 0.17, G); P(Ty(0.012, 0.012, 0.14, 6), head, -0.17, 0.12, -0.05, D, 0, 0, -0.1); P(Sp(0.03, 8), head, -0.18, 0.19, -0.05, G);
  } else if (lo.helmet === 2) { // Espectro: visor en V, crestas afiladas y sensor
    P(Sp(0.29, 20), head, 0, 0, -0.03, A, 0, 0, 0, [0.9, 1.0, 1.25]); P(bev(0.24, 0.05, 0.2, 0.02, 0.8), head, 0, 0.115, 0.06, A2, -0.3);
    for (const s of [-1, 1]) { visor(0.12, 0.055, s * 0.055, 0.035, 0.145, 0, s * 0.2, -s * 0.5); P(bev(0.025, 0.1, 0.24, 0.008), head, s * 0.085, 0.16, -0.12, A2, -0.6, 0, s * 0.15); P(bev(0.05, 0.1, 0.1, 0.02), head, s * 0.14, -0.06, 0.04, A2, 0, s * 0.3); P(bev(0.02, 0.1, 0.06, 0.006), head, s * 0.06, -0.12, 0.16, D, 0.2); P(bev(0.012, 0.012, 0.1, 0.003), head, s * 0.115, -0.085, 0.07, G, 0, s * 0.3); P(bev(0.015, 0.1, 0.16, 0.005), head, s * 0.17, 0.0, -0.1, A, 0, s * 0.2, s * 0.15); }
    P(bev(0.17, 0.1, 0.1, 0.04, 0.6), head, 0, -0.09, 0.1, D, 0.25); P(bev(0.04, 0.12, 0.2, 0.01), head, 0, 0.16, -0.06, G, -0.2); P(Sp(0.032, 8), head, 0, 0.075, 0.178, G); P(Ty(0.01, 0.01, 0.2, 6), head, -0.11, 0.2, -0.17, D, -0.7);
  } else if (lo.helmet === 3) { // Centurión: cresta longitudinal alta, visor plano ancho, mentonera saliente
    P(Sp(0.3, 20), head, 0, 0, -0.01, A, 0, 0, 0, [0.96, 1.0, 1.12]); P(bev(0.3, 0.06, 0.22, 0.025, 0.9), head, 0, 0.1, 0.04, A2, -0.2);
    P(bev(0.045, 0.1, 0.34, 0.015, 0.7), head, 0, 0.17, -0.02, A2); P(bev(0.02, 0.05, 0.3, 0.006), head, 0, 0.225, -0.02, G); P(bev(0.07, 0.05, 0.1, 0.02), head, 0, 0.13, -0.17, D);
    P(bev(0.25, 0.075, 0.04, 0.02), head, 0, 0.03, 0.14, D, 0.05); P(bev(0.23, 0.058, 0.03, 0.016), head, 0, 0.03, 0.158, Vz, 0.05); P(bev(0.06, 0.012, 0.01, 0.004), head, -0.06, 0.056, 0.176, G);
    P(bev(0.22, 0.1, 0.14, 0.04, 0.75), head, 0, -0.09, 0.115, D, 0.18); P(bev(0.12, 0.05, 0.1, 0.02, 0.8), head, 0, -0.14, 0.175, A, 0.3); P(bev(0.07, 0.012, 0.012, 0.004), head, 0, -0.1, 0.19, G, 0.2);
    for (const s of [-1, 1]) { P(bev(0.06, 0.16, 0.18, 0.025), head, s * 0.15, -0.03, 0.01, A2, 0, s * 0.2); P(Ty(0.07, 0.07, 0.05), head, s * 0.165, -0.01, -0.02, D, 0, 0, Math.PI / 2); P(bev(0.012, 0.1, 0.012, 0.004), head, s * 0.18, 0.03, 0.07, G, 0, s * 0.2); }
  } else { // Vigía: cúpula redonda, visor-ranura estrecho y telémetro con luz
    P(Sp(0.31, 20), head, 0, 0, -0.01, A, 0, 0, 0, [1.0, 1.0, 1.1]); P(bev(0.22, 0.05, 0.1, 0.02, 0.8), head, 0, 0.14, 0.02, A2, -0.2);
    visor(0.24, 0.035, 0, 0.03, 0.15); P(bev(0.28, 0.012, 0.012, 0.004), head, 0, 0.065, 0.15, D); P(bev(0.28, 0.012, 0.012, 0.004), head, 0, -0.005, 0.15, D);
    P(bev(0.25, 0.1, 0.12, 0.04, 0.8), head, 0, -0.085, 0.09, D, 0.12); P(bev(0.04, 0.03, 0.03, 0.01), head, 0, -0.12, 0.158, G);
    P(Ty(0.06, 0.06, 0.1, 10), head, 0.12, 0.05, 0.12, D, Math.PI / 2 - 0.15); P(Ty(0.045, 0.045, 0.025, 10), head, 0.125, 0.05, 0.178, Vz, Math.PI / 2 - 0.15); P(Sp(0.025, 8), head, 0.12, 0.1, 0.1, G);
    for (const s of [-1, 1]) { P(bev(0.05, 0.14, 0.16, 0.02), head, s * 0.15, -0.03, 0.0, A2, 0, s * 0.15); P(Ty(0.07, 0.07, 0.04), head, s * 0.16, 0, -0.04, D, 0, 0, Math.PI / 2); }
    P(Ty(0.012, 0.012, 0.18, 6), head, -0.13, 0.17, -0.06, D, -0.2); P(Sp(0.028, 8), head, -0.135, 0.26, -0.08, G);
  }
  const sold = { root, hips, torso, head, legs, phase: 0, t: Math.random() * 6, deadK: 0, crouchK: 0, lo, armsNode: null, lArm: null, weapon: null, wkey: null, reload: 0, ads: 0, kick: 0, hitK: 0, hitSide: 0, fallDir: -1, fallRoll: 0.15 };
  const cs = casts();
  for (const n of [hips, torso, head, ...legs.flatMap((l) => [l.hip, l.knee]), ...torso.getChildTransformNodes(true).filter((t) => t.name === 'j' && t !== head)]) mergeChildren(n, cs);
  setWeaponProc(sold, wkey);
  const hb = MB.CreateCapsule('hb', { radius: 0.36, height: 1.55 }, scene); hb.parent = root; hb.position.y = 0.8;
  const hh = MB.CreateSphere('hh', { diameter: 0.36, segments: 6 }, scene); hh.parent = root; hh.position.y = 1.78;
  for (const [m, hd] of [[hb, 0], [hh, 1]]) { m.visibility = 0; m.isPickable = true; m.metadata = { pid, head: hd }; }
  if (!cs) { const b = MB.CreateDisc('blob', { radius: 0.45, tessellation: 12 }, scene); b.rotation.x = Math.PI / 2; b.parent = root; b.position.y = 0.03; b.material = mat('blobM', '#000000', { alpha: 0.35 }); b.isPickable = false; }
  return sold;
}

export function setSoldierWeapon(s, key) { return s.glb ? setWeaponGlb(s, key) : setWeaponProc(s, key); }
function setWeaponProc(s, key) {
  if (s.wkey === key) return;
  s.wkey = key;
  const scene = s.root.getScene();
  if (s.armsNode) s.armsNode.dispose();
  const an = new B.TransformNode('arms', scene); an.parent = s.torso; s.armsNode = an;
  const W = new V3(0.1, 0.4, 0.24), A = teamMat(s.lo.c1), A2 = teamMat(s.lo.c2), G = glowMat(s.lo.visor), Su = S.suit, D = S.dark;
  const wp = buildWeapon(key, s.lo.c1, an, W, A);
  s.weapon = wp;
  const rh = W.add(wp.grip), lh = W.add(wp.fore), hq = casts(), T = hq ? 12 : 8;
  const UPV = new V3(0, 1, 0);
  // segmento cónico entre dos puntos (+ piezas opcionales que se orientan con él); se fusiona después
  // segmento cónico entre dos puntos (+ piezas opcionales que se orientan con él); se fusiona después
  const seg = (par, a, b, ra, rb, mt, extra) => {
    const d = b.subtract(a), L = d.length(), n = new B.TransformNode('lb', scene);
    n.parent = par; n.position = V3.Center(a, b); n.rotationQuaternion = new B.Quaternion(); B.Quaternion.FromUnitVectorsToRef(UPV, d.normalize(), n.rotationQuaternion);
    const c = MB.CreateCylinder('p', { diameterTop: rb * 2, diameterBottom: ra * 2, height: L, tessellation: T }, scene); c.parent = n; c.material = mt; c.isPickable = false;
    if (extra) extra(n, L);
    return n;
  };
  const ball = (par, p, d, mt) => { const m = MB.CreateSphere('p', { diameter: d, segments: hq ? 10 : 6 }, scene); m.parent = par; m.position.copyFrom(p); m.material = mt; m.isPickable = false; return m; };
  const add = (n, m, mt, y, z = 0, x = 0) => { m.parent = n; m.material = mt; m.position.set(x, y, z); m.isPickable = false; return m; };
  // el brazo izquierdo va en su propio nodo con pivote en el hombro: así puede soltar el arma para recargar
  const la = new B.TransformNode('lArm', scene); la.parent = an; la.position.set(-0.35, 0.53, 0); s.lArm = la;
  for (const [sx, hand, elb] of [[1, rh, new V3(0.33, 0.3, -0.04)], [-1, lh, new V3(-0.24, 0.27, 0.17)]]) {
    const par = sx > 0 ? an : la, o = sx > 0 ? V3.Zero() : la.position.clone();
    const sh = new V3(sx * 0.35, 0.53, 0).subtract(o), wr = hand.add(new V3(0, 0.0, -0.05)).subtract(o), el = elb.subtract(o), hd = hand.subtract(o);
    // brazo: tubo cónico + manga de armadura; codo con articulación y rodillera; antebrazo con guarda, cinta luminosa y muñequera
    seg(par, sh, el, 0.075, 0.062, Su, (n, L) => { add(n, bev(0.15, L * 0.5, 0.15, 0.045, 0.9), A2, L * 0.08); });
    ball(par, el, 0.13, Su);
    seg(par, el, wr, 0.062, 0.05, Su, (n, L) => {
      add(n, bev(0.125, L * 0.62, 0.125, 0.04, 0.88), A, L * 0.04); add(n, bev(0.012, L * 0.4, 0.01, 0.003), G, L * 0.04, -0.066);
      add(n, MB.CreateCylinder('p', { diameter: 0.115, height: 0.04, tessellation: T }, scene), D, L * 0.5 - 0.035);
      add(n, bev(0.09, 0.07, 0.05, 0.02), D, -L * 0.5 + 0.02, 0.05); // codera
    });
    const h = bev(0.1, 0.11, 0.12, 0.03); h.parent = par; h.position.copyFrom(hd); h.material = D; h.isPickable = false;
    const kn = bev(0.1, 0.035, 0.05, 0.012); kn.parent = par; kn.position.set(hd.x, hd.y + 0.06, hd.z + 0.02); kn.material = A2; kn.isPickable = false;
  }
  an.getChildTransformNodes(false).filter((n) => n.name === 'lb').forEach((n) => mergeChildren(n, casts()));
  mergeChildren(la, casts());
  mergeChildren(an, casts());
  an.setPivotPoint(new V3(0, 0.5, 0)); // el arma gira desde la altura de los hombros (apuntar arriba/abajo)
  s.rStyle = RSTYLE[key] || 'mag';
}

/* ---------- animación ---------- */
// estilo de recarga en tercera persona por arma
const RSTYLE = { rifle: 'mag', smg: 'mag', carbine: 'mag', pistol: 'pistol', shotgun: 'shells', rail: 'bolt', launcher: 'breach', arc: 'vent' };
const clamp = (v, a, b) => (v < a ? a : v > b ? b : v);
const wrap = (a) => Math.atan2(Math.sin(a), Math.cos(a));
// acercamiento exponencial independiente de los FPS
const damp = (cur, tgt, rate, dt) => cur + (tgt - cur) * (1 - Math.exp(-rate * dt));
const sstep = (k, a, b) => { const x = clamp((k - a) / (b - a), 0, 1); return x * x * (3 - 2 * x); };
const bump = (k, a, b, c, d) => sstep(k, a, b) * (1 - sstep(k, c, d)); // sube en a..b, baja en c..d

/** Retroceso visible al disparar (cuerpo y arma). */
export function soldierFire(s, strong = false) { s.kick = Math.min(1.4, (s.kick || 0) + (strong ? 1.2 : 0.55)); }
/** Reacción al recibir un impacto. side: -1 izquierda, 1 derecha, 0 de frente. */
export function soldierHit(s, side = 0) { s.hitK = 1; s.hitSide = side || (Math.random() < 0.5 ? -1 : 1); }
/** Dirección de la caída al morir: dir 1 = hacia delante, -1 = hacia atrás, 0 = sin sitio (cae de rodillas); roll = giro lateral. */
export function soldierFall(s, dir = -1, roll = 0) { s.fallDir = dir; s.fallRoll = roll; }

// pose de la recarga: devuelve los desplazamientos del arma (an) y del brazo izquierdo (la)
function reloadPose(style, k, o) {
  o.ax = 0; o.az = 0; o.ay = 0; o.pz = 0; o.py = 0; o.lx = 0; o.lz = 0; o.ly = 0;
  if (k <= 0) return o;
  const tilt = bump(k, 0, 0.15, 0.85, 1);
  if (style === 'mag' || style === 'pistol') {
    const p = style === 'pistol' ? 0.7 : 1;
    o.ax = 0.28 * tilt * p; o.az = -0.45 * tilt * p; o.py = -0.03 * tilt;
    const down = bump(k, 0.14, 0.34, 0.5, 0.68); // la mano baja al cinturón y vuelve con el cargador
    o.lx = 1.05 * down * p; o.lz = 0.35 * down; o.ly = -0.25 * down;
    const ins = bump(k, 0.66, 0.7, 0.72, 0.8); o.ax -= ins * 0.1; o.py += ins * 0.02; // golpe del cargador al entrar
    const ch = bump(k, 0.8, 0.86, 0.9, 0.98); o.lz -= ch * 0.25; o.ly += ch * 0.35; o.ax -= ch * 0.06; // tira de la palanca
  } else if (style === 'shells') {
    o.ax = 0.18 * tilt; o.az = -0.6 * tilt; o.ay = 0.25 * tilt;
    const n = 4, w = bump(k, 0.12, 0.18, 0.82, 0.88), c = 0.5 - 0.5 * Math.cos(clamp((k - 0.15) / 0.7, 0, 1) * n * 2 * Math.PI);
    o.lx = (0.25 + 0.55 * c) * w; o.lz = 0.25 * c * w; // un cartucho tras otro
    const pump = bump(k, 0.86, 0.9, 0.92, 0.98); o.pz = -0.06 * pump; // corredera
  } else if (style === 'bolt') {
    o.ax = 0.2 * tilt; o.az = -0.3 * tilt;
    const down = bump(k, 0.12, 0.3, 0.5, 0.65); o.lx = 0.9 * down; o.lz = 0.3 * down;
    const bolt = bump(k, 0.7, 0.76, 0.82, 0.9); o.pz = -0.07 * bolt; o.ly = 0.3 * bolt;
  } else if (style === 'breach') { // el lanzador se levanta y se abre por detrás
    o.ax = -0.5 * tilt; o.py = 0.06 * tilt; o.pz = -0.05 * tilt;
    const back = bump(k, 0.2, 0.35, 0.6, 0.78); o.lx = -0.6 * back; o.ly = 0.5 * back; o.lz = -0.3 * back;
    const shut = bump(k, 0.8, 0.84, 0.86, 0.94); o.ax += shut * 0.15;
  } else { // ventilar: baja el arma y la sacude
    o.ax = 0.45 * tilt; o.az = 0.2 * Math.sin(k * 40) * tilt * 0.3; o.py = -0.06 * tilt;
  }
  return o;
}
const RP = {};

/**
 * Anima el soldado. st = {speed, pitch, air, dead, crouch?, vx?, vz? (velocidad en el mundo), wall? (metros libres delante)}.
 * s.reload (0..1 progreso, 0 = no recarga), s.ads (0..1). Todo se suaviza con resortes: ninguna pose salta.
 */
export function animateSoldier(s, dt, st) {
  dt = Math.min(dt, 0.1);
  const ry = s.root.rotation.y, fy = Math.sin(ry), fyc = Math.cos(ry);
  // velocidad local (adelante / derecha); si no llega el vector se asume que camina hacia delante
  let vf = st.speed, vs = 0;
  if (st.vx !== undefined) { vf = st.vx * fy + st.vz * fyc; vs = st.vx * fyc - st.vz * fy; }
  const pvf = s.vf || 0, pvs = s.vs || 0;
  s.vf = damp(pvf, vf, 10, dt); s.vs = damp(pvs, vs, 10, dt);
  // inercia: la aceleración inclina el cuerpo (se suaviza para que no tiemble con la red)
  s.af = damp(s.af || 0, clamp((s.vf - pvf) / Math.max(dt, 1e-3), -30, 30), 6, dt);
  s.as = damp(s.as || 0, clamp((s.vs - pvs) / Math.max(dt, 1e-3), -30, 30), 6, dt);
  const spd = Math.hypot(s.vf, s.vs), dead = !!st.dead;
  s.amt = damp(s.amt || 0, dead ? 0 : Math.min(1, spd / 6), 8, dt);
  const amt = s.amt;
  s.t += dt;
  s.crouchK = damp(s.crouchK, st.crouch && !dead ? 1 : 0, 10, dt);
  // aire y aterrizaje
  const air = !!st.air && !dead;
  if (s.wasAir && !air) s.landK = Math.min(1, 0.4 + (s.airT || 0) * 1.2);
  s.airT = air ? (s.airT || 0) + dt : 0; s.wasAir = air;
  s.airK = damp(s.airK || 0, air ? 1 : 0, 12, dt);
  s.landK = damp(s.landK || 0, 0, 7, dt);
  s.kick = damp(s.kick || 0, 0, 14, dt);
  s.hitK = damp(s.hitK || 0, 0, 7, dt);
  // pared delante: el arma se recoge y se levanta para no atravesarla
  s.wallK = damp(s.wallK || 0, st.wall === undefined ? 0 : clamp((1.25 - st.wall) / 0.75, 0, 1), 10, dt);
  // muerte: tiempo desde la caída (al reaparecer vuelve de golpe porque el soldado se teletransporta)
  if (dead) s.deadT = (s.deadT || 0) + dt; else s.deadT = 0;
  const dT = s.deadT || 0, buckle = sstep(dT, 0, 0.22), topple = dead ? clamp((dT - 0.12) / 0.55, 0, 1) : 0;
  const dk = dead ? Math.max(buckle, topple) : 0;
  const cr = s.crouchK * (1 - dk), ak = s.airK * (1 - dk), ld = s.landK;

  // dirección de la marcha: las piernas giran hacia donde va; si va hacia atrás, el paso se invierte
  let ang = spd > 0.4 ? Math.atan2(s.vs, s.vf) : 0, back = 1;
  if (Math.abs(ang) > Math.PI / 2 + 0.25) { ang = wrap(ang - Math.PI); back = -1; }
  const legYaw = clamp(ang, -0.75, 0.75) * amt, side = Math.sin(ang - legYaw) * amt;
  // girar en el sitio: los pies se quedan quietos hasta que el torso se tuerce demasiado, entonces dan un paso
  if (s.footYaw === undefined) s.footYaw = ry;
  const twist = wrap(s.footYaw - ry);
  if (dead) s.footYaw = ry; else if (amt > 0.3) s.footYaw = ry + wrap(s.footYaw - ry) * Math.exp(-dt * 10); else if (Math.abs(twist) > 0.6 || s.stepT > 0) { s.stepT = s.stepT > 0 ? s.stepT - dt : 0.25; s.footYaw = ry + wrap(s.footYaw - ry) * Math.exp(-dt * 14); }
  const yawRate = wrap(ry - (s.lastRy ?? ry)) / Math.max(dt, 1e-3); s.lastRy = ry;
  s.yawRate = damp(s.yawRate || 0, clamp(yawRate, -8, 8), 10, dt);
  const hipYaw = wrap(s.footYaw - ry) * (1 - amt) + legYaw;
  const stepLift = s.stepT > 0 ? Math.sin((1 - s.stepT / 0.25) * Math.PI) : 0;

  // ciclo de paso: avanza con la velocidad (más largo al correr, más corto agachado)
  s.phase += dt * (spd * (1.55 - cr * 0.35) + stepLift * 6) * back;
  const sw = Math.sin(s.phase), cw = Math.cos(s.phase), idle = (1 - amt) * (1 - dk);
  const br = Math.sin(s.t * 1.9) * idle, shift = Math.sin(s.t * 0.55) * idle; // respiración y peso de un pie a otro
  const stride = 0.62 * amt * (1 - cr * 0.4);
  let h0 = -sw * stride, h1 = sw * stride;
  let k0 = (0.1 + Math.max(0, Math.sin(s.phase + 1.3)) * 1.0) * amt + stepLift * 0.4 * (sw > 0 ? 1 : 0);
  let k1 = (0.1 + Math.max(0, -Math.sin(s.phase + 1.3)) * 1.0) * amt + stepLift * 0.4 * (sw > 0 ? 0 : 1);
  // de reposo, rodillas apenas flexionadas (nada de piernas rectas como palos)
  k0 += 0.08 * idle + shift * 0.04; k1 += 0.08 * idle - shift * 0.04; h0 -= 0.04 * idle; h1 -= 0.04 * idle;
  // en el aire: piernas recogidas (mezcla suave)
  h0 = h0 * (1 - ak) - 0.65 * ak; h1 = h1 * (1 - ak) - 0.2 * ak; k0 = k0 * (1 - ak) + 1.0 * ak; k1 = k1 * (1 - ak) + 0.55 * ak;
  // agachado: muslos adelante, rodillas flexionadas
  h0 = h0 * (1 - cr) + (-1.0 + h0 * 0.5) * cr; h1 = h1 * (1 - cr) + (-1.0 + h1 * 0.5) * cr; k0 = k0 * (1 - cr) + (1.65 + k0 * 0.3) * cr; k1 = k1 * (1 - cr) + (1.65 + k1 * 0.3) * cr;
  // aterrizaje: amortigua con las rodillas
  h0 -= ld * 0.45; h1 -= ld * 0.45; k0 += ld * 0.85; k1 += ld * 0.85;
  // muerte: se le doblan las rodillas antes de caer
  // las rodillas se doblan al empezar a caer y se estiran al quedar tendido (si no, las piernas atraviesan el suelo)
  const bk = buckle * (1 - topple);
  h0 += bk * -0.6 + topple * 0.1; h1 += bk * 0.1 - topple * 0.15; k0 += bk * 1.1 + topple * 0.15; k1 += bk * 0.6 + topple * 0.3;
  if (dead && s.fallDir === 0) { const c = sstep(dT, 0.15, 0.6); h0 -= c * 0.7; h1 -= c * 0.9; k0 += c * 0.6; k1 += c * 1.0; }
  const L0 = s.legs[0], L1 = s.legs[1];
  L0.hip.rotation.x = h0; L1.hip.rotation.x = h1; L0.knee.rotation.x = k0; L1.knee.rotation.x = k1;
  // al ir de lado las piernas se abren un poco hacia la marcha
  L0.hip.rotation.z = -side * 0.25 * Math.max(0, -sw) - 0.03 * idle; L1.hip.rotation.z = -side * 0.25 * Math.max(0, sw) + 0.03 * idle;

  // cadera: sube y baja con el paso, balanceo lateral, gira hacia la marcha
  s.hips.position.y = 0.98 - Math.abs(cw) * 0.05 * amt - cr * 0.3 - ld * 0.14 + ak * 0.02 + br * 0.004 - bk * 0.32 - (dead && s.fallDir === 0 ? sstep(dT, 0.15, 0.6) * 0.3 : 0);
  s.hips.position.x = shift * 0.018 + sw * 0.02 * amt;
  s.hips.rotation.y = hipYaw;
  s.hips.rotation.z = -sw * 0.05 * amt - shift * 0.025 + clamp(-s.as * 0.012, -0.12, 0.12);
  s.hips.rotation.x = clamp(s.af * 0.008, -0.1, 0.12) * (1 - cr);

  // torso: contrarresta el giro de la cadera (sigue apuntando), se inclina al correr, al acelerar y al agacharse
  const pitch = dead ? 0 : st.pitch;
  const hit = s.hitK, kick = s.kick;
  s.torso.rotation.y = -hipYaw + sw * 0.07 * amt * (1 - s.ads * 0.7) + hit * s.hitSide * 0.12 * (1 - dk);
  s.torso.rotation.x = pitch * 0.45 + 0.14 * amt * (back > 0 ? 1 : 0.3) + 0.3 * cr + s.ads * 0.04 + br * 0.012 + ld * 0.16 + clamp(s.af * 0.012, -0.12, 0.18)
    - kick * 0.05 - hit * 0.28 + bk * 0.35;
  s.torso.rotation.z = Math.sin(s.phase) * 0.035 * amt + clamp(s.as * 0.01, -0.12, 0.12) + hit * s.hitSide * 0.14;
  s.torso.scaling.y = 1 + br * 0.012; s.torso.scaling.z = 1 + br * 0.008;
  // cabeza: mira un poco hacia donde gira (anticipa) y amortigua el paso
  s.head.rotation.x = pitch * 0.35 - 0.06 * amt - 0.1 * cr - cw * 0.03 * amt - hit * 0.2 + bk * 0.3;
  s.head.rotation.y = clamp(s.yawRate * 0.05, -0.35, 0.35) * (1 - dk);
  s.head.rotation.z = -s.torso.rotation.z * 0.6 + hit * s.hitSide * 0.15;

  // brazos y arma: apuntan con el mismo ángulo que la mirada, retroceso, recarga distinta por arma
  const an = s.armsNode;
  if (an) {
    const rk = s.reload > 0 ? Math.min(1, s.reload) : 0;
    const rp = reloadPose(s.rStyle || 'mag', rk, RP);
    s.rBlend = damp(s.rBlend || 0, rk > 0 ? 1 : 0, 14, dt);
    const rb = s.rBlend, flop = dk * 0.3;
    const bob = cw * 0.012 * amt, sway = sw * 0.015 * amt;
    an.position.y = damp(an.position.y, s.ads * 0.045 + rp.py * rb + br * 0.004 - flop * 0.1 - ld * 0.03, 16, dt);
    an.position.z = damp(an.position.z, s.ads * 0.05 + rp.pz * rb - flop * 0.05, 16, dt);
    an.position.x = sway;
    an.rotation.x = pitch * 0.55 - s.ads * 0.05 + rp.ax * rb + br * 0.01 + flop * 0.9 - Math.abs(sw) * 0.03 * amt
      + 0.25 * amt * (1 - s.ads) * (st.speed > 5.5 ? 1 : 0.4) * (1 - rb) - kick * 0.16 + ld * 0.08 + bob * 2;
    an.rotation.y = rp.ay * rb + sway * 0.6;
    an.rotation.z = rp.az * rb + flop * 0.3 - s.torso.rotation.z * 0.5 + hit * s.hitSide * -0.1;
    an.position.z -= kick * 0.035 + s.wallK * 0.34;
    an.position.y += s.wallK * 0.08; an.rotation.x -= s.wallK * 1.05 * (1 - flop);
    const la = s.lArm;
    if (la) { la.rotation.x = rp.lx * rb + flop * 0.6; la.rotation.y = rp.ly * rb; la.rotation.z = rp.lz * rb - flop * 0.4; }
  }
  // caída: hacia atrás (o hacia delante si le dieron por la espalda), acelerando como si pesara, con un pequeño rebote
  // fd = 0: no hay sitio para caer (paredes delante y detrás): se desploma de rodillas sin volcar
  const fd = s.fallDir ?? -1, g = topple * topple * (fd === 0 ? 0 : 1), bounce = topple >= 1 ? Math.sin(Math.min(1, (dT - 0.67) / 0.25) * Math.PI) * 0.06 * Math.exp(-(dT - 0.67) * 4) : 0;
  s.root.rotation.x = dead ? fd * (Math.PI / 2 - 0.08) * g - fd * bounce : 0;
  s.root.rotation.z = dead ? (s.fallRoll || 0.15) * g : 0;
  // tendido: el cuerpo se apoya encima del suelo (la raíz gira sobre los pies) y el arma ya se soltó como objeto
  if (dead && fd !== 0) s.root.position.y += 0.14 * g;
  if (s.weapon && s.weapon.isEnabled() === dead) s.weapon.setEnabled(!dead);
  if (s.ik) solveArms(s);
}
export function disposeSoldier(s) {
  s.root.dispose(false, false);
  if (s.glb) { s.skeleton.dispose(); s.multi.dispose(); }
}

/* ---------- soldado con modelo .glb ---------- */
function buildSoldierGlb(scene, M, lo, pid, wkey, opts) {
  lo = sanitizeLoadout(lo);
  const root = new B.TransformNode('soldier' + pid, scene); root.scaling.setAll(0.94);
  const nodes = { root };
  for (const j of M.joints) {
    if (j.name === 'root') continue;
    const n = new B.TransformNode(j.name, scene); n.parent = nodes[M.joints[j.parent].name]; n.position.set(j.t[0], j.t[1], j.t[2]); nodes[j.name] = n;
  }
  const mats = { A: teamMat(lo.c1, lo.fin), A2: teamMat(lo.c2, lo.fin), D: S.dark, Su: S.suit, G: glowMat(lo.visor), Vz: visorMat(lo.visor), E: emblemMat(lo.emblem, lo.ec) };
  const lod = opts.lod ?? LOD;
  const sk = buildSkinned(scene, M, lo, lod, nodes, mats, root, pid);
  addCaster(sk.mesh);
  const legs = [{ hip: nodes.hip_L, knee: nodes.knee_L }, { hip: nodes.hip_R, knee: nodes.knee_R }]; // legs[0] = izquierda (x negativa), como en el procedural
  const sold = { root, hips: nodes.hips, torso: nodes.torso, head: nodes.head, legs, phase: 0, t: Math.random() * 6, deadK: 0, crouchK: 0, lo, armsNode: null, lArm: null, weapon: null, wkey: null, reload: 0, ads: 0, kick: 0, hitK: 0, hitSide: 0, fallDir: -1, fallRoll: 0.15,
    glb: true, nodes, skeleton: sk.skeleton, multi: sk.multi, mesh: sk.mesh, lod, ik: null };
  setWeaponGlb(sold, wkey);
  const hb = MB.CreateCapsule('hb', { radius: 0.36, height: 1.55 }, scene); hb.parent = root; hb.position.y = 0.8;
  const hh = MB.CreateSphere('hh', { diameter: 0.36, segments: 6 }, scene); hh.parent = root; hh.position.y = 1.78;
  for (const [m, hd] of [[hb, 0], [hh, 1]]) { m.visibility = 0; m.isPickable = true; m.metadata = { pid, head: hd }; }
  if (!casts()) { const b = MB.CreateDisc('blob', { radius: 0.45, tessellation: 12 }, scene); b.rotation.x = Math.PI / 2; b.parent = root; b.position.y = 0.03; b.material = mat('blobM', '#000000', { alpha: 0.35 }); b.isPickable = false; }
  return sold;
}

// Con esqueleto el arma sigue igual; los brazos ya no se construyen: la cinemática inversa los lleva al agarre (derecha) y al guardamanos (izquierda, dentro de lArm para la recarga)
function setWeaponGlb(s, key) {
  if (s.wkey === key) return;
  s.wkey = key;
  const scene = s.root.getScene();
  if (s.armsNode) s.armsNode.dispose();
  const an = new B.TransformNode('arms', scene); an.parent = s.torso; s.armsNode = an;
  // porte natural: arma al costado derecho y algo retrasada para que la mano izquierda llegue al guardamanos sin cruzar el pecho (solo tercera persona)
  const W = new V3(0.13, 0.37, 0.2), A = teamMat(s.lo.c1);
  const wp = buildWeapon(key, s.lo.c1, an, W, A); s.weapon = wp;
  const la = new B.TransformNode('lArm', scene); la.parent = an; la.position.set(-0.35, 0.53, 0); s.lArm = la;
  const wrist = new V3(0, -0.03, -0.05);
  const rT = new B.TransformNode('rT', scene); rT.parent = an; rT.position.copyFrom(W.add(wp.grip).add(wrist));
  const lT = new B.TransformNode('lT', scene); lT.parent = la; lT.position.copyFrom(W.add(wp.fore).add(wrist).subtract(la.position));
  an.setPivotPoint(new V3(0, 0.5, 0)); // el arma gira desde la altura de los hombros (apuntar arriba/abajo)
  s.rStyle = RSTYLE[key] || 'mag';
  const N = s.nodes;
  s.ik = { rT, lT, R: { sh: N.shoulder_R, ua: N.upperarm_R, fa: N.forearm_R, hd: N.hand_R, S: new V3(0.35, 0.55, 0), side: 1 }, L: { sh: N.shoulder_L, ua: N.upperarm_L, fa: N.forearm_L, hd: N.hand_L, S: new V3(-0.35, 0.55, 0), side: -1 } };
  solveArms(s);
}

const _tw = new B.Matrix(), _ti = new B.Matrix(), _p = new V3();
/** Lleva las manos al agarre y al guardamanos (espacio del torso). Barato: 2 resoluciones de 2 huesos por soldado y fotograma. */
function solveArms(s) {
  const ik = s.ik; if (!ik) return;
  s.torso.computeWorldMatrix(true); _tw.copyFrom(s.torso.getWorldMatrix()); _tw.invertToRef(_ti);
  s.armsNode.computeWorldMatrix(true); s.lArm.computeWorldMatrix(true); ik.rT.computeWorldMatrix(true); ik.lT.computeWorldMatrix(true);
  V3.TransformCoordinatesToRef(ik.rT.absolutePosition, _ti, _p); solveArm(ik.R, ik.R.S, _p, 1);
  V3.TransformCoordinatesToRef(ik.lT.absolutePosition, _ti, _p); solveArm(ik.L, ik.L.S, _p, -1);
}
