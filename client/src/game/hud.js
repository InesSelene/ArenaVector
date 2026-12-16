// HUD estilo arena clásico: escudo en cápsula (arriba-centro), arma con marcas de bala (arriba-izq), rastreador de movimiento, marcador, retícula por arma, indicadores de daño, feed.
import { h, esc } from '../engine/UI.js';
import { WEAPONS, iconURL, reticleColor } from './weapons.js';
import { aimState } from './viewmodel.js';

const PIPS = 8, MAXMARK = 60, PERROW = 30;
/** Superposición de miras de lente: rail = visor a pantalla completa (retícula con mil-dots, escala de distancia, tinte azul); lens = anillo de la mira 2x. */
const SCOPE_SVG = (() => {
  let d = '<svg viewBox="-100 -100 200 200" preserveAspectRatio="xMidYMid meet"><defs><radialGradient id="sg" cx="0" cy="0" r="1" gradientUnits="userSpaceOnUse" gradientTransform="scale(96)"><stop offset="0" stop-color="#2a6cff" stop-opacity="0"/><stop offset=".7" stop-color="#2a6cff" stop-opacity=".05"/><stop offset=".95" stop-color="#0a1230" stop-opacity=".4"/><stop offset="1" stop-color="#000" stop-opacity=".7"/></radialGradient></defs>';
  d += '<circle class="tint" r="96" fill="url(#sg)"/><circle r="96" fill="none" stroke="#05080c" stroke-width="3"/><circle r="94.5" fill="none" stroke="rgba(120,170,255,.35)" stroke-width=".6"/>';
  d += '<g class="reticle" stroke="#0b0f14" fill="#0b0f14" stroke-linecap="round">';
  d += '<path d="M-96 0H-9M9 0H96M0 -96V-9M0 9V96" stroke-width=".5" opacity=".9"/><path d="M-96 0H-26M26 0H96M0 -96V-26M0 26V96" stroke-width=".9"/>';
  d += '<path d="M-26 0H-9M9 0H26M0 26V9M0 -9V-26" stroke-width=".35"/>'; // trazos finos centrales
  for (let i = 1; i <= 8; i++) { const p = i * 9 + 9; d += `<circle cx="${p}" r=".9" stroke="none"/><circle cx="${-p}" r=".9" stroke="none"/><circle cy="${p}" r=".9" stroke="none"/>`; if (i < 5) d += `<circle cy="${-p}" r=".9" stroke="none"/>`; }
  d += '</g><g class="scale" fill="rgba(230,240,255,.75)" font-size="3.2" font-family="monospace" text-anchor="middle">';
  d += '<path d="M-60 80H60" stroke="rgba(230,240,255,.5)" stroke-width=".4"/>';
  for (let i = -6; i <= 6; i++) d += `<path d="M${i * 10} 80v${i % 2 ? 2 : 4}" stroke="rgba(230,240,255,.6)" stroke-width=".4"/>`;
  for (const [x, t] of [[-40, '100'], [-20, '200'], [0, '300'], [20, '400'], [40, '500']]) d += `<text x="${x}" y="88">${t}</text>`;
  d += '<text x="0" y="-84" fill="rgba(120,200,255,.8)">RIEL · 4×</text></g>';
  d += '<g class="lensret" stroke="#ff5a4a" stroke-width=".7" fill="none" stroke-linecap="round"><path d="M-9 8L0 -2L9 8" stroke-width="1.1"/><circle r=".9" fill="#ff5a4a" stroke="none"/><path d="M-14 0H-6M6 0H14" stroke-width=".6"/></g>';
  return d + '</svg>';
})();
const txt = (el, v) => { if (el._v !== v) { el._v = v; el.textContent = v; } };
const sty = (el, k, v) => { const key = '_' + k; if (el[key] !== v) { el[key] = v; el.style[k] = v; } };

/** HUD en rejilla fija (cambia la posición según escritorio/móvil con CSS):
 *  arriba-centro escudo+vida · arriba-izq arma, marcas de bala y granadas · izq. rastreador de movimiento ·
 *  marcador escritorio abajo-der / móvil arriba-der · feed de bajas · centro retícula, marcadores y avisos. */
