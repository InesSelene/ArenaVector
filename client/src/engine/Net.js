// Red con transportes intercambiables y la misma interfaz (estrella: el anfitrión retransmite, mensajes JSON):
//   LanTransport  (por defecto en el APK)  plugin nativo "Lan": TCP 27961 + baliza UDP 27962, sin servidor
//   PeerTransport (internet, código)       PeerJS en la nube
//   WsTransport   (opcional, escritorio)   PeerServer del servidor Node propio (npm start) + sala REST
// Un transporte crea objetos "conexión": { open, send(m), close(), pid? } y avisa con onData(conn, d) / onClose(conn).
import { Peer } from 'peerjs';
import { registerPlugin, Capacitor } from '@capacitor/core';

const ICE = { iceServers: [{ urls: 'stun:stun.l.google.com:19302' }, { urls: 'stun:stun1.l.google.com:19302' }] };
const ALPHA = 'ABCDEFGHJKLMNPQRSTUVWXYZ';
export const makeCode = () => Array.from({ length: 5 }, () => ALPHA[Math.floor(Math.random() * ALPHA.length)]).join('');
export const LAN_PORT = 27961;

let nativeLan = null;
/** Plugin LAN: el nativo (Capacitor) o uno de pruebas inyectado en window.AV_LAN_PLUGIN. */
export function lanPlugin() {
  if (typeof window !== 'undefined' && window.AV_LAN_PLUGIN) return window.AV_LAN_PLUGIN;
  if (!Capacitor.isNativePlatform()) return null;
  return nativeLan || (nativeLan = registerPlugin('Lan'));
}

/* ---------------- LAN (plugin nativo) ---------------- */
export class LanTransport {
  static kind = 'lan';
  static available() { return !!lanPlugin(); }
  constructor(cb) { this.cb = cb; this.P = lanPlugin(); this.handles = []; this.peers = {}; this.hostConn = null; this.role = null; }
  async _on(ev, fn) { this.handles.push(await this.P.addListener(ev, fn)); }
  _conn(id) {
    const P = this.P, c = { open: true, lanId: id, send: (m) => P.send({ data: m, to: id }).catch(() => {}), close: () => { P.kick({ id }).catch(() => {}); } };
    return c;
  }
  /** opts: {name, max}. Devuelve {ip, port, ips}. */
  async host({ name, max }) {
    this.role = 'host';
    await this._on('peerJoin', ({ id }) => { this.peers[id] = this._conn(id); });
    await this._on('peerLeave', ({ id }) => { const c = this.peers[id]; if (!c) return; c.open = false; delete this.peers[id]; this.cb.onClose(c); });
    await this._on('message', ({ from, data }) => { const c = this.peers[from] || (this.peers[from] = this._conn(from)); this.cb.onData(c, data); });
    const info = await this.P.startHost({ name, max }); // los oyentes van antes para no perder a nadie que entre enseguida
    return { ip: info.ip, ips: info.ips || [], port: info.port, code: info.ip };
  }
  /** target: IP o "IP:puerto". */
  async join(target) {
    this.role = 'client';
    const m = /^\s*([^:\s]+)(?::(\d+))?\s*$/.exec(String(target));
    if (!m) throw new Error('Dirección no válida');
    const hc = this.hostConn = { open: false, send: (d) => this.P.send({ data: d }).catch(() => {}), close: () => this.P.disconnect().catch(() => {}) };
    await this._on('message', ({ data }) => this.cb.onData(hc, data));
    await this._on('status', (s) => { if (s && s.state === 'disconnected' && hc.open) { hc.open = false; this.cb.onClose(hc); } });
    await this.P.connect({ host: m[1], port: m[2] ? +m[2] : LAN_PORT });
    hc.open = true;
    return hc;
  }
  /** Envío a varios (una sola llamada al puente). */
  sendMany(conns, m) { if (conns.length) this.P.send({ data: m, to: conns.map((c) => c.lanId) }).catch(() => {}); }
  async close() {
    for (const h of this.handles) { try { await h.remove(); } catch (e) { /* nada */ } }
    this.handles = []; this.peers = {};
    try { this.role === 'host' ? await this.P.stopHost() : await this.P.disconnect(); } catch (e) { /* nada */ }
    this.hostConn = null;
  }
}

/** Busca partidas en el Wi-Fi. cb(room{ip,name,players,max,port}). Devuelve una función para parar. */
export async function lanDiscover(cb) {
  const P = lanPlugin(); if (!P) throw new Error('La búsqueda por Wi-Fi solo funciona en la aplicación de Android.');
  const h = await P.addListener('room', cb);
  try { await P.startDiscovery(); } catch (e) { await h.remove(); throw e; }
  return async () => { try { await h.remove(); } catch (e) { /* nada */ } try { await P.stopDiscovery(); } catch (e) { /* nada */ } };
}

