// Rasteriza client/public/icons/*.svg (blanco sobre transparente) en un atlas PNG: data/ui/icons.png + icons.json (UV por icono).
// Uso suelto: NODE_PATH=/opt/node22/lib/node_modules node tools/export/icons.mjs   (también lo llama tools/export-data.mjs)
import { createRequire } from 'node:module';
import { mkdirSync, readFileSync, readdirSync, writeFileSync } from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const CELL = 128, COLS = 4;
const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.resolve(here, '../..');

/** weaponIcons: { clave: PNG base64 256x128 } de AVEXPORT.weaponIcons(); se añaden bajo los iconos SVG como `w_<clave>` (celdas de 256x128, 2 por fila). */
export async function buildIcons(browser, outDir, weaponIcons = {}, emblems = null) {
  const dir = path.join(root, 'client/public/icons');
  const svgNames = readdirSync(dir).filter((f) => f.endsWith('.svg')).map((f) => f.slice(0, -4)).sort();
  const embNames = emblems ? emblems.names.map((_, i) => 'emb_' + i) : [], names = [...svgNames, ...embNames];  // emblemas (blanco sobre transparente) tras los SVG
  const svgs = Object.fromEntries(svgNames.map((n) => [n, readFileSync(path.join(dir, n + '.svg'), 'utf8')]));
  const wkeys = Object.keys(weaponIcons).sort();
  const rows = Math.ceil(names.length / COLS), W = COLS * CELL, wy0 = rows * CELL, H = wy0 + Math.ceil(wkeys.length / 2) * CELL;
  const page = await browser.newPage({ viewport: { width: 400, height: 300 } });
  await page.setContent('<canvas id="c"></canvas>');
  const b64 = await page.evaluate(async ({ names, svgs, CELL, COLS, W, H, wkeys, weaponIcons, wy0, emblems }) => {
    const c = document.getElementById('c'); c.width = W; c.height = H;
    const g = c.getContext('2d');
    const eimg = emblems ? new Image() : null;
    if (eimg) { eimg.src = 'data:image/png;base64,' + emblems.png; await eimg.decode(); }
    for (let i = 0; i < names.length; i++) {
      if (names[i].startsWith('emb_') && !svgs[names[i]]) {
        const k = +names[i].slice(4);
        g.drawImage(eimg, (k % emblems.cols) * emblems.cell, Math.floor(k / emblems.cols) * emblems.cell, emblems.cell, emblems.cell, (i % COLS) * CELL, Math.floor(i / COLS) * CELL, CELL, CELL);
        continue;
      }
      const img = new Image();
      img.src = 'data:image/svg+xml;charset=utf-8,' + encodeURIComponent(svgs[names[i]]);
      await img.decode();
      g.drawImage(img, (i % COLS) * CELL, Math.floor(i / COLS) * CELL, CELL, CELL);
    }
    for (let i = 0; i < wkeys.length; i++) {
      const img = new Image();
      img.src = 'data:image/png;base64,' + weaponIcons[wkeys[i]];
      await img.decode();
      g.drawImage(img, (i % 2) * 2 * CELL, wy0 + Math.floor(i / 2) * CELL, 2 * CELL, CELL);
    }
    return c.toDataURL('image/png').split(',')[1];
  }, { names, svgs, CELL, COLS, W, H, wkeys, weaponIcons, wy0, emblems });
  await page.close();
  const icons = {};
  names.forEach((n, i) => {
    const x = (i % COLS) * CELL, y = Math.floor(i / COLS) * CELL;
    icons[n] = { x, y, w: CELL, h: CELL, u0: x / W, v0: y / H, u1: (x + CELL) / W, v1: (y + CELL) / H };
  });
  wkeys.forEach((k, i) => {
    const x = (i % 2) * 2 * CELL, y = wy0 + Math.floor(i / 2) * CELL;
    icons['w_' + k] = { x, y, w: 2 * CELL, h: CELL, u0: x / W, v0: y / H, u1: (x + 2 * CELL) / W, v1: (y + CELL) / H };
  });
  mkdirSync(path.join(outDir, 'ui'), { recursive: true });
  writeFileSync(path.join(outDir, 'ui/icons.png'), Buffer.from(b64, 'base64'));
  writeFileSync(path.join(outDir, 'ui/icons.json'), JSON.stringify({ width: W, height: H, cell: CELL, icons }, null, 1) + '\n');
  return ['ui/icons.png', 'ui/icons.json'];
}