export class HUD {
  constructor(touch) {
    this.touch = touch;
    const root = (this.root = h('div', { id: 'hud' }));
    // --- arriba centro: escudo (una sola barra en cápsula con marcas cada 10 %) + vida en 8 pips
    this.shFill = h('i'); this.shNum = h('b', {}, '100');
    this.shield = h('div', { class: 'shield' }, this.shFill, h('span', { class: 'ticks' }));
    this.pips = []; const pipBox = h('div', { class: 'pips' });
    for (let i = 0; i < PIPS; i++) { const p = h('i', { class: 'pip' }); this.pips.push(p); pipBox.append(p); }
    this.vitals = h('div', { id: 'vitals' }, h('div', { class: 'shrow' }, this.shield, this.shNum), pipBox);
    root.append(this.vitals);
    // --- marcador (escritorio abajo-der: tiempo y dos barras; móvil arriba-der en una línea)
    this.sMe = h('b', { class: 'num' }, '0'); this.sLead = h('b', { class: 'num' }, '0'); this.sLim = h('span', { class: 'lim' }, '/15'); this.timer = h('b', { class: 'timer' }, '10:00');
    this.leadN = h('span', { class: 'ln' }, ''); this.meBar = h('i'); this.leadBar = h('i');
    root.append(h('div', { id: 'topc' }, this.timer,
      h('div', { class: 'sb me' }, h('span', { class: 'lbl' }, 'TÚ'), h('span', { class: 'sbar' }, this.meBar), h('span', { class: 'nums' }, this.sMe)),
      h('div', { class: 'sb ld' }, h('span', { class: 'lbl' }, 'LÍDER ', this.leadN), h('span', { class: 'sbar' }, this.leadBar), h('span', { class: 'nums' }, this.sLead, this.sLim))));
    // --- rastreador de movimiento
    this.radar = h('canvas', { id: 'radar', width: 160, height: 160 });
    root.append(this.radar);
    this.rctx = this.radar.getContext('2d');
    // --- centro
    this.xh = h('canvas', { id: 'xh', width: 168, height: 168 }); this.xctx = this.xh.getContext('2d');
    this.hitm = h('div', { id: 'hitm' }, h('i'), h('i'), h('i'), h('i')); this.killm = h('div', { id: 'killm' }, h('i'), h('i'));
    this.rbar = h('div', { id: 'rbar' }, h('i')); this.warn = h('div', { id: 'warn' });
    this.scope = h('div', { id: 'scope' }); this.scope.innerHTML = SCOPE_SVG; this.lastRc = 0; this.rcol = null;
    root.append(this.xh, this.hitm, this.killm, this.rbar, this.warn);
    // --- arriba izquierda: arma (icono, cargador, marcas de bala o barra de calor), segunda arma y granadas
    this.wicon = h('img', { class: 'wicon', alt: '' }); this.am = h('b', { class: 'am' }, '36'); this.rs = h('span', { class: 'rs' }, '/ 144');
    this.mag = h('i'); this.heat = h('div', { class: 'magbar' }, this.mag); this.wname = h('small', { class: 'wname' });
    this.ticks = h('canvas', { class: 'mticks', width: 180, height: 28 }); this.tctx = this.ticks.getContext('2d'); this.tkey = '';
    this.w2 = h('div', { class: 'w2' }, h('img', { alt: '' }), h('span'));
    this.gi = [h('i', { class: 'gi' }), h('i', { class: 'gi' })]; this.gn = h('b', { class: 'gn' }, '2'); this.gren = h('div', { class: 'gren', title: 'Granadas' }, this.gi, this.gn);
    root.append(h('div', { id: 'wpn', class: 'hp' }, h('div', { class: 'wtop' }, this.wicon, this.wname), h('div', { class: 'ammo' }, this.am, this.rs), this.ticks, this.heat, h('div', { class: 'row2w' }, this.w2, this.gren)));
    // --- avisos
    this.prompt = h('div', { id: 'prompt' }, h('span'), h('div', { class: 'pbar' }, h('i')));
    this.center = h('div', { id: 'center' });
    this.feedEl = h('div', { id: 'feed' }); this.dirs = h('div', { id: 'dirs' }); this.vig = h('div', { id: 'vig' });
    this.visor = h('div', { id: 'visor' }, h('i'), h('i'), h('i'), h('i'));
    this.fps = h('div', { id: 'fps' }); this.board = h('div', { id: 'board' }); this.toastEl = h('div', { id: 'gtip' });
    root.prepend(this.scope, this.visor, this.vig, this.dirs);
    root.append(this.prompt, this.center, this.feedEl, this.fps, this.board, this.toastEl);
    this.arcs = []; this.lastXh = ''; this.radarT = 0; this._pn = -1;
    this.W = null;
  }
  mount(parent) { parent.append(this.root); }
  show(v) { this.root.style.display = v ? 'block' : 'none'; }

