// Bucle principal: sistemas ordenados + bus de eventos. Sin nada específico del juego.
export class EventBus {
  constructor() { this.l = {}; }
  on(ev, fn) { (this.l[ev] = this.l[ev] || []).push(fn); return () => this.off(ev, fn); }
  off(ev, fn) { this.l[ev] = (this.l[ev] || []).filter((f) => f !== fn); }
  emit(ev, ...a) { for (const f of (this.l[ev] || []).slice()) f(...a); }
}

export class Engine {
  constructor(renderer, { maxDt = 0.05 } = {}) {
    this.renderer = renderer;
    this.bus = new EventBus();
    this.systems = [];
    this.maxDt = maxDt;
    this.time = 0;
    this.fps = 60;
    this._fpsAcc = 0;
    this._fpsN = 0;
  }
  /** Registra un sistema {update(dt)}; se ejecuta en orden ascendente de `order`. */
  add(name, sys, order = 0) {
    this.systems.push({ name, sys, order });
    this.systems.sort((a, b) => a.order - b.order);
    return sys;
  }
  remove(name) { this.systems = this.systems.filter((s) => s.name !== name); }
  start() {
    const { engine, scene } = this.renderer;
    scene.onBeforeRenderObservable.add(() => {
      const raw = engine.getDeltaTime() / 1000 || 0.016;
      const dt = Math.min(this.maxDt, raw);
      this.time += dt;
      this._fpsAcc += raw; this._fpsN++;
      if (this._fpsAcc > 0.5) { this.fps = Math.round(this._fpsN / this._fpsAcc); this._fpsAcc = 0; this._fpsN = 0; }
      for (const s of this.systems) s.sys.update && s.sys.update(dt);
    });
    engine.runRenderLoop(() => scene.render());
  }
}
