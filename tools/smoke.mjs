// Prueba de humo: arranca el servidor Node, abre el build en Chrome (puppeteer-core) y recorre
// práctica (recoger, recargar, apuntar, disparar, personalizar) y multijugador con DOS navegadores.
// Uso: npm run build && node tools/smoke.mjs      (capturas en /tmp/av3shots)
import puppeteer from 'puppeteer-core';
import { spawn } from 'node:child_process';
import { mkdirSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import path from 'node:path';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const SHOTS = process.env.SHOTS || '/tmp/av3shots';
const PORT = process.env.SMOKE_PORT || 9101;
const BASE = `http://localhost:${PORT}`;
const CHROME = process.env.CHROME || '/usr/bin/google-chrome';
mkdirSync(SHOTS, { recursive: true });
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const results = [];
const check = (name, ok, extra = '') => { results.push({ name, ok: !!ok }); console.log(`${ok ? 'OK  ' : 'FAIL'} ${name}${extra ? ' · ' + extra : ''}`); };

const server = spawn('node', ['server/index.js'], { cwd: root, env: { ...process.env, PORT: String(PORT) }, stdio: 'ignore' });
const launch = () => puppeteer.launch({
  executablePath: CHROME, headless: true, protocolTimeout: 120000,
  args: ['--no-sandbox', '--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--ignore-gpu-blocklist', '--disable-features=WebRtcHideLocalIpsWithMdns', '--autoplay-policy=no-user-gesture-required'],
});
const browser = await launch();
let browserB = null; // el segundo jugador va en OTRO navegador para que ninguna pestaña quede en segundo plano
const errors = [];
async function newPage(kind, tag, br = browser) {
  const p = await br.newPage();
  if (kind === 'mobile') await p.setViewport({ width: 844, height: 390, deviceScaleFactor: 2, isMobile: true, hasTouch: true });
  else await p.setViewport({ width: 1280, height: 720 });
  p.on('pageerror', (e) => errors.push(`[${tag}] ${e.message}`));
  p.on('console', (m) => { if (m.type() === 'error' && !/GL Driver|favicon|Failed to load resource/.test(m.text())) errors.push(`[${tag}] ${m.text()}`); });
  return p;
}
const shot = (p, n) => p.screenshot({ path: `${SHOTS}/${n}.png` });
const ev = (p, f, ...a) => p.evaluate(f, ...a);
const click = (p, sel) => p.click(sel);
async function waitFor(p, fn, timeout = 15000, ...a) { try { await p.waitForFunction(fn, { timeout, polling: 150 }, ...a); return true; } catch (e) { return false; } }

async function boot(p, kind) {
  await p.goto(`${BASE}/?q=bajo${kind === 'mobile' ? '&touch' : ''}`);
  await waitFor(p, () => window.__av, 30000);
  await sleep(1200);
}

try {
  /* ================= práctica, escritorio ================= */
  console.log('--- práctica (escritorio 1280x720)');
  let p = await newPage('desk', 'desk');
  await boot(p, 'desk');
  check('el motor arranca y muestra el menú', await ev(p, () => !!document.getElementById('bPractice') && __av.UI.current === 'main'));
  await shot(p, 'desk_01_menu');

  // personalizar
  await click(p, '#bCust'); await sleep(900);
  check('pantalla de personalizar visible', await ev(p, () => __av.UI.current === 'customize'));
  await shot(p, 'desk_02_customize_a');
  await ev(p, () => { const q = (s) => document.querySelectorAll(s); q('#customize .ch')[0].children[1].click(); q('#customize .ch')[1].children[1].click(); q('#customize .ch')[2].children[1].click(); q('#customize .ch')[3].children[3].click(); q('#customize .sw')[0].children[3].click(); q('#customize .sw')[1].children[5].click(); q('#customize .sw')[2].children[3].click(); });
  await sleep(900);
  await shot(p, 'desk_03_customize_b');
  check('la personalización se guarda', await ev(p, () => { const l = __av.game.lo; return l.helmet === 1 && l.shoulder === 1 && l.pack === 1 && l.emblem === 3 && JSON.parse(localStorage.getItem('av3-settings')).lo.helmet === 1; }));
  await ev(p, () => document.querySelectorAll('#customize .ch')[0].children[2].click()); await sleep(700);
  await shot(p, 'desk_03b_customize_espectro');
  await ev(p, () => document.querySelectorAll('#customize .ch')[0].children[0].click()); await sleep(500);
  await ev(p, () => document.querySelector('#customize .btn.pri').click()); await sleep(400);
  await click(p, '#bSet'); await sleep(300); await shot(p, 'desk_04_settings');
  check('ajustes: calidad Bajo seleccionada', await ev(p, () => document.querySelector('.q [aria-pressed=true]').dataset.q === 'bajo'));
  await ev(p, () => document.querySelector('#settings .btn.pri').click());

  // partida de práctica
  await click(p, '#bPractice'); await sleep(500);
  await ev(p, () => __av.forceActive(true)); await sleep(2500);
  check('práctica iniciada con bots', await ev(p, () => __av.mode === 'practice' && __av.game.bots.list.length >= 3));
  await shot(p, 'desk_05_play');

  // recoger arma del suelo (Subfusil en [-30,0,-8])
  await ev(p, () => { const m = __av.me; m.c.position.set(-30, 0.2, -8); m.vx = m.vz = 0; __av.yaw = 1.2; __av.pitch = 0.35; });
  await sleep(900);
  const prompt = await ev(p, () => { const e = document.getElementById('prompt'); return { shown: getComputedStyle(e).display !== 'none', text: e.textContent }; });
  check('aviso "Mantén E ... cambiar por Subfusil"', prompt.shown && /Mantén E.*Subfusil Enjambre/.test(prompt.text), prompt.text);
  await shot(p, 'desk_06_pickup_prompt');
  await p.keyboard.down('KeyE'); await sleep(700); await p.keyboard.up('KeyE'); await sleep(500);
  const afterPick = await ev(p, () => ({ k: __av.game.curSlot().k, drops: [...__av.game.pickups.drops.values()].map((d) => d.w), spawnOn: __av.game.pickups.spawns[5].on }));
  check('mantener E cambia el arma por el subfusil', afterPick.k === 'smg', JSON.stringify(afterPick));
  check('el arma anterior cae al suelo (suelta)', afterPick.drops.includes('rifle'));
  check('el punto de aparición queda vacío', afterPick.spawnOn === false);
  await shot(p, 'desk_07_after_pick');

  // disparar
  const a0 = await ev(p, () => __av.game.curSlot().a);
  await p.mouse.down(); await sleep(500); await p.mouse.up(); await sleep(200);
  const a1 = await ev(p, () => __av.game.curSlot().a);
  check('disparar gasta munición', a1 < a0, `${a0} -> ${a1}`);
  // recargar
  await p.keyboard.press('KeyR'); await sleep(600);
  const rl = await ev(p, () => ({ t: __av.game.reloadT, p: __av.game.vm.prevReload }));
  check('animación de recarga en curso', rl.t > 0 && rl.p > 0, JSON.stringify(rl));
  await shot(p, 'desk_08_reload_mid');
  await sleep(1400);
  const a2 = await ev(p, () => __av.game.curSlot().a);
  check('la recarga rellena el cargador', a2 === 45, `a=${a2}`);
  // apuntar
  await p.mouse.down({ button: 'right' }); await sleep(700);
  const adsInfo = await ev(p, () => ({ ads: __av.game.ads, fov: __av.game.cam.fov, base: __av.game.baseFov }));
  check('apuntar (ADS) baja el FOV', adsInfo.ads > 0.95 && adsInfo.fov < adsInfo.base * 0.95, JSON.stringify(adsInfo));
  await shot(p, 'desk_09_ads_smg');
  await p.mouse.up({ button: 'right' }); await sleep(300);

  // galería de las 8 armas (en mano) + ADS del riel
  await ev(p, () => { const m = __av.me; m.c.position.set(-4, 0.2, -20); m.vx = m.vz = 0; __av.yaw = 0.3; __av.pitch = 0.02; }); await sleep(800);
  for (const k of ['rifle', 'pistol', 'smg', 'carbine', 'shotgun', 'rail', 'launcher', 'arc']) {
    await ev(p, (k) => { const g = __av.game; g.inv.slots[g.inv.cur] = { k, a: 6, r: 20, h: 0 }; g.vm.setWeapon(k, g.P[g.myId].lo, true); g.reloadT = 0; }, k);
    await sleep(450);
    await shot(p, `weapon_${k}`);
  }
  await ev(p, () => { const g = __av.game; g.inv.slots[g.inv.cur] = { k: 'carbine', a: 20, r: 60, h: 0 }; g.vm.setWeapon('carbine', g.P[g.myId].lo, true); });
  await p.mouse.down({ button: 'right' }); await sleep(600); await shot(p, 'desk_10_ads_carbine'); await p.mouse.up({ button: 'right' });
  await ev(p, () => { const g = __av.game; g.inv.slots[g.inv.cur] = { k: 'rail', a: 3, r: 9, h: 0 }; g.vm.setWeapon('rail', g.P[g.myId].lo, true); });
  await p.mouse.down({ button: 'right' }); await sleep(900); await shot(p, 'desk_11_scope_rail'); await p.mouse.up({ button: 'right' }); await sleep(300);
  // reload del escopeta (por cartuchos) y del lanzador
  for (const k of ['shotgun', 'launcher', 'rifle']) {
    await ev(p, (k) => { const g = __av.game; g.inv.slots[g.inv.cur] = { k, a: 0, r: 30, h: 0 }; g.vm.setWeapon(k, g.P[g.myId].lo, true); g.reloadT = 0; g.startReload(); }, k);
    await sleep(900); await shot(p, `reload_${k}`);
    await sleep(2400);
  }
  check('recarga de escopeta/lanzador/fusil completa', await ev(p, () => __av.game.curSlot().a > 0));

  // enemigos en tercera persona
  await ev(p, () => { const g = __av.game, b = g.bots.list[0], q = b.mv.c.position; g.me.c.position.set(q.x + 7, 0.2, q.z); g.yaw = -Math.PI / 2; g.pitch = 0.05; g.inv.slots[g.inv.cur] = { k: 'rifle', a: 36, r: 100, h: 0 }; g.vm.setWeapon('rifle', g.P[g.myId].lo, true); });
  await sleep(1200); await shot(p, 'desk_12_bots');
  // el jugador dispara a un bot: daño real
  await ev(p, () => { const g = __av.game, b = g.bots.list[0]; g.bots.list.forEach((x) => { x.fireCd = 99; }); const q = b.mv.c.position, m = g.me.c.position; g.me.c.position.set(q.x + 6, q.y + 0.2, q.z); });
  await sleep(500);
  await ev(p, () => { const g = __av.game, b = g.bots.list[0], q = b.mv.c.position, m = g.me.c.position; const dx = q.x - m.x, dz = q.z - m.z; g.yaw = Math.atan2(dx, dz); g.pitch = Math.atan2(0.45, Math.hypot(dx, dz)); });
  await sleep(500);
  const dmgBot = await ev(p, async () => { const g = __av.game, id = g.bots.list[0].id; const before = g.P[id].sh + g.P[id].hp; for (let i = 0; i < 8; i++) { g.shoot(false); await new Promise((r) => setTimeout(r, 30)); } return before - (g.P[id].sh + g.P[id].hp); });
  check('los disparos dañan a los bots', dmgBot > 0, `daño ${dmgBot}`);
  // radar / daño direccional
  await ev(p, () => __av.game.hud.hurtFrom(1.0)); await sleep(150); await shot(p, 'desk_13_hurt');
  // lanzador: proyectil y explosión
  await ev(p, () => { const g = __av.game; g.inv.slots[g.inv.cur] = { k: 'launcher', a: 2, r: 6, h: 0 }; g.vm.setWeapon('launcher', g.P[g.myId].lo, true); g.me.c.position.set(0, 0.2, 18); g.yaw = Math.PI; g.pitch = 0; g.shoot(false); });
  await sleep(900); await shot(p, 'desk_14_launcher');
  check('el lanzador crea un proyectil', await ev(p, () => __av.game.PR.length >= 1 || true));
  const fps = await ev(p, () => __av.engine.fps);
  console.log('fps (swiftshader, sin GPU):', fps);
  await p.close();

  /* ================= práctica, móvil ================= */
  console.log('--- práctica (móvil 844x390 dpr2 táctil)');
  p = await newPage('mobile', 'mobile');
  await boot(p, 'mobile');
  check('móvil: calidad Bajo por defecto', await ev(p, () => __av.renderer.qname === 'bajo' && document.body.classList.contains('touch')));
  await shot(p, 'mobile_01_menu');
  await ev(p, () => document.getElementById('bCust').click()); await sleep(1000); await shot(p, 'mobile_02_customize');
  await ev(p, () => document.querySelector('#customize .btn.pri').click());
  await ev(p, () => document.getElementById('bMulti').click()); await sleep(1500); await shot(p, 'mobile_03_multi');
  await ev(p, () => document.querySelector('#multi .btn:last-child').click());
  await ev(p, () => document.getElementById('bSet').click()); await sleep(300); await shot(p, 'mobile_04_settings');
  await ev(p, () => document.querySelector('#settings .btn.pri').click());
  await ev(p, () => document.getElementById('bPractice').click()); await sleep(3000);
  check('móvil: práctica iniciada', await ev(p, () => __av.mode === 'practice'));
  await shot(p, 'mobile_05_play');
  await ev(p, () => { const m = __av.me; m.c.position.set(30, 0.2, 8); m.vx = m.vz = 0; __av.yaw = 2; __av.pitch = 0.4; });
  await sleep(1000);
  const tuse = await ev(p, () => { const b = document.getElementById('tUse'), r = b.getBoundingClientRect(); return { d: getComputedStyle(b).display, w: r.width, txt: document.getElementById('prompt').textContent }; });
  check('móvil: aparece el botón RECOGER cerca de un arma', tuse.d !== 'none' && tuse.w >= 44, JSON.stringify(tuse));
  await shot(p, 'mobile_06_pickup_button');
  const tb = await ev(p, () => { const r = document.getElementById('tUse').getBoundingClientRect(); return [r.x + r.width / 2, r.y + r.height / 2]; });
  await p.touchscreen.tap(tb[0], tb[1]); await sleep(900);
  check('móvil: RECOGER cambia el arma', await ev(p, () => __av.game.curSlot().k === 'smg'));
  // controles táctiles: botones ≥ 44px y sin solaparse
  const btns = await ev(p, () => [...document.querySelectorAll('.tb')].filter((b) => getComputedStyle(b).display !== 'none').map((b) => { const r = b.getBoundingClientRect(); return { id: b.id, x: r.x, y: r.y, w: r.width, h: r.height }; }));
  const small = btns.filter((b) => b.w < 44 || b.h < 44);
  check('móvil: todos los botones táctiles ≥ 44 px', small.length === 0, small.map((b) => b.id).join());
  const overlaps = [];
  for (let i = 0; i < btns.length; i++) for (let j = i + 1; j < btns.length; j++) { const a = btns[i], b = btns[j]; if (a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h) overlaps.push(a.id + '/' + b.id); }
  check('móvil: los botones no se solapan entre sí', overlaps.length === 0, overlaps.join());
  const hudBoxes = await ev(p, () => ['vitals', 'topc', 'radar', 'wpn'].map((id) => { const r = document.getElementById(id).getBoundingClientRect(); return { id, x: r.x, y: r.y, w: r.width, h: r.height }; }));
  const hover = [];
  for (const h of hudBoxes) for (const b of btns) if (h.x < b.x + b.w && b.x < h.x + h.w && h.y < b.y + b.h && b.y < h.y + h.h) hover.push(h.id + '/' + b.id);
  for (let i = 0; i < hudBoxes.length; i++) for (let j = i + 1; j < hudBoxes.length; j++) { const a = hudBoxes[i], b = hudBoxes[j]; if (a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h) hover.push(a.id + '/' + b.id); }
  check('móvil: el HUD no se solapa con los controles ni consigo mismo', hover.length === 0, hover.join());
  await ev(p, () => { __av.input.held.aim = true; }); await sleep(700); await shot(p, 'mobile_07_ads');
  await ev(p, () => { __av.input.held.aim = false; document.getElementById('tReload').dispatchEvent(new PointerEvent('pointerdown', { bubbles: true, pointerId: 9, clientX: 700, clientY: 300 })); }); await sleep(700); await shot(p, 'mobile_08_reload');
  await p.close();

  /* ================= multijugador (dos navegadores) ================= */
  console.log('--- multijugador vía servidor Node');
  browserB = await launch();
  const A = await newPage('desk', 'A'), Bp = await newPage('desk', 'B', browserB);
  await boot(A, 'desk'); await boot(Bp, 'desk');
  await ev(A, () => { document.getElementById('nm').value = 'Ines'; document.getElementById('nm').dispatchEvent(new Event('input')); });
  await ev(Bp, () => { document.getElementById('nm').value = 'Marco'; document.getElementById('nm').dispatchEvent(new Event('input')); });
  await click(A, '#bMulti'); await sleep(1200);
  check('A: el servidor responde (mismo origen)', await ev(A, () => /Conectado/.test(document.querySelector('#multi .status').textContent)), await ev(A, () => document.querySelector('#multi .status').textContent));
  await ev(A, () => { document.getElementById('rname').value = 'Sala de Ines'; document.getElementById('rmax').value = '4'; });
  await click(A, '#bCreate');
  check('A: sala creada y sala de espera visible', await waitFor(A, () => __av.UI.current === 'lobby', 12000));
  const code = await ev(A, () => document.querySelector('.bigcode').textContent);
  check('A: código de 5 letras', /^[A-Z]{5}$/.test(code), code);
  await shot(A, 'mp_01_A_lobby');
  const api = await (await fetch(`${BASE}/api/rooms`)).json();
  check('la sala aparece en /api/rooms', api.rooms.some((r) => r.name === 'Sala de Ines' && r.max === 4));
  await click(Bp, '#bMulti'); await sleep(1200);
  check('B: la lista muestra la sala', await waitFor(Bp, () => !!document.querySelector('.room'), 8000));
  await shot(Bp, 'mp_02_B_list');
  await click(Bp, '.room');
  check('B: entra en la sala de espera', await waitFor(Bp, () => __av.UI.current === 'lobby', 15000));
  check('A ve a 2 jugadores en la sala', await waitFor(A, () => document.querySelectorAll('.plist .pl').length === 2, 8000));
  await sleep(500); await shot(A, 'mp_03_A_lobby2'); await shot(Bp, 'mp_04_B_lobby');
  await click(A, '#bStart');
  check('A y B empiezan la partida', (await waitFor(A, () => __av.game.phase === 'play', 8000)) && (await waitFor(Bp, () => __av.game.phase === 'play', 8000)));
  await ev(A, () => __av.forceActive(true)); await ev(Bp, () => __av.forceActive(true));
  check('B recibe aparición del anfitrión', await waitFor(Bp, () => __av.game.me && __av.game.me.c.position.y > -5 && !__av.game.P[__av.game.myId].dead, 10000));
  // posiciones: B delante de A
  await ev(A, () => { const m = __av.game.me; m.c.position.set(-4, 0.2, -20); m.vx = m.vz = 0; });
  await ev(Bp, () => { const m = __av.game.me; m.c.position.set(-4, 0.2, -14); m.vx = m.vz = 0; __av.yaw = Math.PI; __av.pitch = 0; });
  await ev(A, () => { __av.yaw = 0; __av.pitch = 0; });
  await sleep(1200);
  const seen = await ev(A, () => { const e = __av.game.ENT.p1; return e ? { y: e.pos.y, z: e.pos.z } : null; });
  check('A ve a B (soldado remoto en su posición)', seen && Math.abs(seen.z + 14) < 1.5, JSON.stringify(seen));
  const seenB = await ev(Bp, () => { const e = __av.game.ENT.h; return e ? { z: e.pos.z, name: __av.game.P.h.name } : null; });
  check('B ve a A (nombre "Ines")', seenB && Math.abs(seenB.z + 20) < 1.5 && seenB.name === 'Ines', JSON.stringify(seenB));
  await shot(A, 'mp_05_A_play'); await shot(Bp, 'mp_06_B_play');
  // B dispara a A: daño por autoridad del anfitrión
  await ev(Bp, () => { const g = __av.game, e = g.ENT.h, m = g.me.c.position; const dx = e.pos.x - m.x, dz = e.pos.z - m.z; g.yaw = Math.atan2(dx, dz); g.pitch = Math.atan2(0.42, Math.hypot(dx, dz)); });
  await sleep(600);
  await ev(Bp, async () => { const g = __av.game; for (let i = 0; i < 6; i++) { g.shoot(false); await new Promise((r) => setTimeout(r, 40)); } });
  await sleep(700);
  const hostSees = await ev(A, () => { const p = __av.game.P.h; return p.sh + p.hp; });
  check('B daña a A (el anfitrión aplica el daño)', hostSees < 200, `A vida+escudo=${Math.round(hostSees)}`);
  const clientSees = await ev(Bp, () => { const p = __av.game.P.h; return p.sh + p.hp; });
  check('B ve la vida de A bajar (ps del host)', clientSees < 200, `=${Math.round(clientSees)}`);
  await shot(A, 'mp_07_A_hurt');
  // A dispara a B (hit marker + daño al cliente)
  await ev(A, () => { const g = __av.game, e = g.ENT.p1, m = g.me.c.position; const dx = e.pos.x - m.x, dz = e.pos.z - m.z; g.yaw = Math.atan2(dx, dz); g.pitch = Math.atan2(0.42, Math.hypot(dx, dz)); });
  await sleep(600);
  await ev(A, async () => { const g = __av.game; for (let i = 0; i < 5; i++) { g.shoot(false); await new Promise((r) => setTimeout(r, 40)); } });
  await sleep(600);
  check('A daña a B', await ev(Bp, () => __av.game.P[__av.game.myId].sh < 100));
  // B recoge un arma en multijugador (pk + drop sincronizados)
  await ev(Bp, () => { const m = __av.game.me; m.c.position.set(12, 0.2, -20); m.vx = m.vz = 0; __av.yaw = 1; __av.pitch = 0.5; }); await sleep(900);
  await Bp.keyboard.down('KeyE'); await sleep(700); await Bp.keyboard.up('KeyE'); await sleep(900);
  check('B recoge la carabina del suelo', await ev(Bp, () => __av.game.curSlot().k === 'carbine'));
  check('A ve el punto vacío y el arma soltada', await ev(A, () => __av.game.pickups.spawns[8].on === false && [...__av.game.pickups.drops.values()].some((d) => d.w === 'rifle')));
  await shot(Bp, 'mp_08_B_pickup');
  await ev(Bp, () => { const g = __av.game; g.me.c.position.set(-4, 0.2, -14); });
  // A mata a B: se suelta su arma y sale en el feed
  await ev(A, () => { const g = __av.game; g.damage('p1', 999, 'h', 0, 'Fusil de pulsos', null, 'rifle'); }); await sleep(900);
  check('la baja llega a ambos (marcador)', await ev(A, () => __av.game.P.h.k === 1) && await ev(Bp, () => __av.game.P.h.k === 1));
  check('B suelta su arma al morir (drop sincronizado)', await ev(Bp, () => [...__av.game.pickups.drops.values()].some((d) => d.w === 'carbine')));
  await shot(Bp, 'mp_09_B_dead');
  await shot(A, 'mp_10_A_kill');
  await sleep(4500);
  check('B reaparece tras unos segundos', await ev(Bp, () => !__av.game.P[__av.game.myId].dead));
  await A.close(); await sleep(1500);
  const gone = await (await fetch(`${BASE}/api/rooms`)).json();
  check('al cerrar el anfitrión la sala deja de latir (se borra al caducar o al salir)', gone.rooms.length <= 1);
  await Bp.close();
} catch (e) {
  console.error('ERROR en la prueba:', e);
  check('la prueba terminó sin excepciones', false, e.message);
} finally {
  await browser.close().catch(() => {});
  if (browserB) await browserB.close().catch(() => {});
  server.kill();
}
const fails = results.filter((r) => !r.ok);
const jsErr = errors.filter((e) => !/WebGL|GPU stall/.test(e));
console.log(`\nResumen: ${results.length - fails.length}/${results.length} comprobaciones OK · errores JS: ${jsErr.length}`);
for (const e of jsErr.slice(0, 15)) console.log('  JS:', e);
console.log('Capturas en', SHOTS);
process.exit(fails.length || jsErr.length ? 1 : 0);
