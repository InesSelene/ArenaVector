#include "game.h"

#include "mapkit.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <chrono>
#include <cstring>

#include <nlohmann/json.hpp>
#include "assets.h"
#include "ui_scale.h"
#include "viewmodel.h"

namespace av {

static constexpr float kStep = 1.0f / 60.0f;
static constexpr float kReach = 1.9f;            // alcance horizontal para recoger armas
static constexpr float kPickRespawn = 30.0f;     // s hasta que vuelve un arma recogida
static constexpr float kDropTtl = 30.0f;         // s que dura un arma soltada
static constexpr float kDummyRespawn = 4.0f;
static constexpr float kViewmodelFov = 66.0f * kDeg;

/// El sitio del mapa donde posa el soldado de los menús: el del mapa si está libre; si alguna pieza lo atraviesa o tapa la cámara (los mapas
/// cambian con las capas nativas), el nodo de navegación más despejado.
static void clearShowcase(MapData& map, const GltfScene& scene, const CollisionWorld& world) {
  auto ray = [&](const Vec3& o, const Vec3& d, float m) { const float t = world.raycast(o, d, m); return t < 0 ? m : t; };
  auto blocked = [&](const Vec3& p) {
    const Vec3 lo{p.x - 0.8f, p.y + 0.2f, p.z - 0.8f}, hi{p.x + 0.8f, p.y + 2.3f, p.z + 0.8f};
    for (const GltfPrim& g : scene.prims) {
      if (g.hidden) continue;
      for (size_t i = 0; i + 2 < g.idx.size(); i += 3) {
        const float *a = &g.pos[g.idx[i] * 3], *b = &g.pos[g.idx[i + 1] * 3], *c = &g.pos[g.idx[i + 2] * 3];
        if (std::min(a[0], std::min(b[0], c[0])) < hi.x && std::max(a[0], std::max(b[0], c[0])) > lo.x && std::min(a[1], std::min(b[1], c[1])) < hi.y &&
            std::max(a[1], std::max(b[1], c[1])) > lo.y && std::min(a[2], std::min(b[2], c[2])) < hi.z && std::max(a[2], std::max(b[2], c[2])) > lo.z) return true;
      }
    }
    return false;
  };
  auto room = [&](const Vec3& p) {  // espacio para la órbita de la cámara (4,2 m) y vista por detrás del soldado; al aire libre se ve mejor
    float s = 0;
    for (int i = 0; i < 16; ++i) {
      const float a = (float)i * kPi / 8.0f;
      const Vec3 d{std::cos(a), 0, std::sin(a)};
      s += std::min(5.5f, std::min(ray(p + Vec3{0, 1.3f, 0}, d, 5.5f), ray(p + Vec3{0, 0.6f, 0}, d, 5.5f))) / 88.0f;  // también las coberturas bajas
    }
    return s + (ray(p + Vec3{0, 1.3f, 0}, {0, 1, 0}, 30.0f) > 29.0f ? 0.08f : 0.0f);
  };
  if (!blocked(map.showcase) && room(map.showcase) > 0.95f) return;
  std::vector<std::pair<float, Vec3>> c;
  for (const Vec3& n : map.navNodes) {
    const float down = ray(n + Vec3{0, 1.0f, 0}, {0, -1, 0}, 4.0f);
    if (down >= 4.0f) continue;
    const Vec3 p{n.x, n.y + 1.0f - down, n.z};
    c.push_back({room(p) - 0.0008f * length(Vec3{p.x, 0, p.z}), p});
  }
  std::sort(c.begin(), c.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
  for (const auto& k : c) if (!blocked(k.second)) { map.showcase = k.second; return; }
}

bool Game::loadData(const std::string& mapId, std::string& err) {
  if (!loadWeapons(weapons_, err)) return false;
  if (!loadMapData(mapId, map_, err)) return false;
  scene_ = GltfScene{};
  if (!map_.nativeOnly && !loadGlbAsset("maps/" + mapId + ".glb", scene_, err)) return false;
  if (!mapKitApply(mapId, map_, scene_, err)) return false;  // capa nativa: niveles, coberturas, luces, apariciones
  if (scene_.prims.empty()) { err = "el mapa " + mapId + " no tiene geometría"; return false; }
  if (map_.spawns.empty()) { err = "el mapa no tiene puntos de aparición"; return false; }
  world_.build(scene_);
  clearShowcase(map_, scene_, world_);
  if (!cdata_.loaded) { std::string e2; if (!loadCustomizeData(cdata_, e2)) std::printf("[arena] aviso: %s\n", e2.c_str()); }
  if (!adata_.loaded) { std::string e2; if (!loadAttachData(adata_, e2)) std::printf("[arena] aviso: %s\n", e2.c_str()); }
  loadPersonalization();
  refreshPlayerWeapons();
  wpn_.init(pw_);
  // modelos .glb (solo CPU); si falta alguno se dibuja el modelo procedural de reserva
  if (wmods_.empty()) for (const WeaponDef& d : weapons_.list) {
    WeaponModel wm; std::string e2;
    if (loadWeaponModel(d.key, wm, e2)) wmods_.push_back(std::move(wm)); else std::printf("[arena] aviso: %s\n", e2.c_str());
    WeaponModel lod;  // versión ligera para tercera persona (bots, jugadores remotos y armas del suelo); opcional
    if (loadGlbModel("weapons/lod/" + d.key + ".glb", d.key, lod, e2)) wlods_.push_back(std::move(lod));
  }
  if (hands_[0].v.empty()) for (int i = 0; i < 3; ++i) {
    static const char* kHand[3] = {"hand_r", "hand_l", "hand_lv"};
    std::string e2;
    if (!loadGlbModel(std::string("weapons/hands/") + kHand[i] + ".glb", kHand[i], hands_[i], e2)) std::printf("[arena] aviso: %s\n", e2.c_str());
  }
  if (!att_.loaded) { std::string e2; if (!loadWeaponAtt(att_, e2)) std::printf("[arena] aviso: %s\n", e2.c_str()); }
  if (shop_.v.empty()) { std::string e2; if (!loadGlbModel("ui/workshop.glb", "workshop", shop_, e2)) std::printf("[arena] aviso: %s\n", e2.c_str());
    else { const size_t n = shop_.idx.size(); shop_.idx.reserve(n * 2); for (size_t i = 0; i + 2 < n; i += 3) { shop_.idx.push_back(shop_.idx[i]); shop_.idx.push_back(shop_.idx[i + 2]); shop_.idx.push_back(shop_.idx[i + 1]); } } }  // doble cara: la sala y la mesa se ven desde cualquier lado
  if (!soldierOk_) { std::string e2; soldierOk_ = loadSoldierModel(soldier_, e2); if (!soldierOk_) std::printf("[arena] aviso: %s\n", e2.c_str()); }
  setupObjects();
  setAmbience(ambPhase_, ambWeather_);
  fx_.clear();
  hitT_ = killT_ = tipT_ = flashT_ = 0; fov_ = kBaseFov;
  time_ = 0;
  for (auto& p : proj_) p.on = false;
  for (auto& q : gren_) q.on = false;
  grenades_ = 2; throwT_ = 0;
  for (auto& f : feed_) f.t = 0;
  for (auto& h : hitInd_) h.t = 0;
  respawn(0);
  nav_.build(map_, world_);
  setupBots();
  std::printf("[arena] mapa %s: %zu triángulos (%zu con colisión), %zu armas, arma inicial: %s, %zu muñecos, %zu bots, %zu armas en el suelo, nav %d nodos / %d aristas / %d componentes\n", map_.id.c_str(), scene_.triangleCount(),
              world_.triangleCount(), weapons_.list.size(), wpn_.cur().def ? wpn_.cur().def->name.c_str() : "-", dummies_.size(), bots_.size(), picks_.size(), nav_.nodeCount(), nav_.edgeCount(), nav_.components());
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
  if (nrole_ == NetRole::Client && nAmbOk_) amb_.sync(nAmbP_, nAmbS_, nAmbT_); else nAmbOk_ = false;
  amb_.update(0.0f);
}

void Game::setupObjects() {
  dummies_.clear();
  for (size_t i = 1; useDummies_ && i < map_.spawns.size() && dummies_.size() < (size_t)kMaxDummies; ++i) {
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
  if ((int)renderer_.quality() != set_.quality) set_.quality = (int)renderer_.quality();  // GLES2: el render solo admite Baja
  renderer_.resize(w, h);
  renderer_.uploadMap(scene_, map_);
  uploadModels();
  hudLoadIcons(renderer_);
  glReady_ = true;
  return true;
}

const WeaponModel* Game::wmodel(const WeaponDef* d) const {
  if (!d) return nullptr;
  for (const WeaponModel& w : wmods_) if (w.key == d->key && w.gpu >= 0) return &w;
  return nullptr;
}

const WeaponModel* Game::wmodelLod(const WeaponDef* d, const WeaponModel* fallback) const {
  if (d) for (const WeaponModel& w : wlods_) if (w.key == d->key && w.gpu >= 0) return &w;
  return fallback;
}

const WeaponModel* Game::wmodelFor(const WeaponDef* d, const AttachCfg& c) {
  const WeaponModel* base = wmodel(d);
  if (!base || !att_.loaded) return base;
  bool factory = true;
  const auto wi = att_.weapons.find(d->key);
  if (wi == att_.weapons.end()) return base;
  for (int s = 0; s < kAttSlots; ++s) if (!c.opt[s].empty() && c.opt[s] != wi->second.defaults[s]) factory = false;
  if (factory) return base;
  ++wcTick_;
  for (WmCache& e : wcache_) if (e.key == d->key && e.cfg == c) { e.used = wcTick_; return &e.wm; }
  if (wcache_.size() >= 24) {  // desaloja la menos usada (nunca la del cuadro en curso: se pide cada cuadro)
    auto old = wcache_.begin();
    for (auto it = wcache_.begin(); it != wcache_.end(); ++it) if (it->used < old->used) old = it;
    if (old->wm.gpu >= 0) renderer_.destroyModel(old->wm.gpu);
    wcache_.erase(old);
  }
  WmCache e; e.key = d->key; e.cfg = c; e.used = wcTick_;
  std::string err;
  if (!composeWeapon(att_, *base, c.opt, e.wm, err)) { std::printf("[arena] aviso: %s\n", err.c_str()); return base; }
  e.wm.gpu = renderer_.createModel(e.wm.v.data(), (int)e.wm.v.size(), e.wm.idx.data(), (int)e.wm.idx.size());
  wcache_.push_back(std::move(e));
  return &wcache_.back().wm;
}

void Game::uploadModels() {
  {  // atlas de emblemas (data/ui/emblems.*): calcomanía del pecho
    std::string txt; int cols = 5, rows = 2;
    if (assetReadText("ui/emblems.json", txt)) { const auto j = nlohmann::json::parse(txt, nullptr, false); if (!j.is_discarded()) { cols = j.value("cols", 5); rows = j.value("rows", 2); } }
    if (!renderer_.loadEmblemAtlas("ui/emblems.png", cols, rows)) std::printf("[arena] aviso: sin atlas de emblemas\n");
  }
  wcache_.clear();  // los modelos de accesorios se vuelven a componer y subir bajo demanda
  for (WeaponModel& w : wmods_) w.gpu = renderer_.createModel(w.v.data(), (int)w.v.size(), w.idx.data(), (int)w.idx.size());
  for (WeaponModel& w : wlods_) w.gpu = renderer_.createModel(w.v.data(), (int)w.v.size(), w.idx.data(), (int)w.idx.size());
  for (WeaponModel& h : hands_) if (!h.v.empty()) h.gpu = renderer_.createModel(h.v.data(), (int)h.v.size(), h.idx.data(), (int)h.idx.size());
  if (!shop_.v.empty()) shop_.gpu = renderer_.createModel(shop_.v.data(), (int)shop_.v.size(), shop_.idx.data(), (int)shop_.idx.size());
  if (soldierOk_) {
    soldier_.gpu = renderer_.createModel(soldier_.v.data(), (int)soldier_.v.size(), nullptr, 0);
    for (int i = 0; i < kMaxBots; ++i) botGpu_[i] = soldier_.gpu >= 0 ? renderer_.cloneModel(soldier_.gpu) : -1;
    for (int i = 0; i < kMaxBots; ++i) botFarGpu_[i] = soldier_.gpu >= 0 ? renderer_.cloneModel(soldier_.gpu) : -1;
    prevGpu_ = soldier_.gpu >= 0 ? renderer_.cloneModel(soldier_.gpu) : -1;
  }
  botLod_ = -1;
  for (bool& v : botLoValid_) v = false;
  rebuildBotModels();
}

/// Atuendo de cada bot (variantes como en Game.js: casco i%5, pecho (i+1)%4, hombreras, rodilleras y mochila i%3). LOD 0 (simple) en calidad Baja.
void Game::rebuildBotModels() {
  if (!soldierOk_ || soldier_.gpu < 0) return;
  const int lod = renderer_.quality() == Quality::Baja ? 0 : 1;  // en el glb LOD 0 = pocos triángulos, LOD 1 = detalle
  const bool lodChanged = lod != botLod_;
  botLod_ = lod;
  std::vector<uint32_t> ix;
  for (int i = 0; i <= kMaxBots; ++i) {  // el último modelo es la vista previa del jugador (menú Personalizar)
    const int gpu = i < kMaxBots ? botGpu_[i] : prevGpu_;
    if (gpu < 0) continue;
    const Loadout& lo = i < kMaxBots ? (i < (int)bots_.size() ? bots_[(size_t)i].lo : cdata_.defaults) : lo_;
    if (!lodChanged && botLoValid_[i] && botLoBuilt_[i] == lo) continue;
    botLoBuilt_[i] = lo; botLoValid_[i] = true;
    char n[6][16];
    std::snprintf(n[0], 16, "helmet%d", lo.helmet); std::snprintf(n[1], 16, "chest%d", lo.chest);
    std::snprintf(n[2], 16, "shoulderR%d", lo.shoulder); std::snprintf(n[3], 16, "shoulderL%d", lo.shoulderL);
    std::snprintf(n[4], 16, "knee%d", lo.knee); std::snprintf(n[5], 16, "pack%d", lo.pack);
    const char* names[7] = {"base", n[0], n[1], n[2], n[3], n[4], n[5]};
    soldier_.gather(names, 7, lod, ix);
    renderer_.setModelIndices(gpu, ix.data(), (int)ix.size());
    if (i < kMaxBots && botFarGpu_[i] >= 0 && lod > 0) {
      soldier_.gather(names, 7, 0, ix);
      renderer_.setModelIndices(botFarGpu_[i], ix.data(), (int)ix.size());
    }
  }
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
  const WeaponDef* d = pw_.find(key);
  if (!d) return false;
  wpn_.equip(wpn_.curIndex(), d, d->mag, d->reserve);
  return true;
}

Vec3 Game::aimDir() const { return forwardFromAngles(player_.yaw + wpn_.viewYaw(), player_.pitch + wpn_.viewPitch()); }

void Game::setTip(const char* msg) { std::snprintf(tip_, sizeof tip_, "%s", msg); tipT_ = 1.6f; }

/* ---------- rayos ---------- */

RayResult Game::castRay(const Vec3& o, const Vec3& d, float maxDist, int exclude) const {
  RayResult r;
  float wd;
  Vec3 wn;
  if (world_.raycast(o, d, maxDist, wd, wn)) { r.kind = RayResult::World; r.dist = wd; r.normal = wn; r.metal = world_.lastHitMetal(); maxDist = wd; }
  for (size_t i = 0; i < dummies_.size(); ++i) {
    const Dummy& m = dummies_[i];
    if (m.dead) continue;
    float t;
    Vec3 n;
    if (rayBox(o, d, m.headCenter(), Dummy::headHalf(), maxDist, t, n)) { r.kind = RayResult::Dummy; r.dist = t; r.normal = n; r.dummy = (int)i; r.head = true; maxDist = t; }
    if (rayBox(o, d, m.bodyCenter(), Dummy::bodyHalf(), maxDist, t, n)) { r.kind = RayResult::Dummy; r.dist = t; r.normal = n; r.dummy = (int)i; r.head = false; maxDist = t; }
  }
  // combatientes (jugador = 0, bots = 1..): cuerpo y cabeza
  for (int a = 0; a < actorCount(); ++a) {
    if (a == exclude || !actorAlive(a) || friends(exclude, a)) continue;  // las balas atraviesan a los compañeros
    const Vec3 p = actorPos(a);
    float t;
    Vec3 n;
    if (rayBox(o, d, {p.x, p.y + 1.5f, p.z}, {0.18f, 0.18f, 0.18f}, maxDist, t, n)) { r.kind = RayResult::Actor; r.dist = t; r.normal = n; r.actor = a; r.head = true; maxDist = t; }
    if (rayBox(o, d, {p.x, p.y + 0.65f, p.z}, {0.36f, 0.65f, 0.36f}, maxDist, t, n)) { r.kind = RayResult::Actor; r.dist = t; r.normal = n; r.actor = a; r.head = false; maxDist = t; }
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
    ++pv_.kills; killT_ = 0.45f;
    audio().play(Snd::Kill);
    return true;
  }
  return false;
}

/* ---------- disparo ---------- */

void Game::fireShot() {
  const WeaponDef& d = *wpn_.cur().def;
  flashT_ = wpn_.cur().def && wpn_.cur().def->noflash ? 0.0f : 0.06f;
  flashRot_ = wpn_.rng.uni();
  const Vec3 o = eye(), dir = aimDir();
  const float sp = wpn_.spread(std::sqrt(player_.vel.x * player_.vel.x + player_.vel.z * player_.vel.z), player_.grounded);
  if (d.hasProjectile) { spawnProjectile(o, wpn_.jitter(dir, sp)); shotSound(d, 1.0f, false); return; }
  const Vec3 col = d.rgb();
  const bool beam = d.type == "beam", rail = d.key == "rail";
  const float width = beam ? 0.022f : 0.035f, life = rail ? 0.18f : 0.05f;  // solo armas de energía; las balas usan Fx::bullet
  const Vec3 spk = beam || rail ? col : Vec3{1.0f, 0.75f, 0.42f};  // chispas: color del arma solo en armas de energía
  const bool showTr = beam || rail || (d.pellets > 1 ? true : (tracerN_++ % 3 == 0));  // trazadora 1 de cada 3 balas
  float acc[kMaxDummies] = {};
  bool headAcc[kMaxDummies] = {};
  float accA[kMaxActors] = {};
  bool headA[kMaxActors] = {};
  lastShot_[kPlayerId] = time_;
  shotEndN_ = 0;
  bool firstWorld = false, firstMetal = false;
  float shieldBefore[kMaxActors];
  for (int a = 0; a < kMaxActors && a < actorCount(); ++a) shieldBefore[a] = vitalsOf(a).sh;
  for (int p = 0; p < d.pellets; ++p) {
    const Vec3 dd = wpn_.jitter(dir, sp);
    const RayResult h = castRay(o, dd, d.range, kPlayerId);
    if (p == 0) { firstWorld = h.kind == RayResult::World; firstMetal = h.metal; }
    const float dist = h.kind == RayResult::None ? std::min(d.range, 120.0f) : h.dist;
    const Vec3 end = o + dd * dist;
    if (shotEndN_ < 8) shotEnd_[shotEndN_++] = end;
    if (beam || rail) fx_.tracer(muzzle_, end, col, width, life);
    else if (showTr && p < 3) fx_.bullet(muzzle_, end, d.pellets > 1 ? 0.008f : 0.011f);
    if (h.kind == RayResult::World) fx_.impact(end, h.normal, spk, beam ? 2 : (p < 3 ? 5 : 2), !beam && p < 3);
    else if (h.kind == RayResult::Actor && h.actor >= 0 && h.actor < kMaxActors) {
      accA[h.actor] += d.dmg * (h.head ? d.head : 1.0f);
      headA[h.actor] |= h.head;
      fx_.hitSpark(end, dd * -1.0f, {1.0f, 0.8f, 0.5f}, beam ? 1 : 4);
    } else if (h.kind == RayResult::Dummy && h.dummy >= 0 && h.dummy < kMaxDummies) {
      acc[h.dummy] += d.dmg * (h.head ? d.head : 1.0f);
      headAcc[h.dummy] |= h.head;
      fx_.hitSpark(end, dd * -1.0f, {1.0f, 0.8f, 0.5f}, beam ? 1 : 4);
    }
  }
  shotSound(d, 1.0f, false);
  if (firstWorld && d.type != "beam" && shotN_++ % 2 == 0) audio().play(firstMetal ? Snd::Metal : Snd::Wall, 0.7f);  // impacto en pared/metal: 1 de cada 2 disparos
  {  // golpe a enemigo: cabeza > escudo > carne (tras el daño ya no se sabe si tenía escudo: se mira antes)
    bool anyHit = false, head = false, shield = false;
    for (int i = 0; i < kMaxDummies && i < (int)dummies_.size(); ++i) if (acc[i] > 0) { anyHit = true; head |= headAcc[i]; }
    for (int a = 1; a < kMaxActors && a < actorCount(); ++a) if (accA[a] > 0) { anyHit = true; head |= headA[a]; shield |= shieldBefore[a] > 0; }
    if (anyHit) audio().play(head ? Snd::Head : shield ? Snd::HitS : Snd::HitF, 0.9f);
  }
  for (int i = 0; i < kMaxDummies && i < (int)dummies_.size(); ++i)
    if (acc[i] > 0) damageDummy(i, acc[i], headAcc[i]);
  for (int a = 1; a < kMaxActors && a < actorCount(); ++a)
    if (accA[a] > 0) {
      hitT_ = 0.13f; hitHead_ = headA[a];
      fx_.damageNumber({actorPos(a).x, actorPos(a).y + 1.9f, actorPos(a).z}, accA[a], headA[a]);
      damageActor(a, accA[a], kPlayerId, headA[a], player_.pos, d.name.c_str());  // en un cliente de red no hace nada: el anfitrión decide con el mensaje shot
    }
  if (nrole_ != NetRole::Off && nStarted_) {
    netFx(kPlayerId, d, muzzle_, shotEnd_, shotEndN_);
    if (nrole_ == NetRole::Client) netSendShot(&d, accA, headA, false);
  }
}

void Game::spawnProjectile(const Vec3& o, const Vec3& dir) {
  spawnProjectileImpl(kPlayerId, o, dir, wpn_.cur().def);
  if (nrole_ == NetRole::Off || !nStarted_) return;
  auto r = [](float x) { return std::round(x * 100.0f) / 100.0f; };
  const Vec3 v = dir * wpn_.cur().def->projSpeed;
  using nlohmann::json;
  netSendAll(json{{"t", "proj"}, {"id", std::string("r") + std::to_string((int)(time_ * 100))}, {"by", myNid_}, {"o", json::array({r(o.x), r(o.y), r(-o.z)})}, {"v", json::array({r(v.x), r(v.y), r(-v.z)})}});
}

void Game::spawnProjectileImpl(int owner, const Vec3& o, const Vec3& dir, const WeaponDef* def) {
  if (!def) return;
  for (auto& p : proj_) {
    if (p.on) continue;
    p.on = true; p.def = def; p.pos = o + dir * 0.8f; p.vel = dir * def->projSpeed; p.life = def->projLife; p.owner = owner;
    return;
  }
}

void Game::explode(const Projectile& p, const Vec3& c) {
  const WeaponDef& d = *p.def;
  const float R = d.projRadius;
  if (nrole_ == NetRole::Client) return;  // el efecto llega con `boom` del anfitrión
  boomFx(c, R);
  if (nrole_ == NetRole::Host && nStarted_) nhost_.broadcast(nlohmann::json{{"t", "boom"}, {"id", ""}, {"p", nlohmann::json::array({std::round(c.x * 100.0f) / 100.0f, std::round(c.y * 100.0f) / 100.0f, std::round(-c.z * 100.0f) / 100.0f})}, {"r", R}});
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
  for (int a = p.owner == kPlayerId ? 1 : 0; a < actorCount(); ++a) {  // el jugador solo recibe aquí el daño de cohetes ajenos
    if (!actorAlive(a) || friends(p.owner, a)) continue;
    const Vec3 ap = actorPos(a), tp{ap.x, ap.y + 1.0f, ap.z};
    const float dist = length(tp - c);
    if (dist >= R) continue;
    if (dist >= 0.9f) {
      const Vec3 dir = (tp - c) * (1.0f / dist);
      float wd;
      Vec3 wn;
      if (world_.raycast(c, dir, dist, wd, wn)) continue;
    }
    const float dmg = d.dmg * std::max(0.15f, 1.0f - dist / R);
    if (p.owner == kPlayerId) { hitT_ = 0.13f; hitHead_ = false; fx_.damageNumber({ap.x, ap.y + 1.9f, ap.z}, dmg, false); }
    damageActor(a, dmg, p.owner, false, c, d.name.c_str());
  }
  if (p.owner == kPlayerId) {  // autodaño al jugador (el empuje de abajo es el salto con cohete)
    const Vec3 tp{player_.pos.x, player_.pos.y + 1.0f, player_.pos.z};
    const float dist = length(tp - c);
    if (dist < R && !pv_.dead) damageActor(kPlayerId, d.dmg * std::max(0.15f, 1.0f - dist / R), kPlayerId, false, c, d.name.c_str());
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
      const RayResult h = castRay(p.pos, dir, L + 0.15f, p.owner);
      if (h.kind != RayResult::None) { p.on = false; explode(p, p.pos + dir * h.dist); continue; }
    }
    p.pos += step;
    if (p.life <= 0) { p.on = false; explode(p, p.pos); }
  }
}

/* ---------- armas del suelo ---------- */

void Game::spawnDrop(const WeaponSlot& s) {
  const Vec3 f = forwardFromAngles(player_.yaw, 0);
  spawnDropAt(s, {player_.pos.x + f.x * 2.2f, player_.pos.y, player_.pos.z + f.z * 2.2f});
}

void Game::spawnDropAt(const WeaponSlot& s, const Vec3& pos) {
  if (!s.def || nrole_ == NetRole::Client) return;  // en red solo el anfitrión crea armas sueltas y las difunde (`drop`)
  char id[20] = {0};
  if (nrole_ == NetRole::Host && nStarted_) std::snprintf(id, sizeof id, "d%dh", dropCtr_++);
  PickSpot* sp = addDrop(s.def, s.ammo, s.reserve, pos, id);
  if (sp && id[0]) netBroadcastDrop(*sp);
}

PickSpot* Game::addDrop(const WeaponDef* def, int ammo, int reserve, const Vec3& pos, const char* id) {
  if (!def) return nullptr;
  PickSpot* slot = nullptr;
  for (size_t i = mapPickCount_; i < picks_.size(); ++i) if (!picks_[i].on) { slot = &picks_[i]; break; }
  if (!slot) {
    if (picks_.size() >= mapPickCount_ + kMaxDrops) return nullptr;
    picks_.emplace_back();  // sin reasignar: la capacidad se reservó en setupObjects
    slot = &picks_.back();
  }
  slot->def = def; slot->drop = true; slot->on = true; slot->used = false; slot->ttl = kDropTtl;
  slot->pos = pos;
  slot->ammo = ammo; slot->reserve = reserve;
  std::snprintf(slot->did, sizeof slot->did, "%s", id ? id : "");
  return slot;
}

void Game::pickConsumed(int idx) {
  if (nrole_ != NetRole::Host || !nStarted_) return;
  const PickSpot& s = picks_[(size_t)idx];
  if (s.drop) { if (s.did[0]) nhost_.broadcast(nlohmann::json{{"t", "dropgone"}, {"id", std::string(s.did)}}); }
  else nhost_.broadcast(nlohmann::json{{"t", "pk"}, {"i", idx}, {"on", 0}});
}

/// Anfitrión: concede un arma a un jugador remoto si sigue disponible y está cerca (`grant` de Game.js) y le envía `got`.
void Game::netGrantPick(int actor, int conn, const nlohmann::json& j) {
  Bot& b = bots_[(size_t)(actor - 1)];
  const std::string kind = net::jstr(j, "kind");
  int idx = -1;
  if (kind == "spawn") { const int i = net::jint(j, "id", -1); if (i >= 0 && (size_t)i < mapPickCount_) idx = i; }
  else if (kind == "drop" && j.contains("id") && j["id"].is_string()) {
    const std::string id = j["id"].get<std::string>();
    for (size_t i = mapPickCount_; i < picks_.size(); ++i) if (picks_[i].on && id == picks_[i].did) idx = (int)i;
  }
  if (idx < 0) return;
  PickSpot& s = picks_[(size_t)idx];
  if (!s.on || !s.def || std::hypot(b.ps.pos.x - s.pos.x, b.ps.pos.z - s.pos.z) > 3.5f) return;
  const WeaponDef* def = s.def;
  const int a = s.drop ? s.ammo : def->mag, r = s.drop ? s.reserve : def->reserve;
  s.on = false; s.respawnT = kPickRespawn;
  pickConsumed(idx);
  const nlohmann::json* cw = j.contains("cw") && j["cw"].is_object() ? &j["cw"] : nullptr;
  if (cw) {
    const WeaponDef* cd = weapons_.find(net::jstr(*cw, "k"));
    if (cd && cd != def) {
      WeaponSlot ws; ws.def = cd; ws.ammo = std::max(0, std::min(cd->mag, net::jint(*cw, "a"))); ws.reserve = std::max(0, std::min(WeaponState::ammoCap(*cd), net::jint(*cw, "r")));
      const Vec3 f = forwardFromAngles(b.ps.yaw, 0);
      spawnDropAt(ws, {b.ps.pos.x + f.x * 2.4f, b.ps.pos.y, b.ps.pos.z + f.z * 2.4f});
    }
  }
  nhost_.send(conn, nlohmann::json{{"t", "got"}, {"w", def->key}, {"a", a}, {"r", r}});
}

void Game::updatePickups(float dt, InputState& in, bool pressPickup) {
  pickCd_ -= dt;
  int near = -1;
  float best = kReach;
  for (int i = 0; i < (int)picks_.size(); ++i) {
    PickSpot& s = picks_[(size_t)i];
    if (nrole_ == NetRole::Client) {}  // en red el anfitrión manda: `pk`, `drop` y `dropgone`
    else if (s.drop) {
      if (s.on) { s.ttl -= dt; if (s.ttl <= 0) { s.on = false; pickConsumed(i); } }
    } else if (!s.on) {
      s.respawnT -= dt;
      if (s.respawnT <= 0) { s.on = true; if (nrole_ == NetRole::Host && nStarted_) nhost_.broadcast(nlohmann::json{{"t", "pk"}, {"i", i}, {"on", 1}}); }
    }
    if (!s.on) continue;
    const float dx = player_.pos.x - s.pos.x, dz = player_.pos.z - s.pos.z, hd = std::sqrt(dx * dx + dz * dz);
    if (hd < best && std::fabs(player_.pos.y - s.pos.y) < 1.6f) { best = hd; near = i; }
  }
  nearPick_ = near;
  hasPrompt_ = false;
  if (near < 0 || pickCd_ > 0) return;
  PickSpot& s = picks_[(size_t)near];
  const WeaponDef* def = pdef(s.def);
  const bool owned = wpn_.cur().def == def || wpn_.other().def == def;
  auto consume = [&]() { s.on = false; s.respawnT = kPickRespawn; pickConsumed(near); };
  if (nrole_ == NetRole::Client) {  // el anfitrión decide: se pide y llega `got` (como requestPick de la web)
    pickReqT_ -= dt;
    auto request = [&](bool swap) {
      nlohmann::json q{{"t", "pick"}, {"kind", s.drop ? "drop" : "spawn"}, {"id", s.drop ? nlohmann::json(std::string(s.did)) : nlohmann::json(near)}};
      if (swap && wpn_.cur().def) q["cw"] = nlohmann::json{{"k", wpn_.cur().def->key}, {"a", wpn_.cur().ammo}, {"r", wpn_.cur().reserve}};
      else q["cw"] = nullptr;
      ncli_.send(q);
      pickReqT_ = 0.6f;
    };
    if (owned) { if (!def->hasHeat && pickReqT_ <= 0) for (const WeaponSlot* sl : {&wpn_.cur(), &wpn_.other()}) if (sl->def == def && sl->reserve < WeaponState::ammoCap(*def)) { request(false); break; } return; }
    std::snprintf(prompt_, sizeof prompt_, in.touch.enabled ? "RECOGER %s" : "E  RECOGER %s", def->shortName.c_str());
    hasPrompt_ = true;
    if (pressPickup && pickReqT_ <= 0) request(true);
    return;
  }
  if (owned) {  // misma arma: reabastece al pasar por encima
    const int amount = s.drop ? s.ammo + s.reserve : def->mag + def->reserve;
    if (!def->hasHeat && wpn_.addAmmo(def, amount)) {
      consume();
      audio().play(Snd::Pick);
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
  audio().play(Snd::Pick);
}

/* ---------- bucle ---------- */

void Game::stepFixed(InputState& input, bool first) {
  savePrev();
  stepMatch(kStep);
  InputState still;  // durante la cuenta atrás solo se puede mirar
  if (freezeT_ > 0) still.touch.enabled = input.touch.enabled;
  InputState& in = freezeT_ > 0 ? still : input;
  const bool dead = pv_.dead;
  crouchK_ += ((!dead && in.crouch ? 1.0f : 0.0f) - crouchK_) * std::min(1.0f, kStep * 10.0f);
  ControllerParams cp = params_;
  cp.speed *= (1.0f - crouchK_ * 0.45f) * (1.0f - wpn_.ads() * 0.25f) * (wpn_.cur().def ? wpn_.cur().def->moveK : 1.0f);  // agachado -45 %, apuntar -25 %, accesorios
  controllerStep(player_, cp, world_, kStep, dead ? 0.0f : in.moveY, dead ? 0.0f : in.moveX, !dead && in.jump && crouchK_ < 0.5f);
  if (applyPads(player_)) audio().play(Snd::Pad);
  nFallCd_ = std::max(0.0f, nFallCd_ - kStep);
  const bool lava = map_.killY > -1e8f && player_.pos.y < map_.killY, abyss = player_.pos.y < params_.fallLimit;
  if (nrole_ == NetRole::Client) {  // el anfitrión decide: se le avisa de la caída (una vez por segundo)
    if ((lava || abyss) && !dead && nFallCd_ <= 0) { nFallCd_ = 1.0f; ncli_.send(nlohmann::json{{"t", "fall"}}); }
    if (abyss && dead) respawn(spawnIndex_ + 1);
  } else {
    if (lava && !dead) damageActor(kPlayerId, 999.0f, kPlayerId, false, player_.pos, "lava");  // la lava mata
    if (abyss) { if (!dead) damageActor(kPlayerId, 999.0f, kPlayerId, false, player_.pos, "vacio"); else respawn(spawnIndex_ + 1); }
  }
  WeaponInput wi;
  if (!dead) {
    wi.fire = in.fire && throwT_ <= 0 && meleeT_ <= 0; wi.firePressed = first && in.firePress; wi.ads = in.ads;
    wi.reload = first && in.reloadPress; wi.swap = first && in.switchPress;
  }
  // golpe de cuchillo (web: 0,55 s, el daño cae a mitad; 50 de daño a 2,4 m)
  if (!dead && first && in.meleePress && meleeT_ <= 0 && throwT_ <= 0 && !wpn_.reloading()) { meleeT_ = 0.55f; meleeDone_ = false; }
  if (meleeT_ > 0) {
    meleeT_ -= kStep;
    if (!meleeDone_ && meleeT_ <= 0.3f) { meleeDone_ = true; if (!dead) doMelee(); }
    if (dead) meleeT_ = 0;
  }
  // granada del jugador: pulsar (G / GRANADA) arranca el lanzamiento; la granada sale 0,3 s después (animación de la web: gr_release)
  if (!dead && first && in.grenadePress && grenades_ > 0 && throwT_ <= 0 && !wpn_.reloading()) { --grenades_; throwT_ = 0.3f; audio().play(Snd::GrPin); }
  else if (!dead && first && in.grenadePress && grenades_ <= 0 && throwT_ <= 0) audio().play(Snd::Empty);
  if (throwT_ > 0 && (throwT_ -= kStep) <= 0) {
    throwT_ = 0;
    if (!dead) {
      const Vec3 d = forwardFromAngles(player_.yaw, player_.pitch), right = normalize(cross(d, Vec3{0, 1, 0}));
      throwGrenade(kPlayerId, eye() + d * 0.6f - right * 0.12f + Vec3{0, -0.12f, 0}, d * 17.0f + Vec3{0, 3.5f, 0});
    }
  }
  wpn_.step(kStep, wi, ev_);
  if (ev_.swapped && wpn_.cur().def) { setTip(wpn_.cur().def->name.c_str()); audio().play(Snd::Swap); }
  if (!dead) {
    if (ev_.reloadStarted && wpn_.cur().def) rlPartial_ = wpn_.cur().ammo > 0 && !wpn_.cur().def->shells;
    const float rp = wpn_.reloadProgress();
    reloadSounds(prevRl_, rp);
    prevRl_ = rp;
    if (ev_.chargeStarted && wpn_.cur().def) audio().play(Snd::Charge, 0.7f, nullptr, wpn_.cur().def->charge);
    if (ev_.emptyClick) audio().play(Snd::Empty);
    if (ev_.overheated) audio().play(Snd::Vent, 0.5f);
  }
  for (int i = 0; i < ev_.shots; ++i) fireShot();
  if (!dead) updatePickups(kStep, in, first && in.pickupPress);
  else hasPrompt_ = false;
  updateProjectiles(kStep);
  updateGrenades(kStep);
  for (auto& m : dummies_) {
    m.flash = std::max(0.0f, m.flash - kStep);
    if (m.dead && (m.respawnT -= kStep) <= 0) { m.dead = false; m.hp = m.maxHp; }
  }
  // vida, escudo, bots y bajas
  if (nrole_ != NetRole::Client) pv_.tick(time_, kStep);  // en un cliente la vida llega por la red
  stepBots(kStep);
  if (dead) { deadT_ += kStep; if (time_ >= pv_.respawnAt && nrole_ != NetRole::Client) respawnActor(kPlayerId); }
  if (((nrole_ == NetRole::Host && nStarted_) || nrole_ == NetRole::Off) && !roundOver_ && !useDummies_ && freezeT_ <= 0) {  // límite de tiempo de la partida (web: 600 s)
    roundT_ -= kStep;
    if (roundT_ <= 0) {
      int best = 0;
      for (int i = 1; i < actorCount(); ++i) if (vitalsOf(i).kills > vitalsOf(best).kills && !bots_[(size_t)(i - 1)].gone) best = i;
      pendingWinner_ = best;
    }
  }
  hurtFlash_ = std::max(0.0f, hurtFlash_ - kStep);
  for (auto& h : hitInd_) h.t = std::max(0.0f, h.t - kStep);
  for (auto& f : feed_) f.t = std::max(0.0f, f.t - kStep);
  fx_.update(kStep);
  time_ += kStep;
  flashT_ = std::max(0.0f, flashT_ - kStep);
  // ¿la mira apunta a un enemigo?
  const RayResult ar = castRay(eye(), aimDir(), 120.0f, kPlayerId);
  enemyAimed_ = ar.kind == RayResult::Dummy || ar.kind == RayResult::Actor;
}

void Game::doMelee() {
  const RayResult r = castRay(eye(), aimDir(), 2.4f, kPlayerId);
  if (r.kind == RayResult::Actor) {
    hitT_ = 0.13f; hitHead_ = false;
    if (nrole_ == NetRole::Client) { float a[kMaxActors] = {}; bool h[kMaxActors] = {}; a[r.actor] = kMeleeDamage; netSendShot(nullptr, a, h, true); }
    else damageActor(r.actor, kMeleeDamage, kPlayerId, false, player_.pos, "golpe");
  }
  else if (r.kind == RayResult::Dummy) { hitT_ = 0.13f; hitHead_ = false; damageDummy(r.dummy, kMeleeDamage, false); }
}

void Game::simIdle(float dt) {  // en red la partida sigue corriendo con el menú de pausa o los resultados abiertos (el jugador quieto)
  acc_ += dt > 0.1f ? 0.1f : dt;
  idle_ = InputState{};
  int guard = 0;
  while (acc_ >= kStep && guard++ < 6) {
    stepFixed(idle_, false);
    if (pendingWinner_ >= 0) { const int w = pendingWinner_; pendingWinner_ = -1; endMatch(w); }
    acc_ -= kStep;
  }
}

void Game::update(float dt, InputState& in) {
  if (dt > 1e-4f) fps_ += (1.0f / dt - fps_) * 0.05f;
  netUpdate(dt);
  if (in.touch.enabled && renderer_.width() > 0) layoutTouchHud(in.touch, (float)renderer_.width(), (float)renderer_.height(), in.insets, touchCfg_);
  insets_ = in.insets;
  if (screen_ != Screen::Playing) {  // menús: la simulación está en pausa; el fondo es la escena congelada con la cámara girando despacio
    menuT_ += dt;
    amb_.update(dt > 0.1f ? 0.1f : dt);
    const bool live = nrole_ != NetRole::Off && nStarted_ && (screen_ == Screen::Paused || screen_ == Screen::Results || ((screen_ == Screen::Settings || (screen_ == Screen::HudEdit && hudBack_ == Screen::Settings)) && settingsBack_ == Screen::Paused) ||
                                                                 (screen_ == Screen::HudEdit && hudBack_ == Screen::Paused));
    if (live) simIdle(dt); else time_ += dt > 0.1f ? 0.1f : dt;
    if (screen_ == Screen::Customize || screen_ == Screen::Armory) player_.yaw += dt * 0.12f;
    layoutUi();
    if (in.backPress) { if (!handleBack()) quit_ = true; else audio().play(Snd::UiBack); }
    else {
    auto tapAt = [&](float tx, float ty) {
      for (int i = 0; i < uiN_; ++i) {
        const UiBtn& b = ui_[i];
        if (b.id == 0) continue;  // etiquetas (p. ej. la fila "CALIDAD" de Ajustes, que ocupa todo el ancho): no tapan los botones de encima
        if (tx >= b.x && tx <= b.x + b.w && ty >= b.y && ty <= b.y + b.h) {
          if (b.kind == KRow && screen_ == Screen::Menu) {  // como `onpointerdown: mFocus(i)` de la web: la selección salta a la fila pulsada (suena ui_move y luego ui_ok)
            if (menuSel_ != i) audio().play(Snd::UiMove);
            menuSel_ = i;
          }
          uiSound(b.id, b.kind, b.sel);
          pressId_ = b.id; pressT_ = menuT_;
          uiAction(b.id);
          break;
        }
      }
    };
    if (screen_ == Screen::HudEdit) hudEditInput(in);
    // Personalizar: la fila de pestañas se arrastra con el dedo (o el ratón); un toque sin mover elige la pestaña al soltar
    const float dtc = dt > 0.1f ? 0.1f : dt, kk = uiDesignH((float)renderer_.width(), (float)renderer_.height()) / 720.0f;
    const bool strip = screen_ == Screen::Customize && tabMax_ > 0 && in.uiX >= tabStrip_[0] && in.uiX <= tabStrip_[2] && in.uiY >= tabStrip_[1] && in.uiY <= tabStrip_[3];
    if (screen_ != Screen::Customize) { tabDrag_ = false; tabVel_ = 0; }
    if (in.uiTap && strip && !tabDrag_) { tabDrag_ = true; tabMoved_ = false; tabX0_ = tabLastX_ = in.uiX; tabY0_ = in.uiY; tabS0_ = tabScroll_; tabVel_ = 0; }
    else if (in.uiTap && !tabDrag_ && screen_ == Screen::Customize && in.uiX < tabStrip_[0] && !spinDrag_) {
      spinDrag_ = true; spinMoved_ = false; spinX0_ = spinLastX_ = in.uiX; spinY0_ = in.uiY; spin0_ = custSpin_; spinVel_ = 0;
    } else if (in.uiTap && !tabDrag_) tapAt(in.uiX, in.uiY);
    if (screen_ != Screen::Customize) spinDrag_ = false;
    if (spinDrag_) {  // girar el soldado: 360° por cada ~1,4 anchos de pantalla de diseño
      const float dx = in.uiX - spinX0_, kr = 6.2832f / (1800.0f * kk);
      if (std::fabs(dx) > 8.0f * kk) spinMoved_ = true;
      if (spinMoved_) { custSpin_ = spin0_ + dx * kr; spinVel_ += ((in.uiX - spinLastX_) * kr / std::max(dtc, 1e-3f) - spinVel_) * 0.5f; }
      spinLastX_ = in.uiX;
      if (!in.uiHeld || in.uiRelease) { spinDrag_ = false; if (!spinMoved_) { spinVel_ = 0; tapAt(spinX0_, spinY0_); } }
    } else if (std::fabs(spinVel_) > 0.05f) { custSpin_ += spinVel_ * dtc; spinVel_ *= std::exp(-4.0f * dtc); }
    else spinVel_ = 0;
    if (tabDrag_) {
      const float dx = in.uiX - tabX0_;
      if (std::fabs(dx) > 10.0f * kk) tabMoved_ = true;
      if (tabMoved_) {
        tabManual_ = true;
        tabScroll_ = std::max(0.0f, std::min(tabMax_, tabS0_ - dx));
        tabVel_ += ((tabLastX_ - in.uiX) / std::max(dtc, 1e-3f) - tabVel_) * 0.5f;
      }
      tabLastX_ = in.uiX;
      if (!in.uiHeld || in.uiRelease) { tabDrag_ = false; if (!tabMoved_) { tabVel_ = 0; tapAt(tabX0_, tabY0_); } }
    } else if (std::fabs(tabVel_) > 5.0f * kk) {  // inercia al soltar
      tabScroll_ += tabVel_ * dtc; tabVel_ *= std::exp(-5.0f * dtc);
      if (tabScroll_ <= 0 || tabScroll_ >= tabMax_) { tabScroll_ = std::max(0.0f, std::min(tabMax_, tabScroll_)); tabVel_ = 0; }
    } else tabVel_ = 0;
    }
    in.uiTap = in.backPress = in.uiRelease = false;
    in.lookDX = in.lookDY = 0;
    in.firePress = in.reloadPress = in.switchPress = in.pickupPress = in.grenadePress = in.meleePress = false;
    return;
  }
  if (in.backPress) { in.backPress = false; handleBack(); return; }
  if (in.touch.enabled && pv_.dead) {  // al caer se sueltan los interruptores: se reaparece de pie y sin apuntar
    in.ads = in.crouch = false;
    in.touch.btn[BtnAds].on = in.touch.btn[BtnCrouch].on = false;
  }
  // Vista: se aplica por fotograma (menor latencia) y se consume. Con zoom la sensibilidad baja en proporción.
  amb_.update(dt > 0.1f ? 0.1f : dt);
  const float sens = lookSensitivity * set_.sens * (fov_ / kBaseFov);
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
  while (acc_ >= kStep && guard++ < 6 && screen_ == Screen::Playing) {
    stepFixed(in, first);
    if (pendingWinner_ >= 0) { const int w = pendingWinner_; pendingWinner_ = -1; endMatch(w); }
    first = false; ran = true;
    acc_ -= kStep;
  }
  if (ran) in.firePress = in.reloadPress = in.switchPress = in.pickupPress = in.grenadePress = in.meleePress = false;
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

/// Cámara del menú principal: la misma órbita que `camFor('main')` de menu.js (ArcRotateCamera alpha = pi/2 + 0,5 + 0,25 t, beta 1,38, radio 4,2, fov 0,8,
/// objetivo sobre el soldado) con el desplazamiento de pantalla que lo deja a la derecha. Las cuentas se hacen en el sistema de Babylon y se pasan al nativo (z invertida).
void Game::menuCamera(CameraView& cam) {
  const Vec3 sc = map_.showcase;
  const float aspect = (float)renderer_.width() / (float)std::max(1, renderer_.height());
  const bool touch = aspect > 2.0f;
  float tr = 4.2f, ty = 0.9f, tx = touch ? 2.2f : 1.3f, alpha = 1.5708f + 0.5f + 0.25f * menuT_;
  if (screen_ == Screen::Customize) {
    // customize.js: focus(vista) con radio/altura de VIEWS (cabeza 1,6/1,62; torso 2,1/1,2; piernas 2,3/0,45; entero 4,3/0,9) y el soldado a la izquierda del panel
    static const int kView[8] = {0, 1, 1, 1, 2, 1, 1, 3};  // casco, pecho, hombros (x2), rodillas, mochila, emblema (torso, como la web), colores -> cabeza/torso/piernas/entero
    static const float kR[4] = {1.6f, 2.1f, 2.3f, 4.3f}, kY[4] = {1.62f, 1.2f, 0.45f, 0.9f};
    const int v = kView[std::max(0, std::min(7, custCat_))];
    tr = kR[v]; ty = kY[v]; tx = (touch ? -1.5f : -1.0f) * (tr / 4.3f);
    alpha = 1.5708f - 0.45f + std::sin(menuT_ * 0.35f) * 0.25f - custSpin_;  // custSpin_: giro con el dedo
  }
  const float dt = std::max(0.0f, std::min(0.1f, menuT_ - camT_));
  camT_ = menuT_;
  const float e = screen_ == Screen::Customize ? 1.0f - std::exp(-dt * 11.0f) : 1.0f;  // transición suave entre vistas (f = 0,18 por fotograma en la web)
  if (screen_ == Screen::Customize) { camR_ += (tr - camR_) * e; camY_ += (ty - camY_) * e; camX_ += (tx - camX_) * e; }
  else { camR_ = tr; camY_ = ty; camX_ = tx; }
  const float beta = 1.38f;
  const Vec3 t{sc.x, sc.y + camY_, sc.z};
  {  // si una caja o pared queda entre la cámara y el soldado, la cámara se acerca con suavidad
    const Vec3 d{std::cos(alpha) * std::sin(beta), std::cos(beta), -std::sin(alpha) * std::sin(beta)}, side = normalize(cross(d, Vec3{0, 1, 0})) * 0.3f;
    float free = 1e9f;
    for (const Vec3& o : {t, t + side, t - side, Vec3{t.x, sc.y + 0.35f, t.z}}) { const float h = world_.raycast(o, d, camR_ + 0.4f); if (h >= 0) free = std::min(free, h - 0.35f); }
    free = clampf(free, 1.6f, camR_);
    camFree_ += (free - camFree_) * (camFree_ > camR_ * 2 ? 1.0f : 1.0f - std::exp(-dt * 6.0f));
  }
  const float R = std::min(camR_, camFree_);
  const Vec3 eye0{t.x + R * std::cos(alpha) * std::sin(beta), t.y + R * std::cos(beta), t.z - R * std::sin(alpha) * std::sin(beta)};
  const Vec3 f = normalize(t - eye0);
  cam.yaw = std::atan2(-f.x, -f.z); cam.pitch = std::asin(clampf(f.y, -1, 1)); cam.fovY = 0.8f;
  cam.eye = eye0 - normalize(cross(f, Vec3{0, 1, 0})) * camX_;
}

void Game::savePrev() {
  prev_.player = player_.pos; prev_.crouch = crouchK_;
  for (size_t i = 0; i < bots_.size() && i < (size_t)kMaxBots; ++i) { prev_.bot[i] = bots_[i].ps.pos; prev_.botYaw[i] = bots_[i].ps.yaw; }
  for (int i = 0; i < kMaxProjectiles; ++i) prev_.proj[i] = proj_[i].pos;
  for (int i = 0; i < kMaxGrenades; ++i) prev_.gren[i] = gren_[i].pos;
}

void Game::swapInterp(bool on) {
  const size_t nb = std::min(bots_.size(), (size_t)kMaxBots);
  if (!on) {
    player_.pos = real_.player; crouchK_ = real_.crouch; time_ = realTime_;
    for (size_t i = 0; i < nb; ++i) { bots_[i].ps.pos = real_.bot[i]; bots_[i].ps.yaw = real_.botYaw[i]; }
    for (int i = 0; i < kMaxProjectiles; ++i) proj_[i].pos = real_.proj[i];
    for (int i = 0; i < kMaxGrenades; ++i) gren_[i].pos = real_.gren[i];
    return;
  }
  const float a = clampf(acc_ / kStep, 0, 1);
  // un salto de más de 1,5 m en un paso es una aparición, no un movimiento: se dibuja donde está
  auto mid = [a](Vec3& cur, const Vec3& prev, Vec3& real) { real = cur; const Vec3 d = cur - prev; if (dot(d, d) < 2.25f) cur = prev + d * a; };
  mid(player_.pos, prev_.player, real_.player);
  real_.crouch = crouchK_; crouchK_ = prev_.crouch + (crouchK_ - prev_.crouch) * a;
  realTime_ = time_; time_ += acc_ - kStep;
  for (size_t i = 0; i < nb; ++i) {
    mid(bots_[i].ps.pos, prev_.bot[i], real_.bot[i]);
    real_.botYaw[i] = bots_[i].ps.yaw;
    bots_[i].ps.yaw = prev_.botYaw[i] + std::remainder(bots_[i].ps.yaw - prev_.botYaw[i], 6.2831853f) * a;
  }
  for (int i = 0; i < kMaxProjectiles; ++i) mid(proj_[i].pos, prev_.proj[i], real_.proj[i]);
  for (int i = 0; i < kMaxGrenades; ++i) mid(gren_[i].pos, prev_.gren[i], real_.gren[i]);
}

void Game::render(const InputState& in) {
  if (!glReady_) return;
  swapInterp(true);
  renderFrame(in);
  swapInterp(false);
}

void Game::renderFrame(const InputState& in) {
  CameraView cam;
  cam.eye = eye();
  cam.yaw = player_.yaw + wpn_.viewYaw(); cam.pitch = player_.pitch + wpn_.viewPitch();
  const bool showcase = screen_ == Screen::Customize || screen_ == Screen::Armory || sceneOrbit();
  cam.fovY = fov_;
  if (showcase) { cam.yaw = player_.yaw; cam.pitch = 0; cam.eye.y = player_.pos.y + params_.eye; }
  if (sceneOrbit()) menuCamera(cam);
  renderer_.setLook(amb_.look());  // menús y Personalizar usan el ambiente real (día/noche/clima) como la web: ya no es siempre de día
  const bool shop = screen_ == Screen::Armory && armView_ == 2 && shop_.gpu >= 0;
  renderer_.setMapVisible(!shop);
  // luces de punto del mapa: tenues de día, fuertes de noche; apagadas en el taller del Armero
  renderer_.setLightScale(shop ? 1.0f : 0.5f + 1.2f * amb_.night());
  renderer_.setStudioLight(shop ? 0.6f : (showcase ? 1.0f : 0.0f));
  if (shop) {
    // cámara y luz del taller (armory.js: ArcRotate alpha -90°, beta 0,85, fov 0,55; arma centrada en el hueco entre lista y tarjeta)
    const float W = (float)renderer_.width(), H = (float)renderer_.height(), a = uiDesignH(W, H) / 400.0f, beta = 0.85f;
    cam.fovY = 0.55f;
    const float hf = 2.0f * std::atan(std::tan(cam.fovY * 0.5f) * (W / H));
    const float L = 179 * a, R = 282 * a, free = std::max(160.0f, W - L - R - 20), need = 2.6f;
    const float D = clampf(need / (2.0f * std::tan(hf * 0.5f) * (free / W)), 3.0f, 16.0f);
    const float wpp = 2.0f * D * std::tan(hf * 0.5f) / W, dx = (L + (W - R)) / 2.0f - W / 2.0f;
    const Vec3 T{-dx * wpp, 0.1f, -0.1f};
    cam.eye = T + Vec3{0, D * std::cos(beta), D * std::sin(beta)};
    cam.yaw = 0; cam.pitch = -(1.5708f - beta);
    Look lk = amb_.look();
    lk.env.clear = {0.03f, 0.05f, 0.075f};
    lk.env.hemiSky = {0.95f, 0.88f, 0.8f}; lk.env.hemiGround = {0.55f, 0.48f, 0.42f};
    lk.env.sunDir = normalize(Vec3{-0.3f, -1.0f, -0.35f}); lk.env.sunColor = {1.25f, 1.1f, 0.9f};
    lk.skyTint = {0.45f, 0.42f, 0.4f};
    lk.env.density = 0; lk.emitTint = {1, 1, 1};
    renderer_.setLook(lk);
  }
  renderer_.timeSeconds = time_;
  renderer_.beginFrame(cam);

  // objetos del mundo: muñecos, armas del suelo, proyectiles
  for (const Dummy& m : dummies_) {
    if (showcase || m.dead) continue;
    const Vec3 dv = m.pos - cam.eye;
    if (dot(dv, dv) > 90.0f * 90.0f || !renderer_.inView({m.pos.x, m.pos.y + 1.0f, m.pos.z}, 1.5f)) continue;
    drawDummy(renderer_, m);
  }
  rebuildBotModels();
  for (size_t bi = 0; bi < bots_.size() && !showcase; ++bi) {
    const Bot& b = bots_[bi];
    if (b.gone || (b.vit.dead && !(soldierOk_ && rigs_[bi].deadT < 2.4f))) continue;
    const Vec3 dv = b.ps.pos - cam.eye;
    const float d2 = dot(dv, dv), cr = renderer_.casterRange();
    const bool vis = renderer_.inView({b.ps.pos.x, b.ps.pos.y + 1.0f, b.ps.pos.z}, 1.8f);
    if (d2 > 110.0f * 110.0f || (!vis && d2 > cr * cr)) {
      // sin dibujar también pasa el tiempo: que al volverse no empiece entonces la caída de quien ya llevaba rato muerto
      if (b.vit.dead) rigs_[bi].deadT += clampf(time_ - botDead_[bi], 0.0f, 0.1f); else rigs_[bi].deadT = 0;
      botDead_[bi] = time_;
      continue;
    }
    renderer_.setCasterOnly(!vis);  // justo fuera de cuadro: solo su sombra
    drawBot(b, (int)bi);
    renderer_.setCasterOnly(false);
  }
  for (int i = 0; i < (int)picks_.size() && !showcase; ++i) {
    const PickSpot& s = picks_[(size_t)i];
    if (!s.on) continue;
    const Vec3 dv = s.pos - cam.eye;
    const float d2 = dot(dv, dv);
    if (d2 > 70.0f * 70.0f || !renderer_.inView({s.pos.x, s.pos.y + 0.6f, s.pos.z}, 1.2f)) continue;
    if (s.drop && s.ttl < 5.0f && ((int)(s.ttl * 5.0f) & 1)) continue;  // parpadea antes de desaparecer
    const float bob = std::sin(time_ * 2.0f + (float)i) * 0.06f;
    const WeaponModel* pw = wmodelLod(s.def, wmodel(s.def));
    if (pw) {
      // el arma del suelo gira; el modelo mide ~0.6 m de largo, se centra en su punto medio
      Mat4 base = makeTRS({s.pos.x, s.pos.y + 0.9f + bob, s.pos.z}, 0, time_ * 1.5f + (float)i, 0, 1.4f);
      base = mul(base, makeTRS({0, 0, 0}, 0, 1.5708f, 0, 1.0f));
      drawWeaponGlb(renderer_, *pw, mul(base, makeTRS({0, 0, -0.1f}, 0, 0, 0, 1)), s.def->rgb(), 0, false, 0);
    } else {
      const Mat4 base = makeTRS({s.pos.x, s.pos.y + 0.9f + bob, s.pos.z}, 0, time_ * 1.5f + (float)i, 0, 1.15f);
      drawWeaponModel(renderer_, *s.def, base, 0, false, 0.12f);
    }
    renderer_.objPrism(makeTRS({s.pos.x, s.pos.y + 0.05f, s.pos.z}, 1.5708f, 0, 0, 1), 0.55f, 0.015f, 14, s.def->rgb(), 1.0f);
  }
  for (const auto& p : proj_) {
    if (!p.on || !renderer_.inView(p.pos, 1.0f)) continue;
    renderer_.objBox(makeTRS(p.pos, 0.4f, time_ * 9.0f, 0.2f, 1), {0.09f, 0.09f, 0.09f}, {1.0f, 0.55f, 0.15f}, 1.0f);
  }
  if (showcase) drawPreview3D(cam);
  drawGrenades(cam.eye);
  fx_.draw(renderer_, cam.eye);
  weather_.draw(renderer_, cam.eye, time_, amb_.fx(), amb_.fxIntensity(), Weather::countFor(renderer_.quality()));
  renderer_.flushWorld();

  if (screen_ != Screen::Playing) { drawUi(); renderer_.endFrame(); return; }

  // arma en pantalla
  if (wpn_.cur().def && !pv_.dead) {
    ViewmodelParams vp;
    vp.def = wpn_.cur().def;
    vp.ads = wpn_.ads(); vp.swapT = wpn_.swapProgress(); vp.reloadP = wpn_.reloadProgress(); vp.kick = wpn_.kick();
    vp.speed = std::sqrt(player_.vel.x * player_.vel.x + player_.vel.z * player_.vel.z); vp.time = time_; vp.grounded = player_.grounded;
    vp.melee = meleeT_ > 0 ? meleeT_ / 0.55f : 0;
    vp.wm = wmodelPlayer(vp.def); vp.flash = flashT_ / 0.06f; vp.flashRot = flashRot_; vp.heat = wpn_.cur().heat; vp.empty = wpn_.cur().ammo <= 0;
    for (int i = 0; i < 3; ++i) vp.hands[i] = hands_[i].gpu >= 0 ? &hands_[i] : nullptr;
    if (vp.def) { const AttachCfg ac = armoryCfg(vp.def->key); const auto dop = adata_.defOptic.find(vp.def->key); vp.ocular = (!ac.opt[0].empty() ? ac.opt[0] : (dop != adata_.defOptic.end() ? dop->second : std::string())) == "acog"; vp.vgrip = ac.opt[4] == "vert" || ac.opt[4] == "angled"; }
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
  hs.hitT = hitT_; hs.killT = killT_; hs.hitHead = hitHead_; hs.kills = pv_.kills; hs.fps = fps_;
  hs.prompt = hasPrompt_ ? prompt_ : nullptr;
  hs.tip = tip_; hs.tipT = tipT_;
  hs.touch = in.touch.enabled;
  hs.ins = in.insets;
  hs.nv = amb_.nightVision();
  hs.grenades = grenades_;
  if (wpn_.cur().def && wpn_.ads() > 0.8f) {  // aro de la óptica: radio = (r/d)/tan(fov/2) * alto/2
    const WeaponDef& cd = *wpn_.cur().def;
    // aro del ACOG (la mira 3D del accesorio elegido); con mira de 4 aumentos (def.scope) se dibuja el telescopio a pantalla completa
    const AttachCfg ac = armoryCfg(cd.key);
    const auto dop = adata_.defOptic.find(cd.key);
    const std::string optic = !ac.opt[0].empty() ? ac.opt[0] : (dop != adata_.defOptic.end() ? dop->second : std::string());
    const bool acog = optic == "acog" && !cd.scope;
    hs.ringPx = cd.scope ? H * 0.42f : (acog ? (0.0285f / 0.15f) * (H * 0.5f) / std::tan(kViewmodelFov * 0.5f) : 0.0f);
    hs.ringKind = cd.scope ? 2 : 1;
  }
  if (wpn_.cur().def) {  // tipo de mira montada (retícula propia al apuntar)
    const WeaponDef& cd = *wpn_.cur().def;
    const AttachCfg ac = armoryCfg(cd.key);
    const auto dop = adata_.defOptic.find(cd.key);
    const std::string optic = !ac.opt[0].empty() ? ac.opt[0] : (dop != adata_.defOptic.end() ? dop->second : std::string());
    hs.optic = cd.scope || optic == "scope4" ? 4 : optic == "acog" ? 3 : optic == "holo" ? 2 : optic == "red" ? 1 : 0;
    // la retícula se mueve un poco con el balanceo del arma (mismas frecuencias que el viewmodel al apuntar)
    hs.sway[0] = (std::sin(time_ * 0.9f) * 0.7f + std::sin(time_ * 2.3f) * 0.3f) * H * 0.0035f;
    hs.sway[1] = std::sin(time_ * 1.55f) * H * 0.003f;
  }
  hs.hp = pv_.hp; hs.sh = pv_.sh; hs.dead = pv_.dead; hs.respawnIn = std::max(0.0f, pv_.respawnAt - time_);
  hs.hurt = hurtFlash_ / 0.16f;
  for (int i = 0; i < 4; ++i) {
    const HitInd& h = hitInd_[i];
    if (h.t <= 0) continue;
    const Vec3 d{h.from.x - player_.pos.x, 0, h.from.z - player_.pos.z};
    const float sy = std::sin(player_.yaw), cy = std::cos(player_.yaw);
    const float fwdc = -sy * d.x - cy * d.z, rgt = cy * d.x - sy * d.z;
    hs.ind[i].ang = std::atan2(rgt, fwdc); hs.ind[i].a = h.t / 1.6f * 1.4f;
  }
  for (int i = 0; i < 4; ++i) {
    const Feed& f = feed_[i];
    hs.feed[i] = f.text; hs.feedA[i] = f.t > 0 ? f.t : 0;
    if (f.kill) hs.feedKill[i] = {f.killer[0] ? f.killer : nullptr, f.victim, f.icon, f.kt, f.vt, f.head, f.me};
  }
  hs.countdown = freezeT_;
  hs.medal = medal_; hs.medalSub = medalSub_; hs.medalT = medalT_;
  hs.ann = ann_; hs.annT = annT_; hs.annTone = annTone_;
  hs.killer = killerName_; hs.killerWpn = killerWpn_; hs.killerTeam = teams_ && killerId_ > 0 && killerId_ < actorCount() ? teamOf(killerId_) : -1;
  hs.shielded = spawnShielded(kPlayerId);
  if (nrole_ == NetRole::Client) { hs.ping = nPing_; hs.netBad = netSilence() > 1.5; }
  hs.time = time_; hs.showBoard = in.board; hs.showFps = !in.touch.enabled;
  hs.myKills = pv_.kills; hs.leadKills = pv_.kills; hs.leadMe = true;
  hs.timeSec = (int)std::ceil(std::max(0.0f, roundT_));
  hs.nBlips = 0;
  {
    const float sy = std::sin(player_.yaw), cy = std::cos(player_.yaw);
    for (int i = 1; i < actorCount(); ++i) {
      const Bot& b = bots_[(size_t)(i - 1)];
      if (b.gone) continue;
      if (b.vit.kills > hs.leadKills) { hs.leadKills = b.vit.kills; hs.leadMe = false; }
      if (b.vit.dead || hs.nBlips >= 12) continue;
      const Vec3 d{b.ps.pos.x - player_.pos.x, 0, b.ps.pos.z - player_.pos.z};
      HudState::Blip& bl = hs.blips[hs.nBlips++];
      bl.y = -sy * d.x - cy * d.z; bl.x = cy * d.x - sy * d.z;
      bl.fire = time_ - lastShot_[i] < 0.5f;
      bl.mate = friends(kPlayerId, i);
    }
  }
  hs.nScores = 0;
  for (int i = 0; i < actorCount() && hs.nScores < 12; ++i) {
    if (i > 0 && bots_[(size_t)(i - 1)].gone) continue;
    const int n = hs.nScores++;
    hs.scoreName[n] = actorName(i); hs.scoreKills[n] = vitalsOf(i).kills; hs.scoreMe[n] = i == 0;
    hs.scoreDeaths[n] = vitalsOf(i).deaths; hs.scoreTeam[n] = teamOf(i);
    hs.scoreAssists[n] = vitalsOf(i).assists; hs.scorePing[n] = i ? bots_[(size_t)(i - 1)].ping : (nrole_ == NetRole::Client ? nPing_ : 0);
  }
  if (bots_.empty()) hs.nScores = 0;
  hs.teams = teams_ && !useDummies_; hs.myTeam = pteam_; hs.teamScore[0] = teamScore_[0]; hs.teamScore[1] = teamScore_[1]; hs.teamLimit = kTeamKillLimit;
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
  for (const Bot& b : bots_) {  // compañeros: nombre siempre visible con una flecha; enemigos: nombre y barra de vida solo a la vista
    if (b.vit.dead || b.gone) continue;
    if (teams_ && b.team == pteam_) {
      const Vec3 top{b.ps.pos.x, b.ps.pos.y + 2.0f, b.ps.pos.z};
      const float d = length(top - cam.eye);
      float sx, sy;
      if (d < 1.0f || !renderer_.project(top, sx, sy)) continue;
      const float a = d < 30.0f ? 0.95f : 0.6f;
      renderer_.hudTri(sx - 6 * k, sy - 7 * k, sx + 6 * k, sy - 7 * k, sx, sy, 0.45f, 0.75f, 1.0f, a);
      if (d < 45.0f) hudTextCentered(renderer_, sx, sy - 27 * k, 1.7f * k, b.name, 0.6f, 0.83f, 1.0f, a);
      continue;
    }
    const Vec3 top{b.ps.pos.x, b.ps.pos.y + 1.95f, b.ps.pos.z};
    const float d = length(top - cam.eye);
    if (d > 45.0f || d < 1.0f || !los(cam.eye, top)) continue;
    float sx, sy;
    if (!renderer_.project(top, sx, sy)) continue;
    const float a = clampf((45.0f - d) / 15.0f, 0, 1);
    hudTextCentered(renderer_, sx, sy - 18 * k, 1.8f * k, b.name, teams_ ? 1.0f : b.color.x, teams_ ? 0.42f : b.color.y, teams_ ? 0.38f : b.color.z, a);
    const float w = 46.0f * k, f = (b.vit.hp + b.vit.sh) / (kHealthMax + kShieldMax);
    renderer_.hudRect(sx - w * 0.5f - 1, sy - 1, w + 2, 6 * k + 2, 0, 0, 0, 0.6f * a);
    renderer_.hudRect(sx - w * 0.5f, sy, w * f, 6 * k, 0.9f, 0.25f, 0.2f, 0.95f * a);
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
