#include "controller.h"

#include <cmath>

namespace av {

/// Resuelve penetraciones con las tres esferas del cuerpo. Devuelve true si apoya en suelo.
static bool resolve(PlayerState& s, const ControllerParams& p, const CollisionWorld& w) {
  bool ground = false;
  const float r = p.radius;
  const float offs[3] = {r, p.height * 0.5f, p.height - r};
  Vec3 ns[8];
  for (int iter = 0; iter < 4; ++iter) {
    int total = 0;
    for (float o : offs) {
      Vec3 c{s.pos.x, s.pos.y + o, s.pos.z};
      Vec3 before = c;
      int n = w.pushOutSphere(c, r, ns, 8);
      if (!n) continue;
      total += n;
      s.pos += c - before;
      for (int i = 0; i < n && i < 8; ++i) {
        const Vec3& nn = ns[i];
        if (nn.y > 0.55f) { ground = true; if (s.vel.y < 0) s.vel.y = 0; }
        else if (nn.y < -0.55f) { if (s.vel.y > 0) s.vel.y = 0; }
        float vn = dot(s.vel, nn);
        if (vn < 0 && nn.y <= 0.55f) s.vel -= nn * vn;  // desliza por paredes
      }
    }
    if (!total) break;
  }
  return ground;
}

void controllerStep(PlayerState& s, const ControllerParams& p, const CollisionWorld& w, float dt, float fwd, float right, bool jump) {
  float sy = std::sin(s.yaw), cy = std::cos(s.yaw);
  Vec3 f{-sy, 0, -cy}, r{cy, 0, -sy};
  controllerStepWish(s, p, w, dt, f * fwd + r * right, jump);
}

void controllerStepWish(PlayerState& s, const ControllerParams& p, const CollisionWorld& w, float dt, const Vec3& wishIn, bool jump) {
  Vec3 wish = wishIn;
  float wl = length(wish);
  if (wl > 1) wish = wish * (1.0f / wl);
  Vec3 target = wish * p.speed;
  float a = (s.grounded ? p.groundAccel : p.airAccel) * dt;
  Vec3 dv{target.x - s.vel.x, 0, target.z - s.vel.z};
  float dl = length(dv);
  if (dl > a) dv = dv * (a / dl);
  s.vel.x += dv.x; s.vel.z += dv.z;

  if (jump && s.grounded) { s.vel.y = p.jumpSpeed; s.grounded = false; }
  s.vel.y -= p.gravity * dt;
  if (s.vel.y < -50) s.vel.y = -50;

  const bool wasGrounded = s.grounded;
  s.pos += s.vel * dt;
  s.grounded = resolve(s, p, w);
  if (!s.grounded && wasGrounded && s.vel.y <= 0) {  // pegado al suelo al bajar rampas
    PlayerState t = s;
    t.pos.y -= p.snapDown;
    if (resolve(t, p, w)) { s = t; s.grounded = true; }
  }
}

}  // namespace av
