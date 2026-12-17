// Orquesta los modos: práctica (bots) / anfitrión / cliente. Estado de partida, jugador local, red del juego.
import { B } from '../engine/babylon.js';
import { levelOnly } from '../engine/Physics.js';
import { makeCode } from '../engine/Net.js';
import { esc } from '../engine/UI.js';
import { WEAPONS, newSlot, RC_PAT } from './weapons.js';
import { applyAttachments, getCfg, loadoutKeys } from './attachments.js';
import { kindOf } from './fx.js';
import { buildGrenade } from './grenade.js';
import { buildSoldier, setSoldierWeapon, animateSoldier, disposeSoldier, sanitizeLoadout, soldierFire, soldierHit, soldierFall } from './soldier.js';
import { ViewModel } from './viewmodel.js';
import { Pickups } from './pickups.js';
import { Rules, SHIELD, HEALTH, MELEE } from './rules.js';
import { Bots, BOTNAMES } from './bots.js';
import { loadMap, getMap, isMapId, DEFAULT_MAP } from './maps/index.js';
import { arr, jitter } from './util.js';

const V3 = B.Vector3, MB = B.MeshBuilder;
const EYE = 1.62, GRAV = 19;
const SUPP = { f: [900, 140], dur: 0.08, vol: 0.1, sfx: 'suppressed' };
const capOf = (k) => Math.round(WEAPONS[k].reserve * 1.5);
const now = () => performance.now();
const BOT_DIFF = 3; // dificultad fija de los bots (Veterano): Ines no quiere elegirla en Ajustes

export class Game {
  constructor(ctx) {
    Object.assign(this, ctx); // renderer, engine, input, audio, net, lobby, hud, physics, fx, settings, touch, ui
    this.scene = this.renderer.scene;
    this.mode = null; this.phase = 'menu'; this.myId = null;
    this.P = {}; this.ENT = {}; this.GR = []; this.PR = [];
    this.lo = sanitizeLoadout(this.settings.lo); this.name = this.settings.name || 'Soldado';
    this.me = null; this.yaw = 0; this.pitch = 0; this.ads = 0; this.recoil = 0;
    this.inv = null; this.grenades = 2; this.fireT = 0; this.meleeT = 0; this.reloadT = 0; this.reloadDur = 1;
    this.burstLeft = 0; this.burstT = 0; this.chargeT = 0; this.overheated = false; this.useHold = 0; this.pickCd = 0; this.reqT = 0; this.ctr = 1;
    this.lastFire = {}; this.loud = {}; this.pending = false; this.paused = false;
    this.rcP = 0; this.rcY = 0; this.shotIdx = 0; this.shotIdxT = 0; this.bloom = 0; this.crouchT = 0; this.glowK = 0; this.autoT = 0; this.hostBots = 0; this.shotN = 0;
    this.killLimit = 15; this.timeLeft = 600; this.endUntil = 0; this.winner = '';
    this.sendT = 0; this.psT = 0; this.roomRec = null; this.beatT = 0;
    this.cam = new B.UniversalCamera('cam', new V3(0, EYE, -20), this.scene);
    this.cam.inputs.clear(); this.cam.minZ = 0.05; this.cam.maxZ = 1200; this.cam.fov = 1.25;
    this.showCam = new B.ArcRotateCamera('show', Math.PI / 2 + 0.5, 1.38, 4.2, new V3(0, 4.5, 0), this.scene);
    this.showCam.maxZ = 1200; this.showCam.minZ = 0.1; this.scene.activeCamera = this.showCam;
    this.showcase = null; this.spin = 0.25; this.showAdd = 0;
    this.vm = new ViewModel(this.scene, this.cam); this.vm.root.setEnabled(false); this.vm.fx = this.fx;
    this.fx.lowQ = this.renderer.qname === 'bajo'; this.shake = 0; this.barrelHeat = 0; this.smokeT = 0;
    if (!this.fx.lowQ) this.fx.flashLight(new V3(0, -80, 0), '#ffffff', 0, 0.01);
    this.pickups = new Pickups(this.scene, []);
    this.physics.onPad = (m) => { if (m === this.me) this.audio.play('pad'); };
    this.physics.onFall = (m) => this.onFall(m);
    this.bots = new Bots({
      physics: this.physics, fx: this.fx, audio: this.audio, pickups: this.pickups,
      posOf: (id) => this.posOf(id), ray: (s, o, d, r) => this.ray(s, o, d, r), ended: () => !!this.rules.matchEnd,
      damage: (...a) => this.damage(...a), volAt: (p) => this.volAt(p),
      grant: (id, ref, cw) => this.grant(id, ref, cw), diff: () => BOT_DIFF, loud: this.loud,
      grenade: (id, o, v) => { this.throwGrenade(id, o, v); this.net.broadcast({ t: 'gr', id, o: arr(o), v: arr(v) }); },
      onBotFire: (id, wk, o, ends) => { this.lastFire[id] = now(); this.loud[id] = [this.bots.t, 1]; if (this.net.role === 'host') this.net.broadcast({ t: 'fx', id, w: wk, o: arr(o), e: ends.map(arr) }); },
    });
    this.setMap(DEFAULT_MAP);
    this.rules = new Rules(this.P, {});
    this.rules.onKill = (m) => this.onKillAuth(m);
    this.rules.onEnd = (m) => { this.onEnd(m); this.net.broadcast(m); };
    this.rules.onHurt = (vid, from) => this.onHurtAuth(vid, from);
    this.rules.onRespawn = (id) => { const sp = this.pickSpawn(); this.P[id].dead = false; this.P[id].hp = HEALTH; this.P[id].sh = SHIELD; this.spawnAt(id, sp); this.net.broadcast({ t: 'spawn', id, p: sp }); };
    this.rules.onReset = () => { this.endUntil = 0; this.hud.setCenter(''); this.pickups.clearDrops(); this.net.broadcast({ t: 'reset' }); };
    this.input.onAction = (n) => this.onAction(n);
    this.input.onChange = (locked) => { if (!locked && this.phase === 'play' && !this.touch && !this.paused) this.setPaused(true); };
    this.onRoster = null; this.onLobbyEvent = null;
    this.net.on('data', (c, d) => (this.net.role === 'host' ? this.hostHandle(c, d) : this.clientHandle(d)))
      .on('close', (c) => this.onConnClose(c));
    this.applySettings();
    this.engine.add('fx', this.fx, 5);
    this.engine.add('game', this, 10);
  }

  applySettings() {
    const s = this.settings;
    this.input.sens = s.sens; this.input.sensAds = s.sensAds ?? 1; this.input.invertY = !!s.invertY; this.audio.vol = s.vol;
    document.documentElement.style.setProperty('--bs', String((s.btnScale ?? 100) / 100));
    document.body.classList.toggle('fireleft', !!s.fireLeft);
    this.baseFov = this.fitFov(s.fov);
    if (!this._fovRs) { this._fovRs = true; addEventListener('resize', () => setTimeout(() => { this.baseFov = this.fitFov(this.settings.fov); }, 50)); }
  }
  /**
   * Campo de visión vertical efectivo. El ajuste es vertical, pero en pantallas muy anchas (móvil 20:9) daba ~115° en
   * horizontal: los bordes se estiraban y al girar el mapa parecía doblarse. Se limita el horizontal a ajuste + 24° (máx. 110°).
   */
  fitFov(deg) {
    const v = (deg * Math.PI) / 180, a = Math.max(1, innerWidth / Math.max(1, innerHeight)), hMax = (Math.min(110, deg + 24) * Math.PI) / 180;
    return Math.min(v, 2 * Math.atan(Math.tan(hMax / 2) / a));
  }

  /* ---------- mapa ---------- */
  /** Carga el mapa `id` (destruye el anterior). Solo en menú / sala de espera: reinicia puntos de arma, bots y grafo de navegación. */
  setMap(id, amb) {
    id = isMapId(id) ? id : DEFAULT_MAP;
    if (this.map && this.map.id === id) { if (amb) this.map.ambience.sync(amb); return; } // mismo mapa: solo se sincroniza el reloj del ambiente
    if (this.map) this.map.dispose();
    this.map = loadMap(id, this.scene, this.renderer, this.TX, amb);
    const d = this.map.def, E = d.ENV;
    this.mapId = id; this.SPAWNS = d.SPAWNS;
    this.pickups.setDefs(d.PICKS); this.pickups.spawns.forEach((s) => s.node.setEnabled(this.phase === 'play'));
    this.physics.pads = d.PADS; this.physics.killY = E.killY !== undefined ? E.killY : -10; this.physics.fallTo = E.fall || [0, 1, -30];
    this.bots.setMap(d); this.fx.floorY = 0;
    this.showCam.target.set(0, E.showcase[1] + 0.9, 0);
    if (this.showcase) this.showcase.root.position.set(...E.showcase);
  }
  /** Un mover (jugador local o bot) ha caído al abismo (lava): baja inmediata. */
  onFall(m) {
    let id = null;
    if (m === this.me) id = this.myId; else { const b = this.bots.list.find((x) => x.mv === m); if (b) id = b.id; }
    if (!id || this.phase !== 'play') return;
    if (this.isAuth()) this.damage(id, 999, id, false, 'lava', null, '');
    else if (this.net.role === 'client') this.net.send({ t: 'fall' });
  }

