// Perfil de rendimiento por mapa y calidad (SwiftShader: los números son relativos). Uso: node tools/perf.mjs [calidades] [mapas]
import puppeteer from 'puppeteer-core';
import { spawn } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import path from 'node:path';
const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const PORT = process.env.PERF_PORT || 9103, BASE = `http://localhost:${PORT}`;
const QS = (process.argv[2] || 'bajo,medio,alto').split(','), MAPS = (process.argv[3] || 'kepler,foundry,glacier,garden').split(',');
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const server = spawn('node', ['server/index.js'], { cwd: root, env: { ...process.env, PORT: String(PORT) }, stdio: 'ignore' });
const browser = await puppeteer.launch({ executablePath: process.env.CHROME || '/usr/bin/google-chrome', headless: true, protocolTimeout: 180000, args: ['--no-sandbox', '--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--ignore-gpu-blocklist'] });
try {
  await sleep(800);
  for (const q of QS) for (const map of MAPS) {
    const p = await browser.newPage(); await p.setViewport({ width: 960, height: 540, deviceScaleFactor: 2 });
    await p.goto(`${BASE}/?q=${q}&desk`); await p.waitForFunction(() => window.__av, { timeout: 30000 });
    await p.evaluate((m) => { __av.renderer.auto = false; __av.start('practice', m); __av.forceActive(true); __av.god = true; }, map); await sleep(2500);
    const r = await p.evaluate(async () => {
      const B = window.BABYLON, s = __av.scene, e = s.getEngine();
      const si = new B.SceneInstrumentation(s); si.captureFrameTime = si.captureRenderTargetsRenderTime = si.captureActiveMeshesEvaluationTime = true;
      const t0 = performance.now(); let n = 0; await new Promise((res) => { const o = s.onAfterRenderObservable.add(() => { if (++n >= 40) { s.onAfterRenderObservable.remove(o); res(); } }); });
      const dt = (performance.now() - t0) / n;
      return { ms: +dt.toFixed(1), frame: +si.frameTimeCounter.average.toFixed(1), rtt: +si.renderTargetsRenderTimeCounter.average.toFixed(1), draws: si.drawCallsCounter.current, active: s.getActiveMeshes().length, meshes: s.meshes.length, w: e.getRenderWidth(), h: e.getRenderHeight(), casters: (s.lights.find((l) => l.getShadowGenerator()))?.getShadowGenerator().getShadowMap().renderList.length };
    });
    console.log(q.padEnd(6), map.padEnd(8), JSON.stringify(r));
    await p.close();
  }
} finally { await browser.close(); server.kill(); }
