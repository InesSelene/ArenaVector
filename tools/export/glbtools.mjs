// Utilidades mínimas de .glb para el exportador de accesorios: leer (triángulos en espacio del arma, por hueso y material, en el MISMO orden
// que recorre el cargador nativo native/engine/model.cpp) y escribir un .glb con geometría ya colocada. Solo float32 / índices enteros sin signo.
const CT = { 5120: [Int8Array, 1], 5121: [Uint8Array, 1], 5122: [Int16Array, 2], 5123: [Uint16Array, 2], 5125: [Uint32Array, 4], 5126: [Float32Array, 4] };
const NC = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4 };

function matMul(a, b) { // column-major 4x4: a*b
  const o = new Array(16).fill(0);
  for (let c = 0; c < 4; c++) for (let r = 0; r < 4; r++) for (let k = 0; k < 4; k++) o[c * 4 + r] += a[k * 4 + r] * b[c * 4 + k];
  return o;
}
function nodeLocal(n) {
  if (n.matrix) return n.matrix.slice();
  const [x, y, z, w] = n.rotation || [0, 0, 0, 1], [sx, sy, sz] = n.scale || [1, 1, 1], [tx, ty, tz] = n.translation || [0, 0, 0];
  const xx = x * x, yy = y * y, zz = z * z, xy = x * y, xz = x * z, yz = y * z, wx = w * x, wy = w * y, wz = w * z;
  return [(1 - 2 * (yy + zz)) * sx, (2 * (xy + wz)) * sx, (2 * (xz - wy)) * sx, 0, (2 * (xy - wz)) * sy, (1 - 2 * (xx + zz)) * sy, (2 * (yz + wx)) * sy, 0,
    (2 * (xz + wy)) * sz, (2 * (yz - wx)) * sz, (1 - 2 * (xx + yy)) * sz, 0, tx, ty, tz, 1];
}

/** Lee un .glb. Devuelve { materials, nodes: {nombre: [x,y,z] (posición mundial)}, tris: [{bone, mat, p: [9], n: [9]}] }. bone: 0 fijo, 1 mag, 2 bolt, 3 slide. */
export function parseGlb(buf) {
  const jl = buf.readUInt32LE(12), json = JSON.parse(buf.slice(20, 20 + jl).toString('utf8'));
  const bin = buf.slice(20 + jl + 8, 20 + jl + 8 + buf.readUInt32LE(20 + jl));
  const acc = (i) => {
    const a = json.accessors[i], bv = json.bufferViews[a.bufferView], [T, sz] = CT[a.componentType], nc = NC[a.type];
    const off = (bv.byteOffset || 0) + (a.byteOffset || 0), stride = bv.byteStride || nc * sz, out = new Float64Array(a.count * nc);
    const dv = new DataView(bin.buffer, bin.byteOffset + off, bin.length - off);
    for (let e = 0; e < a.count; e++) for (let c = 0; c < nc; c++) {
      const p = e * stride + c * sz;
      out[e * nc + c] = T === Float32Array ? dv.getFloat32(p, true) : sz === 4 ? dv.getUint32(p, true) : sz === 2 ? (T === Int16Array ? dv.getInt16(p, true) : dv.getUint16(p, true)) : dv.getUint8(p);
    }
    return out;
  };
  const parent = new Array(json.nodes.length).fill(-1);
  json.nodes.forEach((n, i) => (n.children || []).forEach((c) => { parent[c] = i; }));
  const world = (i) => { let m = nodeLocal(json.nodes[i]); for (let p = parent[i]; p >= 0; p = parent[p]) m = matMul(nodeLocal(json.nodes[p]), m); return m; };
  const boneOf = (i) => { for (let n = i; n >= 0; n = parent[n]) { const nm = json.nodes[n].name; if (nm === 'mag') return 1; if (nm === 'bolt') return 2; if (nm === 'slide') return 3; } return 0; };
  const mats = (json.materials || []).map((m) => ({ name: m.name || 'm', raw: m }));
  const nodes = {}, tris = [];
  json.nodes.forEach((n, ni) => {
    const w = world(ni);
    if (n.name && !n.mesh && n.mesh !== 0) nodes[n.name] = [w[12], w[13], w[14]];
    if (n.name === 'mag') nodes.mag = [w[12], w[13], w[14]];
    if (n.mesh == null) return;
    const bone = boneOf(ni);
    for (const p of json.meshes[n.mesh].primitives) {
      if ((p.mode ?? 4) !== 4 || p.indices == null) continue;
      const pos = acc(p.attributes.POSITION), nrm = p.attributes.NORMAL != null ? acc(p.attributes.NORMAL) : null, idx = acc(p.indices), mat = mats[p.material || 0].name;
      const nv = pos.length / 3, P = new Float64Array(nv * 3), N = new Float64Array(nv * 3);
      for (let i = 0; i < nv; i++) {
        const x = pos[i * 3], y = pos[i * 3 + 1], z = pos[i * 3 + 2];
        P[i * 3] = w[0] * x + w[4] * y + w[8] * z + w[12]; P[i * 3 + 1] = w[1] * x + w[5] * y + w[9] * z + w[13]; P[i * 3 + 2] = w[2] * x + w[6] * y + w[10] * z + w[14];
        if (nrm) {
          const nx = nrm[i * 3], ny = nrm[i * 3 + 1], nz = nrm[i * 3 + 2];
          let a = w[0] * nx + w[4] * ny + w[8] * nz, b = w[1] * nx + w[5] * ny + w[9] * nz, c = w[2] * nx + w[6] * ny + w[10] * nz; const l = Math.hypot(a, b, c) || 1;
          N[i * 3] = a / l; N[i * 3 + 1] = b / l; N[i * 3 + 2] = c / l;
        }
      }
      for (let k = 0; k + 2 < idx.length; k += 3) {
        const t = { bone, mat, p: new Array(9), n: new Array(9) };
        for (let v = 0; v < 3; v++) for (let c = 0; c < 3; c++) { t.p[v * 3 + c] = P[idx[k + v] * 3 + c]; t.n[v * 3 + c] = N[idx[k + v] * 3 + c]; }
        tris.push(t);
      }
    }
  });
  return { json, materials: mats, nodes, tris };
}

