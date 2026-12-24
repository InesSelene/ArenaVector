#include "mapkit.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>

#include <nlohmann/json.hpp>

#include "assets.h"

namespace av {
using nlohmann::json;

namespace {

constexpr float kPi = 3.14159265358979f;

Vec3 hexColor(const json& j, Vec3 def) {
  if (j.is_array() && j.size() >= 3) return {j[0].get<float>(), j[1].get<float>(), j[2].get<float>()};
  if (j.is_string()) {
    std::string s = j.get<std::string>();
    if (!s.empty() && s[0] == '#') s.erase(0, 1);
    if (s.size() == 6) {
      const unsigned v = (unsigned)std::strtoul(s.c_str(), nullptr, 16);
      return {((v >> 16) & 255) / 255.0f, ((v >> 8) & 255) / 255.0f, (v & 255) / 255.0f};
    }
  }
  return def;
}

bool readKit(const std::string& id, json& j, std::string& err) {
  std::string txt;
  if (!assetReadText("native/maps/" + id + ".json", txt)) return false;
  j = json::parse(txt, nullptr, false);
  if (j.is_discarded()) { err = "JSON inválido: native/maps/" + id + ".json"; return false; }
  return true;
}

/// Constructor de geometría: una primitiva por (material, colisión, oculta) en mundo nativo.
struct Builder {
  GltfScene& scene;
  MapData& map;
  std::map<std::string, int> matIndex;
  std::map<long, size_t> primIndex;  // clave = material*4 + col*2 + hidden
  std::string err;

  Builder(GltfScene& s, MapData& m) : scene(s), map(m) {
    for (int i = 0; i < (int)scene.materials.size(); ++i) matIndex[scene.materials[(size_t)i].name] = i;
  }

  int material(const std::string& name) {
    auto it = matIndex.find(name);
    if (it != matIndex.end()) return it->second;
    auto mm = map.mats.find(name);
    if (mm == map.mats.end()) { err = "material desconocido: " + name; return -1; }
    GltfMaterial g;
    g.name = name;
    g.base[0] = mm->second.base.x; g.base[1] = mm->second.base.y; g.base[2] = mm->second.base.z;
    g.emissive[0] = mm->second.emit.x; g.emissive[1] = mm->second.emit.y; g.emissive[2] = mm->second.emit.z;
    g.alpha = mm->second.alpha; g.blend = mm->second.alpha < 0.999f;
    scene.materials.push_back(g);
    const int i = (int)scene.materials.size() - 1;
    matIndex[name] = i;
    return i;
  }

  GltfPrim& prim(int mat, bool col, bool hidden) {
    const long key = (long)mat * 4 + (col ? 2 : 0) + (hidden ? 1 : 0);
    auto it = primIndex.find(key);
    if (it != primIndex.end()) return scene.prims[it->second];
    GltfPrim p;
    p.material = mat; p.collision = col; p.hidden = hidden;
    scene.prims.push_back(std::move(p));
    primIndex[key] = scene.prims.size() - 1;
    return scene.prims.back();
  }