  /* ---------- utilidades ---------- */
  isAuth() { return this.mode === 'practice' || this.mode === 'host'; }
  active() { return this.phase === 'play' && !this.paused && (this.touch || this.input.locked || this.forceOn); }
  curSlot() { return this.inv.slots[this.inv.cur]; }
  volAt(p) { return p ? Math.max(0, 1 - V3.Distance(p, this.cam.globalPosition) / 70) : 0; }
  posOf(id) {
    if (id === this.myId && this.me) return this.me.c.position;
    const b = this.bots.get(id); if (b) return b.mv.c.position;
    return this.ENT[id] ? this.ENT[id].pos : null;
  }
  pickSpawn() {
    let best = this.SPAWNS[0], bd = -1;
    for (const s of this.SPAWNS) {
      let d = 1e9;
      for (const id in this.P) { if (this.P[id].dead) continue; const q = this.posOf(id); if (q) d = Math.min(d, V3.Distance(q, new V3(...s))); }
      d += Math.random() * 14; if (d > bd) { bd = d; best = s; }
    }
    return best;
  }
  canHit(m, shooter) {
    if (!m.isPickable) return false; const md = m.metadata; if (!md) return false; if (md.level) return true;
    return md.pid !== undefined && md.pid !== shooter && this.P[md.pid] && !this.P[md.pid].dead;
  }
  ray(shooter, o, dir, range) {
    const h = this.scene.pickWithRay(new B.Ray(o, dir, range), (m) => this.canHit(m, shooter));
    const end = h.hit ? h.pickedPoint : o.add(dir.scale(range));
    let vid = null, head = 0;
    if (h.hit && h.pickedMesh.metadata.pid !== undefined) { vid = h.pickedMesh.metadata.pid; head = h.pickedMesh.metadata.head; }
    return { vid, head, end, normal: h.hit && vid === null ? h.getNormal(true, true) : null, mat: h.hit && h.pickedMesh.material ? h.pickedMesh.material.name : '' };
  }

  /* ---------- jugadores ---------- */
  addPlayer(id, name, lo) {
    lo = sanitizeLoadout(lo);
    const p = (this.P[id] = this.P[id] || { id, name, lo, color: lo.c1, hp: HEALTH, sh: SHIELD, dead: false, k: 0, d: 0, regenAt: 0, respawnAt: 0 });
    p.name = name; p.lo = lo; p.color = lo.c1;
    if (id !== this.myId && !this.ENT[id]) {
      const s = buildSoldier(this.scene, lo, id);
      this.ENT[id] = { s, pos: new V3(0, -50, 0), tp: new V3(0, -50, 0), yw: 0, tyw: 0, pt: 0, spd: 0, vx: 0, vz: 0, cr: false, air: false, w: 'rifle', rStart: 0, rDur: 1, fireSeen: 0, hpPrev: -1 };
      s.root.position.y = -50;
    }
    this.roster();
  }
  setLoadout(id, lo) {
    const p = this.P[id]; if (!p) return; lo = sanitizeLoadout(lo); p.lo = lo; p.color = lo.c1;
    const e = this.ENT[id];
    if (e) { const w = e.s.wkey, pos = e.s.root.position.clone(), ry = e.s.root.rotation.y; disposeSoldier(e.s); e.s = buildSoldier(this.scene, lo, id, w); e.s.root.position.copyFrom(pos); e.s.root.rotation.y = ry; }
    this.roster();
  }
  removePlayer(id) {
    if (this.ENT[id]) { disposeSoldier(this.ENT[id].s); delete this.ENT[id]; }
    delete this.P[id]; this.roster();
  }
  roster() { this.onRoster && this.onRoster(Object.values(this.P)); }

  /* ---------- aparición ---------- */
  spawnAt(id, sp) {
    if (id === this.myId && this.me) {
      this.me.c.position.set(...sp); this.me.vy = this.me.vx = this.me.vz = 0;
      this.yaw = Math.atan2(-sp[0], -sp[2]); this.pitch = 0;
      this.WA = {}; this.inv = { slots: loadoutKeys().map((k) => ({ ...newSlot(k), a: this.wOf(k).mag })), cur: 0 }; this.grenades = 2; this.reloadT = 0; this.throwing = false; this.vm.thrT = 0; this.ads = 0; this.chargeT = 0; this.overheated = false; this.burstLeft = 0;
      this.vm.setWeapon(this.curSlot().k, this.P[this.myId].lo, true, getCfg(this.curSlot().k));
    }
    const b = this.bots.get(id);
    if (b) { b.mv.c.position.set(...sp); b.mv.vy = 0; b.mv.vx = b.mv.vz = 0; this.bots.reset(b); }
    const e = this.ENT[id];
    if (e) { e.pos.set(...sp); e.tp.set(...sp); e.s.reload = 0; }
  }

  /* ---------- daño (autoridad) ---------- */
  damage(vid, amt, kid, head, wn, from, wk) { if (this.god && vid === this.myId) return; this.rules.damage(vid, amt, kid, head, wn, from, wk); }
  onHurtAuth(vid, from) {
    if (this.bots.get(vid)) this.bots.alert(vid, from);
    if (vid === this.myId) this.hurtMe(from);
    else if (this.net.role === 'host' && !this.bots.get(vid)) this.net.sendTo(vid, { t: 'dmg', f: from });
  }
  hurtMe(from) {
    const ang = from && this.me ? Math.atan2(from[0] - this.me.c.position.x, from[1] - this.me.c.position.z) : null;
    this.hud.hurtFrom(ang); this.audio.play('hurt', 0.8);
    if (this.touch && navigator.vibrate) try { navigator.vibrate(25); } catch (e) { /* nada */ }
  }
  onKillAuth(m) {
    // soltar el arma de la víctima y emitir la baja
    const v = this.P[m.v]; if (!v) return;
    this.onKill(m); this.net.broadcast(m);
    let w = null, a = 0, r = 0;
    if (m.v === this.myId && this.inv) { const s = this.curSlot(); w = s.k; a = s.a; r = s.r; }
    else if (this.bots.get(m.v)) { const b = this.bots.get(m.v); w = b.w; a = Math.max(1, b.ammo); r = Math.round(WEAPONS[b.w].reserve * 0.5); }
    else if (v.w && WEAPONS[v.w]) { w = v.w; a = v.am ?? WEAPONS[w].mag; r = v.rs ?? 0; }
    const q = this.posOf(m.v);
    if (w && q && q.y > this.physics.killY) this.makeDrop(w, a, r, [q.x, q.y, q.z]);
  }
  makeDrop(w, a, r, p) {
    const id = 'd' + this.ctr++ + (this.myId || '');
    const d = { id, w, a: Math.max(0, a | 0), r: Math.max(0, r | 0), p: p.map((x) => +x.toFixed(2)) };
    this.pickups.addDrop(d); this.net.broadcast({ t: 'drop', ...d });
  }
  onKill(m) {
    const k = this.P[m.k], v = this.P[m.v]; if (!v) return; v.dead = true;
    const ve = this.ENT[m.v];
    if (ve) { // cae alejándose del que disparó: hacia atrás si le dieron de frente, hacia delante si fue por la espalda
      const kp = m.k !== m.v ? this.posOf(m.k) : null, yw = ve.yw;
      let dir = -1, roll = 0.15;
      if (kp) { const dx = kp.x - ve.pos.x, dz = kp.z - ve.pos.z, f = dx * Math.sin(yw) + dz * Math.cos(yw), r = dx * Math.cos(yw) - dz * Math.sin(yw); dir = f >= 0 ? -1 : 1; roll = Math.max(-0.4, Math.min(0.4, -r * 0.05)); }
      // sin atravesar paredes: si no cabe el cuerpo hacia ese lado, cae hacia el otro; si tampoco, se desploma de rodillas
      const room = (d) => { const o = ve.pos.add(new V3(0, 0.6, 0)), h = this.physics.cast(o, new V3(Math.sin(yw) * d, 0, Math.cos(yw) * d), 1.9, levelOnly); return !(h && h.hit); };
      if (!room(dir)) dir = room(-dir) ? -dir : 0;
      soldierFall(ve.s, dir, roll);
    }
    this.hud.killFeed(k && m.k !== m.v ? k : null, v, m.wk, m.h, m.w);
    if (m.k === this.myId && m.v !== this.myId) { this.audio.play('kill'); this.hud.hitMarker(true); }
    if (m.v === this.myId) { this.ads = 0; this.input.held.aim = false; this.input.held.fire = false; }
  }
  onEnd(m) { this.endUntil = now() + 8000; this.winner = m.w; this.hud.setCenter(`${m.w} gana la partida · nueva ronda en 8 s`); }

