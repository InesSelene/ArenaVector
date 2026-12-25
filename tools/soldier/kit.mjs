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

/* ---------- primitivas curvas (v2): normales suaves en superficies curvas, duras en aristas ---------- */
const sgn = (x) => (x < 0 ? -1 : 1);
const pw = (x, e) => sgn(x) * Math.pow(Math.abs(x), e);
/** Malla de rejilla G[fila][col] con normales suaves por diferencias finitas. ref(p) da la dirección "hacia fuera" aproximada; sign invierte. */
function gridPrim(G, closed, ref, sign = 1) {
  const nv = G.length, nu = G[0].length, P = [], N = [], I = [];
  for (let j = 0; j < nv; j++) for (let i = 0; i < nu; i++) {
    const i0 = closed ? (i - 1 + nu) % nu : Math.max(i - 1, 0), i1 = closed ? (i + 1) % nu : Math.min(i + 1, nu - 1), j0 = Math.max(j - 1, 0), j1 = Math.min(j + 1, nv - 1);
    let n = cross(sub(G[j][i1], G[j][i0]), sub(G[j1][i], G[j0][i]));
    const r = ref(G[j][i]);
    if (len(n) < 1e-10) n = r; else n = norm(n);
    if (dot(n, r) * sign < 0) n = v3.mul(n, -1);
    P.push(G[j][i]); N.push(sign < 0 ? v3.mul(n, 1) : n);
  }
  const nq = closed ? nu : nu - 1;
  for (let j = 0; j < nv - 1; j++) for (let i = 0; i < nq; i++) { const a = j * nu + i, b = j * nu + (i + 1) % nu, c = (j + 1) * nu + (i + 1) % nu, d = (j + 1) * nu + i; I.push([a, b, c], [a, c, d]); }
  return { p: P, n: N, i: I };
}
const merge = (list) => { const r = { p: [], n: [], i: [] }; for (const q of list) { const b = r.p.length; r.p.push(...q.p); r.n.push(...q.n); for (const t of q.i) r.i.push([t[0] + b, t[1] + b, t[2] + b]); if (q.uv) r.uv = (r.uv || []).concat(q.uv); } return r; };
const flatPoly = (pts, n) => { const I = []; for (let i = 1; i + 1 < pts.length; i++) I.push([0, i, i + 1]); return { p: pts, n: pts.map(() => n), i: I }; };

/**
 * Placa curva: sección de un cilindro elíptico (eje Y) con grosor. Ángulos desde +z hacia +x. Borde biselado (suave), cantos duros.
 * rx,rz radios exteriores; h alto; th grosor; r0/r1 escala arriba/abajo; bulge abombado central; seg tramos de arco; rows divisiones verticales;
 * inner/ends/bevel activan cara interior, cantos de extremo y biselado.
 */
export function shell({ rx = 0.1, rz = 0.1, h = 0.2, th = 0.02, a0 = -1.2, a1 = 1.2, r0 = 1, r1 = 1, bulge = 0, seg = 6, rows = 1, inner = true, ends = true, bevel = true }) {
  const full = a1 - a0 >= Math.PI * 2 - 1e-3, nu = full ? seg : seg + 1, bv = Math.min(th * 0.7, h * 0.18);
  const sc = (y) => { const t = (h / 2 - y) / h; return r0 + (r1 - r0) * t + bulge * Math.sin(Math.PI * t); };
  const ang = (i) => a0 + ((a1 - a0) * i) / seg;
  const ys = [{ y: h / 2, ins: bevel ? bv * 1.1 : 0 }]; if (bevel) ys.push({ y: h / 2 - bv, ins: 0 });
  const yt = bevel ? h / 2 - bv : h / 2, yb = bevel ? -h / 2 + bv : -h / 2;
  for (let k = 1; k < rows; k++) ys.push({ y: yt + ((yb - yt) * k) / rows, ins: 0 });
  if (bevel) ys.push({ y: yb, ins: 0 }); ys.push({ y: -h / 2, ins: bevel ? bv * 1.1 : 0 });
  const pt = (a, y, ins, off) => { const s = sc(y), x = (rx * s - off - ins) * Math.sin(a), z = (rz * s - off - ins) * Math.cos(a); return [x, y, z]; };
  const out = ys.map((r) => Array.from({ length: nu }, (_, i) => pt(ang(i), r.y, r.ins, 0)));
  const ref = (p) => norm([p[0], 0, p[2]]);
  const parts = [gridPrim(out, full, ref, 1)];
  const ysI = [{ y: h / 2 }, { y: -h / 2 }];
  const inn = ysI.map((r) => Array.from({ length: nu }, (_, i) => pt(ang(i), r.y, 0, th)));
  if (inner) parts.push(gridPrim(inn, full, ref, -1));
  const nq = full ? nu : nu - 1;
  const rim = (outRow, inRow, ny) => { for (let i = 0; i < nq; i++) { const j = (i + 1) % nu; parts.push(flatPoly([outRow[i], outRow[j], inRow[j], inRow[i]], [0, ny, 0])); } };
  if (inner) { rim(out[0], inn[0], 1); rim(out[out.length - 1], inn[1], -1); }
  else { /* sin cara interior: se cierra con el borde inferior simple */ }
  if (ends && !full && inner) for (const [i, sg] of [[0, -1], [nu - 1, 1]]) {
    const a = ang(i), tg = norm([Math.cos(a) * rx * sg, 0, -Math.sin(a) * rz * sg]);
    const poly = out.map((r) => r[i]).concat([inn[1][i], inn[0][i]]);
    parts.push(flatPoly(poly, tg));
  }
  return merge(parts);
}