  esc(s) { return esc(s); }
  feed(html, ms = 5000) {
    const d = h('div'); d.innerHTML = html; this.feedEl.prepend(d);
    setTimeout(() => d.remove(), ms);
    while (this.feedEl.children.length > 4) this.feedEl.lastChild.remove();
  }
  killFeed(k, v, wkey, head, wname) {
    const ic = wkey && WEAPONS[wkey] ? `<img src="${iconURL(wkey)}" alt="" class="ficon">` : `<small>${esc(wname || '')}</small>`;
    this.feed(k ? `<b style="color:${k.color}">${esc(k.name)}</b> ${ic}${head ? '<small class="hs">cabeza</small>' : ''} <b style="color:${v.color}">${esc(v.name)}</b>` : `<b>${esc(v.name)}</b> cayó`);
  }
  /** kind: 'shield' (azul) | 'health' (blanco) | 'head' (rojo) | 'kill'/true (X grande). */
  hitMarker(kind) {
    if (kind === true) kind = 'kill';
    if (kind === false || kind == null) kind = 'health';
    const kill = kind === 'kill', el = kill ? this.killm : this.hitm;
    if (!kill) el.className = kind;
    el.classList.add('on'); clearTimeout(el._t);
    el._t = setTimeout(() => el.classList.remove('on'), kill ? 450 : 130);
  }
  hurtFrom(angleWorld) {
    this.vig.style.opacity = 1; clearTimeout(this._vt); this._vt = setTimeout(() => (this.vig.style.opacity = 0), 160);
    if (angleWorld == null) return;
    const e = h('div', { class: 'darc' }); e.a = angleWorld; e.life = 1.6; this.dirs.append(e); this.arcs.push(e);
    while (this.arcs.length > 5) this.arcs.shift().remove();
  }
  tip(msg, ms = 1600) { txt(this.toastEl, msg); this.toastEl.style.opacity = 1; clearTimeout(this._tt); this._tt = setTimeout(() => (this.toastEl.style.opacity = 0), ms); }
  setCenter(msg) { txt(this.center, msg); }
  setPrompt(msg, prog) {
    if (!msg) { sty(this.prompt, 'display', 'none'); return; }
    sty(this.prompt, 'display', 'flex'); txt(this.prompt.firstChild, msg);
    sty(this.prompt.lastChild.firstChild, 'width', Math.round(prog * 100) + '%');
  }

  /** Retículas de fuego de cadera: línea nítida con contorno oscuro; gap = apertura (px). */
  drawReticle(type, gap, hide, col = '#ffffff') {
    const key = type + '|' + Math.round(gap) + '|' + hide + col;
    if (key === this.lastXh) return; this.lastXh = key;
    const g = this.xctx, c = 84; g.clearRect(0, 0, 168, 168);
    if (hide) return;
    g.lineCap = 'round'; g.lineJoin = 'round';
    const gp = Math.min(62, Math.max(7, gap));
    // cada trazo se dibuja dos veces: contorno oscuro y color
    const pass = (fn) => { g.strokeStyle = 'rgba(0,0,0,.75)'; g.fillStyle = 'rgba(0,0,0,.75)'; g.lineWidth = 5.4; fn(true); g.strokeStyle = col; g.fillStyle = col; g.lineWidth = 2.6; fn(false); };
    const L = (a, b, x, y) => { g.beginPath(); g.moveTo(c + a, c + b); g.lineTo(c + x, c + y); g.stroke(); };
    const dot = (r, o) => { g.beginPath(); g.arc(c, c, r + (o ? 1.4 : 0), 0, 7); g.fill(); };
    const T = 13; // largo de los trazos
    if (type === 'circle') pass((o) => { g.beginPath(); g.arc(c, c, gp + 4, 0, 7); g.stroke(); dot(2.2, o); for (const a of [0, 1, 2, 3]) { const x = Math.cos(a * 1.5708), y = Math.sin(a * 1.5708); L(x * (gp + 4), y * (gp + 4), x * (gp + 12), y * (gp + 12)); } });
    else if (type === 'cross') pass(() => { L(-gp - T, 0, -gp, 0); L(gp, 0, gp + T, 0); L(0, -gp - T, 0, -gp); L(0, gp, 0, gp + T); });
    else if (type === 'fork') pass((o) => { for (const s of [-1, 1]) { g.beginPath(); g.arc(c, c, gp + 6, s > 0 ? -0.8 : Math.PI - 0.8, s > 0 ? 0.8 : Math.PI + 0.8); g.stroke(); } dot(2, o); });
    else if (type === 'ring') pass((o) => { g.beginPath(); g.arc(c, c, 19, 0, 7); g.stroke(); L(-33, 0, -23, 0); L(23, 0, 33, 0); L(0, 23, 0, 33); L(0, -33, 0, -23); dot(2, o); });
    else pass((o) => { dot(2.6, o); const q = Math.min(54, gp + 6); L(-q - T, 0, -q, 0); L(q, 0, q + T, 0); L(0, q, 0, q + T); });
  }

