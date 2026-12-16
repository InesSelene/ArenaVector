// Mini-kit de geometría y escritor glTF binario (sin dependencias) para el soldado de Arena Vector.
// Sistema de coordenadas: el de Babylon (x derecha, y arriba, z adelante, mano izquierda). El .glb se guarda tal cual.

export const v3 = {
  add: (a, b) => [a[0] + b[0], a[1] + b[1], a[2] + b[2]],
  sub: (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]],
  mul: (a, k) => [a[0] * k, a[1] * k, a[2] * k],
  dot: (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2],
  cross: (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]],
  len: (a) => Math.hypot(a[0], a[1], a[2]),
  norm: (a) => { const l = Math.hypot(a[0], a[1], a[2]) || 1; return [a[0] / l, a[1] / l, a[2] / l]; },
  lerp: (a, b, t) => [a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t],
};
const { sub, cross, dot, norm, len } = v3;

/** Rotación como Babylon (rotation x,y,z): primero Z, luego X, luego Y. */
export function rot([x, y, z], [rx, ry, rz]) {
  if (rz) { const c = Math.cos(rz), s = Math.sin(rz); [x, y] = [x * c - y * s, x * s + y * c]; }
  if (rx) { const c = Math.cos(rx), s = Math.sin(rx); [y, z] = [y * c - z * s, y * s + z * c]; }
  if (ry) { const c = Math.cos(ry), s = Math.sin(ry); [x, z] = [x * c + z * s, -x * s + z * c]; }
  return [x, y, z];
}

/* ---------- primitivas: devuelven {p:[[x,y,z]], n:[[x,y,z]], i:[[a,b,c]], uv?:[[u,v]]} (el sentido de giro se corrige después) ---------- */

const centroid = (r) => { const c = [0, 0, 0]; for (const p of r) { c[0] += p[0]; c[1] += p[1]; c[2] += p[2]; } return v3.mul(c, 1 / r.length); };

/** Sólido convexo por anillos (mismo nº de puntos). Caras planas, caras exteriores según el centroide. */
export function loft(rings, caps = true) {
  const P = [], N = [], I = [];
  const quad = (pts, ref) => {
    let n = cross(sub(pts[1], pts[0]), sub(pts[3], pts[0]));
    if (len(n) < 1e-9) n = cross(sub(pts[2], pts[1]), sub(pts[0], pts[1]));
    if (len(n) < 1e-9) return;
    n = norm(n);
    const c = centroid(pts); if (dot(n, sub(c, ref)) < 0) n = v3.mul(n, -1);
    const b = P.length; for (const p of pts) { P.push(p); N.push(n); }
    I.push([b, b + 1, b + 2], [b, b + 2, b + 3]);
  };
  for (let k = 0; k + 1 < rings.length; k++) {
    const a = rings[k], b = rings[k + 1], ref = v3.lerp(centroid(a), centroid(b), 0.5), n = a.length;
    for (let i = 0; i < n; i++) { const j = (i + 1) % n; quad([a[i], a[j], b[j], b[i]], ref); }
  }
  if (caps) {
    const cap = (r, other) => {
      const c = centroid(r); let nn = cross(sub(r[1], r[0]), sub(r[2], r[0]));
      if (len(nn) < 1e-9) return; nn = norm(nn);
      if (dot(nn, sub(c, centroid(other))) < 0) nn = v3.mul(nn, -1);
      const b = P.length; for (const p of r) { P.push(p); N.push(nn); }
      for (let i = 1; i + 1 < r.length; i++) I.push([b, b + i, b + i + 1]);
    };
    cap(rings[0], rings[1]); cap(rings[rings.length - 1], rings[rings.length - 2]);
  }
  return { p: P, n: N, i: I };
}

const rect = (w, h, z) => [[-w / 2, -h / 2, z], [w / 2, -h / 2, z], [w / 2, h / 2, z], [-w / 2, h / 2, z]];
/** Octógono (rectángulo con las esquinas cortadas en c). */
function oct(w, h, c, z) {
  const x = w / 2, y = h / 2; c = Math.max(0, Math.min(c, x * 0.95, y * 0.95));
  if (c < 1e-4) return rect(w, h, z);
  return [[-x + c, -y, z], [x - c, -y, z], [x, -y + c, z], [x, y - c, z], [x - c, y, z], [-x + c, y, z], [-x, y - c, z], [-x, -y + c, z]];
}
/** Caja biselada. lvl 0: caja plana; 1: aristas largas biseladas; 2: todas las aristas biseladas. taper escala la cara +z. */
export function box(w, h, d, c = 0, taper = 1, lvl = 1) {
  if (lvl <= 0 || c < 1e-4) return loft([rect(w, h, -d / 2), rect(w * taper, h * taper, d / 2)]);
  if (lvl === 1) return loft([oct(w, h, c, -d / 2), oct(w * taper, h * taper, c * taper, d / 2)]);
  const e = Math.min(c * 0.7, d / 3), tz = (z) => 1 - (1 - taper) * ((z + d / 2) / d);
  return loft([
    oct(w - 2 * e, h - 2 * e, c * 0.6, -d / 2),
    oct(w, h, c, -d / 2 + e),
    oct(w * tz(d / 2 - e), h * tz(d / 2 - e), c * tz(d / 2 - e), d / 2 - e),
    oct((w - 2 * e) * taper, (h - 2 * e) * taper, c * 0.6 * taper, d / 2),
  ]);
}
/** Prisma a partir de un perfil convexo en XY extruido en z. */
export const prism = (profile, d, taper = 1) => loft([profile.map(([x, y]) => [x, y, -d / 2]), profile.map(([x, y]) => [x * taper, y * taper, d / 2])]);

