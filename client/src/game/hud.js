// HUD: escudo en arco segmentado, vida, arma y munición, retícula por arma, radar, indicadores de daño, feed, marcador.
import { h, esc } from '../engine/UI.js';
import { WEAPONS, iconURL } from './weapons.js';

const SEG = 10;
function arcPath(cx, cy, r, a0, a1) {
  const p = (a) => [cx + Math.cos(a) * r, cy + Math.sin(a) * r];
  const [x0, y0] = p(a0), [x1, y1] = p(a1);
  return `M${x0.toFixed(1)} ${y0.toFixed(1)}A${r} ${r} 0 0 1 ${x1.toFixed(1)} ${y1.toFixed(1)}`;
}
const NS = 'http://www.w3.org/2000/svg';
const txt = (el, v) => { if (el._v !== v) { el._v = v; el.textContent = v; } };
const sty = (el, k, v) => { const key = '_' + k; if (el[key] !== v) { el[key] = v; el.style[k] = v; } };

export class HUD {
  constructor(touch) {
    this.touch = touch;
    const root = (this.root = h('div', { id: 'hud' }));
    // --- escudo/vida (arriba izquierda)
    const svg = document.createElementNS(NS, 'svg'); svg.setAttribute('viewBox', '0 0 88 88'); svg.setAttribute('class', 'shieldArc');
    this.segs = [];
    const span = (Math.PI * 2 * 250) / 360, a0 = (Math.PI * 2 * 145) / 360;
    for (let i = 0; i < SEG; i++) {
      const g = span / SEG, p = document.createElementNS(NS, 'path');
      p.setAttribute('d', arcPath(44, 44, 36, a0 + i * g + 0.02, a0 + (i + 1) * g - 0.02)); p.setAttribute('class', 'seg');
      svg.append(p); this.segs.push(p);
    }
    this.hpNum = h('b', { class: 'hpNum' }, '100');
    this.shNum = h('small', {}, 'ESCUDO 100');
    this.hpBar = h('i'); this.hpBox = h('div', { class: 'hpBar' }, this.hpBar);
    root.append(h('div', { id: 'vitals' }, h('div', { class: 'arcWrap' }, svg, this.hpNum), h('div', { class: 'vtxt' }, this.shNum, this.hpBox, h('small', {}, 'VIDA'))));
    // --- marcador superior
    this.score = h('div', { id: 'score' }); this.timer = h('b', { class: 'timer' }, '10:00');
    this.radar = h('canvas', { id: 'radar', width: 120, height: 120 });
    root.append(h('div', { id: 'topc' }, this.score, this.timer), this.radar);
    this.rctx = this.radar.getContext('2d');
    // --- retícula
    this.xh = h('canvas', { id: 'xh', width: 112, height: 112 }); this.xctx = this.xh.getContext('2d');
    this.hitm = h('div', { id: 'hitm' }, h('i'), h('i'), h('i'), h('i')); this.killm = h('div', { id: 'killm' }, h('i'), h('i'));
    this.rbar = h('div', { id: 'rbar' }, h('i')); this.warn = h('div', { id: 'warn' });
    this.scope = h('div', { id: 'scope' });
    root.append(this.xh, this.hitm, this.killm, this.rbar, this.warn);
    // --- arma
    this.wicon = h('img', { class: 'wicon', alt: '' }); this.am = h('b', { class: 'am' }, '36'); this.rs = h('span', { class: 'rs' }, '/ 144');
    this.mag = h('i'); this.wname = h('small', { class: 'wname' }); this.w2 = h('div', { class: 'w2' }, h('img', { alt: '' }), h('span'));
    this.gren = h('div', { class: 'gren' });
    root.append(h('div', { id: 'wpn' }, h('div', { class: 'row' }, this.wicon, h('div', { class: 'ammo' }, this.am, this.rs)), h('div', { class: 'magbar' }, this.mag), this.wname, this.w2, this.gren));
    // --- avisos
    this.prompt = h('div', { id: 'prompt' }, h('span'), h('div', { class: 'pbar' }, h('i')));
    this.center = h('div', { id: 'center' });
    this.feedEl = h('div', { id: 'feed' }); this.dirs = h('div', { id: 'dirs' }); this.vig = h('div', { id: 'vig' });
    this.fps = h('div', { id: 'fps' }); this.board = h('div', { id: 'board' }); this.toastEl = h('div', { id: 'gtip' });
    root.prepend(this.scope, this.vig, this.dirs);
    root.append(this.prompt, this.center, this.feedEl, this.fps, this.board, this.toastEl);
    this.arcs = []; this.lastXh = ''; this.radarT = 0; this.hitT = 0; this.killT = 0; this.hurtT = 0;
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
  hitMarker(kill) {
    const el = kill ? this.killm : this.hitm; el.classList.add('on'); clearTimeout(el._t);
    el._t = setTimeout(() => el.classList.remove('on'), kill ? 380 : 110);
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

  drawReticle(type, gap, hide, col = '#ffffff') {
    const key = type + '|' + Math.round(gap) + '|' + hide + col;
    if (key === this.lastXh) return; this.lastXh = key;
    const g = this.xctx, c = 56; g.clearRect(0, 0, 112, 112);
    if (hide) return;
    g.lineWidth = 2.4; g.strokeStyle = col; g.fillStyle = col; g.shadowColor = 'rgba(0,0,0,.9)'; g.shadowBlur = 3; g.lineCap = 'round';
    const L = (a, b, x, y) => { g.beginPath(); g.moveTo(c + a, c + b); g.lineTo(c + x, c + y); g.stroke(); };
    const gp = Math.min(46, Math.max(5, gap));
    const dot = (r = 2) => { g.beginPath(); g.arc(c, c, r, 0, 7); g.fill(); };
    if (type === 'circle') { g.beginPath(); g.arc(c, c, gp, 0, 7); g.stroke(); dot(); }
    else if (type === 'cross') { L(-gp - 9, 0, -gp, 0); L(gp, 0, gp + 9, 0); L(0, -gp - 9, 0, -gp); L(0, gp, 0, gp + 9); }
    else if (type === 'fork') { for (const s of [-1, 1]) { g.beginPath(); g.arc(c, c, gp, s > 0 ? -0.9 : Math.PI - 0.9, s > 0 ? 0.9 : Math.PI + 0.9); g.stroke(); } dot(1.6); }
    else if (type === 'ring') { g.beginPath(); g.arc(c, c, 14, 0, 7); g.stroke(); L(-24, 0, -16, 0); L(16, 0, 24, 0); L(0, 16, 0, 24); dot(1.6); }
    else { dot(2.4); const o = Math.min(40, gp + 4); L(-o - 6, 0, -o, 0); L(o, 0, o + 6, 0); L(0, o, 0, o + 6); }
  }

  /** Estado por fotograma. */
  frame(dt, s) {
    const me = s.me; if (!me) return;
    // vida/escudo
    const on = Math.ceil(me.sh / (100 / SEG));
    for (let i = 0; i < SEG; i++) { const c = i < on ? 'seg on' + (me.sh < 30 ? ' low' : '') : 'seg'; if (this.segs[i]._c !== c) { this.segs[i]._c = c; this.segs[i].setAttribute('class', c); } }
    txt(this.hpNum, String(Math.ceil(me.hp))); txt(this.shNum, 'ESCUDO ' + Math.ceil(me.sh));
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
      this.drawReticle(W.reticle, px, s.scoped || !s.alive);
    }
    sty(this.scope, 'display', s.scoped ? 'block' : 'none');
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
    txt(this.score, s.scoreText); txt(this.timer, s.timeText);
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

/** Capa táctil: joystick flotante + botones (todos ≥44 px). */
export function buildTouchLayer() {
  const b = (id, a, label, cls = '') => h('div', { class: 'tb ' + cls, id, 'data-a': a }, label);
  const joy = h('div', { id: 'joy' }, h('i')), hint = h('div', { id: 'joyHint' });
  const layer = h('div', { id: 'touch' }, hint, joy,
    b('tFire', 'fire', 'FUEGO'), b('tJump', 'jump', 'SALTO'), b('tReload', 'reload', 'RECARGA'), b('tAim', 'aim', 'MIRA'), b('tSwap', 'swap', 'ARMA'),
    b('tGren', 'grenade', 'GRANADA'), b('tMelee', 'melee', 'GOLPE'), b('tUse', 'use', 'RECOGER', 'use'), b('tBoard', 'board', '≡'), b('tPause', 'pause', 'II'));
  return { layer, joy, knob: joy.firstChild, hint };
}