  /** Estado por fotograma. */
  frame(dt, s) {
    const me = s.me; if (!me) return;
    // escudo (barra continua) y vida (pips)
    const sh = Math.max(0, Math.min(100, me.sh));
    sty(this.shFill, 'width', sh + '%'); this.vitals.classList.toggle('low', sh < 30); txt(this.shNum, String(Math.ceil(sh)));
    const pn = Math.max(0, Math.ceil(me.hp / (100 / PIPS))), lowhp = me.hp < 35, pk = pn + (lowhp ? 'l' : '');
    if (this._pk !== pk) { this._pk = pk; this.pips.forEach((p, i) => { p.classList.toggle('on', i < pn); p.classList.toggle('low', lowhp); }); }
    // arma
    const sl = s.slot, W = s.W;
    if (sl) {
      if (this.wicon._k !== sl.k) { this.wicon._k = sl.k; this.wicon.src = iconURL(sl.k); txt(this.wname, W.name); }
      sty(this.heat, 'display', W.heat ? 'block' : 'none'); sty(this.ticks, 'display', W.heat ? 'none' : 'block');
      if (W.heat) { txt(this.am, 'CALOR'); txt(this.rs, Math.round(sl.h * 100) + '%'); sty(this.mag, 'width', Math.round(sl.h * 100) + '%'); this.mag.classList.toggle('hot', sl.h > 0.7); }
      else { txt(this.am, s.reloadP > 0 ? '···' : String(sl.a)); txt(this.rs, '/ ' + sl.r); this.drawTicks(sl.k, sl.a, W.mag); }
      this.am.classList.toggle('empty', !W.heat && sl.a === 0);
      const o = s.other;
      this.w2.style.display = o ? 'flex' : 'none';
      if (o) { const im = this.w2.firstChild; if (im._k !== o.k) { im._k = o.k; im.src = iconURL(o.k, '#9fb0bb'); } txt(this.w2.lastChild, WEAPONS[o.k].heat ? 'calor' : o.a + ' / ' + o.r); }
      this.gi.forEach((g, i) => g.classList.toggle('off', i >= s.grenades)); txt(this.gn, '×' + s.grenades);
      // avisos y barra de recarga/calor
      let warn = '';
      if (s.reloadP > 0) warn = W.heat ? 'VENTILANDO' : 'RECARGANDO';
      else if (W.heat && sl.h >= 1) warn = 'SOBRECALENTADO';
      else if (!W.heat && sl.a === 0 && sl.r === 0) warn = 'SIN MUNICIÓN';
      else if (!W.heat && sl.a === 0) warn = 'PULSA R';
      txt(this.warn, warn); this.warn.classList.toggle('bad', warn === 'SIN MUNICIÓN' || warn === 'SOBRECALENTADO');
      const bar = s.reloadP > 0 ? s.reloadP : W.heat ? sl.h : s.charge;
      sty(this.rbar, 'opacity', bar > 0 && bar < 1 || (W.heat && sl.h > 0.02) ? 1 : 0);
      sty(this.rbar.firstChild, 'width', Math.round(Math.min(1, bar) * 100) + '%');
      this.rbar.classList.toggle('hot', !!W.heat);
      // retícula
      const px = (s.spread * (s.vh / 2)) / Math.tan(s.fov / 2);
      // en ADS el arma tiene su propia mira en el modelo 3D: se oculta la retícula del HUD
      const ads = aimState.ads, adsHide = ads > 0.35 && !!aimState.optic;
      this.lastRc -= dt;
      if (this.lastRc <= 0) { this.lastRc = 0.5; this.rcol = reticleColor(); }
      const base = this.rcol || '#ffffff';
      this.drawReticle(W.reticle, px, s.scoped || adsHide || !s.alive, aimState.enemy ? '#ff4040' : base);
      sty(this.xh, 'opacity', Math.max(0, 1 - ads * 3));
      const lens = ads > 0.88 && !s.scoped && aimState.optic && aimState.optic.type === 'lens';
      this.scope.className = s.scoped ? 'rail' : lens ? 'lens' : '';
      sty(this.scope, 'display', s.scoped || lens ? 'block' : 'none');
      sty(this.scope, 'opacity', s.scoped ? 1 : Math.min(1, (ads - 0.88) / 0.12));
    } else sty(this.scope, 'display', 'none');
    // direcciones de daño
    for (let i = this.arcs.length - 1; i >= 0; i--) {
      const e = this.arcs[i]; e.life -= dt;
      if (e.life <= 0) { e.remove(); this.arcs.splice(i, 1); continue; }
      e.style.transform = `rotate(${(e.a - s.yaw).toFixed(3)}rad)`; e.style.opacity = Math.min(1, e.life);
    }
    // radar
    this.radarT -= dt;
    if (this.radarT <= 0) { this.radarT = 0.1; this.drawRadar(s); }
    // cabecera
    txt(this.sMe, String(s.myK)); txt(this.sLead, String(s.leadK)); txt(this.leadN, s.leadMe ? '' : s.leadName); txt(this.sLim, '/' + s.limit); txt(this.timer, s.timeText);
    const lim = Math.max(1, s.limit || 1); sty(this.meBar, 'width', Math.min(100, (s.myK / lim) * 100) + '%'); sty(this.leadBar, 'width', Math.min(100, (s.leadK / lim) * 100) + '%');
    if (s.fps != null) { sty(this.fps, 'display', 'block'); txt(this.fps, s.fps + ' FPS'); } else sty(this.fps, 'display', 'none');
    if (s.board) { sty(this.board, 'display', 'block'); this.drawBoard(s.players, s.myId); } else sty(this.board, 'display', 'none');
  }
  /** Marcas de bala: una raya por bala (se agrupan si el cargador pasa de 60); solo se redibuja si cambia (arma, balas, cargador). */
  drawTicks(k, a, mag) {
    const key = k + '|' + a + '|' + mag; if (key === this.tkey) return; this.tkey = key;
    const g = this.tctx, grp = Math.max(1, Math.ceil(mag / MAXMARK)), n = Math.ceil(mag / grp), on = Math.ceil(a / grp), rows = Math.ceil(n / PERROW), per = Math.min(n, PERROW), cw = 180 / per, rh = 28 / Math.max(2, rows);
    g.clearRect(0, 0, 180, 28);
    for (let i = 0; i < n; i++) {
      const r = Math.floor(i / PERROW), c = i % PERROW, x = c * cw + cw / 2, y = r * rh, lit = i < on;
      g.fillStyle = lit ? (a / mag < 0.25 ? '#ff6a5a' : '#f2fbff') : 'rgba(255,255,255,.16)';
      g.fillRect(Math.round(x - Math.min(4, Math.max(1, cw * 0.25))), y + 1, Math.min(8, Math.max(2, cw * 0.5)), rh - 3);
    }
  }
  /** Rastreador de movimiento: anillos, cuña de visión, barrido y enemigos (rojo; más grandes si disparan). */
  drawRadar(s) {
    const g = this.rctx, c = 80, R = 25, rr = 70, t = (performance.now() % 1500) / 1500;
    g.clearRect(0, 0, 160, 160);
    g.fillStyle = 'rgba(6,14,20,.66)'; g.beginPath(); g.arc(c, c, 77, 0, 7); g.fill();
    g.fillStyle = 'rgba(71,230,255,.13)'; g.beginPath(); g.moveTo(c, c); g.arc(c, c, 77, -Math.PI / 2 - 0.62, -Math.PI / 2 + 0.62); g.closePath(); g.fill();
    g.lineWidth = 1.5; g.strokeStyle = 'rgba(71,230,255,.55)'; g.beginPath(); g.arc(c, c, 77, 0, 7); g.stroke();
    g.lineWidth = 1; g.strokeStyle = 'rgba(71,230,255,.2)'; for (const r of [26, 51]) { g.beginPath(); g.arc(c, c, r, 0, 7); g.stroke(); }
    g.beginPath(); g.moveTo(c, 4); g.lineTo(c, 156); g.moveTo(4, c); g.lineTo(156, c); g.stroke();
    g.strokeStyle = `rgba(71,230,255,${(0.55 * (1 - t)).toFixed(2)})`; g.lineWidth = 2; g.beginPath(); g.arc(c, c, 6 + t * 70, 0, 7); g.stroke();
    const sy = Math.sin(s.yaw), cy = Math.cos(s.yaw);
    for (const e of s.radar) {
      const dx = e.x - s.px, dz = e.z - s.pz;
      const rx = dx * cy - dz * sy, rz = dx * sy + dz * cy; // x derecha, z adelante
      const d = Math.hypot(rx, rz); if (d > R) continue;
      const f = rr / R, X = c + rx * f, Y = c - rz * f, big = !!e.fire;
      g.fillStyle = '#ff4a4a'; g.shadowColor = 'rgba(255,60,60,.9)'; g.shadowBlur = big ? 8 : 3;
      g.beginPath(); g.arc(X, Y, big ? 6 : 4, 0, 7); g.fill(); g.shadowBlur = 0;
      if (big) { g.strokeStyle = 'rgba(255,120,120,.8)'; g.lineWidth = 1.2; g.beginPath(); g.arc(X, Y, 9, 0, 7); g.stroke(); }
    }
    g.fillStyle = '#47e6ff'; g.beginPath(); g.moveTo(c, c - 8); g.lineTo(c + 6, c + 6); g.lineTo(c, c + 3); g.lineTo(c - 6, c + 6); g.closePath(); g.fill();
    g.fillStyle = 'rgba(190,235,245,.75)'; g.font = '600 11px sans-serif'; g.textAlign = 'center'; g.fillText(R + ' m', c, 150);
  }
  drawBoard(list, myId) {
    const sig = list.map((p) => p.id + p.k + ':' + p.d).join();
    if (this.board._sig === sig) return; this.board._sig = sig;
    this.board.innerHTML = `<table><thead><tr><th>Jugador</th><th>Bajas</th><th>Muertes</th></tr></thead><tbody>${list.map((p) => `<tr class="${p.id === myId ? 'me' : ''}"><td><span class="dot" style="background:${p.color}"></span>${esc(p.name)}${p.id === myId ? ' (tú)' : ''}</td><td>${p.k}</td><td>${p.d}</td></tr>`).join('')}</tbody></table>`;
  }
}

