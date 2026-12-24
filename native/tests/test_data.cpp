// Pruebas de datos: carga todos los mapas de data/ y las armas, y comprueba el controlador sobre el suelo del mapa.
#include <cstdio>
#include <string>
#include <vector>

#include "assets.h"
#include "collision.h"
#include "controller.h"
#include "data.h"
#include "mapkit.h"
#include "gltf_loader.h"

using namespace av;

static int g_fail = 0;
#define CHECK(c, ...) do { if (!(c)) { ++g_fail; std::printf("FALLO %s:%d: %s -> ", __FILE__, __LINE__, #c); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

int main(int argc, char** argv) {
  assetSetBaseDir(argc > 1 ? argv[1] : ARENA_DATA_DIR);
  std::string err;

  WeaponTable w;
  CHECK(loadWeapons(w, err), "%s", err.c_str());
  CHECK(w.version == 1, "version=%d", w.version);
  CHECK(w.list.size() == 8, "armas=%zu", w.list.size());
  CHECK(w.find("rifle") && w.find("rifle")->mag == 36, "fusil");
  CHECK(w.startKeys.size() == 2, "START=%zu", w.startKeys.size());
  CHECK(!w.recoilPattern.empty(), "RC_PAT");

  std::vector<std::string> ids;
  CHECK(loadMapIds(ids, err), "%s", err.c_str());
  CHECK(!ids.empty(), "sin mapas en el manifiesto");
  for (const std::string& id : ids) {
    MapData m;
    GltfScene s;
    bool ok1 = loadMapData(id, m, err);
    CHECK(ok1, "%s", err.c_str());
    bool ok2 = m.nativeOnly || loadGlbAsset("maps/" + id + ".glb", s, err);
    CHECK(ok2, "%s", err.c_str());
    if (!ok1 || !ok2) continue;
    CHECK(mapKitApply(id, m, s, err), "%s: kit nativo: %s", id.c_str(), err.c_str());
    CHECK(m.spawns.size() >= 12, "%s: %zu apariciones (6 contra 6 necesita 12 o más)", id.c_str(), m.spawns.size());
    CHECK(!m.spawns.empty(), "%s: sin spawns", id.c_str());
    CHECK(!m.picks.empty(), "%s: sin picks", id.c_str());
    CHECK(!m.navNodes.empty(), "%s: sin navNodes", id.c_str());
    CHECK(m.sizeX > 0 && m.sizeZ > 0, "%s: tamaño", id.c_str());
    for (auto& p : m.picks) CHECK(w.find(p.weapon) != nullptr, "%s: arma desconocida %s", id.c_str(), p.weapon.c_str());
    CHECK(s.triangleCount() > 0, "%s: sin triángulos", id.c_str());
    CHECK(s.collisionTriangleCount() > 0, "%s: sin colisión", id.c_str());
    CollisionWorld cw;
    cw.build(s);
    // Todos los puntos de aparición deben acabar apoyados en suelo dentro de 3 s.
    int bad = 0;
    for (const Vec3& sp : m.spawns) {
      PlayerState ps;
      ControllerParams cp;
      ps.pos = {sp.x, sp.y + 0.05f, sp.z};
      for (int i = 0; i < 180; ++i) controllerStep(ps, cp, cw, 1.0f / 60.0f, 0, 0, false);
      if (!ps.grounded || ps.pos.y < sp.y - 1.0f || ps.pos.y > sp.y + 1.0f) ++bad;
    }
    CHECK(bad == 0, "%s: %d spawns no quedan en el suelo", id.c_str(), bad);
    // y con sitio alrededor (nada a menos de 0,9 m a la altura de la rodilla y del pecho)
    int tight = 0;
    for (const Vec3& sp : m.spawns)
      for (int k = 0; k < 8; ++k) {
        const float a = (float)k * 0.785398f;
        bool hit = false;
        for (float h : {0.5f, 1.4f}) hit = hit || cw.raycast({sp.x, sp.y + h, sp.z}, {std::cos(a), 0, std::sin(a)}, 0.9f) >= 0;
        if (hit) { ++tight; std::printf("  %s: aparición (%.1f,%.1f,%.1f) encajonada\n", id.c_str(), sp.x, sp.y, -sp.z); break; }
      }
    CHECK(tight == 0, "%s: %d apariciones sin sitio alrededor", id.c_str(), tight);
    std::printf("mapa %-8s spawns=%zu picks=%zu nav=%zu tris=%zu (colisión %zu) materiales=%zu\n", id.c_str(), m.spawns.size(), m.picks.size(), m.navNodes.size(),
                s.triangleCount(), s.collisionTriangleCount(), s.materials.size());
  }
  if (g_fail) { std::printf("%d fallos\n", g_fail); return 1; }
  std::printf("OK: todas las pruebas pasan\n");
  return 0;
}
