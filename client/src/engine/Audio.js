// Audio WebAudio: MP3 reales (public/sfx) con respaldo sintetizado: disparos por perfil de arma, impactos, recarga, recogida, explosión.
const SFX = ['rifle', 'pistol', 'smg', 'carbine', 'shotgun', 'rail', 'launcher', 'arc', 'suppressed', 'boom', 'bounce', 'pin', 'mag_out', 'mag_in', 'rack', 'shell', 'pump', 'vent', 'charge', 'empty'];
// tipo de sonido -> [archivo, volumen base, variación de tono]
const KIND_SFX = { boom: ['boom', 1, 0.04], reload_out: ['mag_out', 1, 0.03], reload_in: ['mag_in', 1, 0.03], reload_rack: ['rack', 1, 0.03], shell: ['shell', 1, 0.05], pump: ['pump', 1, 0.02], vent: ['vent', 1, 0.03], charge: ['charge', 0.8, 0], empty: ['empty', 1, 0.03], gr_pin: ['pin', 1, 0.02], gr_bounce: ['bounce', 0.8, 0.08], beam: ['arc', 0.6, 0.06] };
const MAX_VOICES = 3;
export class GameAudio {
  constructor() { this.ctx = null; this.vol = 0.8; this.noiseBuf = null; this.bufs = {}; this.loading = false; this.voices = {}; }
  resume() {
    if (!this.ctx) {
      try { this.ctx = new (window.AudioContext || window.webkitAudioContext)(); } catch (e) { return; }
      const c = this.ctx, b = c.createBuffer(1, c.sampleRate, c.sampleRate), d = b.getChannelData(0);
      for (let i = 0; i < d.length; i++) d[i] = Math.random() * 2 - 1;
      this.noiseBuf = b;
      // cadena maestra: bus -> pasa-bajos (para el zumbido de explosión) -> compresor global -> salida; eco corto compartido
      this.comp = c.createDynamicsCompressor(); this.comp.threshold.value = -16; this.comp.knee.value = 14; this.comp.ratio.value = 6; this.comp.attack.value = 0.003; this.comp.release.value = 0.22;
      const mg = c.createGain(); mg.gain.value = 1.15; this.comp.connect(mg); mg.connect(c.destination);
      this.lp = c.createBiquadFilter(); this.lp.type = 'lowpass'; this.lp.frequency.value = 22000; this.lp.Q.value = 0.5; this.lp.connect(this.comp);
      this.bus = c.createGain(); this.bus.gain.value = 1; this.bus.connect(this.lp);
      this.echo = c.createGain(); this.echo.gain.value = 1;
      const dl = c.createDelay(0.6), fb = c.createGain(), ef = c.createBiquadFilter(); dl.delayTime.value = 0.13; fb.gain.value = 0.32; ef.type = 'lowpass'; ef.frequency.value = 2200;
      this.echo.connect(dl); dl.connect(ef); ef.connect(fb); fb.connect(dl); ef.connect(this.bus);
      this.loadSfx();
    } else if (this.ctx.state === 'suspended') this.ctx.resume();
  }
  /** Carga (una sola vez) los MP3 de public/sfx; si alguno falla se usa el sonido sintetizado. */
  loadSfx() {
    if (this.loading) return; this.loading = true;
    const base = (import.meta.env && import.meta.env.BASE_URL) || './';
    for (const n of SFX) {
      fetch(base + 'sfx/' + n + '.mp3').then((r) => (r.ok ? r.arrayBuffer() : Promise.reject(r.status)))
        .then((ab) => new Promise((ok, ko) => this.ctx.decodeAudioData(ab, ok, ko)))
        .then((buf) => { this.bufs[n] = buf; }).catch(() => { /* respaldo sintetizado */ });
    }
  }
  /** Reproduce un buffer cargado. Devuelve false si no existe o hay demasiadas voces. */
  sample(name, vol = 1, rate = 1, jitter = 0) {
    const buf = this.bufs[name]; if (!buf || !this.ctx) return false;
    const n = this.voices[name] || 0; if (n >= MAX_VOICES) return true;
    const c = this.ctx, src = c.createBufferSource(), g = c.createGain();
    src.buffer = buf; src.playbackRate.value = rate * (1 + (Math.random() * 2 - 1) * jitter);
    g.gain.value = Math.min(1.5, vol) * this.vol; src.connect(g); g.connect(this.bus);
    this.voices[name] = n + 1; src.onended = () => { this.voices[name]--; };
    src.start(); return true;
  }
  _out(v) { const g = this.ctx.createGain(); g.gain.value = v * this.vol; g.connect(this.bus); return g; }
  tone(f0, f1, dur, type = 'sine', vol = 0.12, delay = 0) {
    const c = this.ctx, t = c.currentTime + delay, o = c.createOscillator(), g = c.createGain();
    o.type = type; o.frequency.setValueAtTime(f0, t); if (f1 !== f0) o.frequency.exponentialRampToValueAtTime(Math.max(20, f1), t + dur);
    g.gain.setValueAtTime(vol * this.vol, t); g.gain.exponentialRampToValueAtTime(0.001, t + dur);
    o.connect(g); g.connect(this.bus); o.start(t); o.stop(t + dur + 0.02);
  }
  noise(dur, type, freq, vol = 0.2, delay = 0, q = 0.8, sweep = 0) {
    const c = this.ctx, t = c.currentTime + delay, n = c.createBufferSource(), f = c.createBiquadFilter(), g = c.createGain();
    n.buffer = this.noiseBuf; n.loop = true; f.type = type; f.frequency.setValueAtTime(freq, t); f.Q.value = q;
    if (sweep) f.frequency.exponentialRampToValueAtTime(Math.max(40, sweep), t + dur);
    g.gain.setValueAtTime(vol * this.vol, t); g.gain.exponentialRampToValueAtTime(0.001, t + dur);
    n.connect(f); f.connect(g); g.connect(this.bus); n.start(t, Math.random() * 0.5); n.stop(t + dur + 0.02);
  }
  /** Capa grave sintetizada bajo cada disparo (thump) + cola/eco corto según el arma (más en escopeta, riel y lanzador). */
  punch(nm, vol) {
    const T = { rifle: [85, 0.3, 0.16], pistol: [105, 0.28, 0.14], smg: [95, 0.22, 0.1], carbine: [90, 0.28, 0.18], shotgun: [62, 0.5, 0.5], rail: [48, 0.5, 0.55], launcher: [44, 0.55, 0.5], arc: [120, 0.06, 0.06], suppressed: [100, 0.1, 0.04] }[nm] || [85, 0.3, 0.15];
    const c = this.ctx, t = c.currentTime, v = Math.min(1.4, vol), o = c.createOscillator(), g = c.createGain();
    o.type = 'sine'; o.frequency.setValueAtTime(T[0] * 1.9, t); o.frequency.exponentialRampToValueAtTime(T[0] * 0.55, t + 0.13);
    g.gain.setValueAtTime(T[1] * v * this.vol, t); g.gain.exponentialRampToValueAtTime(0.001, t + (T[2] > 0.3 ? 0.26 : 0.16));
    o.connect(g); g.connect(this.bus); o.start(t); o.stop(t + 0.3);
    if (T[2] >= 0.08) { // cola: ruido filtrado que decae + envío al eco compartido
      const n = c.createBufferSource(), f = c.createBiquadFilter(), gg = c.createGain(), es = c.createGain();
      n.buffer = this.noiseBuf; n.loop = true; f.type = 'lowpass'; f.frequency.value = 1100 + T[2] * 1500; gg.gain.setValueAtTime(0.0001, t); gg.gain.linearRampToValueAtTime(T[2] * 0.28 * v * this.vol, t + 0.03); gg.gain.exponentialRampToValueAtTime(0.001, t + 0.25 + T[2] * 0.9);
      es.gain.value = T[2] * 0.9; n.connect(f); f.connect(gg); gg.connect(this.bus); gg.connect(es); es.connect(this.echo); n.start(t + 0.02, Math.random() * 0.5); n.stop(t + 0.3 + T[2] * 0.9);
    }
  }
  /** Zumbido de oídos tras una explosión muy cercana (k 0-1): pasa-bajos que se abre despacio + tono agudo breve. */
  ring(k) {
    if (!this.ctx || k < 0.05) return;
    const c = this.ctx, t = c.currentTime, f = this.lp.frequency;
    f.cancelScheduledValues(t); f.setValueAtTime(380 + (1 - k) * 1800, t); f.exponentialRampToValueAtTime(22000, t + 1 + 2.2 * k);
    const o = c.createOscillator(), g = c.createGain(); o.type = 'sine'; o.frequency.value = 4200;
    g.gain.setValueAtTime(0.0001, t); g.gain.linearRampToValueAtTime(0.05 * k * this.vol, t + 0.08); g.gain.exponentialRampToValueAtTime(0.001, t + 0.9 + 1.4 * k);
    o.connect(g); g.connect(this.comp); o.start(t); o.stop(t + 2.4);
  }
  /** profile: {f:[bandpass Hz, tono Hz], dur, vol, sub} por arma */
  play(kind, vol = 1, prof) {
    if (!this.ctx || vol < 0.03) return;
    try {
      if (kind === 'shot') { const nm = prof && prof.sfx; this.punch(nm || 'rifle', vol); if (nm && this.sample(nm, vol * (nm === 'suppressed' ? 1.05 : 1.15), 1, 0.04)) return; }
      else { if (kind === 'boom') this.tone(72, 26, 0.9, 'sine', 0.5 * vol); const k = KIND_SFX[kind]; if (k && this.sample(k[0], k[1] * vol, 1, k[2])) return; }
      switch (kind) {
        case 'shot': {
          const p = prof || { f: [1400, 220], dur: 0.13, vol: 0.2 };
          this.noise(p.dur, 'bandpass', p.f[0], p.vol * vol, 0, 0.8);
          this.tone(p.f[1], 40, Math.min(0.14, p.dur), p.wave || 'square', p.vol * 0.55 * vol);
          if (p.thump) this.noise(0.22, 'lowpass', 300, p.vol * vol * 0.8, 0.01, 0.6, 60);
          break;
        }
        case 'boom': this.noise(0.9, 'lowpass', 900, 0.6 * vol, 0, 0.6, 70); this.tone(110, 26, 0.7, 'sine', 0.45 * vol); this.noise(0.12, 'highpass', 2500, 0.25 * vol); break;
        case 'hit': this.tone(1500, 1100, 0.07, 'sine', 0.13 * vol); break;
        case 'hitS': this.tone(2400, 3400, 0.07, 'sine', 0.12 * vol); this.tone(1200, 800, 0.1, 'triangle', 0.06 * vol, 0.02); break;
        case 'hitF': this.noise(0.07, 'lowpass', 500, 0.22 * vol); this.tone(180, 110, 0.08, 'sine', 0.14 * vol); break;
        case 'wall': this.noise(0.04, 'bandpass', 2600, 0.1 * vol, 0, 1.5); this.tone(900, 500, 0.04, 'square', 0.03 * vol); break;
        case 'metal': this.noise(0.05, 'bandpass', 3800, 0.12 * vol, 0, 3); this.tone(2200, 1500, 0.09, 'triangle', 0.05 * vol); break;
        case 'head': this.tone(2200, 1700, 0.09, 'triangle', 0.16 * vol); break;
        case 'kill': this.tone(600, 900, 0.2, 'sine', 0.14 * vol); this.tone(900, 1400, 0.25, 'sine', 0.12 * vol, 0.09); break;
        case 'pick': this.tone(700, 1100, 0.1, 'sine', 0.12 * vol); this.tone(1100, 1500, 0.1, 'sine', 0.1 * vol, 0.07); break;
        case 'empty': this.tone(220, 180, 0.06, 'square', 0.08 * vol); break;
        case 'pad': this.tone(300, 900, 0.25, 'sawtooth', 0.08 * vol); break;
        case 'swap': this.noise(0.08, 'highpass', 1800, 0.1 * vol); this.tone(520, 380, 0.07, 'triangle', 0.07 * vol); break;
        case 'reload_out': this.noise(0.07, 'bandpass', 1500, 0.2 * vol); this.tone(300, 200, 0.06, 'square', 0.07 * vol); break;
        case 'reload_in': this.noise(0.06, 'bandpass', 900, 0.22 * vol); this.tone(240, 160, 0.08, 'square', 0.1 * vol); break;
        case 'reload_rack': this.noise(0.05, 'highpass', 2200, 0.2 * vol); this.noise(0.05, 'highpass', 1600, 0.2 * vol, 0.1); this.tone(420, 260, 0.05, 'square', 0.07 * vol, 0.1); break;
        case 'shell': this.tone(480, 320, 0.05, 'square', 0.08 * vol); this.noise(0.04, 'bandpass', 2400, 0.12 * vol); break;
        case 'charge': this.tone(200, 1400, prof || 0.45, 'sawtooth', 0.07 * vol); break;
        case 'vent': this.noise(0.6, 'highpass', 2500, 0.18 * vol, 0, 0.5, 6000); break;
        case 'hurt': this.noise(0.12, 'lowpass', 600, 0.25 * vol); break;
        case 'beam': this.noise(0.05, 'bandpass', 3000, 0.07 * vol, 0, 2); this.tone(180, 140, 0.05, 'sawtooth', 0.04 * vol); break;
        case 'ui_move': this.tone(1800, 2100, 0.035, 'square', 0.035 * vol); break;
        case 'ui_ok': this.tone(700, 740, 0.07, 'triangle', 0.07 * vol); this.tone(1050, 1100, 0.12, 'triangle', 0.07 * vol, 0.06); this.noise(0.03, 'highpass', 4000, 0.04 * vol); break;
        case 'ui_back': this.tone(900, 520, 0.12, 'triangle', 0.07 * vol); break;
        case 'ui_tab': this.noise(0.03, 'bandpass', 2400, 0.06 * vol, 0, 1.2); this.tone(520, 480, 0.03, 'sine', 0.04 * vol); break;
        default: this.tone(300, 300, 0.08, 'sine', 0.1 * vol);
      }
    } catch (e) { /* audio opcional */ }
  }
}
