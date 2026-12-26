// Partida en red por Wi-Fi: el mismo protocolo que plugins/lan + Game.js (TCP 27961, mensajes JSON de una línea), de modo que anfitrión y clientes
// nativos —y, en lo posible, la web/APK— se entienden. El anfitrión es la autoridad: simula los bots, valida los impactos que declaran los
// clientes (mensaje `shot`), lleva vida/escudo/bajas y difunde `st` (20 Hz), `ps` (10 Hz), `fx`, `kill`, `spawn`, `end` y `reset`.
// Los demás combatientes son entradas de `bots_` con `remote = true` (sin IA: se suavizan hacia lo que llega por la red).
// Coordenadas del protocolo = Babylon: z invertida, yaw y cabeceo de signo contrario al nativo.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "game.h"

namespace av {

using nlohmann::json;

namespace {
constexpr float kNetStep = 0.05f, kPsStep = 0.1f;
constexpr double kSilenceLimit = 10.0;   // s sin recibir nada para dar por perdida una conexión

// en double: un float redondeado se escribe en JSON con 17 cifras (1.2300000190734863) y triplica el tráfico
double r2(float x) { return std::round((double)x * 100.0) / 100.0; }
double r3(float x) { return std::round((double)x * 1000.0) / 1000.0; }
json wire(const Vec3& p) { return json::array({r2(p.x), r2(p.y), r2(-p.z)}); }

const json* field(const json& j, const char* k) { const auto it = j.find(k); return it == j.end() ? nullptr : &*it; }
std::string str(const json& j, const char* k) { return net::jstr(j, k); }
/// Número dentro de ±1e9 (se convierte a entero sin peligro) o `d` si falta o no es un número.
float num(const json& v) { const double x = v.is_number() ? v.get<double>() : 0.0; return x > -1e9 && x < 1e9 ? (float)x : 0.0f; }
float num(const json& j, const char* k, float d = 0) { const json* v = field(j, k); return v && v->is_number() ? num(*v) : d; }
/// Hora del emisor (`ms`) en segundos; `d` si no la manda.
double sentAt(const json& j, double d) { const double ms = net::jnum(j, "ms", -1e12); return ms > -1e10 && ms < 1e10 ? ms * 0.001 : d; }

bool v3(const json& j, const char* k, Vec3& out) {
  const json* a = field(j, k);
  if (!a || !a->is_array() || a->size() != 3) return false;
  float f[3];
  for (int i = 0; i < 3; ++i) {
    if (!(*a)[(size_t)i].is_number()) return false;
    f[i] = (*a)[(size_t)i].get<float>();
    if (!(std::fabs(f[i]) < 3000.0f)) return false;  // también descarta NaN
  }
  out = {f[0], f[1], -f[2]};
  return true;
}

/// Nombre apto para la fuente del HUD (ASCII imprimible, 14 como mucho).
std::string cleanName(const std::string& s) {
  std::string o;
  for (unsigned char c : s) { if (o.size() >= 14) break; o += (c >= 32 && c < 127 && c != '"' && c != '\\') ? (char)c : '?'; }
  return o.empty() ? std::string("Soldado") : o;
}
/// Entero de 32 bits sin perder precisión (num() devuelve float: las semillas del ambiente no caben).
uint32_t u32(const json& j, const char* k) { const json* v = field(j, k); return v && v->is_number() ? (uint32_t)(int64_t)net::jnum(j, k) : 0u; }
}  // namespace

/* ---------- altas y bajas ---------- */

int Game::netActorOf(const char* nid) const {
  if (!nid || !*nid) return -1;
  if (!std::strcmp(nid, myNid_)) return kPlayerId;
  for (size_t i = 0; i < bots_.size(); ++i) if (!bots_[i].gone && !std::strcmp(bots_[i].nid, nid)) return (int)i + 1;
  return -1;
}

int Game::netPlayers() const {
  if (nrole_ == NetRole::Off) return 0;
  return netHumans(0) + netHumans(1);
}

/// Personas de un equipo. En el cliente los bots del anfitrión también son `remote`: se distinguen por su id (`bot0`...).
int Game::netHumans(int team) const {
  int n = pteam_ == team;
  for (const Bot& b : bots_) n += !b.gone && b.remote && b.team == team && std::strncmp(b.nid, "bot", 3) != 0;
  return n;
}

void Game::netSetTeam(int actor, int team) {
  if (actor < 0 || actor >= actorCount()) return;
  if (actor == kPlayerId) pteam_ = team; else bots_[(size_t)(actor - 1)].team = team;
  if (nrole_ == NetRole::Host) nhost_.broadcast(json{{"t", "team"}, {"id", netNidOf(actor)}, {"tm", team}});
}

void Game::netSwitchTeam() {
  if (nStarted_ || !teams_) return;
  if (nrole_ == NetRole::Client) ncli_.send(json{{"t", "team"}});
  else if (nrole_ == NetRole::Host && netHumans(1 - pteam_) < kTeamSize) netSetTeam(kPlayerId, 1 - pteam_);
}

Game::NetRoom Game::netRoom(int i) const {
  NetRoom r;
  if (i < 0 || i >= (int)ndisc_.rooms().size()) return r;
  const auto& o = ndisc_.rooms()[(size_t)i];
  r.ip = o.ip; r.name = o.name; r.players = o.players; r.max = o.max; r.port = o.port;
  return r;
}

int Game::netAddRemote(const char* nid, const std::string& name, const Loadout& lo, int conn) {
  bots_.reserve(kMaxBots);  // las entradas no se mueven (los punteros a su nombre siguen válidos)
  int slot = -1;
  for (size_t i = 0; i < bots_.size(); ++i) if (!bots_[i].gone && !std::strcmp(bots_[i].nid, nid)) return (int)i + 1;
  for (size_t i = 0; i < bots_.size() && slot < 0; ++i) if (bots_[i].gone) slot = (int)i;
  if (slot < 0) {
    if ((int)bots_.size() >= kMaxBots) return -1;
    bots_.emplace_back();
    slot = (int)bots_.size() - 1;
  }
  Bot& b = bots_[(size_t)slot];
  b = Bot{};
  b.remote = true; b.conn = conn; b.lastRx = net::nowSec();
  std::snprintf(b.nid, sizeof b.nid, "%s", nid);
  std::snprintf(b.nameBuf, sizeof b.nameBuf, "%s", cleanName(name).c_str());
  b.name = b.nameBuf;
  b.lo = lo; b.color = rgbOf(lo.c1);
  b.vit.reset(); b.vit.dead = true; b.vit.respawnAt = time_;  // aparece cuando llega (o decide) su `spawn`
  b.st = Bot::Dead;
  b.wpn.init(weapons_);
  botLoValid_[slot] = false;
  rigs_[slot] = SoldierRig{};
  return slot + 1;
}

void Game::netLoseConn(int conn) {
  bool refill[2] = {false, false};
  for (Bot& b : bots_) {
    if (!b.remote || b.gone || b.conn != conn) continue;
    char t[48];
    std::snprintf(t, sizeof t, "%s salio", b.nameBuf);
    addFeed(t);
    nhost_.broadcast(json{{"t", "leave"}, {"id", b.nid}}, conn);
    b.gone = true; b.vit.dead = true; b.conn = -1;
    refill[b.team & 1] = nStarted_;
  }
  for (int t = 0; t < 2; ++t) {  // el puesto que deja lo ocupa un bot del mismo equipo
    int own = 0;
    for (const Bot& b : bots_) own += !b.gone && !b.remote;
    if (!refill[t] || own >= netBotTarget()) continue;
    const int a = addOwnBot(t);
    if (a < 0) continue;
    Bot& b = bots_[(size_t)(a - 1)];
    nhost_.broadcast(json{{"t", "join"}, {"id", b.nid}, {"name", b.name}, {"lo", loadoutToJson(b.lo)}, {"tm", b.team}});
    b.vit.dead = true; b.vit.respawnAt = time_; b.st = Bot::Dead;  // aparece en el siguiente paso
  }
  nhost_.setPlayers(netPlayers());
}

/* ---------- abrir, unirse, salir ---------- */

bool Game::netHost(int bots, std::string& err, int port, int beaconPort, bool loopback) {
  netLeave();
  const std::string room = "Sala de " + set_.name;
  if (!nhost_.start(port, room, net::kMaxPlayers, err, beaconPort, loopback)) { nErr_ = "NO SE PUDO CREAR LA SALA"; nErrT_ = 5; return false; }
  nrole_ = NetRole::Host;
  bots_.clear();  // fuera los bots de la práctica anterior: aquí solo cuentan los que entren
  std::snprintf(myNid_, sizeof myNid_, "h");
  nRoom_ = room; nHostBots_ = std::max(0, std::min(bots, kMaxBots));
  freezeT_ = 0;
  nMap_ = set_.map == "random" ? std::string("kepler") : set_.map;
  if (set_.map == "random") {
    static const char* const k[5] = {"kepler", "foundry", "glacier", "garden", "zenith"};
    nMap_ = k[(unsigned)(net::nowSec() * 7.0) % 5u];
  }
  nStarted_ = false; roundOver_ = false; roundT_ = 600;
  screen_ = Screen::Multi; nMulti_ = 1;
  return true;
}

bool Game::netJoin(const std::string& ip, int port, std::string& err) {
  netLeave();
  netSearch(false);
  if (!ncli_.connect(ip, port, err)) { nErr_ = "DIRECCION NO VALIDA"; nErrT_ = 5; return false; }
  nrole_ = NetRole::Client;
  bots_.clear();
  std::snprintf(myNid_, sizeof myNid_, "?");
  nStarted_ = false; roundOver_ = false; nHelloT_ = 0; freezeT_ = 0;
  hostClock_.reset(); nSpawnN_ = nPing_ = 0; nPongs_ = false; nNextPing_ = 0; nLastRx_ = net::nowSec();
  ncli_.send(json{{"t", "hello"}, {"name", set_.name}, {"lo", loadoutToJson(lo_)}, {"nv", 3}});  // nv 2: entiende equipos y el estado agrupado (`sn`); 3: horas en los estados, `ping` y cuenta atrás
  screen_ = Screen::Multi; nMulti_ = 2;
  return true;
}

void Game::netLeave() {
  const bool was = nrole_ != NetRole::Off;
  nhost_.stop();
  ncli_.close();
  ihost_.stop();
  if (!keepInet_) icli_.stop();
  nrole_ = NetRole::Off; nStarted_ = false; roundOver_ = false; roundT_ = 600;
  teams_ = true; pteam_ = 0; teamScore_[0] = teamScore_[1] = 0;
  for (size_t i = 0; i < bots_.size();) if (bots_[i].remote) bots_.erase(bots_.begin() + (long)i); else ++i;
  std::snprintf(myNid_, sizeof myNid_, "h");
  (void)was;
}

bool Game::netSearch(bool on, int port) {
  if (!on) {
    if (ndisc_.running() && mcHook_) mcHook_(false);
    ndisc_.stop();
    return true;
  }
  if (ndisc_.running()) return true;
  std::string err;
  if (mcHook_) mcHook_(true);
  if (!ndisc_.start(port, err)) { nErr_ = "NO SE PUDO BUSCAR EN EL WI-FI"; nErrT_ = 5; if (mcHook_) mcHook_(false); return false; }
  return true;
}

bool Game::netBegin() {
  if (nrole_ != NetRole::Host || nStarted_) return false;
  if (!startMatchOn(nMap_)) return false;
  nStarted_ = true; roundT_ = 600; roundOver_ = false; nSendT_ = nPsT_ = 0;
  nhost_.broadcast(json{{"t", "begin"}, {"cd", kCountdown}});
  {  // el ambiente se reinicia al empezar: se reenvía (`amb`, mismo contenido que el `amb` del welcome)
    float ap; uint32_t as; float at;
    amb_.netState(ap, as, at);
    nhost_.broadcast(json{{"t", "amb"}, {"p", r3(ap)}, {"s", as}, {"t0", std::round(at * 10.0f) / 10.0f}});
  }
  for (const Bot& b : bots_)
    if (!b.remote) nhost_.broadcast(json{{"t", "join"}, {"id", b.nid}, {"name", b.name}, {"lo", loadoutToJson(b.lo)}, {"tm", b.team}});
  netSendAll(json{{"t", "ps"}, {"rt", 600}, {"l", json::array()}});
  netSendSpawns();
  return true;
}

/* ---------- ciclo ---------- */

void Game::netUpdate(float dt) {
  const double now = net::nowSec();
  nErrT_ = std::max(0.0f, nErrT_ - dt);
  if (ndisc_.running()) ndisc_.poll(now);
  if (ihost_.state() != net::InetHost::Idle) ihost_.poll(now);
  if (icli_.state() != net::InetClient::Idle) {
    icli_.poll(now);
    if (icli_.state() == net::InetClient::Failed) {
      nErr_ = inetPlain(icli_.status()); nErrT_ = 6;
      icli_.stop();
      if (nrole_ == NetRole::Off) nMulti_ = 5;
    } else if (icli_.state() == net::InetClient::Ready && nrole_ == NetRole::Off) {
      std::string err;
      keepInet_ = true;
      const bool ok = netJoin("127.0.0.1", icli_.localPort(), err);
      keepInet_ = false;
      if (!ok) { icli_.stop(); nMulti_ = 5; }
    }
  }
  if (nrole_ != NetRole::Off) netAlive(now);
  if (nrole_ == NetRole::Host) {
    nhost_.poll(now);
    net::LanHost::Event e;
    while (nrole_ == NetRole::Host && nhost_.next(e)) {
      if (e.kind == net::LanHost::Event::Leave) netLoseConn(e.conn);
      else if (e.kind == net::LanHost::Event::Data) netHostMsg(e.conn, e.j);
    }
    nhost_.setPlayers(netPlayers());
    if (nStarted_) {
      if ((nSendT_ -= dt) <= 0) { nSendT_ = kNetStep; netState(); }
      if ((nPsT_ -= dt) <= 0) { nPsT_ = kPsStep; netSendPs(); }
      if (roundOver_ && (nEndT_ -= dt) <= 0) netNewRound();
    }
  } else if (nrole_ == NetRole::Client) {
    ncli_.poll();
    json j;
    while (nrole_ == NetRole::Client && ncli_.next(j)) { nLastRx_ = now; netClientMsg(j); }
    if (nrole_ == NetRole::Client && ncli_.state() == net::LanClient::Closed) {
      nErr_ = ncli_.dropped() ? "SE PERDIO LA CONEXION CON EL ANFITRION" : nStarted_ ? "EL ANFITRION TERMINO LA PARTIDA" : (nRoom_.empty() ? "NO SE PUDO CONECTAR CON LA SALA" : "EL ANFITRION CERRO LA SALA");
      nErrT_ = 6;
      netLeave();
      screen_ = Screen::Menu; nMulti_ = 0;
    } else if (nrole_ == NetRole::Client && nStarted_) {
      if (roundOver_) nEndT_ -= dt;
      if ((nSendT_ -= dt) <= 0) { nSendT_ = kNetStep; netState(); }
    }
  }
}

void Game::netSendAll(const json& j, int except) {
  if (nrole_ == NetRole::Host) nhost_.broadcast(j, except);
  else if (nrole_ == NetRole::Client) ncli_.send(j);
}

/// Posiciones y vida de los combatientes que simula esta máquina (anfitrión: él y sus bots; cliente: solo el jugador).
void Game::netState() {
  const json null;
  {  // `reload` y `ads` del jugador local y, en el anfitrión, `reload` de sus bots (flancos)
    const bool rl = wpn_.reloading(), ad = wpn_.ads() > 0.5f;
    if (rl && !sentRel_) netSendAll(json{{"t", "reload"}, {"id", myNid_}, {"d", r2(wpn_.cur().def ? wpn_.reloadDur() : 1.5f)}});
    if (ad != sentAds_) netSendAll(json{{"t", "ads"}, {"id", myNid_}, {"v", ad ? 1 : 0}});
    sentRel_ = rl; sentAds_ = ad;
    if (nrole_ == NetRole::Host)
      for (Bot& b : bots_) {
        if (b.remote || b.gone) continue;
        const bool brl = b.wpn.reloading();
        if (brl && !b.nrSent) nhost_.broadcast(json{{"t", "reload"}, {"id", b.nid}, {"d", r2(b.wpn.reloadDur())}});
        b.nrSent = brl;
      }
  }
  if (nrole_ == NetRole::Host) {  // clientes nativos: un solo mensaje con todos (cm y mrad enteros), ~5 veces menos tráfico que un `st` por combatiente
    bool any = false, old = false;
    for (const Bot& b : bots_) if (b.remote && !b.gone && b.conn >= 0) (b.batch ? any : old) = true;
    if (any) {
      auto e = [](const char* id, const Vec3& p, float yaw, float pitch, bool air, bool crouch, const char* w) {
        return json::array({id, std::lround(p.x * 100), std::lround(p.y * 100), std::lround(-p.z * 100), std::lround(-std::remainder(yaw, 6.2831853f) * 1000), std::lround(-pitch * 1000), (air ? 1 : 0) | (crouch ? 2 : 0), w});
      };
      json l = json::array();
      if (!pv_.dead) l.push_back(e(myNid_, player_.pos, player_.yaw, player_.pitch, !player_.grounded, crouchK_ > 0.5f, wpn_.cur().def ? wpn_.cur().def->key.c_str() : "rifle"));
      for (const Bot& b : bots_) {
        if (b.gone || b.vit.dead) continue;
        if (b.remote) l.push_back(e(b.nid, b.ps.pos, b.ps.yaw, b.ps.pitch, b.tair, b.crouch, b.wk[0] ? b.wk : "rifle"));
        else l.push_back(e(b.nid, b.ps.pos, b.ps.yaw, b.ps.pitch, !b.ps.grounded, b.crouch, b.wpn.cur().def ? b.wpn.cur().def->key.c_str() : "rifle"));
      }
      const std::string s = json{{"t", "sn"}, {"ms", std::lround((double)time_ * 1000.0)}, {"l", std::move(l)}}.dump();
      for (size_t i = 0; i < bots_.size(); ++i) if (bots_[i].remote && !bots_[i].gone && bots_[i].batch) nhost_.sendRaw(bots_[i].conn, s);
    }
    if (!old) return;
  }
  for (int a = 0; a < actorCount(); ++a) {
    json m;
    if (a == kPlayerId) {
      const WeaponSlot& s = wpn_.cur();
      m = json{{"t", "st"}, {"id", myNid_}, {"p", wire(player_.pos)}, {"y", r3(-player_.yaw)}, {"x", r3(-player_.pitch)}, {"a", player_.grounded ? 0 : 1}, {"c", crouchK_ > 0.5f ? 1 : 0},
               {"w", s.def ? s.def->key : std::string("rifle")}, {"am", s.ammo}, {"rs", s.reserve}, {"ms", std::lround((double)time_ * 1000.0)}, {"sq", nSpawnN_}};
    } else {
      const Bot& b = bots_[(size_t)(a - 1)];
      if (b.remote || b.gone || nrole_ != NetRole::Host) continue;
      m = json{{"t", "st"}, {"id", b.nid}, {"p", wire(b.ps.pos)}, {"y", r3(-b.ps.yaw)}, {"x", r3(-b.ps.pitch)}, {"a", b.ps.grounded ? 0 : 1}, {"c", b.crouch ? 1 : 0},
               {"w", b.wpn.cur().def ? b.wpn.cur().def->key : std::string("rifle")}};
    }
    if (nrole_ == NetRole::Client) { ncli_.send(m); continue; }
    for (const Bot& b : bots_) if (b.remote && !b.gone && !b.batch) nhost_.send(b.conn, m);
  }
}

void Game::netSendPs() {
  json l = json::array();
  for (int a = 0; a < actorCount(); ++a) {
    if (a > 0 && bots_[(size_t)(a - 1)].gone) continue;
    const Vitals& v = vitalsOf(a);
    l.push_back(json::array({netNidOf(a), (int)std::lround(v.hp), (int)std::lround(v.sh), v.dead ? 1 : 0, v.kills, v.deaths, a == kPlayerId ? 0 : bots_[(size_t)(a - 1)].ping, v.assists}));
  }
  nhost_.broadcast(json{{"t", "ps"}, {"rt", (int)std::lround(std::max(0.0f, roundT_))}, {"l", std::move(l)}, {"ts", {teamScore_[0], teamScore_[1]}}});
}

void Game::netSpawned(int actor) {
  if (nrole_ != NetRole::Host || !nStarted_) return;
  nhost_.broadcast(json{{"t", "spawn"}, {"id", netNidOf(actor)}, {"p", wire(actorPos(actor))}, {"n", actor == kPlayerId ? 0 : bots_[(size_t)(actor - 1)].spawnN}});
}

void Game::netSendSpawns() {
  for (int a = 0; a < actorCount(); ++a) if (actorAlive(a)) netSpawned(a);
}

void Game::netFx(int actor, const WeaponDef& d, const Vec3& muzzle, const Vec3* ends, int n) {
  if (nrole_ != NetRole::Host) return;
  json e = json::array();
  for (int i = 0; i < n && i < 8; ++i) e.push_back(wire(ends[i]));
  nhost_.broadcast(json{{"t", "fx"}, {"id", netNidOf(actor)}, {"w", d.key}, {"o", wire(muzzle)}, {"e", std::move(e)}, {"sp", d.supp ? 1 : 0}});
}

/// Cliente: declara al anfitrión lo que ha alcanzado (él valida y reparte el daño).
void Game::netSendShot(const WeaponDef* d, const float acc[kMaxActors], const bool head[kMaxActors], bool melee) {
  if (nrole_ != NetRole::Client || !nStarted_) return;
  json hits = json::array();
  for (int a = 1; a < actorCount() && a < kMaxActors; ++a)
    if (acc[a] > 0 && !bots_[(size_t)(a - 1)].gone) hits.push_back(json::array({bots_[(size_t)(a - 1)].nid, (int)std::lround(acc[a]), head[a] ? 1 : 0}));
  json e = json::array();
  for (int i = 0; i < shotEndN_; ++i) e.push_back(wire(shotEnd_[i]));
  if (melee) { if (!hits.empty()) ncli_.send(json{{"t", "shot"}, {"sp", 0}, {"w", "melee"}, {"o", nullptr}, {"e", json::array()}, {"hits", std::move(hits)}}); return; }
  ncli_.send(json{{"t", "shot"}, {"sp", d->supp ? 1 : 0}, {"w", d->key}, {"o", wire(muzzle_)}, {"e", std::move(e)}, {"hits", std::move(hits)}});
}

void Game::netOnKill(int victim, int attacker, bool head, const char* weapon, unsigned assists) {
  if (nrole_ != NetRole::Host || !nStarted_) return;
  const bool has = attacker >= 0 && attacker < actorCount();
  json as = json::array();
  for (int a = 0; a < actorCount(); ++a) if (assists >> a & 1u) as.push_back(netNidOf(a));
  nhost_.broadcast(json{{"t", "kill"}, {"k", netNidOf(has ? attacker : victim)}, {"v", netNidOf(victim)}, {"h", head ? 1 : 0}, {"w", weapon ? weapon : ""}, {"wk", ""}, {"as", std::move(as)}});
}

void Game::netEnded(int winner) {
  if (nrole_ != NetRole::Host || !nStarted_) return;
  netSendPs();
  nhost_.broadcast(json{{"t", "end"}, {"w", winner == kPlayerId ? set_.name : std::string(actorName(winner))}, {"tw", resTeam_}});
}

/// Anfitrión: tras los 8 s de resultados empieza otra ronda con marcadores a cero.
void Game::netNewRound() {
  roundOver_ = false; roundT_ = 600; pendingWinner_ = -1;
  startCountdown(kCountdown);
  teamScore_[0] = teamScore_[1] = 0; kickUntil_ = time_ + 1.0f;
  pv_ = Vitals{};
  for (Bot& b : bots_) { b.vit.kills = b.vit.deaths = b.vit.assists = 0; if (!b.gone) { b.vit.dead = true; b.vit.respawnAt = time_; b.st = Bot::Dead; } }
  nhost_.broadcast(json{{"t", "reset"}, {"cd", kCountdown}});
  respawnActor(kPlayerId);
  screen_ = Screen::Playing;
}

/* ---------- mensajes en el anfitrión ---------- */

void Game::netHello(int conn, const json& d) {
  for (const Bot& b : bots_) if (b.remote && !b.gone && b.conn == conn) return;  // ya presentado
  if (netPlayers() >= net::kMaxPlayers) {
    nhost_.send(conn, json{{"t", "full"}});
    nhost_.kick(conn);
    return;
  }
  int n = 1;
  char nid[12];
  for (;; ++n) { std::snprintf(nid, sizeof nid, "p%d", n); if (netActorOf(nid) < 0) break; }
  const std::string name = cleanName(str(d, "name"));
  const json* lj = field(d, "lo");
  const Loadout lo = loadoutFromJson(cdata_, lj ? *lj : json::object());
  int team = netHumans(1) <= netHumans(0) ? 1 : 0;  // al equipo con menos personas
  if (nStarted_) {  // partida en marcha: el recién llegado releva a un bot
    int rival = -1, mate = -1;
    for (size_t i = 0; i < bots_.size(); ++i) if (!bots_[i].gone && !bots_[i].remote) (bots_[i].team == team ? mate : rival) = (int)i;
    if (teamCount(0) + teamCount(1) >= net::kMaxPlayers) {
      const int out = mate >= 0 ? mate : rival;
      if (out >= 0) {
        Bot& o = bots_[(size_t)out];
        team = o.team;
        nhost_.broadcast(json{{"t", "leave"}, {"id", o.nid}});
        o.gone = true; o.vit.dead = true;
      }
    } else if (teamCount(team) >= kTeamSize) team = 1 - team;
  }
  const int actor = netAddRemote(nid, name, lo, conn);
  if (actor < 0) { nhost_.send(conn, json{{"t", "full"}}); nhost_.kick(conn); return; }
  bots_[(size_t)(actor - 1)].team = team;
  bots_[(size_t)(actor - 1)].batch = num(d, "nv") >= 2;
  json pl = json::array();
  pl.push_back(json{{"id", "h"}, {"name", set_.name}, {"lo", loadoutToJson(lo_)}, {"k", pv_.kills}, {"d", pv_.deaths}, {"tm", pteam_}});
  for (const Bot& b : bots_)
    if (!b.gone && (b.remote || nStarted_)) pl.push_back(json{{"id", b.nid}, {"name", b.nameBuf[0] ? std::string(b.nameBuf) : std::string(b.name)}, {"lo", loadoutToJson(b.lo)}, {"k", b.vit.kills}, {"d", b.vit.deaths}, {"tm", b.team}});
  json pk = json::array(), drops = json::array();
  for (size_t i = 0; i < mapPickCount_; ++i) pk.push_back(picks_[i].on ? 1 : 0);
  for (size_t i = mapPickCount_; i < picks_.size(); ++i)
    if (picks_[i].on && picks_[i].def && picks_[i].did[0]) drops.push_back(json{{"id", std::string(picks_[i].did)}, {"w", picks_[i].def->key}, {"a", picks_[i].ammo}, {"r", picks_[i].reserve}, {"p", wire(picks_[i].pos)}});
  float ap; uint32_t as; float at;
  amb_.netState(ap, as, at);
  nhost_.send(conn, json{{"t", "welcome"}, {"id", nid}, {"players", std::move(pl)}, {"pk", std::move(pk)}, {"drops", std::move(drops)}, {"rt", (int)roundT_}, {"kills", kTeamKillLimit}, {"tm", team}, {"ts", {teamScore_[0], teamScore_[1]}},
                         {"started", nStarted_}, {"name", nRoom_}, {"map", nMap_}, {"amb", json{{"p", r3(ap)}, {"s", as}, {"t", std::round(at * 10.0f) / 10.0f}}}});
  nhost_.broadcast(json{{"t", "join"}, {"id", nid}, {"name", name}, {"lo", loadoutToJson(lo)}, {"tm", team}}, conn);
  char t[48];
  std::snprintf(t, sizeof t, "%s entro", name.c_str());
  addFeed(t);
  nhost_.setPlayers(netPlayers());
}

void Game::netHostMsg(int conn, const json& j) {
  const std::string t = str(j, "t");
  if (t == "hello") { netHello(conn, j); return; }
  int id = -1;
  for (size_t i = 0; i < bots_.size(); ++i) if (bots_[i].remote && !bots_[i].gone && bots_[i].conn == conn) id = (int)i + 1;
  if (id < 0) return;
  Bot& b = bots_[(size_t)(id - 1)];
  b.lastRx = net::nowSec();
  if (t == "ping") {
    b.pings = true; b.ping = (int)std::max(0.0f, std::min(9999.0f, num(j, "r")));
    const json* c = field(j, "c");
    nhost_.send(conn, json{{"t", "pong"}, {"c", c && c->is_number() ? *c : json(0)}});
  } else if (t == "st") {
    Vec3 p;
    if (!v3(j, "p", p) || b.vit.dead) return;
    if (field(j, "sq") && (int)num(j, "sq") != b.spawnN) return;  // lo mandó antes de saber que ha reaparecido
    b.tp = p; b.tyaw = -num(j, "y"); b.tpitch = -num(j, "x"); b.tair = num(j, "a") > 0.5f; b.crouch = num(j, "c") > 0.5f;
    netSnap(b, b.clk, j);
    const std::string w = str(j, "w");
    if (!w.empty() && w != b.wk) {
      if (const WeaponDef* def = weapons_.find(w)) { b.wpn.equip(0, def, def->mag, def->reserve); std::snprintf(b.wk, sizeof b.wk, "%s", w.c_str()); }
    }
    // a los clientes web se les reenvía al momento; los nativos lo reciben en el siguiente `sn`
    for (const Bot& o : bots_)
      if (o.remote && !o.gone && !o.batch && o.conn != conn) nhost_.send(o.conn, json{{"t", "st"}, {"id", b.nid}, {"p", wire(b.tp)}, {"y", r3(-b.tyaw)}, {"x", r3(-b.tpitch)}, {"a", b.tair ? 1 : 0}, {"c", b.crouch ? 1 : 0}, {"w", w}});
  } else if (t == "team") {
    if (!nStarted_ && netHumans(1 - b.team) < kTeamSize) netSetTeam(id, 1 - b.team);
  } else if (t == "shot") {
    const std::string w = str(j, "w");
    const bool melee = w == "melee";
    const WeaponDef* def = melee ? nullptr : weapons_.find(w);
    if (!melee && !def) return;
    Vec3 o;
    const json* ea = field(j, "e");
    if (!melee && v3(j, "o", o) && ea && ea->is_array()) {
      json fe = json::array();
      for (size_t i = 0; i < ea->size() && i < 8; ++i) {
        Vec3 q;
        const json tmp = json{{"q", (*ea)[i]}};
        if (!v3(tmp, "q", q)) continue;
        if (def->type == "beam" || def->key == "rail") fx_.tracer(o, q, def->rgb(), 0.03f, 0.05f); else fx_.bullet(o, q, 0.011f);
        fe.push_back(wire(q));
      }
      b.muzzle = 0.06f; lastShot_[id] = time_;
      shotSound(*def, volAt(b.ps.pos), num(j, "sp") > 0.5f, true);
      nhost_.broadcast(json{{"t", "fx"}, {"id", b.nid}, {"w", w}, {"o", wire(o)}, {"e", std::move(fe)}, {"sp", num(j, "sp") > 0.5f ? 1 : 0}}, conn);
    }
    if (b.vit.dead || roundOver_) return;
    const float cap = melee ? kMeleeDamage : def->dmg * def->head * (float)def->pellets * 1.2f * 1.35f;  // 1,35: margen por los accesorios del cliente
    const json* hl = field(j, "hits");
    if (!hl || !hl->is_array()) return;
    for (size_t i = 0; i < hl->size() && i < (size_t)kMaxActors; ++i) {
      const json& h = (*hl)[i];
      if (!h.is_array() || h.size() < 3 || !h[0].is_string() || !h[1].is_number()) continue;
      const int v = netActorOf(h[0].get<std::string>().c_str());
      if (v < 0 || v == id || !actorAlive(v) || friends(id, v)) continue;
      if (melee && length(actorPos(v) - b.ps.pos) > 4.5f) continue;
      const float amt = std::min(std::max(0.0f, h[1].get<float>()), cap);
      damageActor(v, amt, id, h[2].is_number() && h[2].get<float>() > 0.5f, b.ps.pos, melee ? "golpe" : def->name.c_str());
    }
  } else if (t == "gr") {
    Vec3 o, v;
    if (!v3(j, "o", o) || !v3(j, "v", v) || b.vit.dead) return;
    throwGrenadeImpl(id, o, v);
    nhost_.broadcast(json{{"t", "gr"}, {"id", b.nid}, {"o", wire(o)}, {"v", wire(v)}}, conn);
  } else if (t == "proj") {
    Vec3 o, v;
    const WeaponDef* def = weapons_.find("launcher");
    if (!def || !v3(j, "o", o) || !v3(j, "v", v) || b.vit.dead) return;
    const float L = length(v);
    if (L < 1e-3f) return;
    spawnProjectileImpl(id, o, v * (1.0f / L), def);
    nhost_.broadcast(json{{"t", "proj"}, {"id", str(j, "id").substr(0, 24)}, {"by", b.nid}, {"o", wire(o)}, {"v", wire(v * (def->projSpeed / L))}}, conn);
  } else if (t == "pick") {
    netGrantPick(id, conn, j);
  } else if (t == "reload") {
    b.nrD = std::max(0.2f, std::min(5.0f, num(j, "d", 1.5f))); b.nrT = b.nrD;
    nhost_.broadcast(json{{"t", "reload"}, {"id", b.nid}, {"d", r2(b.nrD)}}, conn);
  } else if (t == "ads") {
    b.nAds = num(j, "v") > 0.5f ? 1.0f : 0.0f;
    nhost_.broadcast(json{{"t", "ads"}, {"id", b.nid}, {"v", b.nAds > 0.5f ? 1 : 0}}, conn);
  } else if (t == "loadout") {
    const json* lj = field(j, "lo");
    if (!lj) return;
    b.lo = loadoutFromJson(cdata_, *lj); b.color = rgbOf(b.lo.c1);
    nhost_.broadcast(json{{"t", "loadout"}, {"id", b.nid}, {"lo", loadoutToJson(b.lo)}}, conn);
  } else if (t == "fall") {
    if (!b.vit.dead && map_.killY > -1e8f && b.ps.pos.y < map_.killY + 6.0f) damageActor(id, 999.0f, id, false, b.ps.pos, "lava");
  }
}

/* ---------- mensajes en el cliente ---------- */

void Game::netTeamScore(const json& j) {
  const json* ts = field(j, "ts");
  if (ts && ts->is_array() && ts->size() == 2 && (*ts)[0].is_number() && (*ts)[1].is_number()) { teamScore_[0] = (int)num((*ts)[0]); teamScore_[1] = (int)num((*ts)[1]); }
}

void Game::netClientMsg(const json& j) {
  const std::string t = str(j, "t");
  if (t == "welcome") {
    std::snprintf(myNid_, sizeof myNid_, "%s", str(j, "id").substr(0, 11).c_str());
    if (!myNid_[0]) { nErr_ = "RESPUESTA NO VALIDA"; nErrT_ = 5; netLeave(); return; }
    roundT_ = num(j, "rt", 600); nRoom_ = str(j, "name");
    std::string mp = str(j, "map");
    for (char& c : mp) if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) c = '_';
    if (!loadMapFor(mp)) { nErr_ = "MAPA DESCONOCIDO: " + mp; nErrT_ = 6; netLeave(); screen_ = Screen::Menu; nMulti_ = 0; return; }
    teams_ = field(j, "tm") != nullptr;  // un anfitrión web no manda equipos: todos contra todos
    pteam_ = num(j, "tm") > 0.5f ? 1 : 0;
    netTeamScore(j);
    const json* pl = field(j, "players");
    if (pl && pl->is_array())
      for (const json& p : *pl) {
        if (!p.is_object() || str(p, "id") == myNid_ || str(p, "id").empty()) continue;
        const json* lj = field(p, "lo");
        const int a = netAddRemote(str(p, "id").substr(0, 11).c_str(), str(p, "name"), loadoutFromJson(cdata_, lj ? *lj : json::object()), -1);
        if (a > 0) { bots_[(size_t)(a - 1)].vit.kills = (int)num(p, "k"); bots_[(size_t)(a - 1)].vit.deaths = (int)num(p, "d"); bots_[(size_t)(a - 1)].team = num(p, "tm") > 0.5f ? 1 : 0; }
      }
    if (const json* pk = field(j, "pk"); pk && pk->is_array())
      for (size_t i = 0; i < pk->size() && i < mapPickCount_; ++i) if ((*pk)[i].is_number()) picks_[i].on = (*pk)[i].get<float>() > 0.5f;
    if (const json* dr = field(j, "drops"); dr && dr->is_array()) for (const json& d : *dr) if (d.is_object()) netPickMsg("drop", d);
    if (const json* am = field(j, "amb"); am && am->is_object()) { nAmbOk_ = true; nAmbP_ = num(*am, "p"); nAmbS_ = u32(*am, "s"); nAmbT_ = num(*am, "t"); amb_.sync(nAmbP_, nAmbS_, nAmbT_); }
    const json* st = field(j, "started");
    screen_ = Screen::Multi; nMulti_ = 2;
    if (st && st->is_boolean() && st->get<bool>()) netClientMsg(json{{"t", "begin"}});
  } else if (t == "pong") {
    nPongs_ = true;
    const json* c = field(j, "c");
    if (c && c->is_number()) { const int ms = (int)std::max(0.0, std::min(9999.0, net::nowSec() * 1000.0 - c->get<double>())); nPing_ = nPing_ ? (nPing_ * 3 + ms) / 4 : ms; }
  } else if (t == "amb") {
    nAmbOk_ = true; nAmbP_ = num(j, "p"); nAmbS_ = u32(j, "s"); nAmbT_ = num(j, "t0");
    amb_.sync(nAmbP_, nAmbS_, nAmbT_);
  } else if (t == "begin") {
    if (nStarted_) return;
    nStarted_ = true; roundOver_ = false; acc_ = 0;
    startCountdown(clampf(num(j, "cd"), 0, 10));
    pv_ = Vitals{}; pv_.dead = true; pv_.respawnAt = time_; deadT_ = 0;  // espera su `spawn`
    screen_ = Screen::Playing;
  } else if (t == "full") {
    nErr_ = "LA SALA ESTA LLENA"; nErrT_ = 6;
    netLeave(); screen_ = Screen::Multi; nMulti_ = 0;
  } else if (t == "join") {
    const json* lj = field(j, "lo");
    const std::string id = str(j, "id").substr(0, 11), name = str(j, "name");
    if (id.empty() || id == myNid_) return;
    const int a = netAddRemote(id.c_str(), name, loadoutFromJson(cdata_, lj ? *lj : json::object()), -1);
    if (a > 0) bots_[(size_t)(a - 1)].team = num(j, "tm") > 0.5f ? 1 : 0;
    if (id.compare(0, 3, "bot") == 0) return;  // los bots entran y salen sin aviso
    char b[48];
    std::snprintf(b, sizeof b, "%s entro", cleanName(name).c_str());
    addFeed(b);
  } else if (t == "leave") {
    const int a = netActorOf(str(j, "id").c_str());
    if (a > 0) {
      Bot& b = bots_[(size_t)(a - 1)];
      char s[48];
      std::snprintf(s, sizeof s, "%s salio", b.nameBuf);
      if (std::strncmp(b.nid, "bot", 3) != 0) addFeed(s);
      b.gone = true; b.vit.dead = true;
    }
  } else if (t == "team") {
    netSetTeam(netActorOf(str(j, "id").c_str()), num(j, "tm") > 0.5f ? 1 : 0);
  } else if (t == "sn") {
    const json* l = field(j, "l");
    if (!l || !l->is_array()) return;
    const double sent = sentAt(j, time_);
    hostClock_.push(sent, time_);
    for (const json& e : *l) {
      if (!e.is_array() || e.size() < 8 || !e[0].is_string() || !e[7].is_string()) continue;
      float f[6];
      bool ok = true;
      for (int i = 0; i < 6; ++i) { ok = ok && e[(size_t)i + 1].is_number(); f[i] = ok ? e[(size_t)i + 1].get<float>() : 0; ok = ok && std::fabs(f[i]) < 300000.0f; }
      const int a = ok ? netActorOf(e[0].get<std::string>().c_str()) : -1;
      if (a <= 0) continue;
      Bot& b = bots_[(size_t)(a - 1)];
      if (b.vit.dead) continue;
      b.tp = {f[0] * 0.01f, f[1] * 0.01f, -f[2] * 0.01f}; b.tyaw = -f[3] * 0.001f; b.tpitch = -f[4] * 0.001f;
      const int fl = (int)f[5];
      b.tair = fl & 1; b.crouch = (fl & 2) != 0;
      b.snaps.push({sent, b.tp, b.tyaw, b.tpitch, b.tair});
      const std::string w = e[7].get<std::string>();
      if (!w.empty() && w != b.wk)
        if (const WeaponDef* def = weapons_.find(w)) { b.wpn.equip(0, def, def->mag, def->reserve); std::snprintf(b.wk, sizeof b.wk, "%s", w.c_str()); }
    }
  } else if (t == "st") {
    const int a = netActorOf(str(j, "id").c_str());
    Vec3 p;
    if (a <= 0 || !v3(j, "p", p)) return;
    Bot& b = bots_[(size_t)(a - 1)];
    b.tp = p; b.tyaw = -num(j, "y"); b.tpitch = -num(j, "x"); b.tair = num(j, "a") > 0.5f; b.crouch = num(j, "c") > 0.5f;
    netSnap(b, hostClock_, j);
    const std::string w = str(j, "w");
    if (!w.empty() && w != b.wk) {
      if (const WeaponDef* def = weapons_.find(w)) { b.wpn.equip(0, def, def->mag, def->reserve); std::snprintf(b.wk, sizeof b.wk, "%s", w.c_str()); }
    }
  } else if (t == "fx") {
    const int a = netActorOf(str(j, "id").c_str());
    const WeaponDef* def = weapons_.find(str(j, "w"));
    Vec3 o;
    const json* ea = field(j, "e");
    if (!def || !v3(j, "o", o) || !ea || !ea->is_array()) return;
    for (size_t i = 0; i < ea->size() && i < 8; ++i) {
      Vec3 q;
      const json tmp = json{{"q", (*ea)[i]}};
      if (v3(tmp, "q", q)) { if (def->type == "beam" || def->key == "rail") fx_.tracer(o, q, def->rgb(), 0.03f, 0.05f); else fx_.bullet(o, q, 0.011f); }
    }
    if (a > 0) bots_[(size_t)(a - 1)].muzzle = 0.06f;
    shotSound(*def, volAt(a > 0 ? bots_[(size_t)(a - 1)].ps.pos : o), num(j, "sp") > 0.5f);
  } else if (t == "ps") {
    roundT_ = num(j, "rt", roundT_);
    netTeamScore(j);
    const json* l = field(j, "l");
    if (!l || !l->is_array()) return;
    for (const json& e : *l) {
      if (!e.is_array() || e.size() < 6 || !e[0].is_string()) continue;
      const int a = netActorOf(e[0].get<std::string>().c_str());
      if (a < 0) continue;
      Vitals& v = vitalsOf(a);
      const bool wasDead = v.dead;
      const float prevHp = v.hp + v.sh;
      v.hp = num(e[1]); v.sh = num(e[2]); v.dead = num(e[3]) > 0.5f; v.kills = (int)num(e[4]); v.deaths = (int)num(e[5]);
      if (e.size() >= 8 && e[6].is_number() && e[7].is_number()) { if (a != kPlayerId) bots_[(size_t)(a - 1)].ping = (int)num(e[6]); v.assists = (int)num(e[7]); }
      if (a != kPlayerId && !v.dead && v.hp + v.sh < prevHp - 0.5f) { Bot& hb = bots_[(size_t)(a - 1)]; hb.flash = 0.12f; hb.hitSide = ((int)(time_ * 13.0f) & 1) ? 1.0f : -1.0f; }  // reacción al golpe en el cliente
      if (v.dead && !wasDead) { v.respawnAt = time_ + kRespawnDelay; if (a == kPlayerId) deadT_ = 0; }
    }
  } else if (t == "kill") {
    const int k = netActorOf(str(j, "k").c_str()), v = netActorOf(str(j, "v").c_str());
    if (v < 0) return;
    const bool head = num(j, "h") > 0.5f;
    bool mine = false;
    if (const json* as = field(j, "as"); as && as->is_array()) for (const json& q : *as) mine |= q.is_string() && q.get<std::string>() == myNid_;
    matchKill(v, k, head, str(j, "w").substr(0, 31).c_str(), mine);
    Vitals& vv = vitalsOf(v);
    if (!vv.dead) { vv.dead = true; vv.hp = 0; vv.respawnAt = time_ + kRespawnDelay; }
    if (v == kPlayerId) deadT_ = 0; else { bots_[(size_t)(v - 1)].st = Bot::Dead; botFall(bots_[(size_t)(v - 1)], k); }
  } else if (t == "spawn") {
    const int a = netActorOf(str(j, "id").c_str());
    Vec3 p;
    if (a < 0 || !v3(j, "p", p)) return;
    matchSpawned(a);
    if (a == kPlayerId) {
      nSpawnN_ = (int)num(j, "n");
      player_ = PlayerState{};
      player_.pos = p;
      player_.yaw = std::atan2(p.x, p.z);  // mira al centro del mapa (como respawn())
      pv_.reset(); grenades_ = 2; throwT_ = 0; deadT_ = 0; acc_ = 0;
      wpn_.init(pw_);
      muzzle_ = eye();
    } else {
      Bot& b = bots_[(size_t)(a - 1)];
      b.ps = PlayerState{};
      b.ps.pos = b.tp = p; b.tvalid = true; b.snaps.clear();
      b.tyaw = b.ps.yaw = std::atan2(p.x, p.z);
      b.vit.reset(); b.st = Bot::Patrol; b.crouch = false;
    }
  } else if (t == "end") {
    const std::string w = str(j, "w");
    int win = -1;
    for (int a = 0; a < actorCount(); ++a) {
      if (a > 0 && bots_[(size_t)(a - 1)].gone) continue;
      if ((a == kPlayerId ? set_.name : std::string(actorName(a))) == w) win = a;
    }
    if (win < 0) { win = 0; for (int a = 1; a < actorCount(); ++a) if (!bots_[(size_t)(a - 1)].gone && vitalsOf(a).kills > vitalsOf(win).kills) win = a; }
    endMatch(win);
  } else if (t == "reset") {
    roundOver_ = false; roundT_ = 600; nEndT_ = 0; pendingWinner_ = -1;
    startCountdown(clampf(num(j, "cd"), 0, 10));
    teamScore_[0] = teamScore_[1] = 0;
    pv_ = Vitals{}; pv_.dead = true; pv_.respawnAt = time_;
    for (Bot& b : bots_) { b.vit.kills = b.vit.deaths = b.vit.assists = 0; b.vit.dead = true; b.st = Bot::Dead; }
    screen_ = Screen::Playing;
  } else if (t == "gr") {
    Vec3 o, v;
    const int a = netActorOf(str(j, "id").c_str());
    if (a < 0 || a == kPlayerId || !v3(j, "o", o) || !v3(j, "v", v)) return;
    throwGrenadeImpl(a, o, v);
  } else if (t == "proj") {
    Vec3 o, v;
    const int a = netActorOf(str(j, "by").c_str());
    const WeaponDef* def = weapons_.find("launcher");
    if (a < 0 || a == kPlayerId || !def || !v3(j, "o", o) || !v3(j, "v", v)) return;
    const float L = length(v);
    if (L > 1e-3f) spawnProjectileImpl(a, o, v * (1.0f / L), def);
  } else if (t == "dmg") {
    const json* fa = field(j, "f");
    if (fa && fa->is_array() && fa->size() == 2 && (*fa)[0].is_number() && (*fa)[1].is_number()) {
      const Vec3 f{num((*fa)[0]), 0, -num((*fa)[1])};
      hurtFlash_ = 0.16f;
      audio().play(Snd::Hurt, 0.8f);
      HitInd& h = hitInd_[hitIndN_ & 3];
      ++hitIndN_;
      h.from = f; h.t = 1.6f;
    }
  } else if (t == "pk" || t == "drop" || t == "dropgone" || t == "got") {
    netPickMsg(t, j);
  } else if (t == "boom") {
    Vec3 c;
    if (v3(j, "p", c)) boomFx(c, std::max(1.0f, std::min(20.0f, num(j, "r", 4.5f))));
  } else if (t == "reload" || t == "ads") {
    const int a = netActorOf(str(j, "id").c_str());
    if (a > 0) {
      Bot& rb = bots_[(size_t)(a - 1)];
      if (t == "reload") { rb.nrD = std::max(0.2f, std::min(5.0f, num(j, "d", 1.5f))); rb.nrT = rb.nrD; }
      else rb.nAds = num(j, "v") > 0.5f ? 1.0f : 0.0f;
    }
  } else if (t == "loadout") {
    const int a = netActorOf(str(j, "id").c_str());
    const json* lj = field(j, "lo");
    if (a > 0 && lj) { bots_[(size_t)(a - 1)].lo = loadoutFromJson(cdata_, *lj); bots_[(size_t)(a - 1)].color = rgbOf(bots_[(size_t)(a - 1)].lo.c1); }
  }
}

