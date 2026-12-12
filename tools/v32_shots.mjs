// Capturas v3.2: ADS de las 8 armas, brazos, soldados (personalizar + bots). Uso: node tools/v32_shots.mjs [filtro]
import puppeteer from 'puppeteer-core';
import { spawn } from 'node:child_process';
import { mkdirSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import path from 'node:path';
const root = process.env.AV3_ROOT || path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const SHOTS = process.env.SHOTS || '/tmp/av3shots', PORT = process.env.SHOT_PORT || 9102, BASE = `http://localhost:${PORT}`;
mkdirSync(SHOTS, { recursive: true });
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const only = process.argv[2] || '';
const server = spawn('node', ['server/index.js'], { cwd: root, env: { ...process.env, PORT: String(PORT) }, stdio: 'ignore' });
const browser = await puppeteer.launch({ executablePath: '/usr/bin/google-chrome', headless: true, protocolTimeout: 120000, args: ['--no-sandbox', '--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--ignore-gpu-blocklist'] });
const errors = [];
try {
  await sleep(800);
  const p = await browser.newPage(); await p.setViewport({ width: 1280, height: 720 });
  p.on('pageerror', (e) => errors.push(e.message)); p.on('console', (m) => { if (m.type() === 'error' && !/GL Driver|favicon|Failed to load/.test(m.text())) errors.push(m.text()); });
  await p.goto(`${BASE}/?q=bajo`); await p.waitForFunction(() => window.__av, { timeout: 30000 }); await sleep(1200);
  const ev = (f, ...a) => p.evaluate(f, ...a);
  const shot = (n) => p.screenshot({ path: `${SHOTS}/v32_${n}.png` });
  if (!only || only === 'cust') {
    await p.click('#bCust'); await sleep(1200); await shot('customize_a');
    // primer plano (la cámara del escaparate la lleva Game.js: aquí se acerca a mano) con panel oculto
    const close = async (n, alpha) => { await ev((alpha) => { const g = __av.game; document.getElementById('customize').style.visibility = 'hidden'; g.spin = 0; g.showCam.radius = 3.2; g.showCam.beta = 1.3; g.showCam.alpha = alpha; g.showCam.target.y = g.showCam.target.y; }, alpha); await sleep(500); await shot(n); await ev(() => { document.getElementById('customize').style.visibility = ''; }); };
    await close('soldier_front', Math.PI / 2 + 0.2); await close('soldier_side', 0.2); await close('soldier_back', -Math.PI / 2 - 0.3);
    for (const [h, s, k] of [[1, 1, 1], [2, 2, 0]]) { await ev((h, s, k) => { const q = (x) => document.querySelectorAll(x); q('#customize .ch')[0].children[h].click(); q('#customize .ch')[1].children[s].click(); q('#customize .ch')[2].children[k].click(); }, h, s, k); await sleep(700); await shot(`customize_h${h}`); await close(`soldier_h${h}_front`, Math.PI / 2 + 0.3); await close(`soldier_h${h}_back`, -Math.PI / 2 + 0.3); }
    await ev(() => { document.querySelectorAll('#customize .ch')[0].children[0].click(); document.querySelectorAll('#customize .ch')[1].children[0].click(); document.querySelector('#customize .btn.pri').click(); }); await sleep(300);
  }
  await p.click('#bPractice'); await sleep(500);
  await ev(() => { __av.forceActive(true); __av.god = true; }); await sleep(2500);
  await ev(() => { const m = __av.me; m.c.position.set(-4, 0.2, -20); m.vx = m.vz = 0; __av.game.yaw = 0.3; __av.game.pitch = 0.02; }); await sleep(600);
  const wk = ['rifle', 'pistol', 'smg', 'carbine', 'shotgun', 'rail', 'launcher', 'arc'];
  if (!only || only === 'ads') for (const k of wk) {
    await ev((k) => { const g = __av.game; g.inv.slots[g.inv.cur] = { k, a: 6, r: 20, h: 0 }; g.vm.setWeapon(k, g.P[g.myId].lo, true); g.reloadT = 0; }, k); await sleep(400);
    await shot(`hip_${k}`);
    await p.mouse.down({ button: 'right' }); await sleep(900); await shot(`ads_${k}`);
    if (k === 'rail') { await sleep(400); await shot('ads_rail_b'); }
    await p.mouse.up({ button: 'right' }); await sleep(400);
  }
  if (!only || only === 'bots') {
    await ev(() => { const g = __av.game; g.inv.slots[g.inv.cur] = { k: 'rifle', a: 36, r: 100, h: 0 }; g.vm.setWeapon('rifle', g.P[g.myId].lo, true); });
    for (let i = 0; i < 3; i++) {
      await ev((i) => { const g = __av.game; g.bots.list.forEach((x) => { x.fireCd = 99; }); const b = g.bots.list[i], q = b.mv.c.position; g.me.c.position.set(q.x + 3.2, 0.2, q.z + 0.4); g.yaw = -Math.PI / 2 - 0.1; g.pitch = 0.08; }, i);
      await sleep(500); await shot(`bot_${i}`);
    }
  }
  console.log('errores:', errors.length ? errors.join('\n') : 'ninguno');
} finally { await browser.close(); server.kill(); }
