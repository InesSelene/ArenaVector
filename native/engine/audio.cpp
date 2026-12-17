// Mezclador de audio (ver audio.h). Port de client/src/engine/Audio.js: mismas fórmulas de síntesis, envolventes y cadena maestra.
#define MINIMP3_IMPLEMENTATION
#define MINIMP3_NO_SIMD
#define MINIMP3_NO_STDIO
#include "audio.h"

#include <minimp3.h>
#include <minimp3_ex.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "assets.h"
#include "data.h"

namespace av {

namespace {

constexpr float kSr = (float)kAudioRate;
constexpr float kPiA = 3.14159265358979f;
constexpr int kMaxVoices = 32;      // total (la web limita por muestra; aquí también hay un tope global)
constexpr int kMaxPerSample = 3;    // MAX_VOICES de la web
constexpr int kMaxCmds = 128;
constexpr int kBlock = 256;
constexpr int kCtl = 16;            // cada cuántas muestras se recalculan filtros y ganancia del compresor

// Mismo orden que SFX de Audio.js
const char* const kSfxNames[] = {"rifle", "pistol", "smg", "carbine", "shotgun", "rail", "launcher", "arc", "suppressed", "boom",
                                 "bounce", "pin", "mag_out", "mag_in", "rack", "shell", "pump", "vent", "charge", "empty"};
constexpr int kNumSfx = 20;

const char* const kSndNames[(int)Snd::Count] = {"shot", "boom", "hit", "hitS", "hitF", "wall", "metal", "head", "kill", "pick", "empty", "pad", "swap",
                                                "reload_out", "reload_in", "reload_rack", "shell", "pump", "vent", "charge", "hurt", "beam",
                                                "gr_pin", "gr_bounce", "ui_move", "ui_ok", "ui_back", "ui_tab"};

// KIND_SFX de la web: tipo -> [muestra, volumen base, variación de tono]
struct KindSfx { const char* sfx; float vol, jit; };
bool kindSfx(Snd k, KindSfx& o) {
  switch (k) {
    case Snd::Boom: o = {"boom", 1, 0.04f}; return true;
    case Snd::ReloadOut: o = {"mag_out", 1, 0.03f}; return true;
    case Snd::ReloadIn: o = {"mag_in", 1, 0.03f}; return true;
    case Snd::ReloadRack: o = {"rack", 1, 0.03f}; return true;
    case Snd::Shell: o = {"shell", 1, 0.05f}; return true;
    case Snd::Pump: o = {"pump", 1, 0.02f}; return true;
    case Snd::Vent: o = {"vent", 1, 0.03f}; return true;
    case Snd::Charge: o = {"charge", 0.8f, 0}; return true;
    case Snd::Empty: o = {"empty", 1, 0.03f}; return true;
    case Snd::GrPin: o = {"pin", 1, 0.02f}; return true;
    case Snd::GrBounce: o = {"bounce", 0.8f, 0.08f}; return true;
    case Snd::Beam: o = {"arc", 0.6f, 0.06f}; return true;
    default: return false;
  }
}

// punch(): [frecuencia grave Hz, volumen, cola]. Índices = punchIndex()
struct PunchT { const char* nm; float f, v, tail; };
const PunchT kPunch[] = {{"rifle", 85, 0.3f, 0.16f}, {"pistol", 105, 0.28f, 0.14f}, {"smg", 95, 0.22f, 0.1f}, {"carbine", 90, 0.28f, 0.18f},
                         {"shotgun", 62, 0.5f, 0.5f}, {"rail", 48, 0.5f, 0.55f}, {"launcher", 44, 0.55f, 0.5f}, {"arc", 120, 0.06f, 0.06f},
                         {"suppressed", 100, 0.1f, 0.04f}, {"?", 85, 0.3f, 0.15f}};
constexpr int kNumPunch = 10;

enum Wave { kSine = 0, kSquare = 1, kSaw = 2, kTri = 3 };
enum Filt { kLow = 0, kHigh = 1, kBand = 2 };

inline float polyBlep(float t, float dt) {
  if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
  if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
  return 0.0f;
}

// Biquad con las fórmulas RBJ de WebAudio (Q en dB para pasa-bajos/pasa-altos, lineal para pasa-banda)
struct Biquad {
  float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
  void set(int type, float freq, float q) {
    const float nyq = kSr * 0.5f;
    freq = std::min(std::max(freq, 10.0f), nyq * 0.999f);
    const float w0 = 2.0f * kPiA * freq / kSr, c = std::cos(w0), s = std::sin(w0);
    float al, a0;
    if (type == kBand) {
      al = s / (2.0f * std::max(q, 1e-3f)); a0 = 1 + al;
      b0 = al / a0; b1 = 0; b2 = -al / a0;
    } else {
      al = s / (2.0f * std::pow(10.0f, q / 20.0f)); a0 = 1 + al;
      if (type == kLow) { b0 = (1 - c) * 0.5f / a0; b1 = (1 - c) / a0; b2 = b0; }
      else { b0 = (1 + c) * 0.5f / a0; b1 = -(1 + c) / a0; b2 = b0; }
    }
    a1 = -2 * c / a0; a2 = (1 - al) / a0;
  }
  inline float run(float x) {
    const float y = b0 * x + z1;
    z1 = b1 * x - a1 * y + z2;
    z2 = b2 * x - a2 * y;
    return y;
  }
  void clean() { if (std::fabs(z1) < 1e-20f) z1 = 0; if (std::fabs(z2) < 1e-20f) z2 = 0; }
};

struct Sample { std::vector<float> d; };

struct Cmd {
  bool ring = false;
  Snd kind = Snd::Shot;
  float vol = 1, extra = 0;
  bool hasProf = false;
  ShotProf prof;
};

struct Voice {
  bool on = false;
  uint8_t type = 0;   // 0 muestra, 1 tono, 2 ruido
  int name = -1;      // índice de muestra (para el tope por muestra)
  int delay = 0;      // muestras antes de empezar
  int life = 0;       // muestras que le quedan (tono/ruido: dur + 0,02 s)
  // envolvente: tramo lineal (attLeft) y luego exponencial (decLeft), luego constante
  float g = 1, inc = 0, ek = 1;
  int attLeft = 0, decLeft = 0;
  bool post = false;  // a la entrada del compresor, sin pasar por el pasa-bajos maestro
  bool dry = true;
  float echo = 0;     // envío al eco
  // muestra
  const Sample* smp = nullptr; double pos = 0, rate = 1;
  // tono / ruido: frecuencia con barrido exponencial
  float f = 440, fk = 1; int fLeft = 0; float phase = 0; int wave = 0;
  // ruido
  int noisePos = 0, ftype = 0; float q = 1; Biquad bq; int ctl = 0;
};

}  // namespace

bool sndFromName(const std::string& name, Snd& out) {
  for (int i = 0; i < (int)Snd::Count; ++i)
    if (name == kSndNames[i]) { out = (Snd)i; return true; }
  return false;
}
int sfxIndex(const std::string& name) {
  for (int i = 0; i < kNumSfx; ++i)
    if (name == kSfxNames[i]) return i;
  return -1;
}
int punchIndex(const std::string& sfx) {
  for (int i = 0; i < kNumPunch - 1; ++i)
    if (sfx == kPunch[i].nm) return i;
  return kNumPunch - 1;
}
int waveIndex(const std::string& n) { return n == "sine" ? kSine : n == "sawtooth" ? kSaw : n == "triangle" ? kTri : kSquare; }

struct Mixer::Impl {
  // --- compartido con el hilo del juego ---
  std::mutex mu;
  Cmd cmds[kMaxCmds];
  int nCmds = 0;
  bool flushReq = false;
  // --- solo hilo de audio ---
  Sample samples[kNumSfx];
  std::atomic<bool> loaded{false};
  std::vector<float> noise;
  Voice vox[kMaxVoices];
  uint32_t rng = 0x9E3779B9u;
  // eco compartido
  std::vector<float> dl; int dlW = 0, dlLen = 0; Biquad echoLp;
  // pasa-bajos maestro y zumbido
  Biquad lp; bool ringOn = false; int ringT = 0, ringN = 0; float ringF0 = 22000;
  // compresor
  float env = 0, gain = 1, gainTarget = 1, gainStep = 0, limG = 1, mv = 0.8f;
  float cLin = 0, cKneeEnd = 0, cK = 5, cYknee = 0, cSlope = 1, cMakeup = 1, cAtt = 0, cRel = 0;
  int ctl = 0;
  static constexpr int kLook = 288;  // 6 ms de anticipación (como el compresor de WebAudio)
  std::vector<float> la = std::vector<float>(kLook, 0.0f); int laW = 0;

