// Captura de referencia de la versión web con el mismo arnés que export-data (Vite + Chromium sin cabeza).
// Uso: NODE_PATH=... node tools/web-shot.mjs salida.png mapa x,y,z yawGrados pitchGrados [fase=0..1] [semilla] [t]
// Coordenadas de Babylon (las mismas que `--pos` del nativo). fase: 0 = mediodía, 0.5 = medianoche.
import { createServer } from 'vite';
import { createRequire } from 'node:module';
import { writeFileSync } from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const require = createRequire(import.meta.url);
const { chromium } = require('playwright');
const [out, id, pos, yaw, pitch, ph = '0', seed = '1', tt = '0'] = process.argv.slice(2);
const server = await createServer({ root, configFile: false, logLevel: 'error', server: { port: 5198, strictPort: false, host: '127.0.0.1' }, optimizeDeps: { include: ['babylonjs', 'babylonjs-serializers'] } });
await server.listen();
const base = server.resolvedUrls.local[0].replace(/\/$/, '');
const browser = await chromium.launch({ args: ['--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--ignore-gpu-blocklist', '--no-sandbox'] });
const page = await browser.newPage({ viewport: { width: 1280, height: 720 } });
page.on('pageerror', (e) => console.error('[pageerror]', e.message));
await page.goto(`${base}/tools/export/index.html`, { waitUntil: 'load' });
await page.waitForFunction(() => window.AVEXPORT_READY === true, null, { timeout: 120000 });
const url = await page.evaluate(([i, p, y, pi, a]) => window.AVEXPORT.shot(i, p, y, pi, a), [id, pos.split(',').map(Number), +yaw, +pitch, { p: +ph, s: +seed, t: +tt }]);
writeFileSync(out, Buffer.from(url.split(',')[1], 'base64'));
await browser.close(); await server.close();
console.log('OK', out);
