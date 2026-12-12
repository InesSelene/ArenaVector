// IA de bots: patrulla por un grafo de navegación (A*), persecución del último punto visto, cobertura con
// escudo bajo, esquiva lateral y saltos, recogida de armas del suelo, granadas y reacción con retraso humano.
import { B } from '../engine/babylon.js';
import { WEAPONS } from './weapons.js';
import { NavGraph } from './nav.js';
import { jitter, rndPick } from './util.js';

const V3 = B.Vector3;
export const BOTNAMES = ['Kestrel', 'Orión', 'Vega', 'Talos', 'Nova', 'Rook'];
const BOT_WEAPONS = ['rifle', 'rifle', 'smg', 'carbine', 'pistol', 'shotgun'];
const WANT = { rail: 4, rifle: 4, carbine: 4, smg: 3, shotgun: 3, pistol: 1 }; // armas que un bot sabe usar (launcher/arc no)
/** Dificultad (Ajustes): reacción [mín,máx] s, multiplicador de dispersión, velocidad de giro, daño. */
export const DIFFS = [
  { name: 'Fácil', react: [0.35, 0.5], acc: 1.8, turn: 3.6, dmg: 0.55 },
  { name: 'Normal', react: [0.3, 0.45], acc: 1.0, turn: 5.0, dmg: 0.72 },
  { name: 'Difícil', react: [0.25, 0.34], acc: 0.55, turn: 7.5, dmg: 0.9 },
];
const rr = (a, b) => a + Math.random() * (b - a);
const angDiff = (a, b) => Math.atan2(Math.sin(a - b), Math.cos(a - b));

export class Bots {
  constructor(ctx) { this.ctx = ctx; this.list = []; this.P = {}; this.nav = null; this.navStarted = false; this.t = 0; }
  /** Cambia de mapa: descarta los bots y crea el grafo de navegación del nuevo (se construye al empezar la partida). */
  setMap(def) { this.clear(); this.nav = new NavGraph(this.ctx.physics, def); this.navStarted = false; }
  clear() { for (const b of this.list) b.mv.c.dispose(); this.list = []; }
  /** Construye (de forma incremental) el grafo de navegación. Llamar al empezar partida. */
  prepare() { if (!this.navStarted) { this.navStarted = true; this.nav.begin(); } }
  add(id, spawn) {
    const w = rndPick(BOT_WEAPONS);
    const b = {
      id, w, mv: this.ctx.physics.makeMover(spawn), yaw: Math.random() * 6.28, pitch: 0, ammo: WEAPONS[w].mag, grens: 2,
      st: 'patrol', path: null, pi: 0, goal: -1, goalT: 0, think: 0, tid: null, scan: Math.random() * 0.2, vis: 0, react: 0, seenT: 0,
      lastSeen: null, lostT: 0, chaseT: 0, lookT: 0, coverT: 0, fireCd: 1, reloadT: 0, strafe: 1, strafeT: 0, jumpT: 1 + Math.random() * 2, grenCd: 6 + Math.random() * 8, grenChk: 0,
      stuck: 0, ref: new V3(spawn[0], spawn[1], spawn[2]), refT: 0, pickT: 0, travelled: 0, lastP: new V3(spawn[0], spawn[1], spawn[2]),
    };
    this.list.push(b); return b;
  }
  get(id) { return this.list.find((b) => b.id === id); }
  remove(id) { const b = this.get(id); if (b) { b.mv.c.dispose(); this.list = this.list.filter((x) => x !== b); } }
  reset(b) { b.st = 'patrol'; b.path = null; b.tid = null; b.lastSeen = null; b.react = 0; b.grens = 2; b.reloadT = 0; b.fireCd = 1; b.ammo = WEAPONS[b.w].mag; b.stuck = 0; b.lastP.copyFrom(b.mv.c.position); b.refT = 0; }
  equip(b, w, a) { b.w = w; b.ammo = Math.max(1, a | 0); b.reloadT = 0; b.fireCd = 0.6; }
  /** Me han herido: girar hacia el atacante aunque no lo vea. */
  alert(id, from) {
    const b = this.get(id); if (!b || !from) return;
    if (!b.tid && b.st !== 'cover') { b.lastSeen = new V3(from[0], b.mv.c.position.y, from[1]); b.st = 'chase'; b.chaseT = 6; b.path = null; }
    b.hurtAt = this.t; b.threat = new V3(from[0], b.mv.c.position.y, from[1]);
  }
  tick(dt) {
    this.t += dt;
    if (this.navStarted && !this.nav.ready) this.nav.build(90);
    for (const b of this.list) this.one(b, dt);
  }
  diff() { return DIFFS[Math.max(0, Math.min(2, this.ctx.diff ? this.ctx.diff() : 1))]; }

