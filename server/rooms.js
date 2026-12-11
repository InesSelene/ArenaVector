// Salas en memoria. Caducan si el anfitrión deja de mandar latido.
import { randomBytes } from 'node:crypto';

export const MAX_ROOMS = 50;
export const TTL_MS = 15000;
const LETTERS = 'ABCDEFGHJKLMNPQRSTUVWXYZ';

const clean = (s, n) => String(s ?? '').replace(/[\u0000-\u001f<>]/g, '').trim().slice(0, n);
const clampInt = (v, lo, hi, d) => {
  v = Math.round(Number(v));
  return Number.isFinite(v) ? Math.min(hi, Math.max(lo, v)) : d;
};

export class Rooms {
  constructor({ now = () => Date.now(), ttl = TTL_MS, max = MAX_ROOMS } = {}) {
    this.map = new Map();
    this.now = now;
    this.ttl = ttl;
    this.max = max;
  }

  makeCode() {
    for (let k = 0; k < 200; k++) {
      let c = '';
      const b = randomBytes(5);
      for (let i = 0; i < 5; i++) c += LETTERS[b[i] % LETTERS.length];
      if (![...this.map.values()].some((r) => r.code === c)) return c;
    }
    throw new Error('sin códigos libres');
  }

  sweep() {
    const t = this.now();
    for (const [id, r] of this.map) if (t - r.lastBeat > this.ttl) this.map.delete(id);
  }

  pub(r) {
    return { id: r.id, code: r.code, name: r.name, hostPeerId: r.hostPeerId, map: r.map, mode: r.mode, max: r.max, kills: r.kills, players: r.players, createdAt: r.createdAt };
  }

  list() {
    this.sweep();
    return [...this.map.values()].sort((a, b) => b.createdAt - a.createdAt).map((r) => this.pub(r));
  }

  create(body = {}) {
    this.sweep();
    if (this.map.size >= this.max) return { error: 'Hay demasiadas salas activas', status: 429 };
    const name = clean(body.name, 24) || 'Sala sin nombre';
    const hostPeerId = clean(body.hostPeerId, 64);
    if (!hostPeerId || !/^[\w-]+$/.test(hostPeerId)) return { error: 'hostPeerId no válido', status: 400 };
    const t = this.now();
    const r = {
      id: randomBytes(6).toString('hex'),
      code: clean(body.code, 5).toUpperCase().match(/^[A-Z]{5}$/) && ![...this.map.values()].some((x) => x.code === clean(body.code, 5).toUpperCase()) ? clean(body.code, 5).toUpperCase() : this.makeCode(),
      name,
      hostPeerId,
      map: clean(body.map, 24) || 'Estación Kepler',
      mode: clean(body.mode, 24) || 'Combate libre',
      max: clampInt(body.max, 2, 8, 8),
      kills: clampInt(body.kills, 5, 50, 15),
      players: 1,
      createdAt: t,
      lastBeat: t,
    };
    this.map.set(r.id, r);
    return { room: this.pub(r) };
  }

  beat(id, body = {}) {
    this.sweep();
    const r = this.map.get(id);
    if (!r) return null;
    r.lastBeat = this.now();
    if (body.players !== undefined) r.players = clampInt(body.players, 1, r.max, r.players);
    return this.pub(r);
  }

  remove(id) {
    return this.map.delete(id);
  }

  byCode(code) {
    this.sweep();
    const c = String(code || '').toUpperCase();
    for (const r of this.map.values()) if (r.code === c) return this.pub(r);
    return null;
  }
}
