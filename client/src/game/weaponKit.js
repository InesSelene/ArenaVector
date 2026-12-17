// Kit de geometría para las armas: prismas extruidos desde perfiles 2D (con chaflán), piezas de revolución con escalones nítidos,
// calcomanías planas (ranuras, tornillos) y cables. Todo con normales planas/por anillo y UV planares para el mapa de arañazos.
import { B } from '../engine/babylon.js';

/** Triangulación por recorte de orejas de un polígono simple antihorario. */
function earclip(pts) {
  const idx = pts.map((_, i) => i), out = [];
  const ar = (a, b, c) => (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);
  let guard = 0;
  while (idx.length > 3 && guard++ < 400) {
    let cut = false;
    for (let i = 0; i < idx.length; i++) {
      const ia = idx[(i + idx.length - 1) % idx.length], ib = idx[i], ic = idx[(i + 1) % idx.length], a = pts[ia], b = pts[ib], c = pts[ic];
      if (ar(a, b, c) <= 1e-12) continue;
      let ok = true;
      for (const j of idx) { if (j === ia || j === ib || j === ic) continue; const p = pts[j]; if (ar(a, b, p) >= -1e-12 && ar(b, c, p) >= -1e-12 && ar(c, a, p) >= -1e-12) { ok = false; break; } }
      if (ok) { out.push([ia, ib, ic]); idx.splice(i, 1); cut = true; break; }
    }
    if (!cut) break;
  }
  if (idx.length === 3) out.push([idx[0], idx[1], idx[2]]);
  return out;
}
const area2 = (p) => { let s = 0; for (let i = 0; i < p.length; i++) { const a = p[i], b = p[(i + 1) % p.length]; s += a[0] * b[1] - b[0] * a[1]; } return s; };
const ccw = (p) => (area2(p) < 0 ? p.slice().reverse() : p);
const norm2 = (x, y) => { const l = Math.hypot(x, y) || 1; return [x / l, y / l]; };

class Acc {
  constructor() { this.p = []; this.n = []; this.u = []; this.i = []; }
  /** Cara plana: polígono convexo (o triángulo) con normal exterior nrm. Se corrige el orden de vértices según la convención de Babylon. */
  face(vs, nrm) {
    const base = this.p.length / 3;
    for (const v of vs) { this.p.push(v[0], v[1], v[2]); this.n.push(nrm[0], nrm[1], nrm[2]); this.u.push((v[0] + v[2]) * 5.3, (v[1] + v[2] * 0.5) * 5.3); }
    const a = vs[0], b = vs[1], c = vs[2];
    const e1 = [a[0] - b[0], a[1] - b[1], a[2] - b[2]], e2 = [c[0] - b[0], c[1] - b[1], c[2] - b[2]];
    const cx = [e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]];
    const flip = cx[0] * nrm[0] + cx[1] * nrm[1] + cx[2] * nrm[2] < 0;
    for (let k = 1; k < vs.length - 1; k++) { if (flip) this.i.push(base, base + k + 1, base + k); else this.i.push(base, base + k, base + k + 1); }
  }
  mesh(scene, name = 'wp') {
    const m = new B.Mesh(name, scene), vd = new B.VertexData();
    vd.positions = this.p; vd.normals = this.n; vd.uvs = this.u; vd.indices = this.i; vd.applyToMesh(m);
    m.isPickable = false; return m;
  }
}

