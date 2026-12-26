// Mensajes rotos por la red: un compañero con otra versión, un programa ajeno en el mismo puerto o alguien con mala idea manda JSON con tipos
// cambiados, números absurdos, texto que no es UTF-8 o campos que faltan. El juego los ignora: ni se cierra ni deja números no finitos en la partida.
// Uso: arena_netfuzz_tests anfitrion|cliente|baliza
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "assets.h"
#include "game.h"
#include "lan.h"

using namespace av;
using nlohmann::json;

static int g_fail = 0;
#define CHECK(c, ...) do { if (!(c)) { ++g_fail; std::printf("FALLO %s:%d: %s -> ", __FILE__, __LINE__, #c); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static const float kDt = 1.0f / 60.0f;
static std::mt19937 g_rng(20261226);
static int rnd(int n) { return (int)(g_rng() % (unsigned)n); }

/// Valor de cualquier tipo, a menudo con números que no caben en un `int` ni en un `float`.
static json junk() {
  switch (rnd(14)) {
    case 0: return nullptr;
    case 1: return true;
    case 2: return -1;
    case 3: return 1e300;
    case 4: return -1e30;
    case 5: return 18446744073709551615ull;
    case 6: return std::string();
    case 7: return std::string("\xff\xc3(\xf0", 5);  // no es UTF-8
    case 8: return std::string(3000, 'z');
    case 9: return json::array();
    case 10: return json::array({1, "x", nullptr, 1e300, json::object()});
    case 11: return json::object();
    case 12: return json{{"k", 5}, {"a", "x"}, {"r", nullptr}, {"id", json::array()}};
    default: return rnd(2000) - 1000;
  }
}

/// Copia de `m` con uno o varios campos cambiados, quitados o rotos por dentro (el tipo de mensaje casi siempre se respeta, para llegar al código que lo lee).
static json mutate(json m) {
  for (int n = 1 + rnd(3); n-- > 0 && !m.empty();) {
    auto it = m.begin();
    std::advance(it, rnd((int)m.size()));
    if (m.is_object() && it.key() == "t" && rnd(20)) continue;
    if (rnd(6) == 0) m.erase(it);
    else if ((it->is_array() || it->is_object()) && !it->empty() && rnd(3)) *it = mutate(*it);
    else *it = junk();
  }
  return m;
}

static std::string raw(const json& j) {  // los bytes que no son UTF-8 viajan tal cual
  try { return j.dump(); } catch (const json::exception&) {}
  std::string s = net::jdump(j);
  const std::string bad = "\xef\xbf\xbd";
  for (size_t p; (p = s.find(bad)) != std::string::npos;) s.replace(p, bad.size(), "\xc3");
  return s;
}

static bool sane(const Game& g) {
  auto ok = [](const Vec3& p) { return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z); };
  if (!ok(g.player().pos)) return false;
  for (const Bot& b : g.bots()) if (!b.gone && (!ok(b.ps.pos) || !std::isfinite(b.ps.yaw) || !std::isfinite(b.vit.hp))) return false;
  return true;
}

static json lo() { return loadoutToJson(Loadout{}); }
static json p3(double x) { return json::array({x, 1.0, -x}); }

