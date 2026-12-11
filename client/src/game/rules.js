// Reglas de partida (autoridad en práctica y en el anfitrión): daño, escudo/vida, regeneración, bajas, fin de ronda.
export const SHIELD = 100, HEALTH = 100, MELEE = 50;
export const RESPAWN_MS = 3500;

export class Rules {
  constructor(P, { killLimit = 15, timeLimit = 600 } = {}) {
    this.P = P; this.killLimit = killLimit; this.timeLimit = timeLimit;
    this.timeLeft = timeLimit; this.matchEnd = 0; this.now = () => performance.now();
    this.onKill = null; this.onEnd = null; this.onHurt = null; this.onRespawn = null; this.onReset = null;
  }
  damage(vid, amt, kid, head, wn, from, wk) {
    const v = this.P[vid];
    if (!v || v.dead || this.matchEnd || !(amt > 0)) return;
    if (kid === vid) amt *= 0.5;
    v.regenAt = this.now() + 4000;
    let a = amt;
    if (v.sh > 0) { const s = Math.min(v.sh, a); v.sh -= s; a -= s; }
    v.hp -= a;
    this.onHurt && this.onHurt(vid, from, amt);
    if (v.hp <= 0) {
      v.hp = 0; v.dead = true; v.d++; v.respawnAt = this.now() + RESPAWN_MS;
      if (this.P[kid] && kid !== vid) this.P[kid].k++;
      this.onKill && this.onKill({ t: 'kill', k: kid, v: vid, h: head ? 1 : 0, w: wn || '', wk: wk || '' });
      if (this.P[kid] && this.P[kid].k >= this.killLimit) this.finish(this.P[kid].name);
    }
  }
  finish(winner) {
    if (this.matchEnd) return;
    this.matchEnd = this.now() + 8000;
    this.onEnd && this.onEnd({ t: 'end', w: winner });
  }
  tick(dt) {
    const t = this.now();
    for (const id in this.P) {
      const p = this.P[id];
      if (p.dead) { if (t > p.respawnAt && !this.matchEnd) this.onRespawn && this.onRespawn(id); continue; }
      if (t > p.regenAt) { if (p.sh < SHIELD) p.sh = Math.min(SHIELD, p.sh + 40 * dt); else if (p.hp < HEALTH) p.hp = Math.min(HEALTH, p.hp + 12 * dt); }
    }
    if (!this.matchEnd) {
      this.timeLeft -= dt;
      if (this.timeLeft <= 0) {
        const list = Object.values(this.P).sort((a, b) => b.k - a.k);
        this.finish(list.length ? list[0].name : '—');
      }
    } else if (t > this.matchEnd) {
      this.matchEnd = 0; this.timeLeft = this.timeLimit;
      for (const id in this.P) Object.assign(this.P[id], { k: 0, d: 0, dead: true, respawnAt: 0 });
      this.onReset && this.onReset();
    }
  }
}