  float rnd() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (float)(rng >> 8) * (1.0f / 16777216.0f); }

  Impl() {
    noise.resize(kAudioRate);
    for (auto& n : noise) n = rnd() * 2 - 1;
    dlLen = (int)std::lround(0.13f * kSr); dl.assign((size_t)dlLen, 0.0f);
    echoLp.set(kLow, 2200, 1);
    lp.set(kLow, 22000, 0.5f);
    initComp();
  }

  // ---- compresor (curva de DynamicsCompressorKernel de WebKit/Chromium) ----
  static float db2lin(float d) { return std::pow(10.0f, d / 20.0f); }
  static float lin2db(float x) { return 20.0f * std::log10(std::max(x, 1e-9f)); }
  float kneeCurve(float x, float k) const { return x < cLin ? x : cLin + (1 - std::exp(-k * (x - cLin))) / k; }
  float slopeAt(float x, float k) const {
    if (x < cLin) return 1;
    const float x2 = x * 1.001f, xd = lin2db(x), x2d = lin2db(x2), y = lin2db(kneeCurve(x, k)), y2 = lin2db(kneeCurve(x2, k));
    return (y2 - y) / (x2d - xd);
  }
  float saturate(float x) const {
    if (x < cKneeEnd) return kneeCurve(x, cK);
    return db2lin(cYknee + cSlope * (lin2db(x) - lin2db(cKneeEnd)));
  }
  void initComp() {
    const float thr = -16, knee = 14, ratio = 6;
    cSlope = 1.0f / ratio; cLin = db2lin(thr); cKneeEnd = db2lin(thr + knee);
    float lo = 0.1f, hi = 10000, k = 5; const float xk = db2lin(thr + knee);
    for (int i = 0; i < 15; ++i) { if (slopeAt(xk, k) < cSlope) hi = k; else lo = k; k = std::sqrt(lo * hi); }
    cK = k; cYknee = lin2db(kneeCurve(cKneeEnd, cK));
    const float full = saturate(1.0f);
    cMakeup = std::pow(1.0f / full, 0.6f);   // compensación automática de WebAudio
    cAtt = 1 - std::exp(-(float)kCtl / (0.0015f * kSr)); cRel = 1 - std::exp(-(float)kCtl / (0.22f * kSr));
  }

