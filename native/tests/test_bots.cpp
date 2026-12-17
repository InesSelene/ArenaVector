// Pruebas de bots y reglas: camino A* entre puntos de aparición de cada mapa, regeneración de escudo y una simulación
// sin GL en la que un bot acaba matando al jugador (que está quieto).
#include <cmath>
#include <cstdio>
#include <string>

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
  const char* maps[] = {"kepler", "foundry", "glacier", "garden"};
  for (const char* id : maps) {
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

  if (g_fail) { std::printf("%d fallos\n", g_fail); return 1; }
  std::printf("OK\n");
  return 0;
}
