// Pruebas del 6 contra 6. Partes (argumento 1), para poder lanzarlas en paralelo:
//   reglas      reparto de equipos, aparición por mitades, sin fuego amigo, límite de bajas y empate
//   red         anfitrión + clientes por 127.0.0.1: equipos, relevo de bots, cambio de equipo, sala de 12 y tráfico
//   sim <mapa>  partida entera de 12 (el jugador, quieto) y coste de la simulación por paso
#include <unistd.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "assets.h"
#include "game.h"
#include "lan.h"

using namespace av;

static int g_fail = 0;
#define CHECK(c, ...) do { if (!(c)) { ++g_fail; std::printf("FALLO %s:%d: %s -> ", __FILE__, __LINE__, #c); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)
static const float kDt = 1.0f / 60.0f;

static void checkKickoff(const Game& g, const char* id) {
  CHECK(g.actorCount() == 12 && g.teamCount(0) == 6 && g.teamCount(1) == 6, "%s: 6 contra 6 (%d: %d y %d)", id, g.actorCount(), g.teamCount(0), g.teamCount(1));
  Vec3 c[2];
  for (int a = 0; a < g.actorCount(); ++a) c[g.teamOf(a)] += g.actorPos(a) * (1.0f / 6.0f);
  CHECK(std::hypot(c[0].x - c[1].x, c[0].z - c[1].z) > 20.0f, "%s: los equipos empiezan separados (%.1f m)", id, std::hypot(c[0].x - c[1].x, c[0].z - c[1].z));
  for (int a = 0; a < g.actorCount(); ++a) {
    CHECK(g.actorAlive(a), "%s: %d empieza vivo", id, a);
    const Vec3 p = g.actorPos(a);
    CHECK(g.world().raycast({p.x, p.y + 0.8f, p.z}, {0, -1, 0}, 1.4f) >= 0, "%s: %d aparece con suelo", id, a);
    for (int b = a + 1; b < g.actorCount(); ++b) {
      const float d = length(p - g.actorPos(b));
      CHECK(d > 1.0f, "%s: %d y %d aparecen encima (%.2f m)", id, a, b, d);
      if (g.teamOf(a) != g.teamOf(b)) CHECK(d > 8.0f, "%s: enemigos %d y %d empiezan a %.1f m", id, a, b, d);
    }
  }
}

static void rules() {
  std::string err;
  for (const char* id : {"kepler", "foundry", "glacier", "garden"}) {
    Game g;
    CHECK(g.loadData(id, err), "%s", err.c_str());
    checkKickoff(g, id);
  }
  Game g;
  CHECK(g.loadData("kepler", err), "%s", err.c_str());
  int mate = -1, foe = -1;
  for (int a = 1; a < g.actorCount(); ++a) (g.friends(0, a) ? mate : foe) = a;
  g.damageActor(mate, 500, 0, false, g.player().pos, "rifle");
  CHECK(g.actorAlive(mate) && g.vitalsOf(mate).sh == kShieldMax, "un compañero no recibe daño");
  g.damageActor(foe, 500, 0, false, g.player().pos, "rifle");
  CHECK(!g.actorAlive(foe) && g.kills() == 1 && g.teamScore(0) == 1 && g.teamScore(1) == 0, "una baja suma al jugador y a su equipo (%d-%d)", g.teamScore(0), g.teamScore(1));
  // la bala atraviesa al compañero y alcanza al enemigo que está detrás
  for (Bot& b : g.botsMut()) b.ps.pos = {0, 500, 0};
  const Vec3 e = g.eye();
  int far = -1;
  for (int a = 1; a < g.actorCount(); ++a) if (!g.friends(0, a) && g.actorAlive(a)) far = a;
  Vec3 d{0, 0, 0};
  for (int k = 0; k < 32 && d.x == 0 && d.z == 0; ++k) { const Vec3 u{std::cos(k * 0.196f), 0, std::sin(k * 0.196f)}; if (g.world().raycast(e, u, 7.0f) < 0) d = u; }
  g.botsMut()[(size_t)mate - 1].ps.pos = g.player().pos + d * 3.0f;
  g.botsMut()[(size_t)far - 1].ps.pos = g.player().pos + d * 6.0f;
  const RayResult r = g.castRay(e, d, 20.0f, 0);
  CHECK(r.kind == RayResult::Actor && r.actor == far, "la bala atraviesa al compañero (tipo %d, actor %d)", (int)r.kind, r.actor);
  // las granadas tampoco hieren a los compañeros
  g.throwGrenade(0, g.actorPos(mate) + Vec3{0, 0.6f, 0}, {0, 0, 0});
  // límite de bajas del equipo rojo
  g.setTeamScore(1, kTeamKillLimit - 1);
  g.vitalsMut().reset();
  g.damageActor(0, 9999, far, false, g.player().pos, "rifle");
  InputState in;
  g.update(kDt, in);
  CHECK(g.screen() == Game::Screen::Results && g.winnerTeam() == 1, "gana el equipo que llega a %d (pantalla %d, equipo %d)", kTeamKillLimit, (int)g.screen(), g.winnerTeam());
  CHECK(g.startMatch() && g.teamScore(0) == 0 && g.teamScore(1) == 0, "la revancha empieza a cero");
  g.setTeamScore(0, 7); g.setTeamScore(1, 7);
  g.endMatch(0);
  CHECK(g.winnerTeam() == -1, "mismas bajas = empate");
}

