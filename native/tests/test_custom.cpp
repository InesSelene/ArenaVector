// Pruebas de personalización y armero: datos exportados, JSON del atuendo (el mismo que viaja por la red), accesorios con efecto en las estadísticas y ajustes guardados.
#include <cstdio>
#include <string>

#include "assets.h"
#include "attachments.h"
#include "data.h"
#include "game.h"
#include "loadout.h"
#include "nlohmann/json.hpp"
#include "settings.h"

using namespace av;

static int g_fail = 0;
#define CHECK(c, ...) do { if (!(c)) { ++g_fail; std::printf("FALLO %s:%d: %s -> ", __FILE__, __LINE__, #c); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

int main(int argc, char** argv) {
  assetSetBaseDir(argc > 1 ? argv[1] : ARENA_DATA_DIR);
  std::string err;
  CustomizeData cd; AttachData ad; WeaponTable wt;
  CHECK(loadCustomizeData(cd, err), "customize: %s", err.c_str());
  CHECK(loadAttachData(ad, err), "attachments: %s", err.c_str());
  CHECK(loadWeapons(wt, err), "weapons: %s", err.c_str());
  CHECK(cd.colors.size() == 10 && cd.visors.size() == 6 && cd.helmets.size() == 5 && cd.chests.size() == 4 && cd.knees.size() == 3 && cd.packs.size() == 3, "tamaños de las paletas");
  CHECK(cd.defaults.c1 == 0x2f6fd6 && cd.defaults.fin == 1, "atuendo por defecto");

  // atuendo: ida y vuelta por JSON y saneado de valores inválidos (como sanitizeLoadout de la web)
  Loadout l = cd.defaults; l.c1 = 0xc8323c; l.helmet = 3; l.shoulderL = 2; l.knee = 1; l.pack = 2; l.emblem = 7;
  const Loadout r = loadoutFromJson(cd, loadoutToJson(l));
  CHECK(r == l, "el atuendo sobrevive al JSON");
  const Loadout bad = loadoutFromJson(cd, nlohmann::json::parse("{\"c1\":\"rojo\",\"helmet\":99,\"chest\":-3,\"shoulder\":2,\"visor\":\"#ff5a5a\"}"));
  CHECK(bad.c1 == cd.defaults.c1 && bad.helmet == 0 && bad.chest == 0 && bad.shoulder == 2 && bad.shoulderL == 2 && bad.visor == 0xff5a5a && bad.ec == 0xff5a5a, "saneado del atuendo");
  Rng rng; bool varied = false; Loadout prev = randomLoadout(cd, rng);
  for (int i = 0; i < 20; ++i) { Loadout q = randomLoadout(cd, rng); if (!(q == prev)) varied = true; CHECK(q.helmet < 5 && q.chest < 4 && q.knee < 3 && q.pack < 3, "atuendo aleatorio en rango"); prev = q; }
  CHECK(varied, "los atuendos aleatorios varían");

  // accesorios
  const WeaponDef* rifle = wt.find("rifle");
  CHECK(rifle != nullptr, "arma rifle");
  const AttachCfg def = ad.defaultCfg("rifle");
  CHECK(def.opt[0] == "holo" && def.opt[1] == "none" && def.opt[3] == "std", "configuración de fábrica");
  WeaponDef w0 = ad.apply(*rifle, def);
  CHECK(w0.mag == rifle->mag && w0.dmg == rifle->dmg && w0.adsZoom == rifle->adsZoom && !w0.scope && !w0.supp, "fábrica = sin cambios");
  AttachCfg c = def; c.opt[3] = "ext"; c.opt[1] = "supp"; c.opt[0] = "scope4";
  WeaponDef w1 = ad.apply(*rifle, c);
  CHECK(w1.mag == (int)std::lround(rifle->mag * 1.4f), "cargador ampliado: %d", w1.mag);
  CHECK(std::fabs(w1.reload - rifle->reload * 1.12f) < 1e-4f && w1.supp && w1.noflash && w1.scope && w1.adsZoom == 4.0f, "silenciador + telescopio");
  CHECK(std::fabs(w1.dmg - rifle->dmg * 0.95f) < 1e-4f && std::fabs(w1.range - rifle->range * 0.88f) < 1e-3f && w1.adsK < 1.0f, "daño y alcance del silenciador, apuntado lento");
  AttachCfg bogus = def; bogus.opt[0] = "scope4"; bogus.opt[5] = "light";
  const AttachCfg okc = ad.sanitize("pistol", bogus);
  CHECK(okc.opt[0] == "iron" && okc.opt[5].empty(), "la pistola no admite telescopio ni culata");
  float b0[kStatCount], b1[kStatCount];
  statBars(w0, b0); statBars(ad.apply(*rifle, [&] { AttachCfg x = def; x.opt[1] = "brake"; return x; }()), b1);
  CHECK(b1[3] > b0[3], "el freno de boca mejora el control (%.1f > %.1f)", (double)b1[3], (double)b0[3]);

  // el juego: loadout y accesorios llegan a las armas del jugador y se guardan en los ajustes
  {
    const std::string f = "/tmp/arena_custom_test.txt";
    std::remove(f.c_str());
    Game g; g.setBots(2);
    g.initSettings(f, Settings{});
    CHECK(g.loadData("kepler", err), "loadData: %s", err.c_str());
    Loadout nl = g.loadout(); nl.c1 = 0x1fb5c4; nl.helmet = 4;
    g.setLoadout(nl);
    AttachCfg gc = g.armoryCfg("rifle"); gc.opt[3] = "ext";
    g.setArmoryCfg("rifle", gc);
    CHECK(g.playerWeapons().find("rifle")->mag == (int)std::lround(rifle->mag * 1.4f), "las armas del jugador usan los accesorios");
    CHECK(g.weapons().find("rifle")->mag == rifle->mag, "las de los bots, no");
    Game g2; g2.setBots(1);
    g2.initSettings(f, Settings{});
    CHECK(g2.loadData("kepler", err), "loadData 2");
    CHECK(g2.loadout() == nl, "el atuendo se recupera de los ajustes");
    CHECK(g2.armoryCfg("rifle").opt[3] == "ext" && g2.playerWeapons().find("rifle")->mag > rifle->mag, "los accesorios se recuperan de los ajustes");
    bool anyDiff = false;
    for (const Bot& b : g2.bots()) anyDiff = anyDiff || !(b.lo == g2.loadout());
    CHECK(anyDiff, "los bots tienen atuendo propio");
    std::remove(f.c_str());
  }
  std::printf(g_fail ? "%d fallos\n" : "OK: personalizacion y armero\n", g_fail);
  return g_fail ? 1 : 0;
}
