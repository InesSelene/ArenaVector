// Jardín Orbital: invernadero en órbita. Planta baja con jardineras hidropónicas y galería perimetral elevada,
// unidas por rampas y plataformas de salto. Techo de cristal con el planeta a la vista. Compacto, para combate cercano.
import { B } from '../../engine/babylon.js';
import { mat } from '../../engine/Geometry.js';
import { dressMap } from './dress.js';
import { makeKit, makeSky, rng } from './kit.js';

const MB = B.MeshBuilder;
export const id = 'garden', name = 'Jardín Orbital', size = [64, 64];
export const desc = 'Invernadero en órbita: jardineras como cobertura, galería alta y plataformas de salto. Combate cercano.';
export const ENV = { fog: [0.74, 0.88, 0.8], density: 0.0042, clear: [0.55, 0.78, 0.7], hemi: { i: 0.82, d: '#f4fff0', g: [0.42, 0.52, 0.42] }, sun: { dir: [-0.3, -1, -0.5], i: 1.05, d: '#fff6e0' }, fall: [0, 1, 0], showcase: [0, 0.2, 0], shot: [-22, 0, -22, 0.7854, 0.12] };

const GH = 4.4; // altura de la galería
/** Velocidad de lanzamiento (plataforma de salto) para ir de (ax,az) a (bx,bz) sobre una cota GH, con ápice `up` m por encima del destino. */
function padVel(ax, az, bx, bz, up = 1.6, g = 19) {
  const vy = Math.sqrt(2 * g * (GH + up)), t = vy / g + Math.sqrt((2 * up) / g);
  return [+((bx - ax) / t).toFixed(2), +vy.toFixed(2), +((bz - az) / t).toFixed(2)];
}
const PAD_AT = 19.5, LAND = 28.5;
export const PADS = [[1, 1], [1, -1], [-1, 1], [-1, -1]].map(([sx, sz]) => ({ p: [sx * PAD_AT, 0, sz * PAD_AT], v: padVel(sx * PAD_AT, sz * PAD_AT, sx * LAND, sz * LAND), to: [sx * LAND, GH, sz * LAND] }));
export const LINKS = [[[26, GH, 0], [23, 0, 0]], [[-26, GH, 0], [-23, 0, 0]], [[26, GH, 12], [23, 0, 12]], [[-26, GH, -12], [-23, 0, -12]]];
export const SPAWNS = [[-23, 0, -10], [-23, 0, 10], [23, 0, -10], [23, 0, 10], [-10, 0, -23], [10, 0, -23], [-10, 0, 23], [10, 0, 23], [0, 0, 10], [0, 0, -10], [-18, 0, 0], [18, 0, 0], [-29, GH, 12], [29, GH, -12]];
export const PICKS = [
  { w: 'launcher', p: [0, GH, 29] },
  { w: 'rail', p: [28.5, GH, 28.5] }, { w: 'rail', p: [-28.5, GH, -28.5] },
  { w: 'shotgun', p: [7.5, 0, -5] }, { w: 'shotgun', p: [-7.5, 0, 5] },
  { w: 'smg', p: [-18, 0, 14] }, { w: 'smg', p: [18, 0, -14] },
  { w: 'carbine', p: [22, 0, 18] }, { w: 'carbine', p: [-22, 0, -18] },
  { w: 'arc', p: [0, GH, -29] }, { w: 'arc', p: [29, GH, 0] },
  { w: 'rifle', p: [-14, 0, -14] }, { w: 'rifle', p: [14, 0, 14] },
  { w: 'pistol', p: [-5, 0, -14] }, { w: 'pistol', p: [5, 0, 14] },
];
export const WAYPOINTS = [[0, 0], [14, 14], [-14, -14], [14, -14], [-14, 14]];
export const PREVIEW = {
  shape: 'rect', bg: '#173326',
  items: [['r', -32, -32, 64, 64, '#6f9a7c'], ['r', -25, -25, 50, 50, '#d9e6d4'], ['c', 0, 0, 5.5, '#4aa6c8'], ['r', -20, 8, 12, 1.8, '#3f9d4a'], ['r', 8, 8, 12, 1.8, '#3f9d4a'], ['r', -20, -9.8, 12, 1.8, '#3f9d4a'], ['r', 8, -9.8, 12, 1.8, '#3f9d4a'],
    ['r', -8, 13, 1.8, 8, '#3f9d4a'], ['r', 6.2, 13, 1.8, 8, '#3f9d4a'], ['r', -8, -21, 1.8, 8, '#3f9d4a'], ['r', 6.2, -21, 1.8, 8, '#3f9d4a'], ['r', -2, 14.6, 4, 10.4, '#f0f0f0'], ['r', -2, -25, 4, 10.4, '#f0f0f0']],
};