  // ---- alta de voces ----
  Voice* alloc() {
    for (auto& v : vox) if (!v.on) return &v;
    return nullptr;
  }
  int countName(int name) const { int n = 0; for (const auto& v : vox) if (v.on && v.type == 0 && v.name == name) ++n; return n; }
  static void expEnv(Voice& v, float peak, float dur) {  // setValueAtTime(peak) + exponentialRamp a 0,001 en dur
    v.g = peak; v.attLeft = 0; v.inc = 0;
    v.decLeft = std::max(1, (int)std::lround(dur * kSr));
    v.ek = peak > 0.001f ? std::pow(0.001f / peak, 1.0f / (float)v.decLeft) : 1.0f;
  }

  /// Equivale a sample() de la web: false si no hay muestra; true si se reprodujo o se descartó por exceso de voces.
  bool sample(int idx, float vol, float rate, float jit) {
    if (idx < 0 || idx >= kNumSfx || samples[idx].d.empty()) return false;
    if (countName(idx) >= kMaxPerSample) return true;
    Voice* v = alloc(); if (!v) return true;
    *v = Voice(); v->on = true; v->type = 0; v->name = idx; v->smp = &samples[idx];
    v->g = std::min(1.5f, vol); v->rate = rate * (1.0f + (rnd() * 2 - 1) * jit);
    return true;
  }
  void tone(float f0, float f1, float dur, int wave, float vol, float delay = 0) {
    Voice* v = alloc(); if (!v) return;
    *v = Voice(); v->on = true; v->type = 1; v->wave = wave; v->delay = (int)std::lround(delay * kSr);
    v->f = f0; const float fe = f1 != f0 ? std::max(20.0f, f1) : f0;
    v->fLeft = std::max(1, (int)std::lround(dur * kSr)); v->fk = fe != f0 ? std::pow(fe / f0, 1.0f / (float)v->fLeft) : 1.0f;
    expEnv(*v, vol, dur); v->life = (int)std::lround((dur + 0.02f) * kSr);
  }
  Voice* noiseVoice(float dur, int ftype, float freq, float delay, float q, float sweep, float stop) {
    Voice* v = alloc(); if (!v) return nullptr;
    *v = Voice(); v->on = true; v->type = 2; v->ftype = ftype; v->q = q; v->delay = (int)std::lround(delay * kSr);
    v->f = freq; v->fLeft = 0; v->fk = 1;
    if (sweep > 0) { const float fe = std::max(40.0f, sweep); v->fLeft = std::max(1, (int)std::lround(dur * kSr)); v->fk = std::pow(fe / freq, 1.0f / (float)v->fLeft); }
    v->noisePos = (int)(rnd() * 0.5f * kSr); v->bq.set(ftype, freq, q);
    v->life = (int)std::lround(stop * kSr);
    return v;
  }
  void noiseTone(float dur, int ftype, float freq, float vol, float delay = 0, float q = 0.8f, float sweep = 0) {
    Voice* v = noiseVoice(dur, ftype, freq, delay, q, sweep, dur + 0.02f);
    if (v) expEnv(*v, vol, dur);
  }
  void punch(int key, float vol) {
    const PunchT& T = kPunch[key < 0 || key >= kNumPunch ? 0 : key];
    const float v = std::min(1.4f, vol);
    Voice* o = alloc();
    if (o) {  // capa grave: seno con barrido T.f*1,9 -> T.f*0,55 en 0,13 s
      *o = Voice(); o->on = true; o->type = 1; o->wave = kSine; o->f = T.f * 1.9f;
      o->fLeft = (int)std::lround(0.13f * kSr); o->fk = std::pow(0.55f / 1.9f, 1.0f / (float)o->fLeft);
      expEnv(*o, T.v * v, T.tail > 0.3f ? 0.26f : 0.16f); o->life = (int)std::lround(0.3f * kSr);
    }
    if (T.tail >= 0.08f) {  // cola: ruido pasa-bajos con ataque lineal de 0,03 s y caída exponencial + envío al eco
      Voice* n = noiseVoice(0, kLow, 1100 + T.tail * 1500, 0.02f, 1, 0, 0.3f + T.tail * 0.9f);
      if (n) {
        const float peak = T.tail * 0.28f * v, endT = 0.25f + T.tail * 0.9f;
        n->g = 0.0001f; n->attLeft = (int)std::lround(0.03f * kSr); n->inc = (peak - 0.0001f) / (float)n->attLeft;
        n->decLeft = std::max(1, (int)std::lround((endT - 0.03f) * kSr)); n->ek = std::pow(0.001f / peak, 1.0f / (float)n->decLeft);
        n->echo = T.tail * 0.9f;
      }
    }
  }
  void startRing(float k) {
    ringOn = true; ringT = 0; ringN = (int)std::lround((1 + 2.2f * k) * kSr); ringF0 = 380 + (1 - k) * 1800;
    Voice* v = alloc(); if (!v) return;
    *v = Voice(); v->on = true; v->type = 1; v->wave = kSine; v->f = 4200; v->post = true; v->dry = false; v->fLeft = 0;
    v->g = 0.0001f; v->attLeft = (int)std::lround(0.08f * kSr); const float peak = 0.05f * k;
    v->inc = (peak - 0.0001f) / (float)v->attLeft;
    v->decLeft = std::max(1, (int)std::lround((0.9f + 1.4f * k - 0.08f) * kSr)); v->ek = std::pow(0.001f / peak, 1.0f / (float)v->decLeft);
    v->life = (int)std::lround(2.4f * kSr);
  }