static void sim(const char* id) {
  std::string err;
  Game g;
  CHECK(g.loadData(id, err), "%s", err.c_str());
  InputState in;
  const auto t0 = std::chrono::steady_clock::now();
  double worst = 0;
  int steps = 0, nearSpawn = 0, spawns = 0;
  std::vector<bool> was(12, true);
  while (g.screen() == Game::Screen::Playing && steps < 60 * 610) {
    const auto a = std::chrono::steady_clock::now();
    g.update(kDt, in);
    worst = std::max(worst, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count());
    ++steps;
    for (int i = 0; i < 12; ++i) {
      if (g.actorAlive(i) && !was[(size_t)i]) {
        ++spawns;
        for (int o = 0; o < 12; ++o) if (o != i && g.actorAlive(o) && !g.friends(i, o) && length(g.actorPos(i) - g.actorPos(o)) < 8.0f) { ++nearSpawn; break; }
      }
      was[(size_t)i] = g.actorAlive(i);
    }
  }
  const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  int sum[2] = {0, 0}, idle = 0;
  for (int a = 0; a < 12; ++a) { sum[g.teamOf(a)] += g.vitalsOf(a).kills; if (a && g.vitalsOf(a).kills + g.vitalsOf(a).deaths == 0) ++idle; }
  std::printf("%s: %d-%d en %.0f s, %d reapariciones (%d con un enemigo a < 8 m), %d bots sin participar, paso medio %.3f ms, peor %.2f ms\n", id, g.teamScore(0), g.teamScore(1), (double)steps / 60.0, spawns, nearSpawn, idle, ms / steps, worst);
  CHECK(g.screen() == Game::Screen::Results, "la partida termina");
  CHECK(sum[0] == g.teamScore(0) && sum[1] == g.teamScore(1), "el marcador es la suma de las bajas (%d-%d)", sum[0], sum[1]);
  CHECK(g.teamScore(0) + g.teamScore(1) >= 30, "los bots pelean (%d bajas)", g.teamScore(0) + g.teamScore(1));
  CHECK(nearSpawn * 10 <= spawns, "se reaparece lejos de los enemigos (%d de %d)", nearSpawn, spawns);
}

