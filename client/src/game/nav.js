// Grafo de navegación de un mapa: nodos a mano (suelo, rampas, puentes, plataformas)
// + aristas generadas y VALIDADAS contra la geometría real (rayos): un nodo dentro de un bloque o
// una arista tapada se descartan al construir el grafo. Búsqueda A*.
import { B } from '../engine/babylon.js';
import { levelOnly } from '../engine/Physics.js';

const V3 = B.Vector3;
const RAY = new B.Ray(V3.Zero(), V3.Down(), 1);

/** Nodos [x, y, z] del mapa (a mano, definidos en maps/*.js) + puntos de armas (para ir a recogerlas). y = altura del suelo. */
function baseNodes(def) {
  const N = def.navNodes().map((n) => n.slice());
  def.PICKS.forEach((p) => { if (!N.some((n) => n[0] === p.p[0] && n[1] === p.p[1] && n[2] === p.p[2])) N.push([p.p[0], p.p[1], p.p[2]]); });
  return N;
}

export class NavGraph {
  constructor(physics, def) {
    this.def = def; this.hazard = def.ENV.killY !== undefined; // con abismos, también las aristas planas comprueban el suelo
    this.report = null; this.ph = physics; this.nodes = []; this.adj = []; this.pickNode = {};
    this.ready = false; this._todo = null;
    this.pads = []; // aristas especiales (plataformas de salto): {a,b}
  }
  _ground(x, y, z) { // altura del suelo bajo (x,y) mirando 2.2 m hacia abajo desde y+1
    RAY.origin.set(x, y + 1.0, z); RAY.direction.set(0, -1, 0); RAY.length = 2.4;
    const h = this.ph.scene.pickWithRay(RAY, levelOnly);
    return h && h.hit ? h.pickedPoint.y : null;
  }
  _blocked(x, y, z, dx, dy, dz, len) {
    RAY.origin.set(x, y, z); RAY.direction.set(dx, dy, dz); RAY.length = len;
    const h = this.ph.scene.pickWithRay(RAY, levelOnly);
    return !!(h && h.hit);
  }
  _nodeOk(n) {
    const [x, y, z] = n, g = this._ground(x, y, z);
    if (g === null || Math.abs(g - y) > 0.45) return false;
    { // el punto no debe quedar dentro de un sólido: un rayo desde arriba no puede chocar por encima del suelo del nodo
      RAY.origin.set(x, y + 1.85, z); RAY.direction.set(0, -1, 0); RAY.length = 2.25;
      const t = this.ph.scene.pickWithRay(RAY, levelOnly);
      if (t && t.hit && t.pickedPoint.y > y + 0.45) return false;
    }
    if (this._blocked(x, y + 0.2, z, 0, 1, 0, 1.7)) return false;
    if (this._inRamp(x, y + 0.5, z)) return false;
    for (const [dx, dz] of [[1, 0], [-1, 0], [0, 1], [0, -1]]) { if (this._blocked(x, y + 0.5, z, dx, 0, dz, 0.5)) return false; }
    return true;
  }
  /** Dentro del hueco de una rampa maciza (sus caras laterales a ambos lados en un mismo eje). */
  _inRamp(x, y, z) {
    const hit = (dx, dz) => { RAY.origin.set(x, y, z); RAY.direction.set(dx, 0, dz); RAY.length = 14; const h = this.ph.scene.pickWithRay(RAY, levelOnly); return !!(h && h.hit && h.pickedMesh.name === 'rampbody'); };
    return (hit(1, 0) && hit(-1, 0)) || (hit(0, 1) && hit(0, -1));
  }
  _edgeOk(a, b) {
    const dx = b[0] - a[0], dz = b[2] - a[2], dy = b[1] - a[1], L = Math.hypot(dx, dz);
    if (L < 0.5) return false;
    const ux = dx / L, uz = dz / L, px = -uz * 0.38, pz = ux * 0.38;
    const slope = dy / L, flat = a[1] === 0 && b[1] === 0;
    if (Math.abs(slope) > 0.55) return false;
    // obstáculos a la altura de la rodilla y del pecho, con ancho de cuerpo
    const L3 = Math.hypot(L, dy), sx = dx / L3, sy = dy / L3, sz = dz / L3; // los rayos siguen la pendiente
    for (const h of [0.5, 1.4]) for (const o of [-1, 0, 1]) {
      if (this._blocked(a[0] + px * o, a[1] + h, a[2] + pz * o, sx, sy, sz, L3)) return false;
    }
    if (flat && !this.hazard) return true;
    // suelo continuo y a la altura esperada (rampas, puentes)
    for (let d = 1; d < L; d += flat ? 1.5 : 1.0) {
      const t = d / L, y = a[1] + dy * t, g = this._ground(a[0] + dx * t, y, a[2] + dz * t);
      if (g === null || Math.abs(g - y) > 0.5) return false;
    }
    return true;
  }
  /** Prepara la construcción incremental; llama a build(budget) en cada fotograma hasta ready. */
  begin() {
    const raw = baseNodes(this.def), keep = [];
    this._cand = raw; this._i = 0; this._phase = 0; this.nodes = []; this.adj = []; this.edges = 0; this._pairs = null;
    this.ready = false; this.droppedNodes = 0; this.keep = keep;
    this.def.PICKS.forEach((p, i) => { this.pickNode[i] = null; });
  }
  build(budget = 60) {
    if (this.ready) return true;
    if (this._phase === 0) { // validar nodos
      while (budget-- > 0 && this._i < this._cand.length) {
        const n = this._cand[this._i];
        if (this._nodeOk(n)) this.nodes.push(n); else this.droppedNodes++;
        this._i++;
      }
      if (this._i < this._cand.length) return false;
      this.adj = this.nodes.map(() => []);
      // índices de armas
      this.def.PICKS.forEach((p, i) => {
        const j = this.nodes.findIndex((n) => n[0] === p.p[0] && n[1] === p.p[1] && n[2] === p.p[2]);
        this.pickNode[i] = j >= 0 ? j : null;
      });
      this._pairs = []; const N = this.nodes;
      for (let a = 0; a < N.length; a++) for (let b = a + 1; b < N.length; b++) {
        const d = Math.hypot(N[a][0] - N[b][0], N[a][2] - N[b][2]);
        if (d <= 13.5 && Math.abs(N[a][1] - N[b][1]) <= 4) this._pairs.push([a, b, d]);
      }
      this._pairs.sort((p, q) => p[2] - q[2]); this._i = 0; this._phase = 1;
      return false;
    }
    if (this._phase === 1) { // validar aristas (una por unidad de presupuesto / 3)
      let n = Math.max(1, Math.floor(budget / 3));
      while (n-- > 0 && this._i < this._pairs.length) {
        const [a, b, d] = this._pairs[this._i++];
        // evitar aristas redundantes: si ya hay camino de 2 saltos casi igual de corto, omitir las largas
        if (d > 7 && this._shortcutExists(a, b, d)) continue;
        if (this._edgeOk(this.nodes[a], this.nodes[b])) { this.adj[a].push(b); this.adj[b].push(a); this.edges++; }
      }
      if (this._i < this._pairs.length) return false;
      this._addSpecial(); this._diagnose(); this._phase = 2; this.ready = true; return true;
    }
    return true;
  }
  _shortcutExists(a, b, d) {
    for (const m of this.adj[a]) if (this.adj[m].includes(b) || (m !== b && this._dist(m, b) + this._dist(a, m) < d * 1.2 && this.adj[m].some((q) => this.adj[q].includes(b)))) return true;
    return false;
  }
  _dist(a, b) { const A = this.nodes[a], Bn = this.nodes[b]; return Math.hypot(A[0] - Bn[0], A[1] - Bn[1], A[2] - Bn[2]); }
  nearestIdx(x, y, z, maxD = 1e9) {
    let best = -1, bd = maxD;
    for (let i = 0; i < this.nodes.length; i++) { if (this.off && this.off.has(i)) continue; const n = this.nodes[i], d = Math.hypot(n[0] - x, n[2] - z) + Math.abs(n[1] - y) * 2.5; if (d < bd) { bd = d; best = i; } }
    return best;
  }
  _addSpecial() {
    // plataformas de salto -> destino (un solo sentido)
    for (const p of this.def.PADS) {
      if (p.to) { // destino declarado por el mapa
        const pad = this.nearestIdx(p.p[0], 0, p.p[2], 3), top = this.nearestIdx(p.to[0], p.to[1], p.to[2], 3);
        if (pad >= 0 && top >= 0) { this.adj[pad].push(top); this.pads.push([pad, top]); }
        continue;
      }
      // torre de Kepler: cima y bajada por el lado abierto
      const top = this.nearestIdx(p.p[0], 5.5, p.v[2] < 0 ? p.p[2] - 6.4 : p.p[2] + 6.4, 4), pad = this.nearestIdx(p.p[0], 0, p.p[2], 3);
      if (top < 0 || pad < 0 || this.nodes[top][1] < 5) continue;
      this.adj[pad].push(top); this.pads.push([pad, top]);
      // bajar de la torre por el lado abierto, hacia el suelo
      const ex = this.nodes[top][0], ez = this.nodes[top][2] + (p.v[2] < 0 ? 4.8 : -4.8);
      const gnd = this.nearestIdx(ex, 0, ez, 6);
      if (gnd >= 0 && gnd !== pad && this.nodes[gnd][1] === 0) this.adj[top].push(gnd);
    }
    // saltos al vacío (bajar de una plataforma a otra más baja): [[x,y,z],[x,y,z]] en un solo sentido
    for (const [a, b] of this.def.LINKS || []) {
      const i = this.nearestIdx(a[0], a[1], a[2], 2.5), j = this.nearestIdx(b[0], b[1], b[2], 2.5);
      if (i >= 0 && j >= 0 && i !== j && !this.adj[i].includes(j)) this.adj[i].push(j);
    }
  }
  /** Componentes conexas (aristas sin dirección): avisa en consola de nodos aislados. */
  _diagnose() {
    const n = this.nodes.length, und = this.nodes.map(() => new Set());
    this.adj.forEach((l, a) => l.forEach((b) => { und[a].add(b); und[b].add(a); }));
    const comp = new Array(n).fill(-1), sizes = [];
    for (let s = 0; s < n; s++) {
      if (comp[s] >= 0) continue;
      const q = [s]; comp[s] = sizes.length; let c = 0;
      while (q.length) { const x = q.pop(); c++; for (const y of und[x]) if (comp[y] < 0) { comp[y] = comp[s]; q.push(y); } }
      sizes.push(c);
    }
    const main = sizes.indexOf(Math.max(0, ...sizes));
    const isolated = this.nodes.filter((_, i) => comp[i] !== main).map((p) => p.map((v) => +v.toFixed(1)));
    this.off = new Set(); this.nodes.forEach((_, i) => { if (comp[i] !== main) this.off.add(i); }); // los aislados no se usan como destino
    this.report = { map: this.def.id, nodes: n, edges: this.edges, dropped: this.droppedNodes, comps: sizes.length, sizes, isolated };
    if (isolated.length) console.warn(`[nav] ${this.def.id}: ${sizes.length} componentes, ${isolated.length} nodos aislados`, JSON.stringify(isolated));
  }
  /** A*: devuelve lista de índices de nodo desde `a` hasta `b` (incluidos) o null. */
  path(a, b) {
    if (a < 0 || b < 0) return null; if (a === b) return [a];
    const N = this.nodes, g = new Map([[a, 0]]), from = new Map(), open = [a], closed = new Set();
    const hh = (i) => this._dist(i, b);
    const f = new Map([[a, hh(a)]]);
    while (open.length) {
      let bi = 0; for (let i = 1; i < open.length; i++) if (f.get(open[i]) < f.get(open[bi])) bi = i;
      const cur = open.splice(bi, 1)[0];
      if (cur === b) { const out = [cur]; let c = cur; while (from.has(c)) { c = from.get(c); out.push(c); } return out.reverse(); }
      closed.add(cur);
      for (const nb of this.adj[cur]) {
        if (closed.has(nb)) continue;
        const ng = g.get(cur) + this._dist(cur, nb) + (N[nb][1] - N[cur][1] > 0 ? 0.5 : 0);
        if (!g.has(nb) || ng < g.get(nb)) { g.set(nb, ng); from.set(nb, cur); f.set(nb, ng + hh(nb)); if (!open.includes(nb)) open.push(nb); }
      }
    }
    return null;
  }
  /** Número de nodos alcanzables desde `a` (para diagnóstico). */
  reach(a) { const seen = new Set([a]), q = [a]; while (q.length) { const c = q.pop(); for (const n of this.adj[c]) if (!seen.has(n)) { seen.add(n); q.push(n); } } return seen.size; }
}