/** Cilindro/cono en Y con normales suaves; tapas planas. */
export function cyl(rt, rb, h, seg, capT = true, capB = true) {
  const P = [], N = [], I = [], slope = (rb - rt) / (h || 1);
  const ring = (r, y) => { for (let k = 0; k < seg; k++) { const a = (k / seg) * Math.PI * 2, c = Math.cos(a), s = Math.sin(a); P.push([r * c, y, r * s]); N.push(norm([c, slope, s])); } };
  ring(rt, h / 2); ring(rb, -h / 2);
  for (let k = 0; k < seg; k++) { const j = (k + 1) % seg; I.push([k, k + seg, j + seg], [k, j + seg, j]); }
  const capf = (r, y, ny) => { if (r < 1e-5) return; const b = P.length; P.push([0, y, 0]); N.push([0, ny, 0]); for (let k = 0; k < seg; k++) { const a = (k / seg) * Math.PI * 2; P.push([r * Math.cos(a), y, r * Math.sin(a)]); N.push([0, ny, 0]); } for (let k = 0; k < seg; k++) I.push([b, b + 1 + k, b + 1 + ((k + 1) % seg)]); };
  if (capT) capf(rt, h / 2, 1); if (capB) capf(rb, -h / 2, -1);
  return { p: P, n: N, i: I };
}
/** Esfera de diámetro 1 (se escala luego). */
export function sphere(seg, rings) {
  const P = [], N = [], I = [];
  for (let j = 0; j <= rings; j++) { const ph = (j / rings) * Math.PI, y = Math.cos(ph) * 0.5, r = Math.sin(ph) * 0.5; for (let k = 0; k < seg; k++) { const a = (k / seg) * Math.PI * 2, c = Math.cos(a), s = Math.sin(a); P.push([r * c, y, r * s]); N.push(norm([r * c, y, r * s].map((q) => q + 1e-9))); } }
  for (let j = 0; j < rings; j++) for (let k = 0; k < seg; k++) { const a = j * seg + k, b = j * seg + (k + 1) % seg, c = a + seg, d = b + seg; if (j) I.push([a, c, b]); if (j < rings - 1) I.push([b, c, d]); }
  return { p: P, n: N, i: I };
}
/** Rectángulo w x h en el plano XY mirando a +z (una cara). uv: 'e' = 0..1 del emblema (u crece hacia -x, v hacia +y). */
export function quad(w, h, uv) {
  const p = [[-w / 2, -h / 2, 0], [w / 2, -h / 2, 0], [w / 2, h / 2, 0], [-w / 2, h / 2, 0]];
  const r = { p, n: p.map(() => [0, 0, 1]), i: [[0, 1, 2], [0, 2, 3]] };
  if (uv) r.uv = [[1, 0], [0, 0], [0, 1], [1, 1]];
  return r;
}
/** Correa/tira a lo largo de una polilínea (sección rectangular w x t); up = lado "exterior" de referencia. */
export function strip(path, w, t, up = [0, 0, 1]) {
  const rings = path.map((p, i) => {
    const tg = norm(sub(path[Math.min(i + 1, path.length - 1)], path[Math.max(i - 1, 0)]));
    let sd = cross(tg, up); if (len(sd) < 1e-6) sd = cross(tg, [0, 1, 0]); sd = norm(sd);
    const nm = norm(cross(sd, tg)), a = v3.mul(sd, w / 2), b = v3.mul(nm, t / 2);
    return [v3.add(v3.sub(p, a), v3.mul(b, -1)), v3.add(v3.add(p, a), v3.mul(b, -1)), v3.add(v3.add(p, a), b), v3.add(v3.sub(p, a), b)];
  });
  return loft(rings);
}

