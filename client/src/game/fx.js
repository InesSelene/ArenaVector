// Efectos visuales cortos y baratos: trazadores (pool), chispas de impacto (UNA malla dinámica, 1 draw call),
// marcas en la pared (UNA malla con 32 huecos), casquillos (pool) y explosiones.
import { B } from '../engine/babylon.js';
import { mat } from '../engine/Geometry.js';

const V3 = B.Vector3, MB = B.MeshBuilder;
const SPARK_KINDS = { wall: [1, 0.85, 0.5], metal: [1, 0.6, 0.25], flesh: [1, 0.2, 0.18], shield: [0.35, 0.8, 1], head: [1, 0.15, 0.15], air: [1, 0.9, 0.6], wood: [0.85, 0.6, 0.35], dirt: [0.6, 0.47, 0.33], ice: [0.8, 0.95, 1], energy: [1, 0.45, 0.85], fire: [1, 0.65, 0.25] };
// color del polvo que levanta cada material al recibir un impacto
const DUST = { wall: [0.62, 0.62, 0.6], wood: [0.5, 0.36, 0.22], dirt: [0.42, 0.33, 0.24], ice: [0.85, 0.95, 1] };
/** Tipo de impacto según el nombre del material de la malla golpeada. */
export function kindOf(name) {
  name = name || '';
  if (/Metal|Rib|Trim|Ring|Core/.test(name)) return 'metal';
  if (/Crate|Bark|Planter/.test(name)) return 'wood';
  if (/Soil|Leaf/.test(name)) return 'dirt';
  if (/Ice|Snow|Lake|Water|Glass/.test(name)) return 'ice';
  return 'wall';
}

