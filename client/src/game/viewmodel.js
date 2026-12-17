// Arma en primera persona: balanceo, retroceso, recarga por fases, apuntar (ADS), cambio y golpe.
import { B } from '../engine/babylon.js';
import { bev, mat, mergeChildren, C3 } from '../engine/Geometry.js';
import { buildWeapon, WEAPONS } from './weapons.js';
import { buildGrenade } from './grenade.js';
import { ScopeOverlay } from './scopeOverlay.js';
import { teamMat, team2Mat, suitMat, darkMat, gloveMat } from './soldier.js';

const V3 = B.Vector3, MB = B.MeshBuilder, UP = new V3(0, 1, 0);
/* ---------- fogonazos: forma, tamaño y duración propios de cada arma ---------- */
const FLASH = {
  rifle: { st: 'star', size: 0.34, life: 0.05, rot: 1 }, pistol: { st: 'tear', size: 0.27, life: 0.045, rot: 0 }, smg: { st: 'tear', size: 0.22, life: 0.04, rot: 0 },
  carbine: { st: 'tear', size: 0.27, life: 0.05, rot: 0 }, shotgun: { st: 'fan', size: 0.58, life: 0.075, rot: 1 }, rail: { st: 'ring', size: 0.44, life: 0.09, rot: 0, trail: 1 },
  launcher: { st: 'puff', size: 0.62, life: 0.12, rot: 1 }, arc: { st: 'glow', size: 0.15, life: 0.035, rot: 0 },
};
const flashMats = {};
function flashMat(scene, st, col) {
  const key = 'fl' + st + col;
  if (flashMats[key] && !flashMats[key].getScene().isDisposed) return flashMats[key];
  const W = st === 'streak' ? 256 : 128, H = st === 'streak' ? 32 : 128;
  const t = new B.DynamicTexture(key, { width: W, height: H }, scene, true), g = t.getContext();
  g.clearRect(0, 0, W, H);
  const glow = (cx, cy, r, c0, c1) => { const gr = g.createRadialGradient(cx, cy, 0, cx, cy, r); gr.addColorStop(0, c0); gr.addColorStop(0.35, c1); gr.addColorStop(1, 'rgba(0,0,0,0)'); g.fillStyle = gr; g.beginPath(); g.arc(cx, cy, r, 0, 7); g.fill(); };
  const spike = (a, len, w) => { g.save(); g.translate(64, 64); g.rotate(a); g.fillStyle = col; g.beginPath(); g.moveTo(0, -w); g.lineTo(len, 0); g.lineTo(0, w); g.closePath(); g.fill(); g.restore(); };
  if (st === 'star') { for (let i = 0; i < 4; i++) spike((i * Math.PI) / 2, 62, 5); for (let i = 0; i < 4; i++) spike(Math.PI / 4 + (i * Math.PI) / 2, 34, 3); glow(64, 64, 30, '#ffffff', col); }
  else if (st === 'tear') { spike(0, 62, 4); spike(Math.PI, 62, 4); spike(-Math.PI / 2, 40, 3); spike(Math.PI / 2, 26, 3); glow(64, 64, 24, '#ffffff', col); }
  else if (st === 'fan') { for (let i = 0; i < 11; i++) spike((i / 11) * 6.283 + 0.2, 38 + (i % 3) * 12, 4); glow(64, 64, 36, '#ffffff', col); }
  else if (st === 'ring') { glow(64, 64, 22, '#ffffff', col); g.strokeStyle = col; g.lineWidth = 6; g.beginPath(); g.arc(64, 64, 44, 0, 7); g.stroke(); g.lineWidth = 2.5; g.strokeStyle = '#ffffff'; g.beginPath(); g.arc(64, 64, 30, 0, 7); g.stroke(); spike(0, 62, 2.5); spike(Math.PI, 62, 2.5); }
  else if (st === 'puff') { glow(64, 64, 58, 'rgba(255,230,170,.95)', 'rgba(255,150,70,.6)'); glow(50, 70, 36, 'rgba(110,100,92,.5)', 'rgba(90,86,80,.25)'); }
  else if (st === 'streak') { const gr = g.createLinearGradient(0, 0, 0, H); gr.addColorStop(0, 'rgba(0,0,0,0)'); gr.addColorStop(0.5, '#ffffff'); gr.addColorStop(1, 'rgba(0,0,0,0)'); g.fillStyle = gr; g.fillRect(0, 0, W, H); const gx = g.createLinearGradient(0, 0, W, 0); gx.addColorStop(0, 'rgba(0,0,0,0)'); gx.addColorStop(0.15, col); gx.addColorStop(0.85, col); gx.addColorStop(1, 'rgba(0,0,0,0)'); g.globalCompositeOperation = 'source-in'; g.fillStyle = gx; g.fillRect(0, 0, W, H); }
  else glow(64, 64, 40, '#ffffff', col);
  t.hasAlpha = true; t.update();
  const m = new B.StandardMaterial(key, scene);
  m.diffuseTexture = t; m.useAlphaFromDiffuseTexture = true; m.emissiveColor = new B.Color3(1, 1, 1); m.disableLighting = true; m.specularColor = B.Color3.Black(); m.backFaceCulling = false;
  m.alphaMode = B.Engine.ALPHA_ADD; m.disableDepthWrite = true;
  return (flashMats[key] = m);
}
const SC = 0.52;
const clamp01 = (x) => Math.max(0, Math.min(1, x));
const sm = (x) => { x = clamp01(x); return x * x * (3 - 2 * x); };
const seg = (p, a, b) => sm((p - a) / (b - a));
const lerp3 = (a, b, t) => new V3(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t);

