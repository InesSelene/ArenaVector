// Efectos visuales cortos y baratos: trazadores (pool), chispas de impacto (UNA malla dinámica, 1 draw call),
// marcas en la pared (UNA malla con 32 huecos), casquillos (pool) y explosiones.
import { B } from '../engine/babylon.js';
import { mat } from '../engine/Geometry.js';

const V3 = B.Vector3, MB = B.MeshBuilder;
const SPARK_KINDS = { wall: [1, 0.85, 0.5], metal: [1, 0.6, 0.25], flesh: [1, 0.2, 0.18], shield: [0.35, 0.8, 1], head: [1, 0.15, 0.15], air: [1, 0.9, 0.6] };

export class Fx {
  constructor(scene) {
    this.scene = scene; this.list = []; this.pool = [];
    this._initSparks(96); this._initDecals(32); this._initCasings(8);
  }
  /* ---------- trazadores ---------- */
  _box() { const m = this.pool.pop() || MB.CreateBox('tr', { size: 1 }, this.scene); m.setEnabled(true); m.isPickable = false; return m; }
  tracer(a, b, hex, thick = 0.025, kind = 'wall', normal = null) {
    const len = V3.Distance(a, b); if (len < 0.1) return;
    const t = this._box();
    t.material = mat('tr' + hex, '#000000', { em: hex, noLight: 1 });
    t.scaling.set(thick, thick, len); t.position.copyFrom(V3.Center(a, b)); t.lookAt(b);
    this.list.push({ m: t, life: 0.07, pool: true });
    if (kind) this.impact(b, normal, kind);
  }
  spark(p, hex, d = 0.15, life = 0.12) { this.impact(p, null, 'wall'); }
  boom(p, radius = 4.5) {
    const s = this.boomM || (this.boomM = MB.CreateSphere('bm', { diameter: 1, segments: 8 }, this.scene));
    const m = this.pool2 && this.pool2.length ? this.pool2.pop() : s.clone('bm');
    m.setEnabled(true); m.position.copyFrom(p); m.material = mat('boomM', '#000000', { em: '#ffb052', noLight: 1 }); m.isPickable = false; m.scaling.setAll(1);
    s.setEnabled(false);
    this.list.push({ m, life: 0.35, grow: radius * 3.2, base: 1, pool2: true });
    this.impact(p, null, 'metal', 14);
  }