/// El anfitrión recibe basura de alguien que ya se ha presentado.
static void fuzzHost() {
  std::string err;
  auto g = std::make_unique<Game>();
  g->setBots(3);
  CHECK(g->loadData("kepler", err), "%s", err.c_str());
  CHECK(g->netHost(3, err, 0, 40000 + (int)(getpid() % 2000), true), "%s", err.c_str());
  const std::vector<json> ms = {
      {{"t", "hello"}, {"name", "Ana"}, {"lo", lo()}, {"nv", 3}},
      {{"t", "ping"}, {"c", 1234}, {"r", 20}},
      {{"t", "st"}, {"id", "p1"}, {"p", p3(2)}, {"y", 0.5}, {"x", 0.1}, {"a", 0}, {"c", 1}, {"w", "rifle"}, {"am", 20}, {"rs", 60}, {"ms", 4000}},
      {{"t", "team"}},
      {{"t", "shot"}, {"sp", 0}, {"w", "rifle"}, {"o", p3(1)}, {"e", json::array({p3(3)})}, {"hits", json::array({json::array({"bot0", 12, 1})})}},
      {{"t", "shot"}, {"w", "melee"}, {"hits", json::array({json::array({"bot1", 60, 0})})}},
      {{"t", "gr"}, {"o", p3(1)}, {"v", p3(4)}},
      {{"t", "proj"}, {"id", "\xc3\xb1\xc3\xb1\xc3\xb1\xc3\xb1\xc3\xb1\xc3\xb1\xc3\xb1\xc3\xb1\xc3\xb1\xc3\xb1\xc3\xb1x\xc3\xb1"}, {"o", p3(1)}, {"v", p3(30)}},
      {{"t", "pick"}, {"kind", "spawn"}, {"id", 0}, {"cw", {{"k", "smg"}, {"a", 10}, {"r", 20}}}},
      {{"t", "pick"}, {"kind", "drop"}, {"id", "d1"}, {"cw", {{"k", "smg"}, {"a", 10}, {"r", 20}}}},
      {{"t", "reload"}, {"d", 1.5}}, {{"t", "ads"}, {"v", 1}}, {{"t", "loadout"}, {"lo", lo()}}, {{"t", "fall"}}};
  int joins = 0;
  long sent = 0;
  InputState in;
  net::LanClient c;
  for (int f = 0; f < 2400; ++f) {  // 40 s de partida
    if (c.state() == net::LanClient::Idle || c.state() == net::LanClient::Closed) {
      CHECK(c.connect("127.0.0.1", g->netPort(), err), "%s", err.c_str());
      c.send(rnd(2) ? ms[0] : mutate(ms[0]));
      c.send(ms[0]);
      ++joins;
    }
    if (f == 120) CHECK(g->netBegin(), "netBegin");
    c.poll();
    json j;
    while (c.next(j)) {}
    for (int k = 0; k < 4 && c.state() == net::LanClient::Open; ++k) {
      json m = ms[(size_t)rnd((int)ms.size())];
      if (rnd(8)) m = mutate(m);
      if (rnd(3) == 0 && !g->map().spawns.empty() && net::jstr(m, "t") == "pick" && f % 7 == 0) m["id"] = rnd(8);
      c.send(m); ++sent;
    }
    if (f % 600 == 599) c.close();  // vuelve a entrar
    g->update(kDt, in);
    if (!sane(*g)) { CHECK(false, "estado no finito en el fotograma %d", f); break; }
    if (f % 8 == 0) usleep(1000);
  }
  CHECK(g->netRole() == Game::NetRole::Host && joins >= 3 && sent > 5000, "el anfitrión sigue en pie (entradas %d, mensajes %ld)", joins, sent);
}

