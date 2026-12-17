// Rasteriza client/public/icons/*.svg (blanco sobre transparente) en un atlas PNG: data/ui/icons.png + icons.json (UV por icono).
// Uso suelto: NODE_PATH=/opt/node22/lib/node_modules node tools/export/icons.mjs   (también lo llama tools/export-data.mjs)
import { createRequire } from 'node:module';
import { mkdirSync, readFileSync, readdirSync, writeFileSync } from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const CELL = 128, COLS = 4;
const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.resolve(here, '../..');

export async function buildIcons(browser, outDir) {
  const dir = path.join(root, 'client/public/icons');
  const names = readdirSync(dir).filter((f) => f.endsWith('.svg')).map((f) => f.slice(0, -4)).sort();
  const svgs = Object.fromEntries(names.map((n) => [n, readFileSync(path.join(dir, n + '.svg'), 'utf8')]));
  const rows = Math.ceil(names.length / COLS), W = COLS * CELL, H = rows * CELL;
  const page = await browser.newPage({ viewport: { width: 400, height: 300 } });
  await page.setContent('<canvas id="c"></canvas>');
  const b64 = await page.evaluate(async ({ names, svgs, CELL, COLS, W, H }) => {
    const c = document.getElementById('c'); c.width = W; c.height = H;
    const g = c.getContext('2d');
    for (let i = 0; i < names.length; i++) {
      const img = new Image();
      img.src = 'data:image/svg+xml;charset=utf-8,' + encodeURIComponent(svgs[names[i]]);
      await img.decode();
      g.drawImage(img, (i % COLS) * CELL, Math.floor(i / COLS) * CELL, CELL, CELL);
    }
    return c.toDataURL('image/png').split(',')[1];
  }, { names, svgs, CELL, COLS, W, H });
  await page.close();
  const icons = {};
  names.forEach((n, i) => {
    const x = (i % COLS) * CELL, y = Math.floor(i / COLS) * CELL;
    icons[n] = { x, y, w: CELL, h: CELL, u0: x / W, v0: y / H, u1: (x + CELL) / W, v1: (y + CELL) / H };
  });
  mkdirSync(path.join(outDir, 'ui'), { recursive: true });
  writeFileSync(path.join(outDir, 'ui/icons.png'), Buffer.from(b64, 'base64'));
  writeFileSync(path.join(outDir, 'ui/icons.json'), JSON.stringify({ width: W, height: H, cell: CELL, icons }, null, 1) + '\n');
  return ['ui/icons.png', 'ui/icons.json'];
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  const require = createRequire(import.meta.url);
  let chromium;
  for (const m of ['playwright', 'playwright-core', '@playwright/test']) { try { ({ chromium } = require(m)); break; } catch (e) { /* siguiente */ } }
  const browser = await chromium.launch({ args: ['--no-sandbox'] });
  console.log(await buildIcons(browser, path.join(root, 'data')));
  await browser.close();
}
