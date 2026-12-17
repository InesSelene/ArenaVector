// Fundición Ígnea: fundición industrial de noche. Canales de lava (letales), pasarela alta, crisoles y dos pasarelas de mando.
import { B } from '../../engine/babylon.js';
import { mat } from '../../engine/Geometry.js';
import { dressMap } from './dress.js';
import { makeKit, makeSky, rng } from './kit.js';

const MB = B.MeshBuilder;
export const id = 'foundry', name = 'Fundición Ígnea', size = [80, 60];
export const desc = 'Fundición de noche: canales de lava mortales, pasarela alta sobre el crisol central y dos torres de mando.';
export const ENV = { fog: [0.2, 0.1, 0.075], density: 0.0075, clear: [0.09, 0.05, 0.04], hemi: { i: 0.85, d: '#ffb48a', g: [0.36, 0.17, 0.1] }, sun: { dir: [-0.4, -1, -0.5], i: 0.95, d: '#b4c2ff' }, fall: [0, 1, 19], killY: -2.3, showcase: [0, 4.5, 0], shot: [-24, 0, -11, 1.25, 0.08] };

export const SPAWNS = [[-36, 0, -8], [-36, 0, 8], [36, 0, -8], [36, 0, 8], [-34, 0, -22], [-34, 0, 22], [34, 0, -22], [34, 0, 22], [0, 0, -19], [0, 0, 19], [-22, 0, 0], [22, 0, 0]];
export const PICKS = [
  { w: 'launcher', p: [0, 4.5, 0] },
  { w: 'rail', p: [0, 3.4, 27] }, { w: 'rail', p: [0, 3.4, -27] },
  { w: 'shotgun', p: [6.5, 0, 6.5] }, { w: 'shotgun', p: [-6.5, 0, -6.5] },
  { w: 'smg', p: [-30, 0, 6] }, { w: 'smg', p: [30, 0, -6] },
  { w: 'carbine', p: [-20, 0, -20] }, { w: 'carbine', p: [20, 0, 20] },
  { w: 'arc', p: [-12.5, 0, 0] }, { w: 'arc', p: [12.5, 0, 0] },
  { w: 'rifle', p: [-33, 0, 14] }, { w: 'rifle', p: [33, 0, -14] },
  { w: 'pistol', p: [-20, 0, 22] }, { w: 'pistol', p: [20, 0, -22] },
];
export const PADS = [];
export const WAYPOINTS = [[-30, -22], [30, 22], [-30, 22], [30, -22], [0, -19], [0, 19], [-22, 0], [22, 0]];
export const PREVIEW = {
  shape: 'rect', bg: '#2a1712',
  items: [['r', -40, -30, 80, 60, '#4b3a34'], ['r', -15, -16, 5, 32, '#ff6a1a'], ['r', 10, -16, 5, 32, '#ff6a1a'], ['r', -4, -2, 8, 4, '#4b3a34'], ['r', -14, -2, 30, 4, '#8a8a8a'], ['c', 0, 0, 4.5, '#d8501a'],
    ['c', -27, -15, 3, '#d8501a'], ['c', -27, 15, 3, '#d8501a'], ['c', 27, -15, 3, '#d8501a'], ['c', 27, 15, 3, '#d8501a'], ['r', -26, -1.6, 52, 3.2, '#c9c9c9'], ['r', -7, 24.5, 14, 5.5, '#b9b9b9'], ['r', -7, -30, 14, 5.5, '#b9b9b9']],
};

