// Escena del armero: una mesa de trabajo con tapete oscuro, lámpara cálida y objetos sencillos hechos con primitivas.
// Vive lejos del mapa (Y0) dentro de una sala cerrada; solo tiene 1 luz direccional y 1 puntual propias (más la hemisférica global, atenuada mientras está abierta).
import { B } from '../engine/babylon.js';
import { bev, mat, C3 } from '../engine/Geometry.js';

const V3 = B.Vector3, MB = B.MeshBuilder;
export const Y0 = -300, TY = Y0 + 0.12; // TY = cara superior del tapete

function matteTex(scene, key, draw, size = 512) {
  const t = new B.DynamicTexture(key, { width: size, height: size }, scene, true), g = t.getContext();
  draw(g, size); t.update(); return t;
}
const rnd = (() => { let s = 7; return () => ((s = (s * 16807) % 2147483647) / 2147483647); })();

export function buildWorkshop(scene, { shadows = false } = {}) {
  const root = new B.TransformNode('awRoot', scene); root.position.y = 0;
  const meshes = [];
  const reg = (m, { fog = false, recv = false, cast = false } = {}) => { m.parent = m.parent || root; m.isPickable = false; m.applyFog = fog; if (recv) m.receiveShadows = true; meshes.push(m); if (cast) casters.push(m); return m; };
  const casters = [];
  const sm = (key, hex, o = {}) => { const m = mat('aw' + key, hex, o); m.maxSimultaneousLights = 4; return m; };

  /* --- sala: paredes oscuras (caras hacia dentro) y suelo --- */
  const room = MB.CreateBox('awRoom', { width: 26, height: 12, depth: 20, sideOrientation: B.Mesh.BACKSIDE }, scene);
  room.material = sm('Room', '#17120f', { spec: 0 }); room.position.set(0, Y0 + 4.5, 0); reg(room);
  // panel de pegboard detrás de la mesa
  const peg = matteTex(scene, 'awPeg', (g, s) => {
    g.fillStyle = '#2a211b'; g.fillRect(0, 0, s, s);
    for (let y = 12; y < s; y += 32) for (let x = 12; x < s; x += 32) { g.fillStyle = 'rgba(0,0,0,.55)'; g.beginPath(); g.arc(x, y, 4, 0, 7); g.fill(); }
    for (let i = 0; i < 1500; i++) { g.fillStyle = `rgba(255,220,180,${rnd() * 0.05})`; g.fillRect(rnd() * s, rnd() * s, 2, 2); }
  });
  peg.uScale = 4; peg.vScale = 1.4;
  const wall = MB.CreatePlane('awWall', { width: 14, height: 5 }, scene);
  wall.material = sm('Wall', '#ffffff', { spec: 0, tx: { t: peg } }); wall.position.set(0, Y0 + 2.7, 3.9); reg(wall);
  // estante con cajas y latas sobre el pegboard
  const shelf = reg(bev(6, 0.1, 0.6, 0.02), {}); shelf.material = sm('Wood', '#4a3626', { spec: 0.15 }); shelf.position.set(-1.2, Y0 + 3.4, 3.55);
  [[-3, 0.6, 0.36, '#4b5240'], [-2.2, 0.5, 0.3, '#5a4b33'], [-1.1, 0.7, 0.4, '#3f4540'], [0.3, 0.45, 0.32, '#6b5a3a'], [1.1, 0.6, 0.36, '#4b5240']].forEach(([x, w, h, c]) => {
    const b = reg(bev(w, h, 0.4, 0.02), {}); b.material = sm('Box' + c, c, { spec: 0.1 }); b.position.set(x - 1.2 + 1.2, Y0 + 3.45 + h / 2, 3.55);
  });
  const floor = MB.CreateGround('awFloor', { width: 26, height: 20 }, scene); floor.material = sm('Floor', '#0f0c0a', { spec: 0 }); floor.position.set(0, Y0 - 2.4, 0); reg(floor);

  /* --- mesa: tablero de madera, tapete oscuro con costura y patas --- */
  const wood = sm('Wood', '#4a3626', { spec: 0.15 });
  const top = reg(bev(8, 0.18, 4.6, 0.04), { recv: true }); top.material = wood; top.position.set(0, Y0 - 0.0, 0.2);
  const feltT = matteTex(scene, 'awFelt', (g, s) => {
    g.fillStyle = '#2a2d31'; g.fillRect(0, 0, s, s);
    for (let i = 0; i < 9000; i++) { const v = rnd(); g.fillStyle = v > 0.5 ? `rgba(255,255,255,${v * 0.05})` : `rgba(0,0,0,${(1 - v) * 0.16})`; g.fillRect(rnd() * s, rnd() * s, 2, 2); }
    g.strokeStyle = 'rgba(170,160,140,.28)'; g.lineWidth = 2; g.setLineDash([9, 7]); g.strokeRect(14, 14, s - 28, s - 28);
  });
  feltT.uScale = 2; feltT.vScale = 1.2;
  const felt = reg(bev(7.3, 0.04, 4.0, 0.012), { recv: true }); felt.material = sm('Felt', '#ffffff', { spec: 0.03, tx: { t: feltT } }); felt.position.set(0, Y0 + 0.1, 0.2);
  for (const [x, z] of [[-3.6, -1.8], [3.6, -1.8], [-3.6, 2.1], [3.6, 2.1]]) { const l = reg(bev(0.3, 4.6, 0.3, 0.03), {}); l.material = wood; l.position.set(x, Y0 - 2.4, z); }

  /* --- objetos decorativos --- */
  const brass = sm('Brass', '#b58a3a', { spec: 0.8, pow: 40 }), copper = sm('Copper', '#9a5a38', { spec: 0.6, pow: 40 }), steel = sm('Steel', '#3a3f45', { spec: 0.6, pow: 50 }), steelL = sm('SteelL', '#7c838b', { spec: 0.7, pow: 60 });
  const olive = sm('Olive', '#4b5240', { spec: 0.15 }), tan = sm('Tan', '#7a6a47', { spec: 0.15 }), black = sm('Black', '#1c1e22', { spec: 0.3 });
  const on = (m, mt, x, y, z, ry = 0, rx = 0, rz = 0) => { m.material = mt; m.position.set(x, y, z); m.rotation.set(rx, ry, rz); return m; };
  // cargadores sueltos (tumbados): cuerpo, labios de alimentación y placa de base
  const mag = (x, z, ry, mt) => {
    const n = new B.TransformNode('awMag', scene); n.parent = root; n.position.set(x, TY, z); n.rotation.y = ry;
    const p = (m, mm, px, py, pz, rz = 0) => { m.parent = n; on(m, mm, px, py, pz, 0, 0, rz); reg(m, { recv: false, cast: true }); return m; };
    p(bev(0.44, 0.09, 0.2, 0.02), mt, 0, 0.045, 0); p(bev(0.07, 0.07, 0.16, 0.01), steel, 0.22, 0.045, 0); p(bev(0.12, 0.05, 0.17, 0.01), black, -0.19, 0.045, 0); p(bev(0.05, 0.05, 0.14, 0.008), steelL, -0.215, 0.045, 0);
    for (let i = 0; i < 4; i++) p(bev(0.012, 0.094, 0.205, 0.003), black, -0.12 + i * 0.07, 0.045, 0);
  };
  mag(1.55, -0.95, 0.35, steel); mag(-1.7, -0.8, -0.55, black); mag(1.0, 0.9, -0.2, tan);
  // munición suelta: casquillo + proyectil (una malla fusionada, se repite con instancias)
  const bl = [];
  { const c = MB.CreateCylinder('b1', { diameter: 0.05, height: 0.15, tessellation: 10 }, scene), r = MB.CreateCylinder('b2', { diameter: 0.058, height: 0.014, tessellation: 10 }, scene), t = MB.CreateCylinder('b3', { diameterTop: 0.01, diameterBottom: 0.046, height: 0.08, tessellation: 10 }, scene);
    c.material = brass; r.material = brass; t.material = copper; r.position.y = -0.07; t.position.y = 0.115;
    const b = B.Mesh.MergeMeshes([c, r, t], true, true, undefined, false, true); b.name = 'awBullet'; b.rotation.z = Math.PI / 2; b.isVisible = false; b.parent = root; meshes.push(b); bl.push(b);
    const spots = [[-0.6, -1.05, 0.5], [-0.3, -1.2, 2.0], [0.1, -1.0, 0.9], [0.45, -1.15, 2.6], [0.8, -0.95, 0.2], [1.2, -1.2, 1.4], [-1.0, -1.1, 1.0], [-1.45, -0.45, 2.2], [1.9, -0.6, 0.6], [2.1, -0.3, 1.9], [-2.1, 0.3, 0.3], [-0.5, 1.1, 1.3], [0.4, 1.25, 2.8], [1.7, 1.15, 0.8]];
    spots.forEach(([x, z, a], i) => { const q = b.createInstance('awBi' + i); q.position.set(x, TY + 0.017, z); q.rotation.set(0, a, Math.PI / 2); q.scaling.setAll(0.62); q.isPickable = false; q.applyFog = false; q.parent = root; meshes.push(q); });
    casters.push(b);
  }
  // granada
  { const n = new B.TransformNode('awGren', scene); n.parent = root; n.position.set(-2.15, TY, 0.75);
    const p = (m, mm, x, y, z, rx = 0, ry = 0, rz = 0) => { m.parent = n; on(m, mm, x, y, z, ry, rx, rz); reg(m, { cast: true }); return m; };
    const body = p(MB.CreateSphere('g', { diameter: 0.26, segments: 12 }, scene), olive, 0, 0.14, 0); body.scaling.y = 1.22;
    p(MB.CreateTorus('g', { diameter: 0.25, thickness: 0.012, tessellation: 16 }, scene), black, 0, 0.14, 0); p(MB.CreateTorus('g', { diameter: 0.22, thickness: 0.012, tessellation: 16 }, scene), black, 0, 0.22, 0); p(MB.CreateTorus('g', { diameter: 0.22, thickness: 0.012, tessellation: 16 }, scene), black, 0, 0.06, 0);
    p(MB.CreateCylinder('g', { diameter: 0.09, height: 0.07, tessellation: 12 }, scene), steelL, 0, 0.31, 0); p(bev(0.03, 0.2, 0.012, 0.004), steelL, 0.06, 0.24, 0, 0, 0, -0.18);
    p(MB.CreateTorus('g', { diameter: 0.07, thickness: 0.008, tessellation: 12 }, scene), steelL, -0.05, 0.34, 0, Math.PI / 2); }
  // estuche (caja con tapa, cierres y asa)
  { const n = new B.TransformNode('awCase', scene); n.parent = root; n.position.set(2.45, TY, -0.9); n.rotation.y = -0.28;
    const p = (m, mm, x, y, z, rx = 0, ry = 0, rz = 0) => { m.parent = n; on(m, mm, x, y, z, ry, rx, rz); reg(m, { cast: true }); return m; };
    p(bev(1.0, 0.14, 0.62, 0.025), olive, 0, 0.07, 0); p(bev(1.02, 0.1, 0.64, 0.025), olive, 0, 0.19, 0); p(bev(1.03, 0.012, 0.65, 0.004), black, 0, 0.138, 0);
    for (const x of [-0.3, 0.3]) { p(bev(0.07, 0.11, 0.03, 0.006), brass, x, 0.14, -0.33); }
    p(MB.CreateTorus('g', { diameter: 0.2, thickness: 0.016, tessellation: 14 }, scene), black, 0, 0.24, 0, 0, 0, 0).scaling.y = 0.4;
    p(bev(0.5, 0.012, 0.3, 0.004), tan, 0, 0.246, 0); }
  // linterna / pequeña caja de herramientas al fondo
  { const t = reg(bev(0.7, 0.2, 0.36, 0.02), { cast: true }); on(t, tan, -2.6, TY + 0.1, -0.5, 0.4); const h2 = reg(bev(0.5, 0.03, 0.05, 0.01), {}); on(h2, steelL, -2.6, TY + 0.22, -0.5, 0.4); }

  /* --- lámpara de mesa con pantalla y bombilla emisiva --- */
  { const n = new B.TransformNode('awLamp', scene); n.parent = root; n.position.set(-3.1, TY, 1.7);
    const p = (m, mm, x, y, z, rx = 0, ry = 0, rz = 0) => { m.parent = n; on(m, mm, x, y, z, ry, rx, rz); reg(m, {}); return m; };
    p(MB.CreateCylinder('g', { diameter: 0.42, height: 0.06, tessellation: 18 }, scene), steel, 0, 0.03, 0); p(MB.CreateCylinder('g', { diameter: 0.05, height: 1.9, tessellation: 8 }, scene), steelL, 0, 0.95, 0);
    p(MB.CreateCylinder('g', { diameter: 0.04, height: 1.3, tessellation: 8 }, scene), steelL, 0.55, 1.88, 0.1, 0, 0, Math.PI / 2 - 0.12);
    p(MB.CreateCylinder('g', { diameterTop: 0.12, diameterBottom: 0.5, height: 0.34, tessellation: 18, cap: B.Mesh.NO_CAP }, scene), sm('Shade', '#26343a', { spec: 0.3 }), 1.2, 1.86, 0.2).material.backFaceCulling = false;
    const bulb = p(MB.CreateSphere('g', { diameter: 0.18, segments: 8 }, scene), sm('Bulb', '#000000', { em: '#ffd9a0', noLight: true }), 1.2, 1.74, 0.2);
    root.lamp = new V3(-3.1 + 1.2, TY + 1.74, 1.7 + 0.2); }

  /* --- sombra de contacto falsa para el arma (en calidad no alta) --- */
  const blobT = matteTex(scene, 'awBlob', (g, s) => { const r = g.createRadialGradient(s / 2, s / 2, 4, s / 2, s / 2, s / 2); r.addColorStop(0, 'rgba(0,0,0,.55)'); r.addColorStop(1, 'rgba(0,0,0,0)'); g.fillStyle = r; g.fillRect(0, 0, s, s); }, 128);
  blobT.hasAlpha = true;
  const blob = MB.CreatePlane('awBlob', { size: 1 }, scene); const bm = new B.StandardMaterial('awBlobM', scene); bm.diffuseTexture = blobT; bm.useAlphaFromDiffuseTexture = true; bm.disableLighting = true; bm.emissiveColor = B.Color3.Black(); bm.specularColor = B.Color3.Black(); bm.alpha = 1; bm.zOffset = -2;
  blob.material = bm; blob.rotation.x = Math.PI / 2; blob.position.y = TY + 0.004; reg(blob); blob.isVisible = !shadows;

  /* --- luces: 1 direccional (con sombra suave en calidad alta) + 1 puntual cálida --- */
  const key = new B.DirectionalLight('awKey', new V3(0.45, -1, 0.55).normalize(), scene);
  key.position = new V3(-3, Y0 + 7, -4); key.diffuse = C3('#ffe2bd'); key.specular = C3('#ffe2bd'); key.intensity = 1.15;
  key.shadowMinZ = 1; key.shadowMaxZ = 20;
  const lamp = new B.PointLight('awLampL', root.lamp.clone(), scene);
  lamp.diffuse = C3('#ffb067'); lamp.specular = C3('#ffcf99'); lamp.intensity = 1.9; lamp.range = 14;
  lamp.parent = null;
  let sg = null;
  if (shadows) {
    sg = new B.ShadowGenerator(1024, key); sg.useBlurExponentialShadowMap = true; sg.blurKernel = 20; sg.setDarkness(0.35); sg.bias = 0.0008; sg.normalBias = 0.01;
    sg.getShadowMap().refreshRate = B.RenderTargetTexture.REFRESHRATE_RENDER_ONCE_PER_FRAME;
  }

  const ws = {
    root, key, lamp, meshes, sg, blob, casters,
    /** registra mallas (el arma) para que las luces propias las alcancen y la sala las ilumine sin la luz solar del mapa */
    track(list) { for (const m of list) { m.applyFog = false; m.isPickable = false; if (!meshes.includes(m)) meshes.push(m); } ws.sync(); },
    untrack(list) { for (const m of list) { const i = meshes.indexOf(m); if (i >= 0) meshes.splice(i, 1); } ws.sync(); },
    sync() {
      key.includedOnlyMeshes = meshes.slice(); lamp.includedOnlyMeshes = meshes.slice();
      if (sg) { const rl = sg.getShadowMap().renderList; rl.length = 0; for (const m of meshes) if (m.getTotalVertices && m.getTotalVertices() > 0 && !m.name.startsWith('aw') || casters.includes(m)) rl.push(m); }
    },
    setEnabled(v) { root.setEnabled(v); key.setEnabled(v); lamp.setEnabled(v); if (sg) sg.getShadowMap().refreshRate = v ? B.RenderTargetTexture.REFRESHRATE_RENDER_ONCE_PER_FRAME : B.RenderTargetTexture.REFRESHRATE_RENDER_ONCE; },
    dispose() { root.dispose(); key.dispose(); lamp.dispose(); if (sg) sg.dispose(); },
  };
  ws.sync(); ws.setEnabled(false);
  return ws;
}
