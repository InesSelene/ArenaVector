// Menús: principal, multijugador (servidor Node / nube), sala de espera, ajustes y pausa.
import { h, UI, esc } from '../engine/UI.js';
import { Storage } from '../engine/Storage.js';
import { QUALITY } from '../engine/Renderer.js';
import { Net } from '../engine/Net.js';

export function initMenu(game, { touch, lobby, defaults }) {
  const S = game.settings, save = () => Storage.set('settings', S);
  const status = (el, msg, bad) => { el.textContent = msg; el.classList.toggle('bad', !!bad); };

  /* ---------- principal ---------- */
  const nm = h('input', { id: 'nm', maxlength: 14, value: game.name, 'aria-label': 'Tu nombre', oninput: () => { game.name = nm.value.trim().slice(0, 14) || 'Soldado'; S.name = game.name; save(); } });
  const main = h('section', { id: 'main' }, h('div', { class: 'card' },
    h('h1', {}, 'Arena Vector'), h('p', { class: 'sub' }, 'Estación Kepler · shooter de arena para 2 a 8 jugadores, en el móvil o en el ordenador.'),
    h('label', { for: 'nm' }, 'Tu nombre'), nm,
    h('button', { class: 'btn pri', id: 'bPractice', type: 'button', onclick: () => { game.audio.resume(); game.startPractice(); } }, 'JUGAR PRÁCTICA'),
    h('button', { class: 'btn', id: 'bMulti', type: 'button', onclick: () => { UI.show('multi'); refresh(); } }, 'MULTIJUGADOR'),
    h('div', { class: 'two' }, h('button', { class: 'btn', id: 'bCust', type: 'button', onclick: () => open('customize') }, 'PERSONALIZAR'), h('button', { class: 'btn', id: 'bSet', type: 'button', onclick: () => UI.show('settings') }, 'AJUSTES')),
    h('div', { class: 'keys desk' }, h('kbd', {}, 'WASD'), ' moverse · ', h('kbd', {}, 'Espacio'), ' saltar · ', h('kbd', {}, 'Clic'), ' disparar · ', h('kbd', {}, 'Clic der.'), ' apuntar · ', h('kbd', {}, 'R'), ' recargar · ', h('kbd', {}, 'E'), ' recoger arma · ', h('kbd', {}, 'Q'), ' cambiar · ', h('kbd', {}, 'G'), ' granada · ', h('kbd', {}, 'V'), ' golpe · ', h('kbd', {}, 'Tab'), ' marcador'),
    h('div', { class: 'keys mob' }, 'Joystick a la izquierda, desliza a la derecha para mirar. Pulsa RECOGER cuando estés sobre un arma en el suelo.')));
  UI.register('main', main);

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
  game.closeCustomize = () => { camFor('main'); game.spin = 0.25; UI.show('main'); };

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
    h('label', {}, 'Dificultad de los bots'), choice('diff', ['Fácil', 'Normal', 'Difícil']),
    h('div', { class: 'mob' },
      h('label', {}, 'Ayuda de puntería (táctil)'), choice('assist', ['Off', 'Baja', 'Alta']),
      check('sAuto', 'Disparo automático al apuntar a un enemigo', 'autofire'),
      check('sFL', 'Botón de fuego también en el lado izquierdo', 'fireLeft'),
      check('sHap', 'Vibración al disparar y acertar', 'haptics'),
      slider('sBtn', 'Tamaño de los botones', 80, 130, 5, 'btnScale', (v) => v + '%')),
    check('sFps', 'Mostrar FPS', 'fps'),
    h('button', { class: 'btn pri', type: 'button', onclick: () => UI.show('main') }, 'VOLVER')));
  UI.register('settings', settings);

  /* ---------- multijugador ---------- */
  const srv = h('input', { id: 'srv', placeholder: location.protocol.startsWith('http') && !location.origin.includes('localhost:') ? location.host : '192.168.1.20:9000', value: S.server || '', 'aria-label': 'Servidor', autocomplete: 'off', oninput: () => { S.server = srv.value.trim(); save(); } });
  const sStatus = h('div', { class: 'status', role: 'status' });
  const list = h('div', { class: 'rooms' }), listInfo = h('small', { class: 'dim' });
  const cloud = h('input', { type: 'checkbox', id: 'cloud', checked: !!S.cloud, onchange: () => { S.cloud = cloud.checked; save(); refresh(); } });
  const rName = h('input', { id: 'rname', maxlength: 24, placeholder: 'Sala de ' + game.name, 'aria-label': 'Nombre de la sala' });
  const rMax = h('select', { id: 'rmax', 'aria-label': 'Máximo de jugadores' }, [2, 3, 4, 5, 6, 7, 8].map((n) => h('option', { value: n, selected: n === 8 }, n + ' jugadores')));
  const rKills = h('select', { id: 'rkills', 'aria-label': 'Límite de bajas' }, [5, 10, 15, 20, 30].map((n) => h('option', { value: n, selected: n === 15 }, 'Hasta ' + n + ' bajas')));
  const rBots = h('select', { id: 'rbots', 'aria-label': 'Bots en la sala' }, [0, 1, 2, 3, 4, 5, 6].map((n) => h('option', { value: n }, n ? 'Bots en la sala: ' + n : 'Bots en la sala: 0')));
  const code = h('input', { id: 'code', maxlength: 5, placeholder: 'ABCDE', autocomplete: 'off', style: 'text-transform:uppercase', 'aria-label': 'Código de sala' });
  const mStatus = h('div', { class: 'status', role: 'status' });

  const base = () => srv.value.trim() || (location.protocol.startsWith('http') ? location.origin : '');
  const signal = () => (cloud.checked ? null : lobby.parts());
  async function probe() {
    if (cloud.checked) { status(sStatus, 'Modo nube de PeerJS: se usa un código de 5 letras, sin lista de salas.'); return false; }
    lobby.setBase(base());
    if (!lobby.base) { status(sStatus, 'Escribe la dirección del servidor, p. ej. 192.168.1.20:9000', true); return false; }
    status(sStatus, 'Probando conexión…');
    try { const r = await lobby.health(); status(sStatus, `Conectado · ${r.rooms} sala(s) · ${r.ping} ms`); return true; }
    catch (e) { status(sStatus, e.message + '. Revisa la IP y que el servidor esté en marcha (npm start).', true); return false; }
  }
  async function refresh() {
    list.replaceChildren(); listInfo.textContent = '';
    document.body.classList.toggle('cloudmode', cloud.checked);
    if (cloud.checked) { await probe(); return; }
    if (!(await probe())) return;
    try {
      const { rooms, ping } = await lobby.list();
      listInfo.textContent = rooms.length ? `${rooms.length} sala(s)` : 'No hay salas abiertas. ¡Crea la primera!';
      for (const r of rooms) {
        const full = r.players >= r.max;
        list.append(h('button', { type: 'button', class: 'room', disabled: full, onclick: () => joinTarget(r.hostPeerId) },
          h('b', {}, r.name), h('span', {}, `${r.players}/${r.max}`), h('span', {}, r.map), h('span', { class: 'ping' }, ping + ' ms'), h('small', {}, r.code)));
      }
    } catch (e) { status(sStatus, e.message, true); }
  }
  async function joinTarget(target) {
    if (!Net.available()) return status(mStatus, 'Este navegador no admite WebRTC.', true);
    game.audio.resume(); status(mStatus, 'Conectando…');
    try { await game.joinRoom(target, signal()); showLobby(); status(mStatus, ''); }
    catch (e) { game.backToMenu(); status(mStatus, e.type === 'peer-unavailable' ? 'No existe esa sala (ya se cerró).' : 'No se pudo conectar: ' + (e.message || e.type), true); }
  }
  async function joinByCode() {
    const c = code.value.trim().toUpperCase();
    if (c.length !== 5) return status(mStatus, 'Escribe el código de 5 letras de la sala.', true);
    if (cloud.checked) return joinTarget(c);
    lobby.setBase(base());
    try { const r = await lobby.byCode(c); joinTarget(r.hostPeerId); } catch (e) { status(mStatus, e.message, true); }
  }
  async function create() {
    if (!Net.available()) return status(mStatus, 'Este navegador no admite WebRTC.', true);
    if (!cloud.checked) { lobby.setBase(base()); if (!(await probe())) return; }
    game.audio.resume(); status(mStatus, 'Abriendo sala…');
    try {
      const shown = await game.hostRoom({ name: rName.value.trim() || 'Sala de ' + game.name, max: +rMax.value, kills: +rKills.value, bots: +rBots.value, signal: signal(), useServer: !cloud.checked });
      showLobby(shown); status(mStatus, '');
    } catch (e) { game.backToMenu(); status(mStatus, 'No se pudo crear la sala: ' + (e.type || e.message), true); }
  }
  const multi = h('section', { id: 'multi' }, h('div', { class: 'card wide cols' },
    h('div', { class: 'col' }, h('h2', {}, 'Multijugador'),
      h('label', { for: 'srv' }, 'Servidor (IP:puerto)'), srv,
      h('div', { class: 'two' }, h('button', { class: 'btn', id: 'bProbe', type: 'button', onclick: () => probe() }, 'Probar conexión'), h('button', { class: 'btn', id: 'bRefresh', type: 'button', onclick: refresh }, 'Actualizar')),
      sStatus,
      h('label', { class: 'chk', for: 'cloud' }, cloud, 'Nube de PeerJS (código), sin servidor Node'),
      h('div', { class: 'listHead' }, h('label', {}, 'Salas abiertas'), listInfo), list),
    h('div', { class: 'col' },
      h('label', { for: 'rname' }, 'Crear sala'), rName, h('div', { class: 'two' }, rMax, rKills), rBots,
      h('button', { class: 'btn pri', id: 'bCreate', type: 'button', onclick: create }, 'CREAR SALA'),
      h('label', { for: 'code' }, 'Unirse con código'), h('div', { class: 'two' }, code, h('button', { class: 'btn nomt', id: 'bJoin', type: 'button', onclick: joinByCode }, 'UNIRSE')),
      mStatus, h('button', { class: 'btn', type: 'button', onclick: () => UI.show('main') }, 'VOLVER'))));
  UI.register('multi', multi);

  /* ---------- sala de espera ---------- */
  const lTitle = h('h2', {}, 'Sala'), lCode = h('div', { class: 'bigcode' }), lList = h('div', { class: 'plist' }), lNote = h('div', { class: 'status' });
  const bStart = h('button', { class: 'btn pri', id: 'bStart', type: 'button', onclick: () => game.startHosted() }, 'EMPEZAR');
  const lobbyEl = h('section', { id: 'lobby' }, h('div', { class: 'card wide' }, lTitle, h('label', {}, 'Código de sala'), lCode, h('label', {}, 'Jugadores'), lList, lNote, bStart,
    h('button', { class: 'btn', type: 'button', onclick: () => { game.backToMenu(); UI.show('multi'); refresh(); } }, 'SALIR')));
  UI.register('lobby', lobbyEl);
  function showLobby() {
    const host = game.mode === 'host';
    lTitle.textContent = game.roomName || 'Sala';
    lCode.textContent = game.net.code || '';
    bStart.style.display = host ? 'block' : 'none';
    lNote.textContent = host ? 'Cuando estéis todos, pulsa EMPEZAR. También se puede entrar con la partida en curso.' : 'Esperando a que el anfitrión empiece…';
    drawRoster(Object.values(game.P)); UI.show('lobby');
  }
  function drawRoster(players) {
    lList.innerHTML = players.map((p) => `<div class="pl"><span class="dot" style="background:${p.color}"></span>${esc(p.name)}${p.id === game.myId ? ' (tú)' : ''}${p.id === 'h' ? ' · anfitrión' : ''}</div>`).join('');
  }
  game.onRoster = (pl) => { if (UI.current === 'lobby') { drawRoster(pl); lCode.textContent = game.net.code || lCode.textContent; } };
  game.onLobbyEvent = (ev) => {
    if (ev === 'welcome' && UI.current !== 'lobby' && game.phase === 'lobby') showLobby();
    else if (ev === 'welcome') showLobby();
    if (ev === 'closed' && game.phase === 'lobby') { game.backToMenu(); UI.show('multi'); status(mStatus, 'El anfitrión cerró la sala.', true); }
    if (ev === 'full') { game.backToMenu(); UI.show('multi'); status(mStatus, 'La sala está llena.', true); }
  };

  /* ---------- pausa ---------- */
  const pauseEl = h('div', { id: 'pause' }, h('div', { class: 'card' }, h('h2', {}, 'Pausa'),
    h('button', { class: 'btn pri', id: 'bResume', type: 'button', onclick: () => game.resume() }, 'VOLVER A LA ARENA'),
    h('button', { class: 'btn', id: 'bExit', type: 'button', onclick: () => { game.leave(); setTimeout(() => location.reload(), 80); } }, 'SALIR AL MENÚ'),
    h('div', { class: 'keys desk' }, 'El ratón queda capturado mientras juegas. Esc lo suelta.')));
  document.body.append(pauseEl);
  game.onPause = (v) => { pauseEl.style.display = v ? 'flex' : 'none'; };
  addEventListener('beforeunload', () => { if (game.roomRec) lobby.removeBeacon(game.roomRec.id); });

  return { main, open, refresh, probe };
}