/* ---------- armas del suelo (cliente) ---------- */

void Game::netBroadcastDrop(const PickSpot& s) {
  nhost_.broadcast(json{{"t", "drop"}, {"id", std::string(s.did)}, {"w", s.def->key}, {"a", s.ammo}, {"r", s.reserve}, {"p", wire(s.pos)}});
}

void Game::netPickMsg(const std::string& t, const json& j) {
  if (t == "pk") {
    const int i = (int)num(j, "i", -1);
    if (i >= 0 && (size_t)i < mapPickCount_) picks_[(size_t)i].on = num(j, "on") > 0.5f;
  } else if (t == "drop") {
    Vec3 p;
    const WeaponDef* def = weapons_.find(str(j, "w"));
    const std::string id = str(j, "id").substr(0, 19);
    if (!def || !v3(j, "p", p) || id.empty()) return;
    for (size_t i = mapPickCount_; i < picks_.size(); ++i) if (picks_[i].on && id == picks_[i].did) return;  // ya la tenemos
    addDrop(def, std::max(0, (int)num(j, "a")), std::max(0, (int)num(j, "r")), p, id.c_str());
  } else if (t == "dropgone") {
    const std::string id = str(j, "id");
    for (size_t i = mapPickCount_; i < picks_.size(); ++i) if (picks_[i].on && id == picks_[i].did) picks_[i].on = false;
  } else if (t == "got") {
    const WeaponDef* def = pdef(weapons_.find(str(j, "w")));
    if (!def) return;
    const int a = std::max(0, (int)num(j, "a")), r = std::max(0, (int)num(j, "r"));
    audio().play(Snd::Pick);
    if (wpn_.cur().def == def || wpn_.other().def == def) {
      wpn_.addAmmo(def, a + r);
      setTip(("+ MUNICION " + def->shortName).c_str());
    } else {
      wpn_.equip(wpn_.curIndex(), def, a, r);
      pickCd_ = 0.9f;
      setTip(def->name.c_str());
    }
  }
}

