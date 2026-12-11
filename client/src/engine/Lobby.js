// Cliente REST del servidor Node (salas).
export class Lobby {
  constructor(base) { this.setBase(base); }
  setBase(base) {
    base = String(base || '').trim();
    if (base && !/^https?:\/\//i.test(base)) base = 'http://' + base;
    this.base = base.replace(/\/+$/, '');
  }
  parts() {
    try {
      const u = new URL(this.base || location.origin);
      return { host: u.hostname, port: Number(u.port) || (u.protocol === 'https:' ? 443 : 80), secure: u.protocol === 'https:' };
    } catch (e) { return null; }
  }
  async req(path, method = 'GET', body, timeout = 4000) {
    const ctl = new AbortController(), t = setTimeout(() => ctl.abort(), timeout);
    const t0 = performance.now();
    try {
      const r = await fetch(this.base + path, { method, signal: ctl.signal, headers: body ? { 'content-type': 'application/json' } : undefined, body: body ? JSON.stringify(body) : undefined });
      const j = await r.json().catch(() => ({}));
      if (!r.ok) throw new Error(j.error || 'Error ' + r.status);
      j.ping = Math.round(performance.now() - t0);
      return j;
    } catch (e) {
      throw new Error(e.name === 'AbortError' ? 'Sin respuesta del servidor' : e.message === 'Failed to fetch' ? 'No se pudo conectar' : e.message);
    } finally { clearTimeout(t); }
  }
  health() { return this.req('/api/health'); }
  list() { return this.req('/api/rooms').then((j) => ({ rooms: j.rooms || [], ping: j.ping })); }
  byCode(code) { return this.req('/api/rooms/code/' + encodeURIComponent(code)).then((j) => j.room); }
  create(room) { return this.req('/api/rooms', 'POST', room).then((j) => j.room); }
  beat(id, players) { return this.req('/api/rooms/' + id + '/beat', 'POST', { players }); }
  remove(id) { return this.req('/api/rooms/' + id, 'DELETE').catch(() => null); }
  /** Cierre al salir de la página (puede no completarse una petición normal). */
  removeBeacon(id) { try { navigator.sendBeacon && fetch(this.base + '/api/rooms/' + id, { method: 'DELETE', keepalive: true }); } catch (e) { /* nada */ } }
}