/** Nodos a mano: rejilla de suelo (los que caen en lava o dentro de un bloque se descartan) + pasarela, rampas y torres. */
export function navNodes() {
  const N = [];
  for (const x of [-38, -31, -24, -18, -6, 0, 6, 18, 24, 31, 38]) for (const z of [-28, -22, -15, -8, 0, 8, 15, 22, 28]) if (x || z) N.push([x, 0, z]);
  for (const x of [-12.5, 12.5]) for (const z of [-28, -22, -18, 0, 18, 22, 28]) N.push([x, 0, z]);
  for (const x of [-14, -11, 11, 14]) N.push([x, 0, 0]);
  // pasarela alta y rampas (y de la rampa = (x+37)/11*4.5)
  for (let x = -24; x <= 24; x += 4) N.push([x, 4.5, 0]);
  for (const s of [-1, 1]) {
    for (const x of [35, 32, 29, 27]) N.push([s * x, ((37 - x) / 11) * 4.5, 0]);
    // torres de mando (rampas desde ±17 hasta ±7, z = ±27)
    for (const z of [-27, 27]) {
      for (const x of [15, 12, 9]) N.push([s * x, ((17 - x) / 10) * 3.4, z]);
      N.push([s * 5, 3.4, z], [s * 5, 3.4, z - 2 * Math.sign(z)]);
    }
  }
  for (const z of [-27, 27]) N.push([0, 3.4, z], [0, 3.4, z - 2 * Math.sign(z)]);
  return N;
}