  void doPlay(const Cmd& c) {
    if (c.ring) { if (c.vol >= 0.05f) startRing(c.vol); return; }
    const float vol = c.vol;
    if (c.kind == Snd::Shot) {
      const ShotProf& p = c.prof;
      const int nm = c.hasProf ? p.sfx : -1;
      punch(c.hasProf && nm >= 0 ? p.punchKey : 0, vol);
      if (nm >= 0 && sample(nm, vol * (nm == sfxIndex("suppressed") ? 1.05f : 1.15f), 1, 0.04f)) return;
    } else {
      if (c.kind == Snd::Boom) tone(72, 26, 0.9f, kSine, 0.5f * vol);
      KindSfx k;
      if (kindSfx(c.kind, k) && sample(sfxIndex(k.sfx), k.vol * vol, 1, k.jit)) return;
    }
    switch (c.kind) {
      case Snd::Shot: {
        const ShotProf p = c.hasProf ? c.prof : ShotProf();
        noiseTone(p.dur, kBand, p.f0, p.vol * vol, 0, 0.8f);
        tone(p.f1, 40, std::min(0.14f, p.dur), c.hasProf ? p.wave : kSquare, p.vol * 0.55f * vol);
        if (p.thump) noiseTone(0.22f, kLow, 300, p.vol * vol * 0.8f, 0.01f, 0.6f, 60);
        break;
      }
      case Snd::Boom: noiseTone(0.9f, kLow, 900, 0.6f * vol, 0, 0.6f, 70); tone(110, 26, 0.7f, kSine, 0.45f * vol); noiseTone(0.12f, kHigh, 2500, 0.25f * vol); break;
      case Snd::Hit: tone(1500, 1100, 0.07f, kSine, 0.13f * vol); break;
      case Snd::HitS: tone(2400, 3400, 0.07f, kSine, 0.12f * vol); tone(1200, 800, 0.1f, kTri, 0.06f * vol, 0.02f); break;
      case Snd::HitF: noiseTone(0.07f, kLow, 500, 0.22f * vol); tone(180, 110, 0.08f, kSine, 0.14f * vol); break;
      case Snd::Wall: noiseTone(0.04f, kBand, 2600, 0.1f * vol, 0, 1.5f); tone(900, 500, 0.04f, kSquare, 0.03f * vol); break;
      case Snd::Metal: noiseTone(0.05f, kBand, 3800, 0.12f * vol, 0, 3); tone(2200, 1500, 0.09f, kTri, 0.05f * vol); break;
      case Snd::Head: tone(2200, 1700, 0.09f, kTri, 0.16f * vol); break;
      case Snd::Kill: tone(600, 900, 0.2f, kSine, 0.14f * vol); tone(900, 1400, 0.25f, kSine, 0.12f * vol, 0.09f); break;
      case Snd::Pick: tone(700, 1100, 0.1f, kSine, 0.12f * vol); tone(1100, 1500, 0.1f, kSine, 0.1f * vol, 0.07f); break;
      case Snd::Empty: tone(220, 180, 0.06f, kSquare, 0.08f * vol); break;
      case Snd::Pad: tone(300, 900, 0.25f, kSaw, 0.08f * vol); break;
      case Snd::Swap: noiseTone(0.08f, kHigh, 1800, 0.1f * vol); tone(520, 380, 0.07f, kTri, 0.07f * vol); break;
      case Snd::ReloadOut: noiseTone(0.07f, kBand, 1500, 0.2f * vol); tone(300, 200, 0.06f, kSquare, 0.07f * vol); break;
      case Snd::ReloadIn: noiseTone(0.06f, kBand, 900, 0.22f * vol); tone(240, 160, 0.08f, kSquare, 0.1f * vol); break;
      case Snd::ReloadRack: noiseTone(0.05f, kHigh, 2200, 0.2f * vol); noiseTone(0.05f, kHigh, 1600, 0.2f * vol, 0.1f); tone(420, 260, 0.05f, kSquare, 0.07f * vol, 0.1f); break;
      case Snd::Shell: tone(480, 320, 0.05f, kSquare, 0.08f * vol); noiseTone(0.04f, kBand, 2400, 0.12f * vol); break;
      case Snd::Charge: tone(200, 1400, c.extra > 0 ? c.extra : 0.45f, kSaw, 0.07f * vol); break;
      case Snd::Vent: noiseTone(0.6f, kHigh, 2500, 0.18f * vol, 0, 0.5f, 6000); break;
      case Snd::Hurt: noiseTone(0.12f, kLow, 600, 0.25f * vol); break;
      case Snd::Beam: noiseTone(0.05f, kBand, 3000, 0.07f * vol, 0, 2); tone(180, 140, 0.05f, kSaw, 0.04f * vol); break;
      case Snd::UiMove: tone(1800, 2100, 0.035f, kSquare, 0.035f * vol); break;
      case Snd::UiOk: tone(700, 740, 0.07f, kTri, 0.07f * vol); tone(1050, 1100, 0.12f, kTri, 0.07f * vol, 0.06f); noiseTone(0.03f, kHigh, 4000, 0.04f * vol); break;
      case Snd::UiBack: tone(900, 520, 0.12f, kTri, 0.07f * vol); break;
      case Snd::UiTab: noiseTone(0.03f, kBand, 2400, 0.06f * vol, 0, 1.2f); tone(520, 480, 0.03f, kSine, 0.04f * vol); break;
      default: tone(300, 300, 0.08f, kSine, 0.1f * vol); break;
    }
  }