/** Capa táctil: joystick flotante + botones en arco alrededor de FUEGO (grupo escalable 80–130 %). */
export function buildTouchLayer() {
  // iconos SVG en client/public/icons (blanco sobre transparente; también sirven para el motor nativo)
  const ICON = { fire: 'fire', jump: 'jump', reload: 'reload', aim: 'aim', swap: 'swap', grenade: 'grenade', melee: 'melee', crouch: 'crouch', use: 'use', board: 'board', pause: 'pause' };
  const b = (id, a, label, cls = '') => h('div', { class: 'tb ' + cls, id, 'data-a': a, 'aria-label': label, title: label }, h('img', { class: 'tbi', src: './icons/' + ICON[a] + '.svg', alt: '', draggable: 'false' }));
  const joy = h('div', { id: 'joy' }, h('i')), hint = h('div', { id: 'joyHint' });
  const cluster = h('div', { id: 'tcl' },
    b('tFire', 'fire', 'FUEGO'), b('tJump', 'jump', 'SALTO'), b('tReload', 'reload', 'RECARGA'), b('tAim', 'aim', 'MIRA'), b('tSwap', 'swap', 'ARMA'),
    b('tGren', 'grenade', 'GRANADA'), b('tMelee', 'melee', 'GOLPE'), b('tCrouch', 'crouch', 'AGACHAR'), b('tUse', 'use', 'RECOGER', 'use'));
  const layer = h('div', { id: 'touch' }, hint, joy, cluster, b('tFireL', 'fire', 'FUEGO', 'fl'), b('tBoard', 'board', 'MARCADOR'), b('tPause', 'pause', 'PAUSA'));
  return { layer, joy, knob: joy.firstChild, hint };
}