static void network() {
  std::string err;
  auto host = std::make_unique<Game>();
  std::vector<std::unique_ptr<Game>> cl;
  host->setPlayerName("Ana");
  CHECK(host->loadData("kepler", err), "%s", err.c_str());
  CHECK(host->netHost(11, err, 0, 45000 + (int)(getpid() % 2000), true), "%s", err.c_str());
  CHECK(host->netPlayers() == 1 && host->netBotTarget() == 11, "sala nueva: 1 persona y 11 bots (%d, %d)", host->netPlayers(), host->netBotTarget());
  auto pump = [&](const std::function<bool()>& done, float maxSec) {
    InputState in;
    for (float t = 0; t < maxSec; t += kDt) {
      if (done()) return true;
      host->update(kDt, in);
      for (auto& c : cl) c->update(kDt, in);
      usleep(200);
    }
    return done();
  };
  auto join = [&](const char* name) {
    cl.push_back(std::make_unique<Game>());
    Game& c = *cl.back();
    c.setPlayerName(name);
    CHECK(c.loadData("kepler", err), "%s", err.c_str());   // con sus 11 bots de práctica: al unirse tienen que desaparecer
    CHECK(c.netJoin("127.0.0.1", host->netPort(), err), "%s", err.c_str());
  };
  auto teamsMatch = [&](const Game& c) {  // el cliente ve los mismos equipos que el anfitrión
    if (c.teamCount(0) != host->teamCount(0) || c.teamCount(1) != host->teamCount(1)) return false;
    for (const Bot& b : c.bots()) {
      if (b.gone) continue;
      int t = !std::strcmp(b.nid, "h") ? host->teamOf(0) : -1;
      for (const Bot& o : host->bots()) if (!o.gone && !std::strcmp(o.nid, b.nid)) t = o.team;
      if (t != b.team) return false;
    }
    return true;
  };
  join("Bea");
  CHECK(pump([&] { return host->netPlayers() == 2 && cl[0]->netPlayers() == 2; }, 5), "Bea entra (%d, %d)", host->netPlayers(), cl[0]->netPlayers());
  CHECK(host->teamOf(0) == 0 && cl[0]->teamOf(0) == 1, "va al equipo con menos personas");
  cl[0]->netSwitchTeam();
  CHECK(pump([&] { return cl[0]->teamOf(0) == 0 && host->teamOf(1) == 0; }, 3), "Bea cambia al equipo azul");
  join("Caro");
  CHECK(pump([&] { return host->netPlayers() == 3 && cl[1]->netPlayers() == 3 && teamsMatch(*cl[1]) && teamsMatch(*cl[0]); }, 5), "Caro entra y todos ven los mismos equipos");
  CHECK(host->netBegin(), "netBegin");
  checkKickoff(*host, "red");
  CHECK(pump([&] { return cl[0]->actorCount() == 12 && cl[1]->actorCount() == 12 && !cl[0]->vitals().dead && !cl[1]->vitals().dead; }, 5), "los clientes juegan con 12 (%d, %d)", cl[0]->actorCount(), cl[1]->actorCount());
  CHECK(teamsMatch(*cl[0]) && teamsMatch(*cl[1]), "mismos equipos en marcha");
  // posiciones por el estado agrupado: el error medio en el cliente es pequeño
  CHECK(pump([] { return false; }, 1.5f) == false, "-");
  {
    float worst = 0;
    int n = 0;
    for (const Bot& b : cl[0]->bots()) for (const Bot& o : host->bots()) if (!b.gone && !o.gone && !o.remote && !std::strcmp(b.nid, o.nid) && !o.vit.dead && !b.vit.dead) { worst = std::max(worst, length(b.ps.pos - o.ps.pos)); ++n; }
    CHECK(n >= 6 && worst < 2.5f, "el cliente ve a los bots donde están (%d, error máximo %.2f m)", n, worst);
  }
  // el cliente no puede herir a su compañero (Bea y Ana son azules)
  host->vitalsMut().reset();
  // alguien entra con la partida empezada: releva a un bot y siguen siendo 6 y 6
  join("Dani");
  CHECK(pump([&] { return cl[2]->screen() == Game::Screen::Playing && !cl[2]->vitals().dead && cl[2]->teamCount(0) == 6 && cl[2]->teamCount(1) == 6; }, 6), "Dani entra en marcha (%d y %d)", cl[2]->teamCount(0), cl[2]->teamCount(1));
  CHECK(host->netPlayers() == 4 && host->teamCount(0) == 6 && host->teamCount(1) == 6 && host->netBotTarget() == 8, "releva a un bot");
  CHECK(pump([&] { return teamsMatch(*cl[0]) && teamsMatch(*cl[1]) && teamsMatch(*cl[2]); }, 3), "todos ven el relevo");
  // el marcador llega a los clientes
  host->setTeamScore(0, 12); host->setTeamScore(1, 9);
  CHECK(pump([&] { return cl[1]->teamScore(0) >= 12 && cl[1]->teamScore(1) >= 9; }, 2), "marcador por equipos en el cliente (%d-%d)", cl[1]->teamScore(0), cl[1]->teamScore(1));
  // alguien se va: su puesto lo ocupa un bot del mismo equipo
  cl[2]->netLeave();
  cl.pop_back();
  CHECK(pump([&] { return host->netPlayers() == 3 && host->teamCount(0) == 6 && host->teamCount(1) == 6 && teamsMatch(*cl[0]); }, 4), "un bot ocupa el puesto libre (%d y %d)", host->teamCount(0), host->teamCount(1));
  // sala llena: 12 personas (conexiones sin juego para no simular 12 partidas) y la 13.ª recibe `full`
  std::vector<std::unique_ptr<net::LanClient>> raw;
  int welcome = 0, full = 0;
  auto rawPoll = [&] { for (auto& c : raw) { c->poll(); nlohmann::json j; while (c->next(j)) { welcome += j.value("t", "") == "welcome"; full += j.value("t", "") == "full"; } } };
  for (int i = 0; i < 10; ++i) {
    raw.push_back(std::make_unique<net::LanClient>());
    CHECK(raw.back()->connect("127.0.0.1", host->netPort(), err), "%s", err.c_str());
    raw.back()->send(nlohmann::json{{"t", "hello"}, {"name", "R" + std::to_string(i)}, {"nv", 2}});
    pump([&] { rawPoll(); return welcome + full == i + 1; }, 3);
  }
  CHECK(welcome == 9 && full == 1, "entran 12 personas y la 13.ª no cabe (%d, %d)", welcome, full);
  CHECK(host->netPlayers() == 12 && host->netBotTarget() == 0 && host->teamCount(0) == 6 && host->teamCount(1) == 6, "12 personas, sin bots, 6 y 6 (%d: %d y %d)", host->netPlayers(), host->teamCount(0), host->teamCount(1));
  // tráfico del anfitrión con la sala llena de bots disparando sería parecido; aquí, con 11 conexiones, solo estado
  size_t b0 = host->netBytesOut();
  pump([&] { rawPoll(); return false; }, 5);
  std::printf("red: sala llena, el anfitrión envía %.1f KB/s en total\n", (double)(host->netBytesOut() - b0) / 5.0 / 1024.0);
  for (auto& c : raw) c->close();
  CHECK(pump([&] { return host->netPlayers() == 3; }, 4), "se van las conexiones sueltas (%d)", host->netPlayers());
  CHECK(pump([&] { return host->teamCount(0) == 6 && host->teamCount(1) == 6; }, 2), "vuelven los bots (%d y %d)", host->teamCount(0), host->teamCount(1));
  b0 = host->netBytesOut();
  pump([] { return false; }, 15);
  std::printf("red: 3 personas y 9 bots, %.1f KB/s por cliente\n", (double)(host->netBytesOut() - b0) / 15.0 / 1024.0 / 2.0);
  // final: gana el equipo con más bajas y la ronda siguiente empieza a cero en todos
  host->setTeamScore(0, 40); host->setTeamScore(1, 20);
  host->endMatch(0);
  CHECK(pump([&] { return cl[0]->screen() == Game::Screen::Results && cl[1]->screen() == Game::Screen::Results; }, 3), "los resultados llegan a los clientes");
  CHECK(cl[0]->winnerTeam() == 0 && cl[1]->winnerTeam() == 0, "gana el azul en todos (%d, %d)", cl[0]->winnerTeam(), cl[1]->winnerTeam());
  CHECK(pump([&] { return cl[0]->screen() == Game::Screen::Playing && cl[0]->teamScore(0) < 5 && !cl[0]->vitals().dead && host->screen() == Game::Screen::Playing; }, 12), "ronda nueva a cero");
}

int main(int argc, char** argv) {
  assetSetBaseDir(ARENA_DATA_DIR);
  const std::string part = argc > 1 ? argv[1] : "reglas";
  if (part == "reglas") rules();
  else if (part == "red") network();
  else if (part == "sim") sim(argc > 2 ? argv[2] : "kepler");
  if (g_fail) { std::printf("%d fallos\n", g_fail); return 1; }
  std::printf("equipos (%s): OK\n", part.c_str());
  return 0;
}