  /// Cuadrilátero a,b,c,d (en orden alrededor) con la cara hacia fuera respecto a `ref` (centro del sólido convexo).
  static void quad(GltfPrim& p, Vec3 a, Vec3 b, Vec3 c, Vec3 d, const Vec3& ref) {
    Vec3 n = normalize(cross(b - a, d - a));
    const Vec3 mid = (a + b + c + d) * 0.25f;
    if (dot(n, mid - ref) < 0) { std::swap(b, d); n = n * -1.0f; }
    const float lu = length(b - a) / 4.0f, lv = length(d - a) / 4.0f;
    const uint32_t base = (uint32_t)(p.pos.size() / 3);
    const Vec3 v[4] = {a, b, c, d};
    const float uv[8] = {0, 0, lu, 0, lu, lv, 0, lv};
    for (int k = 0; k < 4; ++k) {
      p.pos.insert(p.pos.end(), {v[k].x, v[k].y, v[k].z});
      p.nrm.insert(p.nrm.end(), {n.x, n.y, n.z});
      p.uv.insert(p.uv.end(), {uv[k * 2], uv[k * 2 + 1]});
    }
    p.idx.insert(p.idx.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
  }
  static void tri(GltfPrim& p, Vec3 a, Vec3 b, Vec3 c, const Vec3& ref) {
    Vec3 n = normalize(cross(b - a, c - a));
    if (dot(n, (a + b + c) * (1.0f / 3.0f) - ref) < 0) { std::swap(b, c); n = n * -1.0f; }
    const uint32_t base = (uint32_t)(p.pos.size() / 3);
    const Vec3 v[3] = {a, b, c};
    const float lu = length(b - a) / 4.0f, lv = length(c - a) / 4.0f;
    const float uv[6] = {0, 0, lu, 0, 0, lv};
    for (int k = 0; k < 3; ++k) {
      p.pos.insert(p.pos.end(), {v[k].x, v[k].y, v[k].z});
      p.nrm.insert(p.nrm.end(), {n.x, n.y, n.z});
      p.uv.insert(p.uv.end(), {uv[k * 2], uv[k * 2 + 1]});
    }
    p.idx.insert(p.idx.end(), {base, base + 1, base + 2});
  }

  /// Caja de 8 esquinas dadas (mundo nativo): 0-3 abajo, 4-7 arriba, en el mismo orden.
  static void hexa(GltfPrim& p, const Vec3 c[8]) {
    Vec3 ref{0, 0, 0};
    for (int i = 0; i < 8; ++i) ref = ref + c[i];
    ref = ref * 0.125f;
    quad(p, c[0], c[1], c[2], c[3], ref);  // abajo
    quad(p, c[4], c[5], c[6], c[7], ref);  // arriba
    for (int i = 0; i < 4; ++i) { const int j = (i + 1) % 4; quad(p, c[i], c[j], c[j + 4], c[i + 4], ref); }
  }

  /// Punto de Babylon (x, y, z) -> mundo nativo.
  static Vec3 W(float x, float y, float z) { return babylonToWorld(x, y, z); }

  void box(GltfPrim& p, float x, float y, float z, float w, float h, float d, float ryDeg) {
    const float a = ryDeg * kPi / 180.0f, cs = std::cos(a), sn = std::sin(a);
    Vec3 c[8];
    const float lx[4] = {-w / 2, w / 2, w / 2, -w / 2}, lz[4] = {-d / 2, -d / 2, d / 2, d / 2};
    for (int i = 0; i < 4; ++i) {
      const float bx = x + lx[i] * cs + lz[i] * sn, bz = z - lx[i] * sn + lz[i] * cs;  // RotationY de Babylon
      c[i] = W(bx, y, bz); c[i + 4] = W(bx, y + h, bz);
    }
    hexa(p, c);
  }

  /// Losa a lo largo del segmento (x0,z0)-(x1,z1), de y0 a y1 en los extremos, con grosor vertical `t` y ancho `wd`.
  void slab(GltfPrim& p, float x0, float z0, float x1, float z1, float y0, float y1, float wd, float t) {
    const float dx = x1 - x0, dz = z1 - z0, l = std::max(1e-4f, std::hypot(dx, dz));
    const float nx = -dz / l * wd / 2, nz = dx / l * wd / 2;
    Vec3 c[8] = {W(x0 - nx, y0 - t, z0 - nz), W(x1 - nx, y1 - t, z1 - nz), W(x1 + nx, y1 - t, z1 + nz), W(x0 + nx, y0 - t, z0 + nz),
                 W(x0 - nx, y0, z0 - nz), W(x1 - nx, y1, z1 - nz), W(x1 + nx, y1, z1 + nz), W(x0 + nx, y0, z0 + nz)};
    hexa(p, c);
  }

  /// Cuerpo macizo bajo una rampa: cuña desde el suelo (y = min) hasta la losa.
  void wedge(GltfPrim& p, float x0, float z0, float x1, float z1, float y0, float y1, float wd) {
    if (y1 < y0) { std::swap(x0, x1); std::swap(z0, z1); std::swap(y0, y1); }
    const float dx = x1 - x0, dz = z1 - z0, l = std::max(1e-4f, std::hypot(dx, dz));
    const float nx = -dz / l * (wd / 2 - 0.02f), nz = dx / l * (wd / 2 - 0.02f);
    const float top = std::max(y0 + 0.05f, y1 - 0.3f);
    const Vec3 a0 = W(x0 - nx, y0, z0 - nz), a1 = W(x0 + nx, y0, z0 + nz);
    const Vec3 b0 = W(x1 - nx, y0, z1 - nz), b1 = W(x1 + nx, y0, z1 + nz);
    const Vec3 t0 = W(x1 - nx, top, z1 - nz), t1 = W(x1 + nx, top, z1 + nz);
    const Vec3 ref = (a0 + a1 + b0 + b1 + t0 + t1) * (1.0f / 6.0f);
    tri(p, a0, b0, t0, ref);
    tri(p, a1, b1, t1, ref);
    quad(p, b0, b1, t1, t0, ref);
    quad(p, a0, a1, b1, b0, ref);
    quad(p, a0, a1, t1, t0, ref);
  }

  void cyl(GltfPrim& p, float x, float y, float z, float dia, float h, float top, int seg) {
    const Vec3 ref = W(x, y + h / 2, z);
    for (int i = 0; i < seg; ++i) {
      const float a0 = 2 * kPi * (float)i / (float)seg, a1 = 2 * kPi * (float)(i + 1) / (float)seg;
      const Vec3 b0 = W(x + std::cos(a0) * dia / 2, y, z + std::sin(a0) * dia / 2), b1 = W(x + std::cos(a1) * dia / 2, y, z + std::sin(a1) * dia / 2);
      const Vec3 u0 = W(x + std::cos(a0) * top / 2, y + h, z + std::sin(a0) * top / 2), u1 = W(x + std::cos(a1) * top / 2, y + h, z + std::sin(a1) * top / 2);
      // lateral con normales suavizadas: se calcula plana y luego se sustituye por la radial
      const size_t v0 = p.pos.size() / 3;
      quad(p, b0, b1, u1, u0, ref);
      for (size_t v = v0; v < p.pos.size() / 3; ++v) {
        Vec3 r{p.pos[v * 3] - ref.x, 0, p.pos[v * 3 + 2] - ref.z};
        r = normalize(r);
        p.nrm[v * 3] = r.x; p.nrm[v * 3 + 1] = 0; p.nrm[v * 3 + 2] = r.z;
      }
      tri(p, W(x, y + h, z), u0, u1, ref);
      tri(p, W(x, y, z), b0, b1, ref);
    }
  }
};

float fget(const json& a, size_t i, float def = 0) { return i < a.size() ? a[i].get<float>() : def; }

void readMats(const json& j, MapData& map) {
  if (!j.contains("mats")) return;
  for (auto it = j["mats"].begin(); it != j["mats"].end(); ++it) {
    const json& m = it.value();
    MapMat mm;
    mm.base = hexColor(m.value("base", json::array({1, 1, 1})), {1, 1, 1});
    mm.emit = hexColor(m.value("emit", json::array({0, 0, 0})), {0, 0, 0});
    mm.alpha = m.value("alpha", 1.0f); mm.unlit = m.value("unlit", false); mm.spec = m.value("spec", 0.0f);
    mm.tex = m.value("tex", ""); mm.uScale = m.value("u", 1.0f); mm.vScale = m.value("v", 1.0f);
    if (m.contains("pulse") && m["pulse"].size() >= 3) for (int k = 0; k < 3; ++k) mm.pulse[k] = m["pulse"][k].get<float>();
    map.mats[it.key()] = mm;
  }
}

}  // namespace

bool mapKitExists(const std::string& id) {
  std::string txt;
  return assetReadText("native/maps/" + id + ".json", txt);
}

bool mapKitLoadBase(const std::string& id, MapData& map, std::string& err) {
  if (!loadMapDataPath("native/maps/" + id + ".json", map, err)) return false;
  map.nativeOnly = true;
  return true;
}

void mapKitIds(std::vector<std::string>& out) {
  std::string txt;
  if (!assetReadText("native/maps.json", txt)) return;
  json j = json::parse(txt, nullptr, false);
  if (j.is_discarded() || !j.contains("maps")) return;
  for (auto& m : j["maps"]) out.push_back(m.get<std::string>());
}

bool mapKitApply(const std::string& id, MapData& map, GltfScene& scene, std::string& err) {
  json j;
  err.clear();
  if (!readKit(id, j, err)) return err.empty();
  try {
    readMats(j, map);
    Builder B(scene, map);
    int nProps = 0;
    if (j.contains("props")) for (const json& pr : j["props"]) {
      const std::string mname = pr.value("m", "");
      const bool col = pr.value("col", true);
      const float ry = pr.value("ry", 0.0f);
      if (pr.contains("light")) {
        const json& a = pr["light"];
        MapLight L;
        L.p = babylonToWorld(fget(a, 0), fget(a, 1), fget(a, 2));
        L.r = fget(a, 3, 8.0f);
        L.c = hexColor(pr.value("c", json("#ffd9a0")), {1, 0.85f, 0.63f});
        L.i = pr.value("i", 1.0f);
        map.lights.push_back(L);
        if (pr.value("lamp", false)) {
          char key[32];
          std::snprintf(key, sizeof key, "kitLamp%02x%02x%02x", (int)(L.c.x * 255), (int)(L.c.y * 255), (int)(L.c.z * 255));
          if (!map.mats.count(key)) { MapMat lm; lm.base = {0, 0, 0}; lm.emit = L.c; lm.unlit = true; map.mats[key] = lm; }
          const int mi = B.material(key);
          if (mi < 0) { err = B.err; return false; }
          B.box(B.prim(mi, false, false), fget(a, 0), fget(a, 1) - 0.12f, fget(a, 2), 0.7f, 0.12f, 0.7f, ry);
        }
        continue;
      }
      if (mname.empty()) { err = "pieza sin material (\"m\")"; return false; }
      const int mi = B.material(mname);
      if (mi < 0) { err = B.err; return false; }
      GltfPrim& P = B.prim(mi, col, false);
      if (pr.contains("box")) {
        const json& a = pr["box"];
        B.box(P, fget(a, 0), fget(a, 1), fget(a, 2), fget(a, 3, 1), fget(a, 4, 1), fget(a, 5, 1), ry);
      } else if (pr.contains("cyl")) {
        const json& a = pr["cyl"];
        const float dia = fget(a, 3, 1);
        B.cyl(P, fget(a, 0), fget(a, 1), fget(a, 2), dia, fget(a, 4, 1), pr.value("top", dia), std::clamp(pr.value("seg", 12), 4, 32));
      } else if (pr.contains("wall")) {
        const json& a = pr["wall"];
        const float y = fget(a, 4), h = fget(a, 5, 1);
        B.slab(P, fget(a, 0), fget(a, 1), fget(a, 2), fget(a, 3), y + h, y + h, fget(a, 6, 0.2f), h);
      } else if (pr.contains("ramp")) {
        const json& a = pr["ramp"];
        const float x0 = fget(a, 0), z0 = fget(a, 1), x1 = fget(a, 2), z1 = fget(a, 3), y0 = fget(a, 4), y1 = fget(a, 5), wd = fget(a, 6, 3);
        B.slab(P, x0, z0, x1, z1, y0, y1, wd, 0.35f);
        B.wedge(P, x0, z0, x1, z1, y0, y1, wd);  // la cuña se orienta sola hacia el lado alto
      } else if (pr.contains("stairs")) {
        const json& a = pr["stairs"];
        const float x0 = fget(a, 0), z0 = fget(a, 1), x1 = fget(a, 2), z1 = fget(a, 3), y0 = fget(a, 4), y1 = fget(a, 5), wd = fget(a, 6, 2.4f);
        const int n = std::clamp(pr.value("n", (int)std::ceil(std::fabs(y1 - y0) / 0.3f)), 2, 40);
        // colisión: rampa invisible (el controlador sube rampas, no escalones); dibujo: peldaños sin colisión
        GltfPrim& H = B.prim(mi, true, true);
        B.slab(H, x0, z0, x1, z1, y0, y1, wd, 0.3f);
        GltfPrim& V = B.prim(mi, false, false);
        for (int s = 0; s < n; ++s) {
          const float t0 = (float)s / (float)n, t1 = (float)(s + 1) / (float)n;
          const float sy = y0 + (y1 - y0) * t1;
          B.slab(V, x0 + (x1 - x0) * t0, z0 + (z1 - z0) * t0, x0 + (x1 - x0) * t1, z0 + (z1 - z0) * t1, sy, sy, wd, sy - std::min(y0, y1) + 0.01f);
        }
      } else { err = "pieza desconocida"; return false; }
      ++nProps;
    }
    if (j.contains("nav")) for (auto& n : j["nav"]) map.navNodes.push_back(babylonToWorld(n[0].get<float>(), n[1].get<float>(), n[2].get<float>()));
    if (j.contains("spawns")) {
      if (j.value("spawnsReplace", false)) map.spawns.clear();
      for (auto& s : j["spawns"]) map.spawns.push_back(babylonToWorld(s[0].get<float>(), s[1].get<float>(), s[2].get<float>()));
    }
    if (j.contains("picks") && !map.nativeOnly) for (auto& p : j["picks"]) map.picks.push_back({p.at("w").get<std::string>(), babylonToWorld(p["p"][0].get<float>(), p["p"][1].get<float>(), p["p"][2].get<float>())});
    if (j.contains("removePicks")) {  // quitar armas del mapa exportado que ahora caen dentro de una pieza: [[x,z,radio],...]
      for (auto& r : j["removePicks"]) {
        const float rx = r[0].get<float>(), rz = -r[1].get<float>(), rr = r[2].get<float>();
        map.picks.erase(std::remove_if(map.picks.begin(), map.picks.end(), [&](const MapPick& p) { return std::hypot(p.pos.x - rx, p.pos.z - rz) < rr; }), map.picks.end());
      }
    }
    if (j.contains("removeNav")) {  // quitar nodos del mapa exportado: [[x,z,radio],...]
      for (auto& r : j["removeNav"]) {
        const float rx = r[0].get<float>(), rz = -r[1].get<float>(), rr = r[2].get<float>();
        map.navNodes.erase(std::remove_if(map.navNodes.begin(), map.navNodes.end(), [&](const Vec3& p) { return std::hypot(p.x - rx, p.z - rz) < rr; }), map.navNodes.end());
      }
    }
    std::printf("[arena] kit nativo %s: %d piezas, %zu luces, %zu nodos, %zu apariciones\n", id.c_str(), nProps, map.lights.size(), map.navNodes.size(), map.spawns.size());
  } catch (const std::exception& ex) { err = "native/maps/" + id + ".json: " + ex.what(); return false; }
  return true;
}

}  // namespace av
