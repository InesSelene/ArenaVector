// Bots y combate entre combatientes (jugador = 0, bots = 1..N): IA, daño con escudo/vida, bajas, reaparición y dibujo.
// Port de client/src/game/bots.js (sin granadas, que el nativo aún no tiene) con la dificultad «Veterano» fija.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "game.h"
#include "viewmodel.h"

namespace av {

namespace {
constexpr float kStep = 1.0f / 60.0f;
constexpr float kPickRespawn = 30.0f;
const BotDiff D;
const char* const kBotNames[Game::kMaxBots] = {"Kestrel", "Orion", "Vega", "Talos", "Nova", "Rook", "Zeta", "Lince", "Atlas", "Bruma", "Quasar"};
const char* const kBotWeapons[] = {"rifle", "rifle", "smg", "carbine", "rifle", "carbine"};  // tryhard: sin pistola ni escopeta de inicio (las recogen del suelo)
/// Armas que un bot sabe usar (el lanzacohetes y el arco no).
int wantOf(const std::string& k) {
  if (k == "rail" || k == "rifle" || k == "carbine") return 4;
  if (k == "smg" || k == "shotgun") return 3;
  if (k == "pistol") return 1;
  return 0;
}
float angDiff(float a, float b) { return std::atan2(std::sin(a - b), std::cos(a - b)); }
/// Yaw (convención del jugador: adelante = (-sin, -cos)) que mira hacia (dx, dz).
float yawOf(float dx, float dz) { return std::atan2(-dx, -dz); }
inline float hdist(const Vec3& a, const Vec3& b) { return std::hypot(a.x - b.x, a.z - b.z); }
// cajas de impacto de un combatiente (pies en pos)
inline Vec3 bodyC(const Vec3& p) { return {p.x, p.y + 0.65f, p.z}; }
inline Vec3 headC(const Vec3& p) { return {p.x, p.y + 1.5f, p.z}; }
const Vec3 kBodyH{0.36f, 0.65f, 0.36f}, kHeadH{0.18f, 0.18f, 0.18f};
}  // namespace

bool Game::los(const Vec3& a, const Vec3& b) const {
  const Vec3 d = b - a;
  const float L = length(d);
  if (L < 1e-3f) return true;
  return world_.raycast(a, d * (1.0f / L), L) < 0;
}

void Game::addFeed(const char* text) {
  for (int i = 3; i > 0; --i) feed_[i] = feed_[i - 1];
  std::snprintf(feed_[0].text, sizeof feed_[0].text, "%s", text);
  feed_[0].t = 5.0f;
}

bool Game::applyPads(PlayerState& s) {
  if (!s.grounded) return false;
  for (const MapPad& p : map_.pads)
    if (std::hypot(s.pos.x - p.pos.x, s.pos.z - p.pos.z) < 1.2f && s.pos.y < p.pos.y + 0.3f) { s.vel = p.vel; s.grounded = false; return true; }
  return false;
}

/* ---------- alta de bots y reaparición ---------- */

void Game::setupBots() {
  // los jugadores de red ya conectados se conservan (sin los huecos libres); los bots propios se crean de nuevo
  int keep = 0;
  for (size_t i = 0; i < bots_.size(); ++i) if (bots_[i].remote && !bots_[i].gone && keep++ != (int)i) { bots_[(size_t)keep - 1] = bots_[i]; bots_[(size_t)keep - 1].name = bots_[(size_t)keep - 1].nameBuf; }
  bots_.resize((size_t)keep);
  for (Bot& b : bots_) if (b.remote) b.name = b.nameBuf;
  bots_.reserve(kMaxBots);
  for (float& t : lastShot_) t = -99.0f;
  pv_ = Vitals{};
  teamScore_[0] = teamScore_[1] = 0;
  kickUntil_ = time_ + 1.0f;
  computeSides();
  if (useDummies_ || nrole_ == NetRole::Client) return;  // en un cliente todos los demás llegan por la red
  const int own = std::min(nrole_ == NetRole::Host ? netBotTarget() : botCount_, kMaxBots - keep);
  for (int i = 0; i < own; ++i) {
    const int t0 = teamCount(0), t1 = teamCount(1);
    Bot b;
    initOwnBot(b, (int)bots_.size(), t0 == t1 ? 1 - pteam_ : (t0 < t1 ? 0 : 1));
    bots_.push_back(std::move(b));
  }
  if (bots_.empty()) return;
  for (Bot& b : bots_) b.vit.dead = true;  // así nadie cuenta como ocupante de un punto hasta que aparece
  pv_.dead = true;
  for (int i = 0; i < actorCount(); ++i) respawnActor(i);
}

/// Bot propio recién creado: nombre e id de red que no use nadie y atuendo aleatorio (la armadura primaria se dibuja del color del equipo).
void Game::initOwnBot(Bot& b, int slot, int team) {
  b = Bot{};
  b.team = team;
  b.name = kBotNames[slot % kMaxBots];
  for (const char* n : kBotNames) {
    bool used = false;
    for (const Bot& o : bots_) used |= &o != &b && !o.gone && !std::strcmp(o.name, n);
    if (!used) { b.name = n; break; }
  }
  for (int k = 0; k < 2 * kMaxBots; ++k) { std::snprintf(b.nid, sizeof b.nid, "bot%d", k); bool used = false; for (const Bot& o : bots_) used |= &o != &b && !o.gone && !std::strcmp(o.nid, b.nid); if (!used) break; }
  b.lo = cdata_.loaded ? randomLoadout(cdata_, brng_) : Loadout{};
  b.color = rgbOf(b.lo.c1);
  b.wpn.rng.s ^= 0x9e3779b9u * (uint32_t)(slot + 1);
}

int Game::addOwnBot(int team) {
  int slot = -1;
  for (size_t i = 0; i < bots_.size() && slot < 0; ++i) if (bots_[i].gone) slot = (int)i;
  if (slot < 0) {
    if ((int)bots_.size() >= kMaxBots) return -1;
    bots_.emplace_back();
    slot = (int)bots_.size() - 1;
  }
  initOwnBot(bots_[(size_t)slot], slot, team);
  rigs_[slot] = SoldierRig{};
  botLoValid_[slot] = false;
  return slot + 1;
}

/* ---------- puntos de aparición por equipos ---------- */

/// Bases = los dos SPAWNS más alejados entre sí; la mitad de los puntos más cercana a cada base es de ese equipo. No hace falta marcar nada en el mapa.
void Game::computeSides() {
  const auto& sp = map_.spawns;
  const size_t n = sp.size();
  spawnSide_.assign(n, 0);
  size_t A = 0, B = 0;
  float far = -1;
  for (size_t i = 0; i < n; ++i) for (size_t j = i + 1; j < n; ++j) if (const float d = hdist(sp[i], sp[j]); d > far + 0.01f) { far = d; A = i; B = j; }
  std::vector<std::pair<float, size_t>> o;
  for (size_t i = 0; i < n; ++i) o.push_back({hdist(sp[i], sp[A]) - hdist(sp[i], sp[B]), i});
  std::sort(o.begin(), o.end());
  for (size_t k = 0; k < n; ++k) spawnSide_[o[k].second] = k < (n + 1) / 2 ? 0 : 1;
}

/// Al empezar la ronda, un punto libre de la mitad propia; después, lejos de los enemigos (y fuera de su vista) y cerca de los compañeros.
int Game::pickSpawnFor(int id) {
  const bool kick = teams_ && time_ < kickUntil_;
  int best = 0;
  float bs = -1e9f;
  for (size_t i = 0; i < map_.spawns.size(); ++i) {
    const Vec3& s = map_.spawns[i];
    const bool mine = !teams_ || i >= spawnSide_.size() || spawnSide_[i] == teamOf(id);
    if (kick && !mine) continue;
    float de = 45.0f, df = 40.0f;
    int busy = 0;
    bool seen = false;
    for (int o = 0; o < actorCount(); ++o) {
      if (o == id || !actorAlive(o)) continue;
      const Vec3 q = actorPos(o);
      const float d = length(q - s);
      busy += d < 3.0f;
      if (friends(id, o)) { df = std::min(df, d); continue; }
      de = std::min(de, d);
      if (!kick && !seen && d < 55.0f) seen = los({s.x, s.y + 1.5f, s.z}, {q.x, q.y + 1.5f, q.z});
    }
    const float sc = kick ? rr(0, 1.0f) - 10.0f * (float)busy : de - (seen ? 22.0f : 0.0f) - 0.25f * df + (mine ? 5.0f : 0.0f) - 12.0f * (float)busy + rr(0, 8.0f);
    if (sc > bs) { bs = sc; best = (int)i; }
  }
  return best;
}

Vec3 Game::spawnPosFor(int id, int spawn) const {
  const Vec3 s = map_.spawns[(size_t)spawn], base{s.x, s.y + 0.05f, s.z};
  auto freeAt = [&](const Vec3& p) {
    for (int o = 0; o < actorCount(); ++o) if (o != id && actorAlive(o) && length(actorPos(o) - p) < 1.1f) return false;
    return true;
  };
  if (freeAt(base)) return base;
  const Vec3 chest{s.x, s.y + 0.9f, s.z};
  for (const float r : {1.5f, 2.6f})
    for (int k = 0; k < 8; ++k) {
      const float a = 0.7854f * (float)k;
      const Vec3 u{std::cos(a), 0, std::sin(a)}, c = chest + u * r;
      if (world_.raycast(chest, u, r + 0.55f) >= 0) continue;       // pared en medio o pegada
      const float g = world_.raycast(c, {0, -1, 0}, 1.4f);
      if (g < 0 || std::fabs(g - 0.9f) > 0.35f) continue;           // sin suelo o a otra altura
      const Vec3 p{c.x, c.y - g + 0.05f, c.z};
      if (freeAt(p)) return p;
    }
  return base;
}

void Game::respawnActor(int id) {
  const int si = pickSpawnFor(id);
  const Vec3 at = spawnPosFor(id, si);
  matchSpawned(id);
  if (id == kPlayerId) {
    respawn(si);
    player_.pos = at;
    muzzle_ = eye();
    pv_.reset();
    grenades_ = 2; throwT_ = 0;
    wpn_.init(pw_);
    deadT_ = 0;
    netSpawned(id);
    return;
  }
  Bot& b = bots_[(size_t)(id - 1)];
  const Vec3 s = map_.spawns[(size_t)si];
  if (b.remote) {  // jugador de red: el anfitrión elige el punto y se lo comunica
    b.ps = PlayerState{};
    b.ps.pos = at;
    b.tp = b.ps.pos; b.tvalid = true; b.tyaw = b.ps.yaw = yawOf(-s.x, -s.z); b.tpitch = 0;
    b.snaps.clear(); ++b.spawnN;
    b.vit.reset(); b.st = Bot::Patrol; b.wpn.init(weapons_); b.crouch = false;
    netSpawned(id);
    return;
  }
  b.ps = PlayerState{};
  b.ps.pos = at;
  b.ps.yaw = yawOf(-s.x, -s.z);
  b.vit.reset();
  b.wpn.init(weapons_);
  b.wpn.equip(1, nullptr, 0, 0);
  const WeaponDef* d = weapons_.find(kBotWeapons[(size_t)(rnd() * 6.0f) % 6]);
  if (d) b.wpn.equip(0, d, d->mag, d->reserve);
  b.st = Bot::Patrol; b.plen = 0; b.pi = 0; b.goal = -1; b.tid = -1; b.hasLast = b.hasThreat = false; b.gk = 0;
  b.react = 0; b.pauseT = b.pulseT = 0; b.coverCd = 0; b.think = 0.2f;
  b.grens = 2; b.grenCd = 6.0f + rr(0, 8.0f);
  netSpawned(id);
}

/* ---------- daño y bajas ---------- */

void Game::damageActor(int victim, float amt, int attacker, bool head, const Vec3& from, const char* weapon) {
  if (victim < 0 || victim >= actorCount()) return;
  if (nrole_ == NetRole::Client || roundOver_) return;  // en un cliente decide el anfitrión; terminada la ronda ya no hay daño
  if (friends(victim, attacker)) return;  // sin fuego amigo
  Vitals& v = vitalsOf(victim);
  if (v.dead || !(amt > 0) || freezeT_ > 0) return;
  const bool self = victim == attacker;
  if (!self && spawnShielded(victim)) return;  // recién aparecido
  noteDamage(victim, attacker, amt);
  const bool killed = v.damage(amt, self, time_);
  if (victim == kPlayerId) {
    hurtFlash_ = 0.16f;
    audio().play(Snd::Hurt, 0.8f);
    if (!self) {  // indicador de dirección del golpe (hasta 4 a la vez)
      HitInd& h = hitInd_[hitIndN_ & 3];
      ++hitIndN_;
      h.from = from; h.t = 1.6f;
    }
  } else {
    Bot& b = bots_[(size_t)(victim - 1)];
    b.flash = 0.12f;
    if (!self) botHitSide(b, from); else b.hitSide = 0;
    if (!self && !b.remote) botAlert(b, from);
    if (b.remote && b.conn >= 0 && !self) nhost_.send(b.conn, nlohmann::json{{"t", "dmg"}, {"f", nlohmann::json::array({std::round(from.x * 10.0f) / 10.0f, std::round(-from.z * 10.0f) / 10.0f})}});
  }
  if (killed) killActor(victim, attacker, head, weapon);
}

void Game::killActor(int victim, int attacker, bool head, const char* weapon) {
  if (attacker >= 0 && attacker < actorCount() && attacker != victim) {
    vitalsOf(attacker).kills++;
    if (teams_) ++teamScore_[teamOf(attacker)];
    const bool won = teams_ ? teamScore_[teamOf(attacker)] >= kTeamKillLimit : vitalsOf(attacker).kills >= kKillLimit;
    if (!useDummies_ && won && (screen_ == Screen::Playing || nrole_ == NetRole::Host)) pendingWinner_ = attacker;
  }
  const unsigned assists = giveAssists(victim, attacker);
  matchKill(victim, attacker, head, weapon, (assists & 1u) != 0);
  if (victim == kPlayerId) {
    deadT_ = 0;
    spawnDropAt(wpn_.cur(), player_.pos);  // en red solo el anfitrión suelta y difunde (`drop`)
  } else {
    Bot& bt = bots_[(size_t)(victim - 1)];
    bt.st = Bot::Dead; bt.plen = 0; bt.tid = -1;
    botFall(bt, attacker);
    spawnDropAt(bt.wpn.cur(), bt.ps.pos);
  }
  netOnKill(victim, attacker, head, weapon, assists);
}

void Game::botHitSide(Bot& b, const Vec3& from) {
  // adelante del soldado = (-sin, -cos); derecha = (cos, -sin)
  const float sy = std::sin(b.ps.yaw), cy = std::cos(b.ps.yaw), dx = from.x - b.ps.pos.x, dz = from.z - b.ps.pos.z;
  const float r = dx * cy - dz * sy;
  b.hitSide = std::fabs(r) < 0.05f ? ((b.animT * 7.0f - std::floor(b.animT * 7.0f)) < 0.5f ? -1.0f : 1.0f) : (r > 0 ? -1.0f : 1.0f);  // el golpe empuja hacia el lado contrario
}

void Game::botFall(Bot& b, int attacker) {
  const float sy = std::sin(b.ps.yaw), cy = std::cos(b.ps.yaw);
  int dir = -1;
  float roll = 0.15f;
  if (attacker >= 0 && attacker < actorCount() && attacker != (int)(&b - bots_.data()) + 1) {
    const Vec3 kp = actorPos(attacker);
    const float dx = kp.x - b.ps.pos.x, dz = kp.z - b.ps.pos.z;
    const float f = -dx * sy - dz * cy, r = dx * cy - dz * sy;
    dir = f >= 0 ? -1 : 1;  // de frente cae hacia atrás; por la espalda, hacia delante
    roll = clampf(-r * 0.05f, -0.4f, 0.4f);
  }
  // sin atravesar paredes: si el cuerpo no cabe hacia ese lado cae hacia el otro; si tampoco, se desploma de rodillas
  const Vec3 o{b.ps.pos.x, b.ps.pos.y + 0.6f, b.ps.pos.z};
  auto room = [&](int d) { return world_.raycast(o, Vec3{-sy * (float)d, 0, -cy * (float)d}, 1.9f) < 0; };
  if (!room(dir)) dir = room(-dir) ? -dir : 0;
  b.fallDir = dir; b.fallRoll = roll;
}

/* ---------- navegación del bot ---------- */

int Game::botStartNode(const Bot& b) {
  const Vec3& p = b.ps.pos;
  int ci[5];
  float cd[5];
  int cn = 0;
  for (int i = 0; i < nav_.nodeCount(); ++i) {
    if (nav_.off(i) || (i == b.bad && time_ < b.badT)) continue;
    const Vec3& n = nav_.node(i);
    const float d = std::hypot(n.x - p.x, n.z - p.z) + std::fabs(n.y - p.y) * 2.5f;
    if (d >= 25) continue;
    int pos = cn < 5 ? cn++ : 5;
    if (pos == 5) { if (d >= cd[4]) continue; pos = 4; }
    while (pos > 0 && cd[pos - 1] > d) { cd[pos] = cd[pos - 1]; ci[pos] = ci[pos - 1]; --pos; }
    cd[pos] = d; ci[pos] = i;
  }
  if (!cn) return nav_.nearest(p);
  const Vec3 o{p.x, p.y + 0.6f, p.z};
  for (int k = 0; k < cn; ++k) {
    const Vec3& n = nav_.node(ci[k]);
    if (cd[k] < 1.2f || los(o, {n.x, n.y + 0.6f, n.z})) return ci[k];
  }
  return ci[0];
}

bool Game::botSetGoal(Bot& b, int gi) {
  const int from = botStartNode(b);
  b.plen = from >= 0 && gi >= 0 ? nav_.path(from, gi, b.path, Bot::kPath) : 0;
  b.pi = 0;
  if (b.plen > 1) {  // si el segundo nodo queda más cerca que el primero y se llega en línea recta, salta el primero
    const Vec3 &a = nav_.node(b.path[0]), &c = nav_.node(b.path[1]), &p = b.ps.pos;
    if (std::hypot(c.x - p.x, c.z - p.z) < std::hypot(c.x - a.x, c.z - a.z) && nav_.walkable(p, c)) b.pi = 1;
  }
  b.goal = gi; b.goalT = 22.0f;
  return b.plen > 0;
}

bool Game::botFollow(Bot& b, float out[2], bool replanned) {
  if (b.plen == 0 || b.pi >= b.plen) return false;
  const Vec3& n = nav_.node(b.path[b.pi]);
  const Vec3& p = b.ps.pos;
  const float dx = n.x - p.x, dz = n.z - p.z, d = std::hypot(dx, dz);
  const bool last = b.pi == b.plen - 1;
  if (d < (last ? 0.9f : 1.3f) || (d < 2.2f && std::fabs(n.y - p.y) > 2.5f)) { ++b.pi; return botFollow(b, out, replanned); }
  // desviado: replanificar una vez y seguir andando
  if (d > 16 && b.pi == 0 && b.goal >= 0 && !replanned) { if (botSetGoal(b, b.goal)) return botFollow(b, out, true); return false; }
  out[0] = dx / d; out[1] = dz / d;
  return true;
}

void Game::botChooseGoal(Bot& b, int id) {
  const Vec3& p = b.ps.pos;
  const WeaponDef* cur = b.wpn.cur().def;
  const int mine = std::max(1, cur ? wantOf(cur->key) : 1);
  if (rnd() < (mine <= 1 ? 0.9f : 0.3f + 0.4f * D.agg)) {
    int best = -1;
    float bd = 1e9f;
    for (int i = 0; i < (int)picks_.size(); ++i) {
      const PickSpot& s = picks_[(size_t)i];
      if (!s.on || !s.def) continue;
      const int w = wantOf(s.def->key);
      if (!w || w <= mine - (mine <= 3 ? 0 : 1) || s.def == cur) continue;
      const float d = hdist(s.pos, p) + std::fabs(s.pos.y - p.y) * 3.0f;
      if (d < bd) { bd = d; best = i; }
    }
    if (best >= 0 && bd < 90) {
      const int gi = nav_.nearest(picks_[(size_t)best].pos, 6.0f);
      if (gi >= 0 && botSetGoal(b, gi)) { b.hasWant = true; b.wantPick = best; b.wantPos = picks_[(size_t)best].pos; return; }
    }
  }
  b.hasWant = false;
  // cazar: los bots agresivos van hacia la zona de un enemigo (aproximada) en vez de pasear
  if (rnd() < D.agg * 0.55f) {
    int cand[kMaxActors], n = 0;
    for (int o = 0; o < actorCount(); ++o) if (o != id && actorAlive(o) && !friends(id, o)) cand[n++] = o;
    if (n) {
      const Vec3 q = actorPos(cand[(int)(rnd() * (float)n) % n]);
      const int gi = nav_.nearest({q.x + rr(-6, 6), q.y, q.z + rr(-6, 6)});
      if (gi >= 0 && hdist(nav_.node(gi), p) > 6 && botSetGoal(b, gi)) return;
    }
  }
  for (int k = 0; k < 6; ++k) {
    const int gi = (int)(rnd() * (float)nav_.nodeCount()) % nav_.nodeCount();
    if (hdist(nav_.node(gi), p) < 12) continue;
    if (botSetGoal(b, gi)) return;
  }
}

int Game::botFindCover(const Bot& b, const Vec3& threat) {
  const Vec3& p = b.ps.pos;
  const Vec3 te{threat.x, threat.y + 1.5f, threat.z};
  int ci[10];
  float cd[10];
  int cn = 0;
  for (int i = 0; i < nav_.nodeCount(); ++i) {
    const Vec3& n = nav_.node(i);
    const float d = std::hypot(n.x - p.x, n.z - p.z) + std::fabs(n.y - p.y) * 2.0f;
    if (d <= 3 || d >= 30) continue;
    int pos = cn < 10 ? cn++ : 10;
    if (pos == 10) { if (d >= cd[9]) continue; pos = 9; }
    while (pos > 0 && cd[pos - 1] > d) { cd[pos] = cd[pos - 1]; ci[pos] = ci[pos - 1]; --pos; }
    cd[pos] = d; ci[pos] = i;
  }
  for (int k = 0; k < cn; ++k) { const Vec3& n = nav_.node(ci[k]); if (!los(te, {n.x, n.y + 1.4f, n.z})) return ci[k]; }
  return -1;
}

int Game::botFlankNode(const Bot& b, const Vec3& ls) {
  const Vec3& p = b.ps.pos;
  const float ax = p.x - ls.x, az = p.z - ls.z, al = std::hypot(ax, az) > 1e-6f ? std::hypot(ax, az) : 1.0f;
  int ci[5];
  float cs[5];
  int cn = 0;
  for (int i = 0; i < nav_.nodeCount(); ++i) {
    if (nav_.off(i)) continue;
    const Vec3& n = nav_.node(i);
    const float dx = n.x - ls.x, dz = n.z - ls.z, d = std::hypot(dx, dz);
    if (d < 5 || d > 16 || std::fabs(n.y - ls.y) > 3) continue;
    const float cs0 = (dx * ax + dz * az) / (d * al);  // 1 = de frente (lado del bot), -1 = a la espalda
    if (cs0 > 0.3f) continue;
    const float sc = -std::fabs(cs0 + 0.35f) * 3 - hdist(n, p) * 0.03f + rnd();
    int pos = cn < 5 ? cn++ : 5;
    if (pos == 5) { if (sc <= cs[4]) continue; pos = 4; }
    while (pos > 0 && cs[pos - 1] < sc) { cs[pos] = cs[pos - 1]; ci[pos] = ci[pos - 1]; --pos; }
    cs[pos] = sc; ci[pos] = i;
  }
  const Vec3 te{ls.x, ls.y + 1.4f, ls.z};
  for (int k = 0; k < cn; ++k) { const Vec3& n = nav_.node(ci[k]); if (los({n.x, n.y + 1.5f, n.z}, te)) return ci[k]; }
  return -1;
}

void Game::botListen(Bot& b, int id) {
  int best = -1;
  float bd = 1e9f;
  for (int o = 0; o < actorCount(); ++o) {
    if (o == id || !actorAlive(o) || friends(id, o) || time_ - lastShot_[o] > 0.5f) continue;
    const float d = length(actorPos(o) - b.ps.pos);
    if (d < D.hear && d < bd) { bd = d; best = o; }
  }
  if (best < 0) return;
  const Vec3 q = actorPos(best);
  if (b.st != Bot::Chase || !b.hasLast || length(q - b.lastSeen) > 6) {
    b.lastSeen = q; b.threat = q; b.hasLast = b.hasThreat = true;
    b.st = Bot::Chase; b.chaseT = 8; b.plen = 0; b.gk = 0; b.lookT = 0; b.flanked = false;
  }
}

void Game::botReposition(Bot& b) {
  const Vec3& p = b.ps.pos;
  int c[64], n = 0;
  for (int i = 0; i < nav_.nodeCount() && n < 64; ++i) {
    const Vec3& nd = nav_.node(i);
    const float d = hdist(nd, p);
    if (d > 4 && d < 14 && std::fabs(nd.y - p.y) < 2) c[n++] = i;
  }
  for (int k = 0; k < 4 && n; ++k) {
    const int j = (int)(rnd() * (float)n) % n, gi = c[j];
    c[j] = c[--n];
    if (botSetGoal(b, gi)) { b.rpT = 3; return; }
  }
}

void Game::botSafe(const Bot& b, float& wx, float& wz, float dist, bool slide) const {
  if (!(wx || wz) || !b.ps.grounded) return;
  const float l = std::hypot(wx, wz);
  const float ux = wx / l, uz = wz / l;
  bool ok = true;  // hay suelo a <= 1,7 m de caída (bajar de una plataforma está bien; la lava no tiene suelo) bajo el punto y a sus lados (cuerpo ancho)
  for (int k = -1; k <= 1 && ok; ++k) {
    const Vec3 o{b.ps.pos.x + ux * dist - uz * 0.4f * (float)k, b.ps.pos.y + 0.7f, b.ps.pos.z + uz * dist + ux * 0.4f * (float)k};
    ok = world_.raycast(o, {0, -1, 0}, 2.4f) >= 0;
  }
  if (ok || !slide) { if (!ok) wx = wz = 0; return; }
  // bloqueado (borde, lava): probar a deslizarse en diagonal antes de pararse en seco; así no se quedan clavados
  // delante de un puente o de la esquina de un canal con el camino detrás
  static const float kTry[4] = {0.6f, -0.6f, 1.2f, -1.2f};
  for (float a : kTry) {
    const float cs = std::cos(a), sn = std::sin(a), vx = ux * cs - uz * sn, vz = ux * sn + uz * cs;
    bool safe = true;
    for (int k = -1; k <= 1 && safe; ++k) {
      const Vec3 o{b.ps.pos.x + vx * dist - vz * 0.4f * (float)k, b.ps.pos.y + 0.7f, b.ps.pos.z + vz * dist + vx * 0.4f * (float)k};
      safe = world_.raycast(o, {0, -1, 0}, 2.4f) >= 0;
    }
    if (safe) { wx = vx * l * std::fabs(cs); wz = vz * l * std::fabs(cs); return; }
  }
  wx = wz = 0;
}

void Game::botAlert(Bot& b, const Vec3& from) {
  if (b.st == Bot::Dead) return;
  if (b.tid < 0 && b.st != Bot::Cover) { b.lastSeen = from; b.hasLast = true; b.st = Bot::Chase; b.chaseT = 6; b.plen = 0; }
  b.hurtAt = time_; b.threat = from; b.hasThreat = true;
}

void Game::botGrant(Bot& b, int pick) {
  if (pick < 0 || pick >= (int)picks_.size()) return;
  PickSpot& s = picks_[(size_t)pick];
  if (!s.on || !s.def) return;
  const WeaponDef* def = s.def;
  auto consume = [&]() { s.on = false; s.respawnT = kPickRespawn; pickConsumed(pick); };
  if (b.wpn.cur().def == def) {
    if (!def->hasHeat && b.wpn.addAmmo(def, s.drop ? s.ammo + s.reserve : def->mag + def->reserve)) consume();
    return;
  }
  const int ammo = s.drop ? s.ammo : def->mag, reserve = s.drop ? s.reserve : def->reserve;
  consume();
  spawnDropAt(b.wpn.cur(), b.ps.pos);
  b.wpn.equip(0, def, ammo, reserve);
}

/* ---------- disparo de un bot ---------- */

void Game::botShoot(Bot& b, int id) {
  const WeaponDef& def = *b.wpn.cur().def;
  if (b.tid < 0 || !actorAlive(b.tid)) return;
  const Vec3 eye{b.ps.pos.x, b.ps.pos.y + 1.6f, b.ps.pos.z}, tgt = actorPos(b.tid);
  const float td = length(tgt - eye);
  const float aimY = rnd() < D.head ? 1.62f : 1.25f;  // a la cabeza (según dificultad) o al pecho
  const Vec3 base = normalize(Vec3{tgt.x, tgt.y + aimY, tgt.z} - eye);
  const float sp = (0.03f + td * 0.0016f + def.spread * 0.6f) * D.acc;
  float acc[kMaxActors] = {};
  bool hd[kMaxActors] = {};
  const Vec3 col = def.rgb();
  Vec3 ends[8];
  int nEnds = 0;
  for (int p = 0; p < def.pellets; ++p) {
    const Vec3 d = b.wpn.jitter(base, sp);
    const RayResult h = castRay(eye, d, def.range, id);
    const float dist = h.kind == RayResult::None ? std::min(def.range, 120.0f) : h.dist;
    const Vec3 end = eye + d * dist;
    if (nEnds < 8) ends[nEnds++] = end;
    if (def.type == "beam" || def.key == "rail") fx_.tracer(eye + d * 0.7f + Vec3{0, -0.25f, 0}, end, col, 0.03f, 0.05f);
    else if (tracerN_++ % 3 == 0) fx_.bullet(eye + d * 0.7f + Vec3{0, -0.25f, 0}, end, 0.011f);
    if (h.kind == RayResult::World) fx_.impact(end, h.normal, def.type == "beam" || def.key == "rail" ? col : Vec3{1.0f, 0.75f, 0.42f}, 2, p < 3);
    else if (h.kind == RayResult::Actor && h.actor >= 0 && h.actor < kMaxActors) {
      acc[h.actor] += def.dmg * D.dmg * (h.head ? def.head : 1.0f);
      hd[h.actor] |= h.head;
      fx_.hitSpark(end, d * -1.0f, {1.0f, 0.8f, 0.5f}, 3);
    }
  }
  for (int o = 0; o < actorCount() && o < kMaxActors; ++o) if (acc[o] > 0) damageActor(o, acc[o], id, hd[o], b.ps.pos, def.name.c_str());
  lastShot_[id] = time_;
  b.muzzle = 0.06f;
  shotSound(def, volAt(eye) * 0.8f, false, true);
  if (nrole_ == NetRole::Host && nStarted_) netFx(id, def, eye + base * 0.7f + Vec3{0, -0.25f, 0}, ends, nEnds);
}

/* ---------- IA ---------- */

void Game::stepBots(float dt) {
  if (nrole_ == NetRole::Client) hostClock_.step(time_, dt);
  for (int i = 0; i < (int)bots_.size(); ++i) {
    Bot& b = bots_[(size_t)i];
    const int id = i + 1;
    b.vit.tick(time_, dt);
    b.flash = std::max(0.0f, b.flash - dt);
    b.muzzle = std::max(0.0f, b.muzzle - dt);
    if (b.gone) continue;
    if (b.remote) { stepRemote(b, id, dt); continue; }
    if (b.vit.dead) {
      b.st = Bot::Dead;
      b.ps.vel.x *= 0.8f; b.ps.vel.z *= 0.8f;
      if (time_ >= b.vit.respawnAt) respawnActor(id);
      continue;
    }
    if (freezeT_ <= 0) botThink(b, id, dt);
  }
}

void Game::botThink(Bot& b, int id, float dt) {
  const WeaponDef* W = b.wpn.cur().def;
  if (!W) return;
  const Vec3 pos = b.ps.pos, eye{pos.x, pos.y + 1.6f, pos.z};
  b.think -= dt; b.scan -= dt; b.grenCd -= dt; b.goalT -= dt; b.react -= dt; b.strafeT -= dt; b.jumpT -= dt; b.lostT += dt; b.pauseT -= dt; b.pulseT -= dt;
  const bool navReady = nav_.nodeCount() > 0;

  // --- percepción
  if (b.scan <= 0) {
    b.scan = D.scan + rnd() * 0.06f;
    int best = -1;
    float bd = 1e9f;
    for (int o = 0; o < actorCount(); ++o) {
      if (o == id || !actorAlive(o) || friends(id, o)) continue;
      const Vec3 q = actorPos(o);
      const float d = length(pos - q);
      if (d < bd && d < 60 && los(eye, {q.x, q.y + 1.3f, q.z})) { bd = d; best = o; }
    }
    if (best >= 0) {
      if (best != b.tid) { b.react = rr(D.react0, D.react1); b.seenT = 0; b.flanked = false; if (b.st != Bot::Cover) { b.st = Bot::Combat; b.plen = 0; } }
      b.tid = best; b.lostT = 0;
    } else if (b.tid >= 0 && b.lostT > 0.5f) {
      if (actorAlive(b.tid)) { b.lastSeen = actorPos(b.tid); b.hasLast = true; }
      b.tid = -1;
      if (b.st == Bot::Combat) { b.st = Bot::Chase; b.chaseT = 7; b.plen = 0; b.gk = 0; }
    } else if (b.tid < 0 && b.st != Bot::Cover) botListen(b, id);
  }
  bool hasTgt = false;
  Vec3 tgt;
  float td = 1e9f;
  if (b.tid >= 0 && actorAlive(b.tid)) { tgt = actorPos(b.tid); hasTgt = true; td = length(pos - tgt); b.lastSeen = tgt; b.hasLast = true; } else b.tid = -1;
  if (hasTgt) { b.threat = tgt; b.hasThreat = true; b.seenT += dt; }
  // escudo bajo: buscar cobertura
  const bool weak = b.vit.sh < D.retreat && time_ - b.hurtAt < 3.0f;
  const bool dry = b.wpn.reloading() && hasTgt && td < 14 && D.agg >= 0.6f;  // recargando con el enemigo cerca: los listos se cubren
  if ((weak || dry) && b.st != Bot::Cover && (hasTgt || b.hasThreat) && b.coverCd < time_) {
    const int ci = navReady ? botFindCover(b, hasTgt ? tgt : b.threat) : -1;
    if (ci >= 0 && botSetGoal(b, ci)) { b.st = Bot::Cover; b.coverT = 7; b.gk = 0; }
    b.coverCd = time_ + 8 - 3 * D.agg;
  }

  float wx = 0, wz = 0, spd = 1;
  bool jump = false, wantReload = false, wantFace = false;
  float faceYaw = 0;
  bool direct = false;    // persigue en línea recta, sin camino de nodos
  bool shooting = false;  // el bot quiere disparar si apunta
  // --- movimiento según el estado
  if (b.st == Bot::Cover) {
    b.coverT -= dt;
    float f[2];
    if (botFollow(b, f)) { wx = f[0]; wz = f[1]; } else if (b.coverT > 2.5f) b.coverT = 2.5f;  // llegó: espera a recuperar escudo
    if (hasTgt && D.agg >= 0.6f) { faceYaw = yawOf(tgt.x - pos.x, tgt.z - pos.z); wantFace = true; shooting = true; }  // dispara mientras se retira
    if (b.coverT <= 0 || b.vit.sh > 95 - D.agg * 35) {  // escudo recuperado: volver a la pelea (los agresivos, flanqueando)
      b.plen = 0;
      b.st = hasTgt ? Bot::Combat : (b.hasLast && rnd() < 0.3f + D.agg * 0.7f ? Bot::Chase : Bot::Patrol);
      if (b.st == Bot::Chase) { b.chaseT = 8; b.flanked = false; b.gk = 0; }
    }
  } else if (b.st == Bot::Chase) {
    b.chaseT -= dt;
    const Vec3 ls = b.lastSeen;
    if (b.plen == 0 && b.hasLast && navReady) {
      int gi = -1;
      if (!b.flanked) { b.flanked = true; if (rnd() < D.flank) { gi = botFlankNode(b, ls); b.gk = gi >= 0 ? 1 : 0; } }
      if (gi < 0) { gi = nav_.nearest(ls); b.gk = 0; }
      if (!(gi >= 0 && botSetGoal(b, gi))) b.chaseT = 0;
    }
    if (b.hasLast && W->reload > 0 && b.wpn.cur().ammo < W->mag / 2) wantReload = true;  // recarga táctica mientras busca
    // granada a donde se escondió
    if (b.hasLast && b.grens > 0 && b.grenCd <= 0 && D.gren >= 0.3f) {
      b.grenCd = 1.5f;
      const float d = std::hypot(ls.x - pos.x, ls.z - pos.z);
      if (d > 9 && d < 24 && rnd() < D.gren * 0.4f) { if (botThrowGrenade(b, id, ls, d, eye)) b.grenCd = (14.0f + rnd() * 8.0f) * (1.2f - D.agg * 0.6f); }
    }
    float f[2];
    if (botFollow(b, f)) { wx = f[0]; wz = f[1]; }
    else if (b.gk == 1) { b.gk = 0; b.plen = 0; b.chaseT = std::max(b.chaseT, 5.0f); }  // en posición de flanqueo: ahora a por él
    else if (b.hasLast) {
      const float dx = ls.x - pos.x, dz = ls.z - pos.z, d = std::hypot(dx, dz);
      if (d > 2.5f) { wx = dx / d; wz = dz / d; direct = true; }
      else { b.lookT += dt; faceYaw = b.ps.yaw + std::sin(time_ * 2) * 2; wantFace = true; spd = 0.2f; if (b.lookT > 1.6f) b.chaseT = 0; }
    }
    if (b.chaseT <= 0) { b.st = Bot::Patrol; b.plen = 0; b.hasLast = false; b.lookT = 0; }
  } else if (b.st == Bot::Combat && hasTgt) {
    faceYaw = yawOf(tgt.x - pos.x, tgt.z - pos.z); wantFace = true;
    if (b.strafeT < 0) { b.strafe = rnd() < 0.5f ? -1 : 1; b.strafeT = (0.5f + rnd() * 1.3f) * (1 - 0.45f * D.agg); }
    // adelante/lateral del cuerpo en el mundo (adelante = (-sin, -cos))
    const float fx = -std::sin(b.ps.yaw), fz = -std::cos(b.ps.yaw);
    const float want = W->key == "shotgun" ? 7.0f : (W->key == "pistol" ? 12.0f : 16.0f);
    const bool finish = D.agg >= 0.6f && actorAlive(b.tid) && vitalsOf(b.tid).sh <= 0 && b.wpn.cur().ammo > 0;  // enemigo sin escudo: rematar
    const float adv = td > want * 1.25f ? 1.0f : (td < want * 0.5f ? -0.7f : (finish ? 0.8f : 0.1f + D.agg * 0.2f));
    const float sw = 0.85f + D.agg * 0.15f;
    float f[2];
    const bool rp = b.rpT > 0 && botFollow(b, f);
    if (rp) { wx = f[0]; wz = f[1]; b.rpT -= dt; }  // reubicándose (estaba encajonado): se mueve sin dejar de disparar
    else { b.rpT = 0; wx = fx * adv + fz * (float)b.strafe * sw; wz = fz * adv - fx * (float)b.strafe * sw; }
    if (b.jumpT < 0) { b.jumpT = (1.4f + rnd() * 2.6f) * (1.1f - D.agg * 0.4f); if (td > 5 && rnd() < 0.55f) jump = true; }
    shooting = true;
  } else {
    if (b.st != Bot::Patrol) b.st = Bot::Patrol;
    if (b.think > 0) spd = 0;
    else if (navReady) {
      if (b.plen == 0 || b.goalT <= 0) botChooseGoal(b, id);
      float f[2];
      if (botFollow(b, f)) { wx = f[0]; wz = f[1]; spd = 0.9f; b.lost = 0; }
      else if (b.plen == 0 && (b.lost += dt) > 1) {  // sin camino posible desde aquí: andar hacia el centro del mapa
        const float l = std::hypot(pos.x, pos.z) > 1e-3f ? std::hypot(pos.x, pos.z) : 1.0f;
        wx = -pos.x / l; wz = -pos.z / l;
        if (b.lost > 3) b.lost = 0;
      } else if (b.plen > 0) {
        if (b.hasWant) botGrant(b, b.wantPick);
        b.plen = 0; b.hasWant = false;
        b.think = (0.3f + rnd() * 0.8f) * (1 - 0.6f * D.agg);
      }
      if (W->reload > 0 && b.wpn.cur().ammo < W->mag * 0.6f) wantReload = true;  // recarga táctica sin enemigos
    }
  }
  // recoger lo que buscaba al pasar cerca
  if (b.hasWant && b.st == Bot::Patrol && b.wantPick >= 0 && hdist(b.wantPos, pos) < 1.5f && std::fabs(b.wantPos.y - pos.y) < 1.4f) { botGrant(b, b.wantPick); b.hasWant = false; b.plen = 0; }
  // orientación
  const float turn = wantFace ? D.turn : 4.5f;
  if (!wantFace && (wx || wz)) { faceYaw = yawOf(wx, wz); wantFace = true; }
  if (wantFace) b.ps.yaw += angDiff(faceYaw, b.ps.yaw) * std::min(1.0f, dt * turn);
  if (!hasTgt) b.ps.pitch *= 0.9f;
  else b.ps.pitch = std::atan2(tgt.y + 1.25f - (pos.y + 1.6f), hdist(tgt, pos)) * 0.6f;

  // granada contra el objetivo a la vista
  if (hasTgt && b.grens > 0 && b.grenCd <= 0 && td > 9 && td < 26 && b.react <= 0) {
    b.grenCd = 1.0f;
    if (rnd() < D.gren) { if (botThrowGrenade(b, id, tgt, td, eye)) b.grenCd = (14.0f + rnd() * 8.0f) * (1.2f - D.agg * 0.6f); }
  }

  // --- disparo (mismo WeaponState que el jugador)
  WeaponInput wi;
  const std::string& type = W->type;
  if (shooting && hasTgt) {
    const float dy = angDiff(yawOf(tgt.x - pos.x, tgt.z - pos.z), b.ps.yaw);
    const bool inRange = td < W->range * 0.8f && (W->key != "shotgun" || td < 18);
    const bool can = b.react <= 0 && std::fabs(dy) <= 0.22f && inRange && b.pauseT <= 0 && b.pulseT <= 0;
    wi.fire = can;
    wi.firePressed = can && type != "auto" && type != "beam";
  }
  // como en la web, la reserva de los bots es infinita; sin balas recargan siempre
  if (b.wpn.cur().reserve < W->mag) b.wpn.addAmmo(W, W->mag);
  if (b.wpn.cur().ammo <= 0) wantReload = true;
  wi.reload = wantReload && !b.wpn.reloading() && b.wpn.cur().ammo < W->mag && b.wpn.cur().reserve > 0;
  WeaponEvents ev;
  b.wpn.step(dt, wi, ev);
  const float calm = 1.2f - D.agg * 0.6f;  // los agresivos hacen menos pausas
  for (int s = 0; s < ev.shots; ++s) {
    botShoot(b, id);
    if (type == "auto" || type == "beam") { if (rnd() < 0.035f * calm) b.pauseT = 0.45f;  /* tryhard: pocas pausas (web: 0.12 y 0.6 s) */ b.pulseT = std::max(b.pulseT, 0.12f - W->rate); }
    else if (type == "charge") b.pulseT = 0.6f + rnd() * 0.3f;
    else b.pulseT = (0.15f + rnd() * 0.15f) * calm + std::max(0.0f, 0.12f - W->rate);
  }

  // salida de un atasco largo (vigilante de abajo): andar hacia el nodo libre elegido
  if (b.escT > 0) { b.escT -= dt; wx = b.escX; wz = b.escZ; spd = 1; }
  // --- mover (sin caerse de puentes en combate)
  const bool tryMove = (wx || wz) && spd > 0.3f;  // intención de moverse ANTES de los filtros de borde (para detectar atascos)
  const bool hazard = map_.killY > -1e8f;         // mapa con abismo (lava): nunca avanzar ni saltar hacia el vacío
  if (b.st == Bot::Combat || hazard) botSafe(b, wx, wz, hazard ? 1.3f : 0.9f, b.st != Bot::Combat);  // en combate se para en seco: deslizarse con el impulso del ametrallado acaba en la lava
  if (hazard && jump && b.ps.grounded) {
    float sx = b.ps.vel.x, sz = b.ps.vel.z;
    botSafe(b, sx, sz, 3.2f, false);
    if (!(sx || sz) && (b.ps.vel.x || b.ps.vel.z)) jump = false;
    if (wx || wz) { float qx = wx, qz = wz; botSafe(b, qx, qz, 3.2f, false); if (!(qx || qz)) jump = false; }
  }
  const float l = std::hypot(wx, wz);
  if (l > 1) { wx /= l; wz /= l; }
  controllerStepWish(b.ps, params_, world_, dt, {wx * spd, 0, wz * spd}, jump);
  applyPads(b.ps);
  b.animT += dt * std::hypot(b.ps.vel.x, b.ps.vel.z);
  if (map_.killY > -1e8f && b.ps.pos.y < map_.killY) { damageActor(id, 999.0f, id, false, b.ps.pos, "lava"); return; }
  if (b.ps.pos.y < params_.fallLimit) { damageActor(id, 999.0f, id, false, b.ps.pos, "vacio"); return; }
  // atascos: comparar con la posición de hace 0.6 s
  b.refT += dt;
  if (b.refT > 0.6f) {
    const float moved = std::hypot(pos.x - b.ref.x, pos.z - b.ref.z);
    if (tryMove && moved < 0.7f) {
      ++b.stuck;
      if ((b.stuck == 1 || b.stuck == 3) && b.ps.grounded && (wx || wz || !hazard)) { b.ps.vel.y = params_.jumpSpeed; b.ps.grounded = false; }
      else if (b.st == Bot::Combat) { b.strafe = -b.strafe; b.strafeT = 1; if (b.stuck >= 2 && navReady) botReposition(b); }
      else {
        if (b.plen > 0 && b.pi < b.plen) { b.bad = b.path[b.pi]; b.badT = time_ + 5; }
        b.plen = 0; b.goalT = 0; b.gk = 0;
        if (b.st == Bot::Chase && (direct || b.stuck >= 3)) b.chaseT = 0;  // en línea recta hacia donde lo vio y hay un borde o una pared: no insistir
      }
      if (b.stuck >= 6) { b.stuck = 0; if (b.st != Bot::Combat && b.st != Bot::Cover) { b.st = Bot::Patrol; b.think = 0; b.hasWant = false; } }
    } else b.stuck = std::max(0, b.stuck - 1);
    b.ref = b.ps.pos; b.refT = 0;
  }
  // vigilante: 4 s sin avanzar 1 m (encima de un objeto sin nodos, encajonado en una esquina, cobertura eterna...)
  b.wdT += dt;
  if (b.wdT > 4.0f) {
    const float moved = std::hypot(b.ps.pos.x - b.wdPos.x, b.ps.pos.z - b.wdPos.z);
    if (moved < 1.0f && navReady) botUnstick(b, hasTgt);
    b.wdPos = b.ps.pos; b.wdT = 0;
  }
}

void Game::botUnstick(Bot& b, bool hasTgt) {
  const Vec3& p = b.ps.pos;
  b.plen = 0; b.goalT = 0; b.gk = 0; b.stuck = 0; b.think = 0; b.hasWant = false; b.rpT = 0;
  if (b.st == Bot::Cover || (b.st == Bot::Combat && !hasTgt)) b.st = Bot::Patrol;
  if (b.st == Bot::Chase) b.chaseT = 0;
  // el nodo más cercano a 2..14 m con el paso libre (rayo a la cintura) y suelo seguro: ir hacia él 1,2 s
  int best = -1;
  float bd = 1e9f;
  for (int i = 0; i < nav_.nodeCount(); ++i) {
    if (nav_.off(i)) continue;
    const Vec3& n = nav_.node(i);
    const float d = std::hypot(n.x - p.x, n.z - p.z);
    if (d < 2.0f || d > 14.0f || n.y - p.y > 1.2f) continue;
    const float score = d + std::fabs(n.y - p.y) * 2.0f + rnd() * 3.0f;
    if (score >= bd) continue;
    const Vec3 o{p.x, p.y + 0.9f, p.z}, t{n.x, n.y + 0.9f, n.z};
    if (!los(o, t)) continue;
    bd = score; best = i;
  }
  float dx, dz;
  if (best >= 0) { const Vec3& n = nav_.node(best); dx = n.x - p.x; dz = n.z - p.z; }
  else { const float a = rnd() * 6.2832f; dx = std::cos(a); dz = std::sin(a); }  // sin nodo a la vista: dirección al azar
  const float l = std::hypot(dx, dz);
  b.escX = dx / l; b.escZ = dz / l; b.escT = 1.2f;
  if (b.ps.grounded && map_.killY < -1e8f) { b.ps.vel.y = params_.jumpSpeed; b.ps.grounded = false; }
}

/* ---------- dibujo ---------- */

static Vec3 mix3(const Vec3& a, const Vec3& b, float t) { return a + (b - a) * t; }

/// Color «#rrggbb» del visor de cada bot (Game.js).
[[maybe_unused]] static const Vec3 kVisor[6] = {{1.0f, 0.353f, 0.353f}, {0.361f, 1.0f, 0.616f}, {1.0f, 0.69f, 0.322f}, {1.0f, 0.353f, 0.851f}, {0.247f, 0.847f, 0.949f}, {1.0f, 0.89f, 0.42f}};
[[maybe_unused]] static const Vec3 kTeam1[6] = {{0.784f, 0.196f, 0.235f}, {0.122f, 0.616f, 0.455f}, {0.89f, 0.604f, 0.122f}, {0.482f, 0.31f, 0.816f}, {0.937f, 0.435f, 0.357f}, {0.184f, 0.498f, 0.816f}};

/// Paleta de 8 colores del soldado según el atuendo: A = primario, A2 = secundario, G/Vz/E = visor y emblema luminosos.
void Game::fillPal(ModelPal pal[8], const Loadout& lo, int team) const {
  const Vec3 c1 = team >= 0 ? teamColor(team) : rgbOf(lo.c1), vz = rgbOf(lo.visor), ec = rgbOf(lo.ec);
  Vec3 c2 = rgbOf(lo.c2);
  pal[0] = {c1.x, c1.y, c1.z, 0};
  if (team >= 0) {  // el secundario se apaga hacia el gris: nadie debe llevar el color del rival
    const float g = c2.x * 0.3f + c2.y * 0.59f + c2.z * 0.11f;
    c2 = mix3(c2, {g, g, g}, 0.85f);
  }
  pal[1] = {c2.x, c2.y, c2.z, 0};
  pal[2] = {0.212f, 0.235f, 0.267f, 0};
  pal[3] = {0.169f, 0.188f, 0.216f, 0};
  pal[4] = {vz.x, vz.y, vz.z, 1.0f};
  pal[5] = {vz.x * 0.6f, vz.y * 0.6f, vz.z * 0.6f, 0.38f};  // visor: cristal tintado con brillo propio a medias (antes una franja plana de neón) y reflejos del entorno
  pal[6] = {ec.x, ec.y, ec.z, 1.0f};
  pal[7] = pal[0];
}

/// Acabado de la armadura (FIN de soldier.js: Mate, Satinado, Metálico) -> especular y potencia del shader de modelos.
void Game::setSoldierLook(Renderer& r, const Loadout& lo) {
  static const float kFin[3][2] = {{0.18f, 24.0f}, {0.6f, 80.0f}, {1.0f, 200.0f}};
  const int f = lo.fin < 0 ? 0 : (lo.fin > 2 ? 2 : lo.fin);
  r.setModelLook(kFin[f][0], kFin[f][1], true);
}

void Game::drawBot(const Bot& b, int bi) {
  Renderer& r = renderer_;
  if (soldierOk_ && botGpu_[bi] >= 0) {
    // animación procedural (port de soldier.js) y un dibujo para el soldado + otro para el arma
    SoldierRig& rg = rigs_[bi];
    const float dt = clampf(time_ - botDead_[bi], 0.001f, 0.1f);
    botDead_[bi] = time_;
    const WeaponDef* wd = b.wpn.cur().def;
    const WeaponModel* wm = wmodel(wd);
    SoldierPose sp;
    sp.vx = b.ps.vel.x; sp.vz = b.ps.vel.z; sp.speed = std::hypot(b.ps.vel.x, b.ps.vel.z);
    sp.pitchUp = b.ps.pitch; sp.air = !b.ps.grounded; sp.dead = b.vit.dead; sp.crouch = b.crouch;
    sp.reload = b.remote ? (b.nrT > 0 ? 1.0f - b.nrT / b.nrD : 0.0f) : b.wpn.reloadProgress(); sp.kick = b.muzzle > 0 ? 1.0f : b.wpn.kick(); sp.hit = clampf(b.flash / 0.12f, 0, 1);
    sp.ads = b.remote ? b.nAds : ((b.st == Bot::Combat) ? 0.5f : 0.0f);
    sp.hitSide = b.hitSide; sp.fallDir = b.fallDir; sp.fallRoll = b.fallRoll;
    if ((b.wallT -= dt) <= 0) {  // pared delante (rayo a la altura del pecho cada 0,1 s)
      b.wallT = 0.1f;
      const float hd = world_.raycast({b.ps.pos.x, b.ps.pos.y + 1.3f, b.ps.pos.z}, {-std::sin(b.ps.yaw), 0, -std::cos(b.ps.yaw)}, 1.3f);
      b.wallD = hd < 0 ? 1.3f : hd;
    }
    sp.wall = b.vit.dead ? 1.3f : b.wallD;
    animateSoldier(rg, soldier_, wm, wd ? wd->key.c_str() : "rifle", dt, b.ps.pos, b.ps.yaw, sp, sout_);
    const Vec3 c1 = teams_ ? teamColor(b.team) : rgbOf(b.lo.c1);
    ModelPal pal[8];
    fillPal(pal, b.lo, teams_ ? b.team : -1);
    const float hit = clampf(b.flash / 0.12f, 0, 1);
    const bool shielded = !b.vit.dead && spawnShielded(bi + 1);  // protección al reaparecer: brillo celeste que late
    const Vec3 fl = shielded ? Vec3{0.45f, 0.9f, 1.0f} : Vec3{1.0f, 0.25f, 0.2f};
    const float tint = shielded ? 0.4f + 0.15f * std::sin(time_ * 14.0f) : hit * 0.6f;
    r.setEmblem(b.lo.emblem);  // calcomanía del pecho (mismo color `ec` que la paleta 6)
    // con 12 soldados en pantalla, los lejanos (> 25 m, más con la mira) usan el modelo de pocos triángulos
    const Vec3 dc = b.ps.pos - player_.pos;
    const float farD = 25.0f * kBaseFov / std::max(fov_, 0.05f);
    const bool farLod = botLod_ > 0 && botFarGpu_[bi] >= 0 && dot(dc, dc) > farD * farD;
    setSoldierLook(r, b.lo);
    r.drawModel(farLod ? botFarGpu_[bi] : botGpu_[bi], sout_.bones, SoldierModel::kJoints, pal, 8, fl, tint);
    r.resetModelLook();
    r.setEmblem(-1);
    if (wm && !b.vit.dead) {
      WeaponPose pose;
      weaponPose(wd ? wd->key : std::string(), sp.reload, b.muzzle > 0 ? 1.0f : 0.0f, false, pose);
      // la matriz del arma ya incluye el espejo en z: se le quita para reutilizar drawWeaponGlb
      Mat4 Z = Mat4::identity(); Z.m[10] = -1;
      drawWeaponGlb(r, *wmodelLod(wd, wm), mul(sout_.weapon, Z), c1, pose, 0, fl, tint);
    }
    return;
  }
  const Vec3 fl{1.0f, 0.25f, 0.2f};
  const float hit = clampf(b.flash / 0.12f, 0, 1);
  const Vec3 armor = mix3(b.color, fl, hit), suit = mix3({0.17f, 0.19f, 0.23f}, fl, hit), skin = mix3({0.30f, 0.33f, 0.38f}, fl, hit);
  const Mat4 M = makeTRS(b.ps.pos, 0, b.ps.yaw, 0, 1);
  const float sp = std::min(1.0f, std::hypot(b.ps.vel.x, b.ps.vel.z) / 5.0f), sw = std::sin(b.animT * 2.2f) * 0.7f * sp;
  auto box = [&](const Vec3& c, float hx, float hy, float hz, const Vec3& col, float em = 0) { r.objBox(mul(M, makeTRS(c, 0, 0, 0, 1)), {hx, hy, hz}, col, em); };
  auto limb = [&](float x, float y, float z, float ang, float hx, float hy, float hz, const Vec3& col) {  // gira alrededor de la articulación (x,y,z)
    r.objBox(mul(mul(M, makeTRS({x, y, z}, ang, 0, 0, 1)), makeTRS({0, -hy, 0}, 0, 0, 0, 1)), {hx, hy, hz}, col, 0);
  };
  limb(-0.16f, 0.62f, 0, sw, 0.1f, 0.31f, 0.12f, suit);
  limb(0.16f, 0.62f, 0, -sw, 0.1f, 0.31f, 0.12f, suit);
  box({-0.16f, 0.1f, -0.03f}, 0.11f, 0.06f, 0.16f, armor);  // botas (fijas: barato)
  box({0.16f, 0.1f, -0.03f}, 0.11f, 0.06f, 0.16f, armor);
  box({0, 0.95f, 0}, 0.28f, 0.33f, 0.17f, armor);
  box({0, 0.82f, 0.02f}, 0.3f, 0.09f, 0.19f, suit);
  box({0, 1.02f, -0.175f}, 0.12f, 0.04f, 0.012f, {0.4f, 0.9f, 1.0f}, 1.0f);  // franja del pecho
  limb(-0.39f, 1.2f, 0, -sw * 0.5f, 0.07f, 0.28f, 0.08f, suit);
  box({0.34f, 0.98f, -0.28f}, 0.07f, 0.08f, 0.3f, suit);                    // brazo del arma, adelantado
  box({0, 1.5f, 0}, 0.15f, 0.16f, 0.15f, skin);
  box({0, 1.52f, -0.14f}, 0.11f, 0.04f, 0.02f, b.color, 1.0f);              // visor del color del bot
  const WeaponDef* wd = b.wpn.cur().def;
  const Vec3 wc = wd ? wd->rgb() : Vec3{0.6f, 0.6f, 0.6f};
  box({0.34f, 1.02f, -0.62f}, 0.04f, 0.06f, 0.34f, {0.12f, 0.13f, 0.15f});   // arma
  box({0.34f, 1.07f, -0.5f}, 0.02f, 0.02f, 0.2f, wc, 0.7f);
  if (b.muzzle > 0) box({0.34f, 1.02f, -1.05f}, 0.07f, 0.07f, 0.1f, {1.0f, 0.85f, 0.4f}, 1.0f);
}

}  // namespace av
