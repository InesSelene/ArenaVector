// Pruebas de armas: lógica de WeaponState (cadencia, ráfaga, recarga, calor, carga, perdigones), raycast acelerado contra el mapa
// y un recorrido completo del juego sin GL (disparar a un muñeco y matarlo, recoger un arma).
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "assets.h"
#include "collision.h"
#include "data.h"
#include "game.h"
#include "gltf_loader.h"
#include "weapon.h"

using namespace av;

static int g_fail = 0;
#define CHECK(c, ...) do { if (!(c)) { ++g_fail; std::printf("FALLO %s:%d: %s -> ", __FILE__, __LINE__, #c); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static const float kDt = 1.0f / 60.0f;

/// Arma `key` con cargador completo en la ranura 0.
static void setup(WeaponState& w, const WeaponTable& t, const char* key) {
  w.init(t);
  const WeaponDef* d = t.find(key);
  w.equip(0, d, d->mag, d->reserve);
  WeaponInput idle;
  WeaponEvents ev;
  for (int i = 0; i < 40; ++i) w.step(kDt, idle, ev);  // pasa el tiempo de sacar el arma
}

/// Mantiene el gatillo `steps` pasos y cuenta los disparos.
static int holdFire(WeaponState& w, int steps, bool ads = false) {
  WeaponInput in;
  in.fire = true; in.ads = ads;
  WeaponEvents ev;
  int shots = 0;
  for (int i = 0; i < steps; ++i) { w.step(kDt, in, ev); shots += ev.shots; }
  return shots;
}

static void idle(WeaponState& w, int steps) {
  WeaponInput in;
  WeaponEvents ev;
  for (int i = 0; i < steps; ++i) w.step(kDt, in, ev);
}

