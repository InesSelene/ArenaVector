// HUD: escudo en arco segmentado, vida, arma y munición, retícula por arma, radar, indicadores de daño, feed, marcador.
import { h, esc } from '../engine/UI.js';
import { WEAPONS, iconURL, reticleColor } from './weapons.js';
import { aimState } from './viewmodel.js';

const SEG = 10;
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

/** HUD en rejilla fija (mismas zonas en escritorio y móvil; solo cambia la escala):
 *  arriba-centro marcador+tiempo · arriba-izq escudo+vida · arriba-der feed de bajas · izq radar ·
 *  abajo-der arma/munición/granadas · centro retícula, marcadores y avisos. */
export class HUD {
  constructor(touch) {
    this.touch = touch;
    const root = (this.root = h('div', { id: 'hud' }));
    // --- arriba izquierda: escudo (barra segmentada grande) + vida (fina)
    this.segs = []; const segBox = h('div', { class: 'shbar' });
    for (let i = 0; i < SEG; i++) { const f = h('i'); this.segs.push(f); segBox.append(h('span', { class: 'seg' }, f)); }
    this.shNum = h('b', {}, '100'); this.hpNum = h('b', {}, '100');
    this.hpBar = h('i'); this.hpBox = h('div', { class: 'hpBar' }, this.hpBar);
    root.append(h('div', { id: 'vitals', class: 'hp' }, segBox, this.hpBox, h('div', { class: 'vnum' }, h('span', {}, 'ESCUDO ', this.shNum), h('span', {}, 'VIDA ', this.hpNum))));
    // --- arriba centro: marcador + tiempo
    this.sMe = h('b', {}, '0'); this.sLead = h('b', {}, '0'); this.sLim = h('span', {}, '/15'); this.timer = h('b', { class: 'timer' }, '10:00');
    this.leadN = h('span', { class: 'ln' }, '');
    root.append(h('div', { id: 'topc', class: 'hp' }, h('span', { class: 'sc' }, 'TÚ ', this.sMe), h('span', { class: 'sc' }, 'LÍDER ', this.leadN, this.sLead, this.sLim), this.timer));
    this.radar = h('canvas', { id: 'radar', width: 120, height: 120 });
    root.append(this.radar);
    this.rctx = this.radar.getContext('2d');
    // --- centro
    this.xh = h('canvas', { id: 'xh', width: 168, height: 168 }); this.xctx = this.xh.getContext('2d');
    this.hitm = h('div', { id: 'hitm' }, h('i'), h('i'), h('i'), h('i')); this.killm = h('div', { id: 'killm' }, h('i'), h('i'));
    this.rbar = h('div', { id: 'rbar' }, h('i')); this.warn = h('div', { id: 'warn' });
    this.scope = h('div', { id: 'scope' }); this.scope.innerHTML = SCOPE_SVG; this.lastRc = 0; this.rcol = null;
    root.append(this.xh, this.hitm, this.killm, this.rbar, this.warn);
    // --- abajo derecha: arma
    this.wicon = h('img', { class: 'wicon', alt: '' }); this.am = h('b', { class: 'am' }, '36'); this.rs = h('span', { class: 'rs' }, '/ 144');
    this.mag = h('i'); this.wname = h('small', { class: 'wname' }); this.w2 = h('div', { class: 'w2' }, h('img', { alt: '' }), h('span'));
    this.gren = h('div', { class: 'gren' });
    root.append(h('div', { id: 'wpn', class: 'hp' }, h('div', { class: 'row' }, this.wicon, h('div', { class: 'ammo' }, this.am, this.rs)), h('div', { class: 'magbar' }, this.mag), h('div', { class: 'row2w' }, this.wname, this.w2, this.gren)));
    // --- avisos
    this.prompt = h('div', { id: 'prompt' }, h('span'), h('div', { class: 'pbar' }, h('i')));
    this.center = h('div', { id: 'center' });
    this.feedEl = h('div', { id: 'feed' }); this.dirs = h('div', { id: 'dirs' }); this.vig = h('div', { id: 'vig' });
    this.fps = h('div', { id: 'fps' }); this.board = h('div', { id: 'board' }); this.toastEl = h('div', { id: 'gtip' });
    root.prepend(this.scope, this.vig, this.dirs);
    root.append(this.prompt, this.center, this.feedEl, this.fps, this.board, this.toastEl);
    this.arcs = []; this.lastXh = ''; this.radarT = 0;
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
    // escudo (segmentos con relleno parcial) y vida
    for (let i = 0; i < SEG; i++) { const f = Math.max(0, Math.min(1, me.sh / (100 / SEG) - i)), w = Math.round(f * 100) + '%'; sty(this.segs[i], 'width', w); }
    this.segs[0].parentNode.parentNode.classList.toggle('low', me.sh < 30);
    txt(this.hpNum, String(Math.ceil(me.hp))); txt(this.shNum, String(Math.ceil(me.sh)));
    sty(this.hpBar, 'width', me.hp + '%'); this.hpBox.classList.toggle('low', me.hp < 35);
    // arma
    const sl = s.slot, W = s.W;
    if (sl) {
      if (this.wicon._k !== sl.k) { this.wicon._k = sl.k; this.wicon.src = iconURL(sl.k); txt(this.wname, W.name); }
      if (W.heat) { txt(this.am, 'CALOR'); txt(this.rs, Math.round(sl.h * 100) + '%'); sty(this.mag, 'width', Math.round(sl.h * 100) + '%'); this.mag.classList.toggle('hot', sl.h > 0.7); }
      else { txt(this.am, s.reloadP > 0 ? '···' : String(sl.a)); txt(this.rs, '/ ' + sl.r); sty(this.mag, 'width', Math.round((sl.a / W.mag) * 100) + '%'); this.mag.classList.toggle('hot', sl.a / W.mag < 0.25); }
      this.am.classList.toggle('empty', !W.heat && sl.a === 0);
      const o = s.other;
      this.w2.style.display = o ? 'flex' : 'none';
      if (o) { const im = this.w2.firstChild; if (im._k !== o.k) { im._k = o.k; im.src = iconURL(o.k, '#9fb0bb'); } txt(this.w2.lastChild, WEAPONS[o.k].heat ? 'calor' : o.a + ' / ' + o.r); }
      txt(this.gren, '◆'.repeat(s.grenades) + '◇'.repeat(Math.max(0, 2 - s.grenades)));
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
    txt(this.sMe, String(s.myK)); txt(this.sLead, String(s.leadK)); txt(this.leadN, s.leadMe ? '' : s.leadName + ' '); txt(this.sLim, '/' + s.limit); txt(this.timer, s.timeText);
    if (s.fps != null) { sty(this.fps, 'display', 'block'); txt(this.fps, s.fps + ' FPS'); } else sty(this.fps, 'display', 'none');
    if (s.board) { sty(this.board, 'display', 'block'); this.drawBoard(s.players, s.myId); } else sty(this.board, 'display', 'none');
  }
  drawRadar(s) {
    const g = this.rctx, c = 60, R = 25, rr = 54;
    g.clearRect(0, 0, 120, 120);
    g.fillStyle = 'rgba(8,16,22,.62)'; g.beginPath(); g.arc(c, c, 58, 0, 7); g.fill();
    g.strokeStyle = 'rgba(71,230,255,.45)'; g.lineWidth = 1.5; g.beginPath(); g.arc(c, c, 58, 0, 7); g.stroke();
    g.strokeStyle = 'rgba(71,230,255,.18)'; g.beginPath(); g.arc(c, c, 29, 0, 7); g.stroke(); g.beginPath(); g.moveTo(c, 4); g.lineTo(c, 116); g.moveTo(4, c); g.lineTo(116, c); g.stroke();
    const sy = Math.sin(s.yaw), cy = Math.cos(s.yaw);
    for (const e of s.radar) {
      const dx = e.x - s.px, dz = e.z - s.pz;
      const rx = dx * cy - dz * sy, rz = dx * sy + dz * cy; // x derecha, z adelante
      const d = Math.hypot(rx, rz); if (d > R) continue;
      const f = rr / R; g.fillStyle = e.fire ? '#ff5a5a' : '#ffc857';
      g.beginPath(); g.arc(c + rx * f, c - rz * f, e.fire ? 5 : 4, 0, 7); g.fill();
    }
    g.fillStyle = '#47e6ff'; g.beginPath(); g.moveTo(c, c - 7); g.lineTo(c + 5, c + 5); g.lineTo(c - 5, c + 5); g.closePath(); g.fill();
  }
  drawBoard(list, myId) {
    const sig = list.map((p) => p.id + p.k + ':' + p.d).join();
    if (this.board._sig === sig) return; this.board._sig = sig;
    this.board.innerHTML = `<table><thead><tr><th>Jugador</th><th>Bajas</th><th>Muertes</th></tr></thead><tbody>${list.map((p) => `<tr class="${p.id === myId ? 'me' : ''}"><td><span class="dot" style="background:${p.color}"></span>${esc(p.name)}${p.id === myId ? ' (tú)' : ''}</td><td>${p.k}</td><td>${p.d}</td></tr>`).join('')}</tbody></table>`;
  }
}

/** Capa táctil: joystick flotante + botones en arco alrededor de FUEGO (grupo escalable 80–130 %). */
export function buildTouchLayer() {
  const b = (id, a, label, cls = '') => h('div', { class: 'tb ' + cls, id, 'data-a': a }, label);
  const joy = h('div', { id: 'joy' }, h('i')), hint = h('div', { id: 'joyHint' });
  const cluster = h('div', { id: 'tcl' },
    b('tFire', 'fire', 'FUEGO'), b('tJump', 'jump', 'SALTO'), b('tReload', 'reload', 'RECARGA'), b('tAim', 'aim', 'MIRA'), b('tSwap', 'swap', 'ARMA'),
    b('tGren', 'grenade', 'GRANADA'), b('tMelee', 'melee', 'GOLPE'), b('tCrouch', 'crouch', 'AGACHAR'), b('tUse', 'use', 'RECOGER', 'use'));
  const layer = h('div', { id: 'touch' }, hint, joy, cluster, b('tFireL', 'fire', 'FUEGO', 'fl'), b('tBoard', 'board', '≡'), b('tPause', 'pause', 'II'));
  return { layer, joy, knob: joy.firstChild, hint };
}
