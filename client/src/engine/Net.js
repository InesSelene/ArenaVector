// Transporte P2P con PeerJS: estrella (el anfitrión retransmite). Mensajes JSON.
import { Peer } from 'peerjs';

const ICE = { iceServers: [{ urls: 'stun:stun.l.google.com:19302' }, { urls: 'stun:stun1.l.google.com:19302' }] };
const ALPHA = 'ABCDEFGHJKLMNPQRSTUVWXYZ';
export const makeCode = () => Array.from({ length: 5 }, () => ALPHA[Math.floor(Math.random() * ALPHA.length)]).join('');

export class Net {
  /** signal: {host,port,secure,path} para PeerServer propio; null/undefined = nube de PeerJS */
  constructor({ prefix = 'av3-' } = {}) {
    this.prefix = prefix;
    this.peer = null; this.conns = {}; this.hostConn = null;
    this.role = null; this.code = '';
    this.handlers = {};
  }
  on(ev, fn) { this.handlers[ev] = fn; return this; }
  _emit(ev, ...a) { this.handlers[ev] && this.handlers[ev](...a); }
  opts(signal) {
    const o = { debug: 0, config: ICE };
    if (signal) Object.assign(o, { host: signal.host, port: signal.port, secure: !!signal.secure, path: signal.path || '/peerjs' });
    return o;
  }
  get peerId() { return this.prefix + this.code; }
  static available() { return typeof RTCPeerConnection !== 'undefined'; }

  /** Anfitrión: abre un peer con id prefijo+código. */
  host(code, signal) {
    this.role = 'host'; this.code = code;
    return new Promise((resolve, reject) => {
      let peer;
      try { peer = new Peer(this.prefix + code, this.opts(signal)); } catch (e) { return reject(e); }
      this.peer = peer;
      peer.on('open', () => resolve(this.prefix + code));
      peer.on('error', (e) => { this._emit('error', e); reject(e); });
      peer.on('connection', (c) => {
        c.on('data', (d) => this._emit('data', c, d));
        c.on('close', () => this._emit('close', c));
        c.on('error', () => this._emit('close', c));
      });
    });
  }
  /** Cliente: se conecta al anfitrión por código. */
  join(code, signal, timeout = 9000) {
    this.role = 'client'; this.code = String(code).replace(this.prefix, '');
    return new Promise((resolve, reject) => {
      let peer;
      try { peer = new Peer(this.opts(signal)); } catch (e) { return reject(e); }
      this.peer = peer;
      const fail = (e) => { clearTimeout(tm); reject(e); };
      const tm = setTimeout(() => fail(new Error('Tiempo de espera agotado')), timeout);
      peer.on('error', (e) => { this._emit('error', e); fail(e); });
      peer.on('open', () => {
        const c = peer.connect(code.startsWith(this.prefix) ? code : this.prefix + code, { serialization: 'json', reliable: true });
        this.hostConn = c;
        c.on('open', () => { clearTimeout(tm); resolve(c); });
        c.on('data', (d) => this._emit('data', c, d));
        c.on('close', () => this._emit('close', c));
        c.on('error', fail);
      });
    });
  }
  send(m) { if (this.hostConn && this.hostConn.open) this.hostConn.send(m); }
  broadcast(m, except) {
    if (this.role !== 'host') return;
    for (const id in this.conns) { const c = this.conns[id]; if (id !== except && c.open) c.send(m); }
  }
  sendTo(id, m) { const c = this.conns[id]; if (c && c.open) c.send(m); }
  close() {
    try { this.peer && this.peer.destroy(); } catch (e) { /* nada */ }
    this.peer = null; this.conns = {}; this.hostConn = null; this.role = null;
  }
}
