// Armas: tabla de datos + modelos procedurales + iconos de HUD.
import { B } from '../engine/babylon.js';
import { bev, mat, mergeChildren, C3 } from '../engine/Geometry.js';
import { Storage } from '../engine/Storage.js';

const V3 = B.Vector3, MB = B.MeshBuilder;

export const WEAPONS = {
  rifle: { name: 'Fusil de pulsos', short: 'Fusil', type: 'auto', dmg: 8.5, head: 1.3, rate: 0.1, mag: 36, reserve: 144, reload: 1.7, spread: 0.016, adsSpread: 0.004, adsZoom: 1.35, pellets: 1, range: 140, col: '#8ff0ff', reticle: 'circle', start: true, rc: { v: 0.0058, h: 0.003, rec: 7, bloom: 0.003 }, snd: { sfx: 'rifle', f: [1400, 220], dur: 0.13, vol: 0.2 } },
  pistol: { name: 'Pistola Magna', short: 'Pistola', type: 'semi', dmg: 26, head: 2, rate: 0.28, mag: 10, reserve: 60, reload: 1.3, spread: 0.006, adsSpread: 0.001, adsZoom: 1.6, pellets: 1, range: 160, col: '#ffd08a', reticle: 'dot', start: true, rc: { v: 0.017, h: 0.004, rec: 9, bloom: 0.008 }, snd: { sfx: 'pistol', f: [900, 160], dur: 0.12, vol: 0.2 } },
  smg: { name: 'Subfusil Enjambre', short: 'Subfusil', type: 'auto', dmg: 5.5, head: 1.25, rate: 0.062, mag: 45, reserve: 180, reload: 1.6, spread: 0.04, adsSpread: 0.02, adsZoom: 1.25, pellets: 1, range: 70, col: '#b6ff7a', reticle: 'cross', rc: { v: 0.0046, h: 0.0048, rec: 6, bloom: 0.0036 }, snd: { sfx: 'smg', f: [1900, 300], dur: 0.09, vol: 0.16 } },
  carbine: { name: 'Carabina Ráfaga', short: 'Carabina', type: 'burst', burst: 3, burstGap: 0.055, dmg: 12.5, head: 1.7, rate: 0.46, mag: 30, reserve: 120, reload: 1.8, spread: 0.007, adsSpread: 0.0015, adsZoom: 1.8, pellets: 1, range: 200, col: '#ffe36b', reticle: 'dot', rc: { v: 0.0085, h: 0.0032, rec: 8, bloom: 0.006 }, snd: { sfx: 'carbine', f: [1200, 190], dur: 0.12, vol: 0.2 } },
  shotgun: { name: 'Escopeta de dispersión', short: 'Escopeta', type: 'semi', dmg: 11, head: 1, rate: 0.85, mag: 6, reserve: 30, reload: 2.4, spread: 0.075, adsSpread: 0.055, adsZoom: 1.15, pellets: 8, range: 32, col: '#ffb36b', reticle: 'fork', shells: true, rc: { v: 0.034, h: 0.01, rec: 6, bloom: 0.02 }, snd: { sfx: 'shotgun', f: [600, 90], dur: 0.22, vol: 0.28, thump: 1 } },
  rail: { name: 'Rifle de riel', short: 'Riel', type: 'charge', charge: 0.5, dmg: 92, head: 2, rate: 1.1, mag: 3, reserve: 12, reload: 2.5, spread: 0.002, adsSpread: 0, adsZoom: 4, pellets: 1, range: 400, col: '#ff7ad9', reticle: 'dot', scope: true, rc: { v: 0.05, h: 0.006, rec: 5, bloom: 0.0 }, snd: { sfx: 'rail', f: [2600, 120], dur: 0.3, vol: 0.28, thump: 1, wave: 'sawtooth' } },
  launcher: { name: 'Lanzador Nova', short: 'Nova', type: 'semi', dmg: 110, head: 1, rate: 1.1, mag: 2, reserve: 6, reload: 2.8, spread: 0.002, adsSpread: 0, adsZoom: 1.2, pellets: 1, range: 120, col: '#ff9a3c', reticle: 'ring', projectile: { speed: 24, radius: 4.5, life: 5 }, rc: { v: 0.04, h: 0.008, rec: 5, bloom: 0.0 }, snd: { sfx: 'launcher', f: [500, 70], dur: 0.3, vol: 0.3, thump: 1 } },
  arc: { name: 'Proyector de arco', short: 'Arco', type: 'beam', dmg: 3.4, head: 1.2, rate: 0.05, mag: 0, reserve: 0, reload: 1.4, spread: 0.0, adsSpread: 0, adsZoom: 1.15, pellets: 1, range: 15, col: '#7aa8ff', reticle: 'cross', heat: { perShot: 0.017, cool: 0.45, over: 1, resume: 0.45 }, rc: { v: 0.0006, h: 0.0006, rec: 10, bloom: 0.0006 }, snd: { sfx: 'arc', f: [3000, 140], dur: 0.05, vol: 0.07 } },
};
/** Patrón de deriva lateral (se repite): retroceso vertical + deriva en zigzag. */
export const RC_PAT = [0, 0.5, 0.9, 0.6, 0.1, -0.5, -0.9, -0.6, -0.2, 0.35];
export const WKEYS = Object.keys(WEAPONS);
export const START = ['rifle', 'pistol'];
export const newSlot = (k) => ({ k, a: WEAPONS[k].mag, r: WEAPONS[k].reserve, h: 0 });