  /* ---------- inicio de partida ---------- */
  initLocal(mode, id) {
    this.mode = mode; this.myId = id;
    this.P = {}; this.bots.P = this.P; this.rules.P = this.P; this.bots.clear();
    this.addPlayer(id, this.name, this.lo);
    this.input.releaseAll();
  }
  /** Entra en la arena (spawn local, cámara, HUD). */
  beginPlay() {
    if (this.phase === 'play') return;
    this.phase = 'play';
    if (this.showcase) { disposeSoldier(this.showcase); this.showcase = null; }
    const m = this.mode;
    this.me = this.physics.makeMover(m === 'client' ? [0, -60, 0] : this.pickSpawn());
    for (const [mesh, hd] of [[MB.CreateCapsule('myhb', { radius: 0.36, height: 1.55 }, this.scene), 0], [MB.CreateSphere('myhh', { diameter: 0.36, segments: 6 }, this.scene), 1]]) {
      mesh.parent = this.me.c; mesh.position.y = hd ? 1.68 : 0.78; mesh.visibility = 0; mesh.isPickable = true; mesh.metadata = { pid: this.myId, head: hd };
    }
    this.WA = {}; this.inv = { slots: loadoutKeys().map((k) => ({ ...newSlot(k), a: this.wOf(k).mag })), cur: 0 };
    this.vm.setWeapon(this.curSlot().k, this.P[this.myId].lo, true, getCfg(this.curSlot().k));
    this.pickups.spawns.forEach((s) => s.node.setEnabled(s.on));
    if (m === 'client') this.P[this.myId].dead = true; else this.spawnAt(this.myId, this.pickSpawn());
    this.bots.prepare();
    if (m === 'practice') this.spawnBots(this.renderer.q.bots);
    else if (m === 'host' && this.hostBots > 0) this.spawnBots(this.hostBots);
    this.scene.activeCamera = this.cam;
    this.hud.show(true); this.input.setEnabled(true);
    document.body.classList.add('playing');
    this.audio.resume();
    if (this.touch) { try { const de = document.documentElement, r = de.requestFullscreen && de.requestFullscreen(); if (r && r.then) r.then(() => { try { screen.orientation.lock('landscape').catch(() => {}); } catch (e) { /* nada */ } }).catch(() => {}); } catch (e) { /* nada */ } }
    else this.input.requestLock();
    this.renderer.refreshStaticShadows();
    this.ui.hideAll();
  }
  /** Crea n bots (autoridad: práctica o anfitrión). En red avisa a los clientes como a un jugador más. */
  spawnBots(n) {
    for (let i = 0; i < Math.min(6, n); i++) {
      const id = 'bot' + i; if (this.bots.get(id)) continue;
      const lo = sanitizeLoadout({ c1: ['#c8323c', '#1f9d74', '#e39a1f', '#7b4fd0', '#ef6f5b', '#2f7fd0'][i % 6], c2: '#2a2f36', visor: ['#ff5a5a', '#5cff9d', '#ffb052', '#ff5ad9', '#3fd8f2', '#ffe36b'][i % 6], helmet: i % 5, chest: (i + 1) % 4, shoulder: (i + 1) % 4, shoulderL: (i + 2) % 4, knee: i % 3, pack: i % 3, emblem: (i * 3) % 10, fin: (i + 1) % 3 });
      this.addPlayer(id, BOTNAMES[i], lo); this.bots.add(id, this.pickSpawn()); this.spawnAt(id, this.pickSpawn());
      if (this.mode === 'host') this.net.broadcast({ t: 'join', id, name: BOTNAMES[i], lo });
    }
  }
  startPractice(mapId) { if (mapId) this.setMap(mapId); this.initLocal('practice', 'h'); this.beginPlay(); }

  /* ---------- pausa y salida ---------- */
  setPaused(v) {
    this.paused = v; this.input.releaseAll();
    document.body.classList.toggle('paused', v);
    this.onPause && this.onPause(v);
  }
  resume() { this.paused = false; document.body.classList.remove('paused'); this.audio.resume(); this.input.requestLock(); this.onPause && this.onPause(false); }
  leave() {
    this.closedByHost = true;
    if (this.roomRec) { this.lobby.remove(this.roomRec.id); this.roomRec = null; }
    this.net.close();
  }

  backToMenu() {
    this.leave();
    for (const id of Object.keys(this.ENT)) { disposeSoldier(this.ENT[id].s); delete this.ENT[id]; }
    this.P = {}; this.bots.P = this.P; this.rules.P = this.P;
    this.mode = null; this.myId = null; this.phase = 'menu'; this.started = false;
    this.pickups.clearDrops(); this.pickups.spawns.forEach((s) => { s.on = true; });
    this.bots.clear(); this.setMap(DEFAULT_MAP); // el menú se ve siempre sobre Kepler
  }

  /* ---------- acciones del jugador ---------- */
  onAction(n) {
    if (n === 'touch') this.audio.resume();
    if (n === 'pause') { this.setPaused(!this.paused); return; }
    if (this.phase !== 'play') return;
    const alive = this.P[this.myId] && !this.P[this.myId].dead && !this.rules.matchEnd && !this.endUntil;
    if (!alive || this.paused) return;
    if (n === 'reload') this.startReload();
    else if (n === 'swap') this.swap();
    else if (n === 'grenade') { if (this.meleeT <= 0 && this.phase === 'play') this.throwMine(); }
    else if (n === 'melee') { if (this.meleeT <= 0) { this.meleeT = 0.55; this.vm.startMelee(); this.meleeDone = false; } }
  }
  /** Arma con los accesorios del jugador local (cacheada; se invalida al cambiar el armero). */
  wOf(k) { this.WA = this.WA || {}; return this.WA[k] || (this.WA[k] = applyAttachments(k, getCfg(k))); }
  refreshAttach() { this.WA = {}; if (this.vm && this.inv && this.phase === 'play') this.vm.setWeapon(this.curSlot().k, this.P[this.myId].lo, true, getCfg(this.curSlot().k)); }
  cfgFor(k) { return getCfg(k); }
  startReload() {
    const s = this.curSlot(), W = this.wOf(s.k);
    if (this.reloadT > 0 || this.chargeT > 0) return;
    if (W.heat) { if (s.h < 0.15) return; } else if (s.a >= W.mag || s.r <= 0) return;
    this.reloadT = this.reloadDur = W.reload * (s.a > 0 ? 0.9 : 1); this.reloadPart = s.a > 0 && !W.shells; this.ads = Math.min(this.ads, 0.3); this.input.held.aim = false; this.burstLeft = 0;
    this.net.send({ t: 'reload', d: this.reloadDur }); this.net.broadcast({ t: 'reload', id: this.myId, d: this.reloadDur });
    this.sendAds(0);
  }
  swap() {
    if (this.reloadT > 0 && !WEAPONS[this.curSlot().k].heat) this.reloadT = 0;
    this.reloadT = 0; this.inv.cur = 1 - this.inv.cur; this.ads = 0; this.input.held.aim = false; this.chargeT = 0; this.burstLeft = 0; this.fireT = 0.38; this.overheated = false;
    this.vm.setWeapon(this.curSlot().k, this.P[this.myId].lo, false, getCfg(this.curSlot().k)); this.audio.play('swap');
    this.hud.tip(WEAPONS[this.curSlot().k].name);
  }
  sendAds(v) { if (this._ads === v) return; this._ads = v; this.net.send({ t: 'ads', v }); this.net.broadcast({ t: 'ads', id: this.myId, v }); }

  /** Nivel de ayuda de puntería táctil: 0 off, 1 baja, 2 alta. */
  assistLvl() { if (!this.touch) return 0; const a = this.settings.assist; return a === true ? 1 : a === false || a == null ? 0 : +a; }
  /** Mejor enemigo dentro de un cono (rad) alrededor de la mira: devuelve {a, t(vector al pecho)} */
  enemyInCone(cone, maxD = 60) {
    const o = this.cam.globalPosition, dir = this.cam.getDirection(B.Axis.Z); let best = null, ba = cone;
    for (const id in this.P) {
      if (id === this.myId || this.P[id].dead) continue; const q = this.posOf(id); if (!q) continue;
      const t = q.add(new V3(0, 1.2, 0)).subtract(o), L = t.length(); if (L > maxD || L < 0.5) continue;
      const a = Math.acos(Math.min(1, V3.Dot(t.scale(1 / L), dir))); if (a < ba) { ba = a; best = { a, t, id, L }; }
    }
    return best;
  }
  /** Fricción: baja la sensibilidad táctil cuando la mira está sobre un enemigo. */
  aimFriction() {
    const lv = this.assistLvl(); if (!lv) return 1;
    return this.enemyInCone(lv === 2 ? 0.05 : 0.03) ? (lv === 2 ? 0.4 : 0.65) : 1;
  }
  /** Magnetismo suave: empuja un poco la vista hacia el enemigo mientras disparas o apuntas (no toca la bala). */
  aimMagnet(dt) {
    const lv = this.assistLvl(); if (!lv || !(this.input.held.fire || this.ads > 0.5)) return;
    const e = this.enemyInCone(lv === 2 ? 0.07 : 0.04); if (!e) return;
    const t = e.t, ty = Math.atan2(t.x, t.z), tp = Math.atan2(t.y, Math.hypot(t.x, t.z));
    const dy = Math.atan2(Math.sin(ty - (this.yaw + this.rcY)), Math.cos(ty - (this.yaw + this.rcY))), dp = -tp - (this.pitch - this.rcP), k = (lv === 2 ? 3.2 : 1.6) * dt;
    this.yaw += dy * k; this.pitch = Math.max(-1.45, Math.min(1.45, this.pitch + dp * k));
  }
  curSpread() {
    const W = this.wOf(this.curSlot().k), sp = Math.hypot(this.me.vx, this.me.vz), cr = 1 - this.crouchT * 0.4;
    const base = (W.spread + (W.adsSpread - W.spread) * this.ads) * cr;
    return base + this.bloom * (1 - this.ads * 0.5) + (sp / 7.2) * 0.008 * (1 - this.ads) * (1 - this.crouchT * 0.5) + (this.me.ground ? 0 : 0.014);
  }
  vibe(ms) { if (this.touch && this.settings.haptics !== false && navigator.vibrate) try { navigator.vibrate(ms); } catch (e) { /* nada */ } }
  /** Retroceso: patrón vertical + deriva lateral en zigzag; se recupera solo. */
  kickView(W) {
    const rc = W.rc; if (!rc) return;
    const f = (1 - this.ads * 0.35) * (1 - this.crouchT * 0.25), i = this.shotIdx++ % RC_PAT.length;
    this.shotIdxT = 0.38;
    this.rcP = Math.min(0.22, this.rcP + rc.v * f * (0.85 + Math.random() * 0.3));
    this.rcY = Math.max(-0.12, Math.min(0.12, this.rcY + rc.h * f * (RC_PAT[i] + (Math.random() - 0.5) * 0.4)));
    this.bloom = Math.min(0.05, this.bloom + (rc.bloom || 0));
  }

