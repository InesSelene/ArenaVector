// Recorta client/public/models/soldier.glb para el motor nativo: conserva el esqueleto (16 articulaciones), todas las variantes de pieza
// (casco, pecho, hombros, rodillas, mochila) y solo los LOD 0 y 1 (el 2 es el de calidad Alta de la web y pesa más de la mitad).
// Formato idéntico al original (posiciones int16 x extras.posScale, normales int8, JOINTS_0 u8, índices u16, 1 hueso por vértice);
// TEXCOORD_0 solo en la pieza del emblema (material E); se descartan WEIGHTS_0 (el nativo usa piel rígida) y todo lo que no se dibuja. Coordenadas de Babylon (izquierdo, z+ delante).
import { readFileSync } from 'node:fs';

export function buildNativeSoldier(srcPath, maxLod = 1) {
  const b = readFileSync(srcPath);
  const jl = b.readUInt32LE(12), j = JSON.parse(b.subarray(20, 20 + jl).toString());
  const bin = b.subarray(20 + jl + 8);
  const sk = j.skins[0];
  const chunks = [], views = [], accs = [];
  let off = 0;
  const pad4 = (n) => (n + 3) & ~3;
  const addView = (buf, target) => {
    const o = off; chunks.push(buf); off += buf.length; const pad = pad4(off) - off; if (pad) { chunks.push(Buffer.alloc(pad)); off += pad; }
    views.push({ buffer: 0, byteOffset: o, byteLength: buf.length, ...(target ? { target } : {}) }); return views.length - 1;
  };
  const slice = (accIdx) => {
    const a = j.accessors[accIdx], bv = j.bufferViews[a.bufferView];
    const comp = { 5120: 1, 5121: 1, 5122: 2, 5123: 2, 5125: 4, 5126: 4 }[a.componentType], n = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4, MAT4: 16 }[a.type];
    const stride = bv.byteStride || comp * n, start = (bv.byteOffset || 0) + (a.byteOffset || 0);
    const out = Buffer.alloc(a.count * comp * n);
    for (let i = 0; i < a.count; i++) bin.copy(out, i * comp * n, start + i * stride, start + i * stride + comp * n);
    return { a, data: out, comp, n };
  };
  const addAcc = (src, extra = {}) => {
    const { a, data } = src;
    const vi = addView(data, extra.target);
    const acc = { bufferView: vi, componentType: a.componentType, count: a.count, type: a.type };
    if (a.normalized) acc.normalized = true; if (a.min) { acc.min = a.min; acc.max = a.max; }
    accs.push(acc); return accs.length - 1;
  };
  // esqueleto: nodos 0..15 (los de articulación) en el mismo orden; las mallas cuelgan de la raíz de la escena con la piel
  const nodes = sk.joints.map((n) => { const o = { name: j.nodes[n].name }; if (j.nodes[n].translation) o.translation = j.nodes[n].translation; if (j.nodes[n].children) o.children = j.nodes[n].children.map((c) => sk.joints.indexOf(c)); return o; });
  const ibm = addAcc(slice(sk.inverseBindMatrices));
  const meshes = [];
  for (const nd of j.nodes) {
    if (nd.mesh === undefined) continue;
    const m = j.meshes[nd.mesh], lod = +nd.name.split('|')[2];
    if (lod > maxLod) continue;
    const p = m.primitives[0], at = p.attributes;
    const prim = { attributes: { POSITION: addAcc(slice(at.POSITION), { target: 34962 }), NORMAL: addAcc(slice(at.NORMAL), { target: 34962 }), JOINTS_0: addAcc(slice(at.JOINTS_0), { target: 34962 }) }, indices: addAcc(slice(p.indices), { target: 34963 }), material: p.material, mode: 4 };
    if (j.materials[p.material]?.name === 'E' && at.TEXCOORD_0 !== undefined) prim.attributes.TEXCOORD_0 = addAcc(slice(at.TEXCOORD_0), { target: 34962 });  // calcomanía del emblema (UV int16 normalizado x uvScale)
    meshes.push({ name: nd.name, primitives: [prim] });
    nodes.push({ name: nd.name, mesh: meshes.length - 1, skin: 0 });
  }
  const out = {
    asset: j.asset, extensionsUsed: j.extensionsUsed, extensionsRequired: j.extensionsRequired, scene: 0, scenes: [{ nodes: [0, ...nodes.map((_, i) => i).filter((i) => i >= sk.joints.length)] }],
    nodes, meshes, materials: j.materials, accessors: accs, bufferViews: views, skins: [{ name: sk.name, joints: sk.joints.map((_, i) => i), inverseBindMatrices: ibm, skeleton: 0 }], buffers: [{ byteLength: off }],
  };
  const js = Buffer.from(JSON.stringify(out)), jpad = Buffer.alloc(pad4(js.length) - js.length, 0x20), binb = Buffer.concat(chunks), bpad = Buffer.alloc(pad4(binb.length) - binb.length);
  const total = 12 + 8 + js.length + jpad.length + 8 + binb.length + bpad.length;
  const hdr = Buffer.alloc(12); hdr.writeUInt32LE(0x46546c67, 0); hdr.writeUInt32LE(2, 4); hdr.writeUInt32LE(total, 8);
  const ch = (len, type) => { const h = Buffer.alloc(8); h.writeUInt32LE(len, 0); h.writeUInt32LE(type, 4); return h; };
  return Buffer.concat([hdr, ch(js.length + jpad.length, 0x4e4f534a), js, jpad, ch(binb.length + bpad.length, 0x004e4942), binb, bpad]);
}