export class Fx {
  constructor(scene) {
    this.scene = scene; this.list = []; this.pool = []; this.lowQ = false; this.light = null;
    this._initSparks(260); this._initDecals(32); this._initCasings(8);
  }
  /* ---------- trazadores ---------- */
  _box() { const m = this.pool.pop() || MB.CreateBox('tr', { size: 1 }, this.scene); m.setEnabled(true); m.isPickable = false; return m; }
  tracer(a, b, hex, thick = 0.025, kind = 'wall', normal = null, life = 0.07) {
    const len = V3.Distance(a, b); if (len < 0.1) return;
    const t = this._box();
    t.material = mat('tr' + hex, '#000000', { em: hex, noLight: 1 });
    t.scaling.set(thick, thick, len); t.position.copyFrom(V3.Center(a, b)); t.lookAt(b);
    this.list.push({ m: t, life, fade: life > 0.1 ? life : 0, pool: true });
    if (kind) this.impact(b, normal, kind);
  }
  /** Trazadora de bala: un trazo corto y fino que VIAJA desde la boca hasta el impacto (no una barra fija que, de cerca, parece salir de otro sitio). */
  streak(a, b, hex, thick = 0.012, kind = 'wall', normal = null, len = 5, speed = 320) {
    const L = V3.Distance(a, b); if (L < 0.1) return;
    const t = this._box();
    t.material = mat('tr' + hex, '#000000', { em: hex, noLight: 1 });
    t.scaling.set(thick, thick, 0.05); t.position.copyFrom(a); t.lookAt(b); t.visibility = 1;
    this.list.push({ m: t, life: 1e9, pool: true, streak: true, a: a.clone(), b: b.clone(), dir: b.subtract(a).normalize(), L, s: 0, sp: speed, len: Math.min(len, L), kind, normal, hit: false, tmp: new V3() });
  }
  /** Fogonazo breve (billboard) en p, para soldados ajenos: barato, de un pool pequeño. */
  muzzleFlash(p, hex, size = 0.35) {
    if (!this.mfPool) { this.mfPool = []; this.mfT = null; }
    let m = this.mfPool.find((q) => !q.isEnabled());
    if (!m) { if (this.mfPool.length >= 6) return; m = MB.CreatePlane('mf', { size: 1 }, this.scene); m.billboardMode = B.Mesh.BILLBOARDMODE_ALL; m.isPickable = false; this.mfPool.push(m); }
    if (!this.mfMat) { const t = new B.DynamicTexture('mfT', { width: 64, height: 64 }, this.scene, true), g = t.getContext(), r = g.createRadialGradient(32, 32, 1, 32, 32, 31); r.addColorStop(0, '#fff'); r.addColorStop(0.3, '#ffd9a0'); r.addColorStop(1, '#000'); g.fillStyle = r; g.fillRect(0, 0, 64, 64); t.update(); this.mfMat = new B.StandardMaterial('mfM', this.scene); this.mfMat.emissiveTexture = t; this.mfMat.disableLighting = true; this.mfMat.diffuseColor = B.Color3.Black(); this.mfMat.specularColor = B.Color3.Black(); this.mfMat.alphaMode = B.Engine.ALPHA_ADD; this.mfMat.disableDepthWrite = true; this.mfMat.backFaceCulling = false; this.mfMat.fogEnabled = false; }
    m.material = this.mfMat; m.position.copyFrom(p); m.scaling.setAll(size * (0.8 + Math.random() * 0.5)); m.setEnabled(true);
    this.list.push({ m, life: 0.05, mf: true });
  }
  spark(p, hex, d = 0.15, life = 0.12) { this.impact(p, null, 'wall'); }
  /** Explosión: destello, bola de fuego que se expande y se oscurece en humo, onda en anillo sobre el suelo, chispas + escombros,
   *  columna de humo, luz breve y marca quemada que se desvanece. Todo de pools (en calidad baja, menos partículas). ground = {p, n} opcional. */
  boom(p, radius = 4.5, ground = null) {
    if (!this.boomS) {
      this.boomS = MB.CreateSphere('bm', { diameter: 1, segments: 8 }, this.scene); this.boomS.setEnabled(false);
      this.boomR = MB.CreateTorus('bring', { diameter: 1, thickness: 0.05, tessellation: 32 }, this.scene); this.boomR.setEnabled(false);
      this.boomF = MB.CreateSphere('bflash', { diameter: 1, segments: 6 }, this.scene); this.boomF.setEnabled(false);
      this.mFire = mat('boomM', '#000000', { em: '#ff8a2e', noLight: 1 }); this.mRing = mat('boomRing', '#000000', { em: '#ffd9a0', noLight: 1 }); this.mFlash = mat('boomFl', '#000000', { em: '#ffffff', noLight: 1 });
      this.mSmoke = mat('boomSmoke', '#34302c', { spec: 0, noLight: 1 }); this.mCore = mat('boomCore', '#000000', { em: '#ffc15a', noLight: 1 });
      this.boomPool = []; this.colQ = [];
    }
    const lo = this.lowQ;
    const mk = (src, mt) => { const m = (this.boomPool.find((q) => q.src === src && !q.m.isEnabled()) || {}).m || (() => { const c = src.clone('bx'); this.boomPool.push({ src, m: c }); return c; })(); m.setEnabled(true); m.material = mt; m.isPickable = false; m.position.copyFrom(p); m.scaling.setAll(0.2); m.visibility = 1; return m; };
    const fl = mk(this.boomF, this.mFlash), core = mk(this.boomS, this.mCore), fb = mk(this.boomS, this.mFire), sm = mk(this.boomS, this.mSmoke), rg = mk(this.boomR, this.mRing);
    const gy = ground ? ground.p.y : p.y; rg.position.set(p.x, gy + 0.08, p.z); sm.visibility = 0;
    this.list.push({ m: fl, life: 0.12, max: 0.12, kind: 'flash', r: radius * 0.6 }, { m: core, life: 0.22, max: 0.22, kind: 'core', r: radius * 0.7 }, { m: fb, life: 0.5, max: 0.5, kind: 'fire', r: radius * 1.0 },
      { m: sm, life: 1.5, max: 1.5, kind: 'smokeball', r: radius * 1.15 }, { m: rg, life: 0.5, max: 0.5, kind: 'ring', r: radius * 2.6 });
    // chispas calientes y escombros (misma malla de partículas)
    const nSp = lo ? 10 : 26, nDb = lo ? 8 : 22;
    this.impact(p, V3.Up(), 'fire', nSp);
    for (let i = 0; i < nDb; i++) {
      const q = this.sp[this.spNext], a = Math.random() * 6.283, v = (4 + Math.random() * 8) * (0.6 + radius * 0.12); this.spNext = (this.spNext + 1) % this.SN;
      q.x = p.x; q.y = p.y + 0.2; q.z = p.z; q.vx = Math.cos(a) * v; q.vz = Math.sin(a) * v; q.vy = 3 + Math.random() * 7; q.gr = 16; q.puff = 0; q.l = q.m = 0.5 + Math.random() * 0.6; q.s = 0.05 + Math.random() * 0.06;
      if (i % 3) { q.r = 0.32; q.g = 0.26; q.b = 0.2; } else { q.r = 1; q.g = 0.55; q.b = 0.15; }
    }
    // anillo de polvo a ras de suelo que sale disparado hacia fuera
    for (let i = 0; i < (lo ? 6 : 14); i++) { const a = (i / (lo ? 6 : 14)) * 6.283 + Math.random() * 0.4; this.puff(new V3(p.x, gy + 0.2, p.z), new V3(Math.cos(a) * (5 + Math.random() * 3), 0.3, Math.sin(a) * (5 + Math.random() * 3)), [0.5, 0.45, 0.4], 0.5 + Math.random() * 0.4, 0.9 + Math.random() * 0.3); }
    // columna de humo: se va soltando durante ~1 s
    this.colQ.push({ p: p.clone(), t: 0, n: lo ? 6 : 14 });
    if (ground && ground.n && this.scorchMark) this.scorchMark(ground.p, ground.n, radius);
    this.flashLight(p.add(new V3(0, 1, 0)), '#ffb066', 2.4, 0.3, 16);
  }
  /** Marca quemada en el suelo: pool de 4 discos que se desvanecen. */
  scorchMark(p, n, radius) {
    if (!this.scPool) {
      const t = new B.DynamicTexture('scT', { width: 128, height: 128 }, this.scene, true), g = t.getContext(), r = g.createRadialGradient(64, 64, 4, 64, 64, 62);
      r.addColorStop(0, 'rgba(6,5,4,.95)'); r.addColorStop(0.45, 'rgba(14,11,9,.7)'); r.addColorStop(0.8, 'rgba(20,16,12,.25)'); r.addColorStop(1, 'rgba(20,16,12,0)'); g.fillStyle = r; g.fillRect(0, 0, 128, 128);
      for (let i = 0; i < 14; i++) { const a = i * 0.9, l = 38 + (i % 4) * 7; g.strokeStyle = 'rgba(8,6,5,.5)'; g.lineWidth = 2; g.beginPath(); g.moveTo(64 + Math.cos(a) * 16, 64 + Math.sin(a) * 16); g.lineTo(64 + Math.cos(a) * l, 64 + Math.sin(a) * l); g.stroke(); }
      t.update(); t.hasAlpha = true;
      const m = new B.StandardMaterial('scM', this.scene); m.diffuseTexture = t; m.useAlphaFromDiffuseTexture = true; m.disableLighting = true; m.emissiveColor = B.Color3.Black(); m.specularColor = B.Color3.Black(); m.zOffset = -3; m.backFaceCulling = false; m.disableDepthWrite = true; this.scMat = m;
      this.scPool = []; for (let i = 0; i < 4; i++) { const q = MB.CreatePlane('scorch', { size: 1 }, this.scene); q.material = m; q.isPickable = false; q.setEnabled(false); this.scPool.push(q); }
      this.scNext = 0;
    }
    const q = this.scPool[this.scNext]; this.scNext = (this.scNext + 1) % this.scPool.length;
    this.list = this.list.filter((f) => f.m !== q);
    q.setEnabled(true); q.visibility = 1; q.position.copyFrom(p).addInPlace(n.scale(0.025)); q.lookAt(p.add(n)); q.rotation.z = Math.random() * 6.28; q.scaling.setAll(radius * 1.5);
    this.list.push({ m: q, life: 9, max: 9, scorch: true });
  }
  /** Luz puntual reutilizable (solo calidad media/alta): destello breve que decae. */
  flashLight(p, hex, intensity, life, range = 8) {
    if (this.lowQ) return;
    const L = this.light || (this.light = new B.PointLight('fxl', V3.Zero(), this.scene));
    L.position.copyFrom(p); L.diffuse = B.Color3.FromHexString(hex); L.specular = L.diffuse.scale(0.25); L.range = range; L.intensity = intensity; this.lt = life; this.lmax = life; this.lint = intensity;
  }
  /** Bocanada de humo/vapor (partícula blanda que crece y se desvanece). */
  puff(p, v, col, size = 0.3, life = 0.8) {
    const s = this.sp[this.spNext]; this.spNext = (this.spNext + 1) % this.SN;
    s.x = p.x; s.y = p.y; s.z = p.z; s.vx = v.x; s.vy = v.y; s.vz = v.z; s.l = s.m = life; s.s = size; s.r = col[0]; s.g = col[1]; s.b = col[2]; s.puff = 1; s.gr = 0; this.spLive = Math.max(this.spLive, life + 0.2);
  }