int main(int argc, char** argv) {
  assetSetBaseDir(argc > 1 ? argv[1] : ARENA_DATA_DIR);
  std::string err;
  WeaponTable t;
  CHECK(loadWeapons(t, err), "%s", err.c_str());

  // --- campos nuevos de weapons.json ---
  CHECK(t.find("carbine") && t.find("carbine")->burst == 3 && t.find("carbine")->type == "burst", "carabina: ráfaga");
  CHECK(t.find("rail") && t.find("rail")->charge > 0.4f && t.find("rail")->scope, "riel: carga y mira");
  CHECK(t.find("arc") && t.find("arc")->hasHeat && t.find("arc")->heatOver == 1.0f, "arco: calor");
  CHECK(t.find("launcher") && t.find("launcher")->hasProjectile && t.find("launcher")->projRadius > 4, "lanzador: proyectil");
  CHECK(t.find("shotgun") && t.find("shotgun")->pellets == 8, "escopeta: perdigones");

  // --- cadencia: el fusil (rate 0.1) dispara ~10 balas por segundo ---
  {
    WeaponState w;
    setup(w, t, "rifle");
    int n = holdFire(w, 60);
    CHECK(n >= 9 && n <= 11, "fusil: %d disparos en 1 s (esperado ~10)", n);
    CHECK(w.cur().ammo == 36 - n, "munición %d", w.cur().ammo);
  }
  // el subfusil (0.062 s) ~16 por segundo
  {
    WeaponState w;
    setup(w, t, "smg");
    int n = holdFire(w, 60);
    CHECK(n >= 15 && n <= 17, "subfusil: %d disparos en 1 s (esperado ~16)", n);
  }
  // semiautomática: mantener el gatillo = un solo disparo; soltar y volver a pulsar = otro tras la cadencia
  {
    WeaponState w;
    setup(w, t, "pistol");
    CHECK(holdFire(w, 60) == 1, "pistola: mantener no repite");
    idle(w, 30);
    CHECK(holdFire(w, 2) == 1, "pistola: nueva pulsación dispara");
  }
  // --- ráfaga: la carabina dispara 3 balas por pulsación y consume 3 ---
  {
    WeaponState w;
    setup(w, t, "carbine");
    int n = holdFire(w, 90);
    CHECK(n == 3, "carabina: %d disparos por ráfaga (esperado 3)", n);
    CHECK(w.cur().ammo == 27, "carabina: munición %d", w.cur().ammo);
  }
  // --- recarga: rellena el cargador desde la reserva ---
  {
    WeaponState w;
    setup(w, t, "rifle");
    holdFire(w, 30);  // ~5 disparos
    const int used = 36 - w.cur().ammo;
    CHECK(used >= 4 && used <= 6, "usadas %d", used);
    const int reserveBefore = w.cur().reserve;
    WeaponInput in;
    in.reload = true;
    WeaponEvents ev;
    w.step(kDt, in, ev);
    CHECK(ev.reloadStarted && w.reloading(), "recarga no empieza");
    in.reload = false;
    int steps = 0;
    bool done = false;
    while (steps++ < 400 && !done) { w.step(kDt, in, ev); done = done || ev.reloadDone; }
    CHECK(done, "recarga no termina");
    CHECK(w.cur().ammo == 36 && w.cur().reserve == reserveBefore - used, "tras recargar: %d / %d (reserva antes %d, usadas %d)", w.cur().ammo, w.cur().reserve, reserveBefore, used);
    CHECK(steps > 1.5f * 60 * 0.9f && steps < 2.0f * 60, "duración de recarga %d pasos", steps);
  }
  // recarga automática al vaciar el cargador; con reserva corta solo toma lo que hay
  {
    WeaponState w;
    setup(w, t, "pistol");
    w.equip(0, t.find("pistol"), 1, 4);
    idle(w, 30);
    holdFire(w, 1);
    CHECK(w.cur().ammo == 0, "pistola vacía");
    idle(w, 120);
    CHECK(w.cur().ammo == 4 && w.cur().reserve == 0, "recarga corta: %d / %d", w.cur().ammo, w.cur().reserve);
  }
  // --- calor del arco: se sobrecalienta, deja de disparar y se recupera ---
  {
    WeaponState w;
    setup(w, t, "arc");
    int shots = 0, atOver = -1;
    WeaponInput in;
    in.fire = true;
    WeaponEvents ev;
    for (int i = 0; i < 600 && atOver < 0; ++i) { w.step(kDt, in, ev); shots += ev.shots; if (ev.overheated) atOver = shots; }
    CHECK(atOver > 0 && w.overheated(), "el arco no se sobrecalienta");
    CHECK(atOver > 50 && atOver < 70, "disparos hasta sobrecalentar %d (esperado ~59)", atOver);
    for (int i = 0; i < 30; ++i) { w.step(kDt, in, ev); shots += ev.shots; }
    CHECK(shots == atOver, "dispara sobrecalentado (%d tras %d)", shots, atOver);
    CHECK(w.cur().ammo == 0, "el arco no gasta munición");
    in.fire = false;
    idle(w, 60 * 3);
    CHECK(!w.overheated() && w.cur().heat < 0.2f, "el arco no se enfría (%.2f)", w.cur().heat);
    CHECK(holdFire(w, 20) > 0, "el arco no vuelve a disparar");
  }
  // --- riel: carga 0.5 s y dispara una vez; para repetir hay que soltar ---
  {
    WeaponState w;
    setup(w, t, "rail");
    WeaponInput in;
    in.fire = true;
    WeaponEvents ev;
    int shots = 0, first = -1;
    for (int i = 0; i < 120; ++i) { w.step(kDt, in, ev); if (ev.shots && first < 0) first = i; shots += ev.shots; }
    CHECK(shots == 1, "riel: %d disparos mantenido", shots);
    CHECK(first >= 28 && first <= 32, "riel: dispara en el paso %d (esperado ~30)", first);
    CHECK(w.cur().ammo == 2, "riel: munición %d", w.cur().ammo);
  }
  // --- escopeta: 8 perdigones por disparo ---
  {
    WeaponState w;
    setup(w, t, "shotgun");
    holdFire(w, 1);
    CHECK(w.cur().ammo == 5, "escopeta: un disparo gasta un cartucho (%d)", w.cur().ammo);
    const WeaponDef* d = t.find("shotgun");
    CHECK(d->pellets == 8, "perdigones");
    int dirs = 0;
    Vec3 base{0, 0, -1};
    for (int i = 0; i < d->pellets; ++i) {
      Vec3 j = w.jitter(base, w.spread(0, true));
      CHECK(std::fabs(length(j) - 1.0f) < 1e-3f, "dirección normalizada");
      ++dirs;
    }
    CHECK(dirs == 8, "dirs %d", dirs);
  }
  // --- cambio de arma y ADS ---
  {
    WeaponState w;
    setup(w, t, "rifle");
    CHECK(w.cur().def->key == "rifle" && w.other().def->key == "pistol", "ranuras iniciales");
    WeaponInput in;
    in.swap = true;
    WeaponEvents ev;
    w.step(kDt, in, ev);
    CHECK(w.cur().def->key == "pistol" && ev.swapped, "cambio de arma");
    in.swap = false;
    idle(w, 30);
    in.ads = true;
    for (int i = 0; i < 40; ++i) w.step(kDt, in, ev);
    CHECK(w.ads() > 0.99f, "ads=%.2f", w.ads());
    CHECK(w.spread(0, true) < t.find("pistol")->spread, "ADS reduce la dispersión");
  }
  // --- retroceso: sube con los disparos y se recupera ---
  {
    WeaponState w;
    setup(w, t, "rifle");
    holdFire(w, 20);
    CHECK(w.viewPitch() > 0.01f, "retroceso vertical %.4f", w.viewPitch());
    idle(w, 120);
    CHECK(w.viewPitch() < 0.002f, "no se recupera %.4f", w.viewPitch());
  }
  // --- municipión: tope 1.5 x reserva ---
  {
    WeaponState w;
    setup(w, t, "rifle");
    CHECK(w.addAmmo(t.find("rifle"), 1000) && w.cur().reserve == WeaponState::ammoCap(*t.find("rifle")), "tope de reserva %d", w.cur().reserve);
    CHECK(!w.addAmmo(t.find("rifle"), 10), "ya lleno");
    CHECK(!w.addAmmo(t.find("arc"), 10), "arma ajena");
  }

  // --- raycast con rejilla contra el mapa Kepler ---
  GltfScene scene;
  CHECK(loadGlbAsset("maps/kepler.glb", scene, err), "%s", err.c_str());
  CollisionWorld cw;
  cw.build(scene);
  {
    MapData m;
    CHECK(loadMapData("kepler", m, err), "%s", err.c_str());
    const Vec3 sp = m.spawns[0];
    const Vec3 eye{sp.x, sp.y + 1.62f, sp.z};
    // hacia el suelo: impacta a la altura del ojo y la normal apunta hacia arriba
    float d;
    Vec3 n;
    CHECK(cw.raycast(eye, {0, -1, 0}, 50, d, n), "el rayo al suelo no impacta");
    CHECK(std::fabs(d - 1.62f) < 0.15f && n.y > 0.9f, "suelo a %.2f normal.y=%.2f", d, n.y);
    // horizontal desde un spawn hacia el centro: choca con un muro antes de salir del mapa
    int hits = 0, agree = 0, total = 0;
    uint32_t s = 12345;
    auto rnd = [&]() { s = s * 1664525u + 1013904223u; return (float)(s >> 8) / 16777216.0f; };
    for (int i = 0; i < 400; ++i) {
      const Vec3 o{(rnd() - 0.5f) * 90, 0.5f + rnd() * 6, (rnd() - 0.5f) * 60};
      Vec3 dir = normalize(Vec3{rnd() - 0.5f, (rnd() - 0.5f) * 0.6f, rnd() - 0.5f});
      const float a = cw.raycast(o, dir, 300.0f), b = cw.raycastBrute(o, dir, 300.0f);
      ++total;
      if ((a < 0) == (b < 0) && (a < 0 || std::fabs(a - b) < 1e-3f)) ++agree;
      if (a >= 0) ++hits;
    }
    CHECK(agree == total, "DDA y fuerza bruta difieren: %d de %d coinciden", agree, total);
    CHECK(hits > 100, "pocos impactos (%d): ¿la prueba es útil?", hits);
    // un muro conocido: desde un punto de aparición, algún rayo horizontal acaba chocando con el perímetro del mapa
    bool wall = false;
    for (int a = 0; a < 360 && !wall; a += 10) {
      const Vec3 dir{std::cos(a * kDeg), 0, std::sin(a * kDeg)};
      const float dd = cw.raycast(eye, dir, 400.0f);
      if (dd > 1.0f && dd < m.sizeX) wall = true;
    }
    CHECK(wall, "ningún rayo horizontal desde el spawn encuentra un muro");
    std::printf("raycast: %d/%d rayos aleatorios con impacto, DDA == fuerza bruta\n", hits, total);
  }

  // --- juego completo sin GL: disparar a un muñeco, matarlo; recoger un arma ---
  {
    Game g;
    g.setBots(0);
    g.setDummies(true);
    CHECK(g.loadData("kepler", err), "%s", err.c_str());
    CHECK(!g.dummies().empty(), "sin muñecos");
    // busca un muñeco y una posición a 8 m con línea de tiro directa
    int di = -1;
    Vec3 stand;
    for (size_t k = 0; k < g.dummies().size() && di < 0; ++k) {
      for (int a = 0; a < 360 && di < 0; a += 30) {
        const Dummy& m = g.dummies()[k];
        const Vec3 p{m.pos.x + 8.0f * std::cos(a * kDeg), m.pos.y, m.pos.z + 8.0f * std::sin(a * kDeg)};
        const Vec3 e{p.x, p.y + 1.62f, p.z};
        const Vec3 d = normalize(m.bodyCenter() - e);
        const RayResult r = g.castRay(e, d, 30, Game::kPlayerId);
        // y que haya suelo bajo los pies
        float fd;
        Vec3 fn;
        if (r.kind == RayResult::Dummy && g.world().raycast({p.x, p.y + 0.5f, p.z}, {0, -1, 0}, 1.5f, fd, fn)) { di = (int)k; stand = p; }
      }
    }
    CHECK(di >= 0, "ningún muñeco con línea de tiro en Kepler");
    if (di >= 0) {
      Dummy& dm = g.dummiesMut()[(size_t)di];
      g.placeAt({stand.x, stand.y + 0.05f, -stand.z}, 0, 0);
      InputState in;
      for (int i = 0; i < 60; ++i) g.update(kDt, in);
      const Vec3 dir = normalize(dm.bodyCenter() - g.eye());
      const float yaw = std::atan2(-dir.x, -dir.z), pitch = std::asin(dir.y);
      g.placeAt({g.player().pos.x, g.player().pos.y, -g.player().pos.z}, yaw / kDeg, pitch / kDeg);
      CHECK(g.castRay(g.eye(), g.aimDir(), 100, Game::kPlayerId).kind == RayResult::Dummy, "la mira no da al muñeco");
      in.ads = true;
      for (int i = 0; i < 30; ++i) g.update(kDt, in);  // apuntar: menos dispersión
      in.fire = true;
      int guard = 0;
      while (g.kills() == 0 && guard++ < 600) { in.firePress = guard == 1; g.update(kDt, in); }
      in.fire = false;
      CHECK(g.kills() == 1, "el muñeco no muere (hp=%.1f, disparos=%d)", dm.hp, g.weaponState().totalShots());
      CHECK(g.weaponState().totalShots() >= 6, "pocos disparos para matar (%d)", g.weaponState().totalShots());
      std::printf("muñeco abatido con %d disparos de fusil\n", g.weaponState().totalShots());
    }
    // recoger un arma: junto a una arma del suelo distinta a las equipadas
    const PickSpot* ps = nullptr;
    for (const PickSpot& s : g.picks()) if (s.def->key != g.weaponState().cur().def->key && (!g.weaponState().other().def || s.def->key != g.weaponState().other().def->key)) { ps = &s; break; }
    CHECK(ps != nullptr, "sin armas distintas en el suelo");
    if (ps) {
      const WeaponDef* want = ps->def;
      g.placeAt({ps->pos.x, ps->pos.y + 0.1f, -ps->pos.z}, 0, 0);  // placeAt recibe coordenadas de Babylon (z invertida)
      InputState in2;
      g.update(kDt, in2);
      in2.pickupPress = true;
      g.update(kDt, in2);
      CHECK(g.weaponState().cur().def && g.weaponState().cur().def->key == want->key, "no recogió %s", want->key.c_str());
      CHECK(g.weaponState().cur().ammo == want->mag, "munición del arma recogida %d", g.weaponState().cur().ammo);
      bool off = false;
      for (const PickSpot& s : g.picks()) if (s.def == want && !s.on && !s.drop) off = true;
      CHECK(off, "el arma del suelo sigue ahí");
    }
  }

  if (g_fail) { std::printf("%d fallos\n", g_fail); return 1; }
  std::printf("OK: pruebas de armas pasan\n");
  return 0;
}
