// IA de práctica: bots que patrullan, apuntan y disparan con armas variadas.
import { B } from '../engine/babylon.js';
import { WEAPONS } from './weapons.js';
import { jitter, rndPick } from './util.js';

const V3 = B.Vector3;
export const BOTNAMES = ['Kestrel', 'Orión', 'Vega', 'Talos', 'Nova', 'Rook'];
const BOT_WEAPONS = ['rifle', 'smg', 'carbine', 'pistol', 'shotgun'];

export class Bots {
  constructor(ctx) { this.ctx = ctx; this.list = []; }
  add(id, spawn) {
    const w = rndPick(BOT_WEAPONS);
    const b = { id, w, mv: this.ctx.physics.makeMover(spawn), yaw: 0, pitch: 0, wp: null, fireCd: 1, ammo: WEAPONS[w].mag, strafe: 1, strafeT: 0, think: 0, stuck: 0, scan: 0, tid: null, reloadT: 0, burst: 0 };
    this.list.push(b); return b;
  }
  get(id) { return this.list.find((b) => b.id === id); }
  tick(dt) { for (const b of this.list) this.one(b, dt); }
  one(b, dt) {
    const c = this.ctx, P = c.P, ph = c.physics, st = P[b.id];
    if (!st || st.dead || c.ended()) { b.mv.vx *= 0.8; b.mv.vz *= 0.8; return; }
    const pos = b.mv.c.position, eye = pos.add(new V3(0, 1.6, 0)), W = WEAPONS[b.w];
    b.think -= dt; b.scan -= dt;
    if (b.scan <= 0) {
      b.scan = 0.2; b.tid = null; let bd = 1e9;
      for (const id in P) {
        if (id === b.id || P[id].dead) continue;
        const q = c.posOf(id); if (!q) continue;
        const d = V3.Distance(pos, q);
        if (d < bd && d < 55 && ph.visible(eye, q.add(new V3(0, 1.3, 0)))) { bd = d; b.tid = id; }
      }
    }
    let tgt = null, td = 1e9;
    if (b.tid && P[b.tid] && !P[b.tid].dead) { tgt = c.posOf(b.tid); if (tgt) td = V3.Distance(pos, tgt); }
    let wx = 0, wz = 0;
    if (tgt) {
      const to = tgt.subtract(pos), ty = Math.atan2(to.x, to.z), dy = Math.atan2(Math.sin(ty - b.yaw), Math.cos(ty - b.yaw));
      b.yaw += dy * Math.min(1, dt * 5);
      b.pitch = -Math.atan2(to.y, Math.hypot(to.x, to.z)) * 0.6;
      b.strafeT -= dt; if (b.strafeT < 0) { b.strafe = Math.random() < 0.5 ? -1 : 1; b.strafeT = 0.6 + Math.random() * 1.4; }
      const fx = Math.sin(b.yaw), fz = Math.cos(b.yaw), want = b.w === 'shotgun' ? 8 : 16, adv = td > want ? 1 : td < want * 0.5 ? -0.6 : 0;
      wx = fx * adv + fz * b.strafe * 0.8; wz = fz * adv - fx * b.strafe * 0.8;
      b.fireCd -= dt; b.reloadT -= dt;
      const inRange = td < W.range * 0.8 && (b.w !== 'shotgun' || td < 18);
      if (b.reloadT <= 0 && b.fireCd <= 0 && Math.abs(dy) < 0.25 && inRange) {
        if (b.ammo <= 0) { b.ammo = W.mag; b.reloadT = 1.6; b.fireCd = 1.6; }
        else {
          b.ammo--; b.fireCd = (W.type === 'burst' ? 0.09 : Math.max(W.rate, 0.12)) + (Math.random() < 0.1 ? 0.7 : 0) + (W.type === 'semi' ? 0.15 : 0);
          const hits = {}, base = tgt.add(new V3(0, 1.25, 0)).subtract(eye).normalize(), pel = W.pellets;
          let last = eye;
          for (let i = 0; i < pel; i++) {
            const d = jitter(base, 0.03 + td * 0.0016 + W.spread * 0.6), r = c.ray(b.id, eye, d, W.range);
            last = r.end; c.fx.tracer(eye.add(d.scale(0.7)).add(new V3(0, -0.25, 0)), r.end, W.col);
            if (r.vid !== null) { const h = hits[r.vid] || (hits[r.vid] = { d: 0, h: 0 }); h.d += W.dmg * 0.72 * (r.head ? W.head : 1); h.h |= r.head; }
          }
          for (const v in hits) c.damage(v, hits[v].d, b.id, hits[v].h, W.name, [pos.x, pos.z], b.w);
          c.audio.play('shot', c.volAt(eye) * 0.8, W.snd); c.onBotFire && c.onBotFire(b.id);
        }
      }
    } else {
      if (!b.wp || b.think < 0 || Math.hypot(b.wp[0] - pos.x, b.wp[1] - pos.z) < 2.5) { b.wp = rndPick(c.waypoints); b.think = 6 + Math.random() * 4; }
      const ty = Math.atan2(b.wp[0] - pos.x, b.wp[1] - pos.z), dy = Math.atan2(Math.sin(ty - b.yaw), Math.cos(ty - b.yaw));
      b.yaw += dy * Math.min(1, dt * 4); wx = Math.sin(b.yaw) * 0.8; wz = Math.cos(b.yaw) * 0.8; b.pitch *= 0.9;
    }
    const before = pos.clone();
    ph.step(b.mv, wx, wz, false, dt);
    b.stuck = V3.Distance(before, pos) < dt * 1.2 && (wx || wz) ? b.stuck + dt : 0;
    if (b.stuck > 0.5) { b.wp = rndPick(c.waypoints); b.stuck = 0; if (b.mv.ground) { b.mv.vy = 7.4; b.mv.ground = false; } }
  }
}
