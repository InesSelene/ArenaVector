// Exporta los datos del juego web (fuente de verdad) a data/ para el motor nativo.
//   weapons.json, maps/<id>.json, maps/<id>.glb y manifest.json
// Uso: npm run export:data   (levanta Vite con root = raíz del repo y Chromium sin cabeza vía Playwright)
// Requiere: npm install (babylonjs-serializers es devDependency solo de esta herramienta) y Playwright
// disponible (módulo 'playwright' o 'playwright-core'; ver NODE_PATH si está instalado globalmente).
import { createServer } from 'vite';
import { createRequire } from 'node:module';
import { mkdirSync, writeFileSync, rmSync, statSync, readdirSync, copyFileSync, readFileSync } from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { buildNativeSoldier } from './export/soldier-native.mjs';
import { buildUiAssets } from './export/ui-assets.mjs';
import { buildAttachments } from './export/att-native.mjs';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const out = path.join(root, 'data');
const require = createRequire(import.meta.url);
let chromium;
for (const m of ['playwright', 'playwright-core', '@playwright/test']) { try { ({ chromium } = require(m)); break; } catch (e) { /* siguiente */ } }
if (!chromium) { console.error('No se encuentra Playwright. Instálalo (npm i -D playwright) o define NODE_PATH.'); process.exit(1); }

const DATA_VERSION = 3; // 3: weapons/<arma>.glb y soldier.glb; 2: materiales en el JSON del mapa (mats), texturas PNG, cielo, AMB
const pretty = (o) => JSON.stringify(o, null, 1) + '\n';

const server = await createServer({ root, configFile: false, logLevel: 'error', server: { port: 5199, strictPort: false, host: '127.0.0.1' }, optimizeDeps: { include: ['babylonjs', 'babylonjs-serializers'] } });
await server.listen();
const base = server.resolvedUrls.local[0].replace(/\/$/, '');
const browser = await chromium.launch({ args: ['--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--ignore-gpu-blocklist', '--no-sandbox'] });
let failed = false;
try {
  rmSync(path.join(out, 'maps'), { recursive: true, force: true }); // README.md y demás ficheros escritos a mano se conservan
  mkdirSync(path.join(out, 'maps'), { recursive: true });
  const open = async () => {
    const page = await browser.newPage();
    page.on('pageerror', (e) => console.error('[pageerror]', e.message));
    page.on('console', (m) => { if (m.type() === 'error' && !/GL Driver|GPU stall|favicon/.test(m.text())) console.error('[console]', m.text()); });
    await page.goto(`${base}/tools/export/index.html`, { waitUntil: 'load' });
    await page.waitForFunction(() => window.AVEXPORT_READY === true, null, { timeout: 120000 });
    return page;
  };
  const files = [];
  const put = (rel, data) => { writeFileSync(path.join(out, rel), data); files.push({ path: rel, bytes: statSync(path.join(out, rel)).size }); };

  let page = await open();
  const wjson = await page.evaluate(() => window.AVEXPORT.weapons());
  put('weapons.json', pretty(wjson));
  put('customize.json', pretty(await page.evaluate(() => window.AVEXPORT.customize())));
  put('attachments.json', pretty(await page.evaluate(() => window.AVEXPORT.attachments())));
  const ids = await page.evaluate(() => window.AVEXPORT.ids());
  rmSync(path.join(out, 'textures'), { recursive: true, force: true });
  mkdirSync(path.join(out, 'textures'), { recursive: true });
  const texs = await page.evaluate(() => window.AVEXPORT.textures());
  for (const k of Object.keys(texs).sort()) put(`textures/${k}.png`, Buffer.from(texs[k], 'base64'));
  await page.close();
  // armas en primera persona (.glb con accesorios de fábrica; una página por arma: la caché de materiales del juego es global)
  rmSync(path.join(out, 'weapons'), { recursive: true, force: true });
  mkdirSync(path.join(out, 'weapons'), { recursive: true });
  for (const k of Object.keys(wjson.WEAPONS)) {
    const wp = await open();
    put(`weapons/${k}.glb`, Buffer.from(await wp.evaluate((key) => window.AVEXPORT.weaponGlb(key), k), 'base64'));
    await wp.close();
  }
  // piezas de accesorios por arma y opción (diferencia triángulo a triángulo contra el arma de fábrica) + data/weapons/attachments.json
  const attData = JSON.parse(readFileSync(path.join(out, 'attachments.json'), 'utf8'));
  const attLog = await buildAttachments({ open, put, out, weapons: wjson.WEAPONS, att: attData });
  if (process.env.ATT_VERBOSE) console.log(attLog.join('\n'));
  // atlas de iconos (SVG táctiles de client/public/icons + siluetas de armas) y mesa de trabajo del armero
  for (const rel of await buildUiAssets(browser, open, out)) files.push({ path: rel, bytes: statSync(path.join(out, rel)).size });
  // sonidos: los MP3 reales de la web (client/public/sfx) se copian tal cual; el motor de audio nativo los decodifica al cargar
  rmSync(path.join(out, 'sfx'), { recursive: true, force: true });
  mkdirSync(path.join(out, 'sfx'), { recursive: true });
  for (const f of readdirSync(path.join(root, 'client/public/sfx')).sort()) {
    if (!/\.(mp3|md)$/.test(f)) continue;
    copyFileSync(path.join(root, 'client/public/sfx', f), path.join(out, 'sfx', f));
    files.push({ path: `sfx/${f}`, bytes: statSync(path.join(out, 'sfx', f)).size });
  }
  // soldado con esqueleto (LOD 0 y 1, todas las variantes de armadura): se recorta del modelo de la web
  put('soldier.glb', buildNativeSoldier(path.join(root, 'client/public/models/soldier.glb')));
  for (const id of ids) {
    // una página nueva por mapa: la caché de materiales del juego (mat()) es global y mezclaría mapas
    page = await open();
    const r = await page.evaluate((i) => window.AVEXPORT.map(i), id);
    put(`maps/${id}.json`, pretty(r.json));
    put(`maps/${id}.glb`, Buffer.from(r.glb, 'base64'));
    if (r.sky) put(`maps/${id}_sky.png`, Buffer.from(r.sky, 'base64'));
    console.log(`mapa ${id}: ${r.meshes} mallas, glb ${(Buffer.from(r.glb, 'base64').length / 1024).toFixed(0)} KB`);
    await page.close();
  }
  files.sort((a, b) => a.path.localeCompare(b.path));
  put('manifest.json', pretty({ dataVersion: DATA_VERSION, protocol: DATA_VERSION, generator: 'tools/export-data.mjs', maps: ids, files }));
  console.log(`OK: ${files.length} ficheros en data/`);
} catch (e) { console.error('ERROR:', e); failed = true; }
await browser.close();
await server.close();
process.exit(failed ? 1 : 0);
