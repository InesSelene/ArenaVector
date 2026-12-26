// Generador offline del soldado "armadura pesada de ciencia ficción" de Arena Vector.
// Uso: node tools/soldier/build-glb.mjs  ->  client/public/models/soldier.glb + tools/soldier/stats.json
import { writeFileSync, mkdirSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import path from 'node:path';
import { Buf, box, cyl, sphere, quad, strip, prism, shell, rbox, sfloid, lathe, curve, tubeRect, v3, writeGlb } from './kit.mjs';

const here = path.dirname(fileURLToPath(import.meta.url));
const OUT = path.resolve(here, '../../client/public/models/soldier.glb');

/* ---------- esqueleto (posiciones de reposo = articulaciones J() de buildSoldier; izquierda = x negativa) ---------- */
const JOINTS = [
  ['root', null, [0, 0, 0]], ['hips', 'root', [0, 0.98, 0]], ['torso', 'hips', [0, 0.1, 0]], ['head', 'torso', [0, 0.82, 0]],
  ['hip_L', 'hips', [-0.13, -0.06, 0]], ['knee_L', 'hip_L', [0, -0.44, 0]], ['hip_R', 'hips', [0.13, -0.06, 0]], ['knee_R', 'hip_R', [0, -0.44, 0]],
  ['shoulder_L', 'torso', [-0.35, 0.55, 0]], ['upperarm_L', 'shoulder_L', [0, 0, 0]], ['forearm_L', 'upperarm_L', [0, -0.33, 0]], ['hand_L', 'forearm_L', [0, -0.27, 0]],
  ['shoulder_R', 'torso', [0.35, 0.55, 0]], ['upperarm_R', 'shoulder_R', [0, 0, 0]], ['forearm_R', 'upperarm_R', [0, -0.33, 0]], ['hand_R', 'forearm_R', [0, -0.27, 0]],
];
const JI = Object.fromEntries(JOINTS.map((j, i) => [j[0], i]));
const WORLD = {};
for (const [n, p, t] of JOINTS) WORLD[n] = p ? v3.add(WORLD[p], t) : t.slice();

/* ---------- proporciones (v3): volumen por hueso en x/z alrededor de la articulación ----------
   El soldado v2 tenía cintura, piernas y brazos finos (parecía un robot de piezas sueltas). Se engorda la sección de cada hueso
   sin tocar las longitudes: cadera y muslos de soldado con armadura, gemelos y botas más robustos, brazos más fuertes. */
const BULK = {
  hips: [1.16, 1, 1.12], torso: [1.07, 1, 1.07], hip_L: [1.24, 1, 1.2], hip_R: [1.24, 1, 1.2], knee_L: [1.2, 1, 1.14], knee_R: [1.2, 1, 1.14],
  upperarm_L: [1.17, 1, 1.17], upperarm_R: [1.17, 1, 1.17], forearm_L: [1.13, 1, 1.13], forearm_R: [1.13, 1, 1.13], shoulder_L: [1.08, 1, 1.08], shoulder_R: [1.08, 1, 1.08],
};

/* ---------- contexto de construcción ---------- */
const bufs = new Map(); // "pieza|slot|lod" -> Buf
let cur = '', mirror = false, off = [0, 0, 0];
const getBuf = (slot, lod) => { const k = `${cur}|${slot}|${lod}`; if (!bufs.has(k)) bufs.set(k, new Buf()); return bufs.get(k); };
const bname = (b) => (mirror ? b.replace(/_R$/, '_L') : b);
const piece = (name, fn) => { cur = name; mirror = false; off = [0, 0, 0]; fn(); };
const both = (fn) => { mirror = false; fn(); mirror = true; fn(); mirror = false; };
const shift = (o, fn) => { const p = off; off = o; fn(); off = p; };
const maxDim = (a) => Math.max(...a);
function put(bone, slot, mk, pos, rotn, scl, o, minAuto) {
  const bn = bname(bone), min = o.min ?? minAuto;
  for (let lod = 0; lod < 3; lod++) {
    if (lod < min || lod > (o.max ?? 2)) continue;
    getBuf(slot, lod).add(mk(lod), { s: scl, r: rotn, t: v3.add(pos, off), mir: mirror, base: WORLD[bn], joint: JI[bn], post: o.post, bulk: o.noBulk ? null : BULK[bn] });
  }
}
const autoMin = (d) => (d < 0.026 ? 2 : d < 0.05 ? 1 : 0);
/** Caja biselada: bx(hueso, slot, pos, [w,h,d], bisel, rot, {t: afinado, min}) */
const bx = (bone, slot, pos, sz, c = 0.02, rotn = [0, 0, 0], o = {}) => {
  const small = maxDim(sz) < 0.055, big = Math.min(...sz) >= 0.06 && c >= 0.025 && o.hi !== false;
  put(bone, slot, (lod) => box(sz[0], sz[1], sz[2], c, o.t ?? 1, lod === 0 || small ? 0 : lod === 1 || !big ? 1 : 2), pos, rotn, [1, 1, 1], o, autoMin(Math.min(maxDim(sz), sz.slice().sort((a, b) => b - a)[1] * 1.6)));
};
const SEG = [6, 8, 12], SPH = [[6, 4], [8, 5], [11, 6]];
/** Cilindro/cono en Y: cy(hueso, slot, pos, [radioArriba, radioAbajo, alto], rot, {sc:[x,y,z], q}) */
const cy = (bone, slot, pos, d, rotn = [0, 0, 0], o = {}) => put(bone, slot, (lod) => cyl(d[0], d[1], d[2], Math.max(5, Math.round(SEG[lod] * (o.q || 1))), o.capT !== false, o.capB !== false), pos, rotn, o.sc || [1, 1, 1], o, autoMin(Math.max(d[0], d[1]) * 2));
/** Esfera/elipsoide: sp(hueso, slot, pos, [dx,dy,dz], rot) */
const sp = (bone, slot, pos, d, rotn = [0, 0, 0], o = {}) => put(bone, slot, (lod) => sphere(Math.max(5, Math.round(SPH[lod][0] * (o.q || 1))), SPH[lod][1]), pos, rotn, typeof d === 'number' ? [d, d, d] : d, o, autoMin(maxDim(typeof d === 'number' ? [d] : d)));
/** Línea de panel / tira de neón plana (2 triángulos): ln(hueso, slot, pos, [ancho, alto], rot) mira a +z antes de rotar */
const ln = (bone, slot, pos, sz, rotn = [0, 0, 0], o = {}) => put(bone, slot, () => quad(sz[0], sz[1]), pos, rotn, [1, 1, 1], o, slot === 'G' ? 1 : 2);
const em = (bone, pos, s, rotn) => put(bone, 'E', () => quad(s, s, true), pos, rotn, [1, 1, 1], {}, 0);
const tube = (bone, slot, path, w, t, up, o = {}) => { const bn = bname(bone), pp = path.map((p) => v3.add(p, off)); for (let lod = 0; lod < 3; lod++) { if (lod < (o.min ?? 0)) continue; getBuf(slot, lod).add(strip(pp, w, t, up), { s: [1, 1, 1], r: [0, 0, 0], t: [0, 0, 0], mir: mirror, base: WORLD[bn], joint: JI[bn], bulk: BULK[bn] }); } };
const PI = Math.PI;

/* ---------- primitivas curvas (v2) con detalle por LOD ---------- */
const LF = [0.5, 0.62, 1];
/** Placa curva (ver kit.shell). seg/rows se dan para el LOD alto; el bajo baja tramos, quita cara interior y bisel. */
const sh = (bone, slot, pos, o, rotn = [0, 0, 0], op = {}) => put(bone, slot, (lod) => shell({ ...o, seg: Math.max(3, Math.round((o.seg || 6) * LF[lod])), rows: lod === 0 ? Math.min(2, o.rows || 1) : lod === 1 ? Math.max(1, Math.ceil((o.rows || 1) * 0.67)) : (o.rows || 1), inner: lod > 0, bevel: lod > 0, ends: lod > 0 }), pos, rotn, [1, 1, 1], op, 0);
/** Superelipsoide/esfera achatada: sf(hueso, slot, pos, [dx,dy,dz], rot, {n1,n2,v0,v1,q}) */
const sf = (bone, slot, pos, d, rotn = [0, 0, 0], o = {}) => put(bone, slot, (lod) => sfloid(o.n1 ?? 1, o.n2 ?? 1, Math.max(5, Math.round([6, 7, 11][lod] * (o.q || 1))), Math.max(2, Math.round([3, 4, 6][lod] * (o.q || 1) * ((o.v1 ?? PI / 2) - (o.v0 ?? -PI / 2)) / PI)), o.v0 ?? -PI / 2, o.v1 ?? PI / 2), pos, rotn, d, o, autoMin(Math.max(...d) * 0.8));
/** Perfil revolucionado */
const lt = (bone, slot, pos, profile, rotn = [0, 0, 0], o = {}) => put(bone, slot, (lod) => lathe(profile, Math.max(5, Math.round([6, 8, 12][lod] * (o.q || 1)))), pos, rotn, o.sc || [1, 1, 1], o, 0);
/** Caja redondeada: a LOD alto rbox (normales suaves), si no biselada. */
const rb = (bone, slot, pos, sz, c = 0.02, rotn = [0, 0, 0], o = {}) => {
  const mn = Math.min(...sz), hi = mn >= 0.05 && c >= 0.018 && o.hi !== false;
  put(bone, slot, (lod) => (lod === 2 && hi ? rbox(sz[0], sz[1], sz[2], Math.min(c, mn * 0.45), 1) : box(sz[0], sz[1], sz[2], c, o.t ?? 1, lod === 0 || maxDim(sz) < 0.055 ? 0 : lod === 1 || !hi ? 1 : 2)), pos, rotn, [1, 1, 1], o, autoMin(Math.min(maxDim(sz), sz.slice().sort((a, b) => b - a)[1] * 1.6)));
};
/** Correa de sección rectangular siguiendo una curva (Catmull-Rom). */
const tb = (bone, slot, path, w, t, upv, o = {}) => { const bn = bname(bone), pp = path.map((p) => v3.add(p, off)); for (let lod = 0; lod < 3; lod++) { if (lod < (o.min ?? 0)) continue; getBuf(slot, lod).add(tubeRect(curve(pp, [1, 2, 3][lod]), w, t, upv), { s: [1, 1, 1], r: [0, 0, 0], t: [0, 0, 0], mir: mirror, base: WORLD[bn], joint: JI[bn], bulk: BULK[bn] }); } };
const TAU = PI * 2;

/* =====================================================================================
   BASE: traje oscuro, cadera, piernas con placas curvas, torso interior y espalda, brazos y guantes
   ===================================================================================== */
piece('base', () => {
  /* ----- cadera y cinturón ----- */
  sf('hips', 'Su', [0, 0.0, 0], [0.37, 0.27, 0.27]);
  sh('hips', 'D', [0, 0.075, 0], { rx: 0.19, rz: 0.155, h: 0.07, th: 0.022, a0: 0, a1: TAU, seg: 12, r0: 1, r1: 1.02 }); // cinturón
  sh('hips', 'A2', [0, -0.045, 0], { rx: 0.195, rz: 0.16, h: 0.15, th: 0.03, a0: -0.8, a1: 0.8, r0: 1, r1: 0.92, bulge: 0.07, seg: 6, rows: 2 }, [0.04, 0, 0]); // faldón frontal
  sh('hips', 'A2', [0, -0.03, 0], { rx: 0.195, rz: 0.16, h: 0.15, th: 0.03, a0: PI - 0.9, a1: PI + 0.9, r0: 1, r1: 0.92, bulge: 0.06, seg: 6, rows: 2 }); // faldón trasero
  rb('hips', 'A', [0, 0.078, 0.172], [0.085, 0.06, 0.03], 0.02); rb('hips', 'G', [0, 0.078, 0.19], [0.05, 0.012, 0.01], 0.004);
  ln('hips', 'D', [0, -0.045, 0.174], [0.004, 0.12], [0.04, 0, 0], { min: 2 });
  both(() => {
    sh('hips', 'A2', [0.015, -0.06, 0], { rx: 0.19, rz: 0.15, h: 0.17, th: 0.03, a0: 0.85, a1: 2.25, r0: 1, r1: 0.95, bulge: 0.05, seg: 5, rows: 2 }); // cadera lateral
    ln('hips', 'G', [0.206, -0.08, 0.0], [0.01, 0.1], [0, PI / 2, 0.0], { min: 1 });
    cy('hips', 'D', [0.215, 0.02, 0.0], [0.012, 0.012, 0.05], [PI / 2, 0, 0], { min: 2, q: 0.7 });
  });

  /* ----- piernas ----- */
  both(() => {
    sf('hip_R', 'Su', [0, 0, 0], [0.17, 0.17, 0.17]);
    cy('hip_R', 'Su', [0, -0.23, 0], [0.11, 0.085, 0.46]);
    // muslo: dos placas curvas que envuelven (frente y lados), lama inferior y banda de rodilla
    sh('hip_R', 'A', [0, -0.14, 0], { rx: 0.128, rz: 0.128, h: 0.2, th: 0.024, a0: -1.5, a1: 1.5, r0: 1.02, r1: 0.95, bulge: 0.06, seg: 8, rows: 3 }, [0.05, 0, 0]);
    sh('hip_R', 'A2', [0, -0.295, 0], { rx: 0.108, rz: 0.108, h: 0.15, th: 0.022, a0: -1.4, a1: 1.4, r0: 1.0, r1: 0.9, bulge: 0.05, seg: 7, rows: 2 }, [0.03, 0, 0]);
    sh('hip_R', 'D', [0, -0.2, 0], { rx: 0.1, rz: 0.1, h: 0.2, th: 0.03, a0: 1.9, a1: 4.3, r0: 1, r1: 0.88, seg: 5, rows: 1 }, [0, 0, 0], { min: 1 }); // placa trasera
    ln('hip_R', 'G', [0.1285, -0.15, 0.02], [0.012, 0.16], [0, PI / 2, 0], { min: 1 });
    ln('hip_R', 'D', [0, -0.225, 0.139], [0.14, 0.005], [0.04, 0, 0], { min: 2 });
    sf('knee_R', 'Su', [0, 0, 0], [0.145, 0.145, 0.145]);
    cy('knee_R', 'D', [0, 0, 0], [0.075, 0.075, 0.05], [0, 0, PI / 2], { min: 1 });
    // pierna inferior: espinilla robusta, grebas envolventes en dos tramos, tobillo y bota
    cy('knee_R', 'Su', [0, -0.21, 0], [0.08, 0.058, 0.4]); sf('knee_R', 'Su', [0, -0.12, -0.04], [0.14, 0.2, 0.15]);
    sh('knee_R', 'A', [0, -0.185, 0.0], { rx: 0.098, rz: 0.108, h: 0.27, th: 0.026, a0: -1.7, a1: 1.7, r0: 1.0, r1: 0.78, bulge: 0.07, seg: 8, rows: 3 }, [-0.05, 0, 0]);
    sh('knee_R', 'A2', [0, -0.35, 0.005], { rx: 0.075, rz: 0.082, h: 0.1, th: 0.022, a0: -1.6, a1: 1.6, r0: 1.0, r1: 0.9, seg: 6, rows: 1 }, [0.04, 0, 0]);
    sh('knee_R', 'D', [0, -0.2, 0], { rx: 0.075, rz: 0.075, h: 0.24, th: 0.03, a0: 2.0, a1: 4.3, r0: 1, r1: 0.8, bulge: 0.05, seg: 5, rows: 2 }, [0, 0, 0], { min: 1 }); // gemelo
    ln('knee_R', 'G', [0, -0.2, 0.116], [0.012, 0.18], [-0.05, 0, 0], { min: 1 }); ln('knee_R', 'G', [0.098, -0.18, 0.0], [0.012, 0.16], [0, PI / 2, 0], { min: 2 });
    cy('knee_R', 'D', [0, -0.385, 0], [0.075, 0.072, 0.07]);
    rb('knee_R', 'D', [0, -0.44, 0.04], [0.16, 0.1, 0.28], 0.05); // caña de bota
    rb('knee_R', 'A', [0, -0.438, 0.165], [0.15, 0.085, 0.16], 0.035, [0.1, 0, 0]); // puntera (caja redondeada: la semiesfera de pocos lados parecía una garra)
    rb('knee_R', 'D', [0, -0.45, -0.08], [0.14, 0.07, 0.1], 0.03);
    rb('knee_R', 'Su', [0, -0.482, 0.04], [0.18, 0.04, 0.33], 0.016);
    ln('knee_R', 'G', [0.0, -0.41, 0.186], [0.1, 0.007], [0.1, 0, 0], { min: 1 });
  });
  // funda de pistola en el muslo derecho
  rb('hip_R', 'D', [0.153, -0.18, 0.02], [0.052, 0.22, 0.12], 0.024, [0, 0, -0.03]);
  rb('hip_R', 'A2', [0.153, -0.08, 0.02], [0.06, 0.05, 0.13], 0.02, [0, 0, -0.03]);
  rb('hip_R', 'D', [0.153, -0.035, -0.04], [0.04, 0.07, 0.05], 0.015, [-0.3, 0, 0], { min: 1 });
  rb('hip_R', 'G', [0.182, -0.1, 0.04], [0.006, 0.05, 0.02], 0.002);
  // bolsa de cargadores en el muslo izquierdo
  rb('hip_L', 'D', [-0.153, -0.2, 0.02], [0.062, 0.16, 0.14], 0.026);
  rb('hip_L', 'A2', [-0.153, -0.13, 0.02], [0.068, 0.05, 0.146], 0.016);
  rb('hip_L', 'G', [-0.188, -0.14, 0.05], [0.006, 0.03, 0.04], 0.002);
  rb('hip_L', 'D', [-0.153, -0.3, -0.03], [0.03, 0.12, 0.035], 0.01, [0.06, 0, 0], { min: 1 });

  /* ----- abdomen: portacargadores sobre el traje ----- */
  cy('torso', 'Su', [0, 0.07, 0], [0.155, 0.17, 0.22], [0, 0, 0], { sc: [1, 1, 0.8] });
  for (const x of [-0.105, 0, 0.105]) {
    const ry = x * 2.4, zz = 0.152 - Math.abs(x) * 0.18;
    rb('torso', 'D', [x, 0.075, zz], [0.088, 0.1, 0.05], 0.022, [0, ry, 0]);
    sh('torso', 'A2', [x, 0.123, zz - 0.012], { rx: 0.06, rz: 0.05, h: 0.034, th: 0.014, a0: -0.8 + ry, a1: 0.8 + ry, seg: 4, rows: 1 }, [0, 0, 0], { min: 1 });
    rb('torso', 'G', [x + Math.sin(ry) * 0.04, 0.12, zz + 0.028], [0.03, 0.01, 0.008], 0.003, [0, ry, 0], { min: 2 });
  }
  ln('torso', 'D', [0, 0.04, 0.18], [0.3, 0.004], [0, 0, 0], { min: 2 });

  /* ----- torso interior: caja torácica con traje y espalda blindada ----- */
  sf('torso', 'Su', [0, 0.4, 0], [0.38, 0.42, 0.28], [0, 0, 0], { n1: 0.9, n2: 0.9 });
  sf('torso', 'Su', [0, 0.56, 0], [0.5, 0.2, 0.26], [0, 0, 0], { q: 0.8 }); // trapecios / base del cuello
  sh('torso', 'A2', [0, 0.43, 0], { rx: 0.205, rz: 0.158, h: 0.3, th: 0.034, a0: 2.0, a1: 4.28, r0: 0.95, r1: 0.9, bulge: 0.1, seg: 10, rows: 3 }, [0.0, 0, 0]); // placa dorsal
  sh('torso', 'D', [0, 0.16, 0], { rx: 0.17, rz: 0.14, h: 0.12, th: 0.028, a0: 2.2, a1: 4.1, seg: 6, rows: 1 }); // lumbar
  rb('torso', 'D', [0, 0.44, -0.218], [0.055, 0.3, 0.03], 0.012, [0, 0, 0], { min: 1 }); ln('torso', 'G', [0, 0.44, -0.2345], [0.012, 0.24], [0, PI, 0], { min: 1 });
  ln('torso', 'D', [0, 0.32, -0.213], [0.34, 0.005], [0, PI, 0], { min: 2 });
  // cuello y gorguera interior
  cy('torso', 'Su', [0, 0.72, 0], [0.058, 0.07, 0.13]);
  cy('torso', 'D', [0, 0.67, 0], [0.09, 0.1, 0.05], [0, 0, 0], { q: 1.3 });
  sh('torso', 'G', [0, 0.695, 0], { rx: 0.09, rz: 0.09, h: 0.01, th: 0.008, a0: 0, a1: TAU, seg: 10 }, [0, 0, 0], { min: 1 });

  /* ----- brazos ----- */
  both(() => {
    const OPEN = { a0: -1.0, a1: 4.14 }; // abierto hacia el cuerpo (-x en el brazo derecho)
    sf('shoulder_R', 'Su', [0, 0, 0], [0.16, 0.16, 0.16]);
    cy('upperarm_R', 'Su', [0, -0.165, 0], [0.074, 0.062, 0.33]);
    sh('upperarm_R', 'A2', [0, -0.14, 0], { rx: 0.088, rz: 0.088, h: 0.19, th: 0.02, ...OPEN, r0: 1, r1: 0.92, bulge: 0.07, seg: 8, rows: 2 });
    sh('upperarm_R', 'D', [0, -0.265, 0], { rx: 0.07, rz: 0.07, h: 0.04, th: 0.016, a0: 0, a1: TAU, seg: 8 }, [0, 0, 0], { min: 1 });
    ln('upperarm_R', 'G', [0.0, -0.14, 0.0925], [0.012, 0.1], [0, 0, 0], { min: 1 });
    sf('forearm_R', 'Su', [0, 0, 0], [0.12, 0.12, 0.12]);
    sh('forearm_R', 'D', [0, 0.0, -0.01], { rx: 0.075, rz: 0.08, h: 0.07, th: 0.018, a0: PI - 1.2, a1: PI + 1.2, seg: 5, rows: 1 }, [0, 0, 0], { min: 1 }); // codera
    cy('forearm_R', 'Su', [0, -0.135, 0], [0.062, 0.05, 0.27]);
    sh('forearm_R', 'A', [0, -0.12, 0], { rx: 0.077, rz: 0.077, h: 0.2, th: 0.022, ...OPEN, r0: 1, r1: 0.82, bulge: 0.1, seg: 8, rows: 3 }); // guardabrazo
    sh('forearm_R', 'A2', [0.0, -0.215, 0], { rx: 0.062, rz: 0.062, h: 0.06, th: 0.016, a0: 0, a1: TAU, seg: 8 }, [0, 0, 0], { min: 1 });
    ln('forearm_R', 'G', [0.0, -0.12, 0.0775], [0.012, 0.14], [0, 0, 0], { min: 1 });
    // mano enguantada
    cy('hand_R', 'Su', [0, -0.012, 0], [0.043, 0.043, 0.04]);
    rb('hand_R', 'D', [0, -0.075, 0], [0.096, 0.11, 0.08], 0.03);
    rb('hand_R', 'D', [0, -0.108, 0.048], [0.088, 0.05, 0.045], 0.02);
    rb('hand_R', 'A2', [0, -0.07, -0.046], [0.082, 0.075, 0.025], 0.014);
    cy('hand_R', 'D', [-0.05, -0.065, 0.02], [0.016, 0.014, 0.07], [0, 0, 0.25], { q: 0.8 });
    for (let i = 0; i < 3; i++) ln('hand_R', 'Su', [(i - 1) * 0.027, -0.115, 0.0712], [0.003, 0.04], [0, 0, 0], { min: 2 });
  });
});

/* =====================================================================================
   PECHOS: peto abombado en placas, gorguera, correas cruzadas con hebillas
   ===================================================================================== */
const up = (c, rz, a) => [c[0] - a * Math.sin(rz), c[1] + a * Math.cos(rz), c[2]];
function crossStraps(zf = 0.2, w = 0.045) {
  tb('torso', 'D', [[0.175, 0.69, 0.02], [0.16, 0.65, 0.12], [0.1, 0.55, zf - 0.02], [0.0, 0.42, zf + 0.012], [-0.1, 0.32, zf], [-0.17, 0.22, zf - 0.07]], w, 0.016, [0, 0, 1]);
  tb('torso', 'D', [[-0.175, 0.69, 0.02], [-0.16, 0.65, 0.12], [-0.1, 0.55, zf - 0.02], [0.0, 0.42, zf + 0.012], [0.1, 0.32, zf], [0.17, 0.22, zf - 0.07]], w * 0.9, 0.014, [0, 0, 1], { min: 1 });
  rb('torso', 'A2', [0, 0.42, zf + 0.03], [0.06, 0.07, 0.024], 0.01); rb('torso', 'G', [0, 0.42, zf + 0.046], [0.026, 0.03, 0.01], 0.003); rb('torso', 'D', [0, 0.42, zf + 0.052], [0.008, 0.05, 0.004], 0.001, [0, 0, 0], { min: 2 });
}
const gorget = (hi = 0.075, rr = 0.14) => {
  sh('torso', 'A2', [0, 0.7 + hi / 2 - 0.03, 0], { rx: rr, rz: rr * 0.88, h: hi, th: 0.022, a0: 0, a1: TAU, r0: 0.86, r1: 1.0, seg: 20 }); // más tramos: con 7 en el LOD medio parecía de esquirlas
  sh('torso', 'G', [0, 0.7 + hi - 0.025, 0], { rx: rr * 0.9, rz: rr * 0.8, h: 0.01, th: 0.008, a0: 0, a1: TAU, seg: 20 }, [0, 0, 0], { min: 1 });
};
const peto = (y = 0.47, h = 0.25, rx = 0.215, rz = 0.165, th = 0.036, extra = {}) => sh('torso', 'A', [0, y, 0], { rx, rz, h, th, a0: -1.3, a1: 1.3, r0: 0.93, r1: 0.88, bulge: 0.11, seg: 10, rows: 3, ...extra }, [-0.06, 0, 0]);
const fauld = (n = 2) => { for (let i = 0; i < n; i++) sh('torso', i % 2 ? 'A' : 'A2', [0, 0.235 - i * 0.065, 0], { rx: 0.19 - i * 0.012, rz: 0.15 - i * 0.008, h: 0.075, th: 0.024, a0: -1.2, a1: 1.2, r0: 1, r1: 0.95, bulge: 0.04, seg: 8, rows: 1 }, [0.08, 0, 0]); };

piece('chest0', () => { // Estándar
  peto();
  sh('torso', 'A2', [0, 0.315, 0], { rx: 0.2, rz: 0.155, h: 0.1, th: 0.03, a0: -1.25, a1: 1.25, r0: 1, r1: 0.92, bulge: 0.05, seg: 8, rows: 2 }, [-0.03, 0, 0]);
  rb('torso', 'D', [0, 0.47, 0.178], [0.018, 0.2, 0.012], 0.005, [-0.1, 0, 0], { min: 1 });
  ln('torso', 'D', [0, 0.37, 0.188], [0.3, 0.005], [-0.04, 0, 0], { min: 2 });
  gorget(); fauld(2); crossStraps(0.205);
  em('torso', [0.125, 0.52, 0.18], 0.12, [-0.1, 0.5, 0]);
});
piece('chest1', () => { // Asalto: portacargadores y bandolera
  peto(0.5, 0.18, 0.205, 0.155, 0.03);
  for (let i = -1; i <= 1; i++) {
    const x = i * 0.1, ry = x * 2.4;
    rb('torso', 'D', [x, 0.305, 0.168 - Math.abs(x) * 0.18], [0.075, 0.125, 0.05], 0.02, [-0.04, ry, 0]);
    rb('torso', 'A2', [x, 0.37, 0.172 - Math.abs(x) * 0.18], [0.08, 0.034, 0.055], 0.012, [-0.04, ry, 0]);
    rb('torso', 'G', [x, 0.25, 0.2 - Math.abs(x) * 0.18], [0.04, 0.012, 0.01], 0.004, [0, ry, 0], { min: 1 });
  }
  tb('torso', 'D', [[0.17, 0.69, 0.02], [0.15, 0.64, 0.12], [0.08, 0.55, 0.2], [-0.02, 0.44, 0.215], [-0.12, 0.34, 0.205], [-0.17, 0.26, 0.15]], 0.05, 0.016, [0, 0, 1]);
  for (let i = 0; i < 5; i++) { const t = (i + 0.5) / 5; cy('torso', i % 2 ? 'A2' : 'G', [0.1 - 0.22 * t, 0.58 - 0.26 * t, 0.2 + 0.0 * t + 0.012], [0.011, 0.011, 0.05], [0, 0, 0.8], { q: 0.8, min: 1 }); }
  gorget(0.065, 0.135); fauld(1);
  em('torso', [0.13, 0.55, 0.175], 0.11, [-0.1, 0.5, 0]);
});
piece('chest2', () => { // Blindado: placa gruesa en capas, gorguera alta, laterales
  peto(0.47, 0.28, 0.225, 0.175, 0.05, { bulge: 0.14 });
  sh('torso', 'A', [0, 0.64, 0], { rx: 0.18, rz: 0.13, h: 0.06, th: 0.03, a0: -1.3, a1: 1.3, r0: 0.85, r1: 1.0, seg: 8, rows: 1 }, [-0.15, 0, 0]);
  sh('torso', 'A2', [0, 0.31, 0], { rx: 0.205, rz: 0.16, h: 0.11, th: 0.04, a0: -1.25, a1: 1.25, r0: 1, r1: 0.92, bulge: 0.05, seg: 8, rows: 2 }, [-0.03, 0, 0]);
  rb('torso', 'G', [0, 0.47, 0.215], [0.02, 0.2, 0.01], 0.004, [-0.12, 0, 0]);
  for (const x of [-0.12, 0.12]) rb('torso', 'D', [x, 0.47, 0.208], [0.012, 0.22, 0.01], 0.003, [-0.12, 0, 0], { min: 1 });
  gorget(0.1, 0.145); sh('torso', 'A2', [0, 0.7, -0.07], { rx: 0.16, rz: 0.1, h: 0.1, th: 0.03, a0: PI - 1.1, a1: PI + 1.1, seg: 6, rows: 1 }, [0.1, 0, 0]);
  both(() => {
    sh('torso', 'A2', [0, 0.42, 0], { rx: 0.22, rz: 0.17, h: 0.22, th: 0.04, a0: 1.3, a1: 2.0, r0: 1, r1: 0.95, seg: 4, rows: 1 }); ln('torso', 'G', [0.222, 0.42, 0.02], [0.012, 0.18], [0, PI / 2, 0], { min: 1 });
  });
  fauld(2);
  em('torso', [0.13, 0.52, 0.206], 0.13, [-0.1, 0.5, 0]);
});
piece('chest3', () => { // Explorador: arnés, radio, cuchillo
  peto(0.47, 0.2, 0.2, 0.15, 0.026, { a0: -1.1, a1: 1.1 });
  rb('torso', 'D', [-0.12, 0.52, 0.17], [0.07, 0.11, 0.045], 0.016, [-0.1, -0.5, 0]); cy('torso', 'D', [-0.15, 0.62, 0.15], [0.007, 0.007, 0.12], [0, 0, 0.1], { q: 0.7, min: 1 }); sf('torso', 'G', [-0.155, 0.685, 0.15], [0.022, 0.022, 0.022], [0, 0, 0], { min: 1 });
  rb('torso', 'G', [-0.125, 0.49, 0.19], [0.04, 0.012, 0.008], 0.003, [0, -0.5, 0], { min: 1 });
  rb('torso', 'D', [0.17, 0.26, 0.17], [0.026, 0.15, 0.02], 0.008, [0, 0.9, -0.2]); rb('torso', 'A', [0.15, 0.34, 0.178], [0.03, 0.04, 0.026], 0.008, [0, 0.9, -0.2], { min: 1 });
  crossStraps(0.19, 0.04);
  for (const i of [-1, 1]) { rb('hips', 'A2', [i * 0.13, 0.0, 0.17], [0.07, 0.075, 0.05], 0.015, [0, i * 0.5, 0]); }
  gorget(0.05, 0.13); fauld(1);
  em('torso', [0.09, 0.55, 0.17], 0.1, [-0.1, 0.4, 0]);
});

/* =====================================================================================
   HOMBRERAS 0..3: arcos en capas sobre el hombro (derecha; la izquierda se espeja)
   ===================================================================================== */
function pads(i) {
  const B = 'shoulder_R';
  // arco: eje a lo largo de z (rot x 90 grados) y luego inclinado hacia fuera (post)
  const A_ = (slot, x, y, rx, rz, len, tilt, th, o = {}) => put(B, slot, (lod) => shell({ rx, rz, h: len, th, a0: PI - 1.0, a1: PI + 0.7, r0: 1, r1: 1, seg: Math.max(4, Math.round(8 * LF[lod])), rows: 1, inner: lod > 0, bevel: lod > 0, ends: lod > 0, ...o }), [x, y, 0], [PI / 2, 0, 0], [1, 1, 1], { post: [0, 0, tilt] }, 0);
  const lam = (slot, x, y, w, hh, d, tilt) => sf(B, slot, [x + 0.045, y - 0.06, 0], [w * 0.84, hh * 0.62, d * 0.86], [0, 0, tilt - 0.22], { v0: -0.75, v1: PI / 2, n1: 0.75, n2: 0.9, q: 1.0 });
  const dome = (slot, x, y, w, hh, d, tilt, o = {}) => sf(B, slot, [x, y, 0], [w, hh, d], [0, 0, tilt], { v0: -0.25, v1: PI / 2, n1: 0.85, n2: 0.9, q: 1.2, ...o });
  if (i === 0) { // Estándar: cúpula y dos láminas bajo ella
    dome('A', 0.04, 0.0, 0.27, 0.21, 0.28, -0.3); lam('A2', 0.04, 0.0, 0.27, 0.21, 0.28, -0.3);
    ln(B, 'G', [0.04, 0.093, 0.14], [0.1, 0.01], [-0.1, 0, -0.3], { min: 1 });
    sf(B, 'D', [0.0, 0.1, 0], [0.07, 0.03, 0.07], [0, 0, -0.3], { min: 1 });
  } else if (i === 1) { // Pesadas: domo grande con aleta
    dome('A', 0.05, 0.0, 0.34, 0.29, 0.37, -0.22); lam('A2', 0.05, 0.0, 0.34, 0.29, 0.37, -0.22);
    rb(B, 'D', [0.02, 0.14, 0], [0.05, 0.03, 0.2], 0.014, [0, 0, -0.22], { min: 1 });
    ln(B, 'G', [0.06, 0.1, 0.185], [0.2, 0.02], [-0.1, 0, -0.22], { min: 0 });
  } else if (i === 2) { // Ligeras: cúpula baja y una lámina
    dome('A', 0.03, 0.0, 0.21, 0.14, 0.24, -0.28); lam('A2', 0.03, 0.0, 0.21, 0.14, 0.24, -0.28);
    ln(B, 'G', [0.03, 0.06, 0.12], [0.08, 0.01], [-0.1, 0, -0.28], { min: 1 });
  } else { // Tácticas: cúpula media, linterna y bolsa
    dome('A', 0.03, 0.0, 0.24, 0.18, 0.26, -0.3); lam('A2', 0.03, 0.0, 0.24, 0.18, 0.26, -0.3);
    rb(B, 'D', [0.1, 0.04, 0.115], [0.07, 0.065, 0.08], 0.02, [0, 0, -0.3]); cy(B, 'G', [0.1, 0.04, 0.17], [0.032, 0.036, 0.05], [PI / 2, 0, 0], { q: 0.9 }); cy(B, 'Vz', [0.1, 0.04, 0.196], [0.026, 0.026, 0.006], [PI / 2, 0, 0], { q: 0.9, min: 1 });
    rb(B, 'D', [0.1, 0.06, -0.14], [0.075, 0.09, 0.06], 0.02, [0, 0, -0.3]); rb(B, 'A2', [0.1, 0.11, -0.14], [0.08, 0.03, 0.066], 0.01, [0, 0, -0.3], { min: 1 });
  }
}
for (let i = 0; i < 4; i++) { piece('shoulderR' + i, () => pads(i)); piece('shoulderL' + i, () => { mirror = true; pads(i); mirror = false; }); }

/* =====================================================================================
   RODILLERAS 0..2
   ===================================================================================== */
const kn = (i) => both(() => {
  const B = 'knee_R';
  const ring = (y, r, th = 0.018, h = 0.03, slot = 'D', o = {}) => sh(B, slot, [0, y, 0.0], { rx: r, rz: r, h, th, a0: 0, a1: TAU, seg: 10, rows: 1 }, [0, 0, 0], o);
  if (i === 1) { // pesadas
    sf(B, 'A2', [0, 0.0, 0.082], [0.2, 0.19, 0.15], [-0.1, 0, 0], { n1: 0.85, n2: 0.85 }); sf(B, 'G', [0, 0, 0.158], [0.08, 0.03, 0.02], [-0.1, 0, 0], { min: 1 });
    sh(B, 'A', [0, -0.2, 0.0], { rx: 0.118, rz: 0.128, h: 0.26, th: 0.03, a0: -1.2, a1: 1.2, r0: 1.0, r1: 0.76, bulge: 0.06, seg: 7, rows: 3 }, [-0.05, 0, 0]);
    rb(B, 'D', [0.12, -0.02, 0.02], [0.05, 0.1, 0.1], 0.02);
    sh(B, 'A2', [0, 0.1, 0.0], { rx: 0.12, rz: 0.12, h: 0.07, th: 0.026, a0: -1.2, a1: 1.2, seg: 7, rows: 1 }, [0.1, 0, 0], { min: 1 });
    ln(B, 'G', [0, -0.2, 0.139], [0.012, 0.18], [-0.05, 0, 0], { min: 1 });
    for (const x of [-0.07, 0.07]) cy(B, 'D', [x, 0.06, 0.12], [0.012, 0.012, 0.016], [PI / 2, 0, 0], { min: 2, q: 0.7 });
  } else if (i === 2) { // tácticas
    sf(B, 'A2', [0, 0, 0.07], [0.125, 0.105, 0.09], [-0.1, 0, 0], { n1: 0.9 });
    ring(0.065, 0.09, 0.016, 0.026, 'G', { min: 1 }); ring(-0.065, 0.088, 0.016, 0.026, 'G', { min: 1 });
    cy(B, 'D', [0, 0, 0.0], [0.082, 0.082, 0.014], [0, 0, PI / 2], { min: 1, q: 1.2 }); rb(B, 'D', [0.098, 0, 0.0], [0.03, 0.1, 0.1], 0.012, [0, 0, 0], { min: 1 });
    rb(B, 'D', [0, -0.0, 0.118], [0.05, 0.03, 0.02], 0.008, [0, 0, 0], { min: 2 });
  } else { // estándar
    sf(B, 'A2', [0, 0, 0.078], [0.15, 0.14, 0.11], [-0.1, 0, 0], { n1: 0.85, n2: 0.9 }); sf(B, 'G', [0, 0, 0.128], [0.06, 0.02, 0.016], [-0.1, 0, 0], { min: 1 });
    ring(0.095, 0.087, 0.018, 0.034, 'D', { min: 1 }); ring(-0.095, 0.085, 0.018, 0.034, 'D', { min: 1 });
    sh(B, 'A', [0, -0.2, 0], { rx: 0.108, rz: 0.118, h: 0.04, th: 0.02, a0: -1.0, a1: 1.0, seg: 5, rows: 1 }, [-0.05, 0, 0], { min: 2 });
  }
});
for (let i = 0; i < 3; i++) piece('knee' + i, () => kn(i));

/* =====================================================================================
   MOCHILAS 0..2
   ===================================================================================== */
piece('pack0', () => { // celdas de energía
  rb('torso', 'D', [0, 0.42, -0.24], [0.44, 0.44, 0.18], 0.07); rb('torso', 'A2', [0, 0.62, -0.3], [0.38, 0.08, 0.08], 0.03); rb('torso', 'A2', [0, 0.28, -0.33], [0.3, 0.1, 0.06], 0.03);
  both(() => {
    cy('torso', 'G', [0.11, 0.44, -0.33], [0.043, 0.043, 0.3]); cy('torso', 'D', [0.11, 0.61, -0.33], [0.055, 0.055, 0.05]); cy('torso', 'D', [0.11, 0.27, -0.33], [0.055, 0.055, 0.05]);
    cy('torso', 'A2', [0.11, 0.65, -0.33], [0.05, 0.035, 0.03], [0, 0, 0], { min: 1 }); rb('torso', 'A', [0.2, 0.44, -0.3], [0.035, 0.22, 0.02], 0.01);
    rb('torso', 'D', [0.235, 0.44, -0.26], [0.02, 0.3, 0.12], 0.008, [0, 0, 0], { min: 1 });
  });
  for (let i = 0; i < 3; i++) ln('torso', 'A2', [0, 0.5 + i * 0.03, -0.2425], [0.26, 0.012], [0, PI, 0]);
  sp('torso', 'G', [0, 0.6, -0.34], 0.05); rb('torso', 'D', [0, 0.44, -0.335], [0.07, 0.3, 0.02], 0.006, [0, 0, 0], { min: 1 });
  ln('torso', 'D', [0, 0.36, -0.3315], [0.2, 0.005], [0, PI, 0], { min: 2 });
});
piece('pack1', () => { // antena
  rb('torso', 'D', [0, 0.44, -0.23], [0.34, 0.32, 0.16], 0.06); rb('torso', 'A2', [0, 0.3, -0.32], [0.3, 0.08, 0.06], 0.02); rb('torso', 'A', [0, 0.58, -0.32], [0.26, 0.05, 0.05], 0.02);
  cy('torso', 'D', [0.14, 0.86, -0.27], [0.016, 0.016, 0.62], [-0.12, 0, 0], { q: 0.7 }); sp('torso', 'G', [0.14, 1.17, -0.3], 0.05); cy('torso', 'D', [-0.12, 0.74, -0.27], [0.028, 0.028, 0.1], [-0.12, 0, 0], { q: 0.7 });
  cy('torso', 'A2', [-0.1, 0.5, -0.34], [0.2, 0.05, 0.03], [PI / 2 - 0.25, 0, 0], { sc: [1, 1, 1] }); cy('torso', 'G', [-0.1, 0.5, -0.31], [0.03, 0.03, 0.06], [PI / 2, 0, 0], { q: 0.8 });
  cy('torso', 'D', [-0.1, 0.5, -0.36], [0.006, 0.006, 0.07], [PI / 2, 0, 0], { q: 0.7, min: 1 });
  rb('torso', 'G', [0.08, 0.36, -0.32], [0.04, 0.04, 0.012], 0.006); ln('torso', 'G', [0, 0.44, -0.3115], [0.22, 0.01], [0, PI, 0]);
  both(() => { rb('torso', 'D', [0.19, 0.44, -0.2], [0.03, 0.26, 0.1], 0.01, [0, 0, 0], { min: 1 }); });
  cy('torso', 'D', [0.14, 0.55, -0.27], [0.026, 0.026, 0.04], [-0.12, 0, 0], { min: 1, q: 0.8 });
});
piece('pack2', () => { // propulsor
  rb('torso', 'D', [0, 0.44, -0.23], [0.42, 0.4, 0.17], 0.07); rb('torso', 'A2', [0, 0.64, -0.3], [0.3, 0.06, 0.06], 0.02);
  both(() => {
    cy('torso', 'A2', [0.12, 0.34, -0.38], [0.1, 0.15, 0.3], [PI / 2 - 0.35, 0, 0], { q: 1.2 }); cy('torso', 'G', [0.12, 0.28, -0.52], [0.075, 0.075, 0.022], [PI / 2 - 0.35, 0, 0], { q: 1.2, sc: [1, 1, 1] });
    cy('torso', 'Su', [0.12, 0.275, -0.54], [0.045, 0.045, 0.03], [PI / 2 - 0.35, 0, 0], { q: 1.2 });
    cy('torso', 'D', [0.12, 0.4, -0.31], [0.1, 0.1, 0.05], [PI / 2 - 0.35, 0, 0], { min: 1, q: 1.2 });
    rb('torso', 'A', [0.27, 0.46, -0.3], [0.02, 0.16, 0.14], 0.006, [0, 0, 0.35]); rb('torso', 'A', [0.2, 0.24, -0.3], [0.02, 0.1, 0.16], 0.006, [0, 0, 0.5]);
    ln('torso', 'G', [0.12, 0.36, -0.4], [0.012, 0.18], [PI / 2 - 0.35, 0, 0], { min: 2 });
  });
  rb('torso', 'G', [0, 0.5, -0.32], [0.06, 0.03, 0.02], 0.008); rb('torso', 'D', [0, 0.4, -0.325], [0.1, 0.22, 0.03], 0.01, [0, 0, 0], { min: 1 });
  ln('torso', 'G', [0, 0.36, -0.342], [0.04, 0.14], [0, PI, 0], { min: 2 });
});


/* =====================================================================================
   CASCOS 0..4: cúpula redondeada de superelipsoide, visor curvo envolvente, mandíbula y orejeras
   ===================================================================================== */
const HS = [0, -0.06, 0];
const DM = { Rx: 0.135, Ry: 0.145, Rz: 0.16, zc: -0.01 };
const drad = (y, out = 0) => { const f = Math.sqrt(Math.max(0.03, 1 - (y / DM.Ry) ** 2)); return [DM.Rx * f + out, DM.Rz * f + out]; };
/** Banda curva que envuelve la cúpula: band(slot, y, alto, ángulo, resalte, grosor, rotX) */
const band = (slot, y, h, wa, out = 0.008, th = 0.02, rx = 0, o = {}, ex = {}) => { const [a, b] = drad(y, out); sh('head', slot, [0, y, DM.zc], { rx: a, rz: b, h, th, a0: -wa, a1: wa, seg: 10, rows: 1, ...ex }, [rx, 0, 0], o); };
const visorC = (y, h, wa, rx = 0) => { const hv = h * 1.35, yv = y - h * 0.12; band('D', yv, hv + 0.018, wa + 0.1, 0.004, 0.012, rx, {}, { r0: 0.94, r1: 0.9, bulge: 0.09, rows: 3, seg: 12 }); band('Vz', yv, hv, wa, 0.014, 0.02, rx, {}, { r0: 0.94, r1: 0.9, bulge: 0.09, rows: 3, seg: 12 }); };
const dome = (sx = 0.27, sy = 0.29, sz = 0.32) => { DM.Rx = sx / 2; DM.Ry = sy / 2; DM.Rz = sz / 2; sf('head', 'A', [0, 0, DM.zc], [sx, sy, sz], [0, 0, 0], { n1: 0.92, n2: 0.88, v0: -0.8, q: 1.12 }); };
const jaw = (w = 0.2, o = {}) => { sf('head', 'D', [0, -0.085, 0.05], [w, 0.12, 0.2], [0.1, 0, 0], { n1: 0.9, min: 0 }); sf('head', 'A2', [0, -0.12, 0.105], [w * 0.7, 0.07, 0.11], [0.3, 0, 0], { min: 1, n1: 0.9 }); };
const ears = (r = 0.045, z = -0.03) => both(() => { cy('head', 'D', [0.14, -0.005, z], [r, r, 0.05], [0, 0, PI / 2], { q: 1 }); cy('head', 'G', [0.168, -0.005, z], [r * 0.55, r * 0.55, 0.01], [0, 0, PI / 2], { q: 0.9, min: 1 }); });
const nape = () => { rb('head', 'D', [0, -0.03, -0.165], [0.13, 0.12, 0.05], 0.02, [0, 0, 0], { min: 1 }); ln('head', 'G', [0, 0.0, -0.1915], [0.09, 0.01], [0, PI, 0], { min: 1 }); };
const neckRing = () => { cy('head', 'D', [0, -0.135, 0], [0.083, 0.093, 0.05], [0, 0, 0], { min: 0 }); };
const antenna = (x, h) => { cy('head', 'D', [x, 0.12 + h / 2 - 0.02, -0.09], [0.006, 0.006, h], [-0.3, 0, 0], { q: 0.7 }); sf('head', 'G', [x, 0.12 + h - 0.02, -0.09 - h * 0.3], [0.032, 0.032, 0.032], [0, 0, 0], { min: 0 }); };
piece('helmet0', () => shift(HS, () => { // Halcón: visor envolvente ancho, aletas y antena
  dome(0.27, 0.29, 0.32); visorC(0.03, 0.075, 1.15);
  rb('head', 'A2', [0, 0.128, -0.04], [0.04, 0.04, 0.24], 0.016, [0.1, 0, 0], { min: 1 }); rb('head', 'G', [0, 0.15, -0.04], [0.012, 0.008, 0.18], 0.003, [0.1, 0, 0], { min: 2 });
  jaw(0.21); ears(); nape();
  both(() => { rb('head', 'A2', [0.13, -0.07, 0.07], [0.05, 0.11, 0.1], 0.02, [0, 0.4, 0]); ln('head', 'G', [0.1405, 0.1, 0.0], [0.15, 0.01], [0, PI / 2, 0], { min: 2 }); });
  antenna(0.12, 0.26); neckRing();
}));
piece('helmet1', () => shift(HS, () => { // Bastión: visor en T, mandíbula pesada, cresta y orejeras con rejillas
  dome(0.29, 0.28, 0.33); visorC(0.045, 0.055, 1.05); rb('head', 'Vz', [0, -0.015, 0.158], [0.055, 0.12, 0.03], 0.012, [-0.1, 0, 0], { min: 0 }); band('A2', 0.1, 0.05, 1.2, 0.012, 0.024, 0, { min: 1 });
  sh('head', 'A2', [0, 0.1, -0.01], { rx: 0.025, rz: 0.15, h: 0.27, th: 0.02, a0: PI - 1.4, a1: PI + 1.4, seg: 6, rows: 1 }, [PI / 2, 0, 0]); // cresta curva
  rb('head', 'G', [0, 0.187, -0.01], [0.012, 0.012, 0.22], 0.003, [0, 0, 0], { min: 2 });
  jaw(0.25); sf('head', 'D', [0, -0.14, 0.12], [0.16, 0.06, 0.1], [0.3, 0, 0], { min: 1 }); ears(0.05);
  both(() => { for (let i = 0; i < 3; i++) ln('head', 'D', [0.174, -0.04 + i * 0.022, -0.03], [0.07, 0.005], [0, PI / 2, 0], { min: 2 }); });
  nape(); cy('head', 'D', [-0.16, 0.12, -0.05], [0.006, 0.006, 0.14], [0, 0, -0.1], { q: 0.7 }); sf('head', 'G', [-0.17, 0.19, -0.05], [0.03, 0.03, 0.03]);
  neckRing();
}));
piece('helmet2', () => shift(HS, () => { // Espectro: visor en V, cuchillas y sensor
  dome(0.26, 0.29, 0.36); both(() => { band('D', 0.035, 0.07, 0.8, 0.006, 0.012, 0, { min: 0 }); }); // marco único
  both(() => { const [a, b] = drad(0.035, 0.013); sh('head', 'Vz', [0, 0.035, DM.zc], { rx: a, rz: b, h: 0.055, th: 0.022, a0: 0.05, a1: 1.1, seg: 6, rows: 1 }, [0, 0, 0.0]); });
  band('A2', 0.095, 0.05, 1.1, 0.012, 0.024, -0.1, { min: 1 });
  both(() => { rb('head', 'A2', [0.07, 0.16, -0.13], [0.025, 0.09, 0.22], 0.009, [-0.6, 0, 0.15]); rb('head', 'A', [0.17, 0, -0.1], [0.015, 0.1, 0.16], 0.005, [0, 0.2, 0.15], { min: 1 }); });
  jaw(0.18); sf('head', 'G', [0, 0.065, 0.172], [0.03, 0.03, 0.03], [0, 0, 0], { min: 1 }); ears(0.04, -0.02);
  cy('head', 'D', [-0.11, 0.2, -0.17], [0.005, 0.005, 0.2], [-0.7, 0, 0], { q: 0.7 }); nape(); neckRing();
}));
piece('helmet3', () => shift(HS, () => { // Centurión: cresta longitudinal, visor ancho, mentonera saliente
  dome(0.285, 0.3, 0.33); visorC(0.03, 0.065, 1.2, 0.05); band('A2', 0.085, 0.05, 1.2, 0.012, 0.024, 0.05, { min: 0 });
  sh('head', 'A2', [0, 0.13, -0.02], { rx: 0.025, rz: 0.16, h: 0.34, th: 0.026, a0: PI - 1.5, a1: PI + 1.5, seg: 8, rows: 1 }, [PI / 2, 0, 0]);
  rb('head', 'G', [0, 0.2, -0.02], [0.014, 0.012, 0.3], 0.003, [0, 0, 0], { min: 1 });
  jaw(0.22); sf('head', 'A', [0, -0.14, 0.17], [0.13, 0.06, 0.12], [0.35, 0, 0], { min: 0, n1: 0.85 }); rb('head', 'G', [0, -0.12, 0.222], [0.07, 0.012, 0.012], 0.004, [0.2, 0, 0], { min: 1 });
  ears(0.04); both(() => { sh('head', 'A2', [0.13, -0.02, 0.0], { rx: 0.06, rz: 0.1, h: 0.14, th: 0.026, a0: 0.3, a1: 2.6, seg: 5, rows: 1 }, [0, 0.2, 0.0], { min: 1 }); });
  nape(); neckRing();
}));
piece('helmet4', () => shift(HS, () => { // Vigía: cúpula redonda, visor-ranura y telémetro
  dome(0.285, 0.285, 0.325); visorC(0.03, 0.035, 1.2); band('D', 0.075, 0.014, 1.3, 0.011, 0.01, 0, { min: 1 }); band('D', -0.012, 0.014, 1.3, 0.011, 0.01, 0, { min: 1 });
  band('A2', 0.105, 0.045, 1.0, 0.012, 0.024, -0.2, { min: 1 });
  jaw(0.2); sf('head', 'G', [0, -0.12, 0.158], [0.04, 0.03, 0.03], [0, 0, 0], { min: 1 });
  cy('head', 'D', [0.12, 0.06, 0.1], [0.03, 0.03, 0.1], [PI / 2 - 0.15, 0, 0]); cy('head', 'Vz', [0.124, 0.06, 0.153], [0.0225, 0.0225, 0.014], [PI / 2 - 0.15, 0, 0], { min: 1 }); sf('head', 'G', [0.12, 0.105, 0.09], [0.025, 0.025, 0.025], [0, 0, 0], { min: 1 });
  ears(0.04); cy('head', 'D', [-0.13, 0.17, -0.06], [0.006, 0.006, 0.18], [-0.2, 0, 0], { q: 0.7 }); sf('head', 'G', [-0.135, 0.26, -0.08], [0.028, 0.028, 0.028]);
  nape(); neckRing();
}));

/* =====================================================================================
   Ensamblado, estadísticas y escritura
   ===================================================================================== */
const SLOTS = ['A', 'A2', 'D', 'Su', 'G', 'Vz', 'E'];
const MATS = [{ name: 'A', color: [0.18, 0.43, 0.84] }, { name: 'A2', color: [0.2, 0.22, 0.26] }, { name: 'D', color: [0.21, 0.24, 0.27] }, { name: 'Su', color: [0.17, 0.19, 0.22] }, { name: 'G', color: [0, 0, 0], emissive: [0.25, 0.85, 0.95] }, { name: 'Vz', color: [0.03, 0.11, 0.14], emissive: [0.2, 0.6, 0.7] }, { name: 'E', color: [0, 0, 0], emissive: [0.25, 0.85, 0.95] }];
const meshes = [...bufs.entries()].filter(([, b]) => b.idx.length).map(([k, buf]) => { const [pc, slot, lod] = k.split('|'); return { name: k, slot, buf, pc, lod: +lod }; })
  .sort((a, b) => a.pc.localeCompare(b.pc) || a.lod - b.lod || SLOTS.indexOf(a.slot) - SLOTS.indexOf(b.slot));
const tri = (pc, lod) => meshes.filter((m) => m.pc === pc && m.lod === lod).reduce((s, m) => s + m.buf.tris, 0);
const fam = (re) => [...new Set(meshes.filter((m) => re.test(m.pc)).map((m) => m.pc))];
const fams = { helmet: fam(/^helmet/), chest: fam(/^chest/), shoulderR: fam(/^shoulderR/), shoulderL: fam(/^shoulderL/), knee: fam(/^knee/), pack: fam(/^pack/) };
const stats = { triangulos: {}, peorCombinacion: {}, porPieza: {}, vertices: 0 };
for (let lod = 0; lod < 3; lod++) {
  const q = ['bajo', 'medio', 'alto'][lod], base = tri('base', lod);
  const def = base + ['helmet0', 'chest0', 'shoulderR0', 'shoulderL0', 'knee0', 'pack0'].reduce((s, p) => s + tri(p, lod), 0);
  const worst = base + Object.values(fams).reduce((s, l) => s + Math.max(...l.map((p) => tri(p, lod))), 0);
  stats.triangulos[q] = def; stats.peorCombinacion[q] = worst;
  for (const m of meshes) if (m.lod === lod) (stats.porPieza[m.pc] = stats.porPieza[m.pc] || [0, 0, 0])[lod] += m.buf.tris;
}
stats.vertices = meshes.reduce((s, m) => s + m.buf.pos.length, 0);
const glb = writeGlb({ joints: JOINTS.map(([name, p, t]) => ({ name, parent: p ? JI[p] : -1, t })), meshes, materials: MATS, extras: { slots: SLOTS, lods: 3 } });
mkdirSync(path.dirname(OUT), { recursive: true }); writeFileSync(OUT, glb);
stats.glbBytes = glb.length; stats.glbMB = +(glb.length / 1048576).toFixed(3);
stats.presupuesto = { bajo: 3500, medio: 7500, alto: 14000 };
writeFileSync(path.join(here, 'stats.json'), JSON.stringify(stats, null, 2) + '\n');
console.log('triángulos (por defecto):', stats.triangulos, '\npeor combinación:', stats.peorCombinacion, '\nvértices:', stats.vertices, ' glb:', stats.glbMB, 'MB');