  /* ---------- chispas: una malla dinámica de N cuadrados ---------- */
  _initSparks(N) {
    this.SN = N; this.sp = [];
    for (let i = 0; i < N; i++) this.sp.push({ l: 0, x: 0, y: 0, z: 0, vx: 0, vy: 0, vz: 0, m: 0.3, s: 0.05, r: 1, g: 1, b: 1 });
    this.spPos = new Float32Array(N * 12); this.spCol = new Float32Array(N * 16);
    const idx = []; for (let i = 0; i < N; i++) idx.push(i * 4, i * 4 + 1, i * 4 + 2, i * 4, i * 4 + 2, i * 4 + 3);
    const m = (this.spMesh = new B.Mesh('sparks', this.scene)), vd = new B.VertexData();
    vd.positions = this.spPos; vd.indices = idx; vd.colors = this.spCol; vd.applyToMesh(m, true);
    m.alwaysSelectAsActiveMesh = true; m.isPickable = false; m.hasVertexAlpha = true; m.setEnabled(false);
    const sm = new B.StandardMaterial('sparksM', this.scene);
    sm.disableLighting = true; sm.emissiveColor = new B.Color3(1, 1, 1); sm.diffuseColor = new B.Color3(0, 0, 0); sm.specularColor = new B.Color3(0, 0, 0);
    sm.alphaMode = B.Engine.ALPHA_ADD; sm.disableDepthWrite = true; sm.fogEnabled = false; sm.backFaceCulling = false;
    m.material = sm; this.spNext = 0; this.spLive = 0;
  }
  /** Chispas en p, saliendo por la normal n (o hacia arriba). kind: wall|metal|flesh|shield|head|air */
  impact(p, n, kind = 'wall', count = 5) {
    const c = SPARK_KINDS[kind] || SPARK_KINDS.wall; if (!n) n = V3.Up();
    for (let i = 0; i < count; i++) {
      const s = this.sp[this.spNext]; this.spNext = (this.spNext + 1) % this.SN;
      const sp = 2 + Math.random() * 4;
      s.x = p.x; s.y = p.y; s.z = p.z;
      s.vx = n.x * sp + (Math.random() - 0.5) * 3.2; s.vy = n.y * sp + (Math.random() - 0.5) * 3.2 + 1; s.vz = n.z * sp + (Math.random() - 0.5) * 3.2;
      s.l = s.m = 0.18 + Math.random() * 0.2; s.s = kind === 'flesh' || kind === 'head' ? 0.05 : 0.035; s.r = c[0]; s.g = c[1]; s.b = c[2];
    }
    this.spLive = 0.5;
  }
  _updSparks(dt) {
    if (this.spLive <= 0) return;
    this.spLive -= dt; const cam = this.scene.activeCamera; if (!cam) return;
    const R = cam.getDirection(B.Axis.X), U = cam.getDirection(B.Axis.Y), P = this.spPos, C = this.spCol; let any = false;
    for (let i = 0; i < this.SN; i++) {
      const s = this.sp[i], o = i * 12, oc = i * 16;
      if (s.l > 0) {
        any = true; s.l -= dt; s.vy -= 11 * dt; s.x += s.vx * dt; s.y += s.vy * dt; s.z += s.vz * dt;
        const k = Math.max(0, s.l / s.m), z = s.s * (0.4 + k), rx = R.x * z, ry = R.y * z, rz = R.z * z, ux = U.x * z, uy = U.y * z, uz = U.z * z;
        P[o] = s.x - rx - ux; P[o + 1] = s.y - ry - uy; P[o + 2] = s.z - rz - uz;
        P[o + 3] = s.x + rx - ux; P[o + 4] = s.y + ry - uy; P[o + 5] = s.z + rz - uz;
        P[o + 6] = s.x + rx + ux; P[o + 7] = s.y + ry + uy; P[o + 8] = s.z + rz + uz;
        P[o + 9] = s.x - rx + ux; P[o + 10] = s.y - ry + uy; P[o + 11] = s.z - rz + uz;
        for (let v = 0; v < 4; v++) { C[oc + v * 4] = s.r; C[oc + v * 4 + 1] = s.g; C[oc + v * 4 + 2] = s.b; C[oc + v * 4 + 3] = k; }
      } else if (P[o] !== 0 || P[o + 1] !== 0) { P.fill(0, o, o + 12); C.fill(0, oc, oc + 16); }
    }
    this.spMesh.setEnabled(any);
    if (any || this.spLive > -0.1) { this.spMesh.updateVerticesData(B.VertexBuffer.PositionKind, P); this.spMesh.updateVerticesData(B.VertexBuffer.ColorKind, C); }
  }

