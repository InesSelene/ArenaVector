// Plugin "Lan" simulado para la prueba de humo: reproduce la API y los eventos del plugin nativo
// (startHost/stopHost/startDiscovery/stopDiscovery/connect/disconnect/send/kick + message, peerJoin,
// peerLeave, room, status) y enruta los mensajes entre navegadores a través de Node, con el mismo
// límite de 64 KB y serialización JSON que el plugin real.
const MAX_LINE = 64 * 1024;

export class FakeLanHub {
  constructor() { this.nodes = new Map(); this.hosts = new Map(); this.n = 0; this.log = []; this.timer = setInterval(() => this.beacons(), 400); }
  stop() { clearInterval(this.timer); }
  /** Conecta una página (antes de page.goto). ip: dirección falsa de ese "teléfono". */
  async attach(page, ip) {
    const node = { page, ip, role: null, hostInfo: null, clients: new Map(), peerId: null, hostNode: null, discovering: false, nextId: 1 };
    this.nodes.set(ip, node);
    await page.exposeFunction('__lanCall', (method, json) => this.call(node, method, JSON.parse(json || '{}')));
    await page.evaluateOnNewDocument(() => {
      const L = {};
      window.__lanL = L;
      window.__lanEmit = (ev, d) => { for (const f of L[ev] || []) f(d); };
      const call = async (m, a) => { const r = await window.__lanCall(m, JSON.stringify(a || {})); if (r && r.__err) throw new Error(r.__err); return r; };
      window.AV_LAN_PLUGIN = new Proxy({}, { get: (_, m) => m === 'addListener'
        ? async (ev, f) => { (L[ev] = L[ev] || []).push(f); return { remove: async () => { L[ev] = (L[ev] || []).filter((x) => x !== f); } }; }
        : (a) => call(m, a) });
    });
    return node;
  }
  emit(node, ev, data) { return node.page.evaluate((e, d) => window.__lanEmit(e, d), ev, data).catch(() => {}); }
  beacons() {
    for (const h of this.hosts.values()) {
      const players = 1 + h.clients.size;
      for (const n of this.nodes.values()) if (n.discovering && n !== h) this.emit(n, 'room', { ip: h.ip, name: h.hostInfo.name, players, max: h.hostInfo.max, port: 27961 });
    }
  }
  async call(node, method, a) {
    try {
      this.log.push(`${node.ip}:${method}`);
      switch (method) {
        case 'startHost': if (this.hosts.has(node.ip)) this.hosts.delete(node.ip); node.role = 'host'; node.hostInfo = { name: String(a.name || 'Partida'), max: a.max | 0 }; node.clients = new Map(); this.hosts.set(node.ip, node); return { ip: node.ip, ips: [node.ip, '192.168.43.1'], port: 27961 };
        case 'stopHost': this.closeHost(node); return {};
        case 'startDiscovery': node.discovering = true; return {};
        case 'stopDiscovery': node.discovering = false; return {};
        case 'connect': {
          const h = this.hosts.get(a.host);
          if (!h) throw new Error('Connection refused');
          if (h.clients.size >= Math.min(7, h.hostInfo.max - 1)) { node.hostNode = null; setTimeout(() => { this.emit(node, 'message', { from: 'host', data: { t: 'full' } }); this.emit(node, 'status', { state: 'disconnected', message: 'full' }); }, 20); return {}; }
          const id = 'c' + h.nextId++; h.clients.set(id, node); node.hostNode = h; node.peerId = id; node.role = 'client';
          this.emit(h, 'peerJoin', { id }); return {};
        }
        case 'disconnect': this.leave(node, true); return {};
        case 'kick': { const c = node.clients.get(a.id); if (c) { node.clients.delete(a.id); c.hostNode = null; this.emit(c, 'status', { state: 'disconnected', message: 'kick' }); this.emit(node, 'peerLeave', { id: a.id }); } return {}; }
        case 'send': {
          const raw = JSON.stringify(a.data);
          if (raw.length > MAX_LINE) throw new Error('mensaje demasiado grande');
          const data = JSON.parse(raw);
          if (node.role === 'host' && this.hosts.get(node.ip) === node) {
            const to = a.to === undefined ? [...node.clients.keys()] : Array.isArray(a.to) ? a.to : [a.to];
            for (const id of to) { const c = node.clients.get(id); if (c) this.emit(c, 'message', { from: 'host', data }); }
          } else if (node.hostNode) this.emit(node.hostNode, 'message', { from: node.peerId, data });
          else throw new Error('No hay partida ni conexión');
          return {};
        }
        default: return {};
      }
    } catch (e) { return { __err: e.message }; }
  }
  closeHost(h) {
    if (this.hosts.get(h.ip) !== h) return;
    this.hosts.delete(h.ip);
    for (const c of h.clients.values()) { c.hostNode = null; this.emit(c, 'status', { state: 'disconnected', message: 'anfitrión detenido' }); }
    h.clients.clear();
  }
  leave(node, local) {
    const h = node.hostNode; if (!h) return;
    h.clients.delete(node.peerId); node.hostNode = null;
    this.emit(h, 'peerLeave', { id: node.peerId });
  }
  /** Simula que el teléfono se apaga (cierra la página): equivale a perder el TCP. */
  dropNode(node) { if (node.hostNode) this.leave(node); this.closeHost(node); node.discovering = false; }
}