/// El cliente recibe basura de un anfitrión.
static void fuzzClient() {
  std::string err;
  auto g = std::make_unique<Game>();
  g->setBots(0);
  CHECK(g->loadData("kepler", err), "%s", err.c_str());
  net::LanHost h;
  CHECK(h.start(0, "Sala", 12, err, 42000 + (int)(getpid() % 2000), true), "%s", err.c_str());
  const json me{{"id", "h"}, {"name", "Ana"}, {"lo", lo()}, {"k", 1}, {"d", 2}, {"tm", 0}};
  const json welcome{{"t", "welcome"}, {"id", "p1"}, {"players", json::array({me})}, {"pk", json::array({1, 0, 1})}, {"drops", json::array({json{{"id", "d1"}, {"w", "smg"}, {"a", 5}, {"r", 9}, {"p", p3(2)}}})},
                     {"rt", 500}, {"tm", 1}, {"ts", {3, 4}}, {"started", true}, {"name", "Sala"}, {"map", "kepler"}, {"amb", {{"p", 0.3}, {"s", 4000000000u}, {"t", 3.5}}}};
  const std::vector<json> ms = {
      {{"t", "pong"}, {"c", 1000}}, {{"t", "amb"}, {"p", 0.4}, {"s", 77}, {"t0", 3}},
      {{"t", "join"}, {"id", "p2"}, {"name", "Bea"}, {"lo", lo()}, {"tm", 1}}, {{"t", "join"}, {"id", "bot0"}, {"name", "Bot"}, {"lo", lo()}, {"tm", 0}},
      {{"t", "leave"}, {"id", "p2"}}, {{"t", "team"}, {"id", "p1"}, {"tm", 1}},
      {{"t", "sn"}, {"ms", 5000}, {"l", json::array({json::array({"h", 100, 5, 200, 300, 10, 0, "rifle"}), json::array({"bot0", 100, 5, 200, 300, 10, 2, "smg"})})}},
      {{"t", "st"}, {"id", "h"}, {"p", p3(3)}, {"y", 1}, {"x", 0}, {"a", 0}, {"c", 0}, {"w", "smg"}, {"ms", 5000}},
      {{"t", "fx"}, {"id", "h"}, {"w", "shotgun"}, {"o", p3(1)}, {"e", json::array({p3(3), p3(4)})}, {"sp", 0}},
      {{"t", "ps"}, {"rt", 400}, {"l", json::array({json::array({"h", 80, 20, 0, 3, 1, 25, 2}), json::array({"p1", 100, 100, 0, 1, 1, 20, 0})})}, {"ts", {5, 6}}},
      {{"t", "kill"}, {"k", "h"}, {"v", "p1"}, {"h", 1}, {"w", "Rifle"}, {"as", json::array({"p1"})}}, {{"t", "kill"}, {"k", "p1"}, {"v", "bot0"}, {"h", 0}, {"w", ""}},
      {{"t", "spawn"}, {"id", "p1"}, {"p", p3(5)}, {"n", 2}}, {{"t", "spawn"}, {"id", "h"}, {"p", p3(6)}}, {{"t", "end"}, {"w", "Ana"}, {"tw", 0}}, {{"t", "reset"}, {"cd", 3}},
      {{"t", "gr"}, {"id", "h"}, {"o", p3(1)}, {"v", p3(5)}}, {{"t", "proj"}, {"by", "h"}, {"o", p3(1)}, {"v", p3(5)}}, {{"t", "dmg"}, {"f", {1, 2}}},
      {{"t", "pk"}, {"i", 1}, {"on", 0}}, {{"t", "drop"}, {"id", "d7"}, {"w", "smg"}, {"a", 5}, {"r", 9}, {"p", p3(2)}}, {{"t", "dropgone"}, {"id", "d7"}}, {{"t", "got"}, {"w", "smg"}, {"a", 20}, {"r", 40}},
      {{"t", "boom"}, {"p", p3(2)}, {"r", 4}}, {{"t", "reload"}, {"id", "h"}, {"d", 2}}, {{"t", "ads"}, {"id", "h"}, {"v", 1}}, {{"t", "loadout"}, {"id", "h"}, {"lo", lo()}}, {{"t", "begin"}, {"cd", 3}}};
  int joins = 0;
  long sent = 0;
  InputState in;
  std::vector<int> conns;
  for (int f = 0; f < 2400; ++f) {
    if (g->netRole() == Game::NetRole::Off) { CHECK(g->netJoin("127.0.0.1", h.port(), err), "%s", err.c_str()); ++joins; }
    h.poll(net::nowSec());
    net::LanHost::Event e;
    while (h.next(e)) {
      if (e.kind == net::LanHost::Event::Leave) for (size_t i = 0; i < conns.size(); ++i) if (conns[i] == e.conn) { conns.erase(conns.begin() + (long)i); break; }
      if (e.kind == net::LanHost::Event::Data && net::jstr(e.j, "t") == "hello") { h.sendRaw(e.conn, raw(joins % 4 == 0 ? mutate(welcome) : welcome)); conns.push_back(e.conn); }
    }
    for (int c : conns)
      for (int k = 0; k < 4; ++k) {
        const json& m = ms[(size_t)rnd((int)ms.size())];
        h.sendRaw(c, raw(rnd(6) ? mutate(m) : m)); ++sent;
      }
    in.fire = (f / 30) % 2 == 0;
    g->update(kDt, in);
    if (!sane(*g)) { CHECK(false, "estado no finito en el fotograma %d", f); break; }
    if (f % 500 == 499) g->netLeave();
    if (f % 8 == 0) usleep(1000);
  }
  CHECK(joins >= 4 && sent > 5000, "el cliente sigue en pie (entradas %d, mensajes %ld)", joins, sent);
}

/// Datagramas ajenos en el puerto de la baliza.
static void fuzzBeacon() {
  std::string err;
  net::LanDiscovery d;
  const int port = 44000 + (int)(getpid() % 2000);
  CHECK(d.start(port, err), "%s", err.c_str());
  const int fd = ::socket(AF_INET, SOCK_DGRAM, 0);
  sockaddr_in a{};
  a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); a.sin_port = htons((uint16_t)port);
  const json ok{{"game", "arenavector"}, {"v", 1}, {"name", "Sala"}, {"players", 2}, {"max", 12}, {"port", 27961}};
  for (int i = 0; i < 4000; ++i) {
    std::string s = raw(i % 5 ? mutate(ok) : ok);
    if (rnd(10) == 0) s.resize((size_t)rnd((int)s.size() + 1));
    if (s.size() > 1400) s.resize(1400);
    ::sendto(fd, s.data(), s.size(), 0, (sockaddr*)&a, sizeof a);
    if (i % 20 == 0) d.poll(i * 0.001);
  }
  ::sendto(fd, raw(ok).data(), raw(ok).size(), 0, (sockaddr*)&a, sizeof a);
  usleep(2000);
  d.poll(4.0);
  bool seen = false;
  for (const auto& r : d.rooms()) seen |= r.name == "Sala" && r.port == 27961 && r.max == 12;
  CHECK(seen, "la sala buena sigue en la lista (%zu)", d.rooms().size());
  ::close(fd);
}

int main(int argc, char** argv) {
  assetSetBaseDir(ARENA_DATA_DIR);
  const std::string p = argc > 1 ? argv[1] : "";
  if (p.empty() || p == "anfitrion") fuzzHost();
  if (p.empty() || p == "cliente") fuzzClient();
  if (p.empty() || p == "baliza") fuzzBeacon();
  if (g_fail) { std::printf("%d fallos\n", g_fail); return 1; }
  std::printf("mensajes rotos: correcto\n");
  return 0;
}