  // ---- mezcla ----
  /// Suma una voz en bus/eco/post (n muestras). Devuelve false si terminó.
  bool mixVoice(Voice& v, float* bus, float* echo, float* post, int n, float mvol) {
    int i = 0;
    if (v.delay > 0) { const int d = std::min(v.delay, n); v.delay -= d; i = d; if (i >= n) return true; }
    for (; i < n; ++i) {
      float s;
      if (v.type == 0) {
        const int ip = (int)v.pos, len = (int)v.smp->d.size();
        if (ip >= len - 1) return false;
        const float fr = (float)(v.pos - ip);
        s = (v.smp->d[(size_t)ip] * (1 - fr) + v.smp->d[(size_t)ip + 1] * fr) * v.g;
        v.pos += v.rate;
      } else {
        if (v.life-- <= 0) return false;
        float o;
        if (v.type == 1) {
          const float dt = std::min(0.45f, v.f / kSr);
          switch (v.wave) {
            case kSine: o = std::sin(2 * kPiA * v.phase); break;
            case kSquare: { o = v.phase < 0.5f ? 1.0f : -1.0f; o += polyBlep(v.phase, dt); float p2 = v.phase + 0.5f; if (p2 >= 1) p2 -= 1; o -= polyBlep(p2, dt); break; }
            case kSaw: o = 2 * v.phase - 1 - polyBlep(v.phase, dt); break;
            default: o = 4 * std::fabs(v.phase - 0.5f) - 1; o = -o; break;  // triángulo (fase 0 en 0)
          }
          v.phase += v.f / kSr; if (v.phase >= 1) v.phase -= 1;
        } else {
          if (v.ctl-- <= 0) { v.ctl = kCtl - 1; if (v.fLeft > 0) v.bq.set(v.ftype, v.f, v.q); }
          o = v.bq.run(noise[(size_t)v.noisePos]);
          if (++v.noisePos >= (int)noise.size()) v.noisePos = 0;
        }
        if (v.fLeft > 0) { v.f *= v.fk; --v.fLeft; }
        // envolvente
        if (v.attLeft > 0) { v.g += v.inc; --v.attLeft; }
        else if (v.decLeft > 0) { v.g *= v.ek; --v.decLeft; }
        s = o * v.g;
      }
      s *= mvol;
      if (v.post) post[i] += s;
      else { if (v.dry) bus[i] += s; if (v.echo > 0) echo[i] += s * v.echo; }
    }
    return true;
  }

