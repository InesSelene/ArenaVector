// Movimiento con elipsoide, gravedad, suelo, plataformas de salto y raycasts con filtro.
import { B } from './babylon.js';

const V3 = B.Vector3;
export const levelOnly = (m) => !!(m.metadata && m.metadata.level);

export class Physics {
  constructor(scene, { gravity = 19, speed = 7.2, jump = 7.4 } = {}) {
    this.scene = scene; this.g = gravity; this.speed = speed; this.jump = jump;
    this.pads = [];
    this.ray = new B.Ray(V3.Zero(), new V3(0, -1, 0), 0.32);
    this.onPad = null;
    this.killY = -10; this.fallTo = [0, 1, -30]; this.onFall = null; // abismo del mapa activo (p. ej. lava)
  }
  makeMover(p) {
    const c = B.MeshBuilder.CreateBox('col', { size: 0.5 }, this.scene);
    c.isVisible = false; c.isPickable = false;
    c.ellipsoid = new V3(0.38, 0.9, 0.38); c.ellipsoidOffset = new V3(0, 0.9, 0);
    c.position.set(p[0], p[1], p[2]);
    return { c, vy: 0, vx: 0, vz: 0, ground: false };
  }
  /** Avanza un mover. wx,wz = dirección deseada (módulo ≤ 1) en el mundo. */
  step(m, wx, wz, jump, dt, speedMul = 1) {
    const sp = this.speed * speedMul, input = wx || wz;
    if (m.ground || input) {
      const acc = m.ground ? 14 : 3.5;
      m.vx += (wx * sp - m.vx) * Math.min(1, acc * dt);
      m.vz += (wz * sp - m.vz) * Math.min(1, acc * dt);
    }
    if (m.ground) {
      if (jump) { m.vy = this.jump; m.ground = false; }
      for (const p of this.pads) {
        if (Math.hypot(m.c.position.x - p.p[0], m.c.position.z - p.p[2]) < 1.2 && m.c.position.y < 0.3) {
          m.vx = p.v[0]; m.vy = p.v[1]; m.vz = p.v[2]; m.ground = false;
          if (this.onPad) this.onPad(m);
        }
      }
    }
    m.vy -= this.g * dt; if (m.vy < -30) m.vy = -30;
    const y0 = m.c.position.y;
    m.c.moveWithCollisions(new V3(m.vx * dt, m.vy * dt, m.vz * dt));
    this.ray.origin.set(m.c.position.x, m.c.position.y + 0.2, m.c.position.z);
    const h = this.scene.pickWithRay(this.ray, levelOnly);
    const moved = m.c.position.y - y0;
    if (m.vy <= 0 && (h.hit || moved > m.vy * dt * 0.5 + 1e-4)) {
      m.ground = true; m.vy = 0;
      if (h.hit) m.c.position.y = Math.max(m.c.position.y, h.pickedPoint.y);
    } else m.ground = false;
    if (m.vy > 0 && moved < m.vy * dt * 0.3) m.vy = 0;
    if (m.c.position.y < this.killY) { if (this.onFall) this.onFall(m); m.c.position.set(...this.fallTo); m.vx = m.vy = m.vz = 0; }
  }
  /** Raycast con filtro de predicado sobre mallas. */
  cast(o, dir, range, filter) {
    return this.scene.pickWithRay(new B.Ray(o, dir, range), filter);
  }
  visible(a, b) {
    const d = b.subtract(a), L = d.length();
    return !this.scene.pickWithRay(new B.Ray(a, d.normalize(), L), levelOnly).hit;
  }
}
