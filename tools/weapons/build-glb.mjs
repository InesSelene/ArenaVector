// Exporta las 8 armas de primera persona a data/weapons/<arma>.glb (configuración de fábrica) para el motor nativo.
// Uso: node tools/weapons/build-glb.mjs [arma ...]     (env CHROME=/ruta/a/chrome si no está en /usr/bin/google-chrome)
// Nodos con nombre en cada .glb: muzzle, grip, fore, charge, optic_eye, y mag / bolt / slide / fin si el arma los tiene.
// Coordenadas: origen del arma, z hacia delante (cañón), y arriba; el exportador de Babylon las pasa a sistema derecho como los mapas.
import { createServer } from 'vite';
import puppeteer from 'puppeteer-core';
import { mkdirSync, writeFileSync } from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const OUT = path.join(root, 'data/weapons'); mkdirSync(OUT, { recursive: true });
const keys = process.argv.slice(2).length ? process.argv.slice(2) : ['rifle', 'pistol', 'smg', 'carbine', 'shotgun', 'rail', 'launcher', 'arc'];
const server = await createServer({ root, configFile: false, logLevel: 'error', server: { port: 5197, strictPort: false, host: '127.0.0.1' }, optimizeDeps: { include: ['babylonjs', 'babylonjs-serializers'] } });
await server.listen();
const base = server.resolvedUrls.local[0].replace(/\/$/, '');
const browser = await puppeteer.launch({ executablePath: process.env.CHROME || '/usr/bin/google-chrome', headless: true, protocolTimeout: 240000, args: ['--no-sandbox', '--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--ignore-gpu-blocklist'] });
let failed = false;
try {
  for (const k of keys) {
    const p = await browser.newPage(); // una página por arma: la caché de materiales mat() es global
    p.on('pageerror', (e) => console.error('[pageerror]', e.message));
    await p.goto(`${base}/tools/export/index.html`, { waitUntil: 'load' });
    await p.waitForFunction(() => window.AVEXPORT_READY === true, { timeout: 120000 });
    const b64 = await p.evaluate((k) => window.AVEXPORT.weaponGlb(k), k);
    const buf = Buffer.from(b64, 'base64'); writeFileSync(path.join(OUT, `${k}.glb`), buf);
    const jl = buf.readUInt32LE(12), j = JSON.parse(buf.slice(20, 20 + jl).toString());
    console.log(`${k}: ${(buf.length / 1024).toFixed(0)} KB, nodos: ${j.nodes.map((n) => n.name).filter((n) => /^(muzzle|grip|fore|charge|optic_eye|mag|bolt|slide|fin)$/.test(n)).join(',')}`);
    await p.close();
  }
} catch (e) { console.error(e); failed = true; }
await browser.close(); await server.close(); process.exit(failed ? 1 : 0);