  void drain() {
    Cmd local[kMaxCmds]; int n = 0; bool fl = false;
    { std::lock_guard<std::mutex> lk(mu); n = nCmds; if (n) std::memcpy(local, cmds, sizeof(Cmd) * (size_t)n); nCmds = 0; fl = flushReq; flushReq = false; }
    if (fl) { for (auto& v : vox) v.on = false; std::fill(dl.begin(), dl.end(), 0.0f); ringOn = false; lp.set(kLow, 22000, 0.5f); }
    for (int i = 0; i < n; ++i) doPlay(local[i]);
  }

  void render(float* out, int frames, float vtarget) {
    drain();
    int done = 0;
    while (done < frames) {
      const int n = std::min(kBlock, frames - done);
      float bus[kBlock], echo[kBlock], post[kBlock];
      std::memset(bus, 0, sizeof(float) * (size_t)n); std::memset(echo, 0, sizeof(float) * (size_t)n); std::memset(post, 0, sizeof(float) * (size_t)n);
      mv += (vtarget - mv) * 0.2f;  // suaviza los cambios de volumen
      for (auto& v : vox) if (v.on && !mixVoice(v, bus, echo, post, n, mv)) v.on = false;
      for (int i = 0; i < n; ++i) {
        // eco compartido: retardo 0,13 s, realimentación 0,32 con pasa-bajos 2200 Hz en el lazo
        const float d = dl[(size_t)dlW];
        const float e = echoLp.run(d);
        dl[(size_t)dlW] = echo[i] + 0.32f * e;
        if (++dlW >= dlLen) dlW = 0;
        float x = bus[i] + e;
        if ((i & (kCtl - 1)) == 0) {  // pasa-bajos maestro: zumbido de oídos
          if (ringOn) {
            const float t = (float)ringT / (float)ringN;
            lp.set(kLow, ringT >= ringN ? 22000.0f : ringF0 * std::pow(22000.0f / ringF0, t), 0.5f);
            ringT += kCtl; if (ringT >= ringN + kCtl) { ringOn = false; lp.set(kLow, 22000, 0.5f); }
          }
        }
        x = lp.run(x) + post[i];
        // compresor: detector de pico instantáneo, ganancia con ataque 3 ms / relajación 220 ms y 6 ms de anticipación (la señal va retrasada)
        const float a = std::fabs(x);
        env = a > env ? a : env * 0.9997f;
        la[(size_t)laW] = x; const float xd = la[(size_t)((laW + 1) % kLook)]; laW = (laW + 1) % kLook;
        if (ctl-- <= 0) {
          ctl = kCtl - 1;
          const float lv = std::max(env, 1e-5f);
          gainTarget = std::min(1.0f, saturate(lv) / lv) * cMakeup;
          const float coef = gainTarget < gain ? cAtt : cRel;
          gainStep = (gainTarget - gain) * coef / (float)kCtl;
        }
        gain += gainStep;
        x = xd;
        float y = x * gain * 1.15f;
        // limitador final: ganancia instantánea hacia abajo, recuperación en ~50 ms; nunca pasa de 0,98
        const float need = std::fabs(y) > 0.98f ? 0.98f / std::fabs(y) : 1.0f;
        if (need < limG) limG = need; else limG += (1.0f - limG) * 0.0004f;
        y *= limG;
        if (!(y == y)) { y = 0; env = 0; gain = 1; limG = 1; lp.z1 = lp.z2 = echoLp.z1 = echoLp.z2 = 0; }
        y = std::min(0.98f, std::max(-0.98f, y));
        out[(size_t)(done + i) * 2] = y; out[(size_t)(done + i) * 2 + 1] = y;
      }
      lp.clean(); echoLp.clean();
      done += n;
    }
  }
};