export function makeKit(scene) {
  /** Prisma: polígono 2D [a,b] extruido en t0..t1 con chaflán c. axis 'z': (a,b,t)=(x,y,z); axis 'x': (a,b,t)=(z,y,x). */
  function prism(poly0, t0, t1, c, axis) {
    const poly = ccw(poly0), n = poly.length, acc = new Acc();
    const mp = axis === 'z' ? (a, b, t) => [a, b, t] : (a, b, t) => [t, b, a];
    const en = poly.map((p, i) => { const q = poly[(i + 1) % n]; return norm2(q[1] - p[1], p[0] - q[0]); }); // normal exterior de la arista i (i -> i+1)
    c = Math.min(c, (t1 - t0) / 2 - 1e-5);
    const inset = (c > 0) ? poly.map((p, i) => { const a = en[(i + n - 1) % n], b = en[i], d = 1 + a[0] * b[0] + a[1] * b[1], k = c / Math.max(d, 0.35); return [p[0] - (a[0] + b[0]) * k, p[1] - (a[1] + b[1]) * k]; }) : poly;
    const tri = earclip(inset);
    const lo = t0 + c, hi = t1 - c;
    for (const [i, j, k] of tri) {
      const A = inset[i], Bq = inset[j], C = inset[k];
      acc.face([mp(A[0], A[1], t0), mp(Bq[0], Bq[1], t0), mp(C[0], C[1], t0)], mp(0, 0, -1));
      acc.face([mp(A[0], A[1], t1), mp(Bq[0], Bq[1], t1), mp(C[0], C[1], t1)], mp(0, 0, 1));
    }
    for (let i = 0; i < n; i++) {
      const j = (i + 1) % n, p = poly[i], q = poly[j], nn = en[i];
      acc.face([mp(p[0], p[1], lo), mp(q[0], q[1], lo), mp(q[0], q[1], hi), mp(p[0], p[1], hi)], mp(nn[0], nn[1], 0));
      if (c > 0) {
        const s = 0.7071, pi = inset[i], qi = inset[j];
        acc.face([mp(pi[0], pi[1], t0), mp(qi[0], qi[1], t0), mp(q[0], q[1], lo), mp(p[0], p[1], lo)], mp(nn[0] * s, nn[1] * s, -s));
        acc.face([mp(p[0], p[1], hi), mp(q[0], q[1], hi), mp(qi[0], qi[1], t1), mp(pi[0], pi[1], t1)], mp(nn[0] * s, nn[1] * s, s));
      }
    }
    return acc.mesh(scene);
  }
  const oct = (w, h, c) => { const x = w / 2, y = h / 2; return c > 0 ? [[-x + c, -y], [x - c, -y], [x, -y + c], [x, y - c], [x - c, y], [-x + c, y], [-x, y - c], [-x, -y + c]] : [[-x, -y], [x, -y], [x, y], [-x, y]]; };
  /** Revolución sobre el eje z: perfil [[radio, z], ...] ordenado de atrás hacia delante (radio 0 en los extremos cierra la tapa). */
  function lathe(prof, seg = 12) {
    const acc = new Acc(), R = (r, z, k) => { const a = (k / seg) * Math.PI * 2; return [Math.cos(a) * r, Math.sin(a) * r, z]; };
    for (let s = 0; s < prof.length - 1; s++) {
      const [r0, z0] = prof[s], [r1, z1] = prof[s + 1], dr = r1 - r0, dz = z1 - z0, l = Math.hypot(dr, dz); if (l < 1e-6) continue;
      const nr = dz / l, nz = -dr / l;
      for (let k = 0; k < seg; k++) {
        const a0 = (k / seg) * Math.PI * 2, a1 = ((k + 1) / seg) * Math.PI * 2, am = (a0 + a1) / 2;
        const nn = [Math.cos(am) * nr, Math.sin(am) * nr, nz];
        const vs = [R(r0, z0, k), R(r0, z0, k + 1), R(r1, z1, k + 1), R(r1, z1, k)].filter((v, i, ar) => ar.findIndex((w) => Math.abs(w[0] - v[0]) + Math.abs(w[1] - v[1]) + Math.abs(w[2] - v[2]) < 1e-7) === i);
        if (vs.length >= 3) acc.face(vs, nn);
      }
    }
    return acc.mesh(scene);
  }
  /** Calcomanía rectangular plana (2 triángulos) orientada hacia dir ('+x','-x','+y','-y','+z','-z'); w y h en los otros dos ejes. */
  function decal(w, h, dir) {
    const acc = new Acc(), a = w / 2, b = h / 2;
    switch (dir) {
      case '+x': acc.face([[0, -b, -a], [0, b, -a], [0, b, a], [0, -b, a]], [1, 0, 0]); break;
      case '-x': acc.face([[0, -b, -a], [0, b, -a], [0, b, a], [0, -b, a]], [-1, 0, 0]); break;
      case '+y': acc.face([[-b, 0, -a], [b, 0, -a], [b, 0, a], [-b, 0, a]], [0, 1, 0]); break;
      case '-y': acc.face([[-b, 0, -a], [b, 0, -a], [b, 0, a], [-b, 0, a]], [0, -1, 0]); break;
      case '-z': acc.face([[-a, -b, 0], [a, -b, 0], [a, b, 0], [-a, b, 0]], [0, 0, -1]); break;
      default: acc.face([[-a, -b, 0], [a, -b, 0], [a, b, 0], [-a, b, 0]], [0, 0, 1]);
    }
    return acc.mesh(scene);
  }
  /** Disco hexagonal (tornillo / remache) mirando hacia ±x; r = radio. */
  function screw(r, dir = '+x') {
    const acc = new Acc(), s = dir === '+x' ? 1 : -1, vs = [];
    for (let k = 0; k < 6; k++) { const a = (k / 6) * Math.PI * 2; vs.push([0, Math.cos(a) * r, Math.sin(a) * r]); }
    acc.face(vs, [s, 0, 0]); return acc.mesh(scene);
  }
  /** Tubo (cable) por una polilínea; ligero: 5 lados. */
  function tube(pts, r, seg = 5) {
    const acc = new Acc(), rings = [];
    for (let i = 0; i < pts.length; i++) {
      const a = pts[Math.max(0, i - 1)], b = pts[Math.min(pts.length - 1, i + 1)];
      let d = [b[0] - a[0], b[1] - a[1], b[2] - a[2]]; const l = Math.hypot(...d) || 1; d = d.map((v) => v / l);
      let u = Math.abs(d[1]) > 0.9 ? [1, 0, 0] : [0, 1, 0];
      let s = [d[1] * u[2] - d[2] * u[1], d[2] * u[0] - d[0] * u[2], d[0] * u[1] - d[1] * u[0]]; const sl = Math.hypot(...s) || 1; s = s.map((v) => v / sl);
      u = [s[1] * d[2] - s[2] * d[1], s[2] * d[0] - s[0] * d[2], s[0] * d[1] - s[1] * d[0]];
      rings.push({ p: pts[i], s, u });
    }
    const V = (ri, k) => { const q = rings[ri], a = (k / seg) * Math.PI * 2, cs = Math.cos(a), sn = Math.sin(a); return { v: [q.p[0] + (q.s[0] * cs + q.u[0] * sn) * r, q.p[1] + (q.s[1] * cs + q.u[1] * sn) * r, q.p[2] + (q.s[2] * cs + q.u[2] * sn) * r], n: [q.s[0] * cs + q.u[0] * sn, q.s[1] * cs + q.u[1] * sn, q.s[2] * cs + q.u[2] * sn] }; };
    for (let i = 0; i < rings.length - 1; i++) for (let k = 0; k < seg; k++) {
      const a = V(i, k), b = V(i, k + 1), c = V(i + 1, k + 1), d = V(i + 1, k), nn = [(a.n[0] + b.n[0]) / 2, (a.n[1] + b.n[1]) / 2, (a.n[2] + b.n[2]) / 2];
      acc.face([a.v, b.v, c.v, d.v], nn);
    }
    return acc.mesh(scene);
  }
  return {
    px: (poly, x0, x1, c = 0) => prism(poly, x0, x1, c, 'x'),             // perfil lateral [z, y] extruido en x
    pz: (poly, z0, z1, c = 0) => prism(poly, z0, z1, c, 'z'),             // sección [x, y] extruida en z
    box: (w, h, d, c = 0) => prism(oct(w, h, c), -d / 2, d / 2, c, 'z'),
    lathe, decal, screw, tube, oct,
  };
}
