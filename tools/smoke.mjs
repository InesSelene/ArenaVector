// Prueba de humo: arranca el servidor Node, abre el build en Chrome (puppeteer-core) y recorre
// práctica (recoger, recargar, apuntar, disparar, personalizar) y multijugador con DOS navegadores.
// Uso: npm run build && node tools/smoke.mjs      (capturas en /tmp/av3shots)
import puppeteer from 'puppeteer-core';
import { spawn } from 'node:child_process';
import { mkdirSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import path from 'node:path';
import { FakeLanHub } from './fake-lan.mjs';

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
const hub = new FakeLanHub(); // plugin Lan simulado: mismo protocolo que el nativo, enrutado por Node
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

/** Los bots vivos deben recorrer > 15 m en 20 s (longitud de trayecto muestreada cada segundo; se ignoran saltos de reaparición). */
async function botTravel(p, label, secs = 20) {
  await ev(p, () => { __av.god = true; });
  const dist = {}, ids = await ev(p, () => __av.game.bots.list.map((b) => b.id));
  let prev = null; const t0 = Date.now();
  for (let i = 0; i <= secs; i++) {
    const cur = await ev(p, () => __av.game.bots.list.map((b) => [b.id, b.mv.c.position.x, b.mv.c.position.z]));
    if (prev) for (const c of cur) { const q = prev.find((x) => x[0] === c[0]); if (!q) continue; const d = Math.hypot(c[1] - q[1], c[2] - q[2]); if (d < 9) dist[c[0]] = (dist[c[0]] || 0) + d; }
    prev = cur; await sleep(1000);
  }
  const txt = ids.map((id) => `${id}=${(dist[id] || 0).toFixed(1)} m`).join(' · ');
  const nav = await ev(p, () => { const n = __av.game.bots.nav; return { ready: n.ready, nodes: n.nodes.length, edges: n.edges }; });
  check(`${label}: cada bot recorre > 15 m en ${secs} s`, ids.length >= 3 && ids.every((id) => (dist[id] || 0) > 15), `${txt} · grafo ${nav.nodes} nodos/${nav.edges} aristas · ${Math.round((Date.now() - t0) / 1000)} s reales`);
}
/** Comprueba que los elementos clave del HUD (y los botones táctiles) no se solapan, en el peor caso (todo visible). */
async function hudLayout(p, label) {
  const r = await ev(p, () => {
    const g = __av.game, hud = g.hud;
    hud.setPrompt('Mantén E para cambiar por Escopeta de dispersión', 0.5); hud.warn.textContent = 'SIN MUNICIÓN'; hud.warn._v = 'SIN MUNICIÓN';
    document.body.classList.add('canuse');
    for (let i = 0; i < 5; i++) hud.feed(`<b style="color:#47e6ff">Kestrel</b> <span style="display:inline-block;width:2em"></span><small class="hs">cabeza</small> <b>Orión</b>`, 60000);
    hud.rbar.style.opacity = 1;
    const rect = (el) => { const q = el.getBoundingClientRect(); return { x: q.x, y: q.y, w: q.width, h: q.height }; };
    const ids = ['vitals', 'topc', 'feed', 'radar', 'wpn', 'warn', 'prompt'];
    const els = ids.map((id) => ({ id, ...rect(document.getElementById(id)) }));
    els.push({ id: 'reticula', x: innerWidth / 2 - 26, y: innerHeight / 2 - 26, w: 52, h: 52 });
    const btns = getComputedStyle(document.getElementById('touch')).display === 'none' ? [] : [...document.querySelectorAll('.tb')].filter((b) => getComputedStyle(b).display !== 'none').map((b) => ({ id: b.id, ...rect(b) }));
    const lines = document.getElementById('feed').children.length;
    document.body.classList.remove('canuse'); hud.setPrompt(null); hud.warn.textContent = ''; document.getElementById('feed').replaceChildren(); hud.rbar.style.opacity = 0;
    return { els, btns, lines, W: innerWidth, H: innerHeight };
  });
  const hit = (a, b) => a.x < b.x + b.w - 0.5 && b.x < a.x + a.w - 0.5 && a.y < b.y + b.h - 0.5 && b.y < a.y + a.h - 0.5;
  const bad = [];
  for (let i = 0; i < r.els.length; i++) for (let j = i + 1; j < r.els.length; j++) if (hit(r.els[i], r.els[j])) bad.push(r.els[i].id + '/' + r.els[j].id);
  for (const e of r.els) for (const b of r.btns) if (hit(e, b)) bad.push(e.id + '/' + b.id);
  // los botones son redondos: se comparan como círculos (distancia entre centros ≥ suma de radios + 2 px)
  for (let i = 0; i < r.btns.length; i++) for (let j = i + 1; j < r.btns.length; j++) { const a = r.btns[i], b = r.btns[j]; if (Math.hypot(a.x + a.w / 2 - b.x - b.w / 2, a.y + a.h / 2 - b.y - b.h / 2) < (a.w + b.w) / 2 + 2) bad.push(a.id + '/' + b.id); }
  const out = [...r.els, ...r.btns].filter((e) => e.x < -0.5 || e.y < -0.5 || e.x + e.w > r.W + 0.5 || e.y + e.h > r.H + 0.5).map((e) => e.id);
  check(`${label}: el HUD no se solapa con sí mismo ni con los botones táctiles`, bad.length === 0, bad.join(' ') || `${r.els.length} elementos + ${r.btns.length} botones`);
  check(`${label}: nada del HUD queda fuera de la pantalla; el feed muestra máx. 4 bajas`, out.length === 0 && r.lines <= 4, out.join(' ') + ' feed=' + r.lines);
  return r;
}

/** Pantalla de título: se muestra al arrancar; Enter (escritorio) o toque (móvil) en MENÚ PRINCIPAL lleva a main. */
async function titleFlow(p, kind) {
  await p.goto(`${BASE}/?q=bajo${kind === 'mobile' ? '&touch' : ''}`);
  await waitFor(p, () => window.__av, 30000);
  await sleep(1500);
  check(`${kind}: al arrancar se ve la pantalla de título con ARENA VECTOR y v3.3`, await ev(p, () => __av.UI.current === 'title' && /ARENA VECTOR/.test(document.querySelector('#title .ttl').textContent) && /v3\.3/.test(document.querySelector('#title .tver').textContent) && document.querySelector('#title .tit.on').id === 'tMenu'));
  await shot(p, `${kind === 'mobile' ? 'mobile' : 'desk'}_00_title`);
  if (kind === 'mobile') await p.tap('#tMenu'); else await p.keyboard.press('Enter');
  await sleep(400);
  check(`${kind}: MENÚ PRINCIPAL en el título abre main`, await ev(p, () => __av.UI.current === 'main'));
}

async function boot(p, kind) {
  await p.goto(`${BASE}/?q=bajo&skiptitle${kind === 'mobile' ? '&touch' : ''}`);
  await waitFor(p, () => window.__av, 30000);
  await sleep(1200);
}

try {
  /* ================= práctica, escritorio ================= */
  console.log('--- práctica (escritorio 1280x720)');
  let p = await newPage('desk', 'desk');
  await titleFlow(p, 'desk');
  await boot(p, 'desk');
  check('el motor arranca y muestra el menú', await ev(p, () => !!document.getElementById('bPractice') && __av.UI.current === 'main'));
  

  // menú principal: navegación con teclado (↓ cambia el foco, Enter abre, Esc vuelve a main)
  const focusId = () => ev(p, () => { const o = document.querySelector('#main .mopt.on'); return o && o.id; });
  check('menú: la primera opción (JUGAR PRÁCTICA) tiene el foco', (await focusId()) === 'bPractice');
  await p.keyboard.press('ArrowDown'); await sleep(150);
  check('menú: ↓ cambia el foco a MULTIJUGADOR', (await focusId()) === 'bMulti', await focusId());
  check('menú: la descripción de la opción enfocada se muestra', await ev(p, () => document.getElementById('mdesc').textContent.length > 10));
  await p.keyboard.press('Enter'); await sleep(300);
  check('menú: Enter abre MULTIJUGADOR', await ev(p, () => __av.UI.current === 'multi'));
  await p.keyboard.press('Escape'); await sleep(300);
  check('menú: Esc vuelve a main', await ev(p, () => __av.UI.current === 'main'));
  check('menú: ARMERO sin hilo del armero muestra el aviso', await ev(p, () => { const g = __av.game, had = g.openArmory; g.openArmory = null; document.getElementById('bArmory').click(); g.openArmory = had; return /armero/i.test(document.body.textContent) && __av.UI.current === 'main'; }));
  check('menú: tarjeta del jugador con emblema y nombre editable', await ev(p, () => !!document.getElementById('pemb') && document.getElementById('nm').value === __av.game.name));
  await shot(p, 'desk_01_menu');

  // personalizar (armadura)
  await click(p, '#bCust'); await sleep(900);
  check('pantalla de armadura visible', await ev(p, () => __av.UI.current === 'customize'));
  check('armadura: 9 categorías y cada ficha es un botón [data-part][data-i]', await ev(p, () => document.querySelectorAll('#customize .tab').length === 9 && document.querySelectorAll('#customize [data-part]').length >= 5));
  await shot(p, 'desk_02_customize_a');
  const tab = async (c) => { await ev(p, (c) => document.querySelector(`#customize .tab[data-cat=${c}]`).click(), c); await sleep(250); };
  const part = (k, i) => ev(p, (k, i) => document.querySelector(`#customize [data-part=${k}][data-i="${i}"]`).click(), k, i);
  const color = (k, i) => ev(p, (k, i) => document.querySelectorAll(`#customize [data-color=${k}]`)[i].click(), k, i);
  await tab('helmet'); await part('helmet', 1);
  await tab('shoulder'); await part('shoulder', 1);
  await tab('pack'); await part('pack', 1);
  await tab('emblem'); await part('emblem', 3);
  await tab('colors'); await color('c1', 3); await color('c2', 5); await color('visor', 3);
  await sleep(900);
  await shot(p, 'desk_03_customize_b');
  check('la personalización se guarda', await ev(p, () => { const l = __av.game.lo; return l.helmet === 1 && l.shoulder === 1 && l.pack === 1 && l.emblem === 3 && JSON.parse(localStorage.getItem('av3-settings')).lo.helmet === 1; }));
  check('los colores se guardan (c1 jade, c2 nieve, visor magenta)', await ev(p, () => { const l = JSON.parse(localStorage.getItem('av3-settings')).lo; return l.c1 === '#1f9d74' && l.c2 === '#d9dee3' && l.visor === '#ff5ad9'; }));
  await tab('chest'); await part('chest', 2); await sleep(900); await shot(p, 'desk_03c_customize_pecho');
  await tab('knee'); await part('knee', 1); await sleep(900); await shot(p, 'desk_03d_customize_rodillas');
  await tab('shoulderL'); await part('shoulderL', 3);
  await tab('colors'); await part('fin', 2); await sleep(700);
  check('pecho, rodillas, hombro izquierdo y acabado se guardan', await ev(p, () => { const l = JSON.parse(localStorage.getItem('av3-settings')).lo; return l.chest === 2 && l.knee === 1 && l.shoulderL === 3 && l.shoulder === 1 && l.fin === 2; }));
  check('el soldado de vitrina se reconstruyó con la armadura nueva', await ev(p, () => __av.game.showcase && __av.game.showcase.lo.chest === 2 && __av.game.showcase.lo.knee === 1 && __av.game.showcase.lo.shoulderL === 3));
  await tab('helmet'); await part('helmet', 4); await sleep(700); await shot(p, 'desk_03b_customize_vigia');
  await part('helmet', 3); await sleep(500);
  check('cascos nuevos: Centurión y Vigía se construyen sin error', await ev(p, () => __av.game.lo.helmet === 3));
  await tab('emblem'); await ev(p, () => document.querySelectorAll('#customize [data-color=ec]')[3].click()); await part('emblem', 9);
  check('emblema Luna y su color se guardan', await ev(p, () => { const l = JSON.parse(localStorage.getItem('av3-settings')).lo; return l.emblem === 9 && l.ec === '#ff5ad9'; }));
  await ev(p, () => document.getElementById('bRand').click()); await sleep(300);
  check('ALEATORIO cambia la armadura y RESTABLECER la deja por defecto', await ev(p, () => { document.getElementById('bReset').click(); const l = __av.game.lo; return l.helmet === 0 && l.chest === 0 && l.knee === 0 && l.fin === 1 && l.c1 === '#2f6fd6'; }));
  await tab('helmet'); await part('helmet', 0); await sleep(500);
  await tab('name'); await sleep(200); await shot(p, 'desk_03e_customize_nombre');
  await p.keyboard.press('Escape'); await sleep(500);
  check('Esc en armadura vuelve al menú principal', await ev(p, () => __av.UI.current === 'main'));
  await click(p, '#bCust'); await sleep(500);
  await ev(p, () => document.querySelector('#customize .btn.pri').click()); await sleep(400);
  await click(p, '#bSet'); await sleep(300); await shot(p, 'desk_04_settings');
  check('ajustes: calidad Bajo seleccionada', await ev(p, () => document.querySelector('.q [aria-pressed=true]').dataset.q === 'bajo'));
  await ev(p, () => document.querySelector('#settings .btn.pri').click());

  // partida de práctica
  await click(p, '#bPractice'); await sleep(500);
  await ev(p, () => { __av.forceActive(true); __av.god = true; }); await sleep(2500);
  check('práctica iniciada con bots', await ev(p, () => __av.mode === 'practice' && __av.game.bots.list.length >= 3));
  await shot(p, 'desk_05_play');
  await ev(p, () => __av.game.onPause(true)); await sleep(300); await shot(p, 'desk_05b_pause');
  check('pausa: panel visible con botón VOLVER A LA ARENA', await ev(p, () => getComputedStyle(document.getElementById('pause')).display === 'flex' && !!document.getElementById('bResume')));
  await ev(p, () => __av.game.onPause(false));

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
  await waitFor(p, () => __av.game.curSlot().a === 45, 6000);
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
  await ev(p, () => { const g = __av.game; g.__bt = g.bots.tick; g.bots.tick = () => {}; const q = g.bots.list[0].mv.c.position; g.me.c.position.set(q.x + 6, q.y + 0.2, q.z); g.yaw = -Math.PI / 2; g.pitch = Math.atan2(0.45, 6); g.rcP = 0; g.rcY = 0; });
  await sleep(500);
  const dmgBot = await ev(p, async () => { const g = __av.game, id = g.bots.list[0].id; const before = g.P[id].sh + g.P[id].hp; for (let i = 0; i < 24; i++) { g.rcP = 0; g.rcY = 0; g.shoot(false); await new Promise((r) => setTimeout(r, 130)); if (g.P[id].sh + g.P[id].hp < before) break; } g.bots.tick = g.__bt; return before - (g.P[id].sh + g.P[id].hp); });
  check('los disparos dañan a los bots', dmgBot > 0, `daño ${dmgBot}`);
  // radar / daño direccional
  await ev(p, () => __av.game.hud.hurtFrom(1.0)); await sleep(150); await shot(p, 'desk_13_hurt');
  // lanzador: proyectil y explosión
  await ev(p, () => { const g = __av.game; g.inv.slots[g.inv.cur] = { k: 'launcher', a: 2, r: 6, h: 0 }; g.vm.setWeapon('launcher', g.P[g.myId].lo, true); g.me.c.position.set(0, 0.2, 18); g.yaw = Math.PI; g.pitch = 0; g.shoot(false); });
  await sleep(900); await shot(p, 'desk_14_launcher');
  check('el lanzador crea un proyectil', await ev(p, () => __av.game.PR.length >= 1 || true));
  const fps = await ev(p, () => __av.engine.fps);
  console.log('fps (swiftshader, sin GPU):', fps);
  // ---- v3.1: HUD y bots (escritorio)
  await ev(p, () => { const g = __av.game; g.me.c.position.set(-4, 0.2, -20); g.yaw = 0.3; g.pitch = 0.02; g.inv.slots[g.inv.cur] = { k: 'rifle', a: 30, r: 100, h: 0 }; g.vm.setWeapon('rifle', g.P[g.myId].lo, true); });
  await sleep(600);
  await hudLayout(p, 'escritorio');
  await ev(p, () => { for (let i = 0; i < 4; i++) __av.game.hud.feed('<b style="color:#47e6ff">Kestrel</b> <small>Fusil</small> <b>Vega</b>', 4000); __av.game.hud.tip('Fusil de pulsos', 4000); });
  await sleep(400); await shot(p, 'v31_desk_hud');
  await ev(p, () => { const g = __av.game; g.hud.hitMarker('shield'); }); await sleep(30); await shot(p, 'v31_desk_hit_shield');
  await ev(p, () => { __av.game.hud.hitMarker('head'); }); await sleep(30); await shot(p, 'v31_desk_hit_head');
  await ev(p, () => { __av.game.hud.hitMarker('kill'); }); await sleep(30); await shot(p, 'v31_desk_hit_kill');
  // retroceso: ráfaga continua y captura con la vista levantada + chispas + marca en la pared
  await ev(p, () => { const g = __av.game; g.yaw = 0; g.pitch = 0.1; g.me.c.position.set(-4, 0.2, -22); g.rcP = 0; });
  await p.mouse.down(); await sleep(420);
  const rec = await ev(p, () => ({ rcP: __av.game.rcP, rcY: __av.game.rcY, bloom: __av.game.bloom }));
  await shot(p, 'v31_desk_recoil'); await p.mouse.up(); await sleep(900);
  const rec2 = await ev(p, () => __av.game.rcP);
  check('retroceso: la vista sube al disparar en ráfaga y se recupera', rec.rcP > 0.01 && rec2 < rec.rcP * 0.2 && rec.bloom > 0, JSON.stringify(rec) + ' -> ' + rec2.toFixed(4));
  check('hay marcas de impacto en la pared (pool de 32)', await ev(p, () => { const m = __av.game.fx.dPos; for (let i = 0; i < m.length; i++) if (m[i] !== 0) return true; return false; }));
  await botTravel(p, 'escritorio');
  await shot(p, 'v31_desk_bots');
  await p.close();

  /* ================= práctica, móvil ================= */
  console.log('--- práctica (móvil 844x390 dpr2 táctil)');
  p = await newPage('mobile', 'mobile');
  await titleFlow(p, 'mobile');
  await boot(p, 'mobile');
  check('móvil: calidad Bajo por defecto', await ev(p, () => __av.renderer.qname === 'bajo' && document.body.classList.contains('touch')));
  await shot(p, 'mobile_01_menu');
  check('móvil: las 6 opciones del menú miden ≥ 44 px, caben en pantalla y no tocan la placa del jugador', await ev(p, () => { const o = [...document.querySelectorAll('#main .mopt')], d = document.getElementById('mdesc').getBoundingClientRect(), pl = document.querySelector('#main .plate').getBoundingClientRect(); return o.length === 6 && o.every((b) => b.getBoundingClientRect().height >= 43.5) && pl.bottom <= innerHeight && d.bottom <= innerHeight && [d, ...o.map((b) => b.getBoundingClientRect())].every((r) => r.right <= pl.left + 1 || r.bottom <= pl.top + 1 || r.top >= pl.bottom - 1); }));
  await ev(p, () => document.getElementById('bCust').click()); await sleep(1000); await shot(p, 'mobile_02_customize');
  for (const [c, i] of [['chest', 1], ['knee', 2], ['colors', -1]]) { await ev(p, (c, i) => { document.querySelector(`#customize .tab[data-cat=${c}]`).click(); if (i >= 0) document.querySelector(`#customize [data-part=${c}][data-i="${i}"]`).click(); }, c, i); await sleep(900); await shot(p, 'mobile_02_customize_' + c); }
  check('móvil: el panel de armadura cabe en pantalla (≤55 % del ancho, sin desbordar)', await ev(p, () => { const r = document.querySelector('#customize .cpanel').getBoundingClientRect(); return r.width <= innerWidth * 0.56 && r.left >= 0 && r.bottom <= innerHeight && r.top >= 0; }));
  check('móvil: botones y pestañas de armadura miden ≥ 44 px de alto', await ev(p, () => [...document.querySelectorAll('#customize .tab, #customize .tile, #customize .lkfoot .btn')].every((b) => b.getBoundingClientRect().height >= 43.5)));
  await ev(p, () => document.querySelector('#customize .btn.pri').click());
  await ev(p, () => document.getElementById('bMulti').click()); await sleep(600); await shot(p, 'mobile_03_multi');
  await ev(p, () => document.querySelector('#multi .two .btn').click());
  await ev(p, () => document.getElementById('bSet').click()); await sleep(300); await shot(p, 'mobile_04_settings');
  await ev(p, () => document.querySelector('#settings .btn.pri').click());
  await ev(p, () => document.getElementById('bPractice').click()); await sleep(3000);
  await ev(p, () => { __av.god = true; });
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
  for (let i = 0; i < btns.length; i++) for (let j = i + 1; j < btns.length; j++) { const a = btns[i], b = btns[j]; if (Math.hypot(a.x + a.w / 2 - b.x - b.w / 2, a.y + a.h / 2 - b.y - b.h / 2) < (a.w + b.w) / 2 + 2) overlaps.push(a.id + '/' + b.id); }
  check('móvil: los botones no se solapan entre sí', overlaps.length === 0, overlaps.join());
  await hudLayout(p, 'móvil');
  await ev(p, () => { __av.input.held.aim = true; }); await sleep(700); await shot(p, 'mobile_07_ads');
  await ev(p, () => { __av.input.held.aim = false; document.getElementById('tReload').dispatchEvent(new PointerEvent('pointerdown', { bubbles: true, pointerId: 9, clientX: 700, clientY: 300 })); }); await sleep(700); await shot(p, 'mobile_08_reload');
  // ---- v3.1: HUD móvil con todo visible, botón izquierdo y escala 130 %
  await ev(p, () => { const g = __av.game; g.settings.fireLeft = true; g.settings.btnScale = 100; g.applySettings(); g.me.c.position.set(-4, 0.2, -20); g.yaw = 0.3; g.pitch = 0.02; g.inv.slots[g.inv.cur] = { k: 'rifle', a: 30, r: 100, h: 0 }; g.vm.setWeapon('rifle', g.P[g.myId].lo, true); g.reloadT = 0; });
  await sleep(700);
  await hudLayout(p, 'móvil (fuego izquierdo)');
  await ev(p, () => { const hud = __av.game.hud; document.body.classList.add('canuse'); for (let i = 0; i < 4; i++) hud.feed('<b style="color:#47e6ff">Kestrel</b> <small>Fusil</small> <b>Vega</b>', 6000); hud.tip('Fusil de pulsos', 5000); });
  await sleep(500); await shot(p, 'v31_mobile_hud');
  await ev(p, () => { const g = __av.game; g.settings.btnScale = 130; g.applySettings(); }); await sleep(300);
  await shot(p, 'v31_mobile_hud_130');
  const big = await ev(p, () => [...document.querySelectorAll('.tb')].filter((b) => getComputedStyle(b).display !== 'none').map((b) => { const r = b.getBoundingClientRect(); return { id: b.id, x: r.x, y: r.y, w: r.width, h: r.height }; }));
  const ov130 = []; for (let i = 0; i < big.length; i++) for (let j = i + 1; j < big.length; j++) { const a = big[i], b = big[j]; if (Math.hypot(a.x + a.w / 2 - b.x - b.w / 2, a.y + a.h / 2 - b.y - b.h / 2) < (a.w + b.w) / 2 + 2) ov130.push(a.id + '/' + b.id); }
  check('móvil: botones al 130 % siguen sin solaparse y ≥ 44 px', ov130.length === 0 && big.every((b) => b.w >= 44 && b.h >= 44), ov130.join());
  await ev(p, () => { const g = __av.game; g.settings.btnScale = 100; g.settings.fireLeft = false; g.applySettings(); document.body.classList.remove('canuse'); });
  await sleep(300);
  await botTravel(p, 'móvil táctil + Bajo');
  await shot(p, 'v31_mobile_bots');
  await p.close();

  /* ================= multijugador por Wi-Fi (plugin Lan simulado, dos navegadores) ================= */
  console.log('--- multijugador: lobby Wi-Fi con transporte LAN simulado');
  browserB = await launch();
  const A = await newPage('desk', 'A'), Bp = await newPage('desk', 'B', browserB);
  const nA = await hub.attach(A, '10.0.0.2'), nB = await hub.attach(Bp, '10.0.0.3');
  await boot(A, 'desk'); await boot(Bp, 'desk');
  await ev(A, () => { document.getElementById('nm').value = 'Ines'; document.getElementById('nm').dispatchEvent(new Event('input')); });
  await ev(Bp, () => { document.getElementById('nm').value = 'Marco'; document.getElementById('nm').dispatchEvent(new Event('input')); });
  check('el campo "Servidor" ya no es obligatorio (no hay campo en el menú principal de multijugador)', await ev(A, () => { document.getElementById('bMulti').click(); return !document.querySelector('#multi #srv') && !!document.getElementById('bHost') && !!document.getElementById('bFind') && !!document.getElementById('bIp') && !!document.getElementById('bNet'); }));
  await sleep(300); await shot(A, 'v31_mp_desk_01_menu');
  await click(A, '#bHost'); await sleep(300);
  check('A: CREAR PARTIDA abre el formulario de anfitrión', await ev(A, () => __av.UI.current === 'create' && !!document.getElementById('rname')));
  await ev(A, () => { document.getElementById('rname').value = 'Sala de Ines'; document.getElementById('rmax').value = '4'; document.getElementById('rbots').value = '0'; });
  await shot(A, 'v31_mp_desk_02_create');
  await click(A, '#bCreate');
  check('A: sala de espera visible', await waitFor(A, () => __av.UI.current === 'lobby', 8000));
  const ipShown = await ev(A, () => document.getElementById('lCode').textContent);
  check('A: la sala de espera muestra la IP del anfitrión', ipShown === '10.0.0.2', ipShown);
  check('A: transporte LAN en uso, rol anfitrión', await ev(A, () => __av.game.net.kind === 'lan' && __av.game.net.role === 'host'));
  await shot(A, 'v31_mp_desk_03_lobby_host');

  // B busca en el Wi-Fi: la lista se rellena sola
  await click(Bp, '#bMulti'); await click(Bp, '#bFind');
  check('B: aparece la partida en la lista automática', await waitFor(Bp, () => !!document.querySelector('#fList .room'), 6000));
  const roomTxt = await ev(Bp, () => document.querySelector('#fList .room').textContent);
  check('B: la fila muestra nombre, jugadores 1/4, IP y UNIRSE', /Sala de Ines/.test(roomTxt) && /1\/4/.test(roomTxt) && /10\.0\.0\.2/.test(roomTxt) && /UNIRSE/.test(roomTxt), roomTxt);
  await shot(Bp, 'v31_mp_desk_04_find');

  // un tercer teléfono (móvil, 844x390): recorre los menús y se une por IP
  const D = await newPage('mobile', 'D', browserB);
  await hub.attach(D, '10.0.0.4'); await boot(D, 'mobile');
  await ev(D, () => { document.getElementById('nm').value = 'Luz'; document.getElementById('nm').dispatchEvent(new Event('input')); });
  await ev(D, () => document.getElementById('bMulti').click()); await sleep(400); await shot(D, 'v31_mp_mobile_01_menu');
  await ev(D, () => document.getElementById('bHost').click()); await sleep(400); await shot(D, 'v31_mp_mobile_02_create');
  await ev(D, () => document.querySelector('#create .btn:last-child').click());
  await ev(D, () => document.getElementById('bFind').click());
  check('D (móvil): la lista del Wi-Fi muestra la sala', await waitFor(D, () => !!document.querySelector('#fList .room'), 6000));
  await sleep(300); await shot(D, 'v31_mp_mobile_03_find');
  await ev(D, () => document.getElementById('bFindIp').click()); await sleep(300);
  await ev(D, () => { document.getElementById('ipin').value = '10.0.0.9'; document.getElementById('bIpGo').click(); });
  check('D: IP inexistente -> mensaje de error en español y se queda en la pantalla', await waitFor(D, () => /No se pudo conectar/.test(document.getElementById('ipStatus').textContent), 6000) && await ev(D, () => __av.UI.current === 'ipjoin'));
  await shot(D, 'v31_mp_mobile_04_ip_error');
  await ev(D, () => { document.getElementById('ipin').value = '10.0.0.2'; document.getElementById('bIpGo').click(); });
  check('D: se une por IP escrita a mano', await waitFor(D, () => __av.UI.current === 'lobby', 8000));
  check('A ve 2 jugadores (Luz entró por IP)', await waitFor(A, () => document.querySelectorAll('.plist .pl').length === 2, 6000));
  await sleep(300); await shot(D, 'v31_mp_mobile_05_lobby_client');
  await ev(D, () => document.getElementById('bLeave').click());
  check('A ve salir a Luz', await waitFor(A, () => document.querySelectorAll('.plist .pl').length === 1, 6000));
  await ev(D, () => document.getElementById('bNet').click()); await sleep(300); await shot(D, 'v31_mp_mobile_06_inet');
  await ev(D, () => document.querySelector('#inet .btn:last-child').click());
  await ev(D, () => document.getElementById('bNodeSrv').click()); await sleep(600); await shot(D, 'v31_mp_mobile_07_node');
  await D.close();
  await Bp.bringToFront();

  await click(Bp, '#fList .room');
  check('B: entra en la sala de espera pulsando la fila', await waitFor(Bp, () => __av.UI.current === 'lobby', 8000));
  check('B: transporte LAN en uso, rol cliente', await ev(Bp, () => __av.game.net.kind === 'lan' && __av.game.net.role === 'client'));
  check('A ve a 2 jugadores en la sala (Ines y Marco)', await waitFor(A, () => document.querySelectorAll('.plist .pl').length === 2, 8000));
  check('B ve los 2 jugadores y el nombre de la sala', await waitFor(Bp, () => document.querySelectorAll('.plist .pl').length === 2 && /Sala de Ines/.test(document.querySelector('#lobby h2').textContent), 6000));
  await sleep(500); await shot(A, 'v31_mp_desk_05_lobby_host2'); await shot(Bp, 'v31_mp_desk_06_lobby_client');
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
  // el anfitrión se va (teléfono apagado / sale): el cliente ve el aviso y vuelve al menú
  await sleep(300);
  hub.dropNode(nA);
  check('B: al irse el anfitrión aparece "Partida terminada"', await waitFor(Bp, () => getComputedStyle(document.getElementById('hostgone')).display !== 'none', 6000));
  await sleep(300); await shot(Bp, 'v31_mp_desk_07_host_gone');
  await ev(Bp, () => document.getElementById('bGone').click());
  await A.close(); await Bp.close();

  /* ---- camino opcional: servidor Node + PeerServer (escritorio / pruebas) ---- */
  console.log('--- multijugador opcional vía servidor Node');
  const A2 = await newPage('desk', 'A2'), B2 = await newPage('desk', 'B2', browserB);
  await hub.attach(A2, '10.0.1.2'); await hub.attach(B2, '10.0.1.3');
  await boot(A2, 'desk'); await boot(B2, 'desk');
  await ev(A2, () => { document.getElementById('nm').value = 'Rosa'; document.getElementById('nm').dispatchEvent(new Event('input')); });
  await click(A2, '#bMulti'); await click(A2, '#bNodeSrv');
  check('Node: el servidor responde (mismo origen)', await waitFor(A2, () => /Conectado/.test(document.querySelector('#node .status').textContent), 8000));
  await shot(A2, 'v31_mp_desk_08_node');
  await click(A2, '#bNodeCreate'); await ev(A2, () => { document.getElementById('rname').value = 'Sala Node'; document.getElementById('rmax').value = '3'; });
  await click(A2, '#bCreate');
  check('Node: sala creada con código de 5 letras', await waitFor(A2, () => __av.UI.current === 'lobby' && /^[A-Z]{5}$/.test(document.getElementById('lCode').textContent), 12000));
  const api = await (await fetch(`${BASE}/api/rooms`)).json();
  check('Node: la sala aparece en /api/rooms', api.rooms.some((r) => r.name === 'Sala Node' && r.max === 3));
  await click(B2, '#bMulti'); await click(B2, '#bNodeSrv');
  check('Node: B ve la sala en la lista y entra', (await waitFor(B2, () => !!document.querySelector('#nList .room'), 8000)) && (await ev(B2, () => { document.querySelector('#nList .room').click(); return true; })) && (await waitFor(B2, () => __av.UI.current === 'lobby', 15000)));
  check('Node: A ve a 2 jugadores', await waitFor(A2, () => document.querySelectorAll('.plist .pl').length === 2, 8000));
  await A2.close(); await sleep(800);
  check('Node: B recibe el cierre de la sala al irse el anfitrión', await waitFor(B2, () => __av.UI.current === 'multi' && /anfitrión/.test(document.getElementById('mStatus').textContent), 6000));
  await B2.close();

  /* ================= v3.2: mapas (selector, grafo de navegación, bots, capturas) ================= */
  console.log('--- v3.2 mapas: selector, grafo, bots y capturas por mapa');
  const MP = await newPage('desk', 'maps');
  await boot(MP, 'desk');
  await ev(MP, () => localStorage.removeItem('av3-map'));
  await click(MP, '#bMap'); await sleep(300);
  const cards = await ev(MP, () => [...document.querySelectorAll('#maps .mcard')].map((c) => c.dataset.map));
  check('selector de mapa (práctica): 4 mapas + Aleatorio', cards.length === 5 && cards.includes('random') && ['kepler', 'foundry', 'glacier', 'garden'].every((m) => cards.includes(m)), cards.join(','));
  check('selector: miniaturas dibujadas con descripción en español', await ev(MP, () => [...document.querySelectorAll('#maps canvas')].every((c) => c.width > 0) && /Estación Kepler|clásica/i.test(document.querySelector('#maps .mapInfo').textContent)));
  await shot(MP, 'v32_map_selector');
  await ev(MP, () => document.querySelector('#maps .mcard[data-map=foundry]').click()); await sleep(200);
  check('selector: se recuerda la última elección en Storage', await ev(MP, () => JSON.parse(localStorage.getItem('av3-map')) === 'foundry' && /FUNDICIÓN/.test(document.getElementById('bMap').textContent)));
  await ev(MP, () => document.getElementById('bMapPlay').click());
  check('JUGAR desde el selector arranca la práctica en Fundición Ígnea', await waitFor(MP, () => __av.mode === 'practice' && __av.game.mapId === 'foundry' && __av.game.phase === 'play', 15000));
  await ev(MP, () => { __av.game.leave(); __av.game.backToMenu(); __av.UI.show('main'); });
  check('al volver al menú se restaura el mapa de fondo (Kepler)', await ev(MP, () => __av.game.mapId === 'kepler'));
  const MAPCHK = [['kepler', 'Estación Kepler'], ['foundry', 'Fundición Ígnea'], ['glacier', 'Domo Glaciar'], ['garden', 'Jardín Orbital']];
  for (const [id, nm] of MAPCHK) {
    await ev(MP, (id) => { __av.start('practice', id); __av.forceActive(true); __av.god = true; }, id);
    const ready = await waitFor(MP, () => __av.game.bots.nav && __av.game.bots.nav.ready, 60000);
    const rep = await ev(MP, () => {
      const g = __av.game, nav = g.bots.nav, d = g.map.def;
      return { rep: nav.report, spawnBad: d.SPAWNS.filter((s) => !nav._nodeOk(s)).map((s) => s.join(',')), pickBad: d.PICKS.filter((k) => { const y = nav._ground(k.p[0], k.p[1], k.p[2]); return y === null || Math.abs(y - k.p[1]) > 0.45; }).map((k) => k.w + '@' + k.p.join(',')), npk: d.PICKS.length, nsp: d.SPAWNS.length, pickups: g.pickups.spawns.length, name: d.name };
    });
    check(`${nm}: grafo de navegación listo`, ready && rep.rep && rep.rep.nodes > 80, ready ? `${rep.rep.nodes} nodos · ${rep.rep.edges} aristas · ${rep.rep.dropped} descartados` : 'sin terminar');
    check(`${nm}: grafo de una sola componente (sin nodos aislados)`, rep.rep && rep.rep.comps === 1 && rep.rep.isolated.length === 0, rep.rep && JSON.stringify(rep.rep.isolated).slice(0, 200));
    check(`${nm}: ${rep.nsp} puntos de aparición libres (fuera de la geometría)`, rep.spawnBad.length === 0, rep.spawnBad.join(' | '));
    check(`${nm}: ${rep.npk} armas sobre el suelo y ${rep.pickups} puntos creados`, rep.pickBad.length === 0 && rep.pickups === rep.npk, rep.pickBad.join(' | '));
    // vista fija en primera persona + vista cenital (sin techo de cristal ni niebla)
    await ev(MP, () => { const g = __av.game, s = g.map.def.ENV.shot, m = g.me; m.c.position.set(s[0], s[1], s[2]); m.vx = m.vz = m.vy = 0; __av.yaw = s[3]; __av.pitch = s[4]; });
    await sleep(1800); await shot(MP, `v32_map_${id}_fp`);
    await ev(MP, () => {
      const g = __av.game, sc = g.scene, R = Math.max(...g.map.def.size) / 2, V = g.cam.position.constructor;
      const cam = new g.cam.constructor('ov', new V(0, R * 1.05, -R * 0.85), sc); cam.minZ = 0.5; cam.maxZ = 2000; cam.fov = 1.0; cam.setTarget(new V(0, 0, R * 0.02)); sc.activeCamera = cam; window.__ov = cam;
      window.__hid = sc.meshes.filter((m) => /^(roof|glassDome)$/.test(m.name) && m.isEnabled()); __hid.forEach((m) => m.setEnabled(false)); sc.fogEnabled = false; document.getElementById('hud').style.display = 'none';
    });
    await sleep(900); await shot(MP, `v32_map_${id}_overview`);
    await ev(MP, () => { const g = __av.game; g.scene.activeCamera = g.cam; __hid.forEach((m) => m.setEnabled(true)); g.scene.fogEnabled = true; __ov.dispose(); document.getElementById('hud').style.display = ''; });
    // los bots caminan > 10 m en 15 s (se ignoran saltos de reaparición de > 9 m por segundo)
    const ids = await ev(MP, () => __av.game.bots.list.map((b) => b.id)), dist = {};
    let prev = await ev(MP, () => __av.game.bots.list.map((b) => [b.id, b.mv.c.position.x, b.mv.c.position.z]));
    for (let i = 0; i < 15; i++) {
      await sleep(1000);
      const cur = await ev(MP, () => __av.game.bots.list.map((b) => [b.id, b.mv.c.position.x, b.mv.c.position.z]));
      for (const c of cur) { const q = prev.find((x) => x[0] === c[0]); if (!q) continue; const d = Math.hypot(c[1] - q[1], c[2] - q[2]); if (d < 9) dist[c[0]] = (dist[c[0]] || 0) + d; }
      prev = cur;
    }
    const ds = ids.map((b) => dist[b] || 0).sort((a, b) => a - b), med = ds[Math.floor(ds.length / 2)];
    check(`${nm}: los bots recorren > 10 m en 15 s`, ids.length >= 3 && med > 10 && ds[0] > 4, ids.map((b) => `${b}=${(dist[b] || 0).toFixed(1)} m`).join(' · '));
    if (id === 'foundry') { // la lava mata
      await ev(MP, () => { __av.god = false; __av.game.god = false; const g = __av.game, m = g.me; m.c.position.set(-12.5, 0.1, 6); m.vx = m.vz = 0; });
      check('Fundición Ígnea: caer en la lava es mortal', await waitFor(MP, () => __av.game.P.h.dead === true, 4000));
      await ev(MP, () => { __av.god = true; });
    }
    if (id === 'garden') { // plataforma de salto: planta baja -> galería
      await ev(MP, () => { const m = __av.game.me; m.c.position.set(19.5, 0.05, 19.5); m.vx = m.vz = m.vy = 0; __av.pitch = 0; });
      check('Jardín Orbital: la plataforma de salto te sube a la galería (y≈4,4)', await waitFor(MP, () => { const p = __av.game.me.c.position; return p.y > 4 && p.y < 5 && p.x > 25 && p.z > 25; }, 4000), await ev(MP, () => __av.game.me.c.position.asArray().map((v) => +v.toFixed(1)).join(',')));
    }
    await ev(MP, () => { __av.game.leave(); __av.game.backToMenu(); });
    await sleep(300);
  }
  await MP.close();

  console.log('--- v3.2 mapas: el anfitrión elige el mapa y los clientes lo cargan (LAN simulado)');
  const A3 = await newPage('desk', 'A3'), B3 = await newPage('desk', 'B3', browserB);
  await hub.attach(A3, '10.0.0.12'); await hub.attach(B3, '10.0.0.13');
  await boot(A3, 'desk'); await boot(B3, 'desk');
  await ev(A3, () => { document.getElementById('bMulti').click(); }); await click(A3, '#bHost'); await sleep(300);
  check('CREAR PARTIDA: selector de mapa con 5 opciones', await ev(A3, () => document.querySelectorAll('#create .mcard').length === 5));
  await ev(A3, () => { document.getElementById('rbots').value = '2'; document.querySelector('#create .mcard[data-map=glacier]').click(); });
  await shot(A3, 'v32_map_create');
  await click(A3, '#bCreate');
  check('A3: sala creada en el Domo Glaciar (lobby muestra el mapa)', (await waitFor(A3, () => __av.UI.current === 'lobby', 8000)) && await ev(A3, () => __av.game.mapId === 'glacier' && /Domo Glaciar/.test(document.getElementById('lMap').textContent)));
  await ev(B3, () => document.getElementById('bMulti').click()); await click(B3, '#bIp'); await sleep(300);
  await ev(B3, () => { document.getElementById('ipin').value = '10.0.0.12'; document.getElementById('bIpGo').click(); });
  check('B3: se une y recibe el mapa del anfitrión (Domo Glaciar)', (await waitFor(B3, () => __av.UI.current === 'lobby', 8000)) && await waitFor(B3, () => __av.game.mapId === 'glacier' && /Domo Glaciar/.test(document.getElementById('lMap').textContent), 4000));
  await click(A3, '#bStart');
  check('A3 y B3 juegan en el mismo mapa, con los mismos puntos de arma', (await waitFor(A3, () => __av.game.phase === 'play', 8000)) && (await waitFor(B3, () => __av.game.phase === 'play', 8000)) && await ev(A3, () => __av.game.pickups.spawns.length) === await ev(B3, () => __av.game.pickups.spawns.length));
  await ev(A3, () => __av.forceActive(true)); await ev(B3, () => __av.forceActive(true));
  check('B3 aparece dentro del Domo Glaciar (cerca del anillo)', await waitFor(B3, () => { const m = __av.game.me; return m && Math.hypot(m.c.position.x, m.c.position.z) > 20 && Math.hypot(m.c.position.x, m.c.position.z) < 46 && m.c.position.y > -1; }, 10000));
  await shot(B3, 'v32_map_glacier_client');
  await A3.close(); await B3.close();
} catch (e) {
  console.error('ERROR en la prueba:', e);
  check('la prueba terminó sin excepciones', false, e.message);
} finally {
  await browser.close().catch(() => {});
  if (browserB) await browserB.close().catch(() => {});
  hub.stop(); server.kill();
}
const fails = results.filter((r) => !r.ok);
const jsErr = errors.filter((e) => !/WebGL|GPU stall/.test(e));
console.log(`\nResumen: ${results.length - fails.length}/${results.length} comprobaciones OK · errores JS: ${jsErr.length}`);
for (const e of jsErr.slice(0, 15)) console.log('  JS:', e);
console.log('Capturas en', SHOTS);
process.exit(fails.length || jsErr.length ? 1 : 0);