  /* ---------- disparo ---------- */
  shoot(melee) {
    const s = this.curSlot(), W = melee ? null : this.wOf(s.k);
    const o = this.cam.globalPosition.clone(), dir = this.cam.getDirection(B.Axis.Z);
    if (W) this.loud[this.myId] = [this.bots.t, W.supp ? 0.3 : 1]; // los bots oyen el disparo (con silenciador, mucho menos)
    if (W && W.projectile) { this.fireProjectile(o, dir, W, s); return; }
    const hits = {}, ends = [], n = melee ? 1 : W.pellets, sp = melee ? 0 : this.curSpread(), imp = [];
    for (let i = 0; i < n; i++) {
      const r = this.ray(this.myId, o, melee ? dir : jitter(dir, sp), melee ? 2.4 : W.range); ends.push(r.end);
      if (r.vid !== null) { const dm = melee ? MELEE : W.dmg * (r.head ? W.head : 1); const hh = hits[r.vid] || (hits[r.vid] = { d: 0, h: 0 }); hh.d += dm; hh.h |= r.head; }
      else imp.push(r);
    }
    let mz = null;
    if (!melee) {
      this.vm.g.computeWorldMatrix(true); mz = this.vm.g.muzzle.getAbsolutePosition().clone();
      for (let i = 0; i < ends.length; i++) {
        const r = imp.find((q) => q.end === ends[i]), hitSomething = r && r.normal;
        const kind = r && r.normal ? kindOf(r.mat) : null;
        const rail = s.k === 'rail';
        if (W.type === 'beam' || rail) this.fx.tracer(mz, ends[i], W.col, W.type === 'beam' ? 0.04 : 0.07, W.type === 'beam' && Math.random() < 0.6 ? null : kind, r ? r.normal : null, rail ? 0.25 : 0.07);
        else this.fx.streak(mz, ends[i], W.col, s.k === 'shotgun' ? 0.01 : 0.013, kind, r ? r.normal : null, s.k === 'shotgun' ? 3 : 5);
        if (hitSomething && (i === 0 || n > 1 && i < 3) && W.type !== 'beam') this.fx.decal(ends[i], r.normal);
      }
      this.audio.play(W.type === 'beam' ? 'beam' : 'shot', 1, W.snd);
      const r0 = imp[0]; if (r0 && r0.normal && W.type !== 'beam' && this.shotN++ % 2 === 0) this.audio.play(kindOf(r0.mat) === 'metal' ? 'metal' : 'wall', 0.7);
      this.casingOut(W, s.k);
    }
    const hl = Object.entries(hits);
    if (hl.length) {
      let sh = false, head = false;
      for (const [v, h] of hl) { const P = this.P[v]; if (P && P.sh > 0) sh = true; if (h.h) head = true; }
      this.hud.hitMarker(head ? 'head' : sh ? 'shield' : 'health');
      this.audio.play(head ? 'head' : sh ? 'hitS' : 'hitF', 0.9); this.vibe(10);
      for (const [v] of hl) { const q = this.posOf(v); if (q) this.fx.impact(new V3(q.x, q.y + (head ? 1.65 : 1.2), q.z), o.subtract(q).normalize(), head ? 'head' : sh ? 'shield' : 'flesh', 4); }
    }
    const wn = melee ? 'golpe' : W.name, wk = melee ? '' : s.k;
    if (this.isAuth()) {
      for (const [v, h] of hl) this.damage(v, h.d, this.myId, h.h, wn, [this.me.c.position.x, this.me.c.position.z], wk);
      if (!melee) this.net.broadcast({ t: 'fx', id: this.myId, w: s.k, o: arr(mz), e: ends.map(arr), sp: W.supp ? 1 : 0 });
    } else this.net.send({ t: 'shot', sp: !melee && W.supp ? 1 : 0, w: melee ? 'melee' : s.k, o: melee ? null : arr(mz), e: ends.map(arr), hits: hl.map(([v, h]) => [v, Math.round(h.d), h.h]) });
  }
  /** Boca del arma del soldado de otro jugador/bot (para que sus trazadoras y fogonazos salgan del arma y no del ojo); fb = origen recibido. */
  muzzleOf(id, fb) {
    const e = this.ENT && this.ENT[id], w = e && e.s && e.s.weapon;
    if (!w || !w.muzzle || !w.isEnabled()) return fb;
    w.computeWorldMatrix(true); return w.muzzle.getAbsolutePosition().clone();
  }
  /** Trazadoras + fogonazo de un disparo ajeno. */
  remoteShot(id, W, o, ends, supp) {
    const mz = this.muzzleOf(id, o); if (!supp && !this.fx.lowQ) this.fx.muzzleFlash(mz, W.col, W.type === 'beam' ? 0.2 : W.dmg > 40 ? 0.55 : 0.35);
    for (const x of ends) { if (W.type === 'beam' || W === WEAPONS.rail) this.fx.tracer(mz, x, W.col); else this.fx.streak(mz, x, W.col, 0.014, 'wall', null, 5); }
  }
  /** Casquillo expulsado por el lado derecho del arma. */
  casingOut(W, key) {
    if (W.type === 'beam' || W.projectile || key === 'rail' || this.fx.lowQ) return;
    const c = this.cam, R = c.getDirection(B.Axis.X), U = c.getDirection(B.Axis.Y), F = c.getDirection(B.Axis.Z);
    const p = c.globalPosition.add(R.scale(0.17)).add(U.scale(-0.1)).add(F.scale(0.7));
    const v = R.scale(2.4 + Math.random() * 1.6).add(U.scale(1.4 + Math.random())).add(F.scale(-0.2 + Math.random() * 0.6));
    this.fx.casing(p, v, !!W.shells);
  }
  fireProjectile(o, dir, W, s) {
    const id = this.myId + '-' + this.ctr++, v = dir.scale(W.projectile.speed), p0 = o.add(dir.scale(0.8));
    this.spawnProj(id, this.myId, p0, v, s.k);
    this.net.broadcast({ t: 'proj', id, by: this.myId, o: arr(p0), v: arr(v) });
    this.net.send({ t: 'proj', id, o: arr(p0), v: arr(v) });
    this.audio.play('shot', 1, W.snd);
    this.vm.g.computeWorldMatrix(true); const mp = this.vm.g.muzzle.getAbsolutePosition(); for (let i = 0; i < 5; i++) this.fx.puff(mp, new V3((Math.random() - 0.5) * 1.2, 0.3 + Math.random() * 0.8, (Math.random() - 0.5) * 1.2).add(dir.scale(1.5)), [0.8, 0.78, 0.74], 0.22, 0.9);
  }
  spawnProj(id, owner, o, v, wk = 'launcher') {
    const m = MB.CreateSphere('proj', { diameter: 0.3, segments: 8 }, this.scene);
    m.material = this.projMat(); m.position.copyFrom(o); m.isPickable = false;
    this.PR.push({ id, owner, m, v: v.clone(), t: WEAPONS[wk].projectile.life, stuck: false });
  }
  projMat() {
    if (!this._pm) { const m = new B.StandardMaterial('projM', this.scene); m.emissiveColor = new B.Color3(1, 0.6, 0.2); m.disableLighting = true; this._pm = m; }
    return this._pm;
  }
  tickProjectiles(dt) {
    for (let i = this.PR.length - 1; i >= 0; i--) {
      const p = this.PR[i]; p.t -= dt;
      if (!p.stuck) {
        const step = p.v.scale(dt), L = step.length();
        const h = this.scene.pickWithRay(new B.Ray(p.m.position, step.clone().normalize(), L + 0.15), (m) => this.canHit(m, p.owner));
        if (h && h.hit) { p.m.position.copyFrom(h.pickedPoint); p.stuck = true; if (this.isAuth()) { this.explode(p.id, h.pickedPoint.clone(), p.owner); this.PR.splice(i, 1); continue; } }
        else p.m.position.addInPlace(step);
      }
      if (p.t <= 0) { if (this.isAuth() && !p.stuck) this.explode(p.id, p.m.position.clone(), p.owner); p.m.dispose(); this.PR.splice(i, 1); }
    }
  }
  explode(id, c, owner) {
    const W = WEAPONS.launcher, R = W.projectile.radius;
    this.boomAt(c, R, id);
    for (const pid in this.P) {
      if (this.P[pid].dead) continue; const q = this.posOf(pid); if (!q) continue;
      const tp = q.add(new V3(0, 1, 0)), d = V3.Distance(c, tp);
      if (d < R && (d < 0.9 || this.physics.visible(c, tp))) this.damage(pid, W.dmg * Math.max(0.15, 1 - d / R), owner, 0, W.name, [c.x, c.z], 'launcher');
    }
    this.net.broadcast({ t: 'boom', id, p: arr(c), r: R });
  }
  boomAt(c, R, id) {
    let gnd = null; { const r = this.ray('x', c.add(new V3(0, 0.6, 0)), new V3(0, -1, 0), 3); if (r.normal) gnd = { p: r.end, n: r.normal }; }
    this.fx.boom(c, R, gnd); this.audio.play('boom', this.volAt(c) + 0.15);
    { const dc = V3.Distance(c, this.cam.globalPosition); this.shake = Math.max(this.shake, Math.max(0, 1 - dc / (R * 5)) ** 0.8 * 2.1); if (dc < R * 1.6 && this.audio.ring) this.audio.ring(Math.min(1, 1.2 - dc / (R * 1.6))); }
    if (id) { const j = this.PR.findIndex((p) => p.id === id); if (j >= 0) { this.PR[j].m.dispose(); this.PR.splice(j, 1); } }
    // empuje (salto con cohete) al jugador local
    if (this.me && this.phase === 'play') {
      const q = this.me.c.position.add(new V3(0, 1, 0)), d = V3.Distance(c, q);
      if (d < R) { const dir = q.subtract(c).normalize(), f = (1 - d / R) * 11; this.me.vx += dir.x * f; this.me.vz += dir.z * f; this.me.vy = Math.max(this.me.vy, dir.y * f + 1); this.me.ground = false; }
    }
  }

