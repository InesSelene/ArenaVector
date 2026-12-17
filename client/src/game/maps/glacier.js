// Domo Glaciar: estación de investigación bajo una cúpula de hielo. Lago helado central con cobertura baja, pasillo anular,
// cuatro plataformas de observación elevadas y largas líneas de tiro para el cañón de riel.
import { B } from '../../engine/babylon.js';
import { mat } from '../../engine/Geometry.js';
import { dressMap } from './dress.js';
import { makeKit, makeSky, rng } from './kit.js';

const MB = B.MeshBuilder, V3 = B.Vector3;
export const id = 'glacier', name = 'Domo Glaciar', size = [92, 92];
export const desc = 'Cúpula de hielo: lago helado con bloques bajos, pasillo anular, plataformas altas y largas líneas de tiro.';
export const ENV = { fog: [0.66, 0.78, 0.88], density: 0.0038, clear: [0.55, 0.7, 0.84], hemi: { i: 0.8, d: '#eaf4ff', g: [0.46, 0.54, 0.64] }, sun: { dir: [-0.4, -1, -0.45], i: 1.0, d: '#fff2dc' }, fall: [0, 1, 0], showcase: [0, 0.2, 0], shot: [0, 0, -38, 0, 0.1] };

const polar = (r, deg, y = 0) => [+(r * Math.cos((deg * Math.PI) / 180)).toFixed(2), y, +(r * Math.sin((deg * Math.PI) / 180)).toFixed(2)];
export const SPAWNS = Array.from({ length: 12 }, (_, k) => polar(39, k * 30 + 15));
export const PICKS = [
  { w: 'launcher', p: [0, 0, 0] },
  { w: 'rail', p: [15, 3.4, 15] }, { w: 'rail', p: [-15, 3.4, -15] },
  { w: 'arc', p: [15, 3.4, -15] }, { w: 'arc', p: [-15, 3.4, 15] },
  { w: 'shotgun', p: polar(37, 0) }, { w: 'shotgun', p: polar(37, 180) },
  { w: 'smg', p: polar(36, 90) }, { w: 'smg', p: polar(36, 270) },
  { w: 'carbine', p: polar(24, 0) }, { w: 'carbine', p: polar(24, 180) },
  { w: 'rifle', p: polar(24, 90) }, { w: 'rifle', p: polar(24, 270) },
  { w: 'pistol', p: polar(34, 60) }, { w: 'pistol', p: polar(34, 240) },
];
export const PADS = [];
export const WAYPOINTS = [[0, 0], [24, 0], [-24, 0], [0, 24], [0, -24]];
export const PREVIEW = {
  shape: 'round', bg: '#1e3550',
  items: [['c', 0, 0, 45, '#c6dcec'], ['c', 0, 0, 31, '#9bb8cc'], ['c', 0, 0, 29.4, '#c6dcec'], ['c', 0, 0, 16, '#7fb8e0'],
    ['r', 10.5, 10.5, 9, 9, '#ffffff'], ['r', -19.5, 10.5, 9, 9, '#ffffff'], ['r', 10.5, -19.5, 9, 9, '#ffffff'], ['r', -19.5, -19.5, 9, 9, '#ffffff']],
};

export function navNodes() {
  const N = [];
  for (const [r, n, off] of [[5, 6, 0], [10, 8, 20], [14, 10, 0], [20, 16, 10], [25, 16, 0], [27, 12, 0]]) for (let k = 0; k < n; k++) N.push(polar(r, off + (k * 360) / n));
  for (let k = 0; k < 12; k++) N.push(polar(30, k * 30)); // pasos del muro interior
  for (const r of [33.5, 37, 41]) for (let k = 0; k < 24; k++) N.push(polar(r, k * 15 + (r === 37 ? 7.5 : 0)));
  N.push([0, 0, 0]);
  for (const v of [9, 12, 15]) N.push([0, 0, v], [0, 0, -v], [v, 0, 0], [-v, 0, 0]);
  // plataformas de observación (centro ±15): rampa por el lado del lago, y = (x - 0.5)/10 * 3.4
  for (const sx of [-1, 1]) for (const sz of [-1, 1]) {
    for (const x of [3, 6, 9]) N.push([sx * x, ((x - 0.5) / 10) * 3.4, sz * 15]);
    for (const [dx, dz] of [[0, 0], [-2.8, 0], [2.8, 0], [0, -2.8], [0, 2.8]]) N.push([sx * 15 + dx, 3.4, sz * 15 + dz]);
    N.push([sx * 11.5, 3.4, sz * 15]);
  }
  return N;
}