/* ---------- acumulador de malla (una por pieza|slot|lod) ---------- */
export class Buf {
  constructor() { this.pos = []; this.nrm = []; this.uv = []; this.jnt = []; this.idx = []; this.tris = 0; }
  /** xf: {s,r,t,mir,base,joint,uvk} */
  add(prim, xf) {
    const s = xf.s || [1, 1, 1], r = xf.r || [0, 0, 0], t = xf.t || [0, 0, 0], base = xf.base, b0 = this.pos.length;
    const WP = [], WN = [];
    for (let k = 0; k < prim.p.length; k++) {
      let p = rot([prim.p[k][0] * s[0], prim.p[k][1] * s[1], prim.p[k][2] * s[2]], r);
      let n = norm(rot([prim.n[k][0] / s[0], prim.n[k][1] / s[1], prim.n[k][2] / s[2]], r));
      p = v3.add(p, t);
      if (xf.mir) { p[0] = -p[0]; n[0] = -n[0]; }
      p = v3.add(p, base);
      WP.push(p); WN.push(n);
    }
    for (const [a, b, c] of prim.i) {
      const g = cross(sub(WP[b], WP[a]), sub(WP[c], WP[a]));
      if (len(g) < 1e-10) continue;
      const nn = v3.add(v3.add(WN[a], WN[b]), WN[c]);
      this.idx.push(b0 + a, dot(g, nn) > 0 ? b0 + c : b0 + b, dot(g, nn) > 0 ? b0 + b : b0 + c); this.tris++;
    }
    const k = xf.uvk || 2.5;
    for (let q = 0; q < WP.length; q++) {
      const p = WP[q], n = WN[q];
      this.pos.push(p); this.nrm.push(WN[q]); this.jnt.push(xf.joint);
      if (prim.uv) this.uv.push(prim.uv[q]);
      else { const ax = Math.abs(n[0]), ay = Math.abs(n[1]), az = Math.abs(n[2]); this.uv.push(ax >= ay && ax >= az ? [p[2] * k, p[1] * k] : ay >= az ? [p[0] * k, p[2] * k] : [p[0] * k, p[1] * k]); }
    }
  }
}

/* ---------- escritor glTF binario ---------- */
const padTo = (n, a = 4) => (n + a - 1) & ~(a - 1);
/**
 * model = {joints:[{name,parent,t:[x,y,z]}], meshes:[{name,slot,buf}], materials:[{name,color}], extras}
 * Vértices intercalados: POSITION i16x3 (x posScale) | NORMAL i8x3(+1) | TEXCOORD_0 i16x2 (uv / UVS) | JOINTS_0 u8x4. WEIGHTS_0 constante compartida.
 */
