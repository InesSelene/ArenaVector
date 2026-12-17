// Superposición de ocular para el ACOG y el telescopio: viñeta, retícula fina y borde oscuro. Elemento propio (#scopeOverlay), independiente del HUD.
// El círculo se ajusta al aro interior de la óptica 3D: radio en pantalla = (r/d)/tan(fov/2) · alto/2, así coincide con cualquier zoom.
import './scopeOverlay.css';

const NS = 'http://www.w3.org/2000/svg';
const RET = {
  // ACOG: cruz fina con chevron luminoso; telescopio: cruz de hilos con puntos de estima
  acog: '<g stroke="#0b0f14" stroke-width=".5" opacity=".85"><path d="M-100 0H-10M10 0H100M0 -100V-10M0 10V100"/></g><g stroke="#ff4a3a" fill="none" stroke-width="1.5" stroke-linecap="round" style="filter:drop-shadow(0 0 .6px #ff3a2a)"><path d="M-9 12L0 -1L9 12"/></g><circle r="1.1" fill="#ff4a3a"/><g stroke="#0b0f14" stroke-width=".5"><path d="M-3 24H3M-5 36H5M-7 48H7"/></g>',
  scope: '<g stroke="#070a0e" stroke-linecap="round"><path d="M-100 0H-6M6 0H100M0 -100V-6M0 6V100" stroke-width=".35"/><path d="M-100 0H-24M24 0H100M0 -100V-24M0 24V100" stroke-width=".9"/></g><g fill="#070a0e"><circle cx="-12" r=".9"/><circle cx="12" r=".9"/><circle cx="-24" r=".9"/><circle cx="24" r=".9"/><circle cx="-36" r=".9"/><circle cx="36" r=".9"/><circle cy="12" r=".9"/><circle cy="24" r=".9"/><circle cy="36" r=".9"/><circle cy="48" r=".9"/><circle cy="-12" r=".9"/><circle cy="-24" r=".9"/></g><circle r=".7" fill="#ff4a3a"/>',
};
export class ScopeOverlay {
  constructor() {
    const el = (this.el = document.createElement('div')); el.id = 'scopeOverlay'; el.style.display = 'none';
    const svg = (this.svg = document.createElementNS(NS, 'svg')); svg.setAttribute('viewBox', '-100 -100 200 200'); svg.setAttribute('preserveAspectRatio', 'xMidYMid meet');
    el.append(svg); this.kind = '';
    const app = document.getElementById('app'); (app || document.body).prepend(el);
  }
  /** ads 0..1, ring {r,d} (unidades del arma, ya escaladas igual que d), kind 'acog'|'scope', fov vertical en rad, sc = escala del arma en vista, vh = alto en px */
  update(ads, optic, fov, vh) {
    const ring = optic && optic.ring, on = !!ring && ads > 0.8;
    if (!on) { if (this.el.style.display !== 'none') this.el.style.display = 'none'; return; }
    if (this.kind !== optic.kind) { this.kind = optic.kind; this.svg.innerHTML = RET[optic.kind] || ''; this.el.dataset.kind = optic.kind; }
    const r = (ring.r / ring.d) / Math.tan(fov / 2) * (vh / 2); // radio del círculo visible, px
    const s = this.el.style;
    s.display = 'block'; s.opacity = String(Math.min(1, (ads - 0.8) / 0.18));
    s.setProperty('--r', r.toFixed(1) + 'px'); s.setProperty('--vh', vh + 'px');
    this.svg.style.width = this.svg.style.height = (2 * r).toFixed(1) + 'px';
  }
}