/** Estado compartido con el HUD: ads (0..1), optic (tipo de mira del arma en mano), enemy (la mira apunta a un enemigo). */
export const aimState = { ads: 0, optic: null, enemy: false };


/* ---------- recargas por arma: fotogramas clave (t = progreso 0..1) ---------- */
// pose: [t, rx, rz, px, py, ry] del arma · hand: [t, x, y, z] mano izquierda (espacio del arma) · mag: [t, x, y, z, visible]
// bz: avance de la corredera/palanca · fin: apertura de aletas · ev: eventos de sonido · steam: [t0, t1, partículas por unidad]
const kf = (k, p) => {
  if (p <= k[0][0]) return k[0].slice(1);
  for (let i = 1; i < k.length; i++) if (p <= k[i][0]) { const a = k[i - 1], b = k[i], f = sm((p - a[0]) / (b[0] - a[0])); return a.slice(1).map((v, j) => v + (b[j + 1] - v) * f); }
  return k[k.length - 1].slice(1);
};
const kfMag = (k, p) => { let r = k[0]; for (const e of k) if (e[0] <= p) r = e; const o = kf(k.map((e) => [e[0], e[1], e[2], e[3]]), p); return [o[0], o[1], o[2], r[4]]; };
const at = (v, d, k, ox = 0, oy = 0, oz = 0) => [v.x + d.x * k + ox, v.y + d.y * k + oy, v.z + d.z * k + oz];
const T = (t, a) => [t, ...a];
function buildReload(key, g, partial) {
  const M = g.magRest || V3.Zero(), D = g.magDir || new V3(0, -1, 0), F = g.fore, C = g.charge, Bk = g.boltRest || C;
  const pouch = [-0.1, -0.34, 0.0], P0 = [0, 0, 0, 0, 0];
  const hold = (t0, t1, v) => [T(t0, v), T(t1, v)];
  const rl = { ev: [], pose: [[0, ...P0]], hand: [T(0, [F.x, F.y, F.z])], mag: [[0, M.x, M.y, M.z, 1]], bz: null, fin: null };
  const Fa = [F.x, F.y, F.z];
  switch (key) {
    case 'pistol': // el cargador cae por gravedad, el nuevo sube desde abajo y la corredera se suelta
      rl.pose = [[0, ...P0], [0.12, 0.2, -0.32, 0.0, -0.03, 0], [0.8, 0.2, -0.32, 0.0, -0.03, 0], [0.9, 0.08, -0.1, 0, 0, 0], [1, ...P0]];
      rl.hand = [T(0, Fa), T(0.1, Fa), T(0.3, [-0.06, -0.26, -0.02]), T(0.45, [-0.06, -0.3, -0.02]), T(0.62, at(M, D, 0.3)), T(0.72, at(M, D, 0)), T(partial ? 0.78 : 0.78, at(M, D, 0)), ...(partial ? [T(0.9, Fa), T(1, Fa)] : [T(0.86, [0, 0.085, 0.07]), T(0.93, [0, 0.085, -0.03]), T(0.98, Fa), T(1, Fa)])];
      rl.mag = [[0, M.x, M.y, M.z, 1], [0.12, M.x, M.y, M.z, 1], [0.3, M.x, M.y - 0.5, M.z - 0.1, 1], [0.31, M.x, M.y, M.z, 0], [0.45, -0.06, -0.3, -0.02, 1], [0.62, ...at(M, D, 0.3), 1], [0.72, M.x, M.y, M.z, 1]];
      if (!partial) rl.bz = [[0.84, 0], [0.9, -0.075], [0.96, 0]];
      rl.ev = [[0.12, 'reload_out'], [0.7, 'reload_in'], ...(partial ? [] : [[0.9, 'reload_rack']])]; break;
    case 'rifle': // inclinación a la izquierda, cargador fuera, golpecito y palanca de carga lateral
      rl.pose = [[0, ...P0], [0.12, 0.12, -0.55, -0.03, -0.03, 0.06], [0.62, 0.12, -0.55, -0.03, -0.03, 0.06], [0.66, 0.22, -0.5, -0.03, -0.04, 0.06], [0.74, 0.1, -0.4, -0.02, -0.03, 0.04], [0.86, 0.08, -0.25, 0, -0.01, 0], [1, ...P0]];
      rl.hand = [T(0, Fa), T(0.12, Fa), T(0.2, at(M, D, 0)), T(0.34, at(M, D, 0.3)), T(0.42, at(M, D, 0.55, -0.1)), T(0.52, pouch), T(0.58, pouch), T(0.7, at(M, D, 0.3)), T(0.78, at(M, D, 0)), ...(partial ? [T(0.84, at(M, D, 0)), T(0.94, Fa), T(1, Fa)] : [T(0.82, at(M, D, 0)), T(0.88, [Bk.x - 0.02, Bk.y + 0.02, Bk.z]), T(0.93, [Bk.x - 0.02, Bk.y + 0.02, Bk.z - 0.07]), T(0.97, Fa), T(1, Fa)])];
      rl.mag = [[0, M.x, M.y, M.z, 1], [0.2, M.x, M.y, M.z, 1], [0.34, ...at(M, D, 0.3), 1], [0.42, ...at(M, D, 0.55, -0.1), 0], [0.52, ...pouch, 1], [0.58, ...pouch, 1], [0.7, ...at(M, D, 0.3), 1], [0.78, M.x, M.y, M.z, 1]];
      if (!partial) rl.bz = [[0.88, 0], [0.93, -0.07], [0.97, 0]];
      rl.ev = [[0.3, 'reload_out'], [0.77, 'reload_in'], ...(partial ? [] : [[0.93, 'reload_rack']])]; break;
    case 'smg': { // gira el arma de lado, cargador largo y palmada al cerrojo superior
      const top = [0, 0.17, 0.02];
      rl.pose = [[0, ...P0], [0.12, 0.08, -1.0, -0.05, -0.05, 0], [0.7, 0.08, -1.0, -0.05, -0.05, 0], [0.8, 0.1, -0.6, -0.03, -0.03, 0], [0.9, 0.18, -0.1, 0, 0, 0], [0.94, 0.04, -0.05, 0, 0, 0], [1, ...P0]];
      rl.hand = [T(0, Fa), T(0.12, Fa), T(0.2, at(M, D, 0)), T(0.36, at(M, D, 0.4)), T(0.44, at(M, D, 0.7, -0.08)), T(0.52, pouch), T(0.57, pouch), T(0.68, at(M, D, 0.4)), T(0.76, at(M, D, 0)), ...(partial ? [T(0.82, at(M, D, 0)), T(0.94, Fa), T(1, Fa)] : [T(0.8, at(M, D, 0)), T(0.86, [top[0], top[1] + 0.05, top[2] + 0.02]), T(0.9, [top[0], top[1], top[2] - 0.06]), T(0.95, Fa), T(1, Fa)])];
      rl.mag = [[0, M.x, M.y, M.z, 1], [0.2, M.x, M.y, M.z, 1], [0.36, ...at(M, D, 0.4), 1], [0.44, ...at(M, D, 0.7, -0.08), 0], [0.52, ...pouch, 1], [0.57, ...pouch, 1], [0.68, ...at(M, D, 0.4), 1], [0.76, M.x, M.y, M.z, 1]];
      if (!partial) rl.bz = [[0.86, 0], [0.9, -0.06], [0.94, 0]];
      rl.ev = [[0.3, 'reload_out'], [0.75, 'reload_in'], ...(partial ? [] : [[0.9, 'reload_rack']])]; break; }
    case 'carbine': // recarga táctica rápida
      rl.pose = [[0, ...P0], [0.1, 0.06, -0.22, -0.015, -0.015, 0], [0.8, 0.06, -0.22, -0.015, -0.015, 0], [1, ...P0]];
      rl.hand = [T(0, Fa), T(0.08, Fa), T(0.16, at(M, D, 0)), T(0.28, at(M, D, 0.35)), T(0.36, pouch), T(0.42, pouch), T(0.55, at(M, D, 0.3)), T(0.64, at(M, D, 0)), ...(partial ? [T(0.8, Fa), T(1, Fa)] : [T(0.72, [Bk.x - 0.02, Bk.y + 0.02, Bk.z]), T(0.8, [Bk.x - 0.02, Bk.y + 0.02, Bk.z - 0.07]), T(0.9, Fa), T(1, Fa)])];
      rl.mag = [[0, M.x, M.y, M.z, 1], [0.16, M.x, M.y, M.z, 1], [0.28, ...at(M, D, 0.35), 0], [0.36, ...pouch, 1], [0.42, ...pouch, 1], [0.55, ...at(M, D, 0.3), 1], [0.64, M.x, M.y, M.z, 1]];
      if (!partial) rl.bz = [[0.72, 0], [0.78, -0.07], [0.84, 0]];
      rl.ev = [[0.24, 'reload_out'], [0.62, 'reload_in'], ...(partial ? [] : [[0.78, 'reload_rack']])]; break;
    case 'rail': { // abre la recámara, inserta una celda de energía brillante y cierra con chispa
      const ch = [0.0, 0.02, 0.14];
      rl.pose = [[0, ...P0], [0.12, -0.16, -0.2, -0.01, -0.02, 0], [0.82, -0.16, -0.2, -0.01, -0.02, 0], [0.9, -0.08, -0.1, 0, 0, 0], [1, ...P0]];
      rl.hand = [T(0, Fa), T(0.12, Fa), T(0.22, ch), T(0.32, ch), T(0.42, at(M, D, 0.4)), T(0.5, pouch), T(0.55, pouch), T(0.68, at(M, D, 0.3)), T(0.76, at(M, D, 0)), T(0.82, ch), T(0.88, ch), T(0.95, Fa), T(1, Fa)];
      rl.mag = [[0, M.x, M.y, M.z, 1], [0.32, M.x, M.y, M.z, 1], [0.42, ...at(M, D, 0.4), 0], [0.5, ...pouch, 1], [0.55, ...pouch, 1], [0.68, ...at(M, D, 0.3), 1], [0.76, M.x, M.y, M.z, 1]];
      rl.bz = [[0.2, 0], [0.3, -0.06], [0.8, -0.06], [0.88, 0]];
      rl.ev = [[0.3, 'reload_out'], [0.75, 'reload_in'], [0.88, 'reload_rack'], [0.88, 'spark']]; break; }
    case 'launcher': { // baja el arma, saca el tambor por detrás e inserta el nuevo
      const R = [0, 0.03, -0.26], R2 = [0, 0.03, -0.5];
      rl.pose = [[0, ...P0], [0.14, 0.42, -0.08, 0, -0.12, 0], [0.88, 0.42, -0.08, 0, -0.12, 0], [1, ...P0]];
      rl.hand = [T(0, Fa), T(0.14, Fa), T(0.26, R), T(0.42, R2), T(0.5, [-0.1, -0.2, -0.62]), T(0.58, [-0.1, -0.2, -0.62]), T(0.76, [0, 0.03, -0.4]), T(0.86, R), T(0.94, Fa), T(1, Fa)];
      rl.mag = [[0, M.x, M.y, M.z, 1], [0.26, M.x, M.y, M.z, 1], [0.42, 0, 0.03, -0.5, 1], [0.5, -0.1, -0.2, -0.62, 0], [0.58, -0.1, -0.2, -0.62, 1], [0.76, 0, 0.03, -0.4, 1], [0.86, M.x, M.y, M.z, 1]];
      rl.ev = [[0.4, 'reload_out'], [0.84, 'reload_in'], [0.92, 'reload_rack']]; break; }
    case 'arc': // ventilación: las aletas se abren y sale vapor
    default:
      rl.pose = [[0, ...P0], [0.12, 0.3, -0.2, 0, 0, 0], [0.86, 0.3, -0.2, 0, 0, 0], [1, ...P0]];
      rl.hand = [T(0, Fa), T(1, Fa)];
      rl.mag = [[0, M.x, M.y, M.z, 1]];
      rl.fin = [[0, 0], [0.15, 0.5], [0.85, 0.5], [1, 0]]; rl.shake = 0.004; rl.steam = [0.15, 0.85, 14];
      rl.ev = [[0.05, 'vent']]; break;
  }
  return rl;
}