/* ---------------- PeerJS (internet) ---------------- */
export class PeerTransport {
  static kind = 'peer';
  static available() { return typeof RTCPeerConnection !== 'undefined'; }
  constructor(cb, { prefix = 'av3-', signal = null } = {}) { this.cb = cb; this.prefix = prefix; this.signal = signal; this.peer = null; this.hostConn = null; }
  opts() {
    const o = { debug: 0, config: ICE }, s = this.signal;
    if (s) Object.assign(o, { host: s.host, port: s.port, secure: !!s.secure, path: s.path || '/peerjs' });
    return o;
  }
  /** opts: {code}. Devuelve {code}. */
  host({ code = makeCode() } = {}) {
    return new Promise((resolve, reject) => {
      let peer;
      try { peer = new Peer(this.prefix + code, this.opts()); } catch (e) { return reject(e); }
      this.peer = peer;
      peer.on('open', () => resolve({ code, peerId: this.prefix + code }));
      peer.on('error', (e) => reject(e));
      peer.on('connection', (c) => {
        c.on('data', (d) => this.cb.onData(c, d));
        c.on('close', () => this.cb.onClose(c));
        c.on('error', () => this.cb.onClose(c));
      });
    });
  }
  join(code, { timeout = 9000 } = {}) {
    return new Promise((resolve, reject) => {
      let peer;
      try { peer = new Peer(this.opts()); } catch (e) { return reject(e); }
      this.peer = peer;
      const fail = (e) => { clearTimeout(tm); reject(e); };
      const tm = setTimeout(() => fail(new Error('Tiempo de espera agotado')), timeout);
      peer.on('error', fail);
      peer.on('open', () => {
        const id = String(code).startsWith(this.prefix) ? code : this.prefix + code;
        const c = peer.connect(id, { serialization: 'json', reliable: true });
        this.hostConn = c;
        c.on('open', () => { clearTimeout(tm); resolve(c); });
        c.on('data', (d) => this.cb.onData(c, d));
        c.on('close', () => this.cb.onClose(c));
        c.on('error', fail);
      });
    });
  }
  close() { try { this.peer && this.peer.destroy(); } catch (e) { /* nada */ } this.peer = null; this.hostConn = null; }
}

/** Servidor Node propio (opcional, escritorio y pruebas): igual que PeerJS pero con PeerServer propio. */
export class WsTransport extends PeerTransport {
  static kind = 'node';
  constructor(cb, { signal, prefix } = {}) { super(cb, { signal, prefix }); }
}

const KINDS = { lan: LanTransport, peer: PeerTransport, node: WsTransport };

/** Fachada que usa el juego. */
export class Net {
  constructor() {
    this.prefix = 'av3-'; this.t = null; this.kind = null;
    this.conns = {}; this.hostConn = null; this.role = null; this.code = ''; this.ip = '';
    this.handlers = {};
  }
  on(ev, fn) { this.handlers[ev] = fn; return this; }
  _emit(ev, ...a) { this.handlers[ev] && this.handlers[ev](...a); }
  static available(kind) { return KINDS[kind] ? KINDS[kind].available() : false; }
  _make(kind, opts) {
    if (!KINDS[kind]) throw new Error('Transporte desconocido: ' + kind);
    this.kind = kind;
    this.t = new KINDS[kind]({ onData: (c, d) => this._emit('data', c, d), onClose: (c) => this._emit('close', c) }, { prefix: this.prefix, ...opts });
    return this.t;
  }
  /** Anfitrión: opts específicos del transporte. Devuelve {code, ip?}. */
  async host(kind, opts = {}) {
    const t = this._make(kind, opts); this.role = 'host';
    const info = await t.host(opts);
    this.code = info.code || ''; this.ip = info.ip || '';
    return info;
  }
  /** Cliente: target = IP (lan) o código (peer/node). */
  async join(kind, target, opts = {}) {
    const t = this._make(kind, opts); this.role = 'client';
    this.hostConn = await t.join(target, opts);
    this.code = kind === 'lan' ? String(target) : String(target).replace(this.prefix, '');
    return this.hostConn;
  }
  send(m) { if (this.hostConn && this.hostConn.open) this.hostConn.send(m); }
  broadcast(m, except) {
    if (this.role !== 'host') return;
    const list = [];
    for (const id in this.conns) { const c = this.conns[id]; if (id !== except && c.open) list.push(c); }
    if (this.t && this.t.sendMany) this.t.sendMany(list, m); else for (const c of list) c.send(m);
  }
  sendTo(id, m) { const c = this.conns[id]; if (c && c.open) c.send(m); }
  close() {
    const t = this.t; this.t = null;
    try { t && t.close(); } catch (e) { /* nada */ }
    this.conns = {}; this.hostConn = null; this.role = null; this.kind = null;
  }
}