/* ---------- jugador remoto ---------- */

/// Guarda el estado recién leído (`b.tp`, `b.tyaw`...) con la hora del emisor (`ms`); los clientes antiguos y la web no la mandan: vale la de llegada.
void Game::netSnap(Bot& b, NetClock& clk, const json& j) {
  const double sent = sentAt(j, time_);
  clk.push(sent, time_);
  b.snaps.push({sent, b.tp, b.tyaw, b.tpitch, b.tair});
}

/// Un `ping` por segundo y cierre de las conexiones mudas: sin esto, si alguien pierde la señal la partida se queda congelada sin avisar.
void Game::netAlive(double now) {
  const double gap = nLastUpd_ > 0 ? now - nLastUpd_ : 0;
  nLastUpd_ = now;
  if (gap > 1.0) {  // esta máquina estuvo parada (carga, app en segundo plano): ese tiempo no cuenta como silencio de los demás
    nLastRx_ += gap;
    for (Bot& b : bots_) b.lastRx += gap;
  }
  if (nrole_ == NetRole::Host) {
    for (Bot& b : bots_)
      if (b.remote && !b.gone && b.pings && b.conn >= 0 && now - b.lastRx > kSilenceLimit) { b.pings = false; nhost_.kick(b.conn); }
    return;
  }
  if (now >= nNextPing_) { nNextPing_ = now + 1.0; ncli_.send(json{{"t", "ping"}, {"c", std::floor(now * 1000.0)}, {"r", nPing_}}); }
  if (nPongs_ && now - nLastRx_ > kSilenceLimit) ncli_.drop();
}