export function navNodes() {
  const N = [];
  for (const x of [-23, -18, -12, -6, 0, 6, 12, 18, 23]) for (const z of [-23, -18, -12, -6, 0, 6, 12, 18, 23]) N.push([x, 0, z]);
  // galería (línea central y borde interior) y esquinas
  for (const v of [-28.5, -22.8, -17, -11.4, -5.7, 0, 5.7, 11.4, 17, 22.8, 28.5]) {
    N.push([v, GH, 28.5], [v, GH, -28.5], [28.5, GH, v], [-28.5, GH, v]);
    if (Math.abs(v) < 25) N.push([v, GH, 26.2], [v, GH, -26.2], [26.2, GH, v], [-26.2, GH, v]);
  }
  N.push([26, GH, 0], [-26, GH, 0], [26, GH, 12], [-26, GH, -12]);
  // rampas norte (sube hacia +z) y sur: y = (|z| - 14.8)/10.2 * GH
  for (const s of [-1, 1]) for (const z of [16, 18.5, 21, 23.5]) N.push([0, ((z - 14.8) / 10.2) * GH, s * z]);
  return N;
}

export function build(scene, renderer, TX) {
  const LOW = !renderer.q.bump, R = rng(5);
  const M = {
    floor: mat('jFloor', '#dfe8d8', { tx: TX.floor, spec: 0.3, pow: 64 }),
    wall: mat('jWall', '#eef4ee', { tx: TX.wall, spec: 0.3, em: '#566456' }),
    metal: mat('jMetal', '#e9f0ea', { tx: TX.metal, spec: 0.5, pow: 64, em: '#5c685e' }),
    trim: mat('jTrim', '#8fe0a0', { tx: TX.trim, spec: 0.2 }),
    planter: mat('jPlanter', '#cfd9d1', { tx: TX.crate, spec: 0.2 }),
    soil: mat('jSoil', '#5a4030', { spec: 0.05 }),
    leaf: mat('jLeaf', '#3f9d4a', { spec: 0.12, em: '#0c2a10' }),
    leaf2: mat('jLeaf2', '#7acb4f', { spec: 0.12, em: '#1a3a0c' }),
    bark: mat('jBark', '#7a5a3c', { spec: 0.1 }),
    water: mat('jWater', '#2a8fb8', { spec: 0.9, pow: 110, em: '#0f4a66' }),
    rib: mat('jRib', '#f3f8f3', { spec: 0.5 }),
    glass: mat('jGlass', '#bfe8d8', { alpha: 0.1, noLight: 1, em: '#a8e0c8' }),
    glow: mat('jGlow', '#000000', { em: '#9dffb0', noLight: 1 }),
    lamp: mat('jLamp', '#000000', { em: '#fff2c4', noLight: 1 }),
  };
  M.glass.backFaceCulling = false; M.glass.fogEnabled = false;
  const sky = makeSky(scene, (g, W, H) => {
    const gr = g.createLinearGradient(0, 0, 0, H);
    gr.addColorStop(0, '#02050d'); gr.addColorStop(0.3, '#07142a'); gr.addColorStop(0.46, '#12304f'); gr.addColorStop(0.5, '#274e66'); gr.addColorStop(0.51, '#0b1a24'); gr.addColorStop(1, '#05090f');
    g.fillStyle = gr; g.fillRect(0, 0, W, H);
    for (let i = 0; i < 520; i++) { g.fillStyle = `rgba(255,255,255,${Math.random() * 0.9})`; g.fillRect(Math.random() * W, H * 0.3 + Math.random() * H * 0.7 * 0.6, 1.4, 1.4); }
    // planeta enorme (azul y blanco) con atmósfera
    const px = W * 0.36, py = H * 0.2, pr = 150;
    const at = g.createRadialGradient(px, py, pr * 0.95, px, py, pr * 1.18); at.addColorStop(0, 'rgba(120,200,255,.55)'); at.addColorStop(1, 'rgba(120,200,255,0)');
    g.fillStyle = at; g.beginPath(); g.arc(px, py, pr * 1.18, 0, 7); g.fill();
    const pg = g.createRadialGradient(px - 55, py - 55, 10, px, py, pr); pg.addColorStop(0, '#9fd4ff'); pg.addColorStop(0.6, '#2a74c0'); pg.addColorStop(1, '#0a2850');
    g.save(); g.beginPath(); g.arc(px, py, pr, 0, 7); g.fillStyle = pg; g.fill(); g.clip();
    for (let i = 0; i < 40; i++) { g.fillStyle = `rgba(255,255,255,${0.1 + Math.random() * 0.3})`; g.beginPath(); g.ellipse(px + (Math.random() - 0.5) * pr * 2, py + (Math.random() - 0.5) * pr * 2, 20 + Math.random() * 60, 4 + Math.random() * 10, Math.random() - 0.5, 0, 7); g.fill(); }
    g.fillStyle = 'rgba(70,150,80,.5)'; for (let i = 0; i < 6; i++) { g.beginPath(); g.ellipse(px + (Math.random() - 0.5) * pr, py + (Math.random() - 0.5) * pr, 18 + Math.random() * 30, 10 + Math.random() * 18, Math.random() * 3, 0, 7); g.fill(); }
    g.fillStyle = 'rgba(0,10,30,.45)'; g.beginPath(); g.arc(px + pr * 0.55, py + pr * 0.3, pr * 1.05, 0, 7); g.fill(); g.restore();
    g.fillStyle = '#fff6d8'; g.beginPath(); g.arc(W * 0.82, H * 0.14, 11, 0, 7); g.fill(); g.fillStyle = 'rgba(255,240,200,.18)'; g.beginPath(); g.arc(W * 0.82, H * 0.14, 38, 0, 7); g.fill();
    g.fillStyle = '#0b1a24'; g.fillRect(0, H * 0.5, W, H * 0.06);
  }, 0.2);
  const K = makeKit(scene, renderer, LOW), { blk, deco, dbox, cyl, dcyl, ramp } = K;
  const HALF = 32;
  // suelo
  const fl = MB.CreateGround('floor', { width: HALF * 2, height: HALF * 2 }, scene);
  fl.material = M.floor; fl.checkCollisions = true; fl.receiveShadows = true; fl.metadata = { level: 1 }; fl.freezeWorldMatrix();
  // muros (8 m de alto) y marco de cristal por encima
  for (const [x, z, w, d] of [[0, -HALF - 0.5, HALF * 2 + 2, 1], [0, HALF + 0.5, HALF * 2 + 2, 1], [-HALF - 0.5, 0, 1, HALF * 2], [HALF + 0.5, 0, 1, HALF * 2]]) blk(x, 0, z, w, 8, d, 'wall');
  for (const [x, z, w, d] of [[0, -HALF, HALF * 2 + 2, 1.2], [0, HALF, HALF * 2 + 2, 1.2], [-HALF, 0, 1.2, HALF * 2], [HALF, 0, 1.2, HALF * 2]]) dbox(x, 8, z, w, 0.5, d, 'rib');
  for (let v = -28; v <= 28; v += 8) { for (const s of [-1, 1]) { dbox(v, 0, s * 31.4, 1.2, 8, 0.4, 'rib'); dbox(s * 31.4, 0, v, 0.4, 8, 1.2, 'rib'); } }
  for (const s of [-1, 1]) { dbox(0, 5.2, s * 31.45, 62, 0.14, 0.1, 'glow'); dbox(s * 31.45, 5.2, 0, 0.1, 0.14, 62, 'glow'); }
  // techo de cristal: vigas y panel transparente (se ve el planeta)
  const roof = MB.CreateGround('roof', { width: 66, height: 66 }, scene); roof.position.y = 12.6; roof.rotation.x = Math.PI; deco('glass', roof);
  for (const v of [-20, 0, 20]) { dbox(v, 12.3, 0, 0.5, 0.5, 66, 'rib'); dbox(0, 12.3, v, 66, 0.5, 0.5, 'rib'); }
  for (const [x, z] of [[-31.6, -31.6], [31.6, -31.6], [-31.6, 31.6], [31.6, 31.6]]) dbox(x, 8, z, 0.8, 4.6, 0.8, 'rib');
  // inclinados de cristal (cerchas) entre el muro y el techo
  for (const s of [-1, 1]) { const a = MB.CreateBox('t', { width: 66, height: 0.3, depth: 0.3 }, scene); a.position.set(0, 10.3, s * 32); a.rotation.x = 0; deco('rib', a); const b = MB.CreateBox('t', { width: 0.3, height: 0.3, depth: 66 }, scene); b.position.set(s * 32, 10.3, 0); deco('rib', b); }
  // ---- galería (y = GH): cuatro tramos, columnas y parapetos con huecos ----
  blk(0, GH - 0.5, 28.5, 64, 0.5, 7, 'metal'); blk(0, GH - 0.5, -28.5, 64, 0.5, 7, 'metal');
  blk(28.5, GH - 0.5, 0, 7, 0.5, 50, 'metal'); blk(-28.5, GH - 0.5, 0, 7, 0.5, 50, 'metal');
  dbox(0, GH - 0.55, 25.1, 50, 0.1, 0.12, 'glow'); dbox(0, GH - 0.55, -25.1, 50, 0.1, 0.12, 'glow'); dbox(25.1, GH - 0.55, 0, 0.12, 0.1, 50, 'glow'); dbox(-25.1, GH - 0.55, 0, 0.12, 0.1, 50, 'glow');
  for (const v of [-20, -10, 10, 20]) for (const [x, z] of [[v, 25], [v, -25], [25, v], [-25, v]]) cyl(x, 0, z, 0.9, GH - 0.5, 'metal', LOW ? 8 : 12);
  for (const s of [-1, 1]) for (const [a, b] of [[10.5, 22], [-22, -10.5]]) {
    blk((a + b) / 2, GH, s * 25.2, b - a, 1.0, 0.25, 'trim'); blk(s * 25.2, GH, (a + b) / 2, 0.25, 1.0, b - a, 'trim');
  }
  // rampas a la galería (norte y sur, x = 0)
  ramp(0, 19.8, 10.4, GH, 4, 'z', -1); ramp(0, -19.8, 10.4, GH, 4, 'z', 1);
  // plataformas de salto
  const padM = mat('jPad', '#000000', { em: '#5cff9d', noLight: 1 });
  for (const p of PADS) {
    const d = MB.CreateCylinder('pad', { diameter: 2.4, height: 0.12, tessellation: 16 }, scene); d.position.set(p.p[0], 0.06, p.p[2]); d.material = padM; d.isPickable = false;
    const r = MB.CreateTorus('padR', { diameter: 2.8, thickness: 0.08, tessellation: 20 }, scene); r.position.set(p.p[0], 0.1, p.p[2]); r.material = padM; r.isPickable = false;
    dcyl(p.to[0], GH + 0.01, p.to[2], 2.6, 0.04, 'glow', 14);
  }
  // ---- jardineras hidropónicas (cobertura): cuerpo + tierra + follaje ----
  function planter(x, z, w, d, ry = 0, tall = 1.0) {
    blk(x, 0, z, w, tall, d, 'planter', ry);
    const c = Math.cos(ry), s = Math.sin(ry), n = Math.max(2, Math.round(Math.max(w, d) / 1.7));
    for (let i = 0; i < n; i++) {
      const t = (i + 0.5) / n - 0.5, lx = w >= d ? t * w : 0, lz = w >= d ? 0 : t * d;
      const px = x + lx * c + lz * s, pz = z - lx * s + lz * c, r = 0.5 + R() * 0.35;
      const b = MB.CreateSphere('b', { diameter: r * 2, segments: LOW ? 5 : 7 }, scene); b.scaling.y = 0.8; b.position.set(px, tall + r * 0.5, pz); deco(R() < 0.5 ? 'leaf' : 'leaf2', b);
    }
  }
  for (const sx of [-1, 1]) for (const sz of [-1, 1]) {
    planter(sx * 14, sz * 9, 12, 1.6);
    planter(sx * 7, sz * 17, 1.6, 7);
    planter(sx * 22, sz * 4.5, 1.6, 5, 0, 1.2);
  }
  // estanque central con el gran árbol
  cyl(0, 0, 0, 11, 1.0, 'planter', LOW ? 18 : 28); dcyl(0, 1.0, 0, 9.6, 0.06, 'water', LOW ? 18 : 28);
  cyl(0, 0, 0, 2.4, 11, 'bark', LOW ? 10 : 14, 1.6);
  for (const [dx, dy, dz, r] of [[0, 11, 0, 4.2], [3, 10, 1.5, 3], [-3, 10.4, -1, 3.2], [0.5, 9.4, -3.2, 2.8], [-1, 9.8, 3.4, 3]]) { const c = MB.CreateSphere('c', { diameter: r * 2, segments: LOW ? 6 : 8 }, scene); c.position.set(dx, dy, dz); deco(R() < 0.5 ? 'leaf' : 'leaf2', c); }
  // columnas-enrejado y bancos
  for (const [x, z] of [[-11, 0], [11, 0], [0, 11.5], [0, -11.5]]) { cyl(x, 0, z, 0.9, 5, 'planter', LOW ? 8 : 12); const c = MB.CreateSphere('c', { diameter: 2.2, segments: 6 }, scene); c.position.set(x, 5.2, z); deco('leaf2', c); }
  for (const [x, z, ry] of [[-23, 20, 0.3], [23, -20, 0.3], [-4, 23, 0], [4, -23, 0], [-23, -15, 1.57], [23, 15, 1.57]]) { blk(x, 0, z, 3, 0.9, 0.9, 'metal', ry); }
  // luces colgantes
  for (const [x, z] of [[-14, -14], [14, -14], [-14, 14], [14, 14], [0, 0]]) { const l = MB.CreateSphere('lp', { diameter: 0.7, segments: 6 }, scene); l.position.set(x, 9.5, z); deco('lamp', l); dbox(x, 9.6, z, 0.06, 2.7, 0.06, 'rib'); }
  K.finish(M);
  dressMap(scene, renderer, { shape: 'rect', hw: 31.2, hd: 31.2, h: 8, accent: '#9dffb0', tag: 'JRD-5', seed: 7, step: 8, x0: -24, z0: -24, segLen: 6.6, upper: false, strip: false, skip: (x, z) => Math.abs(x) < 3 || Math.abs(z) < 3, floor: [[-32, 32, -32, 32]], arrows: [[-16, 0.1], [16, 0.1]] });
  return { M, sky, tick: null, floor: fl };
}
