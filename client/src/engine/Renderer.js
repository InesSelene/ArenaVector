// Babylon Engine + Scene con presets de calidad.
import { B } from './babylon.js';

// px = presupuesto de píxeles renderizados (millones): en teléfonos con DPR 3 evita dibujar 3 millones de píxeles con MSAA.
export const QUALITY = {
  bajo: { label: 'Bajo', lvl: (d) => Math.max(1, d / 1.4), px: 0.9, tex: 256, bump: false, shadow: 1024, shadowMode: 'static', pcf: false, charShadows: false, glow: { on: true, ratio: 0.3, kernel: 16, samples: 1 }, bots: 3, tess: 8, aa: false },
  medio: { label: 'Medio', lvl: () => 1, px: 1.3, tex: 512, bump: true, shadow: 1024, shadowMode: 'dynamic', shadowEvery: 3, pcf: false, charShadows: true, glow: { on: true, ratio: 0.35, kernel: 20, samples: 1 }, bots: 4, tess: 10, aa: true },
  alto: { label: 'Alto', lvl: (d) => 1 / Math.min(d, 1.5), px: 2.1, tex: 512, bump: true, shadow: 2048, shadowMode: 'dynamic', shadowEvery: 2, pcf: true, charShadows: true, glow: { on: true, ratio: 0.4, kernel: 24, samples: 1 }, bots: 5, tess: 14, aa: true },
};

export class Renderer {
  constructor(canvas, { quality = 'bajo' } = {}) {
    this.canvas = canvas;
    this.qname = QUALITY[quality] ? quality : 'bajo';
    this.q = QUALITY[this.qname];
    this.engine = new B.Engine(canvas, this.q.aa, { stencil: true, preserveDrawingBuffer: true, powerPreference: 'high-performance' });
    this.applyScale();
    const scene = (this.scene = new B.Scene(this.engine));
    scene.collisionsEnabled = true;
    scene.skipPointerMovePicking = true;
    scene.autoClear = false;
    scene.clearColor = new B.Color4(0.05, 0.07, 0.1, 1);
    scene.fogMode = B.Scene.FOGMODE_EXP2;
    scene.fogDensity = 0.0045;
    scene.fogColor = new B.Color3(0.72, 0.7, 0.72);
    scene.setRenderingAutoClearDepthStencil(1, true);

    const hemi = new B.HemisphericLight('h', new B.Vector3(0.2, 1, 0.1), scene);
    hemi.intensity = 0.62; hemi.groundColor = new B.Color3(0.28, 0.26, 0.27); hemi.diffuse = B.Color3.FromHexString('#dfe8f2');
    const sun = (this.sun = new B.DirectionalLight('sun', new B.Vector3(-0.55, -1, -0.3), scene));
    sun.position = new B.Vector3(50, 80, 30); sun.intensity = 1.25; sun.diffuse = B.Color3.FromHexString('#ffe6c8');
    sun.shadowMinZ = 10; sun.shadowMaxZ = 200;
    const sg = (this.shadows = new B.ShadowGenerator(this.q.shadow, sun));
    sg.bias = 0.0015; sg.normalBias = 0.02;
    if (this.q.pcf) sg.usePercentageCloserFiltering = true;
    const rt = sg.getShadowMap();
    rt.refreshRate = this.q.shadowMode === 'static' ? B.RenderTargetTexture.REFRESHRATE_RENDER_ONCE : this.q.shadowEvery;
    if (this.q.pcf) sg.filteringQuality = B.ShadowGenerator.QUALITY_LOW;
    if (this.q.glow.on) {
      const g = (this.glow = new B.GlowLayer('glow', scene, { mainTextureSamples: this.q.glow.samples, blurKernelSize: this.q.glow.kernel, mainTextureRatio: this.q.glow.ratio }));
      g.intensity = 0.5;
    }
    // En Android (pantalla completa, giro a horizontal, barra de navegación, muesca) el evento resize llega a veces ANTES de
    // que el lienzo tenga su tamaño final: la imagen quedaba dibujada con otra proporción y estirada, como si el mapa se doblara.
    // Se vuelve a medir con ResizeObserver, en los cambios de pantalla completa/orientación y, por si acaso, cada medio segundo.
    const fit = () => this.fit();
    addEventListener('resize', fit); document.addEventListener('fullscreenchange', () => { fit(); setTimeout(fit, 250); setTimeout(fit, 800); });
    try { screen.orientation.addEventListener('change', () => { setTimeout(fit, 120); setTimeout(fit, 600); }); } catch (e) { /* sin API */ }
    if (window.ResizeObserver) new ResizeObserver(fit).observe(canvas);
    this.onFit = null; this._chk = 0;
    scene.onBeforeRenderObservable.add(() => { if ((this._chk += this.engine.getDeltaTime()) > 500) { this._chk = 0; this.fit(true); } });
    // resolución automática: si el juego baja de ~50 FPS se reduce la resolución interna (y se recupera cuando sobra)
    this.auto = true; this._acc = 0; this._n = 0; this._good = 0;
    scene.onAfterRenderObservable.add(() => this.adapt(this.engine.getDeltaTime()));
  }
  /** Ajusta el búfer de dibujo al tamaño real del lienzo. quiet: solo si no coincide la proporción. */
  fit(quiet) {
    const c = this.canvas, cw = c.clientWidth, ch = c.clientHeight;
    if (!cw || !ch) return;
    if (quiet) { const w = this.engine.getRenderWidth(), h = this.engine.getRenderHeight(); if (Math.abs(w / h - cw / ch) < 0.01) return; }
    this.applyScale(); this.engine.resize();
    if (this.onFit) this.onFit(cw / ch);
  }
  /** Nivel base: el del preset, limitado por el presupuesto de píxeles. */
  applyScale() {
    const dpr = window.devicePixelRatio || 1, c = this.canvas;
    const css = Math.max(1, c.clientWidth * c.clientHeight) || innerWidth * innerHeight;
    this.base = Math.max(this.q.lvl(dpr), Math.sqrt(css / (this.q.px * 1e6))); // Babylon dibuja clientWidth / nivel
    this.maxLvl = this.base * 1.7;
    this.lvl = Math.min(Math.max(this.lvl || this.base, this.base), this.maxLvl);
    this.engine.setHardwareScalingLevel(this.lvl);
  }
  adapt(ms) {
    if (!this.auto || !(ms > 0) || ms > 250) return; // pausas, pestaña oculta
    this._acc += ms; if (++this._n < 45) return;
    const avg = this._acc / this._n; this._acc = 0; this._n = 0;
    let l = this.lvl;
    if (avg > 21 && l < this.maxLvl) { l = Math.min(this.maxLvl, l * 1.12); this._good = 0; }
    else if (avg < 17.6 && l > this.base) { if (++this._good >= 4) { l = Math.max(this.base, l / 1.07); this._good = 0; } }
    else this._good = 0;
    if (l !== this.lvl) { this.lvl = l; this.engine.setHardwareScalingLevel(l); }
  }
  /** Fuerza que las sombras estáticas se vuelvan a dibujar una vez (tras construir el mapa). */
  refreshStaticShadows() {
    const rt = this.shadows.getShadowMap();
    if (this.q.shadowMode === 'static') rt.refreshRate = B.RenderTargetTexture.REFRESHRATE_RENDER_ONCE;
  }
}
