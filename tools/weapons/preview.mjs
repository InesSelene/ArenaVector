// Vista previa lateral de las armas (y recuento de triángulos / llamadas de dibujo) con el arnés tools/export + Vite + Chrome sin cabeza.
// Uso: SHOTS=/tmp/wr node tools/weapons/preview.mjs [arma ...]   (env CFG='{"optic":"acog"}', YAW, PITCH, DIST)
import { createServer } from 'vite';
import puppeteer from 'puppeteer-core';
import { mkdirSync, writeFileSync } from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const OUT = process.env.SHOTS || '/tmp/wr_prev'; mkdirSync(OUT, { recursive: true });
const keys = process.argv.slice(2).length ? process.argv.slice(2) : ['rifle', 'pistol', 'smg', 'carbine', 'shotgun', 'rail', 'launcher', 'arc'];
const server = await createServer({ root, configFile: false, logLevel: 'error', server: { port: 5198, strictPort: false, host: '127.0.0.1' }, optimizeDeps: { include: ['babylonjs', 'babylonjs-serializers'] } });
await server.listen();
const base = server.resolvedUrls.local[0].replace(/\/$/, '');
const browser = await puppeteer.launch({ executablePath: process.env.CHROME || '/usr/bin/google-chrome', headless: true, protocolTimeout: 240000, args: ['--no-sandbox', '--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--ignore-gpu-blocklist'] });
try {
  const p = await browser.newPage(); await p.setViewport({ width: 1000, height: 520 });
  p.on('pageerror', (e) => console.error('[pageerror]', e.message)); p.on('console', (m) => { if (m.type() === 'error' && !/GL Driver|GPU stall|favicon/.test(m.text())) console.error('[console]', m.text()); });
  await p.goto(`${base}/tools/export/index.html`, { waitUntil: 'load' });
  await p.waitForFunction(() => window.AVEXPORT_READY === true, { timeout: 120000 });
  const cfg = process.env.CFG ? JSON.parse(process.env.CFG) : undefined;
  const views = (process.env.VIEWS || 'side').split(',');
  for (const k of keys) {
    const st = await p.evaluate((k, c) => window.AVEXPORT.stats(k, c), k, cfg);
    console.log(k, JSON.stringify(st));
    for (const v of views) {
      const yaw = v === 'top' ? -Math.PI / 2 : v === 'rear' ? -0.55 : -Math.PI / 2, pitch = v === 'top' ? 1.2 : v === 'rear' ? 0.3 : 0.12;
      const url = await p.evaluate((k, c, a, b) => window.AVEXPORT.preview(k, c, a, b), k, cfg, +(process.env.YAW ?? yaw), +(process.env.PITCH ?? pitch));
      writeFileSync(`${OUT}/${k}_${v}.png`, Buffer.from(url.split(',')[1], 'base64'));
    }
  }
} catch (e) { console.error(e); process.exitCode = 1; }
await browser.close(); await server.close();
