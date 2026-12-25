// Pruebas de bots y reglas: camino A* entre puntos de aparición de cada mapa, regeneración de escudo y una simulación
// sin GL en la que un bot acaba matando al jugador (que está quieto).
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "assets.h"
#include "data.h"
#include "game.h"
#include "gltf_loader.h"
#include "rules.h"

using namespace av;

static int g_fail = 0;
#define CHECK(c, ...) do { if (!(c)) { ++g_fail; std::printf("FALLO %s:%d: %s -> ", __FILE__, __LINE__, #c); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static const float kDt = 1.0f / 60.0f;

int main(int argc, char** argv) {
  assetSetBaseDir(argc > 1 ? argv[1] : ARENA_DATA_DIR);
  std::string err;

  // --- reglas: escudo y vida ---
  {
    Vitals v;
    CHECK(!v.damage(60, false, 10.0f) && v.sh == 40.0f && v.hp == 100.0f, "el daño va primero al escudo");
    for (float t = 10.0f; t < 13.9f; t += kDt) v.tick(t, kDt);
    CHECK(v.sh == 40.0f, "no regenera antes de 4 s (sh=%.1f)", v.sh);
    float t = 13.9f;
    for (; t < 14.0f + 1.6f; t += kDt) v.tick(t, kDt);  // 1,5 s a 40/s = 60 -> lleno
    CHECK(v.sh >= 99.9f, "el escudo regenera a 40/s (sh=%.1f)", v.sh);
    v.damage(250, false, t);
    CHECK(v.dead && v.hp == 0, "250 de daño matan");
    Vitals s;
    s.damage(40, true, 0);
    CHECK(s.sh == 80.0f, "autodaño al 50 %% (sh=%.1f)", s.sh);
    Vitals h;
    h.damage(130, false, 0);  // sh 0, hp 70
    for (float u = 0; u < 4.0f + 1.0f; u += kDt) h.tick(u + 0.001f, kDt);
    CHECK(h.sh > 30.0f && h.hp == 70.0f, "primero escudo, luego vida (sh=%.1f hp=%.1f)", h.sh, h.hp);
  }

  // --- navegación: camino entre todos los pares de aparición de cada mapa ---
  std::vector<std::string> mapIds;
  CHECK(loadMapIds(mapIds, err), "%s", err.c_str());
  CHECK(mapIds.size() >= 5, "faltan mapas (%zu)", mapIds.size());
  for (const std::string& ids : mapIds) {
    const char* id = ids.c_str();
    Game g;
    g.setBots(0);
    CHECK(g.loadData(id, err), "%s: %s", id, err.c_str());
    const NavGraph& nav = g.nav();
    CHECK(nav.nodeCount() > 20, "%s: pocos nodos (%d)", id, nav.nodeCount());
    const auto& sp = g.map().spawns;
    int ok = 0, tot = 0;
    int buf[64];
    for (size_t i = 0; i < sp.size(); ++i)
      for (size_t j = 0; j < sp.size(); ++j) {
        if (i == j) continue;
        const Vec3 a = babylonToWorld(sp[i].x, sp[i].y, sp[i].z), b = babylonToWorld(sp[j].x, sp[j].y, sp[j].z);
        const int na = nav.nearest(a, 8.0f), nb = nav.nearest(b, 8.0f);
        ++tot;
        if (na >= 0 && nb >= 0 && nav.path(na, nb, buf, 64) > 0) ++ok;
      }
    CHECK(tot > 0 && ok == tot, "%s: camino entre spawns %d/%d", id, ok, tot);
    std::printf("%s: nav %d nodos %d aristas %d comp., caminos entre spawns %d/%d\n", id, nav.nodeCount(), nav.edgeCount(), nav.components(), ok, tot);
  }


  // --- letalidad: un bot contra un jugador quieto a ~25 m con línea de visión debe matarlo en < 8 s ---
  for (const std::string& ids : mapIds) {
    const char* id = ids.c_str();
    Game g;
    g.setBots(1);
    CHECK(g.loadData(id, err), "%s", err.c_str());
    const NavGraph& nav = g.nav();
    // pares de nodos del grafo a 22..28 m con visión directa a la altura del pecho
    struct Pair { int a, b; };
    std::vector<Pair> pairs;
    for (int i = 0; i < nav.nodeCount() && pairs.size() < 6; ++i)
      for (int j = i + 1; j < nav.nodeCount() && pairs.size() < 6; ++j) {
        const Vec3 &a = nav.node(i), &b = nav.node(j);
        const float d = std::hypot(a.x - b.x, a.z - b.z);
        if (d < 22 || d > 28 || std::fabs(a.y - b.y) > 1.0f) continue;
        const Vec3 o{a.x, a.y + 1.3f, a.z}, t{b.x, b.y + 1.3f, b.z}, dir = normalize(t - o);
        if (g.world().raycast(o, dir, length(t - o)) >= 0) continue;
        if (!pairs.empty() && std::hypot(pairs.back().a - i, 0.0f) < 3) continue;  // variedad
        pairs.push_back({i, j});
      }
    CHECK(!pairs.empty(), "%s: sin pares a 25 m con visión", id);
    float worst = 0, sum = 0;
    int n = 0;
    for (const Pair& pr : pairs) {
      Game h;
      h.setBots(1);
      h.loadData(id, err);
      const Vec3 pa = h.nav().node(pr.a), pb = h.nav().node(pr.b);
      h.playerMut().pos = {pa.x, pa.y + 0.05f, pa.z};
      h.playerMut().vel = {0, 0, 0};
      Bot& bt = h.botsMut()[0];
      bt.ps.pos = {pb.x, pb.y + 0.05f, pb.z};
      bt.ps.yaw = std::atan2(-(pa.x - pb.x), -(pa.z - pb.z));
      InputState in;
      float t = 0;
      while (t < 30.0f && h.vitals().deaths == 0) { h.update(kDt, in); t += kDt; if (std::getenv("DBG") && (int)(t * 60) % 30 == 0) std::printf("  t=%.1f st=%d bhp=%.0f tid=%d d=%.1f sh=%.0f hp=%.0f ammo=%d grens=%d live=%d\n", t, (int)bt.st, bt.vit.hp, bt.tid, std::hypot(bt.ps.pos.x - h.player().pos.x, bt.ps.pos.z - h.player().pos.z), h.vitals().sh, h.vitals().hp, bt.wpn.cur().ammo, bt.grens, h.liveGrenades()); }
      std::printf("%s: bot (%s, %d disparos) a %.0f m mata al jugador quieto en %.2f s [jugador (%.1f,%.1f,%.1f) bot (%.1f,%.1f,%.1f)]\n", id, bt.wpn.cur().def->key.c_str(), bt.wpn.totalShots(), std::hypot(pa.x - pb.x, pa.z - pb.z), t, pa.x, pa.y, -pa.z, pb.x, pb.y, -pb.z);
      // cada duelo < 12 s (a veces pierde la línea de visión al ametrallar detrás de una columna) y de media < 6 s
      CHECK(h.vitals().deaths > 0 && t < 12.0f, "%s: el bot tarda %.1f s en matar a un jugador quieto a ~25 m", id, t);
      worst = std::max(worst, t); sum += t; ++n;
    }
    if (n) std::printf("%s: tiempo para matar: medio %.2f s, peor %.2f s\n", id, sum / (float)n, worst);
    CHECK(n && sum / (float)n < 6.0f, "%s: los bots tardan de media %.1f s en matar", id, n ? sum / (float)n : 0.0f);
  }

  // --- granadas: mecha de 1,8 s y daño por distancia con visión (muñecos inmóviles) ---
  {
    Game g;
    g.setBots(0);
    g.setDummies(true);
    CHECK(g.loadData("kepler", err), "%s", err.c_str());
    Dummy& d0 = g.dummiesMut()[0];
    const Vec3 p = d0.pos;
    InputState in;
    g.throwGrenade(Game::kPlayerId, {p.x, p.y + 0.5f, p.z}, {0, 0, 0});
    CHECK(g.liveGrenades() == 1, "la granada debe estar en vuelo");
    for (float t = 0; t < 1.6f; t += kDt) g.update(kDt, in);
    CHECK(g.liveGrenades() == 1 && d0.hp == 100.0f, "no explota antes de 1,8 s (hp=%.0f)", d0.hp);
    for (float t = 0; t < 0.4f; t += kDt) g.update(kDt, in);
    CHECK(g.liveGrenades() == 0, "explota a los 1,8 s");
    CHECK(d0.dead || d0.hp < 20.0f, "una granada a los pies casi mata (hp=%.0f)", d0.hp);
  }

  // --- simulación: 1 bot contra un jugador quieto; algún bot lo mata ---
  {
    Game g;
    g.setBots(1);
    CHECK(g.loadData("kepler", err), "%s", err.c_str());
    InputState in;
    float t = 0;
    bool died = false;
    while (t < 240.0f && !died) {
      g.update(kDt, in);
      t += kDt;
      died = g.vitals().deaths > 0;
    }
    std::printf("sim: el jugador quieto muere a los %.1f s (muertes=%d)\n", t, g.vitals().deaths);
    CHECK(died, "ningún bot mató al jugador en 240 s");
    int botKills = 0;
    for (const Bot& b : g.bots()) botKills += b.vit.kills;
    CHECK(botKills >= 1, "los bots no registran bajas");
  }

  // --- partida: límite de bajas y ajustes guardados ---
  {
    Game g;
    g.setBots(3);
    CHECK(g.loadData("kepler", err), "%s", err.c_str());
    CHECK(g.screen() == Game::Screen::Playing, "la partida empieza jugando");
    g.setTeamScore(g.teamOf(1), kTeamKillLimit - 1);
    g.vitalsMut().hp = 100;
    g.damageActor(0, 9999.0f, 1, false, g.botsMut()[0].ps.pos, "rifle");
    InputState in;
    g.update(1.0f / 60.0f, in);
    CHECK(g.screen() == Game::Screen::Results, "al llegar al límite de bajas se muestra la pantalla de resultados");
    const float t0 = g.gameTime();
    g.update(0.5f, in);
    CHECK(g.screen() == Game::Screen::Results, "los resultados se mantienen");
    CHECK(std::fabs(g.gameTime() - t0) < 0.6f, "reloj de menú");
    in.backPress = true; g.update(0.01f, in);
    CHECK(g.screen() == Game::Screen::Menu, "atrás en resultados vuelve al menú");

    g.initSettings("", Settings{});
    in.uiTap = false;
    CHECK(g.startMatch() && g.teamScore(0) == 0 && g.teamScore(1) == 0 && g.screen() == Game::Screen::Playing && g.kills() == 0 && g.bots()[0].vit.kills == 0, "revancha: partida nueva sin bajas");
    Settings s; s.quality = 2; s.sens = 1.7f; s.fpsCap = 30; s.map = "glacier";
    const std::string f = "/tmp/av_ajustes_prueba.txt";
    CHECK(saveSettings(f, s), "guardar ajustes");
    Settings r;
    CHECK(loadSettings(f, r) && r == s, "ajustes: ida y vuelta");
    Settings bad; bad.quality = 9; bad.sens = 99; bad.fpsCap = 45; clampSettings(bad);
    CHECK(bad.quality == kQualityMax && bad.sens <= 2.5f && bad.fpsCap == 0, "ajustes: límites");
    std::remove(f.c_str());
  }

  if (g_fail) { std::printf("%d fallos\n", g_fail); return 1; }
  std::printf("OK\n");
  return 0;
}