export function build(scene, renderer, TX) {
  const LOW = !renderer.q.bump, R = rng(11), TS = LOW ? 8 : 12;
  const M = {
    wall: mat('gWall', '#dce9f4', { tx: TX.wall, spec: 0.3, em: '#2a3a4a' }),
    ring: mat('gRing', '#9ec2dc', { tx: TX.wall, spec: 0.4, em: '#1c3040' }),
    metal: mat('gMetal', '#e4edf3', { tx: TX.metal, spec: 0.55, pow: 64, em: '#4a5a66' }),
    trim: mat('gTrim', '#8fd3f4', { tx: TX.trim, spec: 0.2 }),
    crate: mat('gCrate', '#a9bfd2', { tx: TX.crate, spec: 0.15 }),
    ice: mat('gIce', '#b8e2f6', { spec: 0.8, pow: 110, em: '#123a52' }),
    snow: mat('gSnow', '#f2f8ff', { spec: 0.08, em: '#2c3946' }),
    lake: mat('gLake', '#3f86b8', { spec: 0.9, pow: 140, em: '#0e3350' }),
    rib: mat('gRib', '#e9f2f8', { spec: 0.5 }),
    glass: mat('gGlass', '#c4e4ff', { alpha: 0.1, noLight: 1, em: '#9fd0f5' }),
    glow: mat('gGlow', '#000000', { em: '#7ee8ff', noLight: 1 }),
  };
  M.glass.backFaceCulling = false; M.glass.fogEnabled = false;
  const sky = makeSky(scene, (g, W, H) => {
    const gr = g.createLinearGradient(0, 0, 0, H);
    gr.addColorStop(0, '#071a33'); gr.addColorStop(0.3, '#12456a'); gr.addColorStop(0.46, '#7fb6d4'); gr.addColorStop(0.5, '#dcecf5'); gr.addColorStop(0.505, '#cfe0ea'); gr.addColorStop(1, '#a8c0d0');
    g.fillStyle = gr; g.fillRect(0, 0, W, H);
    for (let i = 0; i < 300; i++) { g.fillStyle = `rgba(255,255,255,${Math.random() * 0.8})`; g.fillRect(Math.random() * W, H * 0.3 + Math.random() * H * 0.45, 1.5, 1.5); }
    for (let b = 0; b < 3; b++) { // auroras
      const col = ['rgba(80,255,170,', 'rgba(120,180,255,', 'rgba(190,120,255,'][b], y0 = H * (0.38 + b * 0.05);
      for (let x = 0; x < W; x += 6) { const y = y0 + Math.sin(x * 0.012 + b * 2) * 26 + Math.sin(x * 0.03) * 8, h = 50 + Math.sin(x * 0.02 + b) * 22; const lg = g.createLinearGradient(0, y, 0, y + h); lg.addColorStop(0, col + '0)'); lg.addColorStop(0.5, col + '0.28)'); lg.addColorStop(1, col + '0)'); g.fillStyle = lg; g.fillRect(x, y, 7, h); }
    }
    g.fillStyle = '#f4fbff'; g.beginPath(); g.moveTo(0, H * 0.5); // cordillera nevada
    for (let x = 0; x <= W; x += 12) g.lineTo(x, H * 0.5 - Math.abs(Math.sin(x * 0.011) * Math.cos(x * 0.027)) * 46 - 8);
    g.lineTo(W, H * 0.5); g.fill();
    g.fillStyle = 'rgba(120,160,190,.35)'; g.beginPath(); g.moveTo(0, H * 0.5);
    for (let x = 0; x <= W; x += 12) g.lineTo(x, H * 0.5 - Math.abs(Math.sin(x * 0.017 + 2) * Math.cos(x * 0.021)) * 30 - 3);
    g.lineTo(W, H * 0.5); g.fill();
  }, 1.1);
  const K = makeKit(scene, renderer, LOW), { blk, deco, dbox, cyl, dcyl, ramp } = K;
  const RW = 45;
  // ---- suelo circular y lago ----
  const fl = MB.CreateCylinder('floor', { diameter: RW * 2 + 2, height: 1, tessellation: LOW ? 40 : 64 }, scene);
  fl.position.y = -0.5; fl.material = mat('gFloor', '#d6e6f1', { tx: TX.floor, spec: 0.3, pow: 64, em: '#2c4256' }); fl.checkCollisions = true; fl.receiveShadows = true; fl.metadata = { level: 1 };
  dcyl(0, 0.0, 0, 32, 0.05, 'lake', LOW ? 32 : 48);
  // ---- muro exterior (36 paneles) y muro interior con 12 pasos ----
  for (let k = 0; k < 36; k++) { const a = (k * Math.PI * 2) / 36, x = (RW + 0.2) * Math.cos(a), z = (RW + 0.2) * Math.sin(a); blk(x, -0.2, z, 8.6, 10, 1.4, 'wall', -a + Math.PI / 2); }
  for (let k = 0; k < 12; k++) { const a = ((k * 30 + 15) * Math.PI) / 180, x = 30 * Math.cos(a), z = 30 * Math.sin(a); blk(x, 0, z, 9.4, 3.4, 1.4, 'ring', -a + Math.PI / 2); dbox(x, 3.4, z, 9.4, 0.12, 1.5, 'glow', -a + Math.PI / 2); }
  // ---- cúpula de cristal con nervios ----
  const glass = MB.CreateSphere('glassDome', { diameter: 94, segments: LOW ? 16 : 28, slice: 0.5, sideOrientation: B.Mesh.DOUBLESIDE }, scene); glass.position.y = 0; deco('glass', glass);
  for (let k = 0; k < 10; k++) {
    const a = (k * Math.PI * 2) / 10, pts = [];
    for (let i = 0; i <= 12; i++) { const ph = (8 + (i / 12) * 82) * (Math.PI / 180); pts.push(new V3(46 * Math.cos(ph) * Math.cos(a), 46 * Math.sin(ph), 46 * Math.cos(ph) * Math.sin(a))); }
    deco('rib', MB.CreateTube('rb', { path: pts, radius: 0.32, tessellation: 5 }, scene));
  }
  for (const ph of [20, 38, 56, 74]) { const t = MB.CreateTorus('rg', { diameter: 92 * Math.cos((ph * Math.PI) / 180), thickness: 0.5, tessellation: LOW ? 24 : 40 }, scene); t.position.y = 46 * Math.sin((ph * Math.PI) / 180); deco('rib', t); }
  // ---- plataformas de observación (y=3.4) con rampa hacia el lago ----
  for (const sx of [-1, 1]) for (const sz of [-1, 1]) {
    const cx = sx * 15, cz = sz * 15;
    blk(cx, 2.8, cz, 9, 0.6, 9, 'metal');
    for (const [dx, dz] of [[-4, -4], [4, -4], [-4, 4], [4, 4]]) blk(cx + dx, 0, cz + dz, 0.8, 2.8, 0.8, 'wall');
    blk(cx + sx * 4.4, 3.4, cz, 0.2, 1.0, 9, 'trim'); blk(cx, 3.4, cz + sz * 4.4, 9, 1.0, 0.2, 'trim'); blk(cx, 3.4, cz - sz * 4.4, 9, 1.0, 0.2, 'trim');
    dbox(cx, 3.42, cz, 6.4, 0.04, 6.4, 'glow');
    ramp(sx * 5.5, cz, 10, 3.4, 3.6, 'x', sx);
  }
  // ---- cobertura baja en el lago ----
  for (const [x, z, w, d, h, ry] of [[7, 4, 2.6, 1, 1.2, 0.4], [-7, -4, 2.6, 1, 1.2, 0.4], [-4, 8, 1.2, 3, 1.2, 0.2], [4, -8, 1.2, 3, 1.2, 0.2], [10, -8, 2, 2, 1.4, 0.7], [-10, 8, 2, 2, 1.4, 0.7], [0, 5.5, 3.4, 0.9, 1.1, 0], [0, -5.5, 3.4, 0.9, 1.1, 0], [12, 5, 1.6, 1.6, 1.0, 0.3], [-12, -5, 1.6, 1.6, 1.0, 0.3]]) blk(x, 0, z, w, h, d, 'ice', ry);
  // ---- pilares de hielo y montículos de nieve ----
  for (const a of [15, 75, 105, 165, 195, 255, 285, 345]) { const p = polar(27, a); cyl(p[0], 0, p[2], 2.4, 9, 'ice', LOW ? 8 : 12, 1.4); }
  for (let k = 0; k < 12; k++) { const c = polar(43, k * 30 + 30); cyl(c[0], 0, c[2], 2, 7.5, 'ice', 8, 1.2); }
  const mound = (x, z, d, hf) => { const m = MB.CreateSphere('lv', { diameter: d, segments: TS }, scene); m.scaling.y = hf; m.position.set(x, 0, z); K.add('snow', m); };
  for (const [r, a, d, hf] of [[42.5, 0, 5, 0.4], [42.5, 45, 5, 0.4], [42.5, 90, 5.5, 0.38], [42.5, 135, 5, 0.4], [42.5, 180, 5, 0.4], [42.5, 225, 5, 0.4], [42.5, 270, 5.5, 0.38], [42.5, 315, 5, 0.4], [35, 30, 4.4, 0.4], [35, 120, 4.4, 0.4], [35, 210, 4.4, 0.4], [35, 300, 4.4, 0.4]]) { const p = polar(r, a); mound(p[0], p[2], d, hf); }
  // contenedores de investigación en el pasillo
  for (const a of [10, 100, 190, 280]) { const p = polar(36, a); blk(p[0], 0, p[2], 1.8, 1.6, 1.8, 'crate', R() * 3); blk(p[0] + 0.3, 1.6, p[2] + 0.2, 1.4, 1.3, 1.4, 'crate', R() * 3); }
  // focos de luz fría en el muro
  for (let k = 0; k < 18; k++) { const a = (k * Math.PI * 2) / 18, x = (RW - 0.6) * Math.cos(a), z = (RW - 0.6) * Math.sin(a); dbox(x, 4.2, z, 2.2, 0.15, 0.15, 'glow', -a + Math.PI / 2); }
  K.finish(M);
  dressMap(scene, renderer, { shape: 'circle', r: 44.5, h: 10, accent: '#7ee8ff', tag: 'GLC-1', seed: 9 });
  return { M, sky, tick: null, floor: fl };
}
