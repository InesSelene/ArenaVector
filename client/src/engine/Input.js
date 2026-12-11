// Entrada: teclado/ratón (pointer lock) y táctil -> acciones abstractas.
//   move{x,y} (y>0 = adelante), look (radianes por frame vía takeLook), held{fire,aim,jump,use,scoreboard},
//   pressed(name) para acciones de un solo pulso: reload, swap, grenade, melee.
export class Input {
  constructor(canvas, { touch = false } = {}) {
    this.canvas = canvas; this.touch = touch;
    this.enabled = false; this.locked = false;
    this.sens = 1; this.sensAds = 1; this.invertY = false;
    this.move = { x: 0, y: 0 };
    this.held = { fire: false, aim: false, jump: false, use: false, scoreboard: false, crouch: false };
    this.edges = {};
    this.fireEdge = false;
    this.keys = {};
    this.lookM = { x: 0, y: 0 }; this.lookT = { x: 0, y: 0 };
    this.onChange = null;   // (locked) -> void
    this.onAction = null;   // (name) -> void (acciones puntuales, además de pressed())
    this.joy = { id: null, ox: 0, oy: 0, x: 0, y: 0 };
    this.lookId = null; this.lx = 0; this.ly = 0;
    this.aimToggle = touch;
    if (!touch) this._bindDesktop();
  }
  pressed(n) { const v = this.edges[n]; this.edges[n] = false; return !!v; }
  takeFireEdge() { const v = this.fireEdge; this.fireEdge = false; return v; }
  /** Devuelve [dyaw, dpitch] en radianes. adsMul reduce la sensibilidad al apuntar; friction = pegado a enemigo. */
  takeLook(adsMul = 1, friction = 1, adsAmt = 0) {
    const k = this.sens * adsMul * (1 + (this.sensAds - 1) * adsAmt), m = 0.0022 * k, t = 0.0055 * k * friction;
    const yaw = this.lookM.x * m + this.lookT.x * t;
    const pit = (this.lookM.y * m + this.lookT.y * t) * (this.invertY ? -1 : 1);
    this.lookM.x = this.lookM.y = this.lookT.x = this.lookT.y = 0;
    return [yaw, pit];
  }
  setEnabled(v) { this.enabled = v; if (!v) this.releaseAll(); }
  releaseAll() { this.held.fire = this.held.aim = this.held.jump = this.held.use = this.held.crouch = false; this.keys = {}; this.move.x = this.move.y = 0; }
  _act(n) { this.edges[n] = true; this.onAction && this.onAction(n); }
  requestLock() { if (this.touch) return; try { const r = this.canvas.requestPointerLock(); if (r && r.catch) r.catch(() => {}); } catch (e) { /* nada */ } }

  _bindDesktop() {
    const cv = this.canvas;
    document.addEventListener('pointerlockchange', () => {
      this.locked = document.pointerLockElement === cv;
      if (!this.locked) { this.held.fire = false; this.held.aim = false; }
      this.onChange && this.onChange(this.locked);
    });
    document.addEventListener('mousemove', (e) => { if (!this.locked) return; this.lookM.x += e.movementX; this.lookM.y += e.movementY; });
    document.addEventListener('mousedown', (e) => {
      if (!this.locked || !this.enabled) return;
      if (e.button === 0) { this.held.fire = true; this.fireEdge = true; }
      if (e.button === 2) this.held.aim = true;
    });
    document.addEventListener('mouseup', (e) => { if (e.button === 0) this.held.fire = false; if (e.button === 2) this.held.aim = false; });
    document.addEventListener('contextmenu', (e) => { if (this.enabled) e.preventDefault(); });
    document.addEventListener('wheel', (e) => { if (this.locked && this.enabled) this._act('swap'); }, { passive: true });
    document.addEventListener('keydown', (e) => {
      if (!this.enabled) return;
      if (e.code === 'Tab') { e.preventDefault(); this.held.scoreboard = true; }
      if (e.repeat) return;
      this.keys[e.code] = true;
      if (e.code === 'KeyR') this._act('reload');
      else if (e.code === 'KeyQ') this._act('swap');
      else if (e.code === 'KeyG') this._act('grenade');
      else if (e.code === 'KeyV') this._act('melee');
      if (e.code === 'KeyC') this.held.crouch = true;
      this._sync();
    });
    document.addEventListener('keyup', (e) => {
      this.keys[e.code] = false;
      if (e.code === 'KeyC') this.held.crouch = false;
      if (e.code === 'Tab') this.held.scoreboard = false;
      this._sync();
    });
  }
  _sync() {
    const k = this.keys;
    this.move.y = (k.KeyW || k.ArrowUp ? 1 : 0) - (k.KeyS || k.ArrowDown ? 1 : 0);
    this.move.x = (k.KeyD || k.ArrowRight ? 1 : 0) - (k.KeyA || k.ArrowLeft ? 1 : 0);
    this.held.jump = !!k.Space;
    this.held.use = !!k.KeyE;
  }

