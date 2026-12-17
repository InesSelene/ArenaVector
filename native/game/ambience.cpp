#include "ambience.h"

#include <algorithm>
#include <cmath>

namespace av {

namespace {
float lerpf(float a, float b, float t) { return a + (b - a) * t; }
float sstep(float a, float b, float x) { const float t = clampf((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3 - 2 * t); }
Vec3 mixv(const Vec3& a, const Vec3& b, float k) { return {lerpf(a.x, b.x, k), lerpf(a.y, b.y, k), lerpf(a.z, b.z, k)}; }
Vec3 mulv(const Vec3& a, const Vec3& b, float k = 1) { return {a.x * b.x * k, a.y * b.y * k, a.z * b.z * k}; }
// hash entero como en ambience.js (Math.imul con enteros de 32 bits)
float hash01(uint32_t x) {
  x = (x ^ (x >> 16)) * 0x45d9f3bu;
  x = (x ^ (x >> 16)) * 0x45d9f3bu;
  return (float)((x ^ (x >> 16)) & 0xffffffffu) / 4294967296.0f;
}
const Vec3 kNVC{0.45f, 1, 0.55f}, kDusk{1, 0.72f, 0.52f}, kNight{0.5f, 0.62f, 1}, kSkyDusk{1, 0.6f, 0.46f}, kSkyNight{0.16f, 0.2f, 0.36f};
}  // namespace

void Ambience::init(const MapData& map, float phase, uint32_t seed) {
  map_ = &map;
  phase0_ = phase - std::floor(phase);
  seed_ = seed;
  t_ = 0; nv_ = 0; forced_.clear();
  totalW_ = 0;
  for (const WeatherDef& w : map.amb.weathers) totalW_ += w.weight;
  look_ = Look{};
  look_.env = map.env;
  apply(1.0f);
}

Ambience::State Ambience::stateAt(float t) const {
  State s;
  const MapAmb& A = map_->amb;
  const float day = A.daySeconds > 1 ? A.daySeconds : 300.0f;
  s.p = std::fmod(phase0_ + t / day, 1.0f);
  const float elev = std::cos(s.p * 2 * kPi);  // 1 mediodía, -1 medianoche
  s.night = sstep(0.05f, -0.45f, elev);
  s.dusk = std::max(0.0f, 1 - std::fabs(elev - 0.05f) / 0.4f);
  const auto& list = A.weathers;
  if (list.empty() || totalW_ <= 0) return s;
  auto pick = [&](int i) -> const WeatherDef* {
    float r = hash01(seed_ + (uint32_t)(i * 7919)) * totalW_;
    for (const WeatherDef& w : list) { if (r < w.weight) return &w; r -= w.weight; }
    return &list.back();
  };
  const float seconds = A.weatherSeconds > 1 ? A.weatherSeconds : 70.0f;
  const int seg = (int)std::floor(t / seconds);
  const float into = t - (float)seg * seconds;
  const WeatherDef *cur = pick(seg), *prev = pick(seg - 1);
  const float f = sstep(0, 8, into);  // en los primeros 8 s se apaga el clima anterior y se enciende el nuevo
  s.w = cur; s.wi = 1;
  if (prev != cur) { if (f < 0.5f) { s.w = prev; s.wi = 1 - f * 2; } else s.wi = f * 2 - 1; }
  if (s.w->key == "clear") s.wi = 0;
  return s;
}

void Ambience::apply(float step) {
  const MapEnv& b = map_->env;
  State s = stateAt(t_);
  static const WeatherDef kClear{};
  const WeatherDef* W = s.w ? s.w : &kClear;
  float wi = s.wi;
  if (!forced_.empty()) {  // clima fijo (capturas, pruebas): el del mapa si existe, y si no despejado
    W = &kClear;
    for (const WeatherDef& w : map_->amb.weathers) if (w.key == forced_) W = &w;
    wi = forced_ == "clear" ? 0.0f : 1.0f;
  }
  phase_ = s.p; night_ = s.night;
  const Vec3 one{1, 1, 1};
  const Vec3 tint = mixv(mixv(one, kDusk, s.dusk * (1 - s.night)), kNight, s.night);
  const float k = lerpf(1, 0.3f, s.night) * lerpf(1, 0.88f, s.dusk) * lerpf(1, W->k, wi);
  // visión nocturna: se enciende sola cuando la escena queda muy oscura, con histéresis
  const float dark = k * (b.hemiInt + b.sunInt * 0.5f);
  const float want = dark < 0.42f ? 1.0f : (dark > 0.52f ? 0.0f : (nv_ > 0.5f ? 1.0f : 0.0f));
  nv_ += (want - nv_) * std::min(1.0f, step * 2.5f);
  const float g = W->gray * wi;
  const Vec3 wt = mixv(one, W->tint, wi);
  MapEnv& o = look_.env;
  const float hi = b.hemiInt * k + nv_ * 0.9f;
  o.hemiSky = mixv(mulv(b.hemiDiff, tint), kNVC, nv_ * 0.8f) * hi;
  o.hemiGround = mixv(mulv(b.hemiGnd, tint), kNVC * 0.5f, nv_ * 0.8f) * hi;
  const float si = b.sunInt * k * lerpf(1, W->key == "snow" ? 1.0f : 0.6f, wi) * (1 - s.night * 0.7f);
  o.sunColor = mulv(b.sunDiff, tint) * si;
  o.sunDir = b.sunDir;
  auto fogT = [&](const Vec3& c) {
    const Vec3 x = mulv(c, tint, std::max(k, 0.2f));
    const float l = (x.x + x.y + x.z) / 3.0f;
    return Vec3{lerpf(x.x, l, g) * wt.x, lerpf(x.y, l, g) * wt.y, lerpf(x.z, l, g) * wt.z};
  };
  o.fog = mixv(fogT(b.fog), {0.05f, 0.16f, 0.07f}, nv_ * 0.85f);
  o.density = b.density * lerpf(1, W->fog, wi) * (1 - nv_ * 0.35f);
  o.clear = mixv(fogT(b.clear), {0.04f, 0.12f, 0.05f}, nv_ * 0.85f);
  look_.emitTint = mulv(tint, one, std::max(k, 0.3f));
  {  // cielo
    const Vec3 st = mixv(mixv(one, kSkyDusk, s.dusk * (1 - s.night)), kSkyNight, s.night);
    const float f = 1 - g * 0.8f, l = (st.x + st.y + st.z) / 3.0f;
    const Vec3 c{lerpf(l * 0.8f, st.x, f) * wt.x, lerpf(l * 0.8f, st.y, f) * wt.y, lerpf(l * 0.8f, st.z, f) * wt.z};
    look_.skyTint = mixv(c, {0.3f, 0.75f, 0.35f}, nv_ * 0.6f);
  }
  look_.nv = nv_;
  fx_ = wi > 0 ? W->fx : std::string();
  fxI_ = wi;
  wkey_ = W->key;
}

void Ambience::update(float dt) {
  t_ += dt;
  apply(dt);
}

}  // namespace av