  /* ---------- navegación ---------- */
  setGoal(b, gi, st) {
    const nav = this.nav, p = b.mv.c.position, from = nav.nearestIdx(p.x, p.y, p.z);
    const path = from >= 0 && gi >= 0 ? nav.path(from, gi) : null;
    b.path = path; b.pi = path && path.length > 1 && this._passed(b, path) ? 1 : 0; b.goal = gi; b.goalT = 22; return !!path;
  }
  _passed(b, path) { // si el segundo nodo queda más cerca que el primero, salta el primero
    const n = this.nav.nodes, p = b.mv.c.position, a = n[path[0]], c = n[path[1]];
    return Math.hypot(c[0] - p.x, c[2] - p.z) < Math.hypot(c[0] - a[0], c[2] - a[2]);
  }
  /** Dirección hacia el siguiente nodo; null si el camino terminó. */
  follow(b) {
    if (!b.path || b.pi >= b.path.length) return null;
    const n = this.nav.nodes[b.path[b.pi]], p = b.mv.c.position;
    let dx = n[0] - p.x, dz = n[2] - p.z, d = Math.hypot(dx, dz);
    const last = b.pi === b.path.length - 1;
    if (d < (last ? 0.9 : 1.3) || (d < 2.2 && Math.abs(n[1] - p.y) > 2.5)) { b.pi++; return this.follow(b); }
    if (d > 16 && b.pi === 0 && b.goal >= 0) { this.setGoal(b, b.goal); return null; } // desviado: replanificar
    return [dx / d, dz / d, n];
  }
  /** Elige a dónde ir: arma útil si la necesita; si no, un nodo cualquiera lejos de donde está. */
  chooseGoal(b) {
    const nav = this.nav, p = b.mv.c.position, c = this.ctx;
    const mine = WANT[b.w] || 1;
    if (Math.random() < (mine <= 1 ? 0.9 : 0.3)) {
      const pk = c.pickups; let best = null, bd = 1e9;
      pk.spawns.forEach((s) => { if (!s.on || !WANT[s.w] || WANT[s.w] <= mine - (mine <= 3 ? 0 : 1) || s.w === b.w) return; const d = Math.hypot(s.p[0] - p.x, s.p[2] - p.z) + Math.abs(s.p[1] - p.y) * 3; if (d < bd) { bd = d; best = { kind: 'spawn', id: s.i, x: s.p[0], y: s.p[1], z: s.p[2] }; } });
      for (const [id, d0] of pk.drops) { if (!WANT[d0.w] || d0.w === b.w || WANT[d0.w] < mine) continue; const d = Math.hypot(d0.p[0] - p.x, d0.p[2] - p.z) + Math.abs(d0.p[1] - p.y) * 3; if (d < bd) { bd = d; best = { kind: 'drop', id, x: d0.p[0], y: d0.p[1], z: d0.p[2] }; } }
      if (best && bd < 90) { const gi = nav.nearestIdx(best.x, best.y, best.z, 6); if (gi >= 0 && this.setGoal(b, gi)) { b.want = best; return; } }
    }
    b.want = null;
    for (let k = 0; k < 6; k++) {
      const gi = (Math.random() * nav.nodes.length) | 0, n = nav.nodes[gi];
      if (Math.hypot(n[0] - p.x, n[2] - p.z) < 12) continue;
      if (this.setGoal(b, gi)) return;
    }
  }
  /** Nodo cercano que NO ve la amenaza. */
  findCover(b, threat) {
    const nav = this.nav, p = b.mv.c.position, ph = this.ctx.physics, te = threat.add(new V3(0, 1.5, 0));
    const c = nav.nodes.map((n, i) => [i, Math.hypot(n[0] - p.x, n[2] - p.z) + Math.abs(n[1] - p.y) * 2]).filter((x) => x[1] > 3 && x[1] < 30).sort((a, z) => a[1] - z[1]);
    for (let k = 0; k < Math.min(10, c.length); k++) { const n = nav.nodes[c[k][0]]; if (!ph.visible(te, new V3(n[0], n[1] + 1.4, n[2]))) return c[k][0]; }
    return -1;
  }
  /** Quita la componente que llevaría al bot a caer por un borde. */
  safe(b, wx, wz, dist = 0.9) {
    if (!(wx || wz) || !b.mv.ground) return [wx, wz];
    const p = b.mv.c.position, l = Math.hypot(wx, wz), ph = this.ctx.physics;
    const o = new V3(p.x + (wx / l) * dist, p.y + 0.7, p.z + (wz / l) * dist), h = ph.scene.pickWithRay(new B.Ray(o, new V3(0, -1, 0), 2.4), (m) => m.metadata && m.metadata.level);
    if (h && h.hit && h.pickedPoint.y > p.y - 1.0) return [wx, wz];
    return [0, 0];
  }

