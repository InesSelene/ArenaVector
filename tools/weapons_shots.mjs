// Capturas de armas: hip/ADS de las 8 armas, armero, recargas, granada. Uso: node tools/weapons_shots.mjs [ads|hip|armory|reload|gren] [arma]
import puppeteer from 'puppeteer-core';
import { spawn } from 'node:child_process';
import { mkdirSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import path from 'node:path';
const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const SHOTS = process.env.SHOTS || '/tmp/wshots', PORT = process.env.SHOT_PORT || 9103, BASE = `http://localhost:${PORT}`;
mkdirSync(SHOTS, { recursive: true });
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const only = process.argv[2] || '', onlyW = process.argv[3] || '';
const server = spawn('node', ['server/index.js'], { cwd: root, env: { ...process.env, PORT: String(PORT) }, stdio: 'ignore' });
const browser = await puppeteer.launch({ executablePath: '/usr/bin/google-chrome', headless: true, protocolTimeout: 180000, args: ['--no-sandbox', '--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--ignore-gpu-blocklist', '--autoplay-policy=no-user-gesture-required'] });
const errors = [];
try {
  await sleep(800);
  const p = await browser.newPage(); await p.setViewport({ width: +(process.env.VW || 1280), height: +(process.env.VH || 720), deviceScaleFactor: +(process.env.DPR || 1), isMobile: !!process.env.MOB, hasTouch: !!process.env.MOB });
  p.on('pageerror', (e) => errors.push(e.message)); p.on('console', (m) => { if (m.type() === 'error' && !/GL Driver|favicon|Failed to load/.test(m.text())) errors.push(m.text()); });
  await p.goto(`${BASE}/?q=${process.env.Q || 'medio'}`); await p.waitForFunction(() => window.__av, { timeout: 30000 }); await sleep(1200);
  const ev = (f, ...a) => p.evaluate(f, ...a);
  const shot = (n) => p.screenshot({ path: `${SHOTS}/${n}.png` });
  const wk = ['rifle', 'pistol', 'smg', 'carbine', 'shotgun', 'rail', 'launcher', 'arc'].filter((k) => !onlyW || k === onlyW);
  if (only === 'armory') {
    await ev(() => __av.game.openArmory()); await sleep(900); await shot('armory_home');
    if (!process.env.NOHOME) { await ev(() => __av.game.armory.openPick('p')); await sleep(500); await shot('armory_pick'); await ev(() => __av.game.armory.setView('home')); }
    await ev(() => __av.game.armory.openBench('p', 'rifle')); await sleep(1500); await shot('armory_a');
    if (process.env.CFG) { await ev((c) => { __av.game.armory.setCfg(JSON.parse(c)); }, process.env.CFG); await sleep(1200); await shot('armory_b'); }
    // una captura por arma (con CFG si se define y el arma lo admite)
    if (onlyW || process.env.ALL) for (const k of wk) { await ev((k) => __av.game.armory.pick(k), k); await sleep(700); if (process.env.CFG) { await ev((c) => __av.game.armory.setCfg(JSON.parse(c)), process.env.CFG); await sleep(500); } await shot(`armory_${k}`); }
    console.log('errores:', errors.length ? errors.join('\n') : 'ninguno'); throw 0;
  }
  await ev(() => document.getElementById('bPractice').click()); await sleep(800);
  await ev(() => { __av.forceActive(true); __av.god = true; }); await p.waitForFunction(() => window.__av.me, { timeout: 60000 }); await sleep(1500);
  if (errors.length) console.log('ERR', errors.join(' / '));
  await ev(() => { const m = __av.me; m.c.position.set(-4, 0.2, -20); m.vx = m.vz = 0; __av.game.yaw = 0.3; __av.game.pitch = 0.02; }); await sleep(600);
  const setW = (k, a = 6) => ev((k, a) => { const g = __av.game; g.inv.slots[g.inv.cur] = { k, a, r: 20, h: 0 }; g.vm.setWeapon(k, g.P[g.myId].lo, true, g.cfgFor ? g.cfgFor(k) : undefined); g.reloadT = 0; }, k, a);
  if (only === 'muzzle') {
    for (const k of wk) for (const mode of ['hip', 'ads']) {
      if (process.env.CFG) await ev((k, c) => { localStorage.setItem('av3-armory', JSON.stringify({ [k]: JSON.parse(c) })); __av.game.WA = {}; }, k, process.env.CFG);
      await setW(k, 30); await sleep(300);
      if (mode === 'ads') { await p.mouse.down({ button: 'right' }); await sleep(900); }
      await ev(() => { const g = __av.game; g.fireT = 0; const up = g.fx.update.bind(g.fx); g.vm.flashT = 1e9; g.vm.kick(); g.vm.flashT = 1e9; g.shoot(false); up(0.012); g.fx.update = () => {}; });
      await sleep(250); await shot(`muzzle_${k}_${mode}`);
      await ev(() => { const g = __av.game; delete g.fx.update; g.vm.flashT = 0; g.vm.flash.isVisible = false; });
      if (mode === 'ads') { await p.mouse.up({ button: 'right' }); await sleep(300); }
    }
    console.log('errores:', errors.length ? errors.join('\n') : 'ninguno'); throw 0;
  }
  if (!only || only === 'ads' || only === 'hip') for (const k of wk) {
    await setW(k); await sleep(400);
    if (only !== 'ads') await shot(`hip_${k}`);
    if (only !== 'hip') { await p.mouse.down({ button: 'right' }); await sleep(900); await shot(`ads_${k}`); await p.mouse.up({ button: 'right' }); await sleep(400); }
  }
  if (only === 'optics') for (const o of (process.env.OPTICS || 'holo,red,acog,scope4,iron').split(',')) {
    await ev((o, k) => { localStorage.setItem('av3-armory', JSON.stringify({ [k]: { optic: o } })); __av.game.WA = {}; }, o, onlyW || 'rifle');
    await setW(onlyW || 'rifle'); await sleep(400); await shot(`optic_${o}_hip`);
    await p.mouse.down({ button: 'right' }); await sleep(1000); await shot(`optic_${o}_ads`); await p.mouse.up({ button: 'right' }); await sleep(400);
  }
  if (!only || only === 'reload') for (const k of (onlyW ? wk : ['pistol', 'rifle', 'smg', 'carbine', 'shotgun', 'rail', 'launcher', 'arc'])) for (const f of [0.25, 0.5, 0.75]) {
    await setW(k, 0); await sleep(150);
    // congela el progreso de la recarga en f: reloadT decrece una cantidad despreciable
    await ev((f) => { const g = __av.game; g.reloadPart = false; g.reloadDur = 1e9; g.reloadT = 1e9 * (1 - f); }, f); await sleep(350);
    await shot(`reload_${k}_${Math.round(f * 100)}`);
    await ev(() => { __av.game.reloadT = 0; }); await sleep(250);
  }
  if (only === 'boom') {
    // secuencia de la explosión a 0/0.1/0.3/0.8/1.5 s: el bucle del juego deja de avanzar fx y se avanza a mano con pasos de 1/60
    await ev((y) => { const g = __av.game; g.yaw = y; g.pitch = -0.12; g.shake = 0; }, +(process.env.YAW || 0.3));
    const D = +(process.env.DIST || 9);
    await ev((D) => { const g = __av.game, B = g.cam.position.constructor, d = g.cam.getDirection(new B(0, 0, 1)), c = g.cam.globalPosition.add(d.scale(D)); c.y = 0.3; const up = g.fx.update.bind(g.fx); g.fx.update = () => {}; window.__up = up; g.boomAt(c, 6); }, D);
    let t = 0;
    for (const T of [0, 0.1, 0.3, 0.8, 1.5]) {
      await ev((a, b) => { for (let x = a; x < b - 1e-6; x += 1 / 60) window.__up(1 / 60); }, t, T); t = T; await sleep(250); await shot(`boom_${String(T).replace('.', '_')}`);
    }
    console.log('errores:', errors.length ? errors.join('\n') : 'ninguno'); throw 0;
  }
  if (!only || only === 'gren') {
    await setW('rifle', 30);
    await ev(() => { const g = __av.game; g.grenades = 3; g.yaw = 0.3; g.pitch = -0.1; g.throwMine(); }); await sleep(500); await shot('gren_throw');
    await sleep(900);
    // explosión cercana y visible: una granada a 7 m delante con mecha corta
    await ev(() => { const g = __av.game, B = g.cam.position.constructor, d = g.cam.getDirection(new B(0, 0, 1)), o = g.cam.globalPosition.add(d.scale(7)); o.y = 1.2; g.throwGrenade(g.myId, o, new B(0, 0, 0)); g.GR[g.GR.length - 1].t = 0.25; }); await sleep(180); await shot('gren_pre');
    await sleep(130); await shot('gren_boom'); await sleep(250); await shot('gren_boom2'); await sleep(500); await shot('gren_smoke');
  }
  console.log('errores:', errors.length ? errors.join('\n') : 'ninguno');
} catch (e) { if (e) console.error(e); } finally { await browser.close(); server.kill(); }
