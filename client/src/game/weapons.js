// Armas: tabla de datos + modelos procedurales + iconos de HUD.
import { B } from '../engine/babylon.js';
import { bev, mat, mergeChildren, C3 } from '../engine/Geometry.js';
import { Storage } from '../engine/Storage.js';
import { sanitizeCfg } from './attachments.js';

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
  if (style === 'red') { g.lineWidth = 2; g.beginPath(); g.arc(64, 64, 7, 0, 7); g.fill(); }
  else if (style === 'holo') { g.lineWidth = 4; g.beginPath(); g.arc(64, 64, 38, 0, 7); g.stroke(); g.beginPath(); g.arc(64, 64, 4.5, 0, 7); g.fill(); for (const a of [0, 1.5708, 3.1416, 4.7124]) { g.beginPath(); g.moveTo(64 + Math.cos(a) * 38, 64 + Math.sin(a) * 38); g.lineTo(64 + Math.cos(a) * 50, 64 + Math.sin(a) * 50); g.stroke(); } }
  else { g.lineWidth = 3; g.beginPath(); g.arc(64, 64, 3.5, 0, 7); g.fill(); g.beginPath(); g.moveTo(64, 74); g.lineTo(54, 98); g.moveTo(64, 74); g.lineTo(74, 98); g.stroke(); }
  t.hasAlpha = true; t.update();
  const m = new B.StandardMaterial(key, scene);
  m.diffuseTexture = t; m.useAlphaFromDiffuseTexture = true; m.emissiveColor = new B.Color3(1, 1, 1); m.disableLighting = true; m.specularColor = B.Color3.Black(); m.backFaceCulling = false;
  return (RT[key] = m);
}

/* cristal de las ópticas: tinte suave + destello diagonal; sin iluminación para que se note incluso en sombra */
const GL = {};
function glassMat(scene, kind, rgb) {
  const key = 'glass' + kind;
  if (GL[key] && !GL[key].getScene().isDisposed) return GL[key];
  const t = new B.DynamicTexture(key, { width: 64, height: 64 }, scene, true), g = t.getContext(), c = rgb.join(',');
  g.clearRect(0, 0, 64, 64);
  const rd = g.createRadialGradient(32, 32, 8, 32, 32, 46); rd.addColorStop(0, `rgba(${c},0.07)`); rd.addColorStop(1, `rgba(${c},0.34)`);
  g.fillStyle = rd; g.fillRect(0, 0, 64, 64);
  const st = g.createLinearGradient(0, 64, 64, 0); st.addColorStop(0.18, 'rgba(255,255,255,0)'); st.addColorStop(0.3, 'rgba(255,255,255,0.2)'); st.addColorStop(0.4, 'rgba(255,255,255,0)'); st.addColorStop(0.55, 'rgba(255,255,255,0.08)'); st.addColorStop(0.62, 'rgba(255,255,255,0)');
  g.fillStyle = st; g.fillRect(0, 0, 64, 64);
  t.hasAlpha = true; t.update();
  const m = new B.StandardMaterial(key, scene);
  m.diffuseTexture = t; m.useAlphaFromDiffuseTexture = true; m.emissiveColor = new B.Color3(0.55, 0.55, 0.6); m.disableLighting = true; m.specularColor = B.Color3.Black(); m.backFaceCulling = false;
  m.emissiveFresnelParameters = new B.FresnelParameters({ bias: 0.55, power: 2, leftColor: B.Color3.White(), rightColor: new B.Color3(0.4, 0.5, 0.6) });
  return (GL[key] = m);
}

const PLUG = {};
function plugMat(scene) {
  if (PLUG.m && !PLUG.m.getScene().isDisposed) return PLUG.m;
  const m = new B.StandardMaterial('plug', scene); m.disableColorWrite = true; m.backFaceCulling = false; m.disableLighting = true;
  return (PLUG.m = m);
}