void Game::stepRemote(Bot& b, int id, float dt) {
  if (nrole_ == NetRole::Host) {
    b.vit.tick(time_, dt);
    if (b.vit.dead && time_ >= b.vit.respawnAt && !roundOver_ && nStarted_) { respawnActor(id); return; }
  }
  { const float pt = b.nrT; b.nrT = std::max(0.0f, b.nrT - dt); if (pt > 0) remoteReloadSounds(b, pt); }
  if (b.vit.dead) { b.st = Bot::Dead; b.ps.vel.x *= 0.8f; b.ps.vel.z *= 0.8f; return; }
  b.st = Bot::Patrol;
  if (!b.tvalid) { b.ps.pos = b.tp; b.tvalid = true; }
  const Vec3 prev = b.ps.pos;
  const float iv = dt > 1e-4f ? 1.0f / dt : 0.0f;
  const bool host = nrole_ == NetRole::Host;
  if (host) b.clk.step(time_, dt);
  SnapBuf::Snap s;
  if (b.snaps.sample((host ? b.clk : hostClock_).play(), s)) {  // entre dos estados reales, un poco en el pasado (interp.h)
    b.ps.pos = s.p; b.ps.yaw = s.yaw; b.ps.pitch = s.pitch; b.ps.grounded = !s.air;
  }
  if (length(b.ps.pos - prev) > 3.0f) return;   // aparición o plataforma: sin velocidad falsa
  b.ps.vel.x += ((b.ps.pos.x - prev.x) * iv - b.ps.vel.x) * 0.2f;
  b.ps.vel.z += ((b.ps.pos.z - prev.z) * iv - b.ps.vel.z) * 0.2f;
}

}  // namespace av
