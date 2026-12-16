// Arma en primera persona: balanceo, retroceso, recarga por fases, apuntar (ADS), cambio y golpe.
import { B } from '../engine/babylon.js';
import { bev, mat, mergeChildren, C3 } from '../engine/Geometry.js';
import { buildWeapon, WEAPONS } from './weapons.js';
import { teamMat, team2Mat, suitMat, darkMat, gloveMat } from './soldier.js';

const V3 = B.Vector3, MB = B.MeshBuilder, UP = new V3(0, 1, 0);
const SC = 0.52;
const clamp01 = (x) => Math.max(0, Math.min(1, x));
const sm = (x) => { x = clamp01(x); return x * x * (3 - 2 * x); };
const seg = (p, a, b) => sm((p - a) / (b - a));
const lerp3 = (a, b, t) => new V3(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t);

/** Estado compartido con el HUD: ads (0..1), optic (tipo de mira del arma en mano), enemy (la mira apunta a un enemigo). */
export const aimState = { ads: 0, optic: null, enemy: false };

export class ViewModel {
  constructor(scene, cam) {
    this.scene = scene; this.cam = cam; this.aimT = 0; this.swayT = 0;
    this.root = new B.TransformNode('view', scene); this.root.parent = cam;
    this.rig = new B.TransformNode('rig', scene); this.rig.parent = this.root;
    this.key = null; this.g = null; this.swapT = 1; this.prevReload = 0; this.shellN = 0;
    this.flash = MB.CreatePlane('flash', { size: 0.22 }, scene);
    this.flash.material = mat('flashM', '#000000', { em: '#ffffff', noLight: 1 }); this.flash.material.backFaceCulling = false;
    this.flash.isVisible = false; this.flash.isPickable = false; this.flash.renderingGroupId = 1;
    this.flashT = 0; this.events = [];
    this.bobT = 0; this.melee = 0;
  }
  setWeapon(key, lo, noAnim, cfg) {
    if (this.g) { this.flash.parent = null; this.g.dispose(false, false); this.g = null; if (this.armL) { this.armL.dispose(); this.armL = null; } }
    this.key = key; const A = teamMat(lo.c1), A2 = team2Mat(lo.c2);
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
    const cap = MB.CreateCapsule('keep', { radius: 0.056, height: 1, tessellation: 8, subdivisions: 1 }, this.scene);
    const an = new B.TransformNode('armL', this.scene); an.parent = g; cap.parent = an; cap.material = suit;
    const pl = bev(0.125, 0.17, 0.125, 0.04, 0.85); pl.name = 'keep'; pl.parent = an; pl.material = A;
    const wr = MB.CreateCylinder('keep', { diameter: 0.125, height: 0.045, tessellation: 10 }, this.scene); wr.parent = an; wr.material = dark;
    const st = bev(0.018, 0.09, 0.012, 0.004); st.name = 'keep'; st.parent = an; st.material = glow; st.position.z = 0.067;
    this.armPlate = pl; this.armWrist = wr; this.armStrip = st;
    an.rotationQuaternion = new B.Quaternion(); this.armL = an; this.armCap = cap; this.armBase = new V3(-0.32, -0.3, -0.46);
    g.getChildMeshes().forEach((m) => { m.renderingGroupId = 1; m.isPickable = false; });
    this.noflash = !!(g.cfg && g.cfg.muzzle === 'supp'); this.flash.parent = g.muzzle; this.flash.position.setAll(0);
    this.flash.material.emissiveColor = C3(WEAPONS[key].col).scale(0.6).add(new B.Color3(0.4, 0.4, 0.4));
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
  kick() { if (this.noflash) return; this.flashT = 0.055; this.flash.rotation.z = Math.random() * 3; const k = 0.55 + Math.random() * 0.5; this.flash.scaling.set(k * 1.25, k, 1); this.flash.isVisible = true; }
  startMelee() { this.melee = 1; }
  /** s = {ads, speed, reload (0..1, 0 = no), recoil, hidden, dt} */
  update(dt, s) {
    this.events.length = 0;
    const g = this.g; if (!g) return;
    this.root.setEnabled(!s.hidden);
    if (this.flashT > 0) { this.flashT -= dt; if (this.flashT <= 0) this.flash.isVisible = false; }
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
    let hand = g.fore.clone(), magVis = true, magPos = null;
    const p = s.reload;
    if (p > 0) {
      const type = WEAPONS[this.key].shells ? 'shell' : this.key === 'arc' ? 'vent' : 'mag';
      const tilt = seg(p, 0, 0.12) * (1 - seg(p, 0.9, 1));
      if (type === 'mag') {
        rz -= 0.38 * tilt; rx += 0.28 * tilt; py -= 0.035 * tilt; px -= 0.02 * tilt;
        const md = g.magDir, mr = g.magRest;
        const a = seg(p, 0.0, 0.2), out = seg(p, 0.2, 0.4), away = seg(p, 0.4, 0.5), fresh = seg(p, 0.5, 0.7), ins = seg(p, 0.7, 0.82), toCh = seg(p, 0.82, 0.9), back = seg(p, 0.95, 1);
        if (p < 0.2) hand = lerp3(g.fore, mr, a);
        else if (p < 0.4) { hand = mr.add(md.scale(0.28 * out)); magPos = hand.clone(); }
        else if (p < 0.5) { hand = mr.add(md.scale(0.28 + 0.24 * away)); magVis = false; }
        else if (p < 0.7) { hand = mr.add(md.scale(0.52 - 0.24 * fresh)); magPos = hand.clone(); }
        else if (p < 0.82) { hand = mr.add(md.scale(0.28 * (1 - ins))); magPos = hand.clone(); }
        else if (p < 0.9) hand = lerp3(mr, g.charge, toCh);
        else if (p < 0.95) { hand = g.charge.clone(); hand.z -= 0.09 * Math.sin(((p - 0.9) / 0.05) * Math.PI); }
        else hand = lerp3(g.charge, g.fore, back);
        if (this.prevReload < 0.3 && p >= 0.3) this.events.push('reload_out');
        if (this.prevReload < 0.72 && p >= 0.72) this.events.push('reload_in');
        if (this.prevReload < 0.91 && p >= 0.91) this.events.push('reload_rack');
        if (magPos && g.magNode) g.magNode.position.copyFrom(magPos); else if (g.magNode) g.magNode.position.copyFrom(g.magRest);
        if (p >= 0.7 && p < 0.82 && g.magNode) g.magNode.position.copyFrom(mr.add(md.scale(0.28 * (1 - ins))));
      } else if (type === 'shell') {
        rx += 0.45 * tilt; rz -= 0.22 * tilt; py -= 0.03 * tilt;
        const n = 5, ph = p / 0.86, i = Math.floor(ph * n), f = ph * n - i;
        if (p < 0.86) { const pouch = new V3(0.0, -0.3, 0.02), port = new V3(0, -0.06, 0.12); hand = lerp3(pouch, port, Math.sin(Math.min(1, f) * Math.PI)); if (i !== this.shellN) { this.shellN = i; this.events.push('shell'); } }
        else { const pump = Math.sin(seg(p, 0.86, 0.97) * Math.PI); hand = g.fore.clone(); hand.z -= 0.12 * pump; if (this.prevReload < 0.9 && p >= 0.9) this.events.push('reload_rack'); }
        if (g.magNode) g.magNode.setEnabled(p > 0.86);
      } else { // ventilar (arco)
        rx += 0.3 * tilt; rz -= 0.2 * tilt; px += Math.sin(p * 60) * 0.004 * tilt;
        if (this.prevReload < 0.05 && p >= 0.05) this.events.push('vent');
      }
      if (g.magNode && type === 'mag') g.magNode.setEnabled(magVis);
    } else {
      this.shellN = -1;
      if (g.magNode) { g.magNode.position.copyFrom(g.magRest); g.magNode.setEnabled(true); }
    }
    this.prevReload = p;
    aimState.ads = s.hidden ? 0 : ads; aimState.optic = g.optic;
    this.aimT -= dt;
    if (this.aimT <= 0) { this.aimT = 0.1; aimState.enemy = !s.hidden && this._lookingAtEnemy(); }
    rig.position.set(px, py, pz); rig.rotation.set(rx, ry, rz);
    if (!this.handPos.equalsWithEpsilon(hand, 1e-4)) { this.handPos.copyFrom(hand); this._placeHand(hand); }
  }
}