ShotProf shotProf(const WeaponDef& w, bool supp) {
  ShotProf p;
  if (supp) { p.sfx = sfxIndex("suppressed"); p.f0 = 900; p.f1 = 140; p.dur = 0.08f; p.vol = 0.1f; p.thump = false; p.wave = kSquare; p.punchKey = punchIndex("suppressed"); return p; }
  p.sfx = w.sndSfx.empty() ? -1 : sfxIndex(w.sndSfx);
  p.f0 = w.sndF0; p.f1 = w.sndF1; p.dur = w.sndDur; p.vol = w.sndVol; p.thump = w.sndThump; p.wave = waveIndex(w.sndWave);
  p.punchKey = w.sndSfx.empty() ? 0 : punchIndex(w.sndSfx);
  return p;
}

Mixer::Mixer() : p_(new Impl) {}
Mixer::~Mixer() { delete p_; }

float Mixer::sampleSeconds(int idx) const { return idx >= 0 && idx < kNumSfx ? (float)p_->samples[idx].d.size() / kSr : 0.0f; }

int Mixer::loadSamples() {
  int ok = 0;
  for (int i = 0; i < kNumSfx; ++i) {
    std::vector<uint8_t> bytes;
    p_->samples[i].d.clear();
    if (!assetRead(std::string("sfx/") + kSfxNames[i] + ".mp3", bytes) || bytes.empty()) continue;
    mp3dec_t dec; mp3dec_file_info_t info;
    std::memset(&info, 0, sizeof(info));
    mp3dec_init(&dec);
    if (mp3dec_load_buf(&dec, bytes.data(), bytes.size(), &info, nullptr, nullptr) != 0 || !info.buffer || info.samples == 0 || info.channels < 1 || info.hz < 8000) { std::free(info.buffer); continue; }
    const size_t frames = info.samples / (size_t)info.channels;
    std::vector<float> mono(frames);
    for (size_t f = 0; f < frames; ++f) {  // mezcla a mono
      float s = 0;
      for (int c = 0; c < info.channels; ++c) s += (float)info.buffer[f * (size_t)info.channels + (size_t)c];
      mono[f] = s / ((float)info.channels * 32768.0f);
    }
    const int hz = info.hz;
    std::free(info.buffer);
    if (hz == kAudioRate) p_->samples[i].d = std::move(mono);
    else {  // remuestreo lineal a 48 kHz
      const size_t outN = (size_t)((double)frames * (double)kAudioRate / (double)hz);
      std::vector<float>& d = p_->samples[i].d; d.resize(outN + 1);
      for (size_t k = 0; k < outN; ++k) {
        const double sp = (double)k * (double)hz / (double)kAudioRate; const size_t i0 = (size_t)sp; const float fr = (float)(sp - (double)i0);
        const float a = mono[std::min(i0, frames - 1)], b = mono[std::min(i0 + 1, frames - 1)];
        d[k] = a + (b - a) * fr;
      }
      d[outN] = d[outN ? outN - 1 : 0];
    }
    ++ok;
  }
  nLoaded_ = ok;
  p_->loaded.store(true);
  return ok;
}

void Mixer::setVolume(float v) { vol_.store(std::min(1.0f, std::max(0.0f, v))); }

void Mixer::play(Snd kind, float vol, const ShotProf* prof, float extra) {
  if (!enabled_.load() || vol < 0.03f) return;
  Cmd c; c.kind = kind; c.vol = vol; c.extra = extra;
  if (prof) { c.hasProf = true; c.prof = *prof; }
  std::lock_guard<std::mutex> lk(p_->mu);
  if (p_->nCmds < kMaxCmds) p_->cmds[p_->nCmds++] = c;
}

void Mixer::ring(float k) {
  if (!enabled_.load() || k < 0.05f) return;
  Cmd c; c.ring = true; c.vol = std::min(1.0f, k);
  std::lock_guard<std::mutex> lk(p_->mu);
  if (p_->nCmds < kMaxCmds) p_->cmds[p_->nCmds++] = c;
}

void Mixer::flush() {
  std::lock_guard<std::mutex> lk(p_->mu);
  p_->nCmds = 0; p_->flushReq = true;
}

void Mixer::render(float* out, int frames) { p_->render(out, frames, vol_.load()); }

Mixer& audio() {
  static Mixer m;
  return m;
}

}  // namespace av