/** Caja con bordes redondeados (seg 1 = 2 tramos por esquina, seg 2 = 4). Normales analíticas. */
export function rbox(w, h, d, r = 0.02, seg = 1) {
  const H = [w / 2, h / 2, d / 2]; r = Math.min(r, ...H.map((x) => x * 0.98));
  const list = (Hh) => { const a = []; for (let k = 0; k <= seg; k++) a.push(-Hh + r - r + (r * k) / seg - 0); return a; };
  const lst = (Hh) => { const a = []; for (let k = 0; k <= seg; k++) a.push(-Hh + (r * k) / seg); for (let k = 0; k <= seg; k++) a.push(Hh - r + (r * k) / seg); return a; };
  const parts = [];
  for (let ax = 0; ax < 3; ax++) for (const sg of [-1, 1]) {
    const u = (ax + 1) % 3, v = (ax + 2) % 3, Lu = lst(H[u]), Lv = lst(H[v]), P = [], N = [], I = [];
    for (let j = 0; j < Lv.length; j++) for (let i = 0; i < Lu.length; i++) {
      const q = [0, 0, 0]; q[ax] = sg * H[ax]; q[u] = Lu[i]; q[v] = Lv[j];
      const inn = q.map((c, k) => Math.max(-(H[k] - r), Math.min(H[k] - r, c))), n = norm(sub(q, inn));
      P.push(v3.add(inn, v3.mul(n, r))); N.push(n);
    }
    const nu = Lu.length; for (let j = 0; j + 1 < Lv.length; j++) for (let i = 0; i + 1 < nu; i++) { const a = j * nu + i; I.push([a, a + 1, a + nu + 1], [a, a + nu + 1, a + nu]); }
    parts.push({ p: P, n: N, i: I });
  }
  return merge(parts);
}

/** Superelipsoide de diámetro 1 (se escala). n1 vertical, n2 horizontal (1 = esfera, <1 = más cuadrado). v0/v1 recortan en latitud (-90..90 grados en rad). */
export function sfloid(n1 = 1, n2 = 1, su = 10, sv = 6, v0 = -Math.PI / 2, v1 = Math.PI / 2) {
  const G = [], Nn = [];
  const c = (w, e) => pw(Math.cos(w), e), s = (w, e) => pw(Math.sin(w), e);
  for (let j = 0; j <= sv; j++) {
    const v = v0 + ((v1 - v0) * j) / sv, rowP = [], rowN = [];
    for (let i = 0; i < su; i++) {
      const u = (i / su) * Math.PI * 2;
      rowP.push([0.5 * c(v, n1) * c(u, n2), 0.5 * s(v, n1), 0.5 * c(v, n1) * s(u, n2)]);
      rowN.push(norm([c(v, 2 - n1) * c(u, 2 - n2) + 1e-9, s(v, 2 - n1), c(v, 2 - n1) * s(u, 2 - n2)]));
    }
    G.push(rowP); Nn.push(rowN);
  }
  const P = [], N = [], I = [];
  for (const r of G) P.push(...r); for (const r of Nn) N.push(...r);
  for (let j = 0; j < sv; j++) for (let i = 0; i < su; i++) { const a = j * su + i, b = j * su + (i + 1) % su, c2 = (j + 1) * su + (i + 1) % su, d = (j + 1) * su + i; I.push([a, b, c2], [a, c2, d]); }
  return { p: P, n: N, i: I };
}