/* ---------- retículas de las miras (texturas dinámicas con alfa) ---------- */
export const RETICLE_COLORS = [['Blanco', '#ffffff'], ['Cian', '#47e6ff'], ['Verde', '#5cff9d'], ['Amarillo', '#ffe14a'], ['Rojo', '#ff4b4b'], ['Magenta', '#ff5ad9']];
/** Color de retícula elegido en Ajustes (settings.reticle, hex) o null si no hay. */
export function reticleColor() {
  try { const s = Storage.get('settings', null), c = s && s.reticle; return typeof c === 'string' && /^#[0-9a-f]{6}$/i.test(c) ? c : null; } catch (e) { return null; }
}
const RT = {};
function reticleMat(scene, style, color) {
  const key = 'ret' + style + color;
  if (RT[key] && !RT[key].getScene().isDisposed) return RT[key];
  const t = new B.DynamicTexture(key, { width: 128, height: 128 }, scene, true), g = t.getContext();
  g.clearRect(0, 0, 128, 128); g.strokeStyle = color; g.fillStyle = color; g.lineCap = 'round'; g.shadowColor = color; g.shadowBlur = 8;
  if (style === 'holo') { g.lineWidth = 4; g.beginPath(); g.arc(64, 64, 38, 0, 7); g.stroke(); g.beginPath(); g.arc(64, 64, 4.5, 0, 7); g.fill(); for (const a of [0, 1.5708, 3.1416, 4.7124]) { g.beginPath(); g.moveTo(64 + Math.cos(a) * 38, 64 + Math.sin(a) * 38); g.lineTo(64 + Math.cos(a) * 50, 64 + Math.sin(a) * 50); g.stroke(); } }
  else { g.lineWidth = 3; g.beginPath(); g.arc(64, 64, 3.5, 0, 7); g.fill(); g.beginPath(); g.moveTo(64, 74); g.lineTo(54, 98); g.moveTo(64, 74); g.lineTo(74, 98); g.stroke(); }
  t.hasAlpha = true; t.update();
  const m = new B.StandardMaterial(key, scene);
  m.diffuseTexture = t; m.useAlphaFromDiffuseTexture = true; m.emissiveColor = new B.Color3(1, 1, 1); m.disableLighting = true; m.specularColor = B.Color3.Black(); m.backFaceCulling = false;
  return (RT[key] = m);
}

/* ---------- modelos ---------- */
// Devuelve un TransformNode con: muzzle, grip (pos mano derecha), fore (pos mano izquierda), magNode, magRest, magDir, charge (pos del cerrojo), sight [y,z]
export function buildWeapon(key, hex, parent, pos, tc, { forView = false } = {}) {
  const scene = parent.getScene();
  const g = new B.TransformNode('w_' + key, scene);
  g.parent = parent; g.position.copyFrom(pos);
  const dk = mat('gDark', '#22272d', { spec: 0.5, pow: 64 }), mid = mat('gMid', '#5e6873', { spec: 0.7, pow: 80 }), lt = mat('gLight', '#9aa6b2', { spec: 0.7, pow: 80 });
  const gm = mat('gEm' + key, '#000000', { em: WEAPONS[key].col, noLight: true });
  const A = (m, mt, x, y, z, rx = 0, ry = 0, rz = 0) => { m.parent = g; m.position.set(x, y, z); m.rotation.set(rx, ry, rz); m.material = mt; m.isPickable = false; return m; };
  const Bx = (w, h, d, c = 0.012, t = 1) => bev(w, h, d, c, t);
  const Cy = (dm, h, t = 10) => MB.CreateCylinder('g', { diameter: dm, height: h, tessellation: t }, scene);
  const To = (dm, th, t = 12) => MB.CreateTorus('g', { diameter: dm, thickness: th, tessellation: t }, scene);
  // tubo abierto (sin tapas): visto desde dentro no tapa la imagen
  const Tu = (dm, h, t = 14) => MB.CreateCylinder('g', { diameter: dm, height: h, tessellation: t, cap: B.Mesh.NO_CAP }, scene);
  const glass = mat('gGlass', '#8fd6ff', { em: '#6fb8dc', noLight: true, alpha: 0.1 });
  glass.backFaceCulling = false;
  const ret = reticleColor();
  // cristal + retícula: mallas aparte (alfa); solo en primera persona
  const Glass = (w, hh, x, y, z) => { if (!forView) return; const m = MB.CreatePlane('keep', { width: w, height: hh }, scene); A(m, glass, x, y, z); m.renderingGroupId = 1; };
  const Ret = (style, size, x, y, z, col) => { if (!forView) return; const m = MB.CreatePlane('keep', { size }, scene); A(m, reticleMat(scene, style, col || ret || '#ff4b4b'), x, y, z); m.renderingGroupId = 1; };
  // mira holográfica abierta: base, placas laterales finas y aro frontal; devuelve la posición del ojo [y, z]
  const Holo = (y0, zc, w = 0.06) => {
    const sl = y0 + 0.07, zf = zc + 0.05;
    A(Bx(w + 0.006, 0.014, 0.1, 0.005), dk, 0, y0 + 0.007, zc);
    for (const s of [-1, 1]) A(Bx(0.006, 0.075, 0.025, 0.002), dk, s * (w / 2 + 0.002), sl, zf - 0.01);
    A(Bx(w + 0.01, 0.008, 0.025, 0.003), mid, 0, sl + 0.041, zf - 0.01);
    Glass(w - 0.004, 0.068, 0, sl, zf); Ret('holo', 0.036, 0, sl, zf - 0.002, ret || '#ff4b4b');
    return [sl, zf - 0.3];
  };
    const gmDim = mat('gEmD' + key, '#000000', { em: C3(WEAPONS[key].col).scale(0.45).toHexString(), noLight: true });
  let optic = null;
  // cargador como nodo aparte para animarlo en la recarga
  let magNode = null;
  const Mag = (x, y, z, tilt, build) => {
    magNode = new B.TransformNode('mag', scene); magNode.parent = g; magNode.position.set(x, y, z); magNode.rotation.x = tilt;
    build((m, mt, mx = 0, my = 0, mz = 0) => { m.parent = magNode; m.position.set(mx, my, mz); m.material = mt; m.isPickable = false; return m; });
    g.magRest = new V3(x, y, z); g.magDir = new V3(0, -Math.cos(tilt), -Math.sin(tilt));
  };
  let mz = 0.56, grip = new V3(0, -0.12, -0.12), fore = new V3(0, -0.07, 0.22), charge = new V3(0, 0.1, -0.05), sight = [0.14, 0.02];
  switch (key) {
    case 'rifle':
      A(Bx(0.09, 0.12, 0.52, 0.02), dk, 0, 0, 0); A(Bx(0.1, 0.05, 0.42, 0.015), tc, 0, 0.08, -0.02); A(Cy(0.045, 0.32), mid, 0, 0.01, 0.4, Math.PI / 2);
      A(Bx(0.11, 0.1, 0.14, 0.02), dk, 0, 0, 0.24); A(Bx(0.02, 0.03, 0.1), gm, 0.058, 0, 0.24);
      Mag(0, -0.14, 0.08, 0.3, (P) => P(Bx(0.07, 0.2, 0.09, 0.015), dk));
      A(Bx(0.06, 0.15, 0.07, 0.015), dk, 0, -0.11, -0.13, -0.3); A(Bx(0.07, 0.1, 0.24, 0.02, 0.85), mid, 0, -0.01, -0.36); optic = { type: 'holo', eye: Holo(0.105, 0.02) };
      A(Cy(0.06, 0.04), dk, 0, 0.01, 0.56, Math.PI / 2); break;
    case 'pistol':
      A(Bx(0.06, 0.09, 0.3, 0.015), dk, 0, 0.02, 0.06); A(Bx(0.065, 0.04, 0.26, 0.012), tc, 0, 0.075, 0.06); A(Cy(0.03, 0.1), mid, 0, 0.03, 0.24, Math.PI / 2);
      A(Bx(0.055, 0.15, 0.08, 0.012), dk, 0, -0.09, -0.06, -0.25); A(Bx(0.015, 0.02, 0.12), gm, 0.035, 0.03, 0.06);
      for (const s of [-1, 1]) { A(Bx(0.01, 0.04, 0.02, 0.003), mid, s * 0.017, 0.11, -0.06); A(Bx(0.005, 0.005, 0.004, 0.001), gm, s * 0.017, 0.12, -0.0695); }
      A(Bx(0.044, 0.012, 0.03, 0.004), mid, 0, 0.097, -0.06); A(Bx(0.01, 0.034, 0.012, 0.003), mid, 0, 0.109, 0.17); A(Bx(0.006, 0.006, 0.004, 0.001), gm, 0, 0.1195, 0.1635);
      optic = { type: 'iron', eye: [0.126, -0.3] };
      Mag(0, -0.1, -0.06, -0.25, (P) => P(Bx(0.05, 0.13, 0.07, 0.01), mid, 0, -0.03, 0));
      mz = 0.3; grip = new V3(0, -0.1, -0.06); fore = new V3(0, -0.13, -0.02); charge = new V3(0, 0.08, 0); break;
    case 'smg':
      A(Bx(0.08, 0.12, 0.4, 0.02), dk, 0, 0, 0.02); A(Bx(0.085, 0.04, 0.3, 0.012), tc, 0, 0.08, 0); A(Cy(0.04, 0.2), mid, 0, 0.02, 0.32, Math.PI / 2); A(Cy(0.065, 0.12), dk, 0, 0.02, 0.4, Math.PI / 2);
      Mag(0, -0.2, 0.06, 0.04, (P) => P(Bx(0.05, 0.3, 0.08, 0.012), dk));
      A(Bx(0.055, 0.14, 0.07, 0.015), dk, 0, -0.1, -0.14, -0.28); A(Bx(0.06, 0.07, 0.26, 0.015, 0.7), mid, 0, 0.0, -0.3); A(Bx(0.015, 0.03, 0.18), gm, 0.043, 0.01, 0.08); optic = { type: 'holo', eye: Holo(0.095, 0.06, 0.06) };
      mz = 0.47; fore = new V3(0, -0.06, 0.2); break;
    case 'carbine':
      A(Bx(0.075, 0.11, 0.62, 0.018), dk, 0, 0, 0.06); A(Bx(0.08, 0.04, 0.5, 0.012), tc, 0, 0.075, 0.04); A(Cy(0.035, 0.5), mid, 0, 0.02, 0.5, Math.PI / 2); A(Bx(0.03, 0.05, 0.16), gm, 0.043, 0.0, 0.22);
      A(Tu(0.062, 0.26), dk, 0, 0.16, 0.04, Math.PI / 2); A(Tu(0.085, 0.07), mid, 0, 0.16, 0.18, Math.PI / 2); A(Tu(0.072, 0.045), mid, 0, 0.16, -0.095, Math.PI / 2); A(To(0.075, 0.005, 18), lt, 0, 0.16, 0.215, Math.PI / 2);
      A(Bx(0.03, 0.03, 0.03), dk, 0, 0.09, 0.0); A(Bx(0.03, 0.03, 0.03), dk, 0, 0.09, 0.11);
      Glass(0.07, 0.07, 0, 0.16, 0.2); optic = { type: 'lens', zoom: 2, eye: [0.16, -0.26] };
      Mag(0, -0.14, 0.06, 0.12, (P) => P(Bx(0.06, 0.19, 0.08, 0.013), dk));
      A(Bx(0.055, 0.15, 0.07, 0.015), dk, 0, -0.11, -0.14, -0.3); A(Bx(0.065, 0.1, 0.3, 0.02, 0.8), mid, 0, -0.015, -0.4); A(Cy(0.05, 0.05), dk, 0, 0.02, 0.77, Math.PI / 2);
      mz = 0.8; fore = new V3(0, -0.07, 0.3); break;
    case 'shotgun':
      A(Bx(0.12, 0.13, 0.5, 0.025), dk, 0, 0, 0); A(Cy(0.06, 0.46), mid, -0.032, 0.03, 0.4, Math.PI / 2); A(Cy(0.06, 0.46), mid, 0.032, 0.03, 0.4, Math.PI / 2);
      A(Bx(0.14, 0.07, 0.22, 0.02), tc, 0, -0.06, 0.3); A(Bx(0.012, 0.012, 0.2), gm, 0.066, 0.06, 0.3); A(Bx(0.07, 0.15, 0.08, 0.015), dk, 0, -0.11, -0.13, -0.3);
      A(Bx(0.09, 0.12, 0.26, 0.025, 0.8), tc, 0, -0.02, -0.36);
      A(To(0.038, 0.005, 18), mid, 0, 0.122, -0.04, Math.PI / 2); A(Bx(0.007, 0.03, 0.012, 0.002), dk, 0, 0.082, -0.04);
      A(Bx(0.01, 0.065, 0.012, 0.003), mid, 0, 0.0925, 0.62); A(Bx(0.008, 0.008, 0.004, 0.001), gm, 0, 0.1235, 0.6135); optic = { type: 'ghost', eye: [0.122, -0.2] };
      Mag(0.0, -0.08, 0.02, 0, (P) => { for (let i = 0; i < 3; i++) P(Cy(0.04, 0.09, 8), mat('gShell', '#c4472f', { spec: 0.3 }), (i - 1) * 0.04, 0, 0).rotation.x = Math.PI / 2; });
      mz = 0.64; fore = new V3(0, -0.1, 0.3); charge = new V3(0, -0.05, 0.3); break;
    case 'rail':
      A(Bx(0.08, 0.12, 0.7, 0.02), dk, 0, 0, 0.05); A(Bx(0.09, 0.05, 0.5, 0.015), tc, 0, 0.085, 0);
      for (let i = 0; i < 4; i++) A(To(0.1, 0.025), i % 2 ? gm : mid, 0, 0.02, 0.32 + i * 0.08, Math.PI / 2);
      A(Cy(0.03, 0.42), mid, 0, 0.02, 0.5, Math.PI / 2); A(Tu(0.05, 0.32), dk, 0, 0.17, 0.0, Math.PI / 2); A(Tu(0.08, 0.1), mid, 0, 0.17, 0.17, Math.PI / 2); A(Tu(0.062, 0.05), mid, 0, 0.17, -0.17, Math.PI / 2);
      for (const z of [-0.06, 0.08]) A(Bx(0.03, 0.06, 0.03, 0.006), dk, 0, 0.125, z); A(To(0.075, 0.008), gm, 0, 0.17, 0.22, Math.PI / 2); optic = { type: 'scope', zoom: 4, eye: [0.17, -0.34] };
      A(Bx(0.07, 0.15, 0.08, 0.015), dk, 0, -0.12, -0.13, -0.3); A(Bx(0.07, 0.12, 0.28, 0.02, 0.8), mid, 0, -0.02, -0.42);
      Mag(0, -0.07, 0.14, 0, (P) => P(Bx(0.07, 0.08, 0.14, 0.015), gm));
      mz = 0.72; fore = new V3(0, -0.08, 0.25); break;
    case 'launcher':
      A(Cy(0.17, 0.62, 12), dk, 0, 0.03, 0.12, Math.PI / 2); A(Cy(0.21, 0.14, 12), mid, 0, 0.03, 0.46, Math.PI / 2); A(Cy(0.14, 0.04, 12), gm, 0, 0.03, 0.54, Math.PI / 2);
      A(Bx(0.09, 0.06, 0.36, 0.015), tc, 0, 0.14, 0.1); for (const s of [-1, 1]) A(Bx(0.008, 0.12, 0.01, 0.002), mid, s * 0.026, 0.23, -0.02);
      A(Bx(0.06, 0.005, 0.008, 0.001), mid, 0, 0.2, -0.02); A(Bx(0.06, 0.005, 0.008, 0.001), mid, 0, 0.235, -0.02); A(Bx(0.06, 0.008, 0.01, 0.002), mid, 0, 0.292, -0.02);
      A(Bx(0.007, 0.13, 0.008, 0.002), mid, 0, 0.2, 0.5); A(Bx(0.006, 0.006, 0.004, 0.001), gm, 0, 0.267, 0.496); optic = { type: 'ladder', eye: [0.265, -0.42] };
      A(Bx(0.07, 0.15, 0.08, 0.015), dk, 0, -0.11, -0.1, -0.3); A(Bx(0.1, 0.11, 0.2, 0.025, 0.8), mid, 0, 0.0, -0.3); A(Bx(0.07, 0.07, 0.2, 0.015), dk, 0, -0.1, 0.22);
      for (const s of [-1, 1]) A(Bx(0.008, 0.06, 0.34, 0.003), gm, s * 0.0875, 0.03, 0.2);
      Mag(0, 0.0, 0.1, 0, (P) => P(Cy(0.14, 0.18, 10), tc, 0, 0.0, 0).rotation.x = Math.PI / 2);
      mz = 0.62; fore = new V3(0, -0.12, 0.22); charge = new V3(0, 0.03, 0.46); break;
    case 'arc':
    default:
      A(Bx(0.09, 0.13, 0.4, 0.025), dk, 0, 0, 0); A(Bx(0.1, 0.05, 0.3, 0.015), tc, 0, 0.09, 0.0);
      A(To(0.09, 0.004, 24), gm, 0, 0.17, 0.62, Math.PI / 2); A(To(0.06, 0.003, 16), lt, 0, 0.17, 0.62, Math.PI / 2); A(Bx(0.006, 0.12, 0.01, 0.002), mid, 0, 0.1, 0.62);
      for (const s of [-1, 1]) A(Bx(0.007, 0.04, 0.012, 0.002), mid, s * 0.026, 0.135, -0.1); optic = { type: 'emitter', eye: [0.17, -0.36] };
      for (let i = 0; i < 4; i++) A(To(0.14 - i * 0.012, 0.02), i % 2 ? gm : lt, 0, 0.02, 0.24 + i * 0.075, Math.PI / 2);
      for (const s of [-1, 1]) { A(Bx(0.02, 0.02, 0.34, 0.006), mid, s * 0.065, 0.045, 0.4); A(Bx(0.02, 0.02, 0.34, 0.006), mid, s * 0.065, -0.005, 0.4); A(Bx(0.025, 0.05, 0.02, 0.006), gm, s * 0.065, 0.02, 0.58); }
      A(MB.CreateSphere('g', { diameter: 0.07, segments: 6 }, scene), gmDim, 0, 0.02, 0.52);
      A(Bx(0.07, 0.15, 0.08, 0.015), dk, 0, -0.11, -0.13, -0.3); A(Bx(0.08, 0.1, 0.22, 0.02, 0.85), mid, 0, -0.015, -0.3);
      A(Cy(0.07, 0.2, 10), dk, 0, -0.1, 0.06, Math.PI / 2); A(Bx(0.02, 0.025, 0.16), gm, 0.047, 0.0, 0.12);
      Mag(0, 0.105, -0.03, 0, (P) => P(Cy(0.06, 0.05, 8), gmDim, 0, 0, 0));
      mz = 0.64; fore = new V3(0, -0.075, 0.2); break;
  }
  mergeChildren(g, false);
  if (magNode) mergeChildren(magNode, false);
  g.magNode = magNode;
  g.muzzle = new B.TransformNode('mz', scene); g.muzzle.parent = g; g.muzzle.position.set(0, 0.02, mz);
  g.optic = optic || { type: 'iron', eye: sight }; g.sight = g.optic.eye;
  g.grip = grip; g.fore = fore; g.charge = charge; g.mzLen = mz;
  return g;
}

/* ---------- iconos de HUD (siluetas dibujadas en canvas) ---------- */
export function drawIcon(g, key, w, h, color = '#fff') {
  g.clearRect(0, 0, w, h);
  g.fillStyle = color; g.strokeStyle = color; g.lineJoin = 'round'; g.lineCap = 'round';
  const u = w / 100, R = (x, y, ww, hh, r = 1) => { g.beginPath(); g.roundRect(x * u, y * u, ww * u, hh * u, r * u); g.fill(); };
  g.save(); g.translate(0, (h - w * 0.4) / 2);
  switch (key) {
    case 'rifle': R(8, 12, 56, 10, 2); R(60, 14, 30, 5, 1); R(22, 22, 12, 22, 2); R(10, 22, 10, 14, 2); R(34, 6, 18, 5, 1); R(0, 12, 12, 16, 2); break;
    case 'pistol': R(30, 8, 50, 12, 2); R(30, 18, 14, 26, 3); R(46, 20, 12, 4, 1); R(76, 10, 14, 5, 1); break;
    case 'smg': R(10, 12, 50, 12, 2); R(60, 15, 26, 5, 1); R(26, 24, 9, 32, 2); R(12, 24, 10, 16, 2); R(4, 14, 8, 10, 2); break;
    case 'carbine': R(4, 14, 62, 9, 2); R(64, 16, 32, 4, 1); R(26, 6, 24, 7, 2); R(20, 23, 10, 20, 2); R(8, 23, 9, 14, 2); break;
    case 'shotgun': R(2, 14, 36, 11, 3); R(36, 13, 58, 4, 1); R(36, 19, 58, 4, 1); R(48, 24, 22, 6, 2); R(18, 25, 8, 16, 2); break;
    case 'rail': R(6, 14, 60, 9, 2); R(64, 17, 34, 3, 1); R(24, 3, 28, 8, 3); for (let i = 0; i < 4; i++) R(60 + i * 8, 11, 3, 14, 1); R(18, 23, 9, 17, 2); break;
    case 'launcher': R(6, 6, 80, 18, 6); R(84, 3, 10, 24, 3); R(40, 24, 9, 20, 2); R(22, 22, 14, 12, 3); R(30, 0, 16, 6, 2); break;
    case 'arc': R(6, 14, 34, 12, 3); for (let i = 0; i < 4; i++) R(42 + i * 7, 8, 3, 24, 1); R(76, 8, 20, 3, 1); R(76, 24, 20, 3, 1); R(20, 26, 9, 18, 2); g.beginPath(); g.arc(88 * u, 20 * u, 4 * u, 0, 7); g.fill(); break;
    default: R(10, 14, 70, 10, 2);
  }
  g.restore();
}
const iconCache = {};
export function iconURL(key, color = '#ffffff') {
  const k = key + color;
  if (iconCache[k]) return iconCache[k];
  const c = document.createElement('canvas'); c.width = 160; c.height = 80;
  drawIcon(c.getContext('2d'), key, 160, 80, color);
  return (iconCache[k] = c.toDataURL());
}
