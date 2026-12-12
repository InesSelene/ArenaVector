// Armas en el suelo: puntos fijos que reaparecen + armas soltadas (30 s).
import { B } from '../engine/babylon.js';
import { mat, mergeChildren } from '../engine/Geometry.js';
import { buildWeapon, WEAPONS } from './weapons.js';
import { teamMat } from './soldier.js';

const V3 = B.Vector3, MB = B.MeshBuilder;
export const RESPAWN = 30000, DROP_TTL = 30000, REACH = 1.9;

function labelMat(scene, w) {
  const key = 'lbl' + w;
  const t = new B.DynamicTexture(key, { width: 320, height: 64 }, scene, true), g = t.getContext();
  g.font = '700 34px "Trebuchet MS",system-ui,sans-serif'; g.textAlign = 'center'; g.textBaseline = 'middle';
  g.lineWidth = 7; g.strokeStyle = 'rgba(0,0,0,.85)'; g.strokeText(WEAPONS[w].name, 160, 34);
  g.fillStyle = WEAPONS[w].col; g.fillText(WEAPONS[w].name, 160, 34); t.update(); t.hasAlpha = true;
  const m = mat(key, '#000000', { emTex: t, noLight: true }); m.opacityTexture = t; m.backFaceCulling = false; m.fogEnabled = false;
  return m;
}

export class Pickups {
  constructor(scene, defs) {
    this.scene = scene; this.spawns = []; this.drops = new Map(); this.defs = defs; this.t = 0;
  }
  _model(w, scale = 1.3) {
    const n = new B.TransformNode('pick', this.scene);
    const g = buildWeapon(w, '#9aa6b2', n, V3.Zero(), teamMat('#9aa6b2'));
    g.scaling.setAll(scale);
    const ring = MB.CreateTorus('pr', { diameter: 1.2, thickness: 0.05, tessellation: 20 }, this.scene);
    ring.parent = n; ring.position.y = -0.85; ring.material = mat('gEm' + w, '#000000', { em: WEAPONS[w].col, noLight: true }); ring.isPickable = false;
    const lb = MB.CreatePlane('keep', { width: 1.1, height: 0.22 }, this.scene);
    lb.parent = n; lb.position.y = 0.55; lb.billboardMode = B.Mesh.BILLBOARDMODE_ALL; lb.material = labelMat(this.scene, w); lb.isPickable = false;
    n.label = lb; lb.setEnabled(false);
    return n;
  }
  /** Cambia de mapa: descarta los puntos de arma anteriores y crea los del nuevo. */
  setDefs(defs) {
    for (const s of this.spawns) s.node.dispose();
    this.spawns = []; this.clearDrops(); this.defs = defs; this.build();
  }
  build() {
    this.defs.forEach((d, i) => {
      const n = this._model(d.w); n.position.set(d.p[0], d.p[1] + 0.9, d.p[2]);
      this.spawns.push({ i, w: d.w, p: d.p, on: true, at: 0, node: n });
    });
  }
  setSpawn(i, on) { const s = this.spawns[i]; if (!s) return; s.on = on; s.node.setEnabled(on); }
  addDrop(d) { // {id,w,a,r,p,t}
    if (this.drops.has(d.id)) return;
    const n = this._model(d.w, 1.1); n.position.set(d.p[0], d.p[1] + 0.8, d.p[2]);
    this.drops.set(d.id, { ...d, ttl: DROP_TTL, node: n });
  }
  removeDrop(id) { const d = this.drops.get(id); if (d) { d.node.dispose(); this.drops.delete(id); } }
  clearDrops() { for (const id of [...this.drops.keys()]) this.removeDrop(id); }
  /** Elemento recogible más cercano a la posición (suelo). */
  nearest(pos) {
    let best = null, bd = REACH;
    const test = (p, y) => { const d = Math.hypot(pos.x - p[0], pos.z - p[2]); return d < bd && Math.abs(pos.y - y) < 1.6 ? d : -1; };
    for (const s of this.spawns) if (s.on) { const d = test(s.p, s.p[1]); if (d >= 0) { bd = d; best = { kind: 'spawn', id: s.i, w: s.w }; } }
    for (const [id, dr] of this.drops) { const d = test(dr.p, dr.p[1]); if (d >= 0) { bd = d; best = { kind: 'drop', id, w: dr.w, a: dr.a, r: dr.r }; } }
    return best;
  }
  update(dt, camPos, auth, onExpire) {
    this.t += dt;
    for (const s of this.spawns) if (s.on) {
      s.node.rotation.y += dt * 1.5; s.node.position.y = s.p[1] + 0.9 + Math.sin(this.t * 2 + s.i) * 0.06;
      { const d2 = V3.DistanceSquared(camPos, s.node.position); s.node.label.setEnabled(d2 < 170 && d2 > 7); }
    }
    for (const [id, d] of this.drops) {
      d.node.rotation.y += dt * 1.5; d.ttl -= dt * 1000;
      { const d2 = V3.DistanceSquared(camPos, d.node.position); d.node.label.setEnabled(d2 < 170 && d2 > 7); }
      if (d.ttl < 5000) d.node.setEnabled(Math.floor(d.ttl / 200) % 2 === 0);
      if (d.ttl <= 0) { if (auth) onExpire(id); }
    }
  }
  /** Respawn de puntos (solo autoridad). */
  tickRespawn(now, onBack) { for (const s of this.spawns) if (!s.on && now > s.at) { this.setSpawn(s.i, true); onBack(s.i); } }
}