  /* ---------- chispas: una malla dinámica de N cuadrados ---------- */
  _initSparks(N) {
    this.SN = N; this.sp = [];
    for (let i = 0; i < N; i++) this.sp.push({ l: 0, x: 0, y: 0, z: 0, vx: 0, vy: 0, vz: 0, m: 0.3, s: 0.05, r: 1, g: 1, b: 1, puff: 0, gr: 11 });
    this.spPos = new Float32Array(N * 12); this.spCol = new Float32Array(N * 16);
    const idx = []; for (let i = 0; i < N; i++) idx.push(i * 4, i * 4 + 1, i * 4 + 2, i * 4, i * 4 + 2, i * 4 + 3);
    const m = (this.spMesh = new B.Mesh('sparks', this.scene)), vd = new B.VertexData();
    const uv = new Float32Array(N * 8); for (let i = 0; i < N; i++) uv.set([0, 0, 1, 0, 1, 1, 0, 1], i * 8);
    vd.positions = this.spPos; vd.indices = idx; vd.colors = this.spCol; vd.uvs = uv; vd.applyToMesh(m, true);
    m.alwaysSelectAsActiveMesh = true; m.isPickable = false; m.hasVertexAlpha = true; m.setEnabled(false);
    const sm = new B.StandardMaterial('sparksM', this.scene);
    const st = new B.DynamicTexture('sparkT', { width: 64, height: 64 }, this.scene, true), sg = st.getContext(), gr = sg.createRadialGradient(32, 32, 0, 32, 32, 31);
    gr.addColorStop(0, '#ffffff'); gr.addColorStop(0.35, '#b0b0b0'); gr.addColorStop(1, '#000000'); sg.fillStyle = gr; sg.fillRect(0, 0, 64, 64); st.update(); sm.emissiveTexture = st;
    sm.disableLighting = true; sm.emissiveColor = new B.Color3(0, 0, 0); sm.diffuseColor = new B.Color3(0, 0, 0); sm.specularColor = new B.Color3(0, 0, 0);
    sm.alphaMode = B.Engine.ALPHA_ADD; sm.disableDepthWrite = true; sm.fogEnabled = false; sm.backFaceCulling = false;
    m.material = sm; this.spNext = 0; this.spLive = 0;
  }
  /** Chispas en p, saliendo por la normal n (o hacia arriba). kind: wall|metal|flesh|shield|head|air */
  impact(p, n, kind = 'wall', count = 5) {
    const c = SPARK_KINDS[kind] || SPARK_KINDS.wall; if (!n) n = V3.Up();
    const big = kind === 'fire' ? 2.2 : 1;
    for (let i = 0; i < count; i++) {
      const s = this.sp[this.spNext]; this.spNext = (this.spNext + 1) % this.SN;
      const sp = (2 + Math.random() * 4) * big;
      s.x = p.x; s.y = p.y; s.z = p.z; s.puff = 0; s.gr = 11;
      s.vx = n.x * sp + (Math.random() - 0.5) * 3.2 * big; s.vy = n.y * sp + (Math.random() - 0.5) * 3.2 * big + 1; s.vz = n.z * sp + (Math.random() - 0.5) * 3.2 * big;
      s.l = s.m = 0.18 + Math.random() * 0.2; s.s = kind === 'flesh' || kind === 'head' ? 0.05 : kind === 'fire' ? 0.07 : 0.035; s.r = c[0]; s.g = c[1]; s.b = c[2];
    }
    const d = DUST[kind]; if (d && count <= 6) this.puff(p.add(n.scale(0.05)), n.scale(0.5).add(new V3(0, 0.35, 0)), d, 0.16, 0.5);
    this.spLive = 0.5;
  }
  _updSparks(dt) {
    if (this.spLive <= 0) return;
    this.spLive -= dt; const cam = this.scene.activeCamera; if (!cam) return;
    const R = cam.getDirection(B.Axis.X), U = cam.getDirection(B.Axis.Y), P = this.spPos, C = this.spCol; let any = false;
    for (let i = 0; i < this.SN; i++) {
      const s = this.sp[i], o = i * 12, oc = i * 16;
      if (s.l > 0) {
        any = true; s.l -= dt; s.vy -= s.gr * dt; if (s.puff) { s.vx *= 1 - dt * 1.5; s.vz *= 1 - dt * 1.5; } s.x += s.vx * dt; s.y += s.vy * dt; s.z += s.vz * dt;
        const k = Math.max(0, s.l / s.m), z = s.puff ? s.s * (1 + (1 - k) * 2.2) : s.s * (0.4 + k), rx = R.x * z, ry = R.y * z, rz = R.z * z, ux = U.x * z, uy = U.y * z, uz = U.z * z;
        P[o] = s.x - rx - ux; P[o + 1] = s.y - ry - uy; P[o + 2] = s.z - rz - uz;
        P[o + 3] = s.x + rx - ux; P[o + 4] = s.y + ry - uy; P[o + 5] = s.z + rz - uz;
        P[o + 6] = s.x + rx + ux; P[o + 7] = s.y + ry + uy; P[o + 8] = s.z + rz + uz;
        P[o + 9] = s.x - rx + ux; P[o + 10] = s.y - ry + uy; P[o + 11] = s.z - rz + uz;
        for (let v = 0; v < 4; v++) { C[oc + v * 4] = s.r; C[oc + v * 4 + 1] = s.g; C[oc + v * 4 + 2] = s.b; C[oc + v * 4 + 3] = s.puff ? k * 0.32 : k; }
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
      const f = this.list[i];
      if (f.streak) {
        f.s += f.sp * dt;
        if (!f.hit && f.s >= f.L) { f.hit = true; if (f.kind) this.impact(f.b, f.normal, f.kind); }
        const head = Math.min(f.s, f.L), tail = Math.max(0, f.s - f.len);
        if (tail >= f.L) { f.m.setEnabled(false); this.pool.push(f.m); this.list.splice(i, 1); continue; }
        f.tmp.copyFrom(f.dir).scaleInPlace((head + tail) / 2); f.m.position.copyFrom(f.a).addInPlace(f.tmp); f.m.scaling.z = Math.max(0.05, head - tail);
        continue;
      }
      f.life -= dt;
      if (f.mf) { if (f.life <= 0) { f.m.setEnabled(false); this.list.splice(i, 1); } continue; }
      if (f.scorch) { f.m.visibility = Math.max(0, Math.min(1, f.life / 3)); if (f.life <= 0) { f.m.setEnabled(false); this.list.splice(i, 1); } continue; }
      if (f.fade) f.m.visibility = Math.max(0, f.life / f.fade);
      if (f.kind) {
        const t = 1 - f.life / f.max, e = 1 - (1 - t) * (1 - t);
        if (f.kind === 'ring') { const q = 0.3 + e * f.r; f.m.scaling.set(q, 0.2, q); f.m.visibility = (1 - t) * 0.9; }
        else if (f.kind === 'fire') { f.m.scaling.setAll(0.4 + e * f.r); f.m.visibility = Math.max(0, 1 - t * 1.25) * 0.8; }
        else if (f.kind === 'core') { f.m.scaling.setAll(0.3 + e * f.r); f.m.visibility = 1 - t; }
        else if (f.kind === 'smokeball') { f.m.scaling.setAll(0.6 + Math.min(1, t * 2.4) * f.r); f.m.visibility = (t < 0.2 ? t / 0.2 * 0.7 : 0.7 * (1 - (t - 0.2) / 0.8)) * 0.85; }
        else { f.m.scaling.setAll(0.3 + e * f.r); f.m.visibility = 1 - t; }
      }
      if (f.life <= 0) {
        if (f.pool) { f.m.setEnabled(false); f.m.visibility = 1; this.pool.push(f.m); }
        else if (f.kind) f.m.setEnabled(false);
        else f.m.dispose();
        this.list.splice(i, 1);
      }
    }
    if (this.colQ && this.colQ.length) for (let i = this.colQ.length - 1; i >= 0; i--) {
      const c = this.colQ[i]; c.t += dt;
      while (c.n > 0 && c.t > (c.k = (c.k || 0)) * 0.07) { c.k++; c.n--; const q = c.k * 0.35; this.puff(c.p.add(new V3((Math.random() - 0.5) * 0.8, 0.5 + q, (Math.random() - 0.5) * 0.8)), new V3((Math.random() - 0.5) * 0.5, 1.6 + Math.random() * 1.2, (Math.random() - 0.5) * 0.5), [0.26, 0.25, 0.24], 0.9 + Math.random() * 0.6, 2.2 + Math.random() * 0.8); }
      if (c.n <= 0) this.colQ.splice(i, 1);
    }
    this._updSparks(dt); this._updCasings(dt);
    if (this.lt > 0 && this.light) { this.lt -= dt; this.light.intensity = Math.max(0, this.lint * (this.lt / this.lmax)); }
  }
}