  /* ---------- granadas ---------- */
  throwGrenade(owner, o, v) {
    const { n, bands } = buildGrenade(this.scene, null, 1.5);
    n.position.copyFrom(o);
    this.GR.push({ owner, m: n, bands, v: v.clone(), t: 1.8, ph: 0, w: new V3((Math.random() - 0.5) * 9, (Math.random() - 0.5) * 4, (Math.random() - 0.5) * 9), ground: false, bt: 0 });
  }
  /** Pulsa G: empieza la animación de lanzar (suena la anilla); la granada sale en el evento gr_release. */
  throwMine() {
    if (this.grenades <= 0) { this.audio.play('empty'); return; }
    if (this.throwing || this.reloadT > 0) return;
    this.grenades--; this.throwing = true; this.fireT = Math.max(this.fireT, 0.65); this.chargeT = 0; this.burstLeft = 0; this.ads = Math.min(this.ads, 0.2); this.input.held.aim = false;
    this.vm.startThrow(); this.audio.play('gr_pin');
  }
  releaseGrenade() {
    this.throwing = false;
    const d = this.cam.getDirection(B.Axis.Z), o = this.cam.globalPosition.add(d.scale(0.6)).add(this.cam.getDirection(B.Axis.X).scale(-0.12)).add(new V3(0, -0.12, 0)), v = d.scale(17).add(new V3(0, 3.5, 0));
    this.throwGrenade(this.myId, o, v);
    const m = { t: 'gr', id: this.myId, o: arr(o), v: arr(v) };
    if (this.mode === 'host') this.net.broadcast(m); else if (this.mode === 'client') this.net.send(m);
  }
  tickGrenades(dt) {
    for (let i = this.GR.length - 1; i >= 0; i--) {
      const g = this.GR[i]; g.v.y -= GRAV * dt; const step = g.v.scale(dt), L = step.length();
      const h = L > 0 ? this.scene.pickWithRay(new B.Ray(g.m.position, step.clone().normalize(), L + 0.1), levelOnly) : null;
      if (h && h.hit) {
        const n = h.getNormal(true, true) || new V3(0, 1, 0), vn = V3.Dot(g.v, n);
        g.m.position = h.pickedPoint.add(n.scale(0.1));
        if (n.y > 0.6 && Math.abs(vn) < 1.6) { g.v = g.v.subtract(n.scale(vn)); g.ground = true; }  // se queda en el suelo y rueda
        else {
          g.v = g.v.subtract(n.scale(2 * vn)).scale(0.5); g.v.x *= 0.85; g.v.z *= 0.85; g.ground = false;
          if (Math.abs(vn) > 2.5 && g.bt <= 0) { g.bt = 0.08; this.audio.play('gr_bounce', Math.min(1, Math.abs(vn) / 10) * this.volAt(g.m.position) * 1.6); }
          g.w.scaleInPlace(0.7);
        }
      } else { g.m.position.addInPlace(step); g.ground = false; }
      g.bt -= dt;
      if (g.ground) { const k = Math.exp(-dt * 2.6); g.v.x *= k; g.v.z *= k; g.w.set(g.v.z / 0.075, 0, -g.v.x / 0.075); }
      g.m.rotation.x += g.w.x * dt; g.m.rotation.y += g.w.y * dt; g.m.rotation.z += g.w.z * dt;
      g.t -= dt;
      g.ph += dt * (3 + Math.max(0, 1.8 - g.t) * 9) * 6.283;   // parpadeo cada vez más rápido
      g.bands.setEnabled(g.t < 0.25 || Math.sin(g.ph) > -0.25);
      if (g.t <= 0) {
        const c = g.m.position.clone(); this.boomAt(c, 6);
        if (this.isAuth()) for (const id in this.P) {
          if (this.P[id].dead) continue; const q = this.posOf(id); if (!q) continue;
          const tp = q.add(new V3(0, 1, 0)), d = V3.Distance(c, tp);
          if (d < 6 && this.physics.visible(c, tp)) this.damage(id, 115 * (1 - d / 6) + 10, g.owner, 0, 'granada', [c.x, c.z], '');
        }
        g.m.dispose(false, true); this.GR.splice(i, 1);
      }
    }
  }

  /* ---------- recoger armas ---------- */
  tickPickup(dt, alive) {
    this.pickCd -= dt; this.reqT -= dt;
    const hud = this.hud, inp = this.input;
    const near = alive && this.pickCd <= 0 ? this.pickups.nearest(this.me.c.position) : null;
    this.near = near;
    document.body.classList.toggle('canuse', !!near);
    if (!near) { this.useHold = 0; hud.setPrompt(null); return; }
    const W = WEAPONS[near.w], mine = this.inv.slots.find((s) => s.k === near.w);
    if (mine) { // mismo arma: reabastece al pasar por encima
      if (!W.heat && mine.r < capOf(near.w)) { if (this.reqT <= 0) { this.reqT = 0.6; this.requestPick(near); } hud.setPrompt(`Munición de ${W.name}`, 1); }
      else hud.setPrompt(null);
      return;
    }
    const need = this.touch ? 0.01 : 0.35;
    if (inp.held.use) this.useHold += dt; else this.useHold = 0;
    const verb = this.touch ? 'Toca el botón ⇩' : 'Mantén E';
    hud.setPrompt(`${verb} para cambiar por ${W.name}`, Math.min(1, this.useHold / need));
    if (this.useHold >= need) { this.useHold = 0; this.requestPick(near); inp.held.use = false; }
  }
  requestPick(ref) {
    const cw = this.curSlot(), swap = !this.inv.slots.some((s) => s.k === ref.w);
    if (this.isAuth()) this.grant(this.myId, { kind: ref.kind, id: ref.id }, swap ? { k: cw.k, a: cw.a, r: cw.r } : null);
    else this.net.send({ t: 'pick', kind: ref.kind, id: ref.id, cw: swap ? { k: cw.k, a: cw.a, r: cw.r } : null });
  }
  /** Autoridad: concede un arma si sigue disponible y el jugador está cerca. */
  grant(pid, ref, cw) {
    const q = this.posOf(pid); if (!q) return;
    let w, a, r, p;
    if (ref.kind === 'spawn') {
      const s = this.pickups.spawns[ref.id]; if (!s || !s.on || Math.hypot(q.x - s.p[0], q.z - s.p[2]) > 3.5) return;
      w = s.w; a = WEAPONS[w].mag; r = WEAPONS[w].reserve; s.at = now() + 30000; this.pickups.setSpawn(s.i, false); this.net.broadcast({ t: 'pk', i: s.i, on: 0 });
    } else {
      const d = this.pickups.drops.get(ref.id); if (!d || Math.hypot(q.x - d.p[0], q.z - d.p[2]) > 3.5) return;
      w = d.w; a = d.a; r = d.r; this.pickups.removeDrop(d.id); this.net.broadcast({ t: 'dropgone', id: ref.id });
    }
    if (cw && WEAPONS[cw.k] && cw.k !== w) {
      const yw = pid === this.myId ? this.yaw : this.ENT[pid] ? this.ENT[pid].tyw : 0;
      this.makeDrop(cw.k, Math.min(WEAPONS[cw.k].mag, cw.a | 0), Math.min(capOf(cw.k), cw.r | 0), [q.x + Math.sin(yw) * 2.4, q.y, q.z + Math.cos(yw) * 2.4]);
    }
    const bb = this.bots.get(pid);
    if (bb) this.bots.equip(bb, w, a); else if (pid === this.myId) this.applyGot(w, a, r); else this.net.sendTo(pid, { t: 'got', w, a, r });
  }
  applyGot(w, a, r) {
    const j = this.inv.slots.findIndex((s) => s.k === w);
    if (j >= 0) { const s = this.inv.slots[j]; s.r = Math.min(capOf(w), s.r + a + r); }
    else { this.inv.slots[this.inv.cur] = { k: w, a, r, h: 0 }; this.vm.setWeapon(w, this.P[this.myId].lo, false, getCfg(w)); this.reloadT = 0; this.ads = 0; this.chargeT = 0; this.overheated = false; this.pickCd = 0.9; }
    this.audio.play('pick'); this.hud.tip(j >= 0 ? `+ munición · ${WEAPONS[w].name}` : WEAPONS[w].name);
  }