  /** Táctil: root = capa a pantalla completa; joyEl/knobEl = joystick flotante; botones .tb[data-a]. */
  bindTouch(root, joyEl, knobEl, hintEl) {
    const R = 55, joy = this.joy;
    root.addEventListener('pointerdown', (e) => {
      if (!this.enabled) return;
      e.preventDefault();
      this.onAction && this.onAction('touch');
      const b = e.target.closest('.tb');
      if (b) {
        const a = b.dataset.a; b.classList.add('on'); b._pid = e.pointerId;
        try { b.setPointerCapture(e.pointerId); } catch (x) { /* nada */ }
        if (a === 'fire') { this.held.fire = true; this.fireEdge = true; if (this.lookId === null) { this.lookId = e.pointerId; this.lx = e.clientX; this.ly = e.clientY; } }
        else if (a === 'jump') this.held.jump = true;
        else if (a === 'use') { this.held.use = true; this._act('use'); }
        else if (a === 'aim') this.held.aim = !this.held.aim;
        else if (a === 'crouch') this.held.crouch = !this.held.crouch;
        else if (a === 'board') this.held.scoreboard = !this.held.scoreboard;
        else if (a === 'pause') this._act('pause');
        else this._act(a);
        return;
      }
      if (e.clientX < innerWidth * 0.42 && joy.id === null) {
        joy.id = e.pointerId; joy.ox = e.clientX; joy.oy = e.clientY;
        joyEl.style.display = 'block'; joyEl.style.left = e.clientX + 'px'; joyEl.style.top = e.clientY + 'px'; knobEl.style.transform = '';
        if (hintEl) hintEl.style.display = 'none';
      } else if (this.lookId === null) { this.lookId = e.pointerId; this.lx = e.clientX; this.ly = e.clientY; }
    }, { passive: false });
    addEventListener('pointermove', (e) => {
      if (!this.enabled) return;
      if (e.pointerId === joy.id) {
        let dx = e.clientX - joy.ox, dy = e.clientY - joy.oy; const l = Math.hypot(dx, dy);
        if (l > R) { dx *= R / l; dy *= R / l; }
        this.move.x = dx / R; this.move.y = -dy / R;
        knobEl.style.transform = `translate(${dx}px,${dy}px)`;
      } else if (e.pointerId === this.lookId) {
        this.lookT.x += e.clientX - this.lx; this.lookT.y += e.clientY - this.ly; this.lx = e.clientX; this.ly = e.clientY;
      }
    }, { passive: true });
    const up = (e) => {
      for (const b of root.querySelectorAll('.tb')) {
        if (b._pid === e.pointerId) {
          const a0 = b.dataset.a; if (!((a0 === 'aim' && this.held.aim) || (a0 === 'crouch' && this.held.crouch))) b.classList.remove('on');
          b._pid = null;
          const a = b.dataset.a;
          if (a === 'fire') this.held.fire = false; else if (a === 'jump') this.held.jump = false; else if (a === 'use') this.held.use = false;
        }
      }
      if (e.pointerId === joy.id) { joy.id = null; this.move.x = this.move.y = 0; joyEl.style.display = 'none'; }
      if (e.pointerId === this.lookId) this.lookId = null;
    };
    addEventListener('pointerup', up); addEventListener('pointercancel', up);
  }
}
