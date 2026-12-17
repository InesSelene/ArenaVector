// Armas: tabla de datos + modelos procedurales + iconos de HUD.
import { B } from '../engine/babylon.js';
import { mat, mergeChildren, C3 } from '../engine/Geometry.js';
import { weaponScratch } from '../engine/Textures.js';
import { makeKit } from './weaponKit.js';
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
  const t = new B.DynamicTexture(key, { width: 256, height: 256 }, scene, true), g = t.getContext();
  g.clearRect(0, 0, 256, 256); g.scale(2, 2); g.strokeStyle = color; g.fillStyle = color; g.lineCap = 'round'; g.shadowColor = color; g.shadowBlur = 3;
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
  g.clearRect(0, 0, 64, 64); if (kind === 'ocular') g.globalAlpha = 0.1; // lente del ocular: casi transparente para ver nítido al apuntar
  const rd = g.createRadialGradient(32, 32, 8, 32, 32, 46); rd.addColorStop(0, `rgba(${c},0.12)`); rd.addColorStop(0.7, `rgba(${c},0.38)`); rd.addColorStop(1, `rgba(${c},0.62)`);
  g.fillStyle = rd; g.fillRect(0, 0, 64, 64);
  const st = g.createLinearGradient(0, 64, 64, 0); st.addColorStop(0.12, 'rgba(255,255,255,0)'); st.addColorStop(0.28, `rgba(${c},0.75)`); st.addColorStop(0.34, 'rgba(255,255,255,0.55)'); st.addColorStop(0.42, 'rgba(255,255,255,0)'); st.addColorStop(0.55, `rgba(${c},0.3)`); st.addColorStop(0.63, 'rgba(255,255,255,0)');
  g.fillStyle = st; g.fillRect(0, 0, 64, 64);
  t.hasAlpha = true; t.update();
  const m = new B.StandardMaterial(key, scene);
  m.diffuseTexture = t; m.useAlphaFromDiffuseTexture = true; m.emissiveColor = new B.Color3(0.8, 0.8, 0.85); m.disableLighting = true; m.specularColor = B.Color3.Black(); m.backFaceCulling = false;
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
// Paleta por arma (5 materiales + ópticas): acero cepillado con mapa de arañazos, polímero mate, vacío (ranuras), acero claro (cantos y tornillos), color de equipo y emisivo del arma.
export function buildWeapon(key, hex, parent, pos, tc, { forView = false, cfg: cfg0, glass: glassOpt = false } = {}) {
  const scene = parent.getScene();
  const cfg = sanitizeCfg(key, cfg0);
  const g = new B.TransformNode('w_' + key, scene);
  g.parent = parent; g.position.copyFrom(pos);
  const K = makeKit(scene);
  const st = mat('wSteel', '#55606d', { spec: 0.28, pow: 34 }), pm = mat('wPoly', '#363e47', { spec: 0.2, pow: 16 }), dk = mat('wVoid', '#07090b', { spec: 0.05, pow: 8 }), lt = mat('wLite', '#b3bdc8', { spec: 1, pow: 150 }), an = mat('wAnod', '#23292f', { spec: 0.6, pow: 44 });
  if (!st.specularTexture) {
    const sp = weaponScratch(scene); st.specularTexture = sp; lt.specularTexture = sp; an.specularTexture = sp;
  }
  const gm = mat('gEm' + key, '#000000', { em: WEAPONS[key].col, noLight: true });
  const mr = mat('wRingM', '#a8946a', { spec: 0.95, pow: 90 }); // anillos / capuchas metálicas (segundo tono de las ópticas)
  let cur = g;
  const A = (m, mt, x = 0, y = 0, z = 0, rx = 0, ry = 0, rz = 0) => { m.parent = cur; m.position.set(x, y, z); m.rotation.set(rx, ry, rz); m.material = mt; m.isPickable = false; return m; };
  const PX = (poly, x0, x1, c, mt) => (x0 < x1 ? A(K.px(poly, x0, x1, c), mt) : A(K.px(poly, x1, x0, c), mt));
  const PZ = (poly, z0, z1, c, mt, x = 0, y = 0) => A(K.pz(poly, z0, z1, c), mt, x, y, 0);
  const Bx = (w, h, d, c = 0) => K.box(w, h, d, c);
  const Lh = (prof, seg = 12) => K.lathe(prof, seg);
  const oc = (w, h, c, cy = 0, cx = 0) => K.oct(w, h, c).map((p) => [p[0] + cx, p[1] + cy]);
  const off = (poly, dz, dy = 0) => poly.map((p) => [p[0] + dz, p[1] + dy]);
  const both = (fn) => { fn(1); fn(-1); };
  const xr = (s, a, b) => (s > 0 ? [a, b] : [-b, -a]); // intervalo x ordenado según el lado
  const D = (w, h, dir, x, y, z, mt = dk) => A(K.decal(w, h, dir), mt, x, y, z); // ranura / tira plana
  const Sx = (s, x, y, z, r = 0.0048) => A(K.screw(r, s > 0 ? '+x' : '-x'), lt, x, y, z); // tornillo
  const SL = (s, x, y, z0, n, step, w, h, mt = dk) => { for (let i = 0; i < n; i++) D(w, h, s > 0 ? '+x' : '-x', s * x, y, z0 + i * step, mt); }; // ranuras de ventilación laterales
  const Cy = (r, len, seg = 10) => Lh([[0, -len / 2], [r, -len / 2], [r, len / 2], [0, len / 2]], seg);  // cilindro sobre z
  const Cx = (r, len, mt, x, y, z, seg = 10) => A(Cy(r, len, seg), mt, x, y, z, 0, Math.PI / 2, 0);        // cilindro sobre x
  const Cv = (r, len, mt, x, y, z, seg = 10) => A(Cy(r, len, seg), mt, x, y, z, Math.PI / 2, 0, 0);        // cilindro vertical
  const Ring = (ri, ro, len, seg = 20) => Lh([[ri, -len / 2], [ro, -len / 2], [ro, len / 2], [ri, len / 2], [ri, -len / 2]], seg);
  const ret = reticleColor();

  /* --- raíl picatinny: barra con perfil en T invertida y muescas transversales --- */
  const rw = key === 'pistol' ? 0.028 : 0.034;
  const Rail = (ry, z0, z1, w = rw) => {
    const L = z1 - z0, n = Math.floor(L / 0.02), a = w / 2;
    PZ([[-a + 0.006, -0.012], [a - 0.006, -0.012], [a, -0.005], [a - 0.002, 0], [-a + 0.002, 0], [-a, -0.005]], z0, z1, 0.0012, st, 0, ry);
    for (let i = 0; i < n; i++) D(0.007, w - 0.007, '+y', 0, ry + 0.0006, z0 + 0.012 + i * ((L - 0.024) / Math.max(1, n - 1)));
  };
  /* montura al raíl: placa, mordazas laterales, tornillos y palanca de apriete */
  const Mount = (ry, zc, len, w, lever = true) => {
    A(Bx(w, 0.014, len, 0.004), an, 0, ry + 0.007, zc);
    for (const z of [-0.3, 0.3]) for (const s of [-1, 1]) {
      A(Bx(0.009, 0.026, len * 0.26, 0.002), st, s * (rw / 2 + 0.0045), ry - 0.007, zc + z * len); Sx(s, s * (rw / 2 + 0.0092), ry - 0.006, zc + z * len, 0.004);
    }
    if (lever) { // palanca de liberación rápida: leva, brazo inclinado y bola de agarre
      Cx(0.0085, 0.014, lt, rw / 2 + 0.0145, ry - 0.006, zc); A(Bx(0.006, 0.006, 0.034, 0.0015), lt, rw / 2 + 0.026, ry - 0.011, zc - 0.014, -0.55, 0, 0);
      A(K.screw(0.0062, '+x'), mr, rw / 2 + 0.0295, ry - 0.0185, zc - 0.029); }
  };
  /* --- cristal con tinte + retícula; solo en primera persona (o armero con glass) --- */
  const GLASS_TINT = { holo: [120, 190, 255], red: [255, 200, 120], lens: [150, 205, 255], ocular: [170, 210, 255], acog: [255, 150, 60], scope: [150, 90, 255] };
  const Glass = (w, hh, x, y, z, kind = 'holo', round = false) => {
    if (!forView && !glassOpt) return;
    const m = round ? MB.CreateDisc('keep', { radius: w / 2, tessellation: 28 }, scene) : MB.CreatePlane('keep', { width: w, height: hh }, scene);
    A(m, glassMat(scene, kind, GLASS_TINT[kind] || GLASS_TINT.holo), x, y, z); if (forView) m.renderingGroupId = 1;
  };
  const Ret = (style, size, x, y, z, col) => { if (!forView) return; const m = MB.CreatePlane('keep', { size }, scene); A(m, reticleMat(scene, style, col || ret || '#ff4b4b'), x, y, z); m.renderingGroupId = 1; };
  const Plug = (r, y, z) => { if (!forView) return; const m = MB.CreateDisc('keep', { radius: r, tessellation: 28 }, scene); A(m, plugMat(scene), 0, y, z); m.renderingGroupId = 1; m.alphaIndex = 0; };
  /* tapa abatible de lente: disco con bisagra, abierto hacia arriba; dir +1 = abre hacia delante, -1 hacia atrás */
  const FlipCap = (r, y, z, dir) => {
    const hinge = new B.TransformNode('cap', scene); hinge.parent = cur; hinge.position.set(0, y + r, z); hinge.rotation.x = -1.75 * dir;
    const was = cur; cur = hinge;
    A(Lh([[0, 0], [r + 0.006, 0], [r + 0.006, 0.008], [r + 0.002, 0.011], [0, 0.011]], 24), st, 0, -r, 0);
    A(Lh([[r - 0.004, 0.0105], [r + 0.0065, 0.0105], [r + 0.0065, 0.0125], [r - 0.004, 0.0125]], 24), mr, 0, -r, 0);
    Cx(0.0055, 0.03, mr, 0, 0.002, 0); for (const sx of [-0.02, 0.02]) A(Bx(0.008, 0.008, 0.012, 0.002), st, sx, 0.0, 0);
    cur = was; hinge.getChildMeshes().forEach((m) => { m.isPickable = false; });
  };
  /* torreta de ajuste con tapa estriada */
  const Turret = (x, y, z, rz, dm = 0.024, hh = 0.03) => {
    const dx = -Math.sin(rz), dy = Math.cos(rz), at = (k) => [x + dx * k, y + dy * k, z];
    const m = Lh([[0, -hh / 2], [dm / 2 + 0.002, -hh / 2], [dm / 2 + 0.002, -hh / 2 + 0.004], [dm / 2, -hh / 2 + 0.004], [dm / 2, hh / 2 - 0.002], [dm / 2 + 0.005, hh / 2 - 0.002], [dm / 2 + 0.005, hh / 2 + 0.008], [dm / 2 + 0.003, hh / 2 + 0.01], [0, hh / 2 + 0.01]], 12);
    A(m, an, x, y, z, rz === 0 ? Math.PI / 2 : 0, rz === 0 ? 0 : Math.PI / 2 * Math.sign(rz) * -1, 0);
    for (let i = 0; i < 4; i++) { const a = (i / 4) * Math.PI; const k = at(hh / 2 + 0.002); } // marcas (reservado)
    A(Cy(0.0035, 0.002, 6), lt, ...at(hh / 2 + 0.0105), rz === 0 ? Math.PI / 2 : 0, rz === 0 ? 0 : Math.PI / 2, 0);
  };

  /* --- ópticas: cada una devuelve {type, eye:[altura, z del ojo]}. ry = cara superior del raíl, zc = centro de la montura --- */
  // Holográfica: marco abierto con paredes anchas, capucha con ranuras, emisor y botones; int = integrada en el cuerpo
  const Holo = (ry, zc, int = false) => {
    const L = 0.1, hw = 0.034, y0 = ry + 0.024, wH = 0.056, sl = y0 + wH / 2, top = y0 + wH;
    if (int) { A(Bx(0.094, 0.026, L + 0.05, 0.006), st, 0, ry + 0.003, zc); A(Bx(0.07, 0.014, L, 0.004), an, 0, ry + 0.02, zc); }
    else { Mount(ry, zc, L, 0.07); A(Bx(0.072, 0.014, L, 0.005), an, 0, ry + 0.017, zc); }
    both((s) => {
      PX(off([[-0.05, -0.034], [-0.05, 0.024], [-0.04, 0.034], [0.05, 0.034], [0.05, -0.034]], zc, sl), ...xr(s, hw - 0.011, hw), 0.003, an);
      PX(off([[-0.03, -0.018], [0.034, -0.018], [0.034, -0.0135], [-0.03, -0.0135]], zc, sl), ...xr(s, hw, hw + 0.0012), 0, gm); // tira luminosa
      PX(off([[0.046, -0.034], [0.052, -0.034], [0.052, 0.034], [0.046, 0.034]], zc, sl), ...xr(s, hw - 0.013, hw + 0.002), 0.001, st); // marco delantero
      Sx(s, s * (hw + 0.0006), sl + 0.017, zc - 0.044); Sx(s, s * (hw + 0.0006), sl + 0.017, zc + 0.03);
      Cx(0.0065, 0.008, lt, s * (hw + 0.0035), sl - 0.004, zc - 0.012);
    });
    Cx(0.0065, 0.008, lt, hw + 0.0035, sl - 0.004, zc + 0.014);
    PZ(oc(2 * hw + 0.004, 0.012, 0.005, top + 0.01), zc - L / 2 - 0.002, zc + L / 2 + 0.006, 0.004, an);   // capucha
    for (let i = 0; i < 5; i++) D(0.008, 0.024, '+y', 0, top + 0.0182, zc - 0.04 + i * 0.016, dk);
    A(Bx(0.03, 0.004, 0.012, 0.001), tc, 0, top + 0.0185, zc + L / 2 + 0.006);
    A(Bx(2 * hw + 0.008, 0.004, 0.006, 0.001), mr, 0, top + 0.0135, zc - L / 2 - 0.004); both((s) => D(0.004, 0.012, s > 0 ? '+x' : '-x', s * (hw + 0.0013), sl + 0.012, zc + 0.002, gm));
    A(Bx(2 * hw - 0.016, 0.008, 0.012, 0.003), st, 0, y0 + 0.004, zc + L / 2 - 0.004);                  // peana delantera
    A(Bx(0.024, 0.008, 0.03, 0.003), st, 0, y0 + 0.006, zc - 0.03); D(0.012, 0.008, '+z', 0, y0 + 0.007, zc - 0.0145, gm); // emisor
    Glass(2 * hw - 0.022, wH, 0, sl, zc + 0.038, 'holo'); Ret('holo', 0.044, 0, sl, zc + 0.036, ret || '#ff4b4b');
    return { type: 'holo', eye: [sl, zc - 0.3] };
  };
  // Réflex: cuerpo en cuña con aro biselado alrededor del cristal, visera y luz de equipo
  const Reflex = (ry, zc, int = false) => {
    const cy = ry + 0.062, zr = zc + 0.03;
    if (int) A(Bx(0.08, 0.026, 0.1, 0.006), st, 0, ry + 0.003, zc); else Mount(ry, zc, 0.085, 0.05);
    PX(off([[-0.045, -0.018], [-0.045, 0.012], [-0.02, 0.026], [0.045, 0.026], [0.045, -0.018]], zc - 0.002, ry + 0.021), -0.026, 0.026, 0.005, an); // cuña inferior
    both((s) => { PX(off([[-0.017, -0.02], [-0.017, 0.022], [0.017, 0.022], [0.017, -0.02]], zr - 0.004, ry + 0.045), ...xr(s, 0.022, 0.034), 0.003, an); PX(off([[-0.02, -0.003], [0.02, -0.003], [0.02, 0.003], [-0.02, 0.003]], zc - 0.005, ry + 0.03), ...xr(s, 0.0345, 0.0357), 0, gm); Sx(s, s * 0.0343, ry + 0.056, zr - 0.012, 0.0035); });
    A(Ring(0.0235, 0.0345, 0.016, 24), an, 0, cy, zr);
    A(Ring(0.0235, 0.0262, 0.0185, 24), mr, 0, cy, zr);                                                 // canto metálico
    both((s) => D(0.0035, 0.01, s > 0 ? '+x' : '-x', s * 0.0358, cy, zr + 0.003, gm));
    PZ(oc(0.05, 0.012, 0.004, cy + 0.036), zr - 0.05, zr + 0.012, 0.003, an);                           // visera superior
    A(Bx(0.02, 0.003, 0.03, 0.001), tc, 0, cy + 0.0425, zr - 0.02);
    A(Bx(0.034, 0.02, 0.016, 0.004), an, 0, ry + 0.045, zc - 0.036);                                    // cola trasera
    Cx(0.006, 0.006, lt, 0.0385, ry + 0.045, zr - 0.018);
    Glass(0.046, 0, 0, cy, zr, 'red', true); Ret('red', 0.034, 0, cy, zr - 0.002, ret || '#ff4b4b');
    return { type: 'red', eye: [cy, zr - 0.26] };
  };
  // ACOG 2x: tubo escalonado con ocular ancho y campana, anillos de color de equipo, torretas, asa y fibra óptica brillante
  const Acog = (ry, zc) => {
    const cy = ry + 0.058, R = 0.03, rim = zc - 0.145;
    Mount(ry, zc + 0.02, 0.15, 0.044);
    for (const z of [-0.045, 0.08]) A(Bx(0.04, 0.032, 0.034, 0.008), an, 0, ry + 0.027, zc + z);
    A(Lh([[0.0285, -0.145], [0.04, -0.145], [0.0435, -0.141], [0.0435, -0.118], [0.037, -0.099], [0.031, -0.09], [0.031, -0.06], [0.0375, -0.058], [0.0375, -0.034], [0.031, -0.032], [0.031, 0.065], [0.0375, 0.067], [0.0375, 0.091], [0.033, 0.093],
      [0.034, 0.1], [0.054, 0.14], [0.054, 0.186], [0.048, 0.188]], 28), an, 0, cy, zc);
    A(Lh([[0.0446, -0.128], [0.0446, -0.121]], 28), tc, 0, cy, zc); A(Lh([[0.0555, 0.15], [0.0555, 0.16]], 28), tc, 0, cy, zc);
    A(Lh([[0.0386, -0.1], [0.0386, -0.095], [0.0386, -0.088]], 28), lt, 0, cy, zc);
    Turret(0, cy + R + 0.012, zc - 0.03, 0); Turret(R + 0.012, cy, zc - 0.03, -Math.PI / 2);
    A(Bx(0.026, 0.012, 0.13, 0.004), an, 0, cy + R + 0.004, zc + 0.07); A(K.tube([[0, cy + R + 0.0135, zc + 0.01], [0, cy + R + 0.0135, zc + 0.13]], 0.0032, 5), gm); // asa con fibra óptica
    A(Lh([[0.0545, 0.147], [0.0575, 0.147], [0.0575, 0.153], [0.0545, 0.153]], 28), mr, 0, cy, zc); A(Lh([[0.0437, -0.14], [0.0453, -0.14], [0.0453, -0.133], [0.0437, -0.133]], 28), mr, 0, cy, zc); // anillos metálicos
    for (let i = 0; i < 5; i++) D(0.0025, 0.007, '+y', 0, cy + R + 0.0345, zc + 0.012 + i * 0.012, gm); D(0.012, 0.0022, '+y', 0, cy + R + 0.0345, zc + 0.085, gm);               // grabados luminosos en el asa
    if (!forView) { FlipCap(0.057, cy, zc + 0.186, 1); FlipCap(0.03, cy, rim - 0.004, -1); }
    Plug(0.0287, cy, rim + 0.004); Glass(0.057, 0, 0, cy, rim + 0.0025, 'ocular', true); Glass(0.09, 0, 0, cy, zc + 0.18, 'acog', true);
    return { type: 'lens', zoom: 2, eye: [cy, rim - 0.15], ring: { r: 0.0285, d: 0.15 }, kind: 'acog' };
  };
  // Telescopio 4x: tubo largo, ocular ancho, campana con parasol, tres anillos, torretas estriadas y dial de paralaje
  const Scope = (ry, zc) => {
    const cy = ry + 0.068, R = 0.028, rim = zc - 0.24;
    Mount(ry, zc, 0.22, 0.046);
    for (const z of [-0.08, 0.02, 0.1]) A(Bx(0.04, 0.042, 0.036, 0.008), an, 0, ry + 0.033, zc + z);
    A(Lh([[0.031, -0.24], [0.0415, -0.24], [0.0445, -0.235], [0.0445, -0.2], [0.037, -0.175], [0.0285, -0.16], [0.0285, -0.1], [0.036, -0.098], [0.036, -0.07], [0.0285, -0.068], [0.0285, 0.0], [0.036, 0.002], [0.036, 0.04], [0.0285, 0.042], [0.0285, 0.08], [0.036, 0.082], [0.036, 0.12], [0.0285, 0.122],
      [0.0285, 0.16], [0.032, 0.17], [0.057, 0.215], [0.057, 0.3], [0.051, 0.302]], 30), an, 0, cy, zc);
    A(Lh([[0.0455, -0.225], [0.0455, -0.215]], 30), tc, 0, cy, zc); A(Lh([[0.0585, 0.27], [0.0585, 0.28]], 30), tc, 0, cy, zc);
    A(Lh([[0.0365, -0.0985], [0.0365, -0.0715]], 30), lt, 0, cy, zc);
    for (const z of [-0.082, 0.04, 0.1]) A(Lh([[0.0368, z], [0.0368, z + 0.002]], 30), lt, 0, cy, zc);
    Turret(0, cy + R + 0.014, zc - 0.02, 0, 0.028, 0.034); Turret(R + 0.014, cy, zc - 0.02, -Math.PI / 2, 0.028, 0.034);
    Cx(0.022, 0.02, an, -R - 0.012, cy, zc + 0.02, 16); Cx(0.025, 0.006, lt, -R - 0.025, cy, zc + 0.02, 16); // dial de paralaje
    A(Lh([[0.0585, 0.285], [0.0605, 0.285], [0.0605, 0.294], [0.0585, 0.294]], 30), mr, 0, cy, zc); A(Lh([[0.0448, -0.232], [0.0465, -0.232], [0.0465, -0.222], [0.0448, -0.222]], 30), mr, 0, cy, zc);
    for (const z of [-0.082, 0.04, 0.1]) A(Lh([[0.0368, z - 0.003], [0.0378, z - 0.003], [0.0378, z - 0.0012], [0.0368, z - 0.0012]], 30), mr, 0, cy, zc);
    for (let i = 0; i < 7; i++) D(0.0022, i % 2 ? 0.006 : 0.01, '+y', 0, cy + R + 0.0415, zc - 0.015 + (i - 3) * 0.006, gm);                                                           // marcas de torreta luminosas
    for (let i = 0; i < 5; i++) D(0.0022, 0.009, '+x', R + 0.0415, cy, zc - 0.02 + (i - 2) * 0.006, gm);
    if (!forView) { FlipCap(0.0605, cy, zc + 0.3, 1); FlipCap(0.038, cy, rim - 0.004, -1); }
    Plug(0.0325, cy, rim + 0.004); Glass(0.064, 0, 0, cy, rim + 0.0025, 'ocular', true); Glass(0.1, 0, 0, cy, zc + 0.3, 'scope', true);
    return { type: 'scope', zoom: 4, eye: [cy, rim - 0.4], ring: { r: 0.0315, d: 0.4 }, kind: 'scope' };
  };
  // Alza de hierro: bloque trasero con muesca en U y punto delantero protegido por alas, ambos sobre una base. La línea de mira pasa por la punta del punto.
  const Iron = (yr, zr, yf, zf, wr = 0.04, wf = 0.032, hr = 0.042) => {
    const sy = yr + hr - 0.006;
    A(Bx(wr, 0.012, 0.034, 0.003), st, 0, yr + 0.006, zr);                                              // base trasera
    both((s) => { PX(off([[-0.011, 0], [-0.011, hr - 0.004], [-0.008, hr], [0.008, hr], [0.011, hr - 0.004], [0.011, 0]], zr, yr + 0.006), ...xr(s, wr / 2 - 0.0115, wr / 2), 0.0025, an); D(0.008, 0.005, s > 0 ? '+x' : '-x', s * (wr / 2 + 0.0006), yr + hr - 0.004, zr, gm); Sx(s, s * (wr / 2 + 0.0006), yr + 0.014, zr, 0.0032); });
    A(Bx(wr - 0.02, 0.014, 0.022, 0.003), an, 0, yr + 0.019, zr);                                         // fondo de la muesca
    A(Bx(wf, 0.014, 0.04, 0.003), st, 0, yf + 0.007, zf);                                               // base delantera
    const ph = sy - yf;
    both((s) => PX(off([[-0.012, 0], [-0.012, ph - 0.004], [-0.008, ph + 0.004], [0.008, ph + 0.004], [0.008, 0]], zf - 0.004, yf + 0.014), ...xr(s, wf / 2 - 0.006, wf / 2), 0.0015, an)); // alas protectoras
    A(Bx(0.007, ph - 0.002, 0.012, 0.0015), lt, 0, yf + 0.014 + (ph - 0.014) / 2, zf);                  // punto
    D(0.005, 0.005, '-z', 0, yf + ph - 0.003, zf - 0.0062, gm);
    return { type: 'iron', eye: [sy, zr - 0.2] };
  };

  /* --- accesorios de cañón / agarre / culata --- */
  const dz0 = { rifle: 0.12, smg: 0.1, carbine: 0.12, pistol: 0.06, shotgun: 0.1 }[key] || 0;
  const dz = cfg.barrel === 'long' ? dz0 : cfg.barrel === 'short' ? -dz0 * 0.55 : 0;
  const Muzzle = (zEnd, y, big = 0.05) => {
    const R = Math.max(big, 0.052);
    switch (cfg.muzzle) {
      case 'supp': { const L = key === 'pistol' ? 0.17 : 0.22, r = R / 2 + 0.004;
        A(Lh([[0, 0], [r - 0.004, 0], [r, 0.006], [r, 0.02], [r - 0.002, 0.02], [r - 0.002, 0.03], [r, 0.03], [r, 0.07], [r - 0.002, 0.07], [r - 0.002, 0.08], [r, 0.08], [r, 0.12], [r - 0.002, 0.12], [r - 0.002, 0.13], [r, 0.13], [r, L - 0.026], [r + 0.004, L - 0.026], [r + 0.004, L - 0.012], [r - 0.002, L - 0.01], [r - 0.002, L - 0.004], [0, L - 0.004]].map(([a, b]) => [a, b + zEnd - 0.01]), 14), st, 0, y, 0);
        A(Lh([[R / 2 + 0.0075, zEnd + 0.012], [R / 2 + 0.0075, zEnd + 0.02]], 14), tc, 0, y, 0); D(0.001, 0.001, '+z', 0, y, zEnd + L); return L - 0.01; }
      case 'brake': {
        A(Lh([[0, zEnd], [big / 2 + 0.008, zEnd], [big / 2 + 0.008, zEnd + 0.012], [big / 2 + 0.004, zEnd + 0.012], [big / 2 + 0.004, zEnd + 0.02], [big / 2 + 0.008, zEnd + 0.02], [big / 2 + 0.008, zEnd + 0.034], [big / 2 + 0.004, zEnd + 0.034], [big / 2 + 0.004, zEnd + 0.042], [big / 2 + 0.008, zEnd + 0.042], [big / 2 + 0.008, zEnd + 0.056], [big / 2 - 0.004, zEnd + 0.056], [0, zEnd + 0.056]], 12), st, 0, y, 0);
        for (const s of [-1, 1]) for (const zz of [0.016, 0.038]) D(0.008, 0.016, s > 0 ? '+x' : '-x', s * (big / 2 + 0.0085), y, zEnd + zz);
        return 0.05; }
      case 'comp':
        A(Lh([[0, zEnd], [big / 2 + 0.006, zEnd], [big / 2 + 0.006, zEnd + 0.044], [big / 2 - 0.002, zEnd + 0.05], [0, zEnd + 0.05]], 12), an, 0, y, 0);
        A(Bx(0.024, 0.012, 0.038, 0.003), st, 0, y + big / 2 + 0.008, zEnd + 0.022); for (let i = 0; i < 3; i++) D(0.006, 0.016, '+y', 0, y + big / 2 + 0.0145, zEnd + 0.01 + i * 0.012, gm);
        return 0.04;
      default: return 0;
    }
  };
  // empuñadura bajo el guardamanos; devuelve la nueva posición de la mano izquierda (o null)
  const Grip = (hy, hz) => {
    if (cfg.grip === 'vert') {
      PX([[hz - 0.026, hy - 0.004], [hz + 0.026, hy - 0.004], [hz + 0.02, hy - 0.11], [hz - 0.02, hy - 0.11]], -0.02, 0.02, 0.005, pm); A(Bx(0.05, 0.016, 0.056, 0.005), st, 0, hy - 0.01, hz);
      A(Bx(0.044, 0.012, 0.044, 0.004), tc, 0, hy - 0.11, hz); for (let i = 0; i < 4; i++) both((s) => D(0.034, 0.006, s > 0 ? '+x' : '-x', s * 0.0205, hy - 0.03 - i * 0.02, hz)); return new V3(0, hy - 0.06, hz); }
    if (cfg.grip === 'angled') {
      PX([[hz - 0.01, hy - 0.004], [hz + 0.05, hy - 0.004], [hz + 0.1, hy - 0.07], [hz + 0.06, hy - 0.085]], -0.02, 0.02, 0.005, pm); A(Bx(0.05, 0.016, 0.06, 0.005), st, 0, hy - 0.01, hz + 0.02);
      for (let i = 0; i < 3; i++) both((s) => D(0.02, 0.006, s > 0 ? '+x' : '-x', s * 0.0205, hy - 0.03 - i * 0.012, hz + 0.04 + i * 0.016)); return new V3(0, hy - 0.05, hz + 0.045); }
    return null;
  };
  // culata: perfil [z,y]; light/heavy deforman el perfil respecto al punto de unión (z máxima)
  const StockP = (poly, w, mt, padPoly) => {
    const zf = Math.max(...poly.map((p) => p[0])); let sz = 1, sy = 1;
    if (cfg.stock === 'light') { sz = 0.72; sy = 0.8; w *= 0.85; } else if (cfg.stock === 'heavy') { sz = 1.1; sy = 1.2; w *= 1.16; }
    const T = (pl) => pl.map(([z, y]) => [zf + (z - zf) * sz, y * sy]);
    PX(T(poly), -w / 2, w / 2, 0.004, mt);
    if (padPoly) { PX(T(padPoly), -w / 2 - 0.002, w / 2 + 0.002, 0.003, dk); for (let i = 0; i < 4; i++) both((s) => { const p = T(padPoly); const zc2 = (p[0][0] + p[2][0]) / 2; D(0.006, 0.06 * sy, s > 0 ? '+x' : '-x', s * (w / 2 + 0.0026), (p[0][1] + p[2][1]) / 2, zc2 + (i - 1.5) * 0.0085 * 0 + 0.0); }); }
    if (cfg.stock === 'heavy') { const p = T(poly), y1 = Math.max(...p.map((q) => q[1])); A(Bx(w * 0.6, 0.012, (zf - Math.min(...p.map((q) => q[0]))) * 0.5, 0.004), tc, 0, y1 + 0.004, zf - 0.07); }
  };
  // cargador como nodo aparte para animarlo en la recarga; sz = tamaño aproximado para ampliarlo / decorar el rápido
  let magNode = null;
  const Mag = (x, y, z, tilt, sz, build) => {
    const box = !!sz.box && cfg.mag !== 'std', sc = cfg.mag === 'ext' ? (box ? 1.45 : 1.38) : 1, dir = new V3(0, -Math.cos(tilt), -Math.sin(tilt)), off2 = dir.scale((sz.h * (sc - 1)) / 2);
    magNode = new B.TransformNode('mag', scene); magNode.parent = g; magNode.position.set(x + off2.x, y + off2.y, z + off2.z); magNode.rotation.x = tilt; g.magScale = box ? 1 : sc;
    const was = cur; cur = magNode;
    if (box && cfg.mag === 'ext') MagExt(sz.w, sz.h * sc, sz.d); else if (box && cfg.mag === 'fast') MagFast(sz.w, sz.h, sz.d); else build();
    cur = was;
    const P = (m, mt, mx, my, mz2) => { m.parent = magNode; m.position.set(mx, my, mz2); m.material = mt; m.isPickable = false; return m; };
    if (!box && cfg.mag === 'fast') { P(Bx(sz.w + 0.012, 0.022, sz.d + 0.012, 0.004), gm, 0, -sz.h / 2 + 0.005, 0); P(Bx(sz.w + 0.004, 0.02, sz.d + 0.004, 0.004), tc, 0, sz.h * 0.28, 0); }
    if (!box && cfg.mag === 'ext') P(Bx(sz.w + 0.03, 0.03, sz.d + 0.03, 0.006), tc, 0, -sz.h / 2 + 0.006, 0);
    g.magRest = magNode.position.clone(); g.magDir = dir;
  };
  // cargador estándar de cajón: cuerpo de polímero con labio de acero, nervios, ventana de munición brillante y placa de base de equipo
  const MagBox = (w, h, d, win = true, oz = 0) => {
    PX([[-d / 2 + 0.004 + oz, -h / 2], [-d / 2 - 0.002 + oz, h / 2], [d / 2 + 0.002 + oz, h / 2], [d / 2 - 0.004 + oz, -h / 2]], -w / 2, w / 2, 0.004, pm);
    A(Bx(w + 0.004, 0.012, d + 0.006, 0.003), st, 0, h / 2 - 0.004, oz);
    A(Bx(w + 0.006, 0.016, d + 0.004, 0.004), tc, 0, -h / 2 + 0.004, oz);
    both((s) => { for (let i = 0; i < 4; i++) D(d * 0.62, 0.007, s > 0 ? '+x' : '-x', s * (w / 2 + 0.0006), -h / 2 + 0.03 + i * 0.016, oz); if (win) D(d * 0.34, h * 0.45, s > 0 ? '+x' : '-x', s * (w / 2 + 0.0008), h * 0.12, oz, gm); });
    D(w * 0.6, d * 0.7, '-y', 0, -h / 2 - 0.0016, oz, gm);
  };
  // cargador AMPLIADO: más largo, curvado hacia delante y con base ensanchada (escalón + placa) para distinguirlo a simple vista
  const MagExt = (w, h, d) => {
    const N = 6, cv = d * 1.5, zc = (t) => cv * t * t, dd = (t) => (d / 2) * (1 + 0.16 * t), yy = (t) => h / 2 - t * h;
    const back = [], front = [];
    for (let i = N; i >= 0; i--) { const t = i / N; back.push([zc(t) - dd(t), yy(t)]); }
    for (let i = 0; i <= N; i++) { const t = i / N; front.push([zc(t) + dd(t), yy(t)]); }
    PX(back.concat(front), -w / 2, w / 2, 0.004, pm);
    A(Bx(w + 0.004, 0.012, d + 0.006, 0.003), st, 0, h / 2 - 0.004, 0);
    const zb = zc(1), bw = d * 1.16;
    A(Bx(w + 0.03, 0.026, bw + 0.05, 0.006), tc, 0, -h / 2 + 0.002, zb);           // base ensanchada
    A(Bx(w + 0.014, 0.012, bw + 0.02, 0.003), st, 0, -h / 2 + 0.02, zb);            // escalón
    A(Bx(w + 0.008, 0.016, d * 1.1, 0.004), tc, 0, h * 0.34, zc(0.34));             // banda de color
    both((s) => { for (let i = 0; i < 6; i++) { const t = 0.4 + i * 0.09; D(dd(t) * 1.2, 0.007, s > 0 ? '+x' : '-x', s * (w / 2 + 0.0006), yy(t), zc(t)); } D(d * 0.3, h * 0.3, s > 0 ? '+x' : '-x', s * (w / 2 + 0.0008), h * 0.2, zc(0.3), gm); });
    D(w * 0.7, bw * 0.8, '-y', 0, -h / 2 - 0.0125, zb, gm);
  };
  // cargador RÁPIDO: dos cargadores unidos por una abrazadera (estilo "jungle") + lengüeta de tirón; la pistola lleva embudo y lengüeta
  const MagFast = (w, h, d) => {
    if (key === 'pistol') {
      MagBox(w, h, d, false); A(Bx(w + 0.022, 0.02, d + 0.026, 0.004), tc, 0, -h / 2 + 0.002, 0); A(Bx(w * 0.5, 0.05, 0.008, 0.003), lt, 0, -h / 2 - 0.02, -d / 2 - 0.004); return;
    }
    MagBox(w, h, d, true);
    const oz = d + 0.012; MagBox(w, h, d, false, oz);
    A(Bx(w + 0.012, h * 0.2, 2 * d + 0.03, 0.004), tc, 0, h * 0.18, oz / 2);          // abrazadera
    A(Bx(w + 0.01, 0.014, 2 * d + 0.02, 0.003), st, 0, -h * 0.2, oz / 2);
    A(Bx(w * 0.5, 0.045, 0.01, 0.003), lt, 0, -h / 2 - 0.02, -d / 2 - 0.006);          // lengüeta
    A(Bx(w * 0.5, 0.045, 0.01, 0.003), lt, 0, -h / 2 - 0.02, oz + d / 2 + 0.006);
  };
  // palanca de carga lateral (nodo aparte para animarla en la recarga)
  let boltNode = null;
  const Bolt = (x, y, z) => {
    boltNode = new B.TransformNode('bolt', scene); boltNode.parent = g; boltNode.position.set(x, y, z); const was = cur; cur = boltNode;
    PX([[-0.025, -0.008], [-0.025, 0.008], [0.025, 0.008], [0.03, 0], [0.025, -0.008]], 0, 0.014, 0.002, lt); PX([[-0.012, -0.006], [-0.012, 0.006], [0.01, 0.006], [0.01, -0.006]], -0.012, 0, 0.002, dk);
    for (let i = 0; i < 3; i++) D(0.003, 0.012, '+x', 0.0142, 0, -0.016 + i * 0.01, dk); cur = was; g.boltRest = new V3(x, y, z);
  };
  let slideNode = null;
  if (key === 'pistol') { slideNode = new B.TransformNode('slide', scene); slideNode.parent = g; }
  let mz = 0.56, grip = new V3(0, -0.12, -0.12), fore = new V3(0, -0.07, 0.22), charge = new V3(0, 0.1, -0.05), by = 0.02, mw = 0.05;
  let ry = 0.105, rz0 = -0.2, rz1 = 0.18, oz = 0.02, nativeIron = null, showRail = true, optic = null;
  // guardamonte + gatillo (perfil lateral [z,y]); z0 = parte trasera del guardamonte, y0 = su arranque en el cuerpo
  const Guard = (z0, y0, len, dep) => {
    PX([[z0, y0], [z0 + 0.007, y0 - dep * 0.8], [z0 + len * 0.3, y0 - dep], [z0 + len * 0.9, y0 - dep * 0.9], [z0 + len, y0], [z0 + len - 0.008, y0], [z0 + len * 0.88, y0 - dep * 0.78], [z0 + len * 0.3, y0 - dep * 0.8], [z0 + 0.016, y0 - dep * 0.62], [z0 + 0.012, y0]], -0.006, 0.006, 0.0015, st);
    PX([[z0 + len * 0.42, y0], [z0 + len * 0.48, y0 - dep * 0.62], [z0 + len * 0.55, y0 - dep * 0.62], [z0 + len * 0.55, y0]], -0.004, 0.004, 0.001, lt);
  };
  // mazo de piezas por arma; las ópticas se montan al final según cfg.optic
  switch (key) {
    case 'rifle': {
      const zE = 0.58 + dz;
      PX([[-0.27, -0.052], [-0.27, 0.042], [-0.215, 0.093], [0.19, 0.093], [0.24, 0.07], [0.27, 0.07], [0.27, -0.02], [0.225, -0.06], [0.13, -0.06], [0.1, -0.072], [-0.03, -0.072], [-0.075, -0.052]], -0.036, 0.036, 0.004, st);   // receptor
      both((s) => {
        PX([[-0.2, -0.03], [-0.2, 0.052], [-0.14, 0.084], [0.07, 0.084], [0.13, 0.05], [0.13, -0.03]], ...xr(s, 0.036, 0.0405), 0.0012, tc);           // panel de equipo
        SL(s, 0.0412, 0.028, -0.17, 4, 0.03, 0.012, 0.05); PX([[0.14, -0.035], [0.225, -0.035], [0.235, -0.015], [0.225, 0.0], [0.14, 0.0]], ...xr(s, 0.036, 0.0388), 0.0008, gm);
        for (const [z, y] of [[-0.185, 0.04], [-0.185, -0.018], [0.1, 0.062], [0.1, -0.018]]) Sx(s, s * 0.0412, y, z);
      });
      D(0.05, 0.026, '+x', 0.0373, 0.046, 0.205);
      PZ(oc(0.088, 0.088, 0.018, 0.01), 0.15, 0.31, 0.005, pm); PZ(oc(0.074, 0.074, 0.016, 0.01), 0.31, 0.43, 0.004, pm); PZ(oc(0.094, 0.094, 0.02, 0.01), 0.303, 0.318, 0.002, tc);
      both((s) => { SL(s, 0.0445, 0.01, 0.17, 5, 0.028, 0.016, 0.044); SL(s, 0.0375, 0.01, 0.335, 3, 0.03, 0.018, 0.04); });
      for (let i = 0; i < 4; i++) D(0.016, 0.044, '-y', 0, -0.0345, 0.17 + i * 0.03); for (let i = 0; i < 4; i++) D(0.014, 0.036, '+y', 0, 0.0475, 0.335 + i * 0.022);
      PX([[0.3, 0.052], [0.31, 0.078], [0.34, 0.078], [0.36, 0.052]], -0.011, 0.011, 0.002, tc);
      A(Lh([[0, 0.42], [0.017, 0.42], [0.017, zE - 0.04], [0, zE - 0.04]], 8), st, 0, 0.01, 0);                 // alma del cañón
      A(Lh([[0.021, zE - 0.125], [0.031, zE - 0.125], [0.031, zE - 0.112], [0.021, zE - 0.112], [0.021, zE - 0.1], [0.031, zE - 0.1], [0.031, zE - 0.087], [0.021, zE - 0.087], [0.021, zE - 0.075], [0.031, zE - 0.075], [0.031, zE - 0.062], [0.021, zE - 0.062]], 10), gm, 0, 0.01, 0); // bobina emisora
      A(Lh([[0, zE - 0.052], [0.024, zE - 0.052], [0.03, zE - 0.046], [0.03, zE - 0.01], [0.024, zE], [0.012, zE], [0.012, zE - 0.008]], 12), st, 0, 0.01, 0); A(Lh([[0.0125, zE + 0.0004], [0, zE + 0.0004]], 10), dk, 0, 0.01, 0);
      A(Lh([[0.026, zE - 0.028], [0.0315, zE - 0.028], [0.0315, zE - 0.022], [0.026, zE - 0.022]], 12), tc, 0, 0.01, 0);
      PZ(oc(0.082, 0.06, 0.01, -0.082), 0.035, 0.135, 0.004, st);                                               // pozo del cargador
      Mag(0, -0.14, 0.08, 0.3, { w: 0.07, h: 0.2, d: 0.09, box: 1 }, () => MagBox(0.066, 0.2, 0.09));
      Guard(-0.085, -0.066, 0.13, 0.06);
      PX([[-0.178, -0.06], [-0.094, -0.06], [-0.1, -0.11], [-0.118, -0.2], [-0.185, -0.205], [-0.185, -0.13]], -0.026, 0.026, 0.005, pm);   // empuñadura
      both((s) => { for (let i = 0; i < 5; i++) D(0.03, 0.005, s > 0 ? '+x' : '-x', s * 0.0266, -0.092 - i * 0.02, -0.142 - i * 0.0035); }); PX([[-0.185, -0.2], [-0.12, -0.2], [-0.118, -0.212], [-0.186, -0.212]], -0.028, 0.028, 0.003, tc);
      StockP([[-0.27, -0.045], [-0.27, 0.04], [-0.33, 0.045], [-0.4, 0.064], [-0.452, 0.062], [-0.462, -0.076], [-0.42, -0.096], [-0.34, -0.03]], 0.048, pm, [[-0.452, 0.066], [-0.468, 0.062], [-0.478, -0.074], [-0.462, -0.08]]);
      A(K.tube([[0.03, -0.085, 0.06], [0.05, -0.06, 0.1], [0.052, -0.02, 0.16], [0.047, 0.0, 0.2]], 0.0042, 5), dk);   // cable de alimentación
      Bolt(0.0405, 0.06, 0.0); mz = zE; by = 0.01; mw = 0.05; ry = 0.105; rz0 = -0.2; rz1 = 0.18; oz = 0.02; break; }
    case 'pistol':
      PX([[-0.1, 0.034], [0.2, 0.034], [0.2, -0.016], [0.17, -0.026], [0.11, -0.03], [0.08, -0.045], [-0.02, -0.045], [-0.1, -0.03]], -0.022, 0.022, 0.004, pm);       // armazón
      PX([[-0.03, -0.02], [0.2, -0.02], [0.2, -0.0], [0.17, 0.0], [-0.03, 0.0]], -0.0235, 0.0235, 0.002, st);       // carril inferior
      PX([[-0.1, -0.03], [0.0, -0.03], [-0.025, -0.1], [-0.05, -0.17], [-0.115, -0.17], [-0.12, -0.1]], -0.021, 0.021, 0.004, pm);               // empuñadura
      both((s) => { for (let i = 0; i < 5; i++) D(0.026, 0.005, s > 0 ? '+x' : '-x', s * 0.0216, -0.05 - i * 0.02, -0.065 - i * 0.012); Sx(s, s * 0.0216, -0.04, -0.06, 0.0045); });
      PX([[-0.115, -0.17], [-0.05, -0.17], [-0.048, -0.18], [-0.117, -0.18]], -0.024, 0.024, 0.003, tc);
      Guard(0.0, -0.045, 0.12, 0.046);
      A(Lh([[0, 0.1], [0.0125, 0.1], [0.0125, 0.3 + dz - 0.012], [0.0105, 0.3 + dz], [0, 0.3 + dz]], 10), st, 0, 0.03, 0); A(Lh([[0.0075, 0.3 + dz + 0.0004], [0, 0.3 + dz + 0.0004]], 8), dk, 0, 0.03, 0);
      A(Lh([[0.0175, 0.2 + dz * 0.0], [0.0175, 0.23]].map(([r, z]) => [r, z]), 10), st, 0, 0.03, 0);
      PX([[0.12, -0.03], [0.17, -0.03], [0.17, -0.036], [0.12, -0.036]], -0.015, 0.015, 0.001, gm);
      cur = slideNode;                                                                                          // corredera: perfil escalonado con ventana y estrías
      PX([[-0.085, 0.036], [-0.085, 0.096], [-0.07, 0.108], [0.02, 0.108], [0.1, 0.104], [0.19, 0.094], [0.23 + dz, 0.07], [0.23 + dz, 0.036]], -0.0295, 0.0295, 0.004, an);
      A(Bx(0.02, 0.003, 0.1, 0.001), tc, 0, 0.1085, 0.04);
      PX([[-0.0, 0.1], [0.08, 0.1], [0.1, 0.092], [0.0, 0.092]], 0.0296, 0.0303, 0, dk); PX([[0.0, 0.1], [0.08, 0.1], [0.1, 0.092], [0.0, 0.092]], -0.0303, -0.0296, 0, dk);
      both((s) => { for (let i = 0; i < 6; i++) D(0.0035, 0.052, s > 0 ? '+x' : '-x', s * 0.0297, 0.066, -0.075 + i * 0.0065, dk); for (let i = 0; i < 4; i++) D(0.012, 0.007, s > 0 ? '+x' : '-x', s * 0.0297, 0.052 + i * 0.012, 0.15 + dz * 0.5, dk); D(0.12, 0.007, s > 0 ? '+x' : '-x', s * 0.0297, 0.04, 0.07, gm); });
      D(0.05, 0.026, '+x', 0.0297, 0.083, 0.07, dk);
      cur = g; Mag(0, -0.1, -0.06, 0.15, { w: 0.05, h: 0.13, d: 0.07, box: 1 }, () => { MagBox(0.04, 0.13, 0.066, false); });
      nativeIron = () => Iron(0.106, -0.06, 0.09, 0.19 + dz, 0.038, 0.028, 0.032);
      mz = 0.3 + dz; by = 0.03; mw = 0.03; ry = 0.108; rz0 = -0.02; rz1 = 0.14; oz = 0.04; showRail = cfg.optic !== 'iron';
      grip = new V3(0, -0.1, -0.06); fore = new V3(0, -0.13, -0.02); charge = new V3(0, 0.08, 0); break;
    case 'smg': {
      const zE = 0.47 + dz;
      PX([[-0.2, -0.052], [-0.2, 0.04], [-0.15, 0.088], [0.13, 0.088], [0.17, 0.075], [0.21, 0.075], [0.21, -0.02], [0.17, -0.056], [0.1, -0.06], [-0.02, -0.06], [-0.05, -0.045]], -0.034, 0.034, 0.004, st);
      both((s) => { PX([[-0.17, -0.028], [-0.17, 0.05], [-0.13, 0.074], [0.04, 0.074], [0.1, 0.05], [0.1, -0.028]], ...xr(s, 0.034, 0.0385), 0.0012, tc); SL(s, 0.039, 0.02, -0.14, 5, 0.022, 0.009, 0.044); PX([[0.12, -0.03], [0.2, -0.03], [0.2, 0.0], [0.12, 0.0]], ...xr(s, 0.034, 0.0372), 0.0006, gm); for (const [z, y] of [[-0.15, 0.058], [0.06, 0.058], [-0.15, -0.012], [0.06, -0.012]]) Sx(s, s * 0.039, y, z); });
      A(Lh([[0, 0.17], [0.042, 0.17], [0.042, 0.19], [0.038, 0.19], [0.038, zE - 0.07], [0.034, zE - 0.07], [0.034, zE - 0.04], [0.02, zE - 0.03], [0.02, zE - 0.02], [0, zE - 0.02]], 14), st, 0, 0.02, 0);   // tubo-envoltura con ventilación
      for (let r = 0; r < 4; r++) for (let c = 0; c < 6; c++) { const a = r * 0.82 - 1.2 + (c % 2) * 0; D(0.014, 0.01, '+y', 0, 0.02 + Math.cos(a) * 0.0392, 0.205 + c * 0.03).rotation.z = 0; }
      for (const s of [-1, 1]) for (let c = 0; c < 6; c++) D(0.014, 0.012, s > 0 ? '+x' : '-x', s * 0.0392, 0.02, 0.205 + c * 0.03);
      A(Lh([[0.0345, zE - 0.062], [0.0345, zE - 0.05], [0.0285, zE - 0.05], [0.0285, zE - 0.038]], 14), gm, 0, 0.02, 0); A(Lh([[0.022, zE - 0.02], [0.026, zE - 0.016], [0.026, zE], [0.012, zE], [0.012, zE - 0.006]], 12), lt, 0, 0.02, 0); A(Lh([[0.0125, zE + 0.0004], [0, zE + 0.0004]], 8), dk, 0, 0.02, 0);
      Mag(0, -0.2, 0.06, 0.04, { w: 0.05, h: 0.3, d: 0.08, box: 1 }, () => MagBox(0.05, 0.3, 0.08));
      Guard(-0.075, -0.056, 0.12, 0.055);
      PX([[-0.185, -0.056], [-0.098, -0.056], [-0.105, -0.11], [-0.122, -0.2], [-0.19, -0.2], [-0.19, -0.13]], -0.025, 0.025, 0.005, pm); both((s) => { for (let i = 0; i < 4; i++) D(0.03, 0.005, s > 0 ? '+x' : '-x', s * 0.0256, -0.09 - i * 0.02, -0.146 - i * 0.004); });
      // culata plegable de tubo: dos varillas y almohadilla
      for (const s of [-1, 1]) A(K.tube([[s * 0.036, 0.02, -0.2], [s * 0.04, 0.01, -0.28], [s * 0.04, -0.03, -0.34], [s * 0.036, -0.06, -0.37]], 0.0055, 6), st);
      PX([[-0.355, -0.1], [-0.37, -0.1], [-0.385, 0.03], [-0.37, 0.034], [-0.355, 0.0]], -0.04, 0.04, 0.004, dk); A(Bx(0.07, 0.012, 0.02, 0.003), tc, 0, 0.037, -0.368);
      for (const z of [-0.26, -0.18]) both((s) => A(K.screw(0.004, s > 0 ? '+x' : '-x'), lt, s * 0.0415, 0.01, z));
      Bolt(0.034, 0.06, 0.06); mz = zE; by = 0.02; mw = 0.04; ry = 0.1; rz0 = -0.15; rz1 = 0.15; oz = 0.05; fore = new V3(0, -0.06, 0.2); break; }
    case 'carbine': {
      const zE = 0.8 + dz;
      PX([[-0.25, -0.05], [-0.25, 0.04], [-0.2, 0.088], [0.1, 0.088], [0.36, 0.085], [0.37, 0.06], [0.37, -0.03], [0.3, -0.045], [0.12, -0.056], [0.1, -0.07], [-0.04, -0.07], [-0.08, -0.05]], -0.033, 0.033, 0.004, st);
      both((s) => { PX([[-0.18, -0.028], [-0.18, 0.05], [-0.14, 0.078], [0.0, 0.078], [0.04, 0.03], [0.04, -0.028]], ...xr(s, 0.033, 0.0375), 0.0012, tc); SL(s, 0.0385, 0.02, -0.15, 4, 0.026, 0.012, 0.044); PX([[0.1, -0.03], [0.22, -0.03], [0.24, -0.015], [0.22, 0.0], [0.1, 0.0]], ...xr(s, 0.033, 0.0362), 0.0006, gm); for (let i = 0; i < 3; i++) { Cx(0.0045, 0.004, gm, s * 0.0345, 0.045, 0.16 + i * 0.022); } for (const [z, y] of [[-0.19, 0.056], [0.0, 0.07], [-0.19, -0.016]]) Sx(s, s * 0.0385, y, z); });
      PZ(oc(0.07, 0.07, 0.016, 0.012), 0.14, 0.42, 0.004, pm); PZ(oc(0.076, 0.076, 0.018, 0.012), 0.135, 0.15, 0.002, tc);
      both((s) => { SL(s, 0.0362, 0.012, 0.175, 6, 0.036, 0.022, 0.036); }); for (let i = 0; i < 5; i++) D(0.02, 0.034, '-y', 0, -0.0238, 0.19 + i * 0.04);
      A(Lh([[0, 0.4], [0.0155, 0.4], [0.0155, zE - 0.05], [0, zE - 0.05]], 8), st, 0, 0.02, 0);
      A(Lh([[0.0, 0.41], [0.026, 0.41], [0.026, 0.42], [0.0, 0.42]], 12), tc, 0, 0.02, 0);
      A(Lh([[0.0, zE - 0.08], [0.02, zE - 0.08], [0.02, zE - 0.07], [0.0, zE - 0.07]].slice(0, 4), 10), lt, 0, 0.02, 0);
      A(Lh([[0, zE - 0.07], [0.022, zE - 0.07], [0.028, zE - 0.062], [0.028, zE - 0.02], [0.022, zE - 0.012], [0.022, zE], [0.011, zE], [0.011, zE - 0.008]], 12), st, 0, 0.02, 0); A(Lh([[0.0115, zE + 0.0004], [0, zE + 0.0004]], 8), dk, 0, 0.02, 0);
      for (let i = 0; i < 3; i++) A(Lh([[0.0285, zE - 0.054 + i * 0.012], [0.0285, zE - 0.048 + i * 0.012]], 12), gm, 0, 0.02, 0);
      Mag(0, -0.14, 0.06, 0.12, { w: 0.06, h: 0.19, d: 0.08, box: 1 }, () => MagBox(0.058, 0.19, 0.08));
      PZ(oc(0.07, 0.05, 0.01, -0.095), 0.03, 0.12, 0.004, st);
      Guard(-0.09, -0.07, 0.13, 0.055);
      PX([[-0.18, -0.07], [-0.094, -0.07], [-0.104, -0.11], [-0.12, -0.2], [-0.185, -0.2], [-0.185, -0.13]], -0.025, 0.025, 0.005, pm); both((s) => { for (let i = 0; i < 4; i++) D(0.03, 0.005, s > 0 ? '+x' : '-x', s * 0.0256, -0.1 - i * 0.02, -0.145 - i * 0.004); });
      StockP([[-0.25, -0.04], [-0.25, 0.038], [-0.32, 0.048], [-0.42, 0.068], [-0.5, 0.068], [-0.51, -0.08], [-0.46, -0.1], [-0.34, -0.04]], 0.046, pm, [[-0.5, 0.07], [-0.516, 0.066], [-0.526, -0.078], [-0.51, -0.082]]);
      Bolt(0.0385, 0.07, 0.12); mz = zE; by = 0.02; mw = 0.035; ry = 0.095; rz0 = -0.2; rz1 = 0.3; oz = 0.04; fore = new V3(0, -0.07, 0.3); break; }
    case 'shotgun': {
      const zE = 0.64 + dz;
      PX([[-0.25, -0.06], [-0.25, 0.062], [-0.235, 0.07], [0.12, 0.07], [0.27, 0.055], [0.27, -0.045], [0.22, -0.065], [0.1, -0.07], [0.02, -0.09], [-0.06, -0.06]], -0.046, 0.046, 0.012, st);     // receptor ancho, biselado
      both((s) => { PX([[-0.2, -0.045], [-0.2, 0.034], [-0.14, 0.046], [0.08, 0.046], [0.14, 0.02], [0.14, -0.045]], ...xr(s, 0.046, 0.0505), 0.0014, tc); SL(s, 0.0517, 0.01, -0.17, 3, 0.036, 0.016, 0.06); PX([[0.17, -0.03], [0.25, -0.03], [0.25, 0.0], [0.17, 0.0]], ...xr(s, 0.046, 0.0485), 0.0008, gm); for (const [z, y] of [[-0.2, 0.05], [-0.2, -0.04], [0.1, 0.05], [0.2, -0.05]]) Sx(s, s * 0.0518, y, z, 0.0055); });
      for (const s of [-1, 1]) {   // cañones gemelos con cinta ventilada y boca con bisel
        A(Lh([[0, 0.25], [0.029, 0.25], [0.029, zE - 0.03], [0.033, zE - 0.03], [0.033, zE], [0.022, zE], [0.022, zE - 0.006]], 12), st, s * 0.032, 0.03, 0); A(Lh([[0.0225, zE + 0.0004], [0, zE + 0.0004]], 10), dk, s * 0.032, 0.03, 0);
        A(Lh([[0.0, 0.5], [0.034, 0.5], [0.034, 0.515], [0.0, 0.515]], 12), tc, s * 0.032, 0.03, 0);
      }
      PZ([[-0.012, -0.012], [0.012, -0.012], [0.012, 0.012], [-0.012, 0.012]], 0.26, zE - 0.02, 0.002, an, 0, 0.066); for (let i = 0; i < 8; i++) D(0.01, 0.01, '+y', 0, 0.0785, 0.29 + i * 0.04, dk);
      PZ(oc(0.14, 0.07, 0.02, -0.06), 0.18, 0.4, 0.006, pm); PZ(oc(0.15, 0.078, 0.022, -0.06), 0.175, 0.19, 0.003, tc); both((s) => { SL(s, 0.0705, -0.06, 0.22, 5, 0.033, 0.018, 0.034); });
      for (let i = 0; i < 6; i++) D(0.02, 0.005, '-y', 0, -0.0968, 0.215 + i * 0.03);
      A(Lh([[0.0, 0.44], [0.0, 0.44]].concat([[0.012, 0.44], [0.012, 0.6 + dz], [0, 0.6 + dz]]), 8), lt, 0, -0.005, 0);
      Guard(-0.1, -0.075, 0.15, 0.06);
      PX([[-0.2, -0.06], [-0.1, -0.06], [-0.11, -0.12], [-0.13, -0.21], [-0.2, -0.21], [-0.205, -0.13]], -0.028, 0.028, 0.005, pm); both((s) => { for (let i = 0; i < 5; i++) D(0.034, 0.005, s > 0 ? '+x' : '-x', s * 0.0286, -0.1 - i * 0.02, -0.15 - i * 0.004); });
      StockP([[-0.25, -0.05], [-0.25, 0.04], [-0.34, 0.042], [-0.46, 0.054], [-0.5, 0.05], [-0.51, -0.1], [-0.45, -0.11], [-0.33, -0.06]], 0.05, pm, [[-0.5, 0.054], [-0.52, 0.05], [-0.53, -0.098], [-0.51, -0.104]]);
      both((s) => PX([[-0.45, -0.04], [-0.45, 0.03], [-0.3, 0.03], [-0.3, -0.04]], ...xr(s, 0.025, 0.0262), 0.0006, tc));
      nativeIron = () => Iron(0.07, -0.12, 0.078, zE - 0.03, 0.044, 0.034, 0.054);
      Mag(0.0, -0.105, 0.03, 0, { w: 0.12, h: 0.09, d: 0.04 }, () => { const shell = mat('gShell', '#c4472f', { spec: 0.3 }); for (let i = 0; i < 3; i++) { A(Lh([[0, -0.045], [0.014, -0.045], [0.014, 0.02], [0.012, 0.03], [0.012, 0.045], [0, 0.045]], 8), shell, (i - 1) * 0.034, 0, 0, Math.PI / 2, 0, 0); A(Lh([[0.0145, -0.045], [0.0145, -0.032]], 8), lt, (i - 1) * 0.034, 0, 0, Math.PI / 2, 0, 0); } });
      mz = zE; by = 0.03; mw = 0.1; ry = 0.07; rz0 = -0.2; rz1 = 0.2; oz = 0.0; fore = new V3(0, -0.1, 0.3); charge = new V3(0, -0.05, 0.3); break; }
    case 'rail': {
      PX([[-0.3, -0.05], [-0.3, 0.04], [-0.24, 0.1], [0.3, 0.1], [0.4, 0.085], [0.4, -0.03], [0.3, -0.045], [0.1, -0.055], [0.08, -0.075], [-0.04, -0.075], [-0.1, -0.05]], -0.034, 0.034, 0.004, st);      // armazón largo
      both((s) => { PX([[-0.22, -0.03], [-0.22, 0.056], [-0.16, 0.088], [0.05, 0.088], [0.12, 0.05], [0.12, -0.03]], ...xr(s, 0.034, 0.0385), 0.0012, tc); SL(s, 0.039, 0.03, -0.19, 4, 0.03, 0.012, 0.05); for (const [z, y] of [[-0.21, 0.05], [-0.21, -0.02], [0.1, 0.04]]) Sx(s, s * 0.0392, y, z);
        PX([[0.13, -0.025], [0.38, -0.025], [0.38, -0.012], [0.13, -0.012]], ...xr(s, 0.034, 0.0368), 0, gm);
        // conductores laterales: dos barras paralelas con anillos de bobina
        A(Cy(0.011, 0.36, 8), st, s * 0.052, 0.02, 0.5); });
      for (let i = 0; i < 6; i++) A(Ring(0.017, 0.042, 0.016, 16), i % 2 ? gm : an, 0, 0.02, 0.32 + i * 0.06);
      A(Lh([[0, 0.3], [0.014, 0.3], [0.014, 0.72], [0, 0.72]], 8), st, 0, 0.02, 0); A(Lh([[0.016, 0.62], [0.016, 0.7]], 8), gm, 0, 0.02, 0);
      A(Lh([[0, 0.7], [0.03, 0.7], [0.036, 0.706], [0.036, 0.742], [0.028, 0.752], [0.028, 0.76]].slice(0, 5).concat([[0.02, 0.724 + 0.0], [0, 0.724]]), 12), st, 0, 0.02, 0);
      for (let i = 0; i < 3; i++) for (const s of [-1, 1]) D(0.012, 0.014, s > 0 ? '+x' : '-x', s * 0.0362, 0.02, 0.712 + i * 0.012 - 0.01);
      PZ(oc(0.07, 0.06, 0.012, 0.0), 0.3, 0.35, 0.004, tc);
      Mag(0, -0.07, 0.14, 0, { w: 0.07, h: 0.08, d: 0.14 }, () => { PX([[-0.07, -0.04], [-0.07, 0.04], [0.07, 0.04], [0.07, -0.04]], -0.034, 0.034, 0.006, pm); A(Bx(0.05, 0.05, 0.1, 0.01), gm, 0, -0.01, 0); A(Bx(0.07, 0.012, 0.15, 0.004), tc, 0, -0.04, 0); });
      Guard(-0.09, -0.075, 0.13, 0.055);
      PX([[-0.2, -0.075], [-0.1, -0.075], [-0.108, -0.12], [-0.128, -0.2], [-0.195, -0.2], [-0.2, -0.12]], -0.026, 0.026, 0.005, pm); both((s) => { for (let i = 0; i < 4; i++) D(0.03, 0.005, s > 0 ? '+x' : '-x', s * 0.0266, -0.1 - i * 0.02, -0.15 - i * 0.004); });
      StockP([[-0.3, -0.04], [-0.3, 0.04], [-0.37, 0.07], [-0.46, 0.09], [-0.55, 0.09], [-0.56, -0.1], [-0.5, -0.12], [-0.4, -0.04]], 0.05, pm, [[-0.55, 0.092], [-0.568, 0.088], [-0.578, -0.098], [-0.56, -0.104]]);
      Bolt(0.0385, 0.085, 0.1); mz = 0.72; by = 0.02; ry = 0.11; rz0 = -0.25; rz1 = 0.25; oz = 0.0; fore = new V3(0, -0.08, 0.25); break; }
    case 'launcher': {
      const ty = 0.03;
      A(Lh([[0, -0.2], [0.09, -0.2], [0.098, -0.19], [0.098, -0.06], [0.09, -0.05], [0, -0.05]], 16), st, 0, ty, 0);                       // culata cerrada
      for (let i = 0; i < 4; i++) A(Lh([[0.1, -0.17 + i * 0.03], [0.1, -0.16 + i * 0.03]], 16), tc, 0, ty, 0);
      for (let k = 0; k < 4; k++) { const a = (k / 4) * Math.PI * 2 + Math.PI / 4; A(K.tube([[Math.cos(a) * 0.088, ty + Math.sin(a) * 0.088, -0.07], [Math.cos(a) * 0.088, ty + Math.sin(a) * 0.088, 0.3]], 0.0105, 6), st); }   // jaula con cuatro costillas: se ve la celda
      A(Ring(0.081, 0.092, 0.012, 20), an, 0, ty, -0.05); A(Ring(0.081, 0.092, 0.012, 20), an, 0, ty, 0.3);
      A(Lh([[0.074, -0.03], [0.074, 0.28]], 14), gm, 0, ty, 0);
      A(Lh([[0.092, 0.3], [0.092, 0.42], [0.098, 0.43], [0.098, 0.5], [0.108, 0.5], [0.108, 0.58], [0.098, 0.58], [0.098, 0.62], [0.078, 0.62]], 20), st, 0, ty, 0);   // tubo con boca ensanchada
      A(Lh([[0.109, 0.52], [0.109, 0.536]], 20), tc, 0, ty, 0); A(Lh([[0.109, 0.552], [0.109, 0.566]], 20), gm, 0, ty, 0); A(Lh([[0.078, 0.6205], [0, 0.6205]], 14), dk, 0, ty, 0);
      PZ(oc(0.09, 0.07, 0.02, 0.145), -0.07, 0.31, 0.005, pm); PZ(oc(0.03, 0.01, 0.002, 0.182), -0.05, 0.3, 0.002, tc); PZ(oc(0.07, 0.025, 0.008, 0.18 - 0.0), -0.05, 0.1, 0.003, an); // carcasa superior bajo la mira
      both((s) => { SL(s, 0.1, 0.03, 0.34, 3, 0.04, 0.02, 0.05); PX([[0.02, 0.0], [0.28, 0.0], [0.3, 0.012], [0.28, 0.024], [0.02, 0.024]], ...xr(s, 0.099, 0.101), 0.001, gm); for (const [z, y] of [[-0.18, 0.03], [0.34, 0.02]]) Sx(s, s * 0.1, y + ty - 0.03, z, 0.006); });
      PZ(oc(0.07, 0.07, 0.014, -0.1), 0.12, 0.3, 0.005, pm); for (let i = 0; i < 4; i++) D(0.018, 0.04, '-y', 0, -0.135, 0.14 + i * 0.04);
      Guard(-0.11, -0.065, 0.13, 0.055);
      PX([[-0.17, -0.065], [-0.1, -0.065], [-0.108, -0.12], [-0.128, -0.2], [-0.195, -0.2], [-0.2, -0.12]], -0.027, 0.027, 0.005, pm); both((s) => { for (let i = 0; i < 4; i++) D(0.03, 0.005, s > 0 ? '+x' : '-x', s * 0.0276, -0.1 - i * 0.02, -0.15 - i * 0.004); });
      StockP([[-0.2, -0.03], [-0.2, 0.08], [-0.26, 0.09], [-0.32, 0.09], [-0.4, 0.07], [-0.4, -0.1], [-0.34, -0.12], [-0.26, -0.08]], 0.09, pm, [[-0.4, 0.07], [-0.416, 0.066], [-0.416, -0.1], [-0.4, -0.102]]);
      nativeIron = () => Reflex(0.17, 0.04, true);
      Mag(0, 0.0, 0.1, 0, { w: 0.14, h: 0.18, d: 0.14 }, () => { A(Lh([[0, -0.09], [0.058, -0.09], [0.07, -0.08], [0.07, 0.08], [0.058, 0.09], [0, 0.09]], 14), tc, 0, ty, 0, Math.PI / 2, 0, 0); for (let i = 0; i < 6; i++) { const a = (i / 6) * 6.283; A(Cy(0.009, 0.04, 6), gm, Math.cos(a) * 0.042, ty + Math.sin(a) * 0.042, 0.0); } });
      mz = 0.62; by = 0.03; ry = 0.17; rz0 = -0.1; rz1 = 0.28; oz = 0.04; fore = new V3(0, -0.12, 0.22); charge = new V3(0, 0.03, 0.46); break; }
    case 'arc':
    default: {
      PX([[-0.2, -0.065], [-0.2, 0.05], [-0.14, 0.1], [0.14, 0.1], [0.2, 0.065], [0.2, -0.06], [0.1, -0.075], [0.02, -0.09], [-0.1, -0.06]], -0.045, 0.045, 0.006, st);
      both((s) => { PX([[-0.16, -0.04], [-0.16, 0.06], [-0.12, 0.088], [0.1, 0.088], [0.14, 0.05], [0.14, -0.04]], ...xr(s, 0.045, 0.0495), 0.0014, tc); SL(s, 0.05, 0.02, -0.12, 4, 0.034, 0.014, 0.06); for (const [z, y] of [[-0.16, 0.06], [-0.16, -0.04], [0.12, 0.06], [0.12, -0.04]]) Sx(s, s * 0.0502, y, z); PX([[0.145, -0.04], [0.2, -0.04], [0.2, 0.02], [0.145, 0.02]], ...xr(s, 0.045, 0.0475), 0.0006, gm); });
      PZ(oc(0.08, 0.08, 0.02, 0.02), 0.2, 0.3, 0.005, pm);
      for (let i = 0; i < 4; i++) { A(Ring(0.03, 0.07 - i * 0.006, 0.02, 20), i % 2 ? gm : st, 0, 0.02, 0.3 + i * 0.065); A(Ring(0.03, 0.075 - i * 0.006, 0.006, 20), lt, 0, 0.02, 0.3 + i * 0.065 + 0.014); }
      A(Lh([[0, 0.28], [0.03, 0.28], [0.03, 0.57], [0.012, 0.57], [0, 0.57]], 14), an, 0, 0.02, 0);
      A(Lh([[0.0, 0.57], [0.028, 0.58], [0.04, 0.605], [0.04, 0.635], [0.028, 0.66], [0.0, 0.66]], 14), gm, 0, 0.02, 0); A(Ring(0.036, 0.046, 0.008, 16), lt, 0, 0.02, 0.62);   // esfera emisora con anillo
      A(K.tube([[0.0, 0.075, 0.25], [0.0, 0.11, 0.35], [0.0, 0.11, 0.5], [0.0, 0.07, 0.6]], 0.0045, 5), gm);                   // cable superior
      A(Bx(0.012, 0.045, 0.012, 0.002), st, 0, 0.08, 0.62);
      g.fins = [];
      for (const s of [-1, 1]) {
        const fin = new B.TransformNode('fin', scene); fin.parent = g; fin.position.set(s * 0.065, 0.02, 0.25); fin.side = s; g.fins.push(fin); cur = fin;
        PX([[0.0, 0.015], [0.34, 0.012], [0.38, 0.02], [0.34, 0.032], [0.0, 0.035]], -0.01, 0.01, 0.003, st); PX([[0.0, -0.035], [0.34, -0.032], [0.38, -0.02], [0.34, -0.012], [0.0, -0.015]], -0.01, 0.01, 0.003, st);
        A(Bx(0.025, 0.05, 0.02, 0.006), gm, 0, 0, 0.36); for (let i = 0; i < 4; i++) A(Bx(0.022, 0.012, 0.012, 0.002), dk, 0, 0, 0.08 + i * 0.07); cur = g;
      }
      Guard(-0.09, -0.09, 0.13, 0.05);
      PX([[-0.2, -0.06], [-0.1, -0.06], [-0.108, -0.12], [-0.128, -0.2], [-0.195, -0.2], [-0.2, -0.12]], -0.026, 0.026, 0.005, pm); both((s) => { for (let i = 0; i < 4; i++) D(0.03, 0.005, s > 0 ? '+x' : '-x', s * 0.0266, -0.1 - i * 0.02, -0.15 - i * 0.004); });
      StockP([[-0.2, -0.04], [-0.2, 0.06], [-0.26, 0.08], [-0.3, 0.08], [-0.3, -0.07], [-0.25, -0.08]], 0.07, pm, [[-0.3, 0.08], [-0.316, 0.076], [-0.316, -0.068], [-0.3, -0.07]]);
      A(Cy(0.04, 0.2, 12), an, 0, -0.095, 0.06);
      nativeIron = () => Holo(0.115, 0.0, true);
      Mag(0, 0.105, -0.03, 0, { w: 0.06, h: 0.05, d: 0.06 }, () => A(Lh([[0, -0.025], [0.026, -0.025], [0.03, -0.018], [0.03, 0.018], [0.026, 0.025], [0, 0.025]], 10), gm, 0, 0, 0, Math.PI / 2, 0, 0));
      mz = 0.64; by = 0.02; ry = 0.115; rz0 = -0.15; rz1 = 0.15; oz = 0.0; fore = new V3(0, -0.075, 0.2); break; }
  }
  // raíl superior + óptica elegida (la de fábrica de cada arma es DEFAULTS[key])
  if (slideNode) cur = slideNode;
  const oid = cfg.optic;
  if (showRail && !(oid === 'iron' && nativeIron && (key === 'launcher' || key === 'arc' || key === 'shotgun'))) Rail(ry, rz0, rz1, key === 'pistol' ? 0.028 : 0.034);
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
  if (magNode) { mergeChildren(magNode, false); magNode.scaling.y = g.magScale || 1; } // escalar DESPUÉS de fusionar: la fusión hornea la matriz mundial y una escala no uniforme del padre deforma/espeja el cargador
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
export function iconURL(key, color = '#ffffff', w = 160) {
  const k = key + color + w;
  if (iconCache[k]) return iconCache[k];
  const c = document.createElement('canvas'); c.width = w; c.height = w / 2;
  drawIcon(c.getContext('2d'), key, w, w / 2, color);
  return (iconCache[k] = c.toDataURL());
}
