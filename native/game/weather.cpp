#include "weather.h"

#include "weapon.h"

#include <algorithm>
#include <cmath>

namespace av {

Weather::Weather() {
  Rng rng;
  rng.s = 0x9e3779b9u;
  for (P& p : p_) { p.a = rng.uni(); p.b = rng.uni(); p.c = rng.uni(); p.spd = rng.uni(); p.size = rng.uni(); p.var = rng.uni(); }
}

static inline float wrap(float v, float w) { return v - std::floor(v / w) * w; }

void Weather::draw(Renderer& r, const Vec3& eye, float time, const std::string& kind, float intensity, int maxCount) {
  if (kind.empty() || intensity <= 0.01f) return;
  const bool rain = kind == "rain", snow = kind == "snow";
  const int n = std::min(kMax, std::min(maxCount, (int)std::lround((float)maxCount * intensity)));
  // caja que sigue a la cámara (como el emisor de ambience.js)
  const float W = rain ? 32.0f : 36.0f, H = rain ? 12.0f : 10.0f, y0 = eye.y - (rain ? 3.0f : 3.5f);
  const Vec3 R = r.camRight(), U = r.camUp();
  for (int i = 0; i < n; ++i) {
    const P& q = p_[i];
    float vx, vy, vz, size, len;
    if (rain) { vy = -(18.0f + q.spd * 4.0f); vz = 0.15f; size = 0.018f + q.size * 0.01f; len = 0.4f + q.size * 0.3f; vx = -0.6f + q.var * 1.2f; }
    else if (snow) { vx = -0.8f + q.var * 1.6f; vy = -(1.2f + q.spd * 0.6f); vz = -0.6f + q.size * 1.4f; size = 0.045f + q.size * 0.05f; len = 0; }
    else { vx = -0.8f + q.var * 1.6f; vy = -(0.4f + q.spd * 0.5f); vz = -0.6f + q.size * 1.4f; size = 0.04f + q.size * 0.04f; len = 0; }
    float x = eye.x + wrap(q.a * W + vx * time - eye.x + W * 0.5f, W) - W * 0.5f;
    float y = y0 + wrap(q.b * H + vy * time - y0, H);
    float z = eye.z + wrap(q.c * W + vz * time - eye.z + W * 0.5f, W) - W * 0.5f;
    if (!rain) { x += std::sin(time * 0.9f + q.a * 40.0f) * 0.35f; z += std::cos(time * 0.7f + q.c * 40.0f) * 0.35f; }
    const Vec3 p{x, y, z};
    float cr, cg, cb, ca;
    if (rain) { cr = 0.75f; cg = 0.82f; cb = 0.95f; ca = 0.38f; }
    else if (snow) { cr = 1.0f; cg = 1.0f; cb = 1.0f; ca = 0.85f; }
    else { const float m = q.var; cr = 0.35f + 0.65f * m; cg = 0.33f + 0.22f * m; cb = 0.32f - 0.07f * m; ca = 0.8f; }
    const float d = length(p - eye);
    ca *= clampf((W * 0.5f - d) / 5.0f, 0, 1);  // se desvanece en el borde de la caja
    if (ca <= 0.01f) continue;
    if (rain) {  // trazo estirado según la caída
      const Vec3 dir = normalize(Vec3{vx, vy, vz});
      const Vec3 side = normalize(cross(dir, p - eye)) * size;
      const Vec3 a = p, b = p - dir * len;
      r.fxVertex(false, a - side, cr, cg, cb, ca); r.fxVertex(false, a + side, cr, cg, cb, ca); r.fxVertex(false, b + side, cr, cg, cb, 0);
      r.fxVertex(false, a - side, cr, cg, cb, ca); r.fxVertex(false, b + side, cr, cg, cb, 0); r.fxVertex(false, b - side, cr, cg, cb, 0);
    } else {
      // mancha suave: 4 triángulos con el centro opaco y las puntas transparentes (sin textura)
      const Vec3 rr = R * (size * 1.7f), uu = U * (size * 1.7f);
      const Vec3 c0 = p - rr, c1 = p + uu, c2 = p + rr, c3 = p - uu;
      const Vec3 e[4] = {c0, c1, c2, c3};
      for (int k = 0; k < 4; ++k) {
        r.fxVertex(false, p, cr, cg, cb, ca);
        r.fxVertex(false, e[k], cr, cg, cb, 0);
        r.fxVertex(false, e[(k + 1) & 3], cr, cg, cb, 0);
      }
    }
  }
}

}  // namespace av
