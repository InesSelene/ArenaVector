// Carga del soldado .glb (esqueleto + piezas por variante y LOD), ensamblado de una malla con piel y cinemática inversa de los brazos.
// El .glb lo genera tools/soldier/build-glb.mjs; aquí se lee con un analizador propio (formato fijo, sin babylonjs-loaders).
import { B } from '../engine/babylon.js';

const V3 = B.Vector3, Q = B.Quaternion;
export const SLOTS = ['A', 'A2', 'D', 'Su', 'G', 'Vz', 'E'];
let MODEL = null;
export const soldierModel = () => MODEL;

export async function preloadSoldierModel(url) {
  try {
    const r = await fetch(url); if (!r.ok) throw new Error('HTTP ' + r.status);
    MODEL = parseGlb(await r.arrayBuffer());
  } catch (e) { console.warn('[soldado] no se pudo cargar el modelo, uso el procedural:', e.message); MODEL = null; }
  return MODEL;
}

function parseGlb(buf) {
  const dv = new DataView(buf);
  if (dv.getUint32(0, true) !== 0x46546c67) throw new Error('no es un glb');
  const jl = dv.getUint32(12, true), json = JSON.parse(new TextDecoder().decode(new Uint8Array(buf, 20, jl)));
  const bo = 20 + jl + 8, bin = bo; // inicio de los datos binarios
  const X = json.asset.extras || {}, UK = X.uvBox || 2.5, UVS = X.uvScale || 8, PQ = X.posScale || 1e-4;
  const sk = json.skins[0], nodeName = (i) => json.nodes[i].name;
  const joints = sk.joints.map((n) => ({ name: nodeName(n), t: json.nodes[n].translation || [0, 0, 0], parent: -1 }));
  sk.joints.forEach((n, i) => (json.nodes[n].children || []).forEach((c) => { const k = sk.joints.indexOf(c); if (k >= 0) joints[k].parent = i; }));
  const parts = {};
  for (const nd of json.nodes) if (nd.mesh !== undefined) parts[nd.name] = { prim: json.meshes[nd.mesh].primitives[0], data: null };
  const accOf = (i) => { const a = json.accessors[i], bv = json.bufferViews[a.bufferView]; return { a, bv, off: bin + (bv.byteOffset || 0) + (a.byteOffset || 0), stride: bv.byteStride || 0 }; };
  function decode(p) {
    if (p.data) return p.data;
    const at = p.prim.attributes, pa = accOf(at.POSITION), na = accOf(at.NORMAL), ua = at.TEXCOORD_0 !== undefined ? accOf(at.TEXCOORD_0) : null, ja = accOf(at.JOINTS_0), ia = accOf(p.prim.indices), n = pa.a.count;
    const pos = new Float32Array(n * 3), nor = new Float32Array(n * 3), uv = new Float32Array(n * 2), jn = new Uint8Array(n), idx = new Uint16Array(ia.a.count);
    for (let i = 0; i < n; i++) {
      for (let k = 0; k < 3; k++) { pos[i * 3 + k] = dv.getInt16(pa.off + i * pa.stride + k * 2, true) * PQ; nor[i * 3 + k] = dv.getInt8(na.off + i * na.stride + k) / 127; }
      if (ua) { uv[i * 2] = (dv.getInt16(ua.off + i * ua.stride, true) / 32767) * UVS; uv[i * 2 + 1] = (dv.getInt16(ua.off + i * ua.stride + 2, true) / 32767) * UVS; }
      else { // proyección de caja (como el generador): eje dominante de la normal
        const x = pos[i * 3], y = pos[i * 3 + 1], z = pos[i * 3 + 2], ax = Math.abs(nor[i * 3]), ay = Math.abs(nor[i * 3 + 1]), az = Math.abs(nor[i * 3 + 2]);
        if (ax >= ay && ax >= az) { uv[i * 2] = z * UK; uv[i * 2 + 1] = y * UK; } else if (ay >= az) { uv[i * 2] = x * UK; uv[i * 2 + 1] = z * UK; } else { uv[i * 2] = x * UK; uv[i * 2 + 1] = y * UK; }
      }
      jn[i] = dv.getUint8(ja.off + i * ja.stride);
    }
    for (let i = 0; i < idx.length; i++) idx[i] = dv.getUint16(ia.off + i * 2, true);
    return (p.data = { pos, nor, uv, jn, idx, n });
  }
  return { joints, parts, decode, cache: new Map() };
}

