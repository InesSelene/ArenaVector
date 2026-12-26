#include "fx.h"

#include <algorithm>
#include <cmath>

namespace av {

void Fx::clear() {
  for (auto& t : tr_) t.on = false;
  for (auto& t : dc_) t.on = false;
  for (auto& t : sp_) t.on = false;
  for (auto& t : gl_) t.on = false;
  for (auto& t : bm_) t.on = false;
  for (auto& t : nums_) t.on = false;
}

void Fx::tracer(const Vec3& a, const Vec3& b, const Vec3& col, float width, float life) {
  Tracer& t = tr_[trN_++ % kTracers];
  t = Tracer{a, b, col, width, life, 0, true};
}

void Fx::bullet(const Vec3& a, const Vec3& b, float width) {
  Tracer& t = tr_[trN_++ % kTracers];
  t = Tracer{a, b, {1.0f, 0.78f, 0.45f}, width, length(b - a) / kBulletSpeed + 0.02f, 0, true, true};
}

void Fx::spark(const Vec3& p, const Vec3& v, const Vec3& col, float life, float size) {
  Spark& s = sp_[spN_++ % kSparks];
  s = Spark{p, v, col, 0, life, size, true};
}

void Fx::glow(const Vec3& p, const Vec3& col, float life, float size) {
  Glow& g = gl_[glN_++ % kGlows];
  g = Glow{p, col, 0, life, size, true};
}

void Fx::impact(const Vec3& p, const Vec3& n, const Vec3& col, int spark_, bool decal) {
  if (decal) {
    Decal& d = dc_[dcN_++ % kDecals];
    d = Decal{p, n, 0, 0.05f + rng_.uni() * 0.04f, true};
  }
  for (int i = 0; i < spark_; ++i) {
    const Vec3 r{rng_.uni() - 0.5f, rng_.uni() - 0.2f, rng_.uni() - 0.5f};
    spark(p + n * 0.02f, (n * 2.2f + r * 3.0f) * (0.6f + rng_.uni() * 0.8f), col, 0.18f + rng_.uni() * 0.16f, 0.022f);
  }
  glow(p + n * 0.03f, col, 0.07f, 0.1f);
}

void Fx::hitSpark(const Vec3& p, const Vec3& back, const Vec3& col, int spark_) {
  for (int i = 0; i < spark_; ++i) {
    const Vec3 r{rng_.uni() - 0.5f, rng_.uni() - 0.2f, rng_.uni() - 0.5f};
    spark(p, (back * 2.0f + r * 3.5f) * (0.6f + rng_.uni() * 0.8f), col, 0.2f + rng_.uni() * 0.2f, 0.03f);
  }
  glow(p, col, 0.1f, 0.22f);
}

void Fx::boom(const Vec3& c, float radius) {
  Boom& b = bm_[bmN_++ % kBooms];
  b = Boom{c, 0, radius, true};
  for (int i = 0; i < 28; ++i) {
    Vec3 r{rng_.uni() - 0.5f, rng_.uni() * 0.8f, rng_.uni() - 0.5f};
    r = normalize(r);
    spark(c, r * (4.0f + rng_.uni() * 7.0f), {1.0f, 0.55f + rng_.uni() * 0.3f, 0.2f}, 0.35f + rng_.uni() * 0.35f, 0.05f);
  }
}

void Fx::damageNumber(const Vec3& p, float value, bool head) {
  nums_[numN_++ % kNums] = DmgNum{p, value, 0, head, true};
}

void Fx::update(float dt) {
  for (auto& t : tr_) if (t.on && (t.t += dt) >= t.life) t.on = false;
  for (auto& d : dc_) if (d.on && (d.t += dt) >= 9.0f) d.on = false;
  for (auto& s : sp_) {
    if (!s.on) continue;
    s.t += dt;
    if (s.t >= s.life) { s.on = false; continue; }
    s.v.y -= 9.0f * dt;
    s.p += s.v * dt;
  }
  for (auto& g : gl_) if (g.on && (g.t += dt) >= g.life) g.on = false;
  for (auto& b : bm_) if (b.on && (b.t += dt) >= 0.5f) b.on = false;
  for (auto& n : nums_) if (n.on && (n.t += dt) >= 0.9f) n.on = false;
}

// Disco/abanico alrededor de c en el plano (R,U): centro con alfa `a0`, borde con alfa `a1`.
static void fan(Renderer& r, bool add, const Vec3& c, const Vec3& R, const Vec3& U, float rad, int n, const Vec3& colC, float a0, const Vec3& colE, float a1) {
  for (int i = 0; i < n; ++i) {
    const float t0 = 2 * kPi * (float)i / (float)n, t1 = 2 * kPi * (float)(i + 1) / (float)n;
    r.fxVertex(add, c, colC.x, colC.y, colC.z, a0);
    r.fxVertex(add, c + (R * std::cos(t0) + U * std::sin(t0)) * rad, colE.x, colE.y, colE.z, a1);
    r.fxVertex(add, c + (R * std::cos(t1) + U * std::sin(t1)) * rad, colE.x, colE.y, colE.z, a1);
  }
}

void Fx::draw(Renderer& r, const Vec3& eye) {
  const Vec3 R = r.camRight(), U = r.camUp();
  // marcas de impacto: hexágono oscuro y suave pegado a la pared (separado según la distancia para evitar parpadeo de profundidad)
  for (const auto& d : dc_) {
    if (!d.on) continue;
    const float dist = length(d.p - eye), fade = d.t > 7.0f ? 1.0f - (d.t - 7.0f) / 2.0f : 1.0f;
    Vec3 t1 = std::fabs(d.n.y) > 0.9f ? Vec3{1, 0, 0} : normalize(cross(Vec3{0, 1, 0}, d.n));
    Vec3 t2 = cross(d.n, t1);
    fan(r, false, d.p + d.n * (0.012f + dist * 0.0004f), t1, t2, d.size, 6, {0.02f, 0.02f, 0.025f}, 0.75f * fade, {0.02f, 0.02f, 0.025f}, 0.0f);
  }
  // trazadores: cinta orientada a la cámara; el grosor mínimo crece con la distancia
  for (const auto& t : tr_) {
    if (!t.on) continue;
    const Vec3 ab = t.b - t.a;
    const float len = length(ab);
    if (len < 0.05f) continue;
    const Vec3 dir = ab * (1.0f / len);
    Vec3 pa = t.a, pb = t.b;
    float aTail, aHead;
    if (t.streak) {  // trazo corto (2.5 m) que avanza a kBulletSpeed
      const float head = std::min(len, t.t * kBulletSpeed), tail = std::max(0.0f, head - 2.5f);
      if (head - tail < 0.05f) continue;
      pa = t.a + dir * tail; pb = t.a + dir * head;
      aTail = 0.0f; aHead = head >= len ? 0.0f : 0.75f;
    } else {
      const float f = 1.0f - t.t / t.life;
      aTail = 0.2f * f; aHead = 0.8f * f;
    }
    const Vec3 mid = (pa + pb) * 0.5f;
    Vec3 side = cross(dir, mid - eye);
    if (length(side) < 1e-5f) continue;
    side = normalize(side);
    const float grow = t.streak ? 0.0012f : 0.002f;
    const float wa = std::max(t.width, length(pa - eye) * grow) * 0.5f, wb = std::max(t.width, length(pb - eye) * grow) * 0.5f;
    const Vec3 c = t.col, w{c.x * 0.5f + 0.5f, c.y * 0.5f + 0.5f, c.z * 0.5f + 0.5f};
    r.fxVertex(true, pa + side * wa, c.x, c.y, c.z, aTail); r.fxVertex(true, pa - side * wa, c.x, c.y, c.z, aTail); r.fxVertex(true, pb + side * wb, w.x, w.y, w.z, aHead);
    r.fxVertex(true, pb + side * wb, w.x, w.y, w.z, aHead); r.fxVertex(true, pa - side * wa, c.x, c.y, c.z, aTail); r.fxVertex(true, pb - side * wb, w.x, w.y, w.z, aHead);
  }
  // chispas: cuadrados orientados a la cámara
  for (const auto& s : sp_) {
    if (!s.on) continue;
    const float f = 1.0f - s.t / s.life, sz = std::max(s.size, length(s.p - eye) * 0.004f) * (0.5f + 0.5f * f);
    const Vec3 a = R * sz, b = U * sz;
    const float al = std::min(1.0f, f * 1.6f);
    r.fxVertex(true, s.p - a - b, s.col.x, s.col.y, s.col.z, al); r.fxVertex(true, s.p + a - b, s.col.x, s.col.y, s.col.z, al); r.fxVertex(true, s.p + a + b, 1, 1, 0.9f, al);
    r.fxVertex(true, s.p - a - b, s.col.x, s.col.y, s.col.z, al); r.fxVertex(true, s.p + a + b, 1, 1, 0.9f, al); r.fxVertex(true, s.p - a + b, s.col.x, s.col.y, s.col.z, al);
  }
  for (const auto& g : gl_) {
    if (!g.on) continue;
    const float f = 1.0f - g.t / g.life;
    fan(r, true, g.p, R, U, g.size * (1.2f - 0.4f * f), 8, {1, 1, 1}, f, g.col, 0.0f);
  }
  for (const auto& b : bm_) {
    if (!b.on) continue;
    const float f = b.t / 0.5f, rad = b.radius * (0.18f + 0.5f * std::sqrt(f)), a = 1.0f - f;
    fan(r, true, b.p, R, U, rad, 14, {1.0f, 0.9f, 0.6f}, a, {1.0f, 0.35f, 0.08f}, 0.0f);
    fan(r, true, b.p, R, U, rad * 0.45f, 10, {1, 1, 1}, a, {1.0f, 0.7f, 0.3f}, a * 0.2f);
  }
}

}  // namespace av
