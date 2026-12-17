// Menús: principal, multijugador (Wi-Fi / IP / internet / servidor Node), sala de espera, ajustes y pausa.
import { h, UI, esc } from '../engine/UI.js';
import { Storage } from '../engine/Storage.js';
import { QUALITY } from '../engine/Renderer.js';
import { Net, lanDiscover } from '../engine/Net.js';
import { MAPS, MAP_IDS, getMap, isMapId, randomMapId } from './maps/index.js';
import { drawEmblem } from './soldier.js';
import { TIMES, WEATHERS, ACCENTS, sanitizeAmb, ambLabel } from './maps/ambience.js';
import { DIFFS } from './bots.js';

export function initMenu(game, { touch, lobby, defaults }) {
  const S = game.settings, save = () => Storage.set('settings', S);
  const status = (el, msg, bad) => { el.textContent = msg; el.classList.toggle('bad', !!bad); };


  /* ---------- selector de mapa (práctica y crear partida) ---------- */
  const css = document.createElement('style');
  css.textContent = `.mapPick{display:grid;grid-template-columns:repeat(auto-fit,minmax(86px,1fr));gap:8px;margin:6px 0}
.mapPick.cmp{grid-template-columns:repeat(auto-fit,minmax(60px,1fr));gap:6px}
.mcard{display:flex;flex-direction:column;align-items:center;gap:4px;padding:6px 4px;border-radius:8px;border:1px solid var(--line);background:rgba(255,255,255,.07);color:var(--ink);cursor:pointer;font:600 13px var(--f);line-height:1.1;min-height:44px}
.mcard canvas{width:100%;max-width:84px;aspect-ratio:1;border-radius:6px;background:#0c1218}
.mapPick.cmp .mcard{font-size:11px;padding:4px 2px}.mapPick.cmp .mcard canvas{max-width:56px}
.mcard[aria-pressed=true]{background:rgba(71,230,255,.22);border-color:var(--acc);color:#fff}
.mapInfo{min-height:2.7em;margin:2px 0 6px;font-size:13px}
.ambPick{display:grid;grid-template-columns:repeat(auto-fit,minmax(120px,1fr));gap:6px;margin:0 0 8px}`;
  document.head.append(css);
  let mapSel = Storage.get('map', 'kepler'); if (mapSel !== 'random' && !isMapId(mapSel)) mapSel = 'kepler';
  const pickers = [], mapLabels = [];
  const mapName = (id) => (id === 'random' ? 'Aleatorio' : getMap(id).name);
  /** Dibuja la vista superior de un mapa (formas aproximadas + puntos de aparición). */
  function drawPreview(c, def) {
    const s = c.width, g = c.getContext('2d'), P = def.PREVIEW, half = Math.max(def.size[0], def.size[1]) / 2, k = (s - 8) / (2 * half), X = (x) => s / 2 + x * k, Z = (z) => s / 2 + z * k;
    g.fillStyle = '#0c1218'; g.fillRect(0, 0, s, s);
    if (P.shape === 'round') { g.fillStyle = P.bg; g.beginPath(); g.arc(s / 2, s / 2, half * k + 2, 0, 7); g.fill(); } else { g.fillStyle = P.bg; g.fillRect(X(-def.size[0] / 2) - 2, Z(-def.size[1] / 2) - 2, def.size[0] * k + 4, def.size[1] * k + 4); }
    for (const it of P.items) { g.fillStyle = it[it.length - 1]; if (it[0] === 'r') g.fillRect(X(it[1]), Z(it[2]), it[3] * k, it[4] * k); else { g.beginPath(); g.arc(X(it[1]), Z(it[2]), it[3] * k, 0, 7); g.fill(); } }
    g.fillStyle = '#ffffff'; for (const p of def.SPAWNS) { g.beginPath(); g.arc(X(p[0]), Z(p[2]), 1.6, 0, 7); g.fill(); }
  }
  function drawRandom(c) { const g = c.getContext('2d'), s = c.width; g.fillStyle = '#16212b'; g.fillRect(0, 0, s, s); g.fillStyle = '#47e6ff'; g.font = `700 ${s * 0.6}px sans-serif`; g.textAlign = 'center'; g.textBaseline = 'middle'; g.fillText('?', s / 2, s / 2 + 2); }
  function setMapSel(id) { mapSel = id; Storage.set('map', id); pickers.forEach((p) => p.paint()); mapLabels.forEach((f) => f()); }
  function mapPicker(compact) {
    const root = h('div', { class: 'mapPick' + (compact ? ' cmp' : ''), role: 'group', 'aria-label': 'Mapa' }), info = h('p', { class: 'sub mapInfo' }), cards = {};
    for (const id of [...MAP_IDS, 'random']) {
      const cv = h('canvas', { width: 84, height: 84 });
      if (id === 'random') drawRandom(cv); else drawPreview(cv, MAPS[id]);
      cards[id] = h('button', { type: 'button', class: 'mcard', 'data-map': id, onclick: () => setMapSel(id) }, cv, h('span', {}, mapName(id)));
      root.append(cards[id]);
    }
    const paint = () => { for (const id in cards) cards[id].setAttribute('aria-pressed', id === mapSel); info.textContent = mapSel === 'random' ? 'Aleatorio: se elige un mapa al empezar la partida.' : getMap(mapSel).desc + ' (' + getMap(mapSel).size.join('×') + ' m)'; };
    pickers.push({ paint }); paint();
    return h('div', {}, root, info);
  }
  const pickMap = () => (mapSel === 'random' ? randomMapId() : mapSel);
  /* ---------- ambiente del mapa (hora, clima, luces): lo elige el anfitrión y se envía a todos ---------- */
  game.amb = sanitizeAmb(Storage.get('amb', null)); if (game.phase === 'menu') game.setMap(game.mapId);
  const ambSels = [];
  function setAmb(k, v) {
    game.amb = sanitizeAmb({ ...game.amb, [k]: v }); Storage.set('amb', game.amb);
    ambSels.forEach((f) => f()); if (game.phase === 'menu' && !game.mode) game.setMap(game.mapId); // vista previa en el fondo del menú
  }
  function ambPicker() {
    const sel = (k, label, opts) => {
      const el = h('select', { 'aria-label': label, 'data-amb': k, onchange: (e) => setAmb(k, e.target.value) }, Object.entries(opts).map(([v, o]) => h('option', { value: v }, label + ': ' + (Array.isArray(o) ? o[0] : o.label))));
      ambSels.push(() => { el.value = game.amb[k]; }); el.value = game.amb[k]; return el;
    };
    return h('div', { class: 'ambPick' }, sel('t', 'Hora', TIMES), sel('w', 'Clima', WEATHERS), sel('c', 'Luces', ACCENTS));
  }

  /* ---------- principal (estilo lista vertical de acero) ---------- */
  const snd = (k, gesture) => { if (gesture) game.audio.resume(); if (game.audio.ctx && game.audio.ctx.state === 'running') game.audio.play(k, 1); };
  const mapValTxt = h('span', { class: 'mval' }, ''); mapLabels.push(() => { mapValTxt.textContent = mapName(mapSel).toUpperCase(); }); mapLabels[0]();
  const bMapTxt = h('span', { class: 'mrow' }, h('span', { class: 'mlab' }, 'MAPA'), mapValTxt);
  const OPTS = [
    ['bPractice', 'JUGAR PRÁCTICA', 'Combate contra bots en el mapa elegido.', () => { game.audio.resume(); game.startPractice(pickMap()); }, 'pri'],
    ['bMulti', 'MULTIJUGADOR', 'Crea o únete a una partida por Wi-Fi o internet.', () => { status(mStatus, ''); UI.show('multi'); }],
    ['bMap', bMapTxt, 'Elige el escenario de la partida.', () => UI.show('maps')],
    ['bCust', 'ARMADURA', 'Cambia casco, pecho, hombros, colores y emblema.', () => open('customize')],
    ['bArmory', 'ARMERO', 'Equipa accesorios en tus armas.', () => (game.openArmory ? game.openArmory() : UI.toast('El armero llega pronto'))],
    ['bSet', 'AJUSTES', 'Gráficos, controles, sonido y dificultad.', () => UI.show('settings')],
  ];
  let mIdx = 0;
  const mDesc = h('div', { class: 'mdesc', id: 'mdesc', 'aria-live': 'polite' });
  const mOpts = OPTS.map(([id, label, , fn], i) => h('button', { class: 'mopt', id, type: 'button', role: 'menuitem', onmouseenter: () => mFocus(i, true), onpointerdown: () => mFocus(i), onclick: () => { snd('ui_ok', true); fn(); } }, label));
  function mFocus(i, hover) {
    if (i === mIdx && mOpts[i].classList.contains('on')) return;
    mIdx = (i + mOpts.length) % mOpts.length; mOpts.forEach((b, k) => b.classList.toggle('on', k === mIdx));
    mDesc.textContent = OPTS[mIdx][2]; snd('ui_move', !hover);
    if (!hover || document.activeElement !== nm) mOpts[mIdx].focus({ preventScroll: true });
  }
  /* placa del jugador (franja inferior), panel "MI EQUIPO" y vista previa del mapa */
  const tagOf = (n) => (String(n).replace(/[^A-Za-zÀ-ÿ0-9]/g, '').toUpperCase() + 'XXXX').slice(0, 4);
  const lvlOf = () => 1 + Math.floor((Storage.get('stats', { kills: 0 }).kills || 0) / 25);
  const pEmb = h('canvas', { width: 44, height: 44, id: 'pemb' }), tEmb = h('canvas', { width: 24, height: 24, id: 'temb' });
  const pTag = h('span', { class: 'ptag' }), pRank = h('small', { class: 'prank' }), pCr = h('span', { class: 'pcr' }), tName = h('b', {});
  const mPrev = h('canvas', { width: 128, height: 128, id: 'mprev' }), mPrevTxt = h('div', { class: 'ptxt' });
  const nm = h('input', { id: 'nm', maxlength: 14, value: game.name, 'aria-label': 'Tu nombre', oninput: () => { game.name = nm.value.trim().slice(0, 14) || 'Soldado'; S.name = game.name; save(); drawCard(); } });
  function drawCard() {
    const lo = game.lo, paint = (cv, s) => { const g = cv.getContext('2d'); g.clearRect(0, 0, s, s); g.fillStyle = lo.c1; g.fillRect(0, 0, s, s); g.fillStyle = 'rgba(0,0,0,.45)'; g.fillRect(s * .07, s * .07, s * .86, s * .86); drawEmblem(g, lo.emblem, s, lo.ec); };
    paint(pEmb, 44); paint(tEmb, 24);
    if (document.activeElement !== nm) nm.value = game.name;
    pTag.textContent = '- ' + tagOf(game.name); pRank.textContent = 'Soldado · Nivel ' + lvlOf(); { const g = (initMenu._mc ||= document.createElement('canvas').getContext('2d')), cs = getComputedStyle(nm); g.font = cs.fontWeight + ' ' + cs.fontSize + ' ' + cs.fontFamily; nm.style.width = Math.ceil(Math.max(40, g.measureText(nm.value || 'Soldado').width + 6)) + 'px'; }
    pCr.replaceChildren((Storage.get('stats', { kills: 0 }).kills || 0) * 10 + '', h('small', {}, ' cR')); tName.textContent = game.name;
  }
  function drawPrev() { if (mapSel === 'random') drawRandom(mPrev); else drawPreview(mPrev, MAPS[mapSel]); mPrevTxt.replaceChildren(h('small', {}, 'MAPA'), h('b', {}, mapName(mapSel).toUpperCase())); }
  mapLabels.push(drawPrev);
  game.onLoadoutChange = drawCard;
  // bajas totales -> nivel y créditos (se acumulan al terminar cada partida)
  { const oe = game.onEnd.bind(game); game.onEnd = (m) => { try { const me = game.P[game.myId], st = Storage.get('stats', { kills: 0 }); if (me && me.k > 0) { st.kills = (st.kills || 0) + me.k; Storage.set('stats', st); } } catch (e) { /* nada */ } oe(m); drawCard(); }; }
  const main = h('section', { id: 'main' }, h('div', { class: 'mfx' }),
    h('div', { class: 'mwrap' },
      h('div', { class: 'mprev' }, mPrev, mPrevTxt),
      h('div', { class: 'shead' }, h('h2', {}, 'MENÚ PRINCIPAL')),
      h('div', { class: 'mlist', role: 'menu', 'aria-label': 'Menú principal' }, mOpts), mDesc),
    h('div', { class: 'team' }, h('small', {}, 'MI EQUIPO'), h('div', { class: 'trow' }, tEmb, tName, h('span', {}, '1/8')), h('div', { class: 'tsub' }, 'En el menú')),
    h('div', { class: 'plate' }, pEmb, h('div', { class: 'pmid' }, h('div', { class: 'pname' }, nm, pTag), pRank), pCr),
    h('div', { class: 'mhelp desk' }, h('span', {}, h('kbd', {}, 'Enter'), ' Seleccionar'), h('span', {}, h('kbd', {}, 'Esc'), ' Atrás')));
  UI.register('main', main);
  drawCard(); drawPrev();
  mFocus(0, true); mOpts[0].blur();
  main.refresh = () => { drawCard(); mOpts[mIdx].focus({ preventScroll: true }); };
  { const show = UI.show.bind(UI); UI.show = (n) => { show(n); if (n === 'main') main.refresh(); }; }
  const mapsEl = h('section', { id: 'maps' }, h('div', { class: 'card wide' }, h('h2', {}, 'Elegir mapa'), mapPicker(false), ambPicker(),
    h('div', { class: 'two' }, h('button', { class: 'btn pri', id: 'bMapPlay', type: 'button', onclick: () => { game.audio.resume(); game.startPractice(pickMap()); } }, 'JUGAR PRÁCTICA'), h('button', { class: 'btn', id: 'bMapBack', type: 'button', onclick: () => UI.show('main') }, 'VOLVER'))));
  UI.register('maps', mapsEl);

  /* ---------- pantalla de título (antes del menú principal) ---------- */
  const tItems = [['tPlay', 'JUGAR PRÁCTICA', () => { game.audio.resume(); game.startPractice(pickMap()); }], ['tMenu', 'MENÚ PRINCIPAL', () => UI.show('main')]];
  let tIdx = 1;
  const tBtns = tItems.map(([id, label, fn], i) => h('button', { type: 'button', class: 'mopt tit' + (i === tIdx ? ' on' : ''), id, onmouseenter: () => tFocus(i, true), onpointerdown: () => tFocus(i), onclick: () => { snd('ui_ok', true); fn(); } }, label));
  function tFocus(i, hover) { if (i === tIdx && tBtns[i].classList.contains('on')) return; tIdx = (i + tBtns.length) % tBtns.length; tBtns.forEach((b, k) => b.classList.toggle('on', k === tIdx)); snd('ui_move', !hover); }
  const titleEl = h('section', { id: 'title' }, h('div', { class: 'mfx' }),
    h('h1', { class: 'ttl' }, 'ARENA VECTOR'),
    h('div', { class: 'tmenu', role: 'menu' }, tBtns),
    h('div', { class: 'tver' }, 'v3.3'),
    h('div', { class: 'tpress desk' }, h('kbd', {}, 'Enter'), ' Seleccionar'));
  UI.register('title', titleEl);

  function open(name) {
    game.spin = name === 'customize' ? 0 : 0.25;
    if (name === 'customize') { camFor('customize'); game.showCam.alpha = Math.PI / 2 - 0.45; UI.screens.customize.refresh(); }
    UI.show(name);
  }
  function camFor(name) {
    const cam = game.showCam;
    if (name === 'customize') { cam.radius = 4.3; cam.target.y = 4.5; cam.targetScreenOffset.x = touch ? -1.5 : -1.0; }
    else { cam.radius = 4.2; cam.target.y = 4.5; cam.targetScreenOffset.x = touch ? 2.2 : 1.3; cam.alpha = Math.PI / 2 + 0.5; }
  }
  game.camFor = camFor;
  game.openCustomize = () => open('customize');
  game.closeCustomize = () => { game.backToMain(); game.spin = 0.25; };
  game.backToMain = () => { game.camFor('main'); UI.show('main'); if (UI.screens.main.refresh) UI.screens.main.refresh(); };

  /* ---------- ajustes ---------- */
  const slider = (id, label, min, max, step, key, fmt = (v) => v) => {
    const out = h('output', {}, fmt(S[key])), inp = h('input', { type: 'range', id, min, max, step, value: S[key], 'aria-label': label, oninput: () => { S[key] = +inp.value; out.textContent = fmt(S[key]); save(); game.applySettings(); } });
    return h('div', { class: 'row2' }, h('label', { for: id }, label), inp, out);
  };
  const check = (id, label, key) => h('label', { class: 'chk', for: id }, h('input', { type: 'checkbox', id, checked: !!S[key], onchange: (e) => { S[key] = e.target.checked; save(); game.applySettings(); } }), label);
  const qBox = h('div', { class: 'ch q' });
  for (const k of Object.keys(QUALITY)) qBox.append(h('button', { type: 'button', 'data-q': k, onclick: () => { if (S.q === k) return; S.q = k; save(); qRender(); UI.toast('Aplicando calidad…', 1500); setTimeout(() => location.reload(), 350); } }, QUALITY[k].label));
  /** Selector de opciones numéricas (0,1,2…) guardado en ajustes. */
  const choice = (key, labels) => {
    const box = h('div', { class: 'ch', 'data-k': key }), paint = () => [...box.children].forEach((b, i) => b.setAttribute('aria-pressed', i === +S[key]));
    labels.forEach((l, i) => box.append(h('button', { type: 'button', onclick: () => { S[key] = i; save(); paint(); game.applySettings(); } }, l)));
    paint(); return box;
  };
  const qRender = () => [...qBox.children].forEach((b) => b.setAttribute('aria-pressed', b.dataset.q === S.q));
  qRender();
  const settings = h('section', { id: 'settings' }, h('div', { class: 'card wide' },
    h('h2', {}, 'Ajustes'),
    h('label', {}, 'Calidad gráfica (cambiarla reinicia la página)'), qBox,
    slider('sSens', 'Sensibilidad al mirar', 0.4, 2.5, 0.05, 'sens', (v) => v.toFixed(2) + '×'),
    slider('sSensAds', 'Sensibilidad al apuntar con mira', 0.3, 2, 0.05, 'sensAds', (v) => v.toFixed(2) + '×'),
    slider('sFov', 'Campo de visión', 60, 100, 1, 'fov', (v) => v + '°'),
    slider('sVol', 'Volumen', 0, 1, 0.05, 'vol', (v) => Math.round(v * 100) + '%'),
    check('sInv', 'Invertir eje Y', 'invertY'),
    h('label', {}, 'Dificultad de los bots'), choice('diff', DIFFS.map((d) => d.name)),
    h('div', { class: 'mob' },
      h('label', {}, 'Ayuda de puntería (táctil)'), choice('assist', ['Off', 'Baja', 'Alta']),
      check('sAuto', 'Disparo automático al apuntar a un enemigo', 'autofire'),
      check('sFL', 'Botón de fuego también en el lado izquierdo', 'fireLeft'),
      check('sHap', 'Vibración al disparar y acertar', 'haptics'),
      slider('sBtn', 'Tamaño de los botones', 80, 130, 5, 'btnScale', (v) => v + '%')),
    check('sFps', 'Mostrar FPS', 'fps'),
    h('div', { class: 'keys desk' }, h('kbd', {}, 'WASD'), ' moverse · ', h('kbd', {}, 'Espacio'), ' saltar · ', h('kbd', {}, 'Clic'), ' disparar · ', h('kbd', {}, 'Clic der.'), ' apuntar · ', h('kbd', {}, 'R'), ' recargar · ', h('kbd', {}, 'E'), ' recoger arma · ', h('kbd', {}, 'Q'), ' cambiar · ', h('kbd', {}, 'G'), ' granada · ', h('kbd', {}, 'V'), ' golpe · ', h('kbd', {}, 'Tab'), ' marcador'),
    h('div', { class: 'keys mob' }, 'Joystick a la izquierda, desliza a la derecha para mirar. Toca el botón de la flecha (recoger) cuando estés sobre un arma en el suelo.'),
    h('button', { class: 'btn pri', type: 'button', onclick: () => UI.show('main') }, 'VOLVER')));
  UI.register('settings', settings);

  /* ---------- multijugador ---------- */
  // Estructura: multi (menú) → create (anfitrión, kind lan|peer|node) | find (balizas Wi-Fi) | ipjoin | inet (código) | node (servidor Node, avanzado) → lobby
  const mStatus = h('div', { class: 'status', role: 'status', id: 'mStatus' });
  const back = (to, fn) => h('button', { class: 'btn', type: 'button', onclick: () => { fn && fn(); to === 'multi' ? goMulti() : UI.show(to); } }, 'VOLVER');
  const goMulti = () => { stopFind(); UI.show('multi'); };
  const menuBtn = (id, title, sub, fn, cls = '') => h('button', { class: 'btn big ' + cls, id, type: 'button', onclick: fn }, h('b', {}, title), h('small', {}, sub));
  const lanMissing = 'La partida por Wi-Fi solo funciona en la aplicación de Android. En el navegador usa «Jugar por internet».';

  const multi = h('section', { id: 'multi' }, h('div', { class: 'card wide' },
    h('h2', {}, 'Multijugador'),
    h('p', { class: 'sub' }, 'Sin servidor ni ordenador: un móvil crea la partida y los demás, en la misma Wi-Fi, la encuentran solos.'),
    h('div', { class: 'menu4' },
      menuBtn('bHost', 'CREAR PARTIDA', 'soy el anfitrión', () => openCreate('lan'), 'pri'),
      menuBtn('bFind', 'BUSCAR PARTIDAS', 'en mi Wi-Fi', () => startFind()),
      menuBtn('bIp', 'UNIRSE POR IP', 'escribo la IP del anfitrión', () => { status(ipStatus, ''); UI.show('ipjoin'); }),
      menuBtn('bNet', 'POR INTERNET', 'con un código de 5 letras', () => { status(inetStatus, ''); UI.show('inet'); })),
    mStatus,
    h('div', { class: 'two' }, h('button', { class: 'btn', type: 'button', onclick: () => UI.show('main') }, 'VOLVER'),
      h('button', { class: 'btn dimbtn', id: 'bNodeSrv', type: 'button', onclick: () => { UI.show('node'); nodeRefresh(); } }, 'SERVIDOR NODE (avanzado)'))));
  UI.register('multi', multi);

  /* --- crear partida --- */
  let createKind = 'lan';
  const rName = h('input', { id: 'rname', maxlength: 24, placeholder: 'Sala de ' + game.name, 'aria-label': 'Nombre de la partida' });
  const rMax = h('select', { id: 'rmax', 'aria-label': 'Máximo de jugadores' }, [2, 3, 4, 5, 6, 7, 8].map((n) => h('option', { value: n, selected: n === 8 }, n + ' jugadores')));
  const rKills = h('select', { id: 'rkills', 'aria-label': 'Límite de bajas' }, [5, 10, 15, 20, 30].map((n) => h('option', { value: n, selected: n === 15 }, 'Hasta ' + n + ' bajas')));
  const rBots = h('select', { id: 'rbots', 'aria-label': 'Bots en la sala' }, [0, 1, 2, 3, 4, 5, 6].map((n) => h('option', { value: n }, 'Bots en la sala: ' + n)));
  const cStatus = h('div', { class: 'status', role: 'status', id: 'cStatus' });
  const cTitle = h('h2', {}, 'Crear partida'), cHelp = h('p', { class: 'sub' }), bCreate = h('button', { class: 'btn pri', id: 'bCreate', type: 'button', onclick: () => create() }, 'CREAR PARTIDA');
  const CREATE_TXT = {
    lan: ['Crear partida', 'Tú eres el anfitrión: la partida corre en tu móvil. Los demás, conectados a la misma Wi-Fi (o a tu punto de acceso), la verán al pulsar BUSCAR PARTIDAS.', 'CREAR PARTIDA', 'multi'],
    peer: ['Partida por internet', 'Se crea un código de 5 letras; quien lo escriba en «Jugar por internet» entrará. Funciona en cualquier red.', 'CREAR CON CÓDIGO', 'inet'],
    node: ['Sala en el servidor Node', 'Avanzado: la sala se publica en el servidor de la lista (npm start).', 'CREAR SALA', 'node'],
  };
  let createBack = 'multi';
  function openCreate(kind) {
    createKind = kind; const t = CREATE_TXT[kind];
    cTitle.textContent = t[0]; cHelp.textContent = t[1]; bCreate.textContent = t[2]; createBack = t[3];
    rName.placeholder = 'Sala de ' + game.name; status(cStatus, ''); UI.show('create');
  }
  async function create() {
    const kind = createKind;
    if (!Net.available(kind)) return status(cStatus, kind === 'lan' ? lanMissing : 'Este navegador no admite WebRTC.', true);
    let signal = null;
    if (kind === 'node') { lobby.setBase(nodeBase()); if (!(await nodeProbe())) return status(cStatus, 'No hay conexión con el servidor Node.', true); signal = lobby.parts(); }
    game.audio.resume(); status(cStatus, 'Abriendo la partida…'); bCreate.disabled = true;
    try {
      const info = await game.hostRoom({ kind, name: rName.value.trim() || 'Sala de ' + game.name, max: +rMax.value, kills: +rKills.value, bots: +rBots.value, map: pickMap(), signal });
      showLobby(info); status(cStatus, '');
    } catch (e) { game.backToMenu(); status(cStatus, 'No se pudo crear la partida: ' + (e.message || e.type || e), true); }
    bCreate.disabled = false;
  }
  const createEl = h('section', { id: 'create' }, h('div', { class: 'card wide cols' },
    h('div', { class: 'col' }, cTitle, cHelp, h('label', {}, 'Mapa'), mapPicker(true), ambPicker(), cStatus),
    h('div', { class: 'col' }, h('label', { for: 'rname' }, 'Nombre de la partida'), rName, h('div', { class: 'two' }, rMax, rKills), rBots, bCreate,
      h('button', { class: 'btn', type: 'button', onclick: () => { UI.show(createBack); } }, 'VOLVER'))));
  UI.register('create', createEl);

  /* --- buscar partidas en el Wi-Fi (se actualiza sola) --- */
  const fList = h('div', { class: 'rooms', id: 'fList' }), fStatus = h('div', { class: 'status', role: 'status', id: 'fStatus' });
  const found = new Map(); let stopDisc = null, fTimer = 0, findToken = 0;
  const ROOM_TTL = 4500;
  function drawRooms() {
    const now = Date.now();
    for (const [k, r] of found) if (now - r.seen > ROOM_TTL) { found.delete(k); if (r.el) r.el.remove(); }
    for (const [k, r] of found) {
      const full = r.players >= r.max, txt = `${r.players}/${r.max}`;
      if (!r.el) {
        r.nm = h('b', {}); r.pc = h('span', { class: 'pc' }); r.ad = h('small', {}); r.go = h('span', { class: 'go' }, 'UNIRSE');
        r.el = h('button', { type: 'button', class: 'room', 'data-ip': r.ip, onclick: () => joinLan(r.ip, r.port) }, r.nm, r.pc, r.go, r.ad);
        fList.append(r.el);
      }
      r.nm.textContent = r.name; r.pc.textContent = txt; r.ad.textContent = r.ip + (r.port !== 27961 ? ':' + r.port : '');
      r.el.disabled = full; r.go.textContent = full ? 'LLENA' : 'UNIRSE';
    }
    status(fStatus, found.size ? `${found.size} partida(s) en tu Wi-Fi` : 'Buscando partidas… Si no aparece ninguna, comprueba que estáis en la misma Wi-Fi.');
  }
  async function startFind() {
    status(mStatus, ''); found.clear(); fList.replaceChildren(); UI.show('find');
    if (!Net.available('lan')) return status(fStatus, lanMissing, true);
    status(fStatus, 'Buscando partidas…');
    const tok = ++findToken;
    try {
      const stop = await lanDiscover((r) => { const k = r.ip + ':' + r.port, o = found.get(k); found.set(k, Object.assign(o || {}, r, { seen: Date.now() })); drawRooms(); });
      if (tok !== findToken) { stop(); return; }
      stopDisc = stop; clearInterval(fTimer); fTimer = setInterval(drawRooms, 1000);
    } catch (e) { status(fStatus, 'No se pudo buscar: ' + (e.message || e), true); }
  }
  function stopFind() { findToken++; clearInterval(fTimer); fTimer = 0; if (stopDisc) { stopDisc(); stopDisc = null; } }
  const findEl = h('section', { id: 'find' }, h('div', { class: 'card wide' },
    h('h2', {}, 'Partidas en tu Wi-Fi'), fList, fStatus,
    h('div', { class: 'two' }, back('multi'), h('button', { class: 'btn', id: 'bFindIp', type: 'button', onclick: () => { stopFind(); UI.show('ipjoin'); } }, 'UNIRSE POR IP'))));
  UI.register('find', findEl);

  /** Mensajes de Java/Android -> español comprensible. */
  const lanError = (e) => {
    const m = String((e && (e.message || e.type)) || e);
    if (/refused/i.test(m)) return 'no hay ninguna partida abierta en esa IP (¿el anfitrión ya creó la partida?).';
    if (/timed? ?out|timeout/i.test(m)) return 'no responde. Comprueba que ambos estáis en la misma Wi-Fi.';
    if (/unreachable|no route|network/i.test(m)) return 'no hay ruta hasta esa IP. ¿Misma Wi-Fi?';
    return m;
  };
  async function joinLan(ip, port) {
    const fromIp = UI.current === 'ipjoin', st = fromIp ? ipStatus : fStatus;
    stopFind(); game.audio.resume(); status(mStatus, '');
    const m = /^\s*([^:\s]+)(?::(\d+))?\s*$/.exec(String(ip));
    if (!m) return status(st, 'Escribe una IP válida, p. ej. 192.168.1.23', true);
    if (!Net.available('lan')) return status(st, lanMissing, true);
    status(st, 'Conectando…');
    const p = port || m[2];
    try { await game.joinRoom('lan', m[1] + (p && +p !== 27961 ? ':' + p : '')); showLobby(); status(st, ''); }
    catch (e) {
      game.backToMenu();
      const msg = 'No se pudo conectar con ' + m[1] + ': ' + lanError(e);
      if (fromIp) status(ipStatus, msg, true); else { await startFind(); status(fStatus, msg, true); }
    }
  }

  /* --- unirse por IP --- */
  const ipIn = h('input', { id: 'ipin', placeholder: '192.168.1.23', inputmode: 'decimal', autocomplete: 'off', 'aria-label': 'IP del anfitrión', value: S.lastIp || '' });
  const ipStatus = h('div', { class: 'status', role: 'status', id: 'ipStatus' });
  const ipEl = h('section', { id: 'ipjoin' }, h('div', { class: 'card wide' },
    h('h2', {}, 'Unirse por IP'),
    h('p', { class: 'sub' }, 'La IP aparece en la sala de espera del anfitrión. Si el anfitrión comparte datos como punto de acceso (hotspot), suele ser 192.168.43.1 o parecida.'),
    h('label', { for: 'ipin' }, 'IP del anfitrión'),
    h('div', { class: 'two ipr' }, ipIn, h('button', { class: 'btn nomt pri', id: 'bIpGo', type: 'button', onclick: () => { S.lastIp = ipIn.value.trim(); save(); joinLan(ipIn.value); } }, 'UNIRSE')),
    ipStatus, back('multi')));
  UI.register('ipjoin', ipEl);

  /* --- internet con código --- */
  const code = h('input', { id: 'code', maxlength: 5, placeholder: 'ABCDE', autocomplete: 'off', style: 'text-transform:uppercase', 'aria-label': 'Código de sala' });
  const inetStatus = h('div', { class: 'status', role: 'status', id: 'inetStatus' });
  async function joinByCode() {
    const c = code.value.trim().toUpperCase();
    if (c.length !== 5) return status(inetStatus, 'Escribe el código de 5 letras.', true);
    if (!Net.available('peer')) return status(inetStatus, 'Este navegador no admite WebRTC.', true);
    game.audio.resume(); status(inetStatus, 'Conectando…');
    try { await game.joinRoom('peer', c); showLobby(); status(inetStatus, ''); }
    catch (e) { game.backToMenu(); status(inetStatus, e.type === 'peer-unavailable' ? 'No existe esa partida (ya se cerró).' : 'No se pudo conectar: ' + (e.message || e.type), true); }
  }
  const inetEl = h('section', { id: 'inet' }, h('div', { class: 'card wide' },
    h('h2', {}, 'Jugar por internet'),
    h('p', { class: 'sub' }, 'Funciona en cualquier red (usa PeerJS en la nube). El anfitrión crea la partida y comparte el código.'),
    h('label', { for: 'code' }, 'Unirse con código'), h('div', { class: 'two ipr' }, code, h('button', { class: 'btn nomt pri', id: 'bJoin', type: 'button', onclick: joinByCode }, 'UNIRSE')),
    h('button', { class: 'btn', id: 'bNetHost', type: 'button', onclick: () => openCreate('peer') }, 'CREAR PARTIDA POR INTERNET'),
    inetStatus, back('multi')));
  UI.register('inet', inetEl);

  /* --- servidor Node (opcional, escritorio y pruebas) --- */
  const srv = h('input', { id: 'srv', placeholder: location.protocol.startsWith('http') && !location.origin.includes('localhost:') ? location.host : '192.168.1.20:9000', value: S.server || '', 'aria-label': 'Servidor', autocomplete: 'off', oninput: () => { S.server = srv.value.trim(); save(); } });
  const sStatus = h('div', { class: 'status', role: 'status' });
  const nList = h('div', { class: 'rooms', id: 'nList' }), listInfo = h('small', { class: 'dim' });
  const nCode = h('input', { id: 'ncode', maxlength: 5, placeholder: 'ABCDE', autocomplete: 'off', style: 'text-transform:uppercase', 'aria-label': 'Código de sala' });
  const nodeBase = () => srv.value.trim() || (location.protocol.startsWith('http') ? location.origin : '');
  async function nodeProbe() {
    lobby.setBase(nodeBase());
    if (!lobby.base) { status(sStatus, 'Escribe la dirección del servidor, p. ej. 192.168.1.20:9000', true); return false; }
    status(sStatus, 'Probando conexión…');
    try { const r = await lobby.health(); status(sStatus, `Conectado · ${r.rooms} sala(s) · ${r.ping} ms`); return true; }
    catch (e) { status(sStatus, e.message + '. Revisa la IP y que el servidor esté en marcha (npm start).', true); return false; }
  }
  async function nodeRefresh() {
    nList.replaceChildren(); listInfo.textContent = '';
    if (!(await nodeProbe())) return;
    try {
      const { rooms, ping } = await lobby.list();
      listInfo.textContent = rooms.length ? `${rooms.length} sala(s)` : 'No hay salas abiertas.';
      for (const r of rooms) {
        const full = r.players >= r.max;
        nList.append(h('button', { type: 'button', class: 'room', disabled: full, onclick: () => nodeJoin(r.hostPeerId) },
          h('b', {}, r.name), h('span', { class: 'pc' }, `${r.players}/${r.max}`), h('span', { class: 'ping' }, ping + ' ms'), h('small', {}, r.map + ' · ' + r.code)));
      }
    } catch (e) { status(sStatus, e.message, true); }
  }
  async function nodeJoin(target) {
    if (!Net.available('node')) return status(sStatus, 'Este navegador no admite WebRTC.', true);
    game.audio.resume(); status(sStatus, 'Conectando…');
    try { await game.joinRoom('node', target, { signal: lobby.parts() }); showLobby(); status(sStatus, ''); }
    catch (e) { game.backToMenu(); status(sStatus, e.type === 'peer-unavailable' ? 'No existe esa sala (ya se cerró).' : 'No se pudo conectar: ' + (e.message || e.type), true); }
  }
  async function nodeJoinByCode() {
    const c = nCode.value.trim().toUpperCase();
    if (c.length !== 5) return status(sStatus, 'Escribe el código de 5 letras de la sala.', true);
    lobby.setBase(nodeBase());
    try { const r = await lobby.byCode(c); nodeJoin(r.hostPeerId); } catch (e) { status(sStatus, e.message, true); }
  }
  const nodeEl = h('section', { id: 'node' }, h('div', { class: 'card wide cols' },
    h('div', { class: 'col' }, h('h2', {}, 'Servidor Node'),
      h('label', { for: 'srv' }, 'Servidor (IP:puerto)'), srv,
      h('div', { class: 'two' }, h('button', { class: 'btn', id: 'bProbe', type: 'button', onclick: () => nodeProbe() }, 'Probar conexión'), h('button', { class: 'btn', id: 'bRefresh', type: 'button', onclick: nodeRefresh }, 'Actualizar')),
      sStatus, h('div', { class: 'listHead' }, h('label', {}, 'Salas abiertas'), listInfo), nList),
    h('div', { class: 'col' },
      h('button', { class: 'btn pri', id: 'bNodeCreate', type: 'button', onclick: () => openCreate('node') }, 'CREAR SALA'),
      h('label', { for: 'ncode' }, 'Unirse con código'), h('div', { class: 'two ipr' }, nCode, h('button', { class: 'btn nomt', id: 'bNodeJoin', type: 'button', onclick: nodeJoinByCode }, 'UNIRSE')),
      h('p', { class: 'sub' }, 'Opcional, para escritorio y pruebas. El juego en el móvil no lo necesita.'), back('multi'))));
  UI.register('node', nodeEl);
  const refresh = nodeRefresh, probe = nodeProbe;

  /* ---------- sala de espera ---------- */
  const lTitle = h('h2', {}, 'Sala'), lLabel = h('label', {}), lCode = h('div', { class: 'bigcode', id: 'lCode' }), lMap = h('div', { class: 'status', id: 'lMap' }), lList = h('div', { class: 'plist' }), lNote = h('div', { class: 'status', id: 'lNote' }), lMore = h('small', { class: 'dim', id: 'lMore' });
  const bStart = h('button', { class: 'btn pri', id: 'bStart', type: 'button', onclick: () => game.startHosted() }, 'EMPEZAR');
  const lobbyEl = h('section', { id: 'lobby' }, h('div', { class: 'card wide' }, lTitle, lLabel, lCode, lMore, lMap, h('label', {}, 'Jugadores'), lList, lNote, bStart,
    h('button', { class: 'btn', id: 'bLeave', type: 'button', onclick: () => { game.backToMenu(); UI.show('multi'); } }, 'SALIR')));
  UI.register('lobby', lobbyEl);
  function showLobby(info) {
    const host = game.mode === 'host', kind = game.net.kind;
    lTitle.textContent = game.roomName || 'Sala';
    if (kind === 'lan') {
      lLabel.textContent = host ? 'Tu IP en la Wi-Fi (para «Unirse por IP»)' : 'Anfitrión';
      lCode.textContent = host ? (info && info.ip) || game.net.ip || 'sin Wi-Fi' : game.net.code;
      lCode.classList.add('ip');
      const others = host && info && info.ips ? info.ips.slice(1) : [];
      lMore.textContent = host ? (others.length ? 'Otras direcciones: ' + others.join(' · ') : '') : '';
    } else { lLabel.textContent = 'Código de sala'; lCode.textContent = game.net.code || ''; lCode.classList.remove('ip'); lMore.textContent = ''; }
    lMap.textContent = 'Mapa: ' + getMap(game.mapId).name + (game.map && game.map.amb ? ' · ' + ambLabel(game.map.amb) : '');
    bStart.style.display = host ? 'block' : 'none';
    lNote.textContent = host ? (kind === 'lan' ? 'Los demás pulsan BUSCAR PARTIDAS EN MI WI-FI. Cuando estéis todos, pulsa EMPEZAR (también se puede entrar con la partida en curso).' : 'Cuando estéis todos, pulsa EMPEZAR. También se puede entrar con la partida en curso.') : 'Esperando a que el anfitrión empiece…';
    drawRoster(Object.values(game.P)); UI.show('lobby');
  }
  function drawRoster(players) {
    lList.innerHTML = players.map((p) => `<div class="pl"><span class="dot" style="background:${p.color}"></span>${esc(p.name)}${p.id === game.myId ? ' (tú)' : ''}${p.id === 'h' ? ' · anfitrión' : ''}</div>`).join('');
  }
  game.onRoster = (pl) => { if (UI.current === 'lobby') drawRoster(pl); };
  /* El anfitrión se fue en mitad de la partida: aviso y vuelta al menú. */
  const goneEl = h('div', { id: 'hostgone' }, h('div', { class: 'card' }, h('h2', {}, 'Partida terminada'), h('p', { class: 'sub', id: 'goneMsg' }, 'El anfitrión salió y la partida ha terminado.'),
    h('button', { class: 'btn pri', id: 'bGone', type: 'button', onclick: () => { game.leave(); location.reload(); } }, 'VOLVER AL MENÚ')));
  document.body.append(goneEl);
  game.onLobbyEvent = (ev) => {
    if (ev === 'welcome') showLobby();
    if (ev === 'closed' && game.phase === 'lobby') { game.backToMenu(); UI.show('multi'); status(mStatus, 'El anfitrión cerró la partida.', true); }
    if (ev === 'full') { game.backToMenu(); UI.show('multi'); status(mStatus, 'La partida está llena.', true); }
    if (ev === 'hostgone') { try { document.exitPointerLock && document.exitPointerLock(); } catch (e) { /* nada */ } game.input.releaseAll(); goneEl.style.display = 'flex'; pauseEl.style.display = 'none'; }
  };

  /* ---------- pausa ---------- */
  const pauseEl = h('div', { id: 'pause' }, h('div', { class: 'card' }, h('h2', {}, 'Pausa'),
    h('button', { class: 'btn pri', id: 'bResume', type: 'button', onclick: () => game.resume() }, 'VOLVER A LA ARENA'),
    h('button', { class: 'btn', id: 'bExit', type: 'button', onclick: () => { game.leave(); setTimeout(() => location.reload(), 80); } }, 'SALIR AL MENÚ'),
    h('div', { class: 'keys desk' }, 'El ratón queda capturado mientras juegas. Esc lo suelta.')));
  document.body.append(pauseEl);
  game.onPause = (v) => { pauseEl.style.display = v && goneEl.style.display !== 'flex' ? 'flex' : 'none'; };
  addEventListener('beforeunload', () => { if (game.roomRec) lobby.removeBeacon(game.roomRec.id); });


  /* ---------- navegación con teclado y botón atrás (solo pantallas de menú, nunca en partida) ---------- */
  // pantalla -> a dónde vuelve
  const BACK = { settings: () => UI.show('main'), maps: () => UI.show('main'), multi: () => UI.show('main'), customize: () => document.getElementById('bCustDone').click(), create: () => UI.show(createBack), find: () => goMulti(), ipjoin: () => goMulti(), inet: () => goMulti(), node: () => goMulti() };
  const goBack = () => {
    if (game.phase === 'play' || !UI.current || !BACK[UI.current]) return false;
    if (document.activeElement && document.activeElement.blur) document.activeElement.blur();
    snd('ui_back', true); BACK[UI.current](); return true;
  };
  addEventListener('keydown', (e) => {
    if (game.phase === 'play' || UI.current == null) return;
    if (e.key === 'Escape') { if (goBack()) e.preventDefault(); return; }
    if (UI.current === 'title' && !e.altKey && !e.ctrlKey && !e.metaKey) {
      if (['ArrowDown', 'ArrowUp', 's', 'S', 'w', 'W'].includes(e.key)) { e.preventDefault(); tFocus(tIdx + (/Down|s|S/.test(e.key) ? 1 : -1)); }
      else if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); tBtns[tIdx].click(); }
      return;
    }
    if (UI.current !== 'main' || e.altKey || e.ctrlKey || e.metaKey) return;
    const t = e.target, typing = t && (t.tagName === 'INPUT' || t.tagName === 'SELECT' || t.tagName === 'TEXTAREA');
    if (typing) return;
    if (e.key === 'ArrowDown' || e.key === 's' || e.key === 'S') { e.preventDefault(); mFocus(mIdx + 1); }
    else if (e.key === 'ArrowUp' || e.key === 'w' || e.key === 'W') { e.preventDefault(); mFocus(mIdx - 1); }
    else if ((e.key === 'Enter' || e.key === ' ') && !(t && t.tagName === 'BUTTON')) { e.preventDefault(); mOpts[mIdx].click(); }
  });
  // sonido de clic en botones de las pantallas secundarias (la lista principal y la armadura suenan por su cuenta)
  addEventListener('click', (e) => { const b = e.target.closest && e.target.closest('.btn, .mcard, .ch button'); if (b && UI.current && UI.current !== 'main' && UI.current !== 'customize' && game.phase !== 'play') snd(b.classList.contains('pri') ? 'ui_ok' : 'ui_tab', true); });
  document.addEventListener('backbutton', (e) => { if (goBack()) e.preventDefault(); });

  /* texto vertical con la ruta, a la izquierda de cada pantalla */
  const ROUTE = { main: 'MENÚ PRINCIPAL', maps: 'MENÚ PRINCIPAL', settings: 'MENÚ PRINCIPAL', multi: 'MENÚ PRINCIPAL', create: 'MULTIJUGADOR', find: 'MULTIJUGADOR', ipjoin: 'MULTIJUGADOR', inet: 'MULTIJUGADOR', node: 'MULTIJUGADOR', lobby: 'MULTIJUGADOR', customize: 'ARMADURA' };
  for (const k in ROUTE) { const el = UI.screens[k]; if (el) el.prepend(h('div', { class: 'vtxt', 'aria-hidden': 'true' }, ROUTE[k])); }
  queueMicrotask(() => { const el = UI.screens.customize; if (el && !el.querySelector('.vtxt')) el.prepend(h('div', { class: 'vtxt', 'aria-hidden': 'true' }, ROUTE.customize)); });

  return { main, open, refresh, probe };
}