/** Piezas del loadout (base + una por familia). */
export const piecesFor = (lo) => ['base', 'helmet' + lo.helmet, 'chest' + lo.chest, 'shoulderR' + lo.shoulder, 'shoulderL' + lo.shoulderL, 'knee' + lo.knee, 'pack' + lo.pack];

/** Malla plantilla (geometría compartida por clon) con un subtramo por material: A, A2, D, Su, G, Vz, E. */
function templateMesh(scene, M, lo, lod) {
  const pcs = piecesFor(lo), key = pcs.join('/') + '@' + lod;
  let t = M.cache.get(key); if (t && !t.isDisposed()) return t;
  const slots = [];
  let nv = 0, ni = 0;
  for (const slot of SLOTS) { const list = []; for (const pc of pcs) { const p = M.parts[`${pc}|${slot}|${lod}`]; if (p) { const d = M.decode(p); list.push(d); } } let v = 0, i = 0; for (const d of list) { v += d.n; i += d.idx.length; } slots.push({ slot, list, v, i }); nv += slots.at(-1).v; ni += slots.at(-1).i; }
  const pos = new Float32Array(nv * 3), nor = new Float32Array(nv * 3), uv = new Float32Array(nv * 2), mi = new Float32Array(nv * 4), mw = new Float32Array(nv * 4), idx = new Uint32Array(ni);
  const ranges = []; let vo = 0, io = 0;
  for (const s of slots) {
    const v0 = vo, i0 = io;
    for (const d of s.list) {
      pos.set(d.pos, vo * 3); nor.set(d.nor, vo * 3); uv.set(d.uv, vo * 2);
      for (let k = 0; k < d.n; k++) { mi[(vo + k) * 4] = d.jn[k]; mw[(vo + k) * 4] = 1; }
      for (let k = 0; k < d.idx.length; k++) idx[io + k] = d.idx[k] + vo;
      vo += d.n; io += d.idx.length;
    }
    ranges.push({ mat: SLOTS.indexOf(s.slot), v0, vn: vo - v0, i0, in: io - i0 });
  }
  const m = new B.Mesh('soldierT' + M.cache.size, scene), vd = new B.VertexData();
  vd.positions = pos; vd.normals = nor; vd.uvs = uv; vd.matricesIndices = mi; vd.matricesWeights = mw; vd.indices = idx;
  vd.applyToMesh(m);
  m.subMeshes = [];
  for (const r of ranges) if (r.vn && r.in) new B.SubMesh(r.mat, r.v0, r.vn, r.i0, r.in, m);
  m.numBoneInfluencers = 1; m.isVisible = false; m.isPickable = false; m.alwaysSelectAsActiveMesh = true;
  M.cache.set(key, m);
  return m;
}

/**
 * Crea la malla del soldado con piel y su esqueleto. nodes: {nombre -> TransformNode} (las articulaciones que anima el juego).
 * mats: {A, A2, D, Su, G, Vz, E}. Devuelve {mesh, skeleton, multi}.
 */
export function buildSkinned(scene, M, lo, lod, nodes, mats, parent, id) {
  const tpl = templateMesh(scene, M, lo, lod);
  const sk = new B.Skeleton('sk' + id, 'sk' + id, scene); sk.useTextureToStoreBoneMatrices = false;
  const bones = [];
  M.joints.forEach((j, i) => {
    bones[i] = new B.Bone(j.name, sk, j.parent >= 0 ? bones[j.parent] : null, B.Matrix.Translation(j.t[0], j.t[1], j.t[2]));
    if (j.name !== 'root' && nodes[j.name]) bones[i].linkTransformNode(nodes[j.name]);
  });
  const multi = new B.MultiMaterial('sm' + id, scene);
  for (const s of SLOTS) multi.subMaterials.push(mats[s]);
  const mesh = tpl.clone('soldierM' + id, parent);
  mesh.isVisible = true; mesh.isPickable = false; mesh.alwaysSelectAsActiveMesh = true; mesh.numBoneInfluencers = 1;
  mesh.skeleton = sk; mesh.material = multi;
  return { mesh, skeleton: sk, multi };
}

