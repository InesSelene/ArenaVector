// Pruebas de modelos .glb (solo CPU): las 8 armas exportadas y el soldado con piel rígida, más una comprobación de la animación procedural.
#include <cmath>
#include <cstdio>
#include <algorithm>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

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
    // versión ligera (tercera persona): mismos puntos de agarre y pocos triángulos
    WeaponModel lod;
    CHECK(loadGlbModel("weapons/lod/" + d.key + ".glb", d.key, lod, err), "%s", err.c_str());
    CHECK(lod.idx.size() / 3 <= 1200 && lod.idx.size() / 3 < w.idx.size() / 3, "%s: LOD con %zu triángulos", d.key.c_str(), lod.idx.size() / 3);
    CHECK(length(lod.grip - w.grip) < 1e-3f && length(lod.fore - w.fore) < 1e-3f && length(lod.muzzle - w.muzzle) < 1e-3f, "%s: el LOD no coincide con el arma", d.key.c_str());
    CHECK(lod.hasMag == w.hasMag && lod.teamSlot >= 0, "%s: piezas del LOD", d.key.c_str());
  }
  std::printf("armas: %zu modelos, %zu triángulos\n", wt.list.size(), tris);

  // accesorios: cada opción suelta y cada pareja reproduce el número de triángulos del arma real de la web, y TODAS las combinaciones componen un modelo válido
  WeaponAtt att;
  CHECK(loadWeaponAtt(att, err), "%s", err.c_str());
  size_t combos = 0, singles = 0;
  for (const WeaponDef& d : wt.list) {
    WeaponModel base;
    if (!loadWeaponModel(d.key, base, err)) continue;
    const auto wi = att.weapons.find(d.key);
    CHECK(wi != att.weapons.end(), "%s: sin datos de accesorios", d.key.c_str());
    if (wi == att.weapons.end()) continue;
    const WeaponAtt::Weapon& w = wi->second;
    CHECK((int)(base.idx.size() / 3) == w.factoryTris, "%s: triángulos de fábrica %zu != %d", d.key.c_str(), base.idx.size() / 3, w.factoryTris);
    // lista de opciones por ranura (la de fábrica primero)
    std::vector<std::string> opts[WeaponAtt::kSlots];
    for (int s = 0; s < WeaponAtt::kSlots; ++s) { opts[s].push_back(w.defaults[s]); for (const auto& kv : w.slot[s]) if (kv.first != w.defaults[s]) opts[s].push_back(kv.first); }
    auto build = [&](const std::string* ids, WeaponModel& m) {
      std::string e;
      const bool ok = composeWeapon(att, base, ids, m, e);
      CHECK(ok, "%s: %s", d.key.c_str(), e.c_str());
      if (!ok) return false;
      CHECK(m.v.size() >= base.v.size() && m.idx.size() % 3 == 0 && !m.idx.empty(), "%s: compuesto vacío", d.key.c_str());
      for (uint32_t i : m.idx) if (i >= m.v.size()) { CHECK(false, "%s: índice fuera de rango", d.key.c_str()); return false; }
      for (const ModelVert& q : m.v) if (q.slot >= m.palN || q.joint > 3) { CHECK(false, "%s: ranura/hueso fuera de rango", d.key.c_str()); return false; }
      return true;
    };
    for (int s = 0; s < WeaponAtt::kSlots; ++s) for (size_t o = 1; o < opts[s].size(); ++o) {
      std::string ids[WeaponAtt::kSlots]; for (int k = 0; k < WeaponAtt::kSlots; ++k) ids[k] = w.defaults[k];
      ids[s] = opts[s][o];
      WeaponModel m;
      if (!build(ids, m)) continue;
      ++singles;
      CHECK((int)(m.idx.size() / 3) == w.slot[s].at(opts[s][o]).tris, "%s %s=%s: %zu triángulos, el generador da %d", d.key.c_str(), "ranura", opts[s][o].c_str(), m.idx.size() / 3, w.slot[s].at(opts[s][o]).tris);
    }
    for (const auto& p : w.pairs) {
      std::string ids[WeaponAtt::kSlots]; for (int k = 0; k < WeaponAtt::kSlots; ++k) ids[k] = w.defaults[k];
      ids[p.sa] = p.ia; ids[p.sb] = p.ib;
      WeaponModel m;
      if (build(ids, m)) CHECK((int)(m.idx.size() / 3) == p.o.tris, "%s pareja %s+%s: %zu triángulos, el generador da %d", d.key.c_str(), p.ia.c_str(), p.ib.c_str(), m.idx.size() / 3, p.o.tris);
    }
    // todas las combinaciones (producto cartesiano de las ranuras)
    size_t n[WeaponAtt::kSlots], tot = 1;
    for (int s = 0; s < WeaponAtt::kSlots; ++s) { n[s] = opts[s].size(); tot *= n[s]; }
    for (size_t c = 0; c < tot; ++c) {
      std::string ids[WeaponAtt::kSlots]; size_t r = c;
      for (int s = 0; s < WeaponAtt::kSlots; ++s) { ids[s] = opts[s][r % n[s]]; r /= n[s]; }
      WeaponModel m;
      if (!build(ids, m)) break;
      ++combos;
    }
  }
  CHECK(combos > 3000 && singles > 60, "pocas combinaciones: %zu / %zu", combos, singles);
  std::printf("accesorios: %zu opciones sueltas y %zu combinaciones componen un modelo válido\n", singles, combos);

  SoldierModel s;
  CHECK(loadSoldierModel(s, err), "%s", err.c_str());
  CHECK(s.jointCount == 16, "huesos: %d", s.jointCount);
  CHECK(s.jointIndex("hand_R") >= 0 && s.jointIndex("head") >= 0, "faltan huesos con nombre");
  for (const char* n : {"base", "helmet0", "helmet4", "chest3", "shoulderL3", "shoulderR2", "knee2", "pack2"}) CHECK(s.find(n, 0) && s.find(n, 1), "falta la pieza %s", n);
  for (uint32_t i : s.idx) if (i >= s.v.size()) { CHECK(false, "soldado: índice fuera de rango"); break; }
  // emblema: cada pieza de pecho trae su plano (material E = paleta 6) con UV en p0/p1 que cubren toda la celda del atlas; atlas de 10 emblemas
  for (int c = 0; c < 4; ++c) {
    const SoldierModel::Piece* pc = s.find("chest" + std::to_string(c), 0);
    bool uvOk = false;
    if (pc) for (const SoldierModel::Range& r : pc->r) if (r.slot == 6) {
      int umax = 0, vmax = 0;
      for (uint32_t i = r.first; i < r.first + r.count; ++i) { umax = std::max<int>(umax, s.v[s.idx[i]].p0); vmax = std::max<int>(vmax, s.v[s.idx[i]].p1); }
      uvOk = r.count == 6 && umax == 255 && vmax == 255;
    }
    CHECK(uvOk, "chest%d: el plano del emblema no tiene UV", c);
  }
  {
    std::string txt;
    CHECK(assetReadText("ui/emblems.json", txt), "falta ui/emblems.json");
    const auto ej = nlohmann::json::parse(txt, nullptr, false);
    CHECK(!ej.is_discarded() && ej.contains("emblems") && ej["emblems"].size() == 10 && ej.value("cols", 0) == 5 && ej.value("rows", 0) == 2, "emblems.json: 10 emblemas en 5x2");
    std::vector<uint8_t> png;
    CHECK(assetRead("ui/emblems.png", png) && png.size() > 1000, "falta ui/emblems.png");
    std::string itxt;
    CHECK(assetReadText("ui/icons.json", itxt), "falta ui/icons.json");
    const auto ij = nlohmann::json::parse(itxt, nullptr, false);
    for (int e = 0; e < 10; ++e) CHECK(!ij.is_discarded() && ij["icons"].contains("emb_" + std::to_string(e)), "icons.json sin emb_%d", e);
  }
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
  auto headY = [&](const SoldierOut& q) { const Mat4& m = q.bones[hi]; const Vec3& w = s.joint[hi].world; return m.m[13] + m.m[1] * w.x + m.m[5] * w.y + m.m[9] * w.z; };
  {  // agachado: la cabeza baja
    SoldierRig r2; SoldierPose q;
    for (int i = 0; i < 90; ++i) animateSoldier(r2, s, &rifle, "rifle", 1.0f / 60.0f, {0, 0, 0}, 0, q, o);
    const float stand = headY(o);
    q.crouch = true;
    for (int i = 0; i < 90; ++i) animateSoldier(r2, s, &rifle, "rifle", 1.0f / 60.0f, {0, 0, 0}, 0, q, o);
    CHECK(headY(o) < stand - 0.2f, "agachado: la cabeza debe bajar (%.2f -> %.2f)", stand, headY(o));
  }
  {  // sin sitio para caer: de rodillas, el tronco sigue derecho
    SoldierRig r3; SoldierPose q; q.dead = true; q.fallDir = 0;
    for (int i = 0; i < 120; ++i) animateSoldier(r3, s, &rifle, "rifle", 1.0f / 60.0f, {0, 0, 0}, 0, q, o);
    const float hk = headY(o);
    CHECK(hk > 0.7f && hk < 1.6f, "de rodillas: cabeza baja pero sin tumbarse (%.2f)", hk);
  }

  if (g_fail) { std::printf("%d fallos\n", g_fail); return 1; }
  std::printf("modelos OK\n");
  return 0;
}
