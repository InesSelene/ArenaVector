// Babylon Engine + Scene con presets de calidad.
import { B } from './babylon.js';

export const QUALITY = {
  bajo: { label: 'Bajo', lvl: (d) => Math.max(1, d / 1.4), tex: 256, bump: false, shadow: 1024, shadowMode: 'static', pcf: false, charShadows: false, glow: { on: true, ratio: 0.3, kernel: 16, samples: 1 }, bots: 3, tess: 8, aa: false },
  medio: { label: 'Medio', lvl: () => 1, tex: 512, bump: true, shadow: 1024, shadowMode: 'dynamic', pcf: false, charShadows: true, glow: { on: true, ratio: 0.4, kernel: 24, samples: 1 }, bots: 4, tess: 10, aa: true },
  alto: { label: 'Alto', lvl: (d) => 1 / Math.min(d, 1.5), tex: 512, bump: true, shadow: 2048, shadowMode: 'dynamic', pcf: true, charShadows: true, glow: { on: true, ratio: 0.5, kernel: 32, samples: 2 }, bots: 5, tess: 14, aa: true },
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
    rt.refreshRate = this.q.shadowMode === 'static' ? B.RenderTargetTexture.REFRESHRATE_RENDER_ONCE : 2;
    if (this.q.glow.on) {
      const g = (this.glow = new B.GlowLayer('glow', scene, { mainTextureSamples: this.q.glow.samples, blurKernelSize: this.q.glow.kernel, mainTextureRatio: this.q.glow.ratio }));
      g.intensity = 0.5;
    }
    addEventListener('resize', () => this.engine.resize());
  }
  applyScale() {
    const dpr = window.devicePixelRatio || 1;
    this.engine.setHardwareScalingLevel(this.q.lvl(dpr));
  }
  /** Fuerza que las sombras estáticas se vuelvan a dibujar una vez (tras construir el mapa). */
  refreshStaticShadows() {
    const rt = this.shadows.getShadowMap();
    if (this.q.shadowMode === 'static') rt.refreshRate = B.RenderTargetTexture.REFRESHRATE_RENDER_ONCE;
  }
}