  /* ---------- un bot ---------- */
  one(b, dt) {
    const c = this.ctx, P = this.P, ph = c.physics, st = P[b.id], D = this.diff();
    if (!st || st.dead || c.ended()) { b.mv.vx *= 0.8; b.mv.vz *= 0.8; if (st && st.dead && b.st !== 'dead') { b.st = 'dead'; } return; }
    if (b.st === 'dead') this.reset(b);
    const pos = b.mv.c.position, eye = pos.add(new V3(0, 1.6, 0)), W = WEAPONS[b.w];
    b.think -= dt; b.scan -= dt; b.goalT -= dt; b.fireCd -= dt; b.reloadT -= dt; b.react -= dt; b.strafeT -= dt; b.jumpT -= dt; b.grenCd -= dt; b.lostT += dt;

    // --- percepción
    if (b.scan <= 0) {
      b.scan = 0.18 + Math.random() * 0.06; let best = null, bd = 1e9;
      for (const id in P) {
        if (id === b.id || P[id].dead) continue;
        const q = c.posOf(id); if (!q) continue;
        const d = V3.Distance(pos, q);
        if (d < bd && d < 60 && ph.visible(eye, q.add(new V3(0, 1.3, 0)))) { bd = d; best = id; }
      }
      if (best) {
        if (best !== b.tid) { b.react = rr(D.react[0], D.react[1]); b.seenT = 0; if (b.st !== 'cover') { b.st = 'combat'; b.path = null; } }
        b.tid = best; b.lostT = 0;
      } else if (b.tid && b.lostT > 0.5) {
        const q = c.posOf(b.tid); if (q) b.lastSeen = q.clone();
        b.tid = null; if (b.st === 'combat') { b.st = 'chase'; b.chaseT = 7; b.path = null; }
      }
    }
    let tgt = null, td = 1e9;
    if (b.tid && P[b.tid] && !P[b.tid].dead) { tgt = c.posOf(b.tid); if (tgt) { td = V3.Distance(pos, tgt); b.lastSeen = tgt.clone(); } } else if (b.tid) b.tid = null;
    if (tgt) { b.threat = tgt.clone(); b.seenT += dt; }
    // escudo bajo: buscar cobertura
    if (st.sh < 30 && b.st !== 'cover' && (tgt || b.threat) && this.t - (b.hurtAt || -99) < 3 && (b.coverCd || 0) < this.t) {
      const ci = this.nav.ready ? this.findCover(b, b.threat || tgt) : -1;
      if (ci >= 0 && this.setGoal(b, ci)) { b.st = 'cover'; b.coverT = 7; }
      b.coverCd = this.t + 8;
    }

    let wx = 0, wz = 0, jump = false, faceYaw = null, spd = 1;
    // --- movimiento según el estado
    if (b.st === 'cover') {
      b.coverT -= dt;
      const f = this.follow(b);
      if (f) { wx = f[0]; wz = f[1]; } else if (b.coverT > 2.5) b.coverT = 2.5; // llegó: espera a recuperar escudo
      if (b.coverT <= 0 || st.sh > 65) { b.st = tgt ? 'combat' : 'patrol'; b.path = null; }
    } else if (b.st === 'chase') {
      b.chaseT -= dt;
      const ls = b.lastSeen;
      if (!b.path && ls && this.nav.ready) { const gi = this.nav.nearestIdx(ls.x, ls.y, ls.z); if (!(gi >= 0 && this.setGoal(b, gi))) b.chaseT = 0; }
      const f = this.follow(b);
      if (f) { wx = f[0]; wz = f[1]; }
      else if (ls) { const dx = ls.x - pos.x, dz = ls.z - pos.z, d = Math.hypot(dx, dz); if (d > 2.5) { wx = dx / d; wz = dz / d; } else { b.lookT += dt; faceYaw = b.yaw + Math.sin(this.t * 2) * 2; spd = 0.2; if (b.lookT > 1.6) b.chaseT = 0; } }
      if (b.chaseT <= 0) { b.st = 'patrol'; b.path = null; b.lastSeen = null; b.lookT = 0; }
    } else if (b.st === 'combat' && tgt) {
      const to = tgt.subtract(pos), ty = Math.atan2(to.x, to.z); faceYaw = ty;
      if (b.strafeT < 0) { b.strafe = Math.random() < 0.5 ? -1 : 1; b.strafeT = 0.5 + Math.random() * 1.3; }
      const fx = Math.sin(b.yaw), fz = Math.cos(b.yaw), want = b.w === 'shotgun' ? 7 : b.w === 'pistol' ? 12 : 16;
      const adv = td > want * 1.25 ? 1 : td < want * 0.5 ? -0.7 : 0.1;
      wx = fx * adv + fz * b.strafe * 0.85; wz = fz * adv - fx * b.strafe * 0.85;
      if (b.jumpT < 0) { b.jumpT = 1.4 + Math.random() * 2.6; if (td > 5 && Math.random() < 0.55) jump = true; }
      this.fire(b, dt, tgt, td, eye, W, D, angDiff(ty, b.yaw));
    } else {
      if (b.st !== 'patrol') b.st = 'patrol';
      if (b.think > 0) spd = 0;
      else if (this.nav.ready) {
        if (!b.path || b.goalT <= 0) this.chooseGoal(b);
        const f = this.follow(b);
        if (f) { wx = f[0]; wz = f[1]; spd = 0.9; }
        else if (b.path) { if (b.want) this.pickUp(b); b.path = null; b.want = null; b.think = 0.3 + Math.random() * 0.8; }
      }
    }
    // pickup al pasar cerca de lo que buscaba
    if (b.want && b.st === 'patrol') { const w = b.want; if (Math.hypot(w.x - pos.x, w.z - pos.z) < 1.5 && Math.abs(w.y - pos.y) < 1.4) { this.pickUp(b); b.want = null; b.path = null; } }
    // orientación
    const turn = faceYaw !== null ? D.turn : 4.5;
    if (faceYaw === null && (wx || wz)) faceYaw = Math.atan2(wx, wz);
    if (faceYaw !== null) b.yaw += angDiff(faceYaw, b.yaw) * Math.min(1, dt * turn);
    if (!tgt) b.pitch *= 0.9;
    else b.pitch = -Math.atan2(tgt.y + 1.25 - (pos.y + 1.6), Math.hypot(tgt.x - pos.x, tgt.z - pos.z)) * 0.6;
    // granada
    if (tgt && b.grens > 0 && b.grenCd <= 0 && td > 9 && td < 26 && b.react <= 0) {
      b.grenCd = 1; if (Math.random() < 0.25) { this.grenade(b, tgt, td, eye); b.grenCd = 14 + Math.random() * 8; }
    }
    // mover (sin caerse de puentes en combate)
    const hazard = this.ctx.physics.killY > -10; // mapa con abismo (lava): nunca avanzar ni saltar hacia el vacío
    if (b.st === 'combat' || hazard) [wx, wz] = this.safe(b, wx, wz, hazard ? 1.3 : 0.9);
    if (hazard && jump && b.mv.ground) { const [sx, sz] = this.safe(b, b.mv.vx, b.mv.vz, 3.2); if (!(sx || sz) && (b.mv.vx || b.mv.vz)) jump = false; if (wx || wz) { const [qx, qz] = this.safe(b, wx, wz, 3.2); if (!(qx || qz)) jump = false; } }
    const l = Math.hypot(wx, wz); if (l > 1) { wx /= l; wz /= l; }
    ph.step(b.mv, wx * spd, wz * spd, jump, dt, 1);
    // atascos: comparar con la posición de hace 0.6 s
    b.refT += dt;
    if (b.refT > 0.6) {
      const moved = Math.hypot(pos.x - b.ref.x, pos.z - b.ref.z), tryMove = (wx || wz) && spd > 0.3;
      b.travelled += moved;
      if (tryMove && moved < 0.7) {
        b.stuck++;
        if (b.stuck === 1 || b.stuck === 3) { if (b.mv.ground) { b.mv.vy = 7.4; b.mv.ground = false; } }
        else if (b.stuck >= 2 && b.st !== 'combat') { b.path = null; b.goalT = 0; if (b.stuck >= 4) { b.stuck = 0; } }
        else if (b.stuck >= 3) { b.strafe *= -1; b.strafeT = 1; }
      } else b.stuck = Math.max(0, b.stuck - 1);
      b.ref.copyFrom(pos); b.refT = 0;
    }
  }