/* ---------- modelos ---------- */
// Devuelve un TransformNode con: muzzle, grip (pos mano derecha), fore (pos mano izquierda), magNode, magRest, magDir, charge (pos del cerrojo), optic {type, eye:[y,z]}
// opts.cfg = accesorios elegidos (ver attachments.js); sin cfg se construye la versión de fábrica.
export function buildWeapon(key, hex, parent, pos, tc, { forView = false, cfg: cfg0, glass: glassOpt = false } = {}) {
  const scene = parent.getScene();
  const cfg = sanitizeCfg(key, cfg0);
  const g = new B.TransformNode('w_' + key, scene);
  g.parent = parent; g.position.copyFrom(pos);
  const dk = mat('gDark', '#22272d', { spec: 0.5, pow: 64 }), mid = mat('gMid', '#5e6873', { spec: 0.7, pow: 80 }), lt = mat('gLight', '#9aa6b2', { spec: 0.7, pow: 80 });
  const gm = mat('gEm' + key, '#000000', { em: WEAPONS[key].col, noLight: true });
  let cur = g;
  const A = (m, mt, x, y, z, rx = 0, ry = 0, rz = 0) => { m.parent = cur; m.position.set(x, y, z); m.rotation.set(rx, ry, rz); m.material = mt; m.isPickable = false; return m; };
  const Bx = (w, h, d, c = 0.012, t = 1) => bev(w, h, d, c, t);
  const Cy = (dm, h, t = 10) => MB.CreateCylinder('g', { diameter: dm, height: h, tessellation: t }, scene);
  const To = (dm, th, t = 12) => MB.CreateTorus('g', { diameter: dm, thickness: th, tessellation: t }, scene);
  // tubo abierto (sin tapas): visto desde dentro no tapa la imagen
  const Tu = (dm, h, t = 14) => MB.CreateCylinder('g', { diameter: dm, height: h, tessellation: t, cap: B.Mesh.NO_CAP }, scene);
  const ret = reticleColor();
  // cristal + retícula: mallas aparte (alfa); solo en primera persona
  const gmDim = mat('gEmD' + key, '#000000', { em: C3(WEAPONS[key].col).scale(0.45).toHexString(), noLight: true });

  /* --- raíl picatinny: barra con dientes sobre la tapa superior --- */
  const rw = key === 'pistol' ? 0.028 : 0.034;
  const Rail = (ry, z0, z1, w = rw) => {
    const L = z1 - z0, n = Math.floor(L / 0.022);
    A(Bx(w - 0.006, 0.01, L, 0.002), dk, 0, ry - 0.007, (z0 + z1) / 2);
    for (let i = 0; i < n; i++) A(Bx(w, 0.006, 0.011, 0.001), mid, 0, ry - 0.003, z0 + 0.012 + i * ((L - 0.024) / Math.max(1, n - 1)));
  };
  /* --- materiales de óptica: negro mate con bordes claros; detalle de color de equipo (tc) --- */
  const od = mat('oDark', '#262c33', { spec: 0.2, pow: 18, em: '#14181d' }), om = mat('oMid', '#3a424b', { spec: 0.32, pow: 30, em: '#1c2229' }), ol = mat('oLite', '#66717d', { spec: 0.55, pow: 50, em: '#2a323a' });
  const Cn = (dTop, dBot, hh, t = 18, open = true) => MB.CreateCylinder('g', { diameterTop: dTop, diameterBottom: dBot, height: hh, tessellation: t, cap: open ? B.Mesh.NO_CAP : B.Mesh.CAP_ALL }, scene);
  // pieza de revolución a partir de un perfil [radio, posición axial]; se tumba sobre el eje z (rear -> front)
  const Lt = (pts, t = 26) => MB.CreateLathe('g', { shape: pts.map(([r, a]) => new V3(r, a, 0)), tessellation: t, sideOrientation: B.Mesh.DOUBLESIDE }, scene);
  // tapón de profundidad: tapa el interior del tubo (no pinta color) para que solo se vea el mundo por el ocular
  const Plug = (r, y, z) => { if (!forView) return; const m = MB.CreateDisc('keep', { radius: r, tessellation: 28 }, scene); A(m, plugMat(scene), 0, y, z); m.renderingGroupId = 1; m.alphaIndex = 0; };
  const Ax = Math.PI / 2; // giro para tumbar un cilindro sobre el eje z (+y pasa a +z)
  /* montura al raíl: placa maciza, mordazas laterales que abrazan el raíl, tornillos y palanca */
  const Mount = (ry, zc, len, w, lever = true) => {
    A(Bx(w, 0.014, len, 0.004), od, 0, ry + 0.007, zc);
    for (const z of [-0.3, 0.3]) for (const s of [-1, 1]) {
      A(Bx(0.009, 0.026, len * 0.26, 0.002), om, s * (rw / 2 + 0.0045), ry - 0.007, zc + z * len);
      A(Cy(0.011, 0.012, 8), ol, s * (rw / 2 + 0.011), ry - 0.006, zc + z * len, 0, 0, Ax);
    }
    if (lever) { A(Cy(0.014, 0.01, 10), ol, rw / 2 + 0.019, ry - 0.006, zc, 0, 0, Ax); A(Bx(0.006, 0.006, 0.026, 0.001), ol, rw / 2 + 0.026, ry - 0.006, zc); }
  };
  const GLASS_TINT = { holo: [120, 190, 255], red: [255, 200, 120], lens: [150, 205, 255] };
  const Glass = (w, hh, x, y, z, kind = 'holo', round = false) => {
    if (!forView && !glassOpt) return;
    const m = round ? MB.CreateDisc('keep', { radius: w / 2, tessellation: 28 }, scene) : MB.CreatePlane('keep', { width: w, height: hh }, scene);
    A(m, glassMat(scene, kind, GLASS_TINT[kind] || GLASS_TINT.holo), x, y, z); if (forView) m.renderingGroupId = 1;
  };
  const Ret = (style, size, x, y, z, col) => { if (!forView) return; const m = MB.CreatePlane('keep', { size }, scene); A(m, reticleMat(scene, style, col || ret || '#ff4b4b'), x, y, z); m.renderingGroupId = 1; };
  /* torreta de ajuste: cuerpo + tapa con muescas */
  const Turret = (x, y, z, rz, dm = 0.024, hh = 0.03) => {
    const dx = -Math.sin(rz), dy = Math.cos(rz), at = (k) => [x + dx * k, y + dy * k, z];
    A(Cy(dm, hh, 12), om, x, y, z, 0, 0, rz); A(Cy(dm + 0.008, 0.012, 12), ol, ...at(hh / 2 + 0.005), 0, 0, rz); A(Cy(dm + 0.011, 0.004, 12), od, ...at(hh / 2 + 0.0105), 0, 0, rz);
  };

  /* --- ópticas montadas en el raíl: cada una devuelve {type, eye:[altura, z del ojo]} ---
     ry = altura de la cara superior del raíl, zc = centro de la montura. Todas se apoyan en ry. */
  // Holográfica: caja con carcasa gruesa, techo con capucha, base maciza sobre el raíl y botones laterales. int = integrada en el cuerpo (sin raíl)
  const Holo = (ry, zc, int = false) => {
    const L = 0.115, hw = 0.037, y0 = ry + 0.024, wH = 0.05, sl = y0 + wH / 2, top = y0 + wH;
    if (int) { A(Bx(0.094, 0.026, L + 0.05, 0.01), om, 0, ry + 0.003, zc); A(Bx(0.07, 0.014, L, 0.004), od, 0, ry + 0.02, zc); }
    else { Mount(ry, zc, L, 0.07); A(Bx(0.072, 0.014, L, 0.005), od, 0, ry + 0.017, zc); }
    for (const s of [-1, 1]) {
      A(Bx(0.016, wH + 0.012, L, 0.004), od, s * (hw - 0.008), sl + 0.006, zc);                // pared lateral ancha
      A(Bx(0.003, 0.008, 0.07, 0.001), gmDim, s * (hw + 0.0005), sl - 0.012, zc - 0.005);           // tira luminosa de equipo
      A(Bx(0.008, wH + 0.012, 0.012, 0.003), om, s * (hw - 0.005), sl + 0.006, zc + L / 2 - 0.004); // marco delantero
    }
    A(Bx(2 * hw + 0.004, 0.014, L + 0.014, 0.005), od, 0, top + 0.007 + 0.004, zc + 0.005);      // techo con capucha
    A(Bx(0.03, 0.005, 0.06, 0.001), tc, 0, top + 0.0165, zc + 0.002);
    for (const s of [-1, 1]) A(Bx(0.004, wH * 0.55, 0.003, 0.001), tc, s * (hw - 0.008), sl, zc - L / 2 - 0.0015);                              // franja de equipo
    A(Bx(2 * hw - 0.016, 0.008, 0.012, 0.003), om, 0, y0 + 0.004, zc + L / 2 - 0.004);            // peana delantera
    A(Bx(0.024, 0.008, 0.03, 0.003), om, 0, y0 + 0.006, zc - 0.03);                                // emisor
    for (const dz of [-0.026, 0.002]) A(Cy(0.013, 0.01, 10), ol, hw + 0.0045, sl - 0.004, zc + dz, 0, 0, Ax);  // botones laterales
    A(Cy(0.016, 0.008, 12), om, -hw - 0.003, sl - 0.004, zc - 0.012, 0, 0, Ax);                   // rueda de brillo
    Glass(2 * hw - 0.032 + 0.004, wH, 0, sl, zc + 0.04, 'holo'); Ret('holo', 0.042, 0, sl, zc + 0.038, ret || '#ff4b4b');
    return { type: 'holo', eye: [sl, zc - 0.22] };
  };
  // Réflex: cuerpo compacto en cuña con aro grueso alrededor del cristal
  const Reflex = (ry, zc, int = false) => {
    const cy = ry + 0.062, zr = zc + 0.03;
    if (int) A(Bx(0.08, 0.026, 0.1, 0.01), om, 0, ry + 0.003, zc); else Mount(ry, zc, 0.085, 0.05);
    A(Bx(0.056, 0.036, 0.09, 0.01, 0.84), od, 0, ry + 0.021, zc - 0.002);                         // cuña inferior
    for (const s of [-1, 1]) { A(Bx(0.012, 0.05, 0.034, 0.004), od, s * 0.028, ry + 0.045, zr - 0.004); A(Bx(0.003, 0.008, 0.04, 0.001), gmDim, s * 0.0345, ry + 0.03, zc - 0.005); }
    A(To(0.058, 0.014, 24), om, 0, cy, zr, Ax);                                                   // aro grueso
    A(To(0.066, 0.004, 24), ol, 0, cy, zr + 0.005, Ax);
    A(Bx(0.05, 0.012, 0.062, 0.005), od, 0, cy + 0.036, zr - 0.02);                               // visera superior
    A(Bx(0.02, 0.004, 0.034, 0.001), tc, 0, cy + 0.043, zr - 0.02);
    A(Bx(0.034, 0.02, 0.016, 0.004), od, 0, ry + 0.045, zc - 0.036);                              // cola trasera
    A(Cy(0.012, 0.008, 10), ol, 0.0395, ry + 0.045, zr - 0.018, 0, 0, Ax);
    Glass(0.046, 0, 0, cy, zr, 'red', true); Ret('red', 0.034, 0, cy, zr - 0.002, ret || '#ff4b4b');
    return { type: 'red', eye: [cy, zr - 0.2] };
  };
  // ACOG 2x: tubo grueso con ocular ancho y campana delantera, dos anillos con abrazaderas al raíl, torretas
  const Acog = (ry, zc) => {
    const cy = ry + 0.058, R = 0.03, rim = zc - 0.145;
    Mount(ry, zc + 0.02, 0.15, 0.044);
    for (const z of [-0.045, 0.08]) A(Bx(0.04, 0.032, 0.034, 0.008), od, 0, ry + 0.027, zc + z);
    A(Lt([[0.0285, -0.145], [0.04, -0.145], [0.0435, -0.141], [0.0435, -0.118], [0.037, -0.099], [0.031, -0.09], [0.031, -0.06], [0.0375, -0.058], [0.0375, -0.034], [0.031, -0.032], [0.031, 0.065], [0.0375, 0.067], [0.0375, 0.091], [0.033, 0.093],
      [0.034, 0.1], [0.054, 0.14], [0.054, 0.186], [0.048, 0.188]]), om, 0, cy, zc, Ax);
    A(Lt([[0.0446, -0.128], [0.0446, -0.121]], 26), tc, 0, cy, zc, Ax); A(Lt([[0.0555, 0.15], [0.0555, 0.16]], 26), tc, 0, cy, zc, Ax); // anillos de color de equipo
    Turret(0, cy + R + 0.012, zc - 0.03, 0);                                                         // elevación
    Turret(R + 0.012, cy, zc - 0.03, -Ax);                                                           // deriva
    A(Bx(0.026, 0.012, 0.13, 0.004), od, 0, cy + R + 0.004, zc + 0.07); A(Bx(0.008, 0.004, 0.1, 0.001), tc, 0, cy + R + 0.0105, zc + 0.07); // asa con tira de equipo
    Plug(0.0287, cy, rim + 0.004); Glass(0.057, 0, 0, cy, rim + 0.0025, 'lens', true); Glass(0.09, 0, 0, cy, zc + 0.18, 'lens', true);
    return { type: 'lens', zoom: 2, eye: [cy, rim - 0.15], ring: { r: 0.0285, d: 0.15 }, kind: 'acog' };
  };
  // Telescopio 4x: tubo largo, ocular ancho, gran campana, tres anillos y torretas grandes
  const Scope = (ry, zc) => {
    const cy = ry + 0.068, R = 0.028, rim = zc - 0.24;
    Mount(ry, zc, 0.22, 0.046);
    for (const z of [-0.08, 0.02, 0.1]) A(Bx(0.04, 0.042, 0.036, 0.008), od, 0, ry + 0.033, zc + z);
    A(Lt([[0.031, -0.24], [0.0415, -0.24], [0.0445, -0.235], [0.0445, -0.2], [0.037, -0.175], [0.0285, -0.16], [0.0285, -0.1], [0.036, -0.098], [0.036, -0.07], [0.0285, -0.068], [0.0285, 0.0], [0.036, 0.002], [0.036, 0.04], [0.0285, 0.042], [0.0285, 0.08], [0.036, 0.082], [0.036, 0.12], [0.0285, 0.122],
      [0.0285, 0.16], [0.032, 0.17], [0.057, 0.215], [0.057, 0.3], [0.051, 0.302]], 28), om, 0, cy, zc, Ax);
    A(Lt([[0.0455, -0.225], [0.0455, -0.215]], 28), tc, 0, cy, zc, Ax); A(Lt([[0.0585, 0.27], [0.0585, 0.28]], 28), tc, 0, cy, zc, Ax);
    Turret(0, cy + R + 0.014, zc - 0.02, 0, 0.028, 0.034); Turret(R + 0.014, cy, zc - 0.02, -Ax, 0.028, 0.034);
    A(Cy(0.044, 0.02, 16), om, -R - 0.012, cy, zc + 0.02, 0, 0, Ax); A(Cy(0.05, 0.006, 16), ol, -R - 0.025, cy, zc + 0.02, 0, 0, Ax); // dial de paralaje
    Plug(0.0325, cy, rim + 0.004); Glass(0.064, 0, 0, cy, rim + 0.0025, 'lens', true); Glass(0.1, 0, 0, cy, zc + 0.3, 'lens', true);
    return { type: 'scope', zoom: 4, eye: [cy, rim - 0.4], ring: { r: 0.0315, d: 0.4 }, kind: 'scope' };
  };
  // Alza de hierro maciza: bloque trasero con muesca en U y punto delantero con alas protectoras, ambos fijados a una base
  // yr/yf = altura de la superficie donde apoyan; la línea de mira pasa por la punta del punto
  const Iron = (yr, zr, yf, zf, wr = 0.046, wf = 0.036) => {
    const hr = 0.05, sy = yr + hr - 0.006;
    A(Bx(wr, 0.012, 0.034, 0.003), om, 0, yr + 0.006, zr);                                           // base trasera
    for (const s of [-1, 1]) { A(Bx(0.015, hr, 0.026, 0.004), od, s * (wr / 2 - 0.0075), yr + hr / 2 + 0.006, zr); A(Bx(0.005, 0.006, 0.003, 0.001), gmDim, s * (wr / 2 - 0.0075), yr + hr + 0.002, zr - 0.0135); }
    A(Bx(wr - 0.012, 0.014, 0.026, 0.003), od, 0, yr + 0.019, zr);                                   // fondo de la muesca
    A(Bx(wf, 0.014, 0.04, 0.003), om, 0, yf + 0.007, zf);                                            // base delantera
    const ph = sy - yf + 0.003;                                                                      // altura del punto sobre su apoyo
    for (const s of [-1, 1]) A(Bx(0.005, ph - 0.002, 0.016, 0.002), od, s * (wf / 2 - 0.004), yf + 0.014 + (ph - 0.014) / 2, zf - 0.004); // alas protectoras
    A(Bx(0.009, ph - 0.006, 0.012, 0.002), ol, 0, yf + 0.014 + (ph - 0.02) / 2 + 0.003, zf);
    A(Bx(0.006, 0.006, 0.004, 0.001), gmDim, 0, yf + ph - 0.003, zf - 0.007);
    return { type: 'iron', eye: [sy - 0.002, zr - 0.2] };
  };

  /* --- accesorios de cañón / agarre / culata --- */
  const dz0 = { rifle: 0.12, smg: 0.1, carbine: 0.12, pistol: 0.06, shotgun: 0.1 }[key] || 0;
  const dz = cfg.barrel === 'long' ? dz0 : cfg.barrel === 'short' ? -dz0 * 0.55 : 0;
  const Brl = (d, len, z0, y) => A(Cy(d, len + dz), mid, 0, y, z0 + (len + dz) / 2, Math.PI / 2);
  const Muzzle = (zEnd, y, big = 0.05) => {
    switch (cfg.muzzle) {
      case 'supp': { const L = key === 'pistol' ? 0.17 : 0.22; A(Cy(Math.max(big, 0.052), L, 12), dk, 0, y, zEnd + L / 2 - 0.01, Math.PI / 2); A(Cy(Math.max(big, 0.052) + 0.006, 0.02, 12), mid, 0, y, zEnd + 0.01, Math.PI / 2); A(Cy(Math.max(big, 0.052) + 0.006, 0.02, 12), mid, 0, y, zEnd + L - 0.02, Math.PI / 2); return L - 0.01; }
      case 'brake': A(Cy(big + 0.012, 0.06, 10), dk, 0, y, zEnd + 0.02, Math.PI / 2); for (const dz2 of [0.008, 0.032]) A(Bx(big + 0.03, 0.012, 0.012, 0.002), mid, 0, y, zEnd + dz2); A(Bx(0.012, big + 0.03, 0.012, 0.002), mid, 0, y, zEnd + 0.02); return 0.05;
      case 'comp': A(Cy(big + 0.01, 0.05, 10), dk, 0, y, zEnd + 0.015, Math.PI / 2); A(Bx(0.022, 0.018, 0.04, 0.004), mid, 0, y + big / 2 + 0.006, zEnd + 0.02); A(Bx(0.022, 0.006, 0.02, 0.002), gm, 0, y + big / 2 + 0.016, zEnd + 0.02); return 0.04;
      default: return 0;
    }
  };
  // empuñadura bajo el guardamanos; devuelve la nueva posición de la mano izquierda (o null)
  const Grip = (hy, hz) => {
    if (cfg.grip === 'vert') { A(Bx(0.04, 0.11, 0.042, 0.01), dk, 0, hy - 0.055, hz); A(Bx(0.05, 0.022, 0.05, 0.006), mid, 0, hy - 0.012, hz); A(Bx(0.044, 0.014, 0.046, 0.004), mid, 0, hy - 0.11, hz); return new V3(0, hy - 0.06, hz); }
    if (cfg.grip === 'angled') { A(Bx(0.04, 0.1, 0.05, 0.01), dk, 0, hy - 0.04, hz + 0.025, -0.75); A(Bx(0.05, 0.02, 0.06, 0.006), mid, 0, hy - 0.008, hz + 0.01); return new V3(0, hy - 0.05, hz + 0.04); }
    return null;
  };
  const Stock = (w, h, d, c, t, mt, y, z) => {
    if (cfg.stock === 'light') { w *= 0.85; h *= 0.78; d *= 0.72; z += d * 0.17; } else if (cfg.stock === 'heavy') { w *= 1.16; h *= 1.22; d *= 1.1; z -= d * 0.04; A(Bx(w * 1.05, h * 1.1, 0.025, 0.008), dk, 0, y, z - d / 2 - 0.004); A(Bx(w * 0.6, 0.03, d * 0.6, 0.008), tc, 0, y + h / 2 + 0.012, z + d * 0.08); }
    return A(Bx(w, h, d, c, t), mt, 0, y, z);
  };
  // cargador como nodo aparte para animarlo en la recarga; sz = tamaño aproximado para ampliarlo / decorar el rápido
  let magNode = null;
  const Mag = (x, y, z, tilt, sz, build) => {
    const sc = cfg.mag === 'ext' ? 1.38 : 1, dir = new V3(0, -Math.cos(tilt), -Math.sin(tilt)), off = dir.scale((sz.h * (sc - 1)) / 2);
    magNode = new B.TransformNode('mag', scene); magNode.parent = g; magNode.position.set(x + off.x, y + off.y, z + off.z); magNode.rotation.x = tilt; magNode.scaling.y = sc;
    build((m, mt, mx = 0, my = 0, mz2 = 0) => { m.parent = magNode; m.position.set(mx, my, mz2); m.material = mt; m.isPickable = false; return m; });
    const P = (m, mt, mx, my, mz2) => { m.parent = magNode; m.position.set(mx, my, mz2); m.material = mt; m.isPickable = false; return m; };
    if (cfg.mag === 'fast') { P(Bx(sz.w + 0.012, 0.022, sz.d + 0.012, 0.004), gm, 0, -sz.h / 2 + 0.005, 0); P(Bx(sz.w + 0.004, 0.02, sz.d + 0.004, 0.004), tc, 0, sz.h * 0.28, 0); }
    if (cfg.mag === 'ext') P(Bx(sz.w + 0.01, 0.02, sz.d + 0.01, 0.004), mid, 0, -sz.h / 2 + 0.005, 0);
    g.magRest = magNode.position.clone(); g.magDir = dir;
  };
  // palanca de carga lateral (nodo aparte para animarla en la recarga)
  let boltNode = null;
  const Bolt = (x, y, z) => {
    boltNode = new B.TransformNode('bolt', scene); boltNode.parent = g; boltNode.position.set(x, y, z); const was = cur; cur = boltNode;
    A(Bx(0.026, 0.016, 0.05, 0.004), lt, 0.004, 0, 0); A(Bx(0.012, 0.012, 0.03, 0.003), dk, -0.012, 0, 0); cur = was; g.boltRest = new V3(x, y, z);
  };
  let slideNode = null;
  if (key === 'pistol') { slideNode = new B.TransformNode('slide', scene); slideNode.parent = g; }
  let mz = 0.56, grip = new V3(0, -0.12, -0.12), fore = new V3(0, -0.07, 0.22), charge = new V3(0, 0.1, -0.05), by = 0.02, mw = 0.05;
  let ry = 0.105, rz0 = -0.2, rz1 = 0.18, oz = 0.02, nativeIron = null, showRail = true, optic = null;
  // mazo de piezas por arma (cuerpo, culata, cargador); las ópticas se montan al final según cfg.optic
  switch (key) {
    case 'rifle':
      A(Bx(0.09, 0.12, 0.52, 0.02), dk, 0, 0, 0); A(Bx(0.1, 0.05, 0.42, 0.015), tc, 0, 0.08, -0.02); Brl(0.045, 0.32, 0.24, 0.01);
      A(Bx(0.11, 0.1, 0.14, 0.02), dk, 0, 0, 0.24); A(Bx(0.02, 0.03, 0.1), gm, 0.058, 0, 0.24);
      Mag(0, -0.14, 0.08, 0.3, { w: 0.07, h: 0.2, d: 0.09 }, (P) => P(Bx(0.07, 0.2, 0.09, 0.015), dk));
      A(Bx(0.06, 0.15, 0.07, 0.015), dk, 0, -0.11, -0.13, -0.3); Stock(0.07, 0.1, 0.24, 0.02, 0.85, mid, -0.01, -0.36);
      Bolt(0.062, 0.075, 0.0); A(Cy(0.06, 0.04), dk, 0, 0.01, 0.56 + dz, Math.PI / 2); mz = 0.58 + dz; by = 0.01; mw = 0.05;
      ry = 0.105; rz0 = -0.2; rz1 = 0.18; oz = 0.02; break;
    case 'pistol':
      A(Bx(0.06, 0.09, 0.3, 0.015), dk, 0, 0.02, 0.06); cur = slideNode; A(Bx(0.065, 0.04, 0.26, 0.012), tc, 0, 0.075, 0.06); cur = g; Brl(0.03, 0.1, 0.19, 0.03);
      A(Bx(0.055, 0.15, 0.08, 0.012), dk, 0, -0.09, -0.06, -0.25); A(Bx(0.015, 0.02, 0.12), gm, 0.035, 0.03, 0.06);
      nativeIron = () => Iron(0.095, -0.06, 0.095, 0.17, 0.05, 0.03);
      Mag(0, -0.1, -0.06, -0.25, { w: 0.05, h: 0.13, d: 0.07 }, (P) => P(Bx(0.05, 0.13, 0.07, 0.01), dk, 0, -0.03, 0));
      mz = 0.3 + dz; by = 0.03; mw = 0.03; ry = 0.095; rz0 = -0.02; rz1 = 0.14; oz = 0.04; showRail = cfg.optic !== 'iron';
      grip = new V3(0, -0.1, -0.06); fore = new V3(0, -0.13, -0.02); charge = new V3(0, 0.08, 0); break;
    case 'smg':
      A(Bx(0.08, 0.12, 0.4, 0.02), dk, 0, 0, 0.02); A(Bx(0.085, 0.04, 0.3, 0.012), tc, 0, 0.08, 0); Brl(0.04, 0.2, 0.22, 0.02); A(Cy(0.065, 0.12), dk, 0, 0.02, 0.4 + dz, Math.PI / 2);
      Mag(0, -0.2, 0.06, 0.04, { w: 0.05, h: 0.3, d: 0.08 }, (P) => P(Bx(0.05, 0.3, 0.08, 0.012), dk));
      A(Bx(0.055, 0.14, 0.07, 0.015), dk, 0, -0.1, -0.14, -0.28); Stock(0.06, 0.07, 0.26, 0.015, 0.7, mid, 0.0, -0.3); A(Bx(0.015, 0.03, 0.18), gm, 0.043, 0.01, 0.08); Bolt(0.05, 0.085, 0.06);
      mz = 0.47 + dz; by = 0.02; mw = 0.04; ry = 0.1; rz0 = -0.15; rz1 = 0.15; oz = 0.05; fore = new V3(0, -0.06, 0.2); break;
    case 'carbine':
      A(Bx(0.075, 0.11, 0.62, 0.018), dk, 0, 0, 0.06); A(Bx(0.08, 0.04, 0.5, 0.012), tc, 0, 0.075, 0.04); Brl(0.035, 0.5, 0.25, 0.02); A(Bx(0.03, 0.05, 0.16), gm, 0.043, 0.0, 0.22); Bolt(0.046, 0.07, 0.12);
      Mag(0, -0.14, 0.06, 0.12, { w: 0.06, h: 0.19, d: 0.08 }, (P) => P(Bx(0.06, 0.19, 0.08, 0.013), dk));
      A(Bx(0.055, 0.15, 0.07, 0.015), dk, 0, -0.11, -0.14, -0.3); Stock(0.065, 0.1, 0.3, 0.02, 0.8, mid, -0.015, -0.4); A(Cy(0.05, 0.05), dk, 0, 0.02, 0.77 + dz, Math.PI / 2);
      mz = 0.8 + dz; by = 0.02; mw = 0.035; ry = 0.095; rz0 = -0.2; rz1 = 0.3; oz = 0.04; fore = new V3(0, -0.07, 0.3); break;
    case 'shotgun':
      A(Bx(0.12, 0.13, 0.5, 0.025), dk, 0, 0, 0); A(Cy(0.06, 0.46 + dz), mid, -0.032, 0.03, 0.4 + dz / 2, Math.PI / 2); A(Cy(0.06, 0.46 + dz), mid, 0.032, 0.03, 0.4 + dz / 2, Math.PI / 2);
      A(Bx(0.14, 0.07, 0.22, 0.02), tc, 0, -0.06, 0.3); A(Bx(0.012, 0.012, 0.2), gm, 0.066, 0.06, 0.3); A(Bx(0.07, 0.15, 0.08, 0.015), dk, 0, -0.11, -0.13, -0.3);
      Stock(0.09, 0.12, 0.26, 0.025, 0.8, tc, -0.02, -0.36);
      nativeIron = () => Iron(0.065, -0.04, 0.058, 0.6 + dz, 0.06, 0.04);
      Mag(0.0, -0.08, 0.02, 0, { w: 0.12, h: 0.09, d: 0.04 }, (P) => { for (let i = 0; i < 3; i++) P(Cy(0.04, 0.09, 8), mat('gShell', '#c4472f', { spec: 0.3 }), (i - 1) * 0.04, 0, 0).rotation.x = Math.PI / 2; });
      mz = 0.64 + dz; by = 0.03; mw = 0.1; ry = 0.065; rz0 = -0.2; rz1 = 0.2; oz = 0.0; fore = new V3(0, -0.1, 0.3); charge = new V3(0, -0.05, 0.3); break;
    case 'rail':
      A(Bx(0.08, 0.12, 0.7, 0.02), dk, 0, 0, 0.05); A(Bx(0.09, 0.05, 0.5, 0.015), tc, 0, 0.085, 0);
      for (let i = 0; i < 4; i++) A(To(0.1, 0.025), i % 2 ? gm : mid, 0, 0.02, 0.32 + i * 0.08, Math.PI / 2);
      A(Cy(0.03, 0.42), mid, 0, 0.02, 0.5, Math.PI / 2); Bolt(0.052, 0.085, 0.1);
      A(Bx(0.07, 0.15, 0.08, 0.015), dk, 0, -0.12, -0.13, -0.3); Stock(0.07, 0.12, 0.28, 0.02, 0.8, mid, -0.02, -0.42);
      Mag(0, -0.07, 0.14, 0, { w: 0.07, h: 0.08, d: 0.14 }, (P) => P(Bx(0.07, 0.08, 0.14, 0.015), gm));
      mz = 0.72; by = 0.02; ry = 0.11; rz0 = -0.25; rz1 = 0.25; oz = 0.0; fore = new V3(0, -0.08, 0.25); break;
    case 'launcher':
      A(Cy(0.17, 0.62, 12), dk, 0, 0.03, 0.12, Math.PI / 2); A(Cy(0.21, 0.14, 12), mid, 0, 0.03, 0.46, Math.PI / 2); A(Cy(0.14, 0.04, 12), gm, 0, 0.03, 0.54, Math.PI / 2);
      A(Bx(0.09, 0.06, 0.36, 0.015), tc, 0, 0.14, 0.1);
      nativeIron = () => Reflex(0.17, 0.04, true); // mira réflex integrada en la carcasa superior
      A(Bx(0.07, 0.15, 0.08, 0.015), dk, 0, -0.11, -0.1, -0.3); Stock(0.1, 0.11, 0.2, 0.025, 0.8, mid, 0.0, -0.3); A(Bx(0.07, 0.07, 0.2, 0.015), dk, 0, -0.1, 0.22);
      for (const s of [-1, 1]) A(Bx(0.008, 0.06, 0.34, 0.003), gm, s * 0.0875, 0.03, 0.2);
      Mag(0, 0.0, 0.1, 0, { w: 0.14, h: 0.18, d: 0.14 }, (P) => P(Cy(0.14, 0.18, 10), tc, 0, 0.0, 0).rotation.x = Math.PI / 2);
      mz = 0.62; by = 0.03; ry = 0.17; rz0 = -0.1; rz1 = 0.28; oz = 0.04; fore = new V3(0, -0.12, 0.22); charge = new V3(0, 0.03, 0.46); break;
    case 'arc':
    default:
      A(Bx(0.09, 0.13, 0.4, 0.025), dk, 0, 0, 0); A(Bx(0.1, 0.05, 0.3, 0.015), tc, 0, 0.09, 0.0);
      A(To(0.09, 0.004, 24), gm, 0, 0.17, 0.62, Math.PI / 2); A(To(0.06, 0.003, 16), lt, 0, 0.17, 0.62, Math.PI / 2); A(Bx(0.006, 0.12, 0.01, 0.002), mid, 0, 0.1, 0.62);
      nativeIron = () => Holo(0.115, 0.0, true); // holográfica integrada en el cuerpo
      for (let i = 0; i < 4; i++) A(To(0.14 - i * 0.012, 0.02), i % 2 ? gm : lt, 0, 0.02, 0.24 + i * 0.075, Math.PI / 2);
      g.fins = [];
      for (const s of [-1, 1]) {
        const fin = new B.TransformNode('fin', scene); fin.parent = g; fin.position.set(s * 0.065, 0.02, 0.25); fin.side = s; g.fins.push(fin); cur = fin;
        A(Bx(0.02, 0.02, 0.34, 0.006), mid, 0, 0.025, 0.15); A(Bx(0.02, 0.02, 0.34, 0.006), mid, 0, -0.025, 0.15); A(Bx(0.025, 0.05, 0.02, 0.006), gm, 0, 0, 0.33); cur = g;
      }
      A(MB.CreateSphere('g', { diameter: 0.07, segments: 6 }, scene), gmDim, 0, 0.02, 0.52);
      A(Bx(0.07, 0.15, 0.08, 0.015), dk, 0, -0.11, -0.13, -0.3); Stock(0.08, 0.1, 0.22, 0.02, 0.85, mid, -0.015, -0.3);
      A(Cy(0.07, 0.2, 10), dk, 0, -0.1, 0.06, Math.PI / 2); A(Bx(0.02, 0.025, 0.16), gm, 0.047, 0.0, 0.12);
      Mag(0, 0.105, -0.03, 0, { w: 0.06, h: 0.05, d: 0.06 }, (P) => P(Cy(0.06, 0.05, 8), gmDim, 0, 0, 0));
      mz = 0.64; by = 0.02; ry = 0.115; rz0 = -0.15; rz1 = 0.15; oz = 0.0; fore = new V3(0, -0.075, 0.2); break;
  }
  // raíl superior + óptica elegida (la de fábrica de cada arma es DEFAULTS[key])
  if (slideNode) cur = slideNode;
  const oid = cfg.optic, oid0 = oid;
  if (showRail && !(oid0 === 'iron' && nativeIron && (key === 'launcher' || key === 'arc' || key === 'shotgun'))) Rail(ry, rz0, rz1, key === 'pistol' ? 0.028 : 0.034);
  if (oid === 'iron' && nativeIron) optic = nativeIron();
  else if (oid === 'iron') optic = Iron(ry, rz0 + 0.04, ry, rz1 - 0.02);
  else if (oid === 'holo') optic = Holo(ry, oz);
  else if (oid === 'red') optic = Reflex(ry, oz);
  else if (oid === 'acog') optic = Acog(ry, oz);
  else optic = Scope(ry, oz);
  cur = g;
  // piezas de cañón y empuñadura
  const mex = Muzzle(mz, by, mw);
  const gf = (() => { const hg = { rifle: [-0.06, 0.26], smg: [-0.06, 0.12], carbine: [-0.055, 0.3], shotgun: [-0.095, 0.3], rail: [-0.06, 0.3], launcher: [-0.135, 0.22], arc: [-0.135, 0.2] }[key]; return hg && Grip(hg[0], hg[1]); })();
  if (gf) fore = gf;
  mergeChildren(g, false);
  if (magNode) mergeChildren(magNode, false);
  for (const n of [boltNode, slideNode, ...(g.fins || [])]) if (n) mergeChildren(n, false);
  g.bolt = boltNode; g.slide = slideNode;
  g.magNode = magNode;
  g.muzzle = new B.TransformNode('mz', scene); g.muzzle.parent = g; g.muzzle.position.set(0, by, mz + mex);
  g.optic = optic; g.sight = g.optic.eye; g.cfg = cfg;
  g.grip = grip; g.fore = fore; g.charge = charge; g.mzLen = mz + mex;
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
