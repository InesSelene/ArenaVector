// Audio WebAudio sintetizado: disparos por perfil de arma, impactos, recarga, recogida, explosión.
export class GameAudio {
  constructor() { this.ctx = null; this.vol = 0.8; this.noiseBuf = null; }
  resume() {
    if (!this.ctx) {
      try { this.ctx = new (window.AudioContext || window.webkitAudioContext)(); } catch (e) { return; }
      const c = this.ctx, b = c.createBuffer(1, c.sampleRate, c.sampleRate), d = b.getChannelData(0);
      for (let i = 0; i < d.length; i++) d[i] = Math.random() * 2 - 1;
      this.noiseBuf = b;
    } else if (this.ctx.state === 'suspended') this.ctx.resume();
  }
  _out(v) { const g = this.ctx.createGain(); g.gain.value = v * this.vol; g.connect(this.ctx.destination); return g; }
  tone(f0, f1, dur, type = 'sine', vol = 0.12, delay = 0) {
    const c = this.ctx, t = c.currentTime + delay, o = c.createOscillator(), g = c.createGain();
    o.type = type; o.frequency.setValueAtTime(f0, t); if (f1 !== f0) o.frequency.exponentialRampToValueAtTime(Math.max(20, f1), t + dur);
    g.gain.setValueAtTime(vol * this.vol, t); g.gain.exponentialRampToValueAtTime(0.001, t + dur);
    o.connect(g); g.connect(c.destination); o.start(t); o.stop(t + dur + 0.02);
  }
  noise(dur, type, freq, vol = 0.2, delay = 0, q = 0.8, sweep = 0) {
    const c = this.ctx, t = c.currentTime + delay, n = c.createBufferSource(), f = c.createBiquadFilter(), g = c.createGain();
    n.buffer = this.noiseBuf; n.loop = true; f.type = type; f.frequency.setValueAtTime(freq, t); f.Q.value = q;
    if (sweep) f.frequency.exponentialRampToValueAtTime(Math.max(40, sweep), t + dur);
    g.gain.setValueAtTime(vol * this.vol, t); g.gain.exponentialRampToValueAtTime(0.001, t + dur);
    n.connect(f); f.connect(g); g.connect(c.destination); n.start(t, Math.random() * 0.5); n.stop(t + dur + 0.02);
  }
  /** profile: {f:[bandpass Hz, tono Hz], dur, vol, sub} por arma */
  play(kind, vol = 1, prof) {
    if (!this.ctx || vol < 0.03) return;
    try {
      switch (kind) {
        case 'shot': {
          const p = prof || { f: [1400, 220], dur: 0.13, vol: 0.2 };
          this.noise(p.dur, 'bandpass', p.f[0], p.vol * vol, 0, 0.8);
          this.tone(p.f[1], 40, Math.min(0.14, p.dur), p.wave || 'square', p.vol * 0.55 * vol);
          if (p.thump) this.noise(0.22, 'lowpass', 300, p.vol * vol * 0.8, 0.01, 0.6, 60);
          break;
        }
        case 'boom': this.noise(0.7, 'lowpass', 700, 0.55 * vol, 0, 0.6, 80); this.tone(90, 30, 0.5, 'sawtooth', 0.25 * vol); break;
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