  /* ---------- marcas en la pared: pool de 32 ---------- */
  _initDecals(N) {
    this.DN = N; this.dNext = 0;
    this.dPos = new Float32Array(N * 12); const uv = new Float32Array(N * 8), idx = [];
    for (let i = 0; i < N; i++) { uv.set([0, 0, 1, 0, 1, 1, 0, 1], i * 8); idx.push(i * 4, i * 4 + 1, i * 4 + 2, i * 4, i * 4 + 2, i * 4 + 3); }
    const m = (this.dMesh = new B.Mesh('decals', this.scene)), vd = new B.VertexData();
    vd.positions = this.dPos; vd.uvs = uv; vd.indices = idx; vd.applyToMesh(m, true);
    m.alwaysSelectAsActiveMesh = true; m.isPickable = false;
    const t = new B.DynamicTexture('decalT', { width: 64, height: 64 }, this.scene, true), g = t.getContext();
    const gr = g.createRadialGradient(32, 32, 1, 32, 32, 30); gr.addColorStop(0, 'rgba(8,8,10,.95)'); gr.addColorStop(0.35, 'rgba(14,14,16,.75)'); gr.addColorStop(1, 'rgba(14,14,16,0)');
    g.fillStyle = gr; g.fillRect(0, 0, 64, 64); g.strokeStyle = 'rgba(10,10,12,.5)'; g.lineWidth = 1.2;
    for (let i = 0; i < 6; i++) { const a = (i / 6) * 6.28 + 0.3; g.beginPath(); g.moveTo(32 + Math.cos(a) * 6, 32 + Math.sin(a) * 6); g.lineTo(32 + Math.cos(a) * (14 + (i % 3) * 5), 32 + Math.sin(a) * (14 + (i % 3) * 5)); g.stroke(); }
    t.update(); t.hasAlpha = true;
    const dm = new B.StandardMaterial('decalM', this.scene);
    dm.diffuseTexture = t; dm.useAlphaFromDiffuseTexture = true; dm.disableLighting = true; dm.emissiveColor = new B.Color3(0.05, 0.05, 0.06);
    dm.specularColor = new B.Color3(0, 0, 0); dm.zOffset = -2; dm.backFaceCulling = false; dm.disableDepthWrite = true;
    m.material = dm;
  }
  decal(p, n) {
    if (!n) return;
    const up = Math.abs(n.y) < 0.9 ? V3.Up() : V3.Right(), t = V3.Cross(n, up).normalize(), b = V3.Cross(n, t), s = 0.1 + Math.random() * 0.07, i = this.dNext; this.dNext = (i + 1) % this.DN;
    const c = p.add(n.scale(0.014)), o = i * 12, P = this.dPos, rot = Math.random() * 6.28, cs = Math.cos(rot), sn = Math.sin(rot);
    const corner = (j, a, bb) => { const ta = a * cs - bb * sn, tb = a * sn + bb * cs; P[o + j * 3] = c.x + t.x * ta * s + b.x * tb * s; P[o + j * 3 + 1] = c.y + t.y * ta * s + b.y * tb * s; P[o + j * 3 + 2] = c.z + t.z * ta * s + b.z * tb * s; };
    corner(0, -1, -1); corner(1, 1, -1); corner(2, 1, 1); corner(3, -1, 1);
    this.dMesh.updateVerticesData(B.VertexBuffer.PositionKind, P);
  }

  /* ---------- casquillos expulsados ---------- */
  _initCasings(N) {
    this.cas = [];
    this.brass = mat('brass', '#d8b24a', { spec: 0.7, pow: 40 }); this.shellRed = mat('shellRed', '#c4472f', { spec: 0.3 });
    for (let i = 0; i < N; i++) { const m = MB.CreateBox('casing', { width: 0.016, height: 0.016, depth: 0.045 }, this.scene); m.isPickable = false; m.setEnabled(false); this.cas.push({ m, l: 0, v: new V3(), w: new V3() }); }
    this.casN = 0;
  }
  casing(pos, vel, shell = false) {
    const c = this.cas[this.casN]; this.casN = (this.casN + 1) % this.cas.length;
    c.m.setEnabled(true); c.m.position.copyFrom(pos); c.m.material = shell ? this.shellRed : this.brass; c.m.scaling.setAll(shell ? 1.8 : 1);
    c.v.copyFrom(vel); c.w.set((Math.random() - 0.5) * 30, (Math.random() - 0.5) * 30, (Math.random() - 0.5) * 30); c.l = 0.9; c.m.rotation.set(Math.random() * 6, Math.random() * 6, 0);
  }
  _updCasings(dt) {
    for (const c of this.cas) {
      if (c.l <= 0) continue; c.l -= dt;
      if (c.l <= 0) { c.m.setEnabled(false); continue; }
      c.v.y -= 14 * dt; c.m.position.addInPlace(c.v.scale(dt)); c.m.rotation.x += c.w.x * dt; c.m.rotation.y += c.w.y * dt;
      if (c.m.position.y < (this.floorY || 0) + 0.02 && c.v.y < 0) { c.v.y *= -0.3; c.v.x *= 0.5; c.v.z *= 0.5; c.w.scaleInPlace(0.4); c.m.position.y = (this.floorY || 0) + 0.02; }
    }
  }

  update(dt) {
    for (let i = this.list.length - 1; i >= 0; i--) {
      const f = this.list[i]; f.life -= dt;
      if (f.grow) f.m.scaling.setAll(1 + (0.35 - f.life) * f.grow);
      if (f.life <= 0) {
        if (f.pool) { f.m.setEnabled(false); this.pool.push(f.m); }
        else if (f.pool2) { f.m.setEnabled(false); (this.pool2 = this.pool2 || []).push(f.m); }
        else f.m.dispose();
        this.list.splice(i, 1);
      }
    }
    this._updSparks(dt); this._updCasings(dt);
  }
}
