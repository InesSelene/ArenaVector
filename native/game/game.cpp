#include "game.h"

#include <cmath>
#include <cstdio>
#include <chrono>
#include <cstring>

#include "viewmodel.h"

namespace av {

static constexpr float kStep = 1.0f / 60.0f;
static constexpr float kReach = 1.9f;            // alcance horizontal para recoger armas
static constexpr float kPickRespawn = 30.0f;     // s hasta que vuelve un arma recogida
static constexpr float kDropTtl = 30.0f;         // s que dura un arma soltada
static constexpr float kDummyRespawn = 4.0f;
static constexpr float kViewmodelFov = 66.0f * kDeg;

bool Game::loadData(const std::string& mapId, std::string& err) {
  if (!loadWeapons(weapons_, err)) return false;
  if (!loadMapData(mapId, map_, err)) return false;
  if (map_.spawns.empty()) { err = "el mapa no tiene puntos de aparición"; return false; }
  if (!loadGlbAsset("maps/" + mapId + ".glb", scene_, err)) return false;
  world_.build(scene_);
  wpn_.init(weapons_);
  setupObjects();
  setAmbience(ambPhase_, ambWeather_);
  fx_.clear();
  kills_ = 0; hitT_ = killT_ = tipT_ = flashT_ = 0; fov_ = kBaseFov;
  for (auto& p : proj_) p.on = false;
  respawn(0);
  std::printf("[arena] mapa %s: %zu triángulos (%zu con colisión), %zu armas, arma inicial: %s, %zu muñecos, %zu armas en el suelo\n", map_.id.c_str(), scene_.triangleCount(),
              world_.triangleCount(), weapons_.list.size(), wpn_.cur().def ? wpn_.cur().def->name.c_str() : "-", dummies_.size(), picks_.size());
  return true;
}

void Game::setAmbience(float phase, const std::string& weather) {
  ambPhase_ = phase; ambWeather_ = weather;
  // reloj real: la fase y la semilla del clima salen de la hora, así cada partida empieza en un momento distinto del día
  const double now = (double)std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
  const double day = map_.amb.daySeconds > 1 ? (double)map_.amb.daySeconds : 300.0;
  const float ph = phase >= 0 ? phase : (float)std::fmod(now / day, 1.0);
  amb_.init(map_, ph, (uint32_t)now);
  amb_.forceWeather(weather);
  amb_.update(0.0f);
}

void Game::setupObjects() {
  dummies_.clear();
  for (size_t i = 1; i < map_.spawns.size() && dummies_.size() < (size_t)kMaxDummies; ++i) {
    Dummy d;
    d.pos = map_.spawns[i];
    d.yaw = std::atan2(-(-d.pos.x), -(-d.pos.z));  // mira al centro del mapa
    dummies_.push_back(d);
  }
  picks_.clear();
  picks_.reserve(map_.picks.size() + kMaxDrops);
  for (const MapPick& p : map_.picks) {
    const WeaponDef* def = weapons_.find(p.weapon);
    if (!def) continue;
    PickSpot s;
    s.def = def; s.pos = p.pos;
    picks_.push_back(s);
  }
  mapPickCount_ = picks_.size();
}

bool Game::initGL(int w, int h) {
  if (!renderer_.init()) return false;
  renderer_.resize(w, h);
  renderer_.uploadMap(scene_, map_);
  glReady_ = true;
  return true;
}

void Game::shutdownGL() {
  if (glReady_) renderer_.destroy();
  glReady_ = false;
}

void Game::resize(int w, int h) { if (glReady_) renderer_.resize(w, h); }

void Game::respawn(int index) {
  const size_t n = map_.spawns.size();
  spawnIndex_ = (int)(((size_t)index) % n);
  Vec3 s = map_.spawns[spawnIndex_];
  player_ = PlayerState{};
  player_.pos = {s.x, s.y + 0.05f, s.z};
  // mira hacia el centro del mapa
  Vec3 d{-s.x, 0, -s.z};
  if (length(d) < 1e-3f) d = {0, 0, -1};
  player_.yaw = std::atan2(-d.x, -d.z);
  acc_ = 0;
  muzzle_ = eye();
}

void Game::placeAt(const Vec3& b, float yawDeg, float pitchDeg) {
  Vec3 p = babylonToWorld(b.x, b.y, b.z);
  player_.pos = p; player_.vel = {0, 0, 0};
  player_.yaw = yawDeg * kDeg; player_.pitch = pitchDeg * kDeg;
  muzzle_ = eye();
}

bool Game::giveWeapon(const std::string& key) {
  const WeaponDef* d = weapons_.find(key);
  if (!d) return false;
  wpn_.equip(wpn_.curIndex(), d, d->mag, d->reserve);
  return true;
}

Vec3 Game::aimDir() const { return forwardFromAngles(player_.yaw + wpn_.viewYaw(), player_.pitch + wpn_.viewPitch()); }

void Game::setTip(const char* msg) { std::snprintf(tip_, sizeof tip_, "%s", msg); tipT_ = 1.6f; }

/* ---------- rayos ---------- */

RayResult Game::castRay(const Vec3& o, const Vec3& d, float maxDist) const {
  RayResult r;
  float wd;
  Vec3 wn;
  if (world_.raycast(o, d, maxDist, wd, wn)) { r.kind = RayResult::World; r.dist = wd; r.normal = wn; maxDist = wd; }
  for (size_t i = 0; i < dummies_.size(); ++i) {
    const Dummy& m = dummies_[i];
    if (m.dead) continue;
    float t;
    Vec3 n;
    if (rayBox(o, d, m.headCenter(), Dummy::headHalf(), maxDist, t, n)) { r.kind = RayResult::Dummy; r.dist = t; r.normal = n; r.dummy = (int)i; r.head = true; maxDist = t; }
    if (rayBox(o, d, m.bodyCenter(), Dummy::bodyHalf(), maxDist, t, n)) { r.kind = RayResult::Dummy; r.dist = t; r.normal = n; r.dummy = (int)i; r.head = false; maxDist = t; }
  }
  return r;
}

bool Game::damageDummy(int i, float dmg, bool head) {
  Dummy& m = dummies_[(size_t)i];
  if (m.dead) return false;
  m.hp -= dmg;
  m.flash = 0.12f;
  hitT_ = 0.13f; hitHead_ = head;
  fx_.damageNumber({m.pos.x, m.pos.y + 1.9f, m.pos.z}, dmg, head);
  if (m.hp <= 0) {
    m.hp = 0; m.dead = true; m.respawnT = kDummyRespawn;
    ++kills_; killT_ = 0.45f;
    return true;
  }
  return false;
}

/* ---------- disparo ---------- */

void Game::fireShot() {
  const WeaponDef& d = *wpn_.cur().def;
  flashT_ = 0.06f;
  flashRot_ = wpn_.rng.uni();
  const Vec3 o = eye(), dir = aimDir();
  const float sp = wpn_.spread(std::sqrt(player_.vel.x * player_.vel.x + player_.vel.z * player_.vel.z), player_.grounded);
  if (d.hasProjectile) { spawnProjectile(o, wpn_.jitter(dir, sp)); return; }
  const Vec3 col = d.rgb();
  const bool beam = d.type == "beam", rail = d.key == "rail";
  const float width = beam ? 0.04f : (rail ? 0.07f : (d.pellets > 1 ? 0.016f : 0.025f)), life = rail ? 0.25f : (beam ? 0.05f : 0.07f);
  float acc[kMaxDummies] = {};
  bool headAcc[kMaxDummies] = {};
  for (int p = 0; p < d.pellets; ++p) {
    const Vec3 dd = wpn_.jitter(dir, sp);
    const RayResult h = castRay(o, dd, d.range);
    const float dist = h.kind == RayResult::None ? std::min(d.range, 120.0f) : h.dist;
    const Vec3 end = o + dd * dist;
    fx_.tracer(muzzle_, end, col, width, life);
    if (h.kind == RayResult::World) fx_.impact(end, h.normal, col, beam ? 2 : (p < 3 ? 5 : 2), !beam && p < 3);
    else if (h.kind == RayResult::Dummy && h.dummy >= 0 && h.dummy < kMaxDummies) {
      acc[h.dummy] += d.dmg * (h.head ? d.head : 1.0f);
      headAcc[h.dummy] |= h.head;
      fx_.hitSpark(end, dd * -1.0f, {1.0f, 0.8f, 0.5f}, beam ? 1 : 4);
    }
  }
  for (int i = 0; i < kMaxDummies && i < (int)dummies_.size(); ++i)
    if (acc[i] > 0) damageDummy(i, acc[i], headAcc[i]);
}

void Game::spawnProjectile(const Vec3& o, const Vec3& dir) {
  const WeaponDef& d = *wpn_.cur().def;
  for (auto& p : proj_) {
    if (p.on) continue;
    p.on = true; p.def = &d; p.pos = o + dir * 0.8f; p.vel = dir * d.projSpeed; p.life = d.projLife;
    return;
  }
}

void Game::explode(const Projectile& p, const Vec3& c) {
  const WeaponDef& d = *p.def;
  const float R = d.projRadius;
  fx_.boom(c, R);
  for (int i = 0; i < (int)dummies_.size(); ++i) {
    const Dummy& m = dummies_[(size_t)i];
    if (m.dead) continue;
    const Vec3 tp = m.chest();
    const float dist = length(tp - c);
    if (dist >= R) continue;
    if (dist >= 0.9f) {  // sin línea de visión con la explosión: no hay daño
      const Vec3 dir = (tp - c) * (1.0f / dist);
      float wd;
      Vec3 wn;
      if (world_.raycast(c, dir, dist, wd, wn)) continue;
    }
    damageDummy(i, d.dmg * std::max(0.15f, 1.0f - dist / R), false);
  }
  // empuje al jugador (salto con cohete)
  const Vec3 q{player_.pos.x, player_.pos.y + 1.0f, player_.pos.z};
  const float dq = length(q - c);
  if (dq < R && dq > 1e-3f) {
    const Vec3 dir = (q - c) * (1.0f / dq);
    const float f = (1.0f - dq / R) * 11.0f;
    player_.vel.x += dir.x * f; player_.vel.z += dir.z * f;
    player_.vel.y = std::max(player_.vel.y, dir.y * f + 1.0f);
    player_.grounded = false;
  }
}

void Game::updateProjectiles(float dt) {
  for (auto& p : proj_) {
    if (!p.on) continue;
    const Vec3 step = p.vel * dt;
    const float L = length(step);
    p.life -= dt;
    if (L > 1e-6f) {
      const Vec3 dir = step * (1.0f / L);
      const RayResult h = castRay(p.pos, dir, L + 0.15f);
      if (h.kind != RayResult::None) { p.on = false; explode(p, p.pos + dir * h.dist); continue; }
    }
    p.pos += step;
    if (p.life <= 0) { p.on = false; explode(p, p.pos); }
  }
}

/* ---------- armas del suelo ---------- */

void Game::spawnDrop(const WeaponSlot& s) {
  if (!s.def) return;
  PickSpot* slot = nullptr;
  for (size_t i = mapPickCount_; i < picks_.size(); ++i) if (!picks_[i].on) { slot = &picks_[i]; break; }
  if (!slot) {
    if (picks_.size() >= mapPickCount_ + kMaxDrops) return;
    picks_.emplace_back();  // sin reasignar: la capacidad se reservó en setupObjects
    slot = &picks_.back();
  }
  const Vec3 f = forwardFromAngles(player_.yaw, 0);
  slot->def = s.def; slot->drop = true; slot->on = true; slot->used = false; slot->ttl = kDropTtl;
  slot->pos = {player_.pos.x + f.x * 2.2f, player_.pos.y, player_.pos.z + f.z * 2.2f};
  slot->ammo = s.ammo; slot->reserve = s.reserve;
}

void Game::updatePickups(float dt, InputState& in, bool pressPickup) {
  pickCd_ -= dt;
  int near = -1;
  float best = kReach;
  for (int i = 0; i < (int)picks_.size(); ++i) {
    PickSpot& s = picks_[(size_t)i];
    if (s.drop) {
      if (s.on) { s.ttl -= dt; if (s.ttl <= 0) s.on = false; }
    } else if (!s.on) {
      s.respawnT -= dt;
      if (s.respawnT <= 0) s.on = true;
    }
    if (!s.on) continue;
    const float dx = player_.pos.x - s.pos.x, dz = player_.pos.z - s.pos.z, hd = std::sqrt(dx * dx + dz * dz);
    if (hd < best && std::fabs(player_.pos.y - s.pos.y) < 1.6f) { best = hd; near = i; }
  }
  nearPick_ = near;
  hasPrompt_ = false;
  if (near < 0 || pickCd_ > 0) return;
  PickSpot& s = picks_[(size_t)near];
  const WeaponDef* def = s.def;
  const bool owned = wpn_.cur().def == def || wpn_.other().def == def;
  auto consume = [&]() { s.on = false; s.respawnT = kPickRespawn; };
  if (owned) {  // misma arma: reabastece al pasar por encima
    const int amount = s.drop ? s.ammo + s.reserve : def->mag + def->reserve;
    if (!def->hasHeat && wpn_.addAmmo(def, amount)) {
      consume();
      char b[64];
      std::snprintf(b, sizeof b, "+ MUNICION %s", def->shortName.c_str());
      setTip(b);
    }
    return;
  }
  std::snprintf(prompt_, sizeof prompt_, in.touch.enabled ? "RECOGER %s" : "E  RECOGER %s", def->shortName.c_str());
  hasPrompt_ = true;
  if (!pressPickup) return;
  const int ammo = s.drop ? s.ammo : def->mag, reserve = s.drop ? s.reserve : def->reserve;
  consume();
  spawnDrop(wpn_.cur());
  wpn_.equip(wpn_.curIndex(), def, ammo, reserve);
  pickCd_ = 0.9f;
  setTip(def->name.c_str());
}

/* ---------- bucle ---------- */

void Game::stepFixed(InputState& in, bool first) {
  controllerStep(player_, params_, world_, kStep, in.moveY, in.moveX, in.jump);
  if (player_.pos.y < params_.fallLimit) respawn(spawnIndex_ + 1);
  WeaponInput wi;
  wi.fire = in.fire; wi.firePressed = first && in.firePress; wi.ads = in.ads;
  wi.reload = first && in.reloadPress; wi.swap = first && in.switchPress;
  wpn_.step(kStep, wi, ev_);
  if (ev_.swapped && wpn_.cur().def) setTip(wpn_.cur().def->name.c_str());
  for (int i = 0; i < ev_.shots; ++i) fireShot();
  updatePickups(kStep, in, first && in.pickupPress);
  updateProjectiles(kStep);
  for (auto& m : dummies_) {
    m.flash = std::max(0.0f, m.flash - kStep);
    if (m.dead && (m.respawnT -= kStep) <= 0) { m.dead = false; m.hp = m.maxHp; }
  }
  fx_.update(kStep);
  time_ += kStep;
  flashT_ = std::max(0.0f, flashT_ - kStep);
  // ¿la mira apunta a un muñeco?
  enemyAimed_ = castRay(eye(), aimDir(), 120.0f).kind == RayResult::Dummy;
}

void Game::update(float dt, InputState& in) {
  if (dt > 1e-4f) fps_ += (1.0f / dt - fps_) * 0.05f;
  // Vista: se aplica por fotograma (menor latencia) y se consume. Con zoom la sensibilidad baja en proporción.
  amb_.update(dt > 0.1f ? 0.1f : dt);
  const float sens = lookSensitivity * (fov_ / kBaseFov);
  player_.yaw -= in.lookDX * sens;
  player_.pitch = clampf(player_.pitch - in.lookDY * sens, -1.5f, 1.5f);
  in.lookDX = in.lookDY = 0;
  // zoom de apuntar: FOV = base / zoom
  if (wpn_.cur().def) {
    const float tf = kBaseFov / (1.0f + (wpn_.cur().def->adsZoom - 1.0f) * wpn_.ads() * 0.999f);
    fov_ += (tf - fov_) * std::min(1.0f, dt * 18.0f);
  }
  acc_ += dt > 0.1f ? 0.1f : dt;
  int guard = 0;
  bool first = true, ran = false;
  while (acc_ >= kStep && guard++ < 6) {
    stepFixed(in, first);
    first = false; ran = true;
    acc_ -= kStep;
  }
  if (ran) in.firePress = in.reloadPress = in.switchPress = in.pickupPress = false;
  hitT_ = std::max(0.0f, hitT_ - dt); killT_ = std::max(0.0f, killT_ - dt); tipT_ = std::max(0.0f, tipT_ - dt);
  in.touch.btn[BtnPickup].visible = hasPrompt_;
}

/* ---------- dibujo ---------- */

static Vec3 mix3(const Vec3& a, const Vec3& b, float t) { return a + (b - a) * t; }

static void drawDummy(Renderer& r, const Dummy& m) {
  const Vec3 base{0.5f, 0.54f, 0.6f}, red{1.0f, 0.2f, 0.18f};
  const Vec3 col = mix3(base, red, clampf(m.flash / 0.12f, 0, 1)), dark = mix3({0.22f, 0.25f, 0.3f}, red, clampf(m.flash / 0.12f, 0, 1));
  const Mat4 M = makeTRS(m.pos, 0, m.yaw, 0, 1);
  auto box = [&](float x, float y, float z, float hx, float hy, float hz, const Vec3& c, float em = 0) { r.objBox(mul(M, makeTRS({x, y, z}, 0, 0, 0, 1)), {hx, hy, hz}, c, em); };
  box(-0.16f, 0.3f, 0, 0.11f, 0.3f, 0.13f, dark);
  box(0.16f, 0.3f, 0, 0.11f, 0.3f, 0.13f, dark);
  box(0, 0.95f, 0, 0.3f, 0.35f, 0.17f, col);
  box(-0.4f, 0.95f, 0, 0.07f, 0.3f, 0.09f, dark);
  box(0.4f, 0.95f, 0, 0.07f, 0.3f, 0.09f, dark);
  box(0, 1.5f, 0, 0.16f, 0.16f, 0.16f, col);
  box(0, 1.5f, -0.15f, 0.1f, 0.03f, 0.02f, {1.0f, 0.3f, 0.2f}, 1.0f);  // visor
  box(0, 1.05f, -0.175f, 0.12f, 0.04f, 0.01f, {0.4f, 0.9f, 1.0f}, 1.0f);  // franja del pecho
  r.objPrism(mul(M, makeTRS({0, 0.02f, 0}, 1.5708f, 0, 0, 1)), 0.45f, 0.02f, 10, {0.15f, 0.17f, 0.2f}, 0);
}

void Game::render(const InputState& in) {
  if (!glReady_) return;
  CameraView cam;
  cam.eye = eye();
  cam.yaw = player_.yaw + wpn_.viewYaw(); cam.pitch = player_.pitch + wpn_.viewPitch();
  cam.fovY = fov_;
  renderer_.setLook(amb_.look());
  renderer_.timeSeconds = time_;
  renderer_.beginFrame(cam);
  const Vec3 fwd = forwardFromAngles(cam.yaw, cam.pitch);

  // objetos del mundo: muñecos, armas del suelo, proyectiles
  for (const Dummy& m : dummies_) {
    if (m.dead) continue;
    const Vec3 dv = m.pos - cam.eye;
    if (dot(dv, dv) > 90.0f * 90.0f || dot(dv, fwd) < -3.0f) continue;
    drawDummy(renderer_, m);
  }
  for (int i = 0; i < (int)picks_.size(); ++i) {
    const PickSpot& s = picks_[(size_t)i];
    if (!s.on) continue;
    const Vec3 dv = s.pos - cam.eye;
    const float d2 = dot(dv, dv);
    if (d2 > 70.0f * 70.0f || dot(dv, fwd) < -3.0f) continue;
    if (s.drop && s.ttl < 5.0f && ((int)(s.ttl * 5.0f) & 1)) continue;  // parpadea antes de desaparecer
    const float bob = std::sin(time_ * 2.0f + (float)i) * 0.06f;
    const Mat4 base = makeTRS({s.pos.x, s.pos.y + 0.9f + bob, s.pos.z}, 0, time_ * 1.5f + (float)i, 0, 1.15f);
    drawWeaponModel(renderer_, *s.def, base, 0, false, 0.12f);
    renderer_.objPrism(makeTRS({s.pos.x, s.pos.y + 0.05f, s.pos.z}, 1.5708f, 0, 0, 1), 0.55f, 0.015f, 14, s.def->rgb(), 1.0f);
  }
  for (const auto& p : proj_) {
    if (!p.on) continue;
    renderer_.objBox(makeTRS(p.pos, 0.4f, time_ * 9.0f, 0.2f, 1), {0.09f, 0.09f, 0.09f}, {1.0f, 0.55f, 0.15f}, 1.0f);
  }
  fx_.draw(renderer_, cam.eye);
  weather_.draw(renderer_, cam.eye, time_, amb_.fx(), amb_.fxIntensity(), Weather::countFor(renderer_.quality()));
  renderer_.flushWorld();

  // arma en pantalla
  if (wpn_.cur().def) {
    ViewmodelParams vp;
    vp.def = wpn_.cur().def;
    vp.ads = wpn_.ads(); vp.swapT = wpn_.swapProgress(); vp.reloadP = wpn_.reloadProgress(); vp.kick = wpn_.kick();
    vp.speed = std::sqrt(player_.vel.x * player_.vel.x + player_.vel.z * player_.vel.z); vp.time = time_; vp.grounded = player_.grounded;
    vp.flash = flashT_ / 0.06f; vp.flashRot = flashRot_; vp.heat = wpn_.cur().heat;
    renderer_.beginViewmodel(cam, kViewmodelFov, 0.02f, 6.0f);
    muzzle_ = drawViewmodel(renderer_, camToWorldMatrix(cam.eye, cam.yaw, cam.pitch), vp);
    renderer_.flushViewmodel();
  }

  // HUD
  const float H = (float)renderer_.height();
  HudState hs;
  hs.wpn = &wpn_;
  hs.spreadPx = wpn_.spread(std::sqrt(player_.vel.x * player_.vel.x + player_.vel.z * player_.vel.z), player_.grounded) * (H * 0.5f) / std::tan(fov_ * 0.5f);
  hs.enemyAimed = enemyAimed_;
  hs.hitT = hitT_; hs.killT = killT_; hs.hitHead = hitHead_; hs.kills = kills_; hs.fps = fps_;
  hs.prompt = hasPrompt_ ? prompt_ : nullptr;
  hs.tip = tip_; hs.tipT = tipT_;
  hs.touch = in.touch.enabled;
  hs.nv = amb_.nightVision();
  drawHud(renderer_, hs, in);
  // etiquetas 3D proyectadas: nombres de las armas cercanas, vida de muñecos y números de daño
  const float k = std::max(1.0f, H / 720.0f);
  for (const PickSpot& s : picks_) {
    if (!s.on) continue;
    const Vec3 top{s.pos.x, s.pos.y + 1.75f, s.pos.z};
    const float d = length(top - cam.eye);
    if (d > 16.0f || d < 1.2f) continue;
    float sx, sy;
    if (!renderer_.project(top, sx, sy)) continue;
    float wd;
    Vec3 wn;
    if (world_.raycast(cam.eye, (top - cam.eye) * (1.0f / d), d, wd, wn)) continue;
    const Vec3 c = s.def->rgb();
    hudTextCentered(renderer_, sx, sy, 2.2f * k, s.def->shortName.c_str(), c.x, c.y, c.z, clampf((16.0f - d) / 6.0f, 0, 1));
  }
  for (const Dummy& m : dummies_) {
    if (m.dead || m.hp >= m.maxHp) continue;
    float sx, sy;
    if (!renderer_.project({m.pos.x, m.pos.y + 1.95f, m.pos.z}, sx, sy)) continue;
    const float w = 46.0f * k;
    renderer_.hudRect(sx - w * 0.5f - 1, sy - 1, w + 2, 6 * k + 2, 0, 0, 0, 0.6f);
    renderer_.hudRect(sx - w * 0.5f, sy, w * (m.hp / m.maxHp), 6 * k, 0.9f, 0.25f, 0.2f, 0.95f);
  }
  for (int i = 0; i < Fx::kNums; ++i) {
    const Fx::DmgNum& n = fx_.nums()[i];
    if (!n.on) continue;
    float sx, sy;
    if (!renderer_.project({n.pos.x, n.pos.y + n.t * 0.7f, n.pos.z}, sx, sy)) continue;
    char b[16];
    std::snprintf(b, sizeof b, "%d", (int)std::lround(n.value));
    hudTextCentered(renderer_, sx, sy, (n.head ? 3.0f : 2.4f) * k, b, 1.0f, n.head ? 0.85f : 1.0f, n.head ? 0.2f : 1.0f, clampf((0.9f - n.t) * 3.0f, 0, 1));
  }
  renderer_.endFrame();
}

}  // namespace av
