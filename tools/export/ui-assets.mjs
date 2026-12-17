// Recursos de interfaz del motor nativo: atlas de iconos (SVG táctiles + siluetas de armas) y la mesa de trabajo del armero (glb).
// Uso suelto (sin regenerar mapas ni armas): NODE_PATH=/opt/node22/lib/node_modules node tools/export/ui-assets.mjs
// También lo llama tools/export-data.mjs mediante buildUiAssets().
import { createRequire } from 'node:module';
import { mkdirSync, writeFileSync } from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { buildIcons } from './icons.mjs';

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.resolve(here, '../..');

/** `open()` devuelve una página nueva con el arnés AVEXPORT listo. Devuelve las rutas (relativas a outDir) escritas. */
export async function buildUiAssets(browser, open, outDir) {
  const files = [];
  const page = await open();
  const wicons = await page.evaluate(() => window.AVEXPORT.weaponIcons());
  await page.close();
  files.push(...(await buildIcons(browser, outDir, wicons)));
  const wp = await open();
  const glb = await wp.evaluate(() => window.AVEXPORT.workshopGlb());
  await wp.close();
  mkdirSync(path.join(outDir, 'ui'), { recursive: true });
  writeFileSync(path.join(outDir, 'ui/workshop.glb'), Buffer.from(glb, 'base64'));
  files.push('ui/workshop.glb');
  return files;
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  const require = createRequire(import.meta.url);
  const { createServer } = await import('vite');
  let chromium;
  for (const m of ['playwright', 'playwright-core', '@playwright/test']) { try { ({ chromium } = require(m)); break; } catch (e) { /* siguiente */ } }
  const server = await createServer({ root, configFile: false, logLevel: 'error', server: { port: 5198, strictPort: false, host: '127.0.0.1' }, optimizeDeps: { include: ['babylonjs', 'babylonjs-serializers'] } });
  await server.listen();
  const base = server.resolvedUrls.local[0].replace(/\/$/, '');
  const browser = await chromium.launch({ args: ['--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--ignore-gpu-blocklist', '--no-sandbox'] });
  const open = async () => {
    const page = await browser.newPage();
    page.on('pageerror', (e) => console.error('[pageerror]', e.message));
    await page.goto(`${base}/tools/export/index.html`, { waitUntil: 'load' });
    await page.waitForFunction(() => window.AVEXPORT_READY === true, null, { timeout: 120000 });
    return page;
  };
  console.log(await buildUiAssets(browser, open, path.join(root, 'data')));
  await browser.close();
  await server.close();
}