  /* ---------- bucle ---------- */
  update(dt) {
    if (this.phase === 'menu' || this.phase === 'lobby') { this.menuTick(dt); return; }
    const alive = this.tickLocal(dt);
    if (this.isAuth() && this.bots.list.length) {
      this.bots.tick(dt);
      for (const b of this.bots.list) {
        const e = this.ENT[b.id]; e.tp.copyFrom(b.mv.c.position); e.tyw = b.yaw; e.pt = b.pitch; e.air = !b.mv.ground; e.w = b.w;
        // recarga de los bots: se ve aquí y se envía a los demás
        const rl = b.reloadT > 0; if (rl && !e.botR) { const m = { t: 'reload', id: b.id, d: +b.reloadT.toFixed(2) }; this.applyReload(m); if (this.net.role === 'host') this.net.broadcast(m); } e.botR = rl;
      }
    }
    this.tickGrenades(dt); this.tickProjectiles(dt);
    if (this.isAuth()) {
      this.rules.tick(dt); this.timeLeft = this.rules.timeLeft;
      this.pickups.tickRespawn(now(), (i) => this.net.broadcast({ t: 'pk', i, on: 1 }));
    }
    this.pickups.update(dt, this.cam.globalPosition, this.isAuth(), (id) => { this.pickups.removeDrop(id); this.net.broadcast({ t: 'dropgone', id }); });
    this.updateEntities(dt);
    this.netTick(dt);
    this.hudTick(dt, alive);
  }
  menuTick(dt) {
    this.showCam.alpha += dt * this.spin;
    if (this.armoryTick) this.armoryTick(dt);
    this.showcaseT = (this.showcaseT || 0) + dt;
    if (this.showcase) animateSoldier(this.showcase, dt, { speed: 0, pitch: 0 }); // respira y cambia el peso de pie
    for (const s of this.pickups.spawns) if (s.node.isEnabled()) s.node.rotation.y += dt;
  }
  tickLocal(dt) {
    const mine = this.P[this.myId], inp = this.input;
    const alive = !!mine && !mine.dead && !this.rules.matchEnd && !this.endUntil;
    const on = this.active(), W = this.wOf(this.curSlot().k), s = this.curSlot();
    // vista
    if (on) {
      const adsMul = this.cam.fov / this.baseFov;
      const [dy, dp] = inp.takeLook(adsMul, this.aimFriction(), this.ads);
      this.yaw += dy; this.pitch = Math.max(-1.45, Math.min(1.45, this.pitch + dp));
      this.aimMagnet(dt);
    }
    // agacharse (C / botón): más lento, menos dispersión
    this.crouchT += ((alive && on && inp.held.crouch ? 1 : 0) - this.crouchT) * Math.min(1, dt * 10);
    if (alive) {
      const f = on ? inp.move.y : 0, r = on ? inp.move.x : 0;
      const sx = Math.sin(this.yaw), cz = Math.cos(this.yaw);
      let wx = sx * f + cz * r, wz = cz * f - sx * r; const l = Math.hypot(wx, wz); if (l > 1) { wx /= l; wz /= l; }
      this.physics.step(this.me, wx, wz, on && inp.held.jump && this.crouchT < 0.5, dt, (1 - this.ads * 0.25) * (1 - this.crouchT * 0.45) * (W.moveK || 1));
    } else if (this.me) { this.me.vx *= 0.9; this.me.vz *= 0.9; this.physics.step(this.me, 0, 0, false, dt); }
    this.tickPickup(dt, alive && on);
    // apuntar
    const wantAds = alive && on && inp.held.aim && this.reloadT <= 0 && this.vm.swapT >= 0.6 && this.meleeT <= 0;
    const prevAds = this.ads; this.ads += ((wantAds ? 1 : 0) - this.ads) * Math.min(1, dt * 11 * (W.adsK || 1));
    if (Math.abs(this.ads - (wantAds ? 1 : 0)) < 0.01) this.ads = wantAds ? 1 : 0;
    this.sendAds(this.ads > 0.5 ? 1 : 0);
    if (!wantAds && inp.held.aim && this.touch === false && !alive) inp.held.aim = false;
    const zoom = 1 + (W.adsZoom - 1) * this.ads;
    const tf = this.baseFov / (1 + (W.adsZoom - 1) * this.ads * 0.999);
    this.cam.fov += (tf - this.cam.fov) * Math.min(1, dt * 18);
    const scoped = this.ads > 0.9 && !!W.scope;
    // cámara
    this.recoil = Math.max(0, this.recoil - dt * 4);
    { const rec = (W.rc ? W.rc.rec : 7) * (this.shotIdxT > 0.2 ? 0.15 : 1), k = Math.exp(-rec * dt); this.rcP *= k; this.rcY *= k; if (this.rcP < 1e-5) this.rcP = 0; this.bloom *= Math.exp(-dt * 2.2); this.shotIdxT -= dt; if (this.shotIdxT <= 0) this.shotIdx = 0;
      this.glowK = Math.max(0, this.glowK - dt * 14); /* antes subía el brillo de TODO el mapa en cada disparo */ }
    const dead = !!mine && mine.dead;
    this.deadT = dead ? Math.min(1, (this.deadT || 0) + dt * 2) : 0;
    this.cam.position.set(this.me.c.position.x, this.me.c.position.y + EYE - this.deadT * 1.2 - this.crouchT * 0.55, this.me.c.position.z);
    const sk = this.shake * this.shake * 0.05; this.cam.rotation.set(this.pitch - this.rcP - this.recoil * 0.012 * (1 - this.ads * 0.4) + (sk ? (Math.random() - 0.5) * sk : 0), this.yaw + this.rcY + (sk ? (Math.random() - 0.5) * sk : 0), this.deadT * 0.5 + (sk ? (Math.random() - 0.5) * sk * 1.5 : 0));
    // temporizadores
    this.fireT = Math.max(-0.06, this.fireT - dt); this.meleeT -= dt; this.burstT = Math.max(-0.06, this.burstT - dt);
    if (!W.heat || s.h > 0) { /* el calor se gestiona abajo */ }
    if (this.reloadT > 0) {
      this.reloadT -= dt;
      if (this.reloadT <= 0) { if (W.heat) { s.h = 0; this.overheated = false; } else { const take = Math.min(W.mag - s.a, s.r); s.a += take; s.r -= take; } this.reloadT = 0; }
    }
    if (alive && this.meleeT > 0.3 && !this.meleeDone) { this.meleeDone = true; this.shoot(true); }
    if (this.meleeT <= 0) this.meleeDone = false;
    // disparo
    let trig = alive && on && inp.held.fire;
    if (inp.takeFireEdge()) this.edgeBuf = 0.12; else this.edgeBuf = Math.max(0, (this.edgeBuf || 0) - dt);
    let edge = this.edgeBuf > 0 && trig;
    if (alive && on && this.touch && this.settings.autofire && this.reloadT <= 0) { // disparo automático al apuntar a un enemigo
      this.autoT -= dt;
      if (this.autoT <= 0) { this.autoT = 0.06; const r = this.ray(this.myId, this.cam.globalPosition, this.cam.getDirection(B.Axis.Z), Math.min(W.range, 90)); this.autoOn = r.vid !== null; }
      if (this.autoOn) { trig = true; edge = true; }
    } else this.autoOn = false;
    if (alive && on && !W.heat && s.a <= 0 && s.r > 0 && this.reloadT <= 0 && this.fireT <= 0 && this.burstLeft === 0 && this.chargeT === 0 && this.meleeT <= 0 && this.vm.swapT >= 1) this.startReload();
    for (let n = 0; n < 3; n++) { if (!this.tickFire(dt, trig, edge, W, s, alive && on)) break; edge = false; } // por "ticks": la cadencia no depende de los FPS
    if (this.firedNow) { this.edgeBuf = 0; this.firedNow = false; }
    if (W.heat && !(trig && !this.overheated)) { s.h = Math.max(0, s.h - W.heat.cool * dt); if (this.overheated && s.h < W.heat.resume) this.overheated = false; }
    // arma en pantalla
    const speed = Math.hypot(this.me.vx, this.me.vz);
    this.vm.update(dt, { ads: this.ads, speed: this.me.ground ? speed : speed * 0.4, reload: this.reloadT > 0 ? 1 - this.reloadT / this.reloadDur : 0, recoil: this.recoil, partial: this.reloadPart, hidden: !alive || this.phase !== 'play' });
    for (const ev of this.vm.events) { if (ev === 'gr_release') this.releaseGrenade(); else this.vmEvent(ev); }
    this.tickHeatSmoke(dt, W);
    this.scoped = scoped; this.curW = W;
    return alive;
  }
  /** Eventos de la animación del arma en mano: sonidos y partículas. */
  vmEvent(ev) {
    if (ev === 'steam') {
      const g = this.vm.g; if (!g || !g.fins) return; g.computeWorldMatrix(true);
      for (const f of g.fins) { const p = f.getAbsolutePosition().add(this.cam.getDirection(B.Axis.Z).scale(0.25)); this.fx.puff(p, new V3(f.side * 0.5, 0.9 + Math.random() * 0.5, 0.2), [0.75, 0.88, 1], 0.12 + Math.random() * 0.05, 0.7); }
    } else if (ev === 'spark') {
      const g = this.vm.g; if (!g || !g.magNode) return; g.computeWorldMatrix(true); const p = g.magNode.getAbsolutePosition(); this.fx.impact(p, this.cam.getDirection(B.Axis.Y), 'energy', 10); this.fx.flashLight(p, '#ff7ad9', 1.2, 0.15, 5);
    } else this.audio.play(ev);
  }
  /** Humo leve del cañón tras ráfagas largas. */
  tickHeatSmoke(dt, W) {
    this.barrelHeat = Math.max(0, this.barrelHeat - dt * 0.3); this.smokeT -= dt; this.shake = Math.max(0, this.shake - dt * 3);
    if (this.barrelHeat > 0.55 && this.smokeT <= 0 && this.vm.g && W.type !== 'beam' && this.reloadT <= 0) {
      this.smokeT = 0.18 + Math.random() * 0.12; this.vm.g.computeWorldMatrix(true);
      this.fx.puff(this.vm.g.muzzle.getAbsolutePosition(), new V3((Math.random() - 0.5) * 0.2, 0.5 + Math.random() * 0.3, 0.2), [0.7, 0.7, 0.72], 0.07, 0.9);
    }
  }
  /** Un intento de disparo. Devuelve true si disparó (el llamador puede repetir si el fotograma fue largo). */
  tickFire(dt, trig, edge, W, s, ok) {
    if (!ok) { this.chargeT = 0; this.burstLeft = 0; return false; }
    const busy = this.reloadT > 0 || this.meleeT > 0 || this.vm.swapT < 0.8;
    const empty = !W.heat && s.a <= 0;
    if (W.type === 'charge') { // el riel se carga mientras se mantiene pulsado
      if (trig && !busy && this.fireT <= 0 && !empty) {
        if (this.chargeT === 0) this.audio.play('charge', 0.7, W.charge);
        this.chargeT += dt;
        if (this.chargeT >= W.charge) { this.chargeT = 0; this.afterShot(W, s); this.inputRelease(); }
      } else { this.chargeT = 0; if (trig && empty && edge) this.emptyClick(s); }
      return false;
    }
    if (this.burstLeft > 0 && this.burstT <= 0 && !busy) { if (s.a > 0) { s.a--; this.burstT += W.burstGap; this.burstLeft--; this.afterShot(W, s, true); return true; } this.burstLeft = 0; return false; }
    if (!trig || busy || this.fireT > 0) { if (trig && empty && edge && !busy) this.emptyClick(s); return false; }
    if (W.type === 'auto' || W.type === 'beam' || edge) {
      if (W.heat) { if (this.overheated) return false; }
      else if (empty) { if (edge || W.type === 'auto') this.emptyClick(s); return false; }
      if (!W.heat) s.a--;
      if (W.type === 'burst') { this.burstLeft = W.burst - 1; this.burstT = Math.max(this.burstT, 0) + W.burstGap; }
      this.afterShot(W, s, false);
      return W.type === 'auto' || W.type === 'beam';
    }
    return false;
  }
  inputRelease() { this.input.held.fire = false; }
  emptyClick(s) {
    if (this.fireT > 0) return; this.fireT = 0.25; this.audio.play('empty');
    if (s.r > 0) this.startReload();
  }
  afterShot(W, s, inBurst) {
    this.firedNow = true;
    if (W.type === 'charge') s.a--;
    if (!inBurst) this.fireT += W.rate;
    if (W.heat) { s.h += W.heat.perShot * (W.rate / 0.05); if (s.h >= W.heat.over) { s.h = 1; this.overheated = true; this.audio.play('vent', 0.5); } }
    this.recoil = Math.min(1, this.recoil + (W.pellets > 1 || W.dmg > 50 ? 0.9 : W.type === 'beam' ? 0.02 : 0.2));
    this.barrelHeat = Math.min(1, this.barrelHeat + 0.045 * (W.rate < 0.15 ? 1 : 2.5)); this.kickView(W); this.glowK = 1; if (W.dmg >= 26 && W.type !== 'burst') this.vibe(14);
    this.vm.kick(); this.shoot(false);
  }