export class ViewModel {
  constructor(scene, cam) {
    this.scene = scene; this.cam = cam; this.aimT = 0; this.swayT = 0;
    this.root = new B.TransformNode('view', scene); this.root.parent = cam;
    this.rig = new B.TransformNode('rig', scene); this.rig.parent = this.root;
    this.key = null; this.g = null; this.swapT = 1; this.prevReload = 0; this.shellN = 0; this.thrT = 0;
    this.flash = MB.CreatePlane('flash', { size: 0.22 }, scene);
    this.fx = null; this.noflash = false; this.fcfg = FLASH.rifle; this.trailT = 0; this.trail = null;
    this.flash.isVisible = false; this.flash.isPickable = false; this.flash.renderingGroupId = 1;
    this.flashT = 0; this.events = [];
    this.bobT = 0; this.melee = 0; this.scopeOv = new ScopeOverlay();
  }
  setWeapon(key, lo, noAnim, cfg) {
    if (this.g) { this.flash.parent = null; if (this.trail) this.trail.n.parent = null; this.g.dispose(false, false); this.g = null; if (this.armL) { this.armL.dispose(); this.armL = null; } }
    this.key = key; this.rl = null; const A = teamMat(lo.c1), A2 = team2Mat(lo.c2);
    const suit = suitMat(), dark = darkMat(), glove = gloveMat();
    const glow = mat('vmGlow' + lo.visor, '#000000', { em: lo.visor, noLight: true });
    const g = (this.g = buildWeapon(key, lo.c1, this.rig, V3.Zero(), A, { forView: true, cfg }));
    g.scaling.setAll(SC);
    this.mats = { suit, dark, glove, glow, A, A2 };
    // brazo derecho fijo (en el espacio del arma): antebrazo, placa, muñequera y guante, fusionado en una malla
    const back = new V3(0.2, -0.34, -0.52), rh = g.grip;
    this._hand(g, rh, true);
    this._limb(g, back.add(rh), rh.add(new V3(0, 0, -0.01)), 0.058);
    // brazo izquierdo dinámico
    this.lg = this._hand(g, g.fore, false);
    this.hg = buildGrenade(this.scene, this.lg, 1.9, true); this.hg.n.position.set(0.0, 0.05, 0.07); this.hg.n.setEnabled(false);
    const cap = MB.CreateCapsule('keep', { radius: 0.056, height: 1, tessellation: 8, subdivisions: 1 }, this.scene);
    const an = new B.TransformNode('armL', this.scene); an.parent = g; cap.parent = an; cap.material = suit;
    const pl = bev(0.125, 0.17, 0.125, 0.04, 0.85); pl.name = 'keep'; pl.parent = an; pl.material = A;
    const wr = MB.CreateCylinder('keep', { diameter: 0.125, height: 0.045, tessellation: 10 }, this.scene); wr.parent = an; wr.material = dark;
    const st = bev(0.018, 0.09, 0.012, 0.004); st.name = 'keep'; st.parent = an; st.material = glow; st.position.z = 0.067;
    this.armPlate = pl; this.armWrist = wr; this.armStrip = st;
    an.rotationQuaternion = new B.Quaternion(); this.armL = an; this.armCap = cap; this.armBase = new V3(-0.32, -0.3, -0.46);
    g.getChildMeshes().forEach((m) => { m.renderingGroupId = 1; m.isPickable = false; });
    this.noflash = !!(g.cfg && g.cfg.muzzle === 'supp'); this.flash.parent = g.muzzle; this.flash.position.setAll(0);
    this.fcfg = FLASH[key] || FLASH.rifle; this.flash.material = flashMat(this.scene, this.fcfg.st, WEAPONS[key].col); this.fbig = g.cfg && g.cfg.muzzle === 'brake' ? 1.3 : 1;
    if (this.fcfg.trail) { if (!this.trail) { const tn = new B.TransformNode('trailN', this.scene); const mk = (rz) => { const m = MB.CreatePlane('keep', { width: 1, height: 1 }, this.scene); m.parent = tn; m.rotation.x = rz; m.isPickable = false; m.renderingGroupId = 1; return m; }; this.trail = { n: tn, a: mk(0), b: mk(Math.PI / 2) }; } this.trail.a.material = this.trail.b.material = flashMat(this.scene, 'streak', WEAPONS[key].col); this.trail.n.parent = g.muzzle; this.trail.n.position.set(0, 0, 1.9); this.trail.n.rotation.y = Math.PI / 2; this.trail.n.scaling.set(1, 0.01, 0.01); this.trailT = 0; this.trail.n.setEnabled(false); } else if (this.trail) this.trail.n.setEnabled(false);
    this.swapT = noAnim ? 1 : 0; this.prevReload = 0; this.handPos = g.fore.clone();
    this._placeHand(this.handPos);
  }
  /** Guante (nudillos + pulgar) en la posición p, en el espacio del arma. Estático: se fusiona; dinámico: devuelve la malla. */
  _hand(g, p, fixed) {
    const { glove, dark, glow } = this.mats;
    const n = new B.TransformNode('hand', this.scene); n.parent = g; n.position.copyFrom(p);
    const add = (m, mt, x, y, z, rx = 0) => { m.name = 'hnd'; m.parent = n; m.position.set(x, y, z); m.rotation.x = rx; m.material = mt; m.isPickable = false; return m; };
    add(bev(0.088, 0.09, 0.115, 0.03), glove, 0, 0, 0);
    add(bev(0.092, 0.03, 0.05, 0.01), dark, 0, 0.045, 0.02);
    add(bev(0.03, 0.05, 0.075, 0.012), glove, 0.05, 0.0, 0.01);
    add(bev(0.07, 0.022, 0.03, 0.006), dark, 0, -0.045, 0.04);
    if (fixed) { mergeChildren(n, false); return n; }
    mergeChildren(n, false); return n;
  }
  _limb(parent, a, b, r) {
    const { suit, dark, glow, A, A2 } = this.mats;
    const d = b.subtract(a), L = d.length(), n = new B.TransformNode('lb', this.scene);
    n.parent = parent; n.position = V3.Center(a, b); n.rotationQuaternion = new B.Quaternion();
    B.Quaternion.FromUnitVectorsToRef(UP, d.normalize(), n.rotationQuaternion);
    const add = (m, mt, y, z = 0) => { m.name = 'arm'; m.parent = n; m.material = mt; m.position.set(0, y, z); m.isPickable = false; return m; };
    add(MB.CreateCapsule('arm', { radius: r, height: L + r, tessellation: 8, subdivisions: 1 }, this.scene), suit, 0);
    add(bev(r * 2.15, L * 0.5, r * 2.15, r * 0.5, 0.85), A, L * 0.04);
    add(bev(r * 1.5, L * 0.3, r * 0.5, r * 0.15, 1), A2, L * 0.08, r * 1.1);
    add(MB.CreateCylinder('arm', { diameter: r * 2.2, height: 0.04, tessellation: 10 }, this.scene), dark, L / 2 - 0.045);
    add(bev(0.016, 0.07, 0.012, 0.004), glow, L / 2 - 0.1, r * 1.08);
    mergeChildren(n, false);
  }
  _placeHand(p) {
    this.lg.position.copyFrom(p);
    const a = this.armBase, d = p.subtract(a), L = d.length();
    this.armL.position.copyFrom(a);
    B.Quaternion.FromUnitVectorsToRef(UP, d.scale(1 / Math.max(L, 1e-4)), this.armL.rotationQuaternion);
    this.armCap.scaling.y = Math.max(0.1, L - 0.05); this.armCap.position.y = L / 2;
    this.armPlate.position.y = L * 0.52; this.armWrist.position.y = Math.max(0.05, L - 0.115); this.armStrip.position.y = L * 0.52;
  }
  _lookingAtEnemy() {
    const cam = this.cam; if (!cam || !this.scene) return false;
    const ray = new B.Ray(cam.globalPosition, cam.getDirection(B.Axis.Z), 120);
    const hit = this.scene.pickWithRay(ray, (m) => { const md = m.metadata; return !!md && m.isPickable && (md.level || (md.pid != null && !m.name.startsWith('my'))); });
    return !!(hit && hit.hit && hit.pickedMesh.metadata.pid != null);
  }
  kick() {
    if (this.noflash || !this.g) return;
    const f = this.fcfg, k = (f.size / 0.22) * (0.85 + Math.random() * 0.3) * (this.fbig || 1) * (aimState.ads > 0.5 ? 0.55 : 1);
    this.flashT = f.life; this.flash.rotation.z = f.rot ? Math.random() * 6.28 : 0; this.flash.scaling.set(k, k, 1); this.flash.isVisible = true;
    if (f.trail && this.trail && aimState.ads < 0.6) { this.trailT = 0.32; this.trail.n.setEnabled(true); }
    if (this.fx && !this.fx.lowQ) this.fx.flashLight(this.g.muzzle.getAbsolutePosition().add(this.cam.getDirection(B.Axis.Z).scale(0.5)), WEAPONS[this.key].col, this.key === 'arc' ? 0.45 : f.size > 0.5 ? 1.1 : 0.7, 0.06, 4.5);
  }
  startMelee() { this.melee = 1; }
  /** Lanzar granada: la mano izquierda saca la granada, la lleva atrás y la lanza (evento gr_release a mitad). */
  startThrow() { this.thrT = 0.0001; this.thrOut = false; }
  /** s = {ads, speed, reload (0..1, 0 = no), recoil, hidden, dt} */
  update(dt, s) {
    this.events.length = 0;
    const g = this.g; if (!g) return;
    this.root.setEnabled(!s.hidden);
    if (this.flashT > 0) { this.flashT -= dt; if (this.flashT <= 0) this.flash.isVisible = false; }
    if (this.trailT > 0 && this.trail) { this.trailT -= dt; const f = Math.max(0, this.trailT / 0.32); this.trail.n.scaling.set(3.8 * (1.4 - f * 0.4), 0.1 * f + 0.005, 0.1 * f + 0.005); if (this.trailT <= 0) this.trail.n.setEnabled(false); }
    this.swapT = Math.min(1, this.swapT + dt / 0.38);
    this.melee = Math.max(0, this.melee - dt / 0.42);
    this.bobT += dt * (6 + s.speed * 0.9);
    const ads = sm(s.ads), spd = Math.min(1, s.speed / 7.2) * (1 - ads * 0.85);
    const rig = this.rig;
    const hip = new V3(0.17, -0.17, 0.42);
    const [sy, sz] = g.optic.eye; // punto del ojo en el espacio del arma: va exactamente sobre el eje de la cámara
    const adsP = new V3(0, -SC * sy, -SC * sz);
    const base = lerp3(hip, adsP, ads);
    this.swayT += dt;
    const swx = Math.sin(this.swayT * 0.9) * 0.0007 * ads + Math.sin(this.swayT * 2.3) * 0.0003 * ads, swy = Math.sin(this.swayT * 1.55) * 0.0006 * ads; // balanceo y respiración al apuntar
    let px = base.x + swx + Math.sin(this.bobT) * 0.01 * spd, py = base.y + swy + Math.abs(Math.cos(this.bobT)) * 0.012 * spd + Math.sin(this.bobT * 0.5) * 0.002 * (1 - spd);
    let pz = base.z - s.recoil * 0.05 * (1 - ads * 0.5);
    let rx = -s.recoil * 0.09 * (1 - ads * 0.4), ry = 0, rz = 0;
    const sw = 1 - sm(this.swapT);
    py -= sw * 0.3; rx += sw * 0.7;
    if (this.melee > 0) { const m = Math.sin((1 - this.melee) * Math.PI); pz += m * 0.2; ry -= m * 0.7; rz += m * 0.35; }
    let hand = g.fore.clone();
    const p = s.reload;
    if (p > 0) {
      const W = WEAPONS[this.key];
      if (W.shells) { // escopeta: cartuchos uno a uno y bombeo final
        const tilt = seg(p, 0, 0.12) * (1 - seg(p, 0.9, 1));
        rx += 0.45 * tilt; rz -= 0.22 * tilt; py -= 0.03 * tilt;
        const n = 5, ph = p / 0.86, i = Math.floor(ph * n), f = ph * n - i;
        if (p < 0.86) { const pouch = new V3(0.0, -0.3, 0.02), port = new V3(0, -0.06, 0.12); hand = lerp3(pouch, port, Math.sin(Math.min(1, f) * Math.PI)); if (i !== this.shellN) { this.shellN = i; this.events.push('shell'); } }
        else { const pump = Math.sin(seg(p, 0.86, 0.97) * Math.PI); hand = g.fore.clone(); hand.z -= 0.12 * pump; if (this.prevReload < 0.9 && p >= 0.9) this.events.push('pump'); }
        if (g.magNode) g.magNode.setEnabled(p > 0.86);
      } else {
        const rl = this.rl || (this.rl = buildReload(this.key, g, !!s.partial)), pz = kf(rl.pose, p);
        rx += pz[0]; rz += pz[1]; px += pz[2]; py += pz[3]; ry += pz[4];
        if (rl.shake) px += Math.sin(p * 70) * rl.shake * seg(p, 0.1, 0.2) * (1 - seg(p, 0.8, 0.9));
        const h2 = kf(rl.hand, p); hand = new V3(h2[0], h2[1], h2[2]);
        if (g.magNode) { const m = kfMag(rl.mag, p); g.magNode.setEnabled(m[3] > 0); g.magNode.position.set(m[0], m[1], m[2]); }
        const bz = rl.bz ? kf(rl.bz, p)[0] : 0, bn = g.slide || g.bolt;
        if (bn) bn.position.z = (g.slide ? 0 : g.boltRest.z) + bz;
        if (g.fins) { const f = rl.fin ? kf(rl.fin, p)[0] : 0; for (const n of g.fins) n.rotation.y = n.side * f; }
        for (const [t, name] of rl.ev) if (this.prevReload < t && p >= t) this.events.push(name);
        if (rl.steam && p > rl.steam[0] && p < rl.steam[1]) { const k = Math.floor((p - rl.steam[0]) * rl.steam[2]); if (k !== this.steamN) { this.steamN = k; this.events.push('steam'); } }
      }
    } else {
      this.shellN = -1; this.rl = null; this.steamN = -1;
      if (g.magNode) { g.magNode.position.copyFrom(g.magRest); g.magNode.setEnabled(true); }
      if (g.slide) g.slide.position.z = 0; if (g.bolt) g.bolt.position.z = g.boltRest.z; if (g.fins) for (const n of g.fins) n.rotation.y = 0;
    }
    if (this.thrT > 0 && !(p > 0)) {
      const prev = this.thrT; this.thrT += dt / 0.66; const T = this.thrT, bump = Math.sin(Math.min(1, T) * Math.PI);
      py -= 0.09 * bump; rx += 0.14 * bump; rz -= 0.1 * bump;
      const th = kf([[0, 0, -0.07, 0.22], [0.15, -0.14, -0.34, -0.04], [0.3, -0.14, -0.32, -0.02], [0.44, -0.3, -0.2, -0.36], [0.54, 0.02, 0.1, 0.5], [0.64, 0.05, 0.0, 0.52], [0.86, 0, -0.07, 0.22]], Math.min(T, 1));
      hand = new V3(th[0], th[1], th[2]);
      if (this.hg) this.hg.n.setEnabled(T > 0.14 && T < 0.53);
      if (prev < 0.52 && T >= 0.52) this.events.push('gr_release');
      if (T >= 1) { this.thrT = 0; if (this.hg) this.hg.n.setEnabled(false); }
    } else if (this.thrT > 0) { this.thrT = 0; if (this.hg) this.hg.n.setEnabled(false); }
    this.prevReload = p;
    aimState.ads = s.hidden ? 0 : ads; aimState.optic = g.optic;
    this.scopeOv.update(s.hidden ? 0 : s.ads, g.optic, this.cam.fov, innerHeight);
    this.aimT -= dt;
    if (this.aimT <= 0) { this.aimT = 0.1; aimState.enemy = !s.hidden && this._lookingAtEnemy(); }
    rig.position.set(px, py, pz); rig.rotation.set(rx, ry, rz);
    if (!this.handPos.equalsWithEpsilon(hand, 1e-4)) { this.handPos.copyFrom(hand); this._placeHand(hand); }
  }
}
