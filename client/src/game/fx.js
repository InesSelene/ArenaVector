// Efectos visuales cortos: trazadores, chispas de impacto, explosiones.
import { B } from '../engine/babylon.js';
import { mat } from '../engine/Geometry.js';

const V3 = B.Vector3, MB = B.MeshBuilder;

export class Fx {
  constructor(scene) { this.scene = scene; this.list = []; this.pool = []; }
  _box() { const m = this.pool.pop() || MB.CreateBox('tr', { size: 1 }, this.scene); m.setEnabled(true); m.isPickable = false; return m; }
  tracer(a, b, hex, thick = 0.025) {
    const len = V3.Distance(a, b); if (len < 0.1) return;
    const t = this._box();
    t.material = mat('tr' + hex, '#000000', { em: hex, noLight: 1 });
    t.scaling.set(thick, thick, len); t.position.copyFrom(V3.Center(a, b)); t.lookAt(b);
    this.list.push({ m: t, life: 0.07, pool: true });
    this.spark(b, hex, 0.15);
  }
  spark(p, hex, d = 0.15, life = 0.12) {
    const s = MB.CreateSphere('sp', { diameter: d, segments: 4 }, this.scene);
    s.position.copyFrom(p); s.material = mat('tr' + hex, '#000000', { em: hex, noLight: 1 }); s.isPickable = false;
    this.list.push({ m: s, life });
  }
  boom(p, radius = 4.5) {
    const s = MB.CreateSphere('bm', { diameter: 1, segments: 8 }, this.scene);
    s.position.copyFrom(p); s.material = mat('boomM', '#000000', { em: '#ffb052', noLight: 1 }); s.isPickable = false;
    this.list.push({ m: s, life: 0.35, grow: radius * 3.2, base: 1 });
  }
  update(dt) {
    for (let i = this.list.length - 1; i >= 0; i--) {
      const f = this.list[i]; f.life -= dt;
      if (f.grow) f.m.scaling.setAll(1 + (0.35 - f.life) * f.grow);
      if (f.life <= 0) { if (f.pool) { f.m.setEnabled(false); this.pool.push(f.m); } else f.m.dispose(); this.list.splice(i, 1); }
    }
  }
}