/* ---------- cinemática inversa de dos huesos: hombro -> codo -> muñeca ---------- */
const L1 = 0.3, L2 = 0.27;
const _s = new V3(), _t = new V3(), _d = new V3(), _e = new V3(), _y = new V3(), _x = new V3(), _z = new V3(), _f = new V3(), _h = new V3(), _pn = new V3();
const _m = new B.Matrix(), _inv = new B.Matrix(), _qa = new Q(), _qb = new Q(), _qc = new Q(), _qi = new Q();
const _one = Q.Identity();
function frame(x, y, z, out) { B.Matrix.FromXYZAxesToRef(x, y, z, _m); Q.FromRotationMatrixToRef(_m, out); return out; }
/** Orienta una cadena con eje hacia arriba y (hacia el hombro/codo) y cara externa hacia 'hint'. */
function basisFrom(y, hint, out) {
  y.normalizeToRef(_y);
  _h.copyFrom(hint); const k = V3.Dot(_h, _y); _h.x -= _y.x * k; _h.y -= _y.y * k; _h.z -= _y.z * k;
  if (_h.lengthSquared() < 1e-6) { _h.set(0, 0, 1); const k2 = V3.Dot(_h, _y); _h.x -= _y.x * k2; _h.y -= _y.y * k2; _h.z -= _y.z * k2; }
  _x.copyFrom(_h).normalize(); V3.CrossToRef(_x, _y, _z);
  return frame(_x, _y, _z, out);
}
const HINT_R = new V3(0.5, 1, 0), HINT_L = new V3(-0.5, 1, 0), POLE_R = new V3(0.5, -1, -0.35), POLE_L = new V3(-0.5, -1, -0.35);
/**
 * Resuelve un brazo. chain: {sh, ua, fa, hd} nodos; S hombro y T muñeca en el espacio del torso; side +1 derecho, -1 izquierdo.
 */
export function solveArm(chain, S, T, side) {
  _d.copyFrom(T).subtractInPlace(S);
  let D = _d.length(); const maxD = L1 + L2 - 0.004, minD = Math.abs(L1 - L2) + 0.02;
  if (D < 1e-4) { _d.set(0, -1, 0); D = 1e-4; } else _d.scaleInPlace(1 / D);
  const Dc = Math.min(maxD, Math.max(minD, D));
  _t.copyFrom(S).addInPlace(_d.scale(Dc)); // muñeca alcanzable
  const a = (L1 * L1 - L2 * L2 + Dc * Dc) / (2 * Dc), h = Math.sqrt(Math.max(0, L1 * L1 - a * a));
  const pole = side > 0 ? POLE_R : POLE_L, pk = V3.Dot(pole, _d);
  _pn.set(pole.x - _d.x * pk, pole.y - _d.y * pk, pole.z - _d.z * pk); if (_pn.lengthSquared() < 1e-6) _pn.set(side, 0, 0); _pn.normalize();
  _e.copyFrom(S).addInPlace(_d.scale(a)).addInPlace(_pn.scale(h));
  const hint = side > 0 ? HINT_R : HINT_L;
  // hueso superior: +y hacia el hombro
  _f.copyFrom(S).subtractInPlace(_e); basisFrom(_f, hint, _qa); // mundo del brazo superior (relativo al torso)
  // antebrazo: +y hacia el codo
  _f.copyFrom(_e).subtractInPlace(_t); basisFrom(_f, hint, _qb);
  // el hombro sigue un poco al brazo; el resto se reparte hacia abajo en la cadena
  Q.SlerpToRef(_one, _qa, 0.12, _qc);
  const set = (node, q) => { if (!node.rotationQuaternion) node.rotationQuaternion = new Q(); node.rotationQuaternion.copyFrom(q); };
  set(chain.sh, _qc);
  _qc.conjugateToRef(_qi); _qa.multiplyToRef(_qi, _qc); set(chain.ua, _qc);   // local = mundo * inversa(padre)
  _qa.conjugateToRef(_qi); _qb.multiplyToRef(_qi, _qc); set(chain.fa, _qc);
  set(chain.hd, _one);
  return _t;
}
export const _tmpInv = _inv;