export function build(scene, renderer, TX) {
  const LOW = !renderer.q.bump, R = rng(7);
  const M = {
    floor: mat('fFloor', '#9a8a80', { tx: TX.metal, spec: 0.25, pow: 32 }),
    wall: mat('fWall', '#7d6c64', { tx: TX.wall, spec: 0.2 }),
    metal: mat('fMetal', '#9a8c84', { tx: TX.metal, spec: 0.55, pow: 64 }),
    trim: mat('fTrim', '#ffffff', { tx: TX.trim, spec: 0.2 }),
    crate: mat('fCrate', '#c08a66', { tx: TX.crate, spec: 0.12 }),
    lava: mat('fLava', '#000000', { em: '#ff6a1a', noLight: 1 }),
    hot: mat('fHot', '#000000', { em: '#ffb052', noLight: 1 }),
    glow: mat('fGlow', '#000000', { em: '#ff3d1f', noLight: 1 }),
  };
  const sky = makeSky(scene, (g, W, H) => {
    const gr = g.createLinearGradient(0, 0, 0, H);
    gr.addColorStop(0, '#07050a'); gr.addColorStop(0.28, '#1c0f18'); gr.addColorStop(0.42, '#5a2418'); gr.addColorStop(0.49, '#d2531c'); gr.addColorStop(0.505, '#2b1410'); gr.addColorStop(1, '#0c0807');
    g.fillStyle = gr; g.fillRect(0, 0, W, H);
    for (let i = 0; i < 260; i++) { g.fillStyle = `rgba(255,230,210,${Math.random() * 0.55})`; g.fillRect(Math.random() * W, Math.random() * H * 0.22 + H * 0.28, 1.5, 1.5); }
    for (let i = 0; i < 36; i++) { // nubes de humo
      const x = Math.random() * W, y = H * (0.3 + Math.random() * 0.17), rw = 70 + Math.random() * 150, rh = 12 + Math.random() * 22;
      const rg = g.createRadialGradient(x, y, 2, x, y, rw); rg.addColorStop(0, 'rgba(60,28,22,.5)'); rg.addColorStop(1, 'rgba(60,28,22,0)');
      g.save(); g.translate(x, y); g.scale(1, rh / rw); g.translate(-x, -y); g.fillStyle = rg; g.beginPath(); g.arc(x, y, rw, 0, 7); g.fill(); g.restore();
    }
    g.fillStyle = '#e9a37a'; g.beginPath(); g.arc(W * 0.7, H * 0.33, 22, 0, 7); g.fill(); g.fillStyle = 'rgba(210,83,28,.3)'; g.beginPath(); g.arc(W * 0.7, H * 0.33, 46, 0, 7); g.fill();
    g.fillStyle = '#120a09'; // chimeneas y naves lejanas
    for (let x = 0; x < W; x += 34 + ((x * 7) % 60)) { const h = 14 + ((x * 13) % 52), w = 12 + ((x * 5) % 22); g.fillRect(x, H * 0.5 - h, w, h + 6); if (h > 44) { g.fillStyle = 'rgba(255,120,40,.85)'; g.fillRect(x + w * 0.3, H * 0.5 - h - 5, w * 0.4, 5); g.fillStyle = '#120a09'; } }
    g.fillRect(0, H * 0.5, W, H * 0.06);
  }, 0.4);
  const K = makeKit(scene, renderer, LOW), { blk, deco, dbox, cyl, dcyl, ramp } = K;
  let tick = null;
  const W2 = 40, D2 = 30;
  // ---- suelo con canales de lava (x ±10..15, z ±16) ----
  const slab = (x0, x1, z0, z1) => blk((x0 + x1) / 2, -3, (z0 + z1) / 2, x1 - x0, 3, z1 - z0, 'floor');
  slab(-W2, -15, -D2, D2); slab(-10, 10, -D2, D2); slab(15, W2, -D2, D2);
  for (const [a, b] of [[-15, -10], [10, 15]]) { slab(a, b, -D2, -16); slab(a, b, 16, D2); }
  // puentes bajos sobre los canales
  for (const [a, b] of [[-15, -10], [10, 15]]) { blk((a + b) / 2, -0.4, 0, b - a, 0.4, 4, 'metal'); for (const z of [-2, 2]) blk((a + b) / 2, 0, z, b - a, 0.5, 0.15, 'trim'); }
  // superficie de lava (decorativa) y brillo de los bordes
  for (const [a, b] of [[-15, -10], [10, 15]]) {
    dbox((a + b) / 2, -0.85, 0, b - a, 0.3, 32, 'lava');
    for (const e of [a, b]) dbox(e, -0.35, 0, 0.12, 0.1, 32, 'hot');
  }
  // ---- muros y estructura exterior ----
  for (const [x, z, w, d] of [[0, -D2 - 0.5, W2 * 2 + 2, 1], [0, D2 + 0.5, W2 * 2 + 2, 1], [-W2 - 0.5, 0, 1, D2 * 2], [W2 + 0.5, 0, 1, D2 * 2]]) blk(x, -3, z, w, 14, d, 'wall');
  for (const [x, z, w, d] of [[0, -D2, W2 * 2 + 2, 1.5], [0, D2, W2 * 2 + 2, 1.5], [-W2, 0, 1.5, D2 * 2], [W2, 0, 1.5, D2 * 2]]) blk(x, 11, z, w, 0.6, d, 'trim');
  for (let x = -36; x <= 36; x += 12) for (const s of [-1, 1]) { blk(x, 0, s * 29.6, 1.6, 10, 1.2, 'metal'); dbox(x, 0.4, s * 29.0, 0.3, 6, 0.1, 'glow'); }
  for (let z = -24; z <= 24; z += 12) for (const s of [-1, 1]) { blk(s * 39.6, 0, z, 1.2, 10, 1.6, 'metal'); dbox(s * 39.0, 0.4, z, 0.1, 6, 0.3, 'glow'); }
  // grandes tuberías aéreas (decoración) y puente grúa
  for (const z of [-22, 22]) { const p = MB.CreateCylinder('p', { diameter: 1.4, height: 80, tessellation: LOW ? 8 : 12 }, scene); p.rotation.z = Math.PI / 2; p.position.set(0, 9, z); deco('metal', p); }
  for (const x of [-30, 30]) dbox(x, 8.2, 0, 1.2, 0.8, 60, 'metal');
  // ---- pasarela alta (y=4.5) sobre el crisol central y los canales ----
  blk(0, 4.1, 0, 52, 0.4, 3.2, 'metal');
  for (const x of [-26, 26]) blk(x, 0, 0, 1, 4.1, 1, 'wall');
  for (const x of [-9, 9]) blk(x, 0, 0, 0.8, 4.1, 0.8, 'wall');
  for (const z of [-1.55, 1.55]) { blk(-13, 4.5, z, 22, 0.9, 0.12, 'trim'); blk(13, 4.5, z, 22, 0.9, 0.12, 'trim'); }
  dbox(0, 4.0, 0, 52, 0.08, 0.2, 'hot');
  ramp(-31.5, 0, 11, 4.5, 3.2, 'x', 1); ramp(31.5, 0, 11, 4.5, 3.2, 'x', -1);
  // ---- torres de mando norte y sur (plataforma y=3.4, z ±24..30) ----
  for (const sz of [-1, 1]) {
    blk(0, 2.8, sz * 27, 14, 0.6, 6, 'metal');
    for (const x of [-6.4, 6.4]) blk(x, 0, sz * 24.4, 0.8, 2.8, 0.8, 'wall');
    for (const x of [-4.2, 4.2]) blk(x, 3.4, sz * 24.2, 5.4, 1.0, 0.25, 'trim');
    dbox(0, 3.45, sz * 29.8, 12, 0.1, 0.1, 'hot');
    for (const sx of [-1, 1]) { ramp(sx * 12, sz * 27, 10, 3.4, 3.6, 'x', -sx); }
  }
  // ---- crisoles (gigantes, con cubeta de metal fundido) ----
  function crucible(x, z, dia, h) {
    cyl(x, 0, z, dia, h, 'metal', LOW ? 14 : 22, dia * 1.12);
    dcyl(x, h + 0.01, z, dia * 0.92, 0.06, 'lava', LOW ? 14 : 22);
    const t = MB.CreateTorus('t', { diameter: dia * 1.12, thickness: 0.28, tessellation: LOW ? 14 : 24 }, scene); t.position.set(x, h, z); deco('hot', t);
    dbox(x, 0.3, z - dia * 0.56, dia * 0.5, h - 0.8, 0.06, 'glow');
  }
  crucible(0, 0, 8, 3.2);
  for (const [x, z] of [[-27, -15], [-27, 15], [27, -15], [27, 15]]) crucible(x, z, 5.4, 4.4);
  // ---- cobertura: contenedores, tuberías, bloques ----
  const pipe = (x, z, len, ry) => { const p = MB.CreateCylinder('lv', { diameter: 1.2, height: len, tessellation: LOW ? 8 : 12 }, scene); p.rotation.z = Math.PI / 2; p.rotation.y = ry; p.position.set(x, 0.6, z); K.add('metal', p); };
  for (const s of [-1, 1]) {
    for (const [x, z, ry] of [[-34, -14, 0.3], [-24, 8, -0.4], [-33, 25, 0.1], [-19, -8, 0.5]]) { blk(s * x, 0, z * s, 1.6, 1.6, 1.6, 'crate', ry); }
    blk(s * 32, 0, -s * 3.5, 3.6, 1.3, 0.9, 'wall', 0.2);
    pipe(s * 22, -s * 18, 6, 0.4); pipe(s * 36, s * 17, 5, -0.3);
    blk(s * 7, 0, s * 12, 3, 1.2, 1, 'wall', 0.6); blk(-s * 7, 0, s * 15, 1.6, 1.6, 1.6, 'crate'); blk(-s * 7, 1.6, s * 15, 1.6, 1.6, 1.6, 'crate', 0.4);
    blk(s * 3, 0, -s * 21, 4, 1.1, 0.8, 'wall', -0.3); blk(s * 17, 0, s * 26, 2.6, 1.4, 1.2, 'wall', 0.3);
  }
  // ---- escupitajos de ascuas (decoración) ----
  for (let i = 0; i < 18; i++) { const x = (R() < 0.5 ? -1 : 1) * (10 + R() * 5), z = (R() - 0.5) * 30; dbox(x, -0.9, z, 0.5 + R(), 0.2, 0.5 + R(), 'hot'); }
  K.finish(M);
  // la lava respira
  tick = () => { const k = 0.82 + Math.sin(performance.now() / 500) * 0.12; M.lava.emissiveColor.set(1 * k, 0.42 * k, 0.1 * k); };
  dressMap(scene, renderer, { shape: 'rect', hw: 40, hd: 30, h: 11, accent: '#ff7a2a', tag: 'FND-3', seed: 5, step: 12, x0: -30, z0: -18, segLen: 10.2, skip: (x, z) => (Math.abs(z) > 25 && Math.abs(x) < 19) || (Math.abs(x) > 35 && Math.abs(z) < 4), floor: [[-40, -15, -30, 30], [-10, 10, -30, 30], [15, 40, -30, 30]], arrows: [[-25, -15], [25, 15], [-25, 15], [25, -15]] });
  return { M, tick, sky };
}
