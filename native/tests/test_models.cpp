// Pruebas de modelos .glb (solo CPU): las 8 armas exportadas y el soldado con piel rígida, más una comprobación de la animación procedural.
#include <cmath>
#include <cstdio>
#include <string>

#include "assets.h"
#include "data.h"
#include "model.h"
#include "soldier_rig.h"

using namespace av;

static int g_fail = 0;
#define CHECK(c, ...) do { if (!(c)) { ++g_fail; std::printf("FALLO %s:%d: %s -> ", __FILE__, __LINE__, #c); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

int main(int argc, char** argv) {
  assetSetBaseDir(argc > 1 ? argv[1] : ARENA_DATA_DIR);
  std::string err;
  WeaponTable wt;
  CHECK(loadWeapons(wt, err), "%s", err.c_str());
  size_t tris = 0;
  for (const WeaponDef& d : wt.list) {
    WeaponModel w;
    CHECK(loadWeaponModel(d.key, w, err), "%s", err.c_str());
    CHECK(w.v.size() > 100 && w.idx.size() % 3 == 0 && w.idx.size() > 300, "%s: malla vacía", d.key.c_str());
    CHECK(w.muzzle.z > 0.25f, "%s: cañón en z=%.2f", d.key.c_str(), w.muzzle.z);
    CHECK(w.teamSlot >= 0, "%s: sin material del equipo", d.key.c_str());
    for (uint32_t i : w.idx) if (i >= w.v.size()) { CHECK(false, "%s: índice fuera de rango", d.key.c_str()); break; }
    tris += w.idx.size() / 3;
  }
  std::printf("armas: %zu modelos, %zu triángulos\n", wt.list.size(), tris);

  SoldierModel s;
  CHECK(loadSoldierModel(s, err), "%s", err.c_str());
  CHECK(s.jointCount == 16, "huesos: %d", s.jointCount);
  CHECK(s.jointIndex("hand_R") >= 0 && s.jointIndex("head") >= 0, "faltan huesos con nombre");
  for (const char* n : {"base", "helmet0", "helmet4", "chest3", "shoulderL3", "shoulderR2", "knee2", "pack2"}) CHECK(s.find(n, 0) && s.find(n, 1), "falta la pieza %s", n);
  for (uint32_t i : s.idx) if (i >= s.v.size()) { CHECK(false, "soldado: índice fuera de rango"); break; }
  for (const ModelVert& v : s.v) if (v.joint >= 16 || v.slot > 7) { CHECK(false, "soldado: hueso/ranura fuera de rango"); break; }
  const SoldierModel::Piece* b0 = s.find("base", 0);
  const SoldierModel::Piece* b1 = s.find("base", 1);
  uint32_t n0 = 0, n1 = 0;
  for (auto& r : b0->r) n0 += r.count;
  for (auto& r : b1->r) n1 += r.count;
  CHECK(n0 < n1, "el LOD 0 debe tener menos triángulos (%u vs %u)", n0, n1);

  // animación: sin NaN, el soldado caminando mueve las piernas y al morir cae (la cabeza baja)
  WeaponModel rifle;
  CHECK(loadWeaponModel("rifle", rifle, err), "%s", err.c_str());
  SoldierRig rg;
  SoldierOut o;
  SoldierPose p;
  p.speed = 5; p.vx = 0; p.vz = -5;
  for (int i = 0; i < 120; ++i) animateSoldier(rg, s, &rifle, "rifle", 1.0f / 60.0f, {0, 0, -i * 0.08f}, 0, p, o);
  bool finite = true;
  for (auto& m : o.bones) for (float f : m.m) if (!std::isfinite(f)) finite = false;
  CHECK(finite, "matrices no finitas");
  const int hi = s.jointIndex("head");
  const float headY0 = o.bones[hi].m[13] + s.joint[hi].world.y;
  CHECK(headY0 > 1.3f && headY0 < 1.9f, "altura de la cabeza al andar: %.2f", headY0);
  p.dead = true; p.speed = 0;
  for (int i = 0; i < 120; ++i) animateSoldier(rg, s, &rifle, "rifle", 1.0f / 60.0f, {0, 0, 0}, 0, p, o);
  Vec3 hp = {o.bones[hi].m[12] + o.bones[hi].m[0] * s.joint[hi].world.x + o.bones[hi].m[4] * s.joint[hi].world.y + o.bones[hi].m[8] * s.joint[hi].world.z, 0, 0};
  const float headY1 = o.bones[hi].m[13] + o.bones[hi].m[1] * s.joint[hi].world.x + o.bones[hi].m[5] * s.joint[hi].world.y + o.bones[hi].m[9] * s.joint[hi].world.z;
  (void)hp;
  CHECK(headY1 < 0.6f, "el soldado muerto debe estar tumbado (cabeza a %.2f)", headY1);

  if (g_fail) { std::printf("%d fallos\n", g_fail); return 1; }
  std::printf("modelos OK\n");
  return 0;
}
