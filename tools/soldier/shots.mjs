// Capturas del soldado .glb (Playwright/Chromium, deviceScaleFactor 2). Uso: node tools/soldier/shots.mjs [filtro]
// Requiere "npm run build". Guarda en $SHOTS (por defecto /mnt/project-files/arenavector/soldado-glb/).
import { createRequire } from 'node:module';
import { spawn } from 'node:child_process';
import { mkdirSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import path from 'node:path';
const { chromium } = createRequire(import.meta.url)('playwright');
const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const SHOTS = (process.env.SHOTS || '/mnt/project-files/arenavector/soldado-glb/').replace(/\/?$/, '/');
const PORT = process.env.SHOT_PORT || 9103, BASE = `http://localhost:${PORT}`;
mkdirSync(SHOTS, { recursive: true });
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const only = process.argv[2] || '';
const server = spawn('node', ['server/index.js'], { cwd: root, env: { ...process.env, PORT: String(PORT) }, stdio: 'ignore' });
const browser = await chromium.launch();
const errors = [];
try {
  await sleep(800);
  const ctx = await browser.newContext({ viewport: { width: 1280, height: 720 }, deviceScaleFactor: 2 });
  const p = await ctx.newPage();
  p.on('pageerror', (e) => errors.push(e.message)); p.on('console', (m) => { if (m.type() === 'error' && !/GL Driver|favicon|Failed to load/.test(m.text())) errors.push(m.text()); });
  await p.goto(`${BASE}/?q=alto`); await p.waitForFunction(() => window.__av, { timeout: 60000 }); await sleep(1500);
  await p.addStyleTag({ content: '#ui,#hud,.hud,#fps,#customize{display:none!important}' });
  const ev = (f, a) => p.evaluate(f, a);
  const shot = async (n, clip) => { await sleep(700); await p.screenshot({ path: `${SHOTS}${n}.png`, ...(clip ? { clip } : {}) }); console.log('captura', n); };
  // limpia la vitrina y deja la cámara
  await ev(() => { const g = __av.game; if (g.showcase) { __av.soldierApi.disposeSoldier(g.showcase); g.showcase = null; } g.spin = 0; window.__sold = []; });
  // construye soldados en fila delante de la cámara de vitrina
  const place = (specs, cam) => ev(({ specs, cam }) => {
    const g = __av.game, A = __av.soldierApi, base = [0, 400, 0];
    for (const s of window.__sold) A.disposeSoldier(s); window.__sold = [];
    specs.forEach((sp, i) => {
      const lo = Object.assign({}, g.lo, sp.lo || {}), s = A.buildSoldier(g.scene, lo, 'x' + i, sp.w || 'rifle', { lod: sp.lod });
      s.root.position.set(base[0] + sp.x, base[1], base[2]); s.root.rotation.y = sp.ry || 0; window.__sold.push(s);
      for (let k = 0; k < 90; k++) A.animateSoldier(s, 1 / 60, { speed: 0, pitch: 0 });
      if (sp.run) { s.reload = 0; for (let k = 0; k < sp.run; k++) A.animateSoldier(s, 1 / 60, { speed: 6, vx: 0, vz: 6, pitch: 0 }); }
      if (sp.reload !== undefined) { s.reload = sp.reload; for (let k = 0; k < 60; k++) A.animateSoldier(s, 1 / 60, { speed: 0, pitch: 0 }); }
    });
    const c = g.showCam; c.alpha = cam.a; c.beta = cam.b; c.radius = cam.r; c.target.set(base[0] + (cam.x || 0), base[1] + cam.y, base[2]);
    c.targetScreenOffset.set(0, 0); g.scene.activeCamera = c; if (!window.__bg) { window.__bg = 1; { const h = new BABYLON.HemisphericLight('shl', new BABYLON.Vector3(0.2, 1, 0.3), g.scene); h.intensity = 0.9; h.groundColor = new BABYLON.Color3(0.35, 0.37, 0.42); const d = new BABYLON.DirectionalLight('sdl', new BABYLON.Vector3(-0.4, -0.6, -0.7), g.scene); d.intensity = 0.8; } g.scene.clearColor = new BABYLON.Color4(0.16, 0.18, 0.22, 1); g.scene.fogMode = 0; g.scene.skipFrustumClipping = true; }
  }, { specs, cam });
  const ok = (n) => !only || n.includes(only);
  const D = Math.PI / 2;
  if (ok('1_frente')) { await place([{ x: 0 }], { a: D, b: 1.45, r: 3.1, y: 0.95 }); await shot('1_frente_defecto'); }
  if (ok('2_tres_cuartos')) { await place([{ x: 0 }], { a: -D + 0.75, b: 1.4, r: 3.1, y: 0.95 }); await shot('2_tres_cuartos_trasero'); }
  if (ok('2b_lado')) { await place([{ x: 0 }], { a: 0.05, b: 1.45, r: 3.1, y: 0.95 }); await shot('2b_lado_derecho'); }
  if (ok('3_corriendo')) { await place([{ x: 0, run: 20 }], { a: 0.5, b: 1.42, r: 3.1, y: 0.95 }); await shot('3_corriendo'); }
  if (ok('4_recargando')) { await place([{ x: 0, reload: 0.4 }], { a: 0.9, b: 1.4, r: 3.2, y: 0.95 }); await shot('4_recargando'); await place([{ x: 0, reload: 0.4, w: 'shotgun' }], { a: 0.9, b: 1.4, r: 3.8, y: 0.95 }); await shot('4b_recargando_escopeta'); }
  if (ok('5_calidades')) { await place([{ x: -1.5, lod: 0 }, { x: 0, lod: 1 }, { x: 1.5, lod: 2 }], { a: D, b: 1.45, r: 6.2, y: 0.95 }); await shot('5_tres_calidades'); }
  if (ok('6_combos')) {
    const V = { amarillo: '#f2c418', oscuro: '#23262c', cian: '#3fd8f2' };
    const sets = [
      [{ lo: { c1: V.amarillo, c2: V.oscuro, visor: V.cian, ec: V.cian, helmet: 2, chest: 2, shoulder: 1, shoulderL: 1, knee: 1, pack: 2 } },
        { lo: { c1: '#c8323c', c2: '#4a525c', visor: '#ffb052', ec: '#ffb052', helmet: 1, chest: 1, shoulder: 3, shoulderL: 3, knee: 2, pack: 0 } },
        { lo: { c1: '#1f9d74', c2: '#d9dee3', visor: '#5cff9d', ec: '#5cff9d', helmet: 4, chest: 3, shoulder: 2, shoulderL: 0, knee: 0, pack: 1 } }],
      [{ lo: { c1: '#7b4fd0', c2: '#2b2f36', visor: '#ff5ad9', ec: '#ff5ad9', helmet: 3, chest: 0, shoulder: 0, shoulderL: 1, knee: 1, pack: 0, fin: 2 } },
        { lo: { c1: '#d9dee3', c2: '#2f6fd6', visor: '#3fd8f2', ec: '#3fd8f2', helmet: 0, chest: 2, shoulder: 1, shoulderL: 1, knee: 2, pack: 2, fin: 0 } },
        { lo: { c1: '#b59a6a', c2: '#4a525c', visor: '#f0f6ff', ec: '#ff5a5a', helmet: 2, chest: 3, shoulder: 3, shoulderL: 2, knee: 0, pack: 1 } }],
    ];
    let k = 0; for (const set of sets) { await place(set.map((s, i) => ({ ...s, x: (i - 1) * 1.7 })), { a: D, b: 1.45, r: 6.4, y: 0.95 }); await shot(`6_combinaciones_${++k}`); }
    await place([{ x: 0, lo: sets[0][0].lo }], { a: D - 0.25, b: 1.45, r: 3.1, y: 0.95 }); await shot('6_amarillo_oscuro_visor_cian');
  }
  if (ok('7_detalle')) { await place([{ x: 0 }], { a: D + 0.3, b: 1.45, r: 2.1, y: 1.45 }); await shot('7_detalle_busto'); await place([{ x: 0 }], { a: D - 0.5, b: 1.5, r: 2.2, y: 0.55 }); await shot('7_detalle_piernas'); }
  console.log('errores:', errors.length ? errors.join('\n') : 'ninguno');
} finally { await browser.close(); server.kill(); }