export function writeGlb(model) {
  const UVS = 8, PQ = 0.0001, chunks = [], bvs = [], acc = [], meshesJ = [], nodes = [], gltfMats = model.materials.map((m) => ({ name: m.name, pbrMetallicRoughness: { baseColorFactor: [...m.color, 1], metallicFactor: 0.3, roughnessFactor: 0.6 }, ...(m.emissive ? { emissiveFactor: m.emissive } : {}) }));
  let off = 0;
  const pushChunk = (buf) => { const o = off; chunks.push(buf); off += padTo(buf.length); if (padTo(buf.length) > buf.length) chunks.push(Buffer.alloc(padTo(buf.length) - buf.length)); return o; };
  const maxV = Math.max(...model.meshes.map((m) => m.buf.pos.length));
  const wbuf = Buffer.alloc(maxV * 4); for (let i = 0; i < maxV; i++) wbuf[i * 4] = 255;
  const wOff = pushChunk(wbuf); bvs.push({ buffer: 0, byteOffset: wOff, byteLength: wbuf.length, byteStride: 4, target: 34962 }); const wBV = bvs.length - 1;
  // nodos: articulaciones
  const J = model.joints; J.forEach((j) => nodes.push({ name: j.name, translation: j.t.map((x) => +x.toFixed(5)) }));
  J.forEach((j, i) => { if (j.parent >= 0) (nodes[j.parent].children = nodes[j.parent].children || []).push(i); });
  // matrices inversas de bind (traslación -posición mundo de reposo)
  const world = J.map(() => null); const wp = (i) => (world[i] = world[i] || (J[i].parent >= 0 ? v3.add(wp(J[i].parent), J[i].t) : J[i].t.slice()));
  const ibm = Buffer.alloc(J.length * 64);
  J.forEach((_, i) => { const w = wp(i), m = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -w[0], -w[1], -w[2], 1]; m.forEach((v, k) => ibm.writeFloatLE(v, i * 64 + k * 4)); });
  const ibmOff = pushChunk(ibm); bvs.push({ buffer: 0, byteOffset: ibmOff, byteLength: ibm.length }); acc.push({ bufferView: bvs.length - 1, componentType: 5126, count: J.length, type: 'MAT4' });
  const ibmAcc = acc.length - 1;
  const meshNodes = [];
  for (const m of model.meshes) {
    const b = m.buf, n = b.pos.length, hasUV = m.slot === 'E', ST = hasUV ? 20 : 16, JO = hasUV ? 16 : 12, vb = Buffer.alloc(n * ST);
    let mn = [1e9, 1e9, 1e9], mx = [-1e9, -1e9, -1e9];
    for (let i = 0; i < n; i++) {
      const o = i * ST, p = b.pos[i], q = b.nrm[i], u = b.uv[i];
      for (let k = 0; k < 3; k++) { const pq = Math.round(p[k] / PQ); vb.writeInt16LE(pq, o + k * 2); mn[k] = Math.min(mn[k], pq); mx[k] = Math.max(mx[k], pq); vb.writeInt8(Math.max(-127, Math.min(127, Math.round(q[k] * 127))), o + 8 + k); }
      if (hasUV) { vb.writeInt16LE(Math.max(-32767, Math.min(32767, Math.round((u[0] / UVS) * 32767))), o + 12); vb.writeInt16LE(Math.max(-32767, Math.min(32767, Math.round((u[1] / UVS) * 32767))), o + 14); }
      vb.writeUInt8(b.jnt[i], o + JO);
    }
    const ib = Buffer.alloc(b.idx.length * 2); b.idx.forEach((v, i) => ib.writeUInt16LE(v, i * 2));
    const vo = pushChunk(vb); bvs.push({ buffer: 0, byteOffset: vo, byteLength: vb.length, byteStride: ST, target: 34962 }); const vbv = bvs.length - 1;
    const io = pushChunk(ib); bvs.push({ buffer: 0, byteOffset: io, byteLength: ib.length, target: 34963 }); const ibv = bvs.length - 1;
    const A = (o) => { acc.push(o); return acc.length - 1; };
    const attrs = {
      POSITION: A({ bufferView: vbv, byteOffset: 0, componentType: 5122, count: n, type: 'VEC3', min: mn, max: mx }),
      NORMAL: A({ bufferView: vbv, byteOffset: 8, componentType: 5120, normalized: true, count: n, type: 'VEC3' }),
      ...(hasUV ? { TEXCOORD_0: A({ bufferView: vbv, byteOffset: 12, componentType: 5122, normalized: true, count: n, type: 'VEC2' }) } : {}),
      JOINTS_0: A({ bufferView: vbv, byteOffset: JO, componentType: 5121, count: n, type: 'VEC4' }),
      WEIGHTS_0: A({ bufferView: wBV, byteOffset: 0, componentType: 5121, normalized: true, count: n, type: 'VEC4' }),
    };
    const ia = A({ bufferView: ibv, componentType: 5123, count: b.idx.length, type: 'SCALAR' });
    meshesJ.push({ name: m.name, primitives: [{ attributes: attrs, indices: ia, material: model.materials.findIndex((x) => x.name === m.slot), mode: 4 }] });
    nodes.push({ name: m.name, mesh: meshesJ.length - 1, skin: 0 }); meshNodes.push(nodes.length - 1);
  }
  const json = {
    asset: { version: '2.0', generator: 'arenavector tools/soldier/build-glb.mjs', extras: { uvScale: UVS, posScale: PQ, uvBox: 2.5, handedness: 'babylon-lh', ...model.extras } },
    extensionsUsed: ['KHR_mesh_quantization'], extensionsRequired: ['KHR_mesh_quantization'],
    scene: 0, scenes: [{ nodes: [0, ...meshNodes] }], nodes, meshes: meshesJ, materials: gltfMats, accessors: acc, bufferViews: bvs,
    skins: [{ name: 'soldier', joints: J.map((_, i) => i), inverseBindMatrices: ibmAcc, skeleton: 0 }],
    buffers: [{ byteLength: off }],
  };
  let js = Buffer.from(JSON.stringify(json)); js = Buffer.concat([js, Buffer.alloc(padTo(js.length) - js.length, 0x20)]);
  const bin = Buffer.concat(chunks), total = 12 + 8 + js.length + 8 + bin.length, out = Buffer.alloc(total);
  out.writeUInt32LE(0x46546c67, 0); out.writeUInt32LE(2, 4); out.writeUInt32LE(total, 8);
  out.writeUInt32LE(js.length, 12); out.writeUInt32LE(0x4e4f534a, 16); js.copy(out, 20);
  const o2 = 20 + js.length; out.writeUInt32LE(bin.length, o2); out.writeUInt32LE(0x004e4942, o2 + 4); bin.copy(out, o2 + 8);
  return out;
}
