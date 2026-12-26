// Bots que se quedan quietos: simula partidas con 5 bots en cada mapa (jugador invulnerable) y cuenta ventanas de 3 s en
// las que un bot vivo no avanza 0,6 m. Falla si alguno pasa 9 s seguidos quieto o si el total supera el 4 %.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include "assets.h"
#include "data.h"
#include "game.h"
using namespace av;
int main(int argc, char** argv) {
  assetSetBaseDir(ARENA_DATA_DIR);
  const float T = argc > 1 ? (float)atof(argv[1]) : 150.f;
  std::vector<std::string> ids; std::string err;
  if (!loadMapIds(ids, err)) { std::printf("%s\n", err.c_str()); return 1; }
  int fails = 0;
  for (const std::string& id : ids) {
    Game g; g.setBots(5);
    if (!g.loadData(id, err)) { std::printf("%s\n", err.c_str()); return 1; }
    InputState in; const float dt = 1 / 60.f;
    const size_t nb = g.bots().size();
    std::vector<Vec3> p0(nb); std::vector<int> run(nb, 0);
    int quiet = 0, wins = 0, worst = 0;
    for (size_t i = 0; i < nb; ++i) p0[i] = g.bots()[i].ps.pos;
    float t = 0, next = 3;
    while (t < T) {
      g.vitalsMut().hp = 100; g.vitalsMut().sh = 100;
      if (g.screen() != Game::Screen::Playing) { g.startMatch(); for (size_t i = 0; i < nb; ++i) { p0[i] = g.bots()[i].ps.pos; run[i] = 0; } }
      g.update(dt, in); t += dt;
      if (t < next) continue;
      next += 3;
      for (size_t i = 0; i < nb; ++i) {
        const Bot& b = g.bots()[i];
        const float d = std::hypot(b.ps.pos.x - p0[i].x, b.ps.pos.z - p0[i].z);
        p0[i] = b.ps.pos;
        if (b.st == Bot::Dead || b.vit.dead) { run[i] = 0; continue; }
        ++wins;
        if (d < 0.6f) {
          ++quiet; worst = std::max(worst, ++run[i]);
          if (std::getenv("DBG")) std::printf("  %s t=%.0f bot%zu quieto st=%d (%.1f,%.1f,%.1f)\n", id.c_str(), t, i, (int)b.st, b.ps.pos.x, b.ps.pos.y, b.ps.pos.z);
        } else run[i] = 0;
      }
    }
    const float pct = wins ? 100.0f * (float)quiet / (float)wins : 0;
    std::printf("%s: %d/%d ventanas quietas (%.1f %%), racha máxima %d s\n", id.c_str(), quiet, wins, pct, worst * 3);
    if (worst >= 3 || pct > 4.0f) { ++fails; std::printf("FALLO %s: bots quietos\n", id.c_str()); }
  }
  {  // Fundición: junto a este pilar el bot se saltaba el primer nodo del camino y empujaba la esquina hasta que saltaba el vigilante
    Game g; g.setBots(1);
    if (!g.loadData("foundry", err)) { std::printf("%s\n", err.c_str()); return 1; }
    InputState in;
    const Vec3 at{-20.45f, 0.0f, 20.03f};
    for (int i = 0; i < 30; ++i) g.update(1 / 60.f, in);
    g.playerMut().pos = {20, 0, -26};  // el jugador, lejos y sin línea de visión
    Bot& b = g.botsMut()[0];
    b.ps = PlayerState{}; b.ps.pos = at;
    b.vit.reset(); b.tid = -1; b.st = Bot::Chase; b.chaseT = 8; b.hasLast = true; b.lastSeen = {-2, 0, 27.5f}; b.flanked = true; b.gk = 0; b.plen = 0; b.stuck = 0; b.scan = 9;
    float away = 0;
    for (int i = 0; i < 150; ++i) { g.vitalsMut().hp = 100; g.update(1 / 60.f, in); away = std::max(away, std::hypot(b.ps.pos.x - at.x, b.ps.pos.z - at.z)); }
    std::printf("foundry, pilar: se aleja %.1f m en 2,5 s\n", (double)away);
    if (away < 5.0f) { ++fails; std::printf("FALLO: atascado en el pilar\n"); }
  }
  if (fails) return 1;
  std::printf("OK\n");
  return 0;
}