const Q = 1e5;
/** Clave exacta (mismo hueso, material y vértices en el mismo orden cíclico) de un triángulo. */
export function triKey(t, shift) {
  const v = [0, 1, 2].map((i) => [Math.round((t.p[i * 3] + (shift ? shift[0] : 0)) * Q), Math.round((t.p[i * 3 + 1] + (shift ? shift[1] : 0)) * Q), Math.round((t.p[i * 3 + 2] + (shift ? shift[2] : 0)) * Q)].join(','));
  let m = 0; for (let i = 1; i < 3; i++) if (v[i] < v[m]) m = i;
  return `${t.bone}|${t.mat}|${v[m]}|${v[(m + 1) % 3]}|${v[(m + 2) % 3]}`;
}

/** Escribe un .glb con las mallas `tris` (agrupadas por hueso y material) y los materiales dados (objetos glTF crudos por nombre). */
export function writeGlb(tris, matByName, name) {
  const bones = ['part', 'mag', 'bolt', 'slide'], order = [...new Set(tris.map((t) => t.mat))];
  const nodes = [{ name, children: [] }], meshes = [], materials = [], bufferViews = [], accessors = [], chunks = []; let off = 0;
  const matIndex = {}; for (const m of order) { matIndex[m] = materials.length; materials.push(JSON.parse(JSON.stringify(matByName[m]))); }
  const push = (arr, target) => { const b = Buffer.from(arr.buffer, arr.byteOffset, arr.byteLength); bufferViews.push({ buffer: 0, byteOffset: off, byteLength: b.length, target }); chunks.push(b); off += b.length; return bufferViews.length - 1; };
  for (let bone = 0; bone < 4; bone++) {
    const bt = tris.filter((t) => t.bone === bone); if (!bt.length) continue;
    const prims = [];
    for (const m of order) {
      const mt = bt.filter((t) => t.mat === m); if (!mt.length) continue;
      const P = new Float32Array(mt.length * 9), N = new Float32Array(mt.length * 9), I = new Uint32Array(mt.length * 3), mn = [1e9, 1e9, 1e9], mx = [-1e9, -1e9, -1e9];
      mt.forEach((t, i) => { for (let k = 0; k < 9; k++) { P[i * 9 + k] = t.p[k]; N[i * 9 + k] = t.n[k]; mn[k % 3] = Math.min(mn[k % 3], P[i * 9 + k]); mx[k % 3] = Math.max(mx[k % 3], P[i * 9 + k]); } for (let k = 0; k < 3; k++) I[i * 3 + k] = i * 3 + k; });
      const bp = push(P, 34962), bn = push(N, 34962), bi = push(I, 34963);
      accessors.push({ bufferView: bp, componentType: 5126, count: mt.length * 3, type: 'VEC3', min: mn, max: mx }); const ap = accessors.length - 1;
      accessors.push({ bufferView: bn, componentType: 5126, count: mt.length * 3, type: 'VEC3' }); const an = accessors.length - 1;
      accessors.push({ bufferView: bi, componentType: 5125, count: mt.length * 3, type: 'SCALAR' }); const ai = accessors.length - 1;
      prims.push({ attributes: { POSITION: ap, NORMAL: an }, indices: ai, material: matIndex[m], mode: 4 });
    }
    meshes.push({ primitives: prims });
    nodes.push({ name: bone === 0 ? 'part' : bones[bone], mesh: meshes.length - 1 }); nodes[0].children.push(nodes.length - 1);
  }
  const used = new Set(); for (const m of materials) for (const e of Object.keys(m.extensions || {})) used.add(e);
  const body = Buffer.concat(chunks);
  const j = { asset: { version: '2.0', generator: 'arenavector tools/export/att-native.mjs' }, scene: 0, scenes: [{ nodes: [0] }], nodes, meshes, materials, bufferViews, accessors, buffers: [{ byteLength: body.length }] };
  if (used.size) j.extensionsUsed = [...used];
  let js = Buffer.from(JSON.stringify(j), 'utf8'); js = Buffer.concat([js, Buffer.alloc((4 - (js.length % 4)) % 4, 0x20)]);
  const bd = Buffer.concat([body, Buffer.alloc((4 - (body.length % 4)) % 4)]);
  const head = Buffer.alloc(12); head.write('glTF', 0); head.writeUInt32LE(2, 4); head.writeUInt32LE(12 + 8 + js.length + 8 + bd.length, 8);
  const c1 = Buffer.alloc(8); c1.writeUInt32LE(js.length, 0); c1.write('JSON', 4); const c2 = Buffer.alloc(8); c2.writeUInt32LE(bd.length, 0); c2.write('BIN\0', 4);
  return Buffer.concat([head, c1, js, c2, bd]);
}
