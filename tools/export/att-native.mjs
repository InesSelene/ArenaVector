// Accesorios de armas para el motor nativo. La web reconstruye el arma entera por configuración y la fusiona por material, así que no hay
// mallas sueltas por accesorio: se compara, triángulo a triángulo, el arma de fábrica con la misma arma con UNA opción cambiada.
//   añadidos = triángulos nuevos  -> data/weapons/<arma>/att_<ranura>_<id>.glb (ya colocados en el espacio del arma)
//   ocultos  = triángulos de fábrica que desaparecen -> rangos [inicio, cuenta] en el orden de triángulos del .glb de fábrica
//   d        = desplazamiento de los nodos con nombre (muzzle, grip, fore, charge, optic_eye, mag)
// y se escribe data/weapons/attachments.json. Antes de terminar se valida en Node la composición de varias configuraciones contra el arma real de la web.
import { mkdirSync } from 'node:fs';
import path from 'node:path';
import { parseGlb, triKey, writeGlb } from './glbtools.mjs';

const NODES = ['muzzle', 'grip', 'fore', 'charge', 'optic_eye', 'mag'];
const SLOTS = ['optic', 'muzzle', 'barrel', 'mag', 'grip', 'stock'];
const EPS = 1e-6;

const ranges = (idx) => { const r = []; for (const i of idx.sort((a, b) => a - b)) { const l = r[r.length - 1]; if (l && l[0] + l[1] === i) l[1]++; else r.push([i, 1]); } return r; };
const shiftTri = (t, d) => ({ ...t, p: t.p.map((v, i) => v + d[i % 3]) });
const sub = (a, b) => a.map((v, i) => +(v - b[i]).toFixed(6));

function diffGlb(F, V) {
  const map = new Map();
  F.tris.forEach((t, i) => { const k = triKey(t); const a = map.get(k); if (a) a.push(i); else map.set(k, [i]); });
  const add = [];
  for (const t of V.tris) { const k = triKey(t), a = map.get(k); if (a && a.length) a.pop(); else add.push(t); }
  const rem = []; for (const a of map.values()) rem.push(...a);
  const d = {};
  for (const n of NODES) if (F.nodes[n] && V.nodes[n]) { const dd = sub(V.nodes[n], F.nodes[n]); if (dd.some((x) => Math.abs(x) > EPS)) d[n] = dd; }
  return { add, rem, d };
}

// Compara dos listas de triángulos con tolerancia (los accesorios desplazados por el cañón difieren en ruido de float32).
function sameTris(A, B, tol = 6e-4) {
  if (A.length !== B.length) return `triángulos ${A.length} != ${B.length}`;
  const cell = 4e-3, cen = (t) => [(t.p[0] + t.p[3] + t.p[6]) / 3, (t.p[1] + t.p[4] + t.p[7]) / 3, (t.p[2] + t.p[5] + t.p[8]) / 3];
  const g = new Map(), key = (b, m, c) => `${b}|${m}|${c[0]},${c[1]},${c[2]}`;
  const cellOf = (c) => c.map((v) => Math.floor(v / cell));
  B.forEach((t, i) => { const k = key(t.bone, t.mat, cellOf(cen(t))); (g.get(k) || g.set(k, []).get(k)).push(i); });
  const used = new Uint8Array(B.length);
  const close = (a, b) => { for (let s = 0; s < 3; s++) { let ok = true; for (let v = 0; v < 3 && ok; v++) for (let c = 0; c < 3; c++) if (Math.abs(a.p[v * 3 + c] - b.p[((v + s) % 3) * 3 + c]) > tol) { ok = false; break; } if (ok) return true; } return false; };
  for (const a of A) {
    const c = cellOf(cen(a)); let found = false;
    for (let x = -1; x <= 1 && !found; x++) for (let y = -1; y <= 1 && !found; y++) for (let z = -1; z <= 1 && !found; z++) {
      const lst = g.get(key(a.bone, a.mat, [c[0] + x, c[1] + y, c[2] + z])); if (!lst) continue;
      for (const j of lst) if (!used[j] && close(a, B[j])) { used[j] = 1; found = true; break; }
    }
    if (!found) return `triángulo sin pareja (hueso ${a.bone}, ${a.mat})`;
  }
  return null;
}

/** Mismo algoritmo que el nativo (native/engine/model.cpp composeWeapon): fábrica - ocultos + añadidos. Los de boca siguen al cañón (desplazamiento d.muzzle);
 *  las parejas de opciones que interactúan (w.pairs) sustituyen a las dos opciones sueltas. */
export function compose(F, w, cfg, files) {
  const spec = w.slots, defaults = w.defaults, hide = new Uint8Array(F.tris.length), out = [], dBarrel = (spec.barrel?.[cfg.barrel]?.d?.muzzle) || [0, 0, 0];
  const sel = SLOTS.filter((s) => spec[s] && cfg[s] !== defaults[s]), used = new Set(), parts = [];
  for (const p of w.pairs || []) { const [sa, ia] = p.a.split(':'), [sb, ib] = p.b.split(':'); if (cfg[sa] === ia && cfg[sb] === ib) { parts.push({ o: p, s: 'pair' }); used.add(sa); used.add(sb); } }
  for (const s of sel) if (!used.has(s)) parts.push({ o: spec[s][cfg[s]], s });
  for (const { o } of parts) for (const [a, c] of o.hide) for (let i = a; i < a + c; i++) hide[i] = 1;
  F.tris.forEach((t, i) => { if (!hide[i]) out.push(t); });
  for (const { o, s } of parts) if (o.file) for (const t of files[o.file].tris) out.push(s === 'muzzle' ? shiftTri(t, dBarrel) : t);
  const d = {}; for (const { o } of parts) for (const [n, v] of Object.entries(o.d || {})) d[n] = (d[n] || [0, 0, 0]).map((x, i) => x + v[i]);
  out.d = d;
  return out;
}

