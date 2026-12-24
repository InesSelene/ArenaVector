// Granadas (port de client/src/game/grenade.js y Game.js: throwGrenade/tickGrenades). Reserva fija, sin asignaciones.
// Gravedad 19, mecha de 1,8 s, rebotan y ruedan contra el mapa, explotan a 6 m con daño 115*(1-d/6)+10 si hay visión.
#include <cmath>

#include "game.h"
#include "viewmodel.h"

namespace av {

namespace {
constexpr float kGravity = 19.0f, kFuse = 1.8f, kBlast = 6.0f;
}

void Game::throwGrenade(int owner, const Vec3& o, const Vec3& v) {
  throwGrenadeImpl(owner, o, v);
  if (nrole_ == NetRole::Off || !nStarted_) return;
  if (nrole_ == NetRole::Client && owner != kPlayerId) return;
  using nlohmann::json;
  auto r = [](float x) { return std::round(x * 100.0f) / 100.0f; };
  netSendAll(json{{"t", "gr"}, {"id", netNidOf(owner)}, {"o", json::array({r(o.x), r(o.y), r(-o.z)})}, {"v", json::array({r(v.x), r(v.y), r(-v.z)})}});
}

void Game::throwGrenadeImpl(int owner, const Vec3& o, const Vec3& v) {
  Grenade* slot = &gren_[0];
  for (Grenade& g : gren_) if (!g.on) { slot = &g; break; }  // reserva llena: reutiliza la primera
  *slot = Grenade{};
  slot->on = true; slot->owner = owner; slot->pos = o; slot->vel = v; slot->t = kFuse;
  slot->w = {(rnd() - 0.5f) * 9.0f, (rnd() - 0.5f) * 4.0f, (rnd() - 0.5f) * 9.0f};
}

void Game::updateGrenades(float dt) {
  for (Grenade& g : gren_) {
    if (!g.on) continue;
    g.vel.y -= kGravity * dt;
    g.bt = std::max(0.0f, g.bt - dt);
    const Vec3 step = g.vel * dt;
    const float L = length(step);
    float wd;
    Vec3 n;
    bool hit = false;
    if (L > 1e-6f) hit = world_.raycast(g.pos, step * (1.0f / L), L + 0.1f, wd, n);
    if (hit) {
      const float vn = dot(g.vel, n);
      g.pos = g.pos + step * (1.0f / L) * wd + n * 0.1f;
      if (std::fabs(vn) > 2.5f && g.bt <= 0) { g.bt = 0.08f; audio().play(Snd::GrBounce, std::min(1.0f, std::fabs(vn) / 10.0f) * volAt(g.pos) * 1.6f); }
      if (n.y > 0.6f && std::fabs(vn) < 1.6f) { g.vel = g.vel - n * vn; g.ground = true; }  // se queda en el suelo y rueda
      else {
        g.vel = (g.vel - n * (2.0f * vn)) * 0.5f;
        g.vel.x *= 0.85f; g.vel.z *= 0.85f; g.ground = false;
        g.w = g.w * 0.7f;
      }
    } else { g.pos += step; g.ground = false; }
    if (g.ground) {
      const float k = std::exp(-dt * 2.6f);
      g.vel.x *= k; g.vel.z *= k;
      g.w = {g.vel.z / 0.075f, 0, -g.vel.x / 0.075f};
    }
    g.rot += g.w * dt;
    g.t -= dt;
    g.ph += dt * (3.0f + std::max(0.0f, 1.8f - g.t) * 9.0f) * 6.2832f;  // parpadeo cada vez más rápido
    if (g.t <= 0) { g.on = false; explodeGrenade(g); }
  }
}

void Game::explodeGrenade(const Grenade& g) {
  const Vec3 c = g.pos;
  boomFx(c, kBlast);
  for (int a = 0; a < actorCount(); ++a) {
    if (!actorAlive(a) || friends(g.owner, a)) continue;
    const Vec3 ap = actorPos(a), tp{ap.x, ap.y + 1.0f, ap.z};
    const float d = length(tp - c);
    if (d >= kBlast) continue;
    if (d > 0.5f && los(c, tp) == false) continue;
    const float dmg = 115.0f * (1.0f - d / kBlast) + 10.0f;
    if (g.owner == kPlayerId && a != kPlayerId) { hitT_ = 0.13f; hitHead_ = false; fx_.damageNumber({ap.x, ap.y + 1.9f, ap.z}, dmg, false); }
    damageActor(a, dmg, g.owner, false, c, "granada");
  }
  for (int i = 0; i < (int)dummies_.size(); ++i) {
    const Dummy& m = dummies_[(size_t)i];
    if (m.dead) continue;
    const float d = length(m.chest() - c);
    if (d < kBlast && (d < 0.5f || los(c, m.chest()))) damageDummy(i, 115.0f * (1.0f - d / kBlast) + 10.0f, false);
  }
}

/// Un bot lanza hacia `tgt` (arco calculado como en bots.js: ángulo para alcanzar la distancia con V = 17 m/s y error de +-1,5 m).
bool Game::botThrowGrenade(Bot& b, int id, const Vec3& tgt, float, const Vec3& eye) {
  const float dx = tgt.x - eye.x, dz = tgt.z - eye.z;
  {  // no lanzar con una pared pegada delante: la granada rebotaría contra el propio bot
    const float l0 = std::hypot(dx, dz) > 1e-4f ? std::hypot(dx, dz) : 1.0f;
    if (world_.raycast(eye, normalize(Vec3{dx / l0, 0.45f, dz / l0}), 5.0f) >= 0) return false;
  }
  --b.grens;
  const float d = std::hypot(dx, dz) + (rnd() - 0.5f) * 3.0f, V = 17.0f;
  const float th = 0.5f * std::asin(std::min(0.98f, d * 19.0f / (V * V)));
  const float len = std::hypot(dx, dz) > 1e-4f ? std::hypot(dx, dz) : 1.0f, hx = dx / len, hz = dz / len;
  const Vec3 v{hx * std::cos(th) * V, std::sin(th) * V + 1.0f, hz * std::cos(th) * V};
  throwGrenade(id, {eye.x + hx * 0.6f, eye.y, eye.z + hz * 0.6f}, v);
  return true;
}

void Game::drawGrenades(const Vec3& eye, const Vec3& fwd) {
  for (const Grenade& g : gren_) {
    if (!g.on) continue;
    const Vec3 dv = g.pos - eye;
    if (dot(dv, dv) > 80.0f * 80.0f || dot(dv, fwd) < -2.0f) continue;
    const Mat4 M = makeTRS(g.pos, g.rot.x, g.rot.y, g.rot.z, 1.0f);
    renderer_.objPrism(M, 0.075f, 0.085f, 8, {0.23f, 0.27f, 0.32f}, 0);                            // cuerpo
    renderer_.objPrism(mul(M, makeTRS({0, 0, 0}, 0, 0, 0, 1)), 0.03f, 0.115f, 6, {0.66f, 0.7f, 0.75f}, 0);  // palanca/espoleta
    if (g.t < 0.25f || std::sin(g.ph) > -0.25f) renderer_.objPrism(M, 0.079f, 0.016f, 8, {1.0f, 0.48f, 0.16f}, 1.0f);  // franja luminosa
  }
}

}  // namespace av