/** Perfil revolucionado [[radio,y],...] de arriba a abajo (radio 0 cierra con tapa). Normales suaves salvo ángulos > thr (por defecto 35 grados). */
export function lathe(profile, seg = 12, thr = 35) {
  const n = profile.length, sn = [];
  for (let k = 0; k + 1 < n; k++) { const dr = profile[k + 1][0] - profile[k][0], dy = profile[k + 1][1] - profile[k][1], l = Math.hypot(dr, dy) || 1; sn.push([-dy / l, dr / l]); }
  const rings = [], cosT = Math.cos((thr * Math.PI) / 180);
  for (let k = 0; k < n; k++) {
    const a = sn[k - 1], b = sn[k];
    if (!a) rings.push({ r: profile[k][0], y: profile[k][1], n: b });
    else if (!b) rings.push({ r: profile[k][0], y: profile[k][1], n: a });
    else if (a[0] * b[0] + a[1] * b[1] >= cosT) { const m = [a[0] + b[0], a[1] + b[1]], l = Math.hypot(m[0], m[1]) || 1; rings.push({ r: profile[k][0], y: profile[k][1], n: [m[0] / l, m[1] / l] }); }
    else { rings.push({ r: profile[k][0], y: profile[k][1], n: a, brk: true }); rings.push({ r: profile[k][0], y: profile[k][1], n: b }); }
  }
  const P = [], N = [], I = [];
  for (const g of rings) for (let i = 0; i < seg; i++) { const t = (i / seg) * Math.PI * 2, c = Math.cos(t), s = Math.sin(t); P.push([g.r * c, g.y, g.r * s]); N.push(norm([g.n[0] * c + 1e-9, g.n[1], g.n[0] * s])); }
  for (let k = 0; k + 1 < rings.length; k++) { if (rings[k].brk) continue; for (let i = 0; i < seg; i++) { const a = k * seg + i, b = k * seg + (i + 1) % seg, c = (k + 1) * seg + (i + 1) % seg, d = (k + 1) * seg + i; I.push([a, b, c], [a, c, d]); } }
  return { p: P, n: N, i: I };
}

/** Spline Catmull-Rom por puntos 3D con sub muestras por tramo. */
export function curve(pts, sub = 3) {
  const o = [];
  for (let k = 0; k + 1 < pts.length; k++) {
    const p0 = pts[Math.max(k - 1, 0)], p1 = pts[k], p2 = pts[k + 1], p3 = pts[Math.min(k + 2, pts.length - 1)];
    for (let s = 0; s < sub; s++) { const t = s / sub, t2 = t * t, t3 = t2 * t; o.push([0, 1, 2].map((q) => 0.5 * (2 * p1[q] + (-p0[q] + p2[q]) * t + (2 * p0[q] - 5 * p1[q] + 4 * p2[q] - p3[q]) * t2 + (-p0[q] + 3 * p1[q] - 3 * p2[q] + p3[q]) * t3))); }
  }
  o.push(pts[pts.length - 1]); return o;
}
/** Tubo de sección rectangular (w ancho, t grueso) siguiendo una curva, con normal suave en las caras anchas (correas). up = lado exterior de referencia. */
export function tubeRect(path, w, t, up = [0, 0, 1]) {
  const P = [], N = [], I = [], m = path.length;
  const fr = path.map((p, i) => {
    const tg = norm(sub(path[Math.min(i + 1, m - 1)], path[Math.max(i - 1, 0)]));
    let sd = cross(tg, up); if (len(sd) < 1e-6) sd = cross(tg, [0, 1, 0]); sd = norm(sd);
    return { p, sd, nm: norm(cross(sd, tg)) };
  });
  const faces = [[1, -1, 1, 1, 'nm'], [-1, 1, -1, -1, 'nm']]; // se rellenan abajo
  const corner = (f, a, b) => v3.add(f.p, v3.add(v3.mul(f.sd, (a * w) / 2), v3.mul(f.nm, (b * t) / 2)));
  const defs = [[[-1, 1], [1, 1], (f) => f.nm], [[1, -1], [-1, -1], (f) => v3.mul(f.nm, -1)], [[1, 1], [1, -1], (f) => f.sd], [[-1, -1], [-1, 1], (f) => v3.mul(f.sd, -1)]];
  for (const [c0, c1, nf] of defs) {
    const b0 = P.length;
    for (const f of fr) { P.push(corner(f, c0[0], c0[1]), corner(f, c1[0], c1[1])); N.push(nf(f), nf(f)); }
    for (let i = 0; i + 1 < m; i++) { const a = b0 + i * 2; I.push([a, a + 1, a + 3], [a, a + 3, a + 2]); }
  }
  const parts = [{ p: P, n: N, i: I }];
  for (const [f, s] of [[fr[0], -1], [fr[m - 1], 1]]) parts.push(flatPoly([corner(f, -1, -1), corner(f, 1, -1), corner(f, 1, 1), corner(f, -1, 1)], norm(v3.mul(sub(path[m - 1], path[0]), s))));
  return merge(parts);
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
      if (xf.post) { p = rot(p, xf.post); n = norm(rot(n, xf.post)); }
      p = v3.add(p, t);
      if (xf.bulk) { const b = xf.bulk; p = [p[0] * b[0], p[1] * b[1], p[2] * b[2]]; n = norm([n[0] / b[0], n[1] / b[1], n[2] / b[2]]); }  // volumen por hueso (proporciones)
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