export async function buildAttachments({ open, put, out, weapons, att }) {
  const spec = { version: 1, note: 'Ver data/README.md (accesorios).', weapons: {} }, report = [];
  let nfiles = 0, nbytes = 0;
  for (const key of Object.keys(weapons)) {
    const allowed = att.allowed[key] || {}, def = att.defaults[key];
    const defaults = { optic: def || 'iron', muzzle: 'none', barrel: 'std', mag: 'std', grip: 'none', stock: 'std' };
    const page = await open();
    const glb = async (cfg) => parseGlb(Buffer.from(await page.evaluate(([k, c]) => window.AVEXPORT.weaponGlb(k, c), [key, cfg]), 'base64'));
    const F = await glb(defaults);
    const w = { factoryTris: F.tris.length, defaults, slots: {} }, files = {};
    mkdirSync(path.join(out, 'weapons', key), { recursive: true });
    for (const slot of SLOTS) {
      if (!allowed[slot]) continue;
      w.slots[slot] = {};
      for (const id of allowed[slot]) {
        if (id === defaults[slot]) { w.slots[slot][id] = { hide: [], d: {} }; continue; }
        const V = await glb({ ...defaults, [slot]: id });
        const { add, rem, d } = diffGlb(F, V);
        const o = { hide: ranges(rem), d, tris: V.tris.length };
        if (add.length) {
          const matByName = {}; for (const m of V.materials) matByName[m.name] = m.raw;
          const rel = `weapons/${key}/att_${slot}_${id}.glb`, buf = writeGlb(add, matByName, `${key}_${slot}_${id}`);
          put(rel, buf); o.file = `${key}/att_${slot}_${id}.glb`; files[o.file] = { tris: add }; nfiles++; nbytes += buf.length;
        }
        if (slot === 'muzzle') o.followBarrel = true;
        w.slots[slot][id] = o;
        report.push(`${key}.${slot}.${id}: +${add.length} -${rem.length}${Object.keys(d).length ? ' d=' + Object.keys(d).join(',') : ''}`);
      }
    }
    // parejas de opciones de ranuras distintas: si la suma de las dos diferencias sueltas no reproduce el arma real (p. ej. pistola: mira y cañón
    // tocan la corredera), se guarda la diferencia de la pareja entera y sustituye a las dos sueltas
    w.pairs = [];
    const nd = []; for (const s of SLOTS) for (const id of allowed[s] || []) if (id !== defaults[s]) nd.push([s, id]);
    for (let i = 0; i < nd.length; i++) for (let j = i + 1; j < nd.length; j++) {
      if (nd[i][0] === nd[j][0]) continue;
      const c = { ...defaults, [nd[i][0]]: nd[i][1], [nd[j][0]]: nd[j][1] }, V = await glb(c);
      if (!sameTris(compose(F, w, c, files), V.tris)) continue;
      const { add, rem, d } = diffGlb(F, V), p = { a: nd[i].join(':'), b: nd[j].join(':'), hide: ranges(rem), d, tris: V.tris.length };
      if (add.length) {
        const matByName = {}; for (const m of V.materials) matByName[m.name] = m.raw;
        const name = `att_pair_${nd[i].join('_')}__${nd[j].join('_')}`, buf = writeGlb(add, matByName, `${key}_${name}`);
        put(`weapons/${key}/${name}.glb`, buf); p.file = `${key}/${name}.glb`; files[p.file] = { tris: add }; nfiles++; nbytes += buf.length;
      }
      w.pairs.push(p); report.push(`${key} pareja ${p.a} + ${p.b}: +${add.length} -${rem.length}`);
    }
    // validación: cada opción suelta, pares cañón x boca y configuraciones aleatorias, contra el arma real de la web
    const cfgs = [];
    for (const s of SLOTS) for (const id of allowed[s] || []) cfgs.push({ ...defaults, [s]: id });
    for (const b of allowed.barrel || []) for (const m of allowed.muzzle || []) cfgs.push({ ...defaults, barrel: b, muzzle: m });
    let seed = key.length * 7919;
    const rnd = () => { seed = (seed * 1103515245 + 12345) & 0x7fffffff; return seed / 0x7fffffff; };
    for (let i = 0; i < 8; i++) { const c = { ...defaults }; for (const s of SLOTS) if (allowed[s]) c[s] = allowed[s][Math.floor(rnd() * allowed[s].length)]; cfgs.push(c); }
    let bad = 0;
    for (const c of cfgs) {
      const V = await glb(c), got = compose(F, w, c, files);
      let err = sameTris(got, V.tris);
      for (const n of NODES) if (!err && F.nodes[n]) { const e = (got.d[n] || [0, 0, 0]).map((x, i) => F.nodes[n][i] + x - V.nodes[n][i]); if (e.some((x) => Math.abs(x) > 1e-4)) err = `nodo ${n} desviado ${e}`; }
      if (err) { bad++; console.error(`  VALIDACION ${key} ${JSON.stringify(c)}: ${err}`); }
    }
    console.log(`accesorios ${key}: ${Object.values(w.slots).reduce((n, s) => n + Object.keys(s).length, 0)} opciones, ${cfgs.length} configuraciones validadas${bad ? `, ${bad} FALLAN` : ' OK'}`);
    if (bad) throw new Error(`accesorios de ${key}: la composición no coincide con la web`);
    spec.weapons[key] = w;
    await page.close();
  }
  put('weapons/attachments.json', JSON.stringify(spec, null, 1) + '\n');
  console.log(`accesorios: ${nfiles} ficheros, ${(nbytes / 1024).toFixed(0)} KB`);
  return report;
}