  /* ---------- entidades remotas ---------- */
  updateEntities(dt) {
    const t = now();
    for (const id in this.ENT) {
      const e = this.ENT[id], p = this.P[id];
      const prev = e.pos.clone(); e.pos.copyFrom(V3.Lerp(e.pos, e.tp, Math.min(1, dt * 14)));
      if (V3.Distance(e.pos, e.tp) > 6) e.pos.copyFrom(e.tp);
      const dy = Math.atan2(Math.sin(e.tyw - e.yw), Math.cos(e.tyw - e.yw)); e.yw += dy * Math.min(1, dt * 14);
      const id_ = Math.max(dt, 1e-3), k8 = Math.min(1, dt * 8);
      e.vx += ((e.pos.x - prev.x) / id_ - e.vx) * k8; e.vz += ((e.pos.z - prev.z) / id_ - e.vz) * k8; e.spd = Math.hypot(e.vx, e.vz);
      // disparos e impactos recibidos se ven en el cuerpo
      const lf = this.lastFire[id] || 0; if (lf > e.fireSeen) { e.fireSeen = lf; const W = WEAPONS[e.w]; soldierFire(e.s, !!W && (W.dmg > 40 || W.pellets > 1)); }
      if (p) { const hp = p.hp + p.sh; if (e.hpPrev >= 0 && hp < e.hpPrev - 0.5 && !p.dead) soldierHit(e.s); e.hpPrev = hp; }
      e.s.root.position.copyFrom(e.pos); e.s.root.rotation.y = e.yw;
      if (e.w && e.w !== e.s.wkey && WEAPONS[e.w]) setSoldierWeapon(e.s, e.w);
      e.s.ads += ((e.adsT || 0) - e.s.ads) * Math.min(1, dt * 10);
      e.s.reload = e.rStart && t < e.rStart + e.rDur ? (t - e.rStart) / e.rDur : 0;
      // distancia libre delante del pecho (cada ~0,1 s, repartido entre soldados): el arma no atraviesa paredes
      e.wallT = (e.wallT ?? Math.random() * 0.1) - dt;
      if (e.wallT <= 0) { e.wallT = 0.1; this._wo = this._wo || new V3(); this._wo.set(e.pos.x, e.pos.y + 1.3, e.pos.z); const h = this.physics.cast(this._wo, new V3(Math.sin(e.yw), 0, Math.cos(e.yw)), 1.3, levelOnly); e.wallD = h && h.hit ? h.distance : 1.3; }
      animateSoldier(e.s, dt, { speed: p && p.dead ? 0 : e.spd, vx: e.vx, vz: e.vz, pitch: e.pt, air: e.air, dead: p && p.dead, crouch: e.cr, wall: e.wallD });
    }
  }

  /* ---------- HUD ---------- */
  hudTick(dt, alive) {
    const mine = this.P[this.myId]; if (!mine) return;
    const s = this.curSlot(), W = this.wOf(s.k);
    const list = Object.values(this.P).sort((a, b) => b.k - a.k), lead = list[0];
    const tl = Math.max(0, Math.ceil(this.timeLeft));
    if (!this.rules.matchEnd && !this.endUntil) this.hud.setCenter(mine.dead ? 'Reapareciendo…' : '');
    else if (this.endUntil && now() > this.endUntil) this.endUntil = 0;
    const radar = [], t = now();
    for (const id in this.P) {
      if (id === this.myId || this.P[id].dead) continue; const q = this.posOf(id); if (!q) continue;
      const b = this.bots.get(id), e = this.ENT[id], spd = b ? Math.hypot(b.mv.vx, b.mv.vz) : e ? e.spd : 0;
      const fire = t - (this.lastFire[id] || 0) < 1500;
      if (spd > 2.5 || fire) radar.push({ x: q.x, z: q.z, fire });
    }
    const inp = this.input;
    if (this.touch && this._aimOn !== inp.held.aim) { this._aimOn = inp.held.aim; const ta = document.getElementById('tAim'); if (ta) ta.classList.toggle('on', inp.held.aim); }
    if (this.touch && this._crOn !== inp.held.crouch) { this._crOn = inp.held.crouch; const tc = document.getElementById('tCrouch'); if (tc) tc.classList.toggle('on', inp.held.crouch); }
    this.hud.frame(dt, {
      me: mine, slot: s, W, other: this.inv.slots[1 - this.inv.cur], grenades: this.grenades, reloadP: this.reloadT > 0 ? 1 - this.reloadT / this.reloadDur : 0,
      charge: W.charge ? this.chargeT / W.charge : 0, spread: this.curSpread(), fov: this.cam.fov, vh: innerHeight, scoped: this.scoped, alive, yaw: this.yaw,
      px: this.me.c.position.x, pz: this.me.c.position.z, radar,
      myK: mine.k, leadK: lead ? lead.k : 0, leadName: lead ? lead.name : '', leadMe: !lead || lead.id === this.myId, limit: this.killLimit,
      timeText: `${Math.floor(tl / 60)}:${String(tl % 60).padStart(2, '0')}`,
      fps: this.settings.fps ? this.engine.fps : null, board: inp.held.scoreboard, players: list, myId: this.myId,
    });
  }