  pickUp(b) {
    const w = b.want; if (!w) return;
    this.ctx.grant(b.id, { kind: w.kind, id: w.id }, { k: b.w, a: b.ammo, r: 0 });
  }
  grenade(b, tgt, td, eye) {
    b.grens--;
    const dx = tgt.x - eye.x, dz = tgt.z - eye.z, d = Math.hypot(dx, dz) + (Math.random() - 0.5) * 3, V = 17;
    const th = 0.5 * Math.asin(Math.min(0.98, d * 19 / (V * V))), hx = dx / (d || 1), hz = dz / (d || 1);
    const v = new V3(hx * Math.cos(th) * V, Math.sin(th) * V + 1, hz * Math.cos(th) * V);
    this.ctx.grenade(b.id, eye.add(new V3(hx * 0.6, 0, hz * 0.6)), v);
  }
  fire(b, dt, tgt, td, eye, W, D, dy) {
    const c = this.ctx, pos = b.mv.c.position;
    const inRange = td < W.range * 0.8 && (b.w !== 'shotgun' || td < 18);
    if (b.react > 0 || b.reloadT > 0 || b.fireCd > 0 || Math.abs(dy) > 0.22 || !inRange) return;
    if (b.ammo <= 0) { b.ammo = W.mag; b.reloadT = Math.min(2.2, W.reload); b.fireCd = b.reloadT; return; }
    b.ammo--; b.fireCd = (W.type === 'burst' ? 0.09 : Math.max(W.rate, 0.12)) + (Math.random() < 0.12 ? 0.6 : 0) + (W.type === 'semi' ? 0.15 + Math.random() * 0.15 : 0) + (W.type === 'charge' ? 0.6 : 0);
    const hits = {}, base = tgt.add(new V3(0, 1.25, 0)).subtract(eye).normalize(), pel = W.pellets, ends = [];
    const sp = (0.03 + td * 0.0016 + W.spread * 0.6) * D.acc;
    for (let i = 0; i < pel; i++) {
      const d = jitter(base, sp), r = c.ray(b.id, eye, d, W.range);
      ends.push(r.end); c.fx.tracer(eye.add(d.scale(0.7)).add(new V3(0, -0.25, 0)), r.end, W.col);
      if (r.vid !== null) { const h = hits[r.vid] || (hits[r.vid] = { d: 0, h: 0 }); h.d += W.dmg * D.dmg * (r.head ? W.head : 1); h.h |= r.head; }
    }
    for (const v in hits) c.damage(v, hits[v].d, b.id, hits[v].h, W.name, [pos.x, pos.z], b.w);
    c.audio.play('shot', c.volAt(eye) * 0.8, W.snd); c.onBotFire && c.onBotFire(b.id, b.w, eye, ends);
  }
}