  /* ---------- red ---------- */
  netTick(dt) {
    if (!this.mode || this.mode === 'practice') return;
    this.sendT -= dt;
    if (this.sendT <= 0) {
      this.sendT = 0.05; const s = this.curSlot();
      const st = { t: 'st', id: this.myId, p: arr(this.me.c.position), y: +this.yaw.toFixed(3), x: +this.pitch.toFixed(3), a: this.me.ground ? 0 : 1, c: this.crouchT > 0.5 ? 1 : 0, w: s.k, am: s.a, rs: s.r };
      if (this.mode === 'host') {
        this.net.broadcast(st);
        for (const b of this.bots.list) { const bp = b.mv.c.position; this.net.broadcast({ t: 'st', id: b.id, p: arr(bp), y: +b.yaw.toFixed(3), x: +b.pitch.toFixed(3), a: b.mv.ground ? 0 : 1, w: b.w }); }
      } else this.net.send(st);
    }
    if (this.mode === 'host') {
      this.psT -= dt;
      if (this.psT <= 0) { this.psT = 0.1; this.net.broadcast({ t: 'ps', rt: Math.round(this.rules.timeLeft), l: Object.values(this.P).map((p) => [p.id, Math.round(p.hp), Math.round(p.sh), p.dead ? 1 : 0, p.k, p.d]) }); }
      this.beatT -= dt;
      if (this.beatT <= 0 && this.roomRec) { this.beatT = 5; this.lobby.beat(this.roomRec.id, Object.keys(this.P).length).catch(() => {}); }
    }
  }
  /** Crea sala (anfitrión). opts: {kind:'lan'|'peer'|'node', name, max, kills, bots, signal}. Devuelve {code, ip}. */
  async hostRoom(opts) {
    const kind = opts.kind || 'lan', code = makeCode();
    const info = await this.net.host(kind, { name: opts.name, max: opts.max, code, signal: opts.signal });
    this.setMap(opts.map);
    this.killLimit = opts.kills; this.rules.killLimit = opts.kills; this.maxPlayers = opts.max; this.hostBots = Math.max(0, Math.min(6, opts.bots | 0));
    this.initLocal('host', 'h'); this.phase = 'lobby'; this.roomName = opts.name; this.started = false;
    this.net.code = info.code || code;
    if (kind === 'node') {
      try {
        const room = await this.lobby.create({ name: opts.name, hostPeerId: this.net.prefix + code, code, max: opts.max, kills: opts.kills, map: getMap(this.mapId).name });
        this.roomRec = room; this.net.code = room.code;
      } catch (e) { this.ui.toast('La sala no se pudo publicar en el servidor: ' + e.message, 4000); }
    }
    return { kind, code: this.net.code, ip: info.ip || '', ips: info.ips || [] };
  }
  startHosted() {
    this.started = true; this.net.broadcast({ t: 'begin' }); this.phase = 'menu'; this.beginPlay();
  }
  /** kind: 'lan' (target = IP o IP:puerto) | 'peer' | 'node' (target = código/peerId). */
  async joinRoom(kind, target, opts = {}) {
    this.mode = 'client'; this.phase = 'lobby'; this.started = false; this.myId = null; this.closedByHost = false;
    const c = await this.net.join(kind, target, opts);
    this.net.send({ t: 'hello', name: this.name, lo: this.lo });
    return c;
  }
  hostHandle(c, d) {
    if (!d || typeof d !== 'object') return;
    if (d.t === 'hello') {
      if (Object.keys(this.P).length >= (this.maxPlayers || 8)) { c.send({ t: 'full' }); setTimeout(() => c.close(), 300); return; }
      let n = 1; while (this.P['p' + n]) n++;
      const id = 'p' + n; c.pid = id; this.net.conns[id] = c;
      const lo = sanitizeLoadout(d.lo);
      this.addPlayer(id, String(d.name || 'Soldado').slice(0, 14), lo);
      this.P[id].dead = true; this.P[id].respawnAt = 0;
      c.send({ t: 'welcome', id, players: Object.values(this.P).map((p) => ({ id: p.id, name: p.name, lo: p.lo, k: p.k, d: p.d })), pk: this.pickups.spawns.map((s) => (s.on ? 1 : 0)), drops: [...this.pickups.drops.values()].map((x) => ({ id: x.id, w: x.w, a: x.a, r: x.r, p: x.p })), rt: Math.round(this.rules.timeLeft), kills: this.killLimit, started: this.started, name: this.roomName, map: this.mapId, amb: this.map.ambience.state() });
      this.net.broadcast({ t: 'join', id, name: this.P[id].name, lo }, id);
      this.hud.feed(`${esc(this.P[id].name)} entró`);
      return;
    }
    const id = c.pid; if (!id || !this.P[id]) return;
    const p = this.P[id];
    if (d.t === 'st') {
      if (!Array.isArray(d.p) || d.p.length !== 3) return;
      d.id = id; this.applyState(d); this.net.broadcast(d, id);
      p.w = WEAPONS[d.w] ? d.w : p.w; p.am = d.am | 0; p.rs = d.rs | 0;
    } else if (d.t === 'shot') {
      const W = WEAPONS[d.w]; if (W && d.o) { const e = (d.e || []).slice(0, 8); this.remoteShot(id, W, new V3(...d.o), e.map((x) => new V3(...x)), d.sp); this.net.broadcast({ t: 'fx', id, w: d.w, o: d.o, e, sp: d.sp ? 1 : 0 }, id); this.audio.play('shot', this.volAt(this.posOf(id)), d.sp ? SUPP : W.snd); this.lastFire[id] = now(); this.loud[id] = [this.bots.t, d.sp ? 0.3 : 1]; }
      if (p.dead) return;
      const max = d.w === 'melee' ? MELEE : W ? W.dmg * W.head * W.pellets * 1.2 : 0, from = this.posOf(id);
      for (const [v, dm, h] of (d.hits || []).slice(0, 8)) if (this.P[v]) this.damage(v, Math.min(+dm || 0, max), id, !!h, d.w === 'melee' ? 'golpe' : W.name, from ? [from.x, from.z] : null, d.w === 'melee' ? '' : d.w);
    } else if (d.t === 'gr') { d.id = id; this.throwGrenade(id, new V3(...d.o), new V3(...d.v)); this.net.broadcast(d, id); }
    else if (d.t === 'proj') {
      if (p.dead || typeof d.id !== 'string' || d.id.length > 24) return;
      const o = new V3(...d.o); let v = new V3(...d.v); const sp = WEAPONS.launcher.projectile.speed; if (v.length() > sp * 1.2) v = v.normalize().scale(sp);
      this.spawnProj(d.id, id, o, v); this.net.broadcast({ t: 'proj', id: d.id, by: id, o: arr(o), v: arr(v) }, id);
    } else if (d.t === 'pick') this.grant(id, { kind: d.kind, id: d.id }, d.cw);
    else if (d.t === 'reload') { const m = { t: 'reload', id, d: +d.d || 1.5 }; this.applyReload(m); this.net.broadcast(m, id); }
    else if (d.t === 'ads') { const m = { t: 'ads', id, v: d.v ? 1 : 0 }; this.applyAds(m); this.net.broadcast(m, id); }
    else if (d.t === 'fall') { const q = this.posOf(id); if (this.map.def.ENV.killY !== undefined && (!q || q.y < this.map.def.ENV.killY + 6)) this.damage(id, 999, id, false, 'lava', null, ''); }
    else if (d.t === 'loadout') { const lo = sanitizeLoadout(d.lo); this.setLoadout(id, lo); this.net.broadcast({ t: 'loadout', id, lo }, id); }
  }
  onConnClose(c) {
    if (this.net.role === 'host') {
      const id = c.pid; if (!id) return; delete this.net.conns[id];
      const n = this.P[id] && this.P[id].name; this.removePlayer(id); this.net.broadcast({ t: 'leave', id });
      this.hud.feed(`${esc(n || 'Alguien')} salió`);
    } else {
      if (this.closedByHost) return; this.closedByHost = true;
      if (this.phase === 'play') { this.hud.setCenter('El anfitrión terminó la partida'); this.onLobbyEvent && this.onLobbyEvent('hostgone'); }
      else { this.ui.toast('El anfitrión cerró la sala', 4000); this.onLobbyEvent && this.onLobbyEvent('closed'); }
    }
  }
  clientHandle(d) {
    if (!d || typeof d !== 'object') return;
    const t = d.t;
    if (t === 'welcome') {
      this.myId = d.id; this.killLimit = d.kills || 15; this.timeLeft = d.rt || 600; this.roomName = d.name; this.setMap(d.map, d.amb);
      this.P = {}; this.bots.P = this.P; this.rules.P = this.P;
      this.addPlayer(d.id, this.name, this.lo);
      for (const p of d.players) { if (p.id === d.id) continue; this.addPlayer(p.id, p.name, p.lo); Object.assign(this.P[p.id], { k: p.k | 0, d: p.d | 0 }); }
      (d.pk || []).forEach((on, i) => { this.pickups.spawns[i].on = !!on; });
      for (const x of d.drops || []) this.pickups.addDrop(x);
      this.onLobbyEvent && this.onLobbyEvent('welcome');
      if (d.started) { this.started = true; this.phase = 'menu'; this.beginPlay(); }
    } else if (t === 'begin') { if (this.phase !== 'play') { this.started = true; this.phase = 'menu'; this.beginPlay(); } }
    else if (t === 'full') { this.ui.toast('La sala está llena', 4000); this.onLobbyEvent && this.onLobbyEvent('full'); }
    else if (t === 'join') { this.addPlayer(d.id, d.name, d.lo); this.hud.feed(`${esc(d.name)} entró`); }
    else if (t === 'leave') { const n = this.P[d.id] && this.P[d.id].name; this.removePlayer(d.id); this.hud.feed(`${esc(n || 'Alguien')} salió`); }
    else if (t === 'st') this.applyState(d);
    else if (t === 'fx') { const W = WEAPONS[d.w] || WEAPONS.rifle; this.remoteShot(d.id, W, new V3(...d.o), d.e.map((x) => new V3(...x)), d.sp); this.audio.play(W.type === 'beam' ? 'beam' : 'shot', this.volAt(this.posOf(d.id)), d.sp ? SUPP : W.snd); this.lastFire[d.id] = now(); }
    else if (t === 'ps') {
      this.timeLeft = d.rt;
      for (const [id, hp, sh, dead, k, de] of d.l) { const p = this.P[id]; if (!p) continue; Object.assign(p, { hp, sh, dead: !!dead, k, d: de }); }
    } else if (t === 'kill') this.onKill(d);
    else if (t === 'spawn') { if (this.P[d.id]) { this.P[d.id].dead = false; this.P[d.id].hp = HEALTH; this.P[d.id].sh = SHIELD; } this.spawnAt(d.id, d.p); }
    else if (t === 'end') this.onEnd(d);
    else if (t === 'reset') { this.endUntil = 0; this.hud.setCenter(''); this.pickups.clearDrops(); }
    else if (t === 'gr') this.throwGrenade(d.id, new V3(...d.o), new V3(...d.v));
    else if (t === 'proj') this.spawnProj(d.id, d.by, new V3(...d.o), new V3(...d.v));
    else if (t === 'boom') this.boomAt(new V3(...d.p), d.r || 4.5, d.id);
    else if (t === 'pk') { this.pickups.setSpawn(d.i, !!d.on); }
    else if (t === 'drop') this.pickups.addDrop(d);
    else if (t === 'dropgone') this.pickups.removeDrop(d.id);
    else if (t === 'got') this.applyGot(d.w, d.a, d.r);
    else if (t === 'dmg') this.hurtMe(d.f);
    else if (t === 'reload') this.applyReload(d);
    else if (t === 'ads') this.applyAds(d);
    else if (t === 'loadout') this.setLoadout(d.id, d.lo);
  }
  applyReload(d) { const e = this.ENT[d.id]; if (e) { e.rStart = now(); e.rDur = (d.d || 1.5) * 1000; } }
  applyAds(d) { const e = this.ENT[d.id]; if (e) e.adsT = d.v ? 1 : 0; }
  applyState(d) {
    const e = this.ENT[d.id]; if (!e) return;
    e.tp.set(...d.p); e.tyw = d.y; e.pt = d.x; e.air = !!d.a; e.cr = !!d.c; if (e.pos.y < -40) e.pos.copyFrom(e.tp);
    if (d.w && WEAPONS[d.w]) e.w = d.w;
  }
  sendLoadout() { if (this.mode === 'client') this.net.send({ t: 'loadout', lo: this.lo }); else if (this.mode === 'host') this.net.broadcast({ t: 'loadout', id: this.myId, lo: this.lo }); }

  /* ---------- vitrina (menú) ---------- */
  setShowcase(lo) {
    if (this.phase === 'play') return;
    if (this.showcase) disposeSoldier(this.showcase);
    this.showcase = buildSoldier(this.scene, lo, 'show'); this.showcase.root.position.set(0, 3.6, 0);
    this.scene.activeCamera = this.showCam;
  }
}
