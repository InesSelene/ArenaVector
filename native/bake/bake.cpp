// arena_bake: hornea la luz de los mapas (GI) en PC. Uso: arena_bake [--data dir] [--fast] mapa...
// Trazado de rayos en CPU: cielo visible, sol directo con penumbra, dos rebotes y luz de neones/lámparas/lava.
// Hay que repetirlo cada vez que cambie la geometría de un mapa (la prueba `luz_horneada` avisa).
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <numeric>
#include <string>
#include <thread>
#include <vector>

#include "assets.h"
#include "data.h"
#include "gltf_loader.h"
#include "lightdata.h"
#include "mapkit.h"

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

using namespace av;

namespace {

float at(const Vec3& v, int k) { return k == 0 ? v.x : (k == 1 ? v.y : v.z); }
Vec3 mulv(const Vec3& a, const Vec3& b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }

struct Rng {
  uint32_t s;
  explicit Rng(uint32_t seed) : s(seed * 747796405u + 2891336453u) {}
  float f() { s = s * 747796405u + 2891336453u; uint32_t w = ((s >> ((s >> 28) + 4)) ^ s) * 277803737u; return (float)(((w >> 22) ^ w) >> 8) / 16777216.0f; }
};

struct Tri { Vec3 a, b, c, n; int prim = 0, tri = 0; bool thin = false; };
struct Hit { float t = 1e9f; int tri = -1; float u = 0, v = 0; bool back = false; };

struct Bvh {
  struct Node { Vec3 lo, hi; int left = 0, count = 0; };  // count > 0: hoja (left = primer triángulo)
  std::vector<Tri> tris;
  std::vector<int> order;
  std::vector<Node> nodes;
  void build() {
    order.resize(tris.size());
    std::iota(order.begin(), order.end(), 0);
    nodes.clear(); nodes.reserve(tris.size() * 2 + 1); nodes.emplace_back();
    split(0, 0, (int)tris.size());
  }
  void split(int ni, int b, int e) {
    Vec3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f}, cl = lo, ch = hi;
    for (int i = b; i < e; ++i) {
      const Tri& t = tris[(size_t)order[(size_t)i]];
      for (const Vec3& p : {t.a, t.b, t.c}) { lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)}; hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)}; }
      const Vec3 c = (t.a + t.b + t.c) * (1.0f / 3);
      cl = {std::min(cl.x, c.x), std::min(cl.y, c.y), std::min(cl.z, c.z)}; ch = {std::max(ch.x, c.x), std::max(ch.y, c.y), std::max(ch.z, c.z)};
    }
    nodes[(size_t)ni].lo = lo; nodes[(size_t)ni].hi = hi;
    if (e - b <= 4) { nodes[(size_t)ni].left = b; nodes[(size_t)ni].count = e - b; return; }
    const Vec3 d = ch - cl;
    const int ax = d.x > d.y && d.x > d.z ? 0 : (d.y > d.z ? 1 : 2);
    const int m = (b + e) / 2;
    std::nth_element(order.begin() + b, order.begin() + m, order.begin() + e, [&](int i, int j) {
      const Tri &p = tris[(size_t)i], &q = tris[(size_t)j];
      return at(p.a, ax) + at(p.b, ax) + at(p.c, ax) < at(q.a, ax) + at(q.b, ax) + at(q.c, ax);
    });
    const int l = (int)nodes.size();
    nodes.emplace_back(); nodes.emplace_back();
    nodes[(size_t)ni].left = l; nodes[(size_t)ni].count = 0;
    split(l, b, m); split(l + 1, m, e);
  }
  bool trace(const Vec3& o, const Vec3& d, float maxT, Hit& h, bool any) const {
    const Vec3 inv{1.0f / (std::fabs(d.x) < 1e-9f ? 1e-9f : d.x), 1.0f / (std::fabs(d.y) < 1e-9f ? 1e-9f : d.y), 1.0f / (std::fabs(d.z) < 1e-9f ? 1e-9f : d.z)};
    int st[64], sp = 0;
    st[sp++] = 0;
    h.t = maxT; h.tri = -1;
    while (sp) {
      const Node& n = nodes[(size_t)st[--sp]];
      const float x0 = (n.lo.x - o.x) * inv.x, x1 = (n.hi.x - o.x) * inv.x, y0 = (n.lo.y - o.y) * inv.y, y1 = (n.hi.y - o.y) * inv.y, z0 = (n.lo.z - o.z) * inv.z, z1 = (n.hi.z - o.z) * inv.z;
      const float tn = std::max(std::max(std::min(x0, x1), std::min(y0, y1)), std::max(std::min(z0, z1), 0.0f));
      const float tf = std::min(std::min(std::max(x0, x1), std::max(y0, y1)), std::min(std::max(z0, z1), h.t));
      if (tn > tf) continue;
      if (!n.count) { st[sp++] = n.left; st[sp++] = n.left + 1; continue; }
      for (int i = 0; i < n.count; ++i) {
        const int ti = order[(size_t)(n.left + i)];
        const Tri& t = tris[(size_t)ti];
        const Vec3 e1 = t.b - t.a, e2 = t.c - t.a, p = cross(d, e2);
        const float det = dot(e1, p);
        if (std::fabs(det) < 1e-12f) continue;
        const float id = 1.0f / det;
        const Vec3 s = o - t.a;
        const float u = dot(s, p) * id;
        if (u < 0 || u > 1) continue;
        const Vec3 q = cross(s, e1);
        const float v = dot(d, q) * id;
        if (v < 0 || u + v > 1) continue;
        const float tt = dot(e2, q) * id;
        if (tt > 1e-4f && tt < h.t) { h.t = tt; h.tri = ti; h.u = u; h.v = v; h.back = dot(d, t.n) > 0; if (any) return true; }
      }
    }
    return h.tri >= 0;
  }
};

struct Chart { int prim = 0; std::vector<int> tris; Vec3 o, U, V; float w = 0, h = 0; int x = 0, y = 0, pw = 0, ph = 0; };
struct Texel { int x, y; Vec3 p, n; };

void parallel(size_t n, const std::function<void(size_t)>& f) {
  std::atomic<size_t> next{0};
  std::vector<std::thread> th;
  const unsigned nt = std::max(1u, std::thread::hardware_concurrency());
  for (unsigned t = 0; t < nt; ++t) th.emplace_back([&] { for (size_t b; (b = next.fetch_add(256)) < n;) for (size_t i = b; i < std::min(n, b + 256); ++i) f(i); });
  for (auto& t : th) t.join();
}

Vec3 texMean(const std::string& tex) {
  std::vector<uint8_t> f;
  if (tex.empty() || (!assetRead("native/textures/" + tex + "_c.jpg", f) && !assetRead("textures/" + tex + ".png", f))) return {1, 1, 1};
  int w, h, n;
  uint8_t* px = stbi_load_from_memory(f.data(), (int)f.size(), &w, &h, &n, 3);
  if (!px) return {1, 1, 1};
  double s[3] = {0, 0, 0};
  for (int i = 0; i < w * h; ++i) for (int k = 0; k < 3; ++k) s[k] += toLin((float)px[i * 3 + k] / 255.0f);
  stbi_image_free(px);
  return {(float)(s[0] / (w * h)), (float)(s[1] / (w * h)), (float)(s[2] / (w * h))};
}

void basis(const Vec3& n, Vec3& t, Vec3& b) { t = normalize(std::fabs(n.y) < 0.9f ? cross(Vec3{0, 1, 0}, n) : cross(Vec3{1, 0, 0}, n)); b = cross(n, t); }

struct Baker {
  std::string id;
  MapData map;
  GltfScene scene;
  int S = 2048;
  int rays = 160;
  LightData out;
  Bvh bvh;
  std::vector<Chart> charts;
  std::vector<int> triChart;
  std::vector<std::array<float, 6>> triUv;   // UV en texels de cada triángulo del BVH
  std::vector<Vec3> albedo, glow;            // por material (lineal)
  std::vector<Vec3> sunJit;
  struct Em { Vec3 a, b, c, n, L; float area; };
  std::vector<Em> ems;
  struct Px { float sky = 0, bounce = 0, sun = 0; Vec3 lamp; bool ok = false; };
  std::vector<Px> px;

  bool lit(int prim) const {
    const GltfPrim& p = scene.prims[(size_t)prim];
    if (p.hidden || p.idx.empty()) return false;
    const GltfMaterial& g = scene.materials[(size_t)p.material];
    auto it = map.mats.find(g.name);
    if (it != map.mats.end()) return !(it->second.unlit || it->second.alpha < 0.999f);
    return !g.blend && g.alpha > 0.999f;
  }

  bool load(std::string& err) {
    const bool kitOnly = !loadMapData(id, map, err);
    if (kitOnly) { err.clear(); if (!mapKitLoadBase(id, map, err)) return false; }
    else if (!loadGlbAsset("maps/" + id + ".glb", scene, err)) return false;
    return mapKitApply(id, map, scene, err);
  }

  void prepare() {
    for (const GltfMaterial& g : scene.materials) {
      auto it = map.mats.find(g.name);
      if (it == map.mats.end()) { albedo.push_back(toLin(Vec3{g.base[0], g.base[1], g.base[2]})); glow.push_back({0, 0, 0}); continue; }
      const MapMat& m = it->second;
      Vec3 a = mulv(toLin(m.base), texMean(m.tex));
      albedo.push_back({std::min(a.x, 0.85f), std::min(a.y, 0.85f), std::min(a.z, 0.85f)});
      glow.push_back(matGlows(m) ? toLin(m.emit) * 5.0f : Vec3{0, 0, 0});
    }
    out.prims.resize(scene.prims.size());
    for (size_t i = 0; i < scene.prims.size(); ++i) {
      const GltfPrim& p = scene.prims[i];
      LightPrim& lp = out.prims[i];
      lp.srcVerts = (uint32_t)(p.pos.size() / 3); lp.srcIdx = (uint32_t)p.idx.size();
      if (!p.pos.empty()) {
        for (int k = 0; k < 3; ++k) { lp.lo[k] = 1e9f; lp.hi[k] = -1e9f; }
        for (size_t q = 0; q < p.pos.size(); ++q) { lp.lo[q % 3] = std::min(lp.lo[q % 3], p.pos[q]); lp.hi[q % 3] = std::max(lp.hi[q % 3], p.pos[q]); }
      }
    }
    unwrap();
    buildBvh();
    const Vec3 toSun = normalize(map.env.sunDir) * -1.0f;
    Vec3 t, b;
    basis(toSun, t, b);
    for (int i = 0; i < 16; ++i) { const float r = std::sqrt(((float)i + 0.5f) / 16) * 0.012f, a = (float)i * 2.39996f; sunJit.push_back(normalize(toSun + t * (r * std::cos(a)) + b * (r * std::sin(a)))); }
  }

  Vec3 P(const GltfPrim& p, uint32_t i) const { return {p.pos[i * 3], p.pos[i * 3 + 1], p.pos[i * 3 + 2]}; }
  Vec3 N(const GltfPrim& p, uint32_t i) const { return {p.nrm[i * 3], p.nrm[i * 3 + 1], p.nrm[i * 3 + 2]}; }

  void unwrap() {
    for (int pi = 0; pi < (int)scene.prims.size(); ++pi) {
      if (!lit(pi)) continue;
      const GltfPrim& p = scene.prims[(size_t)pi];
      const int nt = (int)p.idx.size() / 3;
      // vecindad por posición + normal (los vértices duplicados por UV no cortan la carta)
      std::map<std::array<int, 6>, int> weld;
      std::vector<int> wid(p.pos.size() / 3);
      for (uint32_t v = 0; v < wid.size(); ++v) {
        const Vec3 a = P(p, v), n = N(p, v);
        const std::array<int, 6> k{(int)std::lround(a.x * 1000), (int)std::lround(a.y * 1000), (int)std::lround(a.z * 1000), (int)std::lround(n.x * 50), (int)std::lround(n.y * 50), (int)std::lround(n.z * 50)};
        wid[v] = weld.emplace(k, (int)weld.size()).first->second;
      }
      std::vector<std::vector<int>> vt(weld.size());
      std::vector<Vec3> fn((size_t)nt);
      for (int t = 0; t < nt; ++t) {
        const Vec3 a = P(p, p.idx[(size_t)t * 3]), b = P(p, p.idx[(size_t)t * 3 + 1]), c = P(p, p.idx[(size_t)t * 3 + 2]);
        Vec3 n = normalize(cross(b - a, c - a));
        const Vec3 vn = N(p, p.idx[(size_t)t * 3]) + N(p, p.idx[(size_t)t * 3 + 1]) + N(p, p.idx[(size_t)t * 3 + 2]);
        if (dot(n, vn) < 0) n = n * -1.0f;
        fn[(size_t)t] = n;
        for (int k = 0; k < 3; ++k) vt[(size_t)wid[p.idx[(size_t)(t * 3 + k)]]].push_back(t);
      }
      std::vector<char> done((size_t)nt, 0);
      for (int s = 0; s < nt; ++s) {
        if (done[(size_t)s] || length(fn[(size_t)s]) < 0.5f) continue;
        Chart c;
        c.prim = pi;
        std::vector<int> q{s};
        done[(size_t)s] = 1;
        for (size_t i = 0; i < q.size(); ++i) for (int k = 0; k < 3; ++k) for (int t : vt[(size_t)wid[p.idx[(size_t)(q[i] * 3 + k)]]])
          if (!done[(size_t)t] && dot(fn[(size_t)t], fn[(size_t)s]) > 0.75f) { done[(size_t)t] = 1; q.push_back(t); }
        c.tris = q;
        const uint32_t* id3 = &p.idx[(size_t)s * 3];
        Vec3 e[3] = {P(p, id3[1]) - P(p, id3[0]), P(p, id3[2]) - P(p, id3[1]), P(p, id3[0]) - P(p, id3[2])};
        std::sort(e, e + 3, [](const Vec3& a, const Vec3& b) { return length(a) < length(b); });
        c.U = normalize(e[1]); c.V = cross(fn[(size_t)s], c.U);  // cateto mayor: las cajas quedan alineadas con los ejes
        float u0 = 1e9f, u1 = -1e9f, v0 = 1e9f, v1 = -1e9f;
        for (int t : q) for (int k = 0; k < 3; ++k) { const Vec3 a = P(p, p.idx[(size_t)(t * 3 + k)]); const float u = dot(a, c.U), v = dot(a, c.V); u0 = std::min(u0, u); u1 = std::max(u1, u); v0 = std::min(v0, v); v1 = std::max(v1, v); }
        c.w = u1 - u0; c.h = v1 - v0;
        c.o = c.U * u0 + c.V * v0;
        if (c.h > c.w) { std::swap(c.w, c.h); std::swap(c.U, c.V); }
        charts.push_back(std::move(c));
      }
    }
    // densidad máxima que cabe en el atlas (empaquetado por estantes)
    std::vector<int> ord(charts.size());
    std::iota(ord.begin(), ord.end(), 0);
    std::sort(ord.begin(), ord.end(), [&](int a, int b) { return charts[(size_t)a].h > charts[(size_t)b].h; });
    auto pack = [&](float den) {
      int x = 0, y = 0, sh = 0;
      for (int i : ord) {
        Chart& c = charts[(size_t)i];
        c.pw = ((int)std::ceil(c.w * den) + 2 + 3) & ~1; c.ph = ((int)std::ceil(c.h * den) + 2 + 3) & ~1;  // un texel de margen por lado, múltiplo de 2
        if (c.pw > S) return false;
        if (x + c.pw > S) { x = 0; y += sh; sh = 0; }
        if (y + c.ph > S) return false;
        c.x = x; c.y = y; x += c.pw; sh = std::max(sh, c.ph);
      }
      return true;
    };
    float lo = 0.5f, hi = 40;
    for (int i = 0; i < 18; ++i) { const float m = (lo + hi) / 2; if (pack(m)) lo = m; else hi = m; }
    den = std::min(lo, 24.0f);
    pack(den);
    std::printf("  %zu cartas, %.1f texels por metro\n", charts.size(), den);
    for (Chart& c : charts) {
      const GltfPrim& p = scene.prims[(size_t)c.prim];
      LightPrim& lp = out.prims[(size_t)c.prim];
      std::map<uint32_t, uint32_t> m;
      for (int t : c.tris) for (int k = 0; k < 3; ++k) {
        const uint32_t v = p.idx[(size_t)(t * 3 + k)];
        auto it = m.find(v);
        if (it == m.end()) {
          it = m.emplace(v, (uint32_t)lp.remap.size()).first;
          float u, w;
          chartUv(c, P(p, v), u, w);
          lp.remap.push_back(v);
          lp.uv.push_back((uint16_t)std::lround(u / (float)S * 65535.0f)); lp.uv.push_back((uint16_t)std::lround(w / (float)S * 65535.0f));
        }
        lp.idx.push_back(it->second);
      }
    }
  }
  float den = 8;
  void chartUv(const Chart& c, const Vec3& a, float& u, float& v) const {
    u = (float)c.x + 1.5f + (dot(a, c.U) - dot(c.o, c.U)) * den; v = (float)c.y + 1.5f + (dot(a, c.V) - dot(c.o, c.V)) * den;
  }

  void buildBvh() {
    std::map<std::pair<int, int>, int> tc;
    for (int i = 0; i < (int)charts.size(); ++i) for (int t : charts[(size_t)i].tris) tc[{charts[(size_t)i].prim, t}] = i;
    for (int pi = 0; pi < (int)scene.prims.size(); ++pi) {
      const GltfPrim& p = scene.prims[(size_t)pi];
      if (p.hidden) continue;
      const GltfMaterial& g = scene.materials[(size_t)p.material];
      auto mm = map.mats.find(g.name);
      const float alpha = mm != map.mats.end() ? mm->second.alpha : g.alpha;
      if (alpha < 0.999f) continue;  // el cristal deja pasar la luz
      for (int t = 0; t < (int)p.idx.size() / 3; ++t) {
        Tri T;
        T.a = P(p, p.idx[(size_t)t * 3]); T.b = P(p, p.idx[(size_t)t * 3 + 1]); T.c = P(p, p.idx[(size_t)t * 3 + 2]);
        const Vec3 cr = cross(T.b - T.a, T.c - T.a);
        T.n = normalize(cr);
        if (length(T.n) < 0.5f) continue;
        if (dot(T.n, N(p, p.idx[(size_t)t * 3]) + N(p, p.idx[(size_t)t * 3 + 1]) + N(p, p.idx[(size_t)t * 3 + 2])) < 0) T.n = T.n * -1.0f;
        T.prim = pi; T.tri = t; T.thin = g.doubleSided;
        const Vec3 L = glow[(size_t)p.material];
        if (L.x + L.y + L.z > 0.01f) addEmitter(T.a, T.b, T.c, T.n, L, 0);
        bvh.tris.push_back(T);
        auto it = tc.find({pi, t});
        triChart.push_back(it == tc.end() ? -1 : it->second);
        std::array<float, 6> uv{};
        if (it != tc.end()) { const Chart& c = charts[(size_t)it->second]; chartUv(c, T.a, uv[0], uv[1]); chartUv(c, T.b, uv[2], uv[3]); chartUv(c, T.c, uv[4], uv[5]); }
        triUv.push_back(uv);
      }
    }
    bvh.build();
    std::printf("  %zu triángulos, %zu emisores\n", bvh.tris.size(), ems.size());
  }
  void addEmitter(Vec3 a, Vec3 b, Vec3 c, const Vec3& n, const Vec3& L, int depth) {  // se parten los emisores largos (tiras de neón)
    const float la = length(b - a), lb = length(c - b), lc = length(a - c), m = std::max(la, std::max(lb, lc));
    if (m > 2.5f && depth < 9) {
      if (m == la) { const Vec3 h = (a + b) * 0.5f; addEmitter(a, h, c, n, L, depth + 1); addEmitter(h, b, c, n, L, depth + 1); }
      else if (m == lb) { const Vec3 h = (b + c) * 0.5f; addEmitter(a, b, h, n, L, depth + 1); addEmitter(a, h, c, n, L, depth + 1); }
      else { const Vec3 h = (c + a) * 0.5f; addEmitter(a, b, h, n, L, depth + 1); addEmitter(h, b, c, n, L, depth + 1); }
      return;
    }
    const float ar = length(cross(b - a, c - a)) * 0.5f;
    if (ar > 1e-5f) ems.push_back({a, b, c, n, L, ar});
  }

  float sunAt(const Vec3& p, const Vec3& n, int k) const {
    float s = 0;
    for (int i = 0; i < k; ++i) { Hit h; if (!bvh.trace(p + n * 0.01f, sunJit[(size_t)(k == 1 ? 0 : i * 16 / k)], 400, h, true)) s += 1; }
    return s / (float)k;
  }
  /// Luz directa de neones y lámparas. n = 0: sonda (sin coseno, factor 1/2).
  Vec3 lampAt(const Vec3& p, const Vec3& n, Rng& r) const {
    Vec3 acc{0, 0, 0};
    const bool probe = dot(n, n) < 0.5f;
    for (const Em& e : ems) {
      const Vec3 c = (e.a + e.b + e.c) * (1.0f / 3) - p;
      const float d2 = dot(c, c) + 0.05f;
      if (d2 > 900) continue;
      const float up = std::max(e.L.x, std::max(e.L.y, e.L.z)) * e.area / (kPi * d2);
      if (up < 0.004f) continue;
      const int ns = up > 0.08f ? 3 : 1;
      for (int s = 0; s < ns; ++s) {
        float u = r.f(), v = r.f();
        if (u + v > 1) { u = 1 - u; v = 1 - v; }
        const Vec3 q = e.a + (e.b - e.a) * u + (e.c - e.a) * v, dv = q - p;
        const float dd = dot(dv, dv), d = std::sqrt(std::max(dd, 1e-6f));
        const Vec3 w = dv * (1 / d);
        const float cs = probe ? 0.5f : dot(n, w), ce = -dot(e.n, w);
        if (cs <= 0 || ce <= 0 || d < 0.03f) continue;
        Hit h;
        if (bvh.trace(p + (probe ? w : n) * 0.01f, w, d - 0.03f, h, true)) continue;
        acc += e.L * (cs * ce * e.area / (kPi * std::max(dd, 0.02f)) / (float)ns);
      }
    }
    for (const MapLight& L : map.lights) {
      const Vec3 dv = L.p - Vec3{0, 0.2f, 0} - p;
      const float d = length(dv);
      if (d > L.r * 1.5f || d < 1e-3f) continue;
      const Vec3 w = dv * (1 / d);
      const float cs = probe ? 0.5f : dot(n, w);
      if (cs <= 0) continue;
      Hit h;
      if (bvh.trace(p + (probe ? w : n) * 0.01f, w, d - 0.05f, h, true)) continue;
      const float a = clampf(1 - d / (L.r * 1.5f), 0, 1);
      acc += toLin(L.c) * (L.i * 6.0f * a * a * cs / (1 + 0.25f * d * d));
    }
    return acc;
  }

  std::vector<Texel> texels() const {
    std::vector<Texel> o;
    std::vector<char> seen((size_t)S * S, 0);
    // dos vueltas: primero los centros cubiertos, luego el borde (punto más cercano del triángulo)
    for (int pass = 0; pass < 2; ++pass) for (const Chart& c : charts) {
      const GltfPrim& p = scene.prims[(size_t)c.prim];
      for (int t : c.tris) {
        const uint32_t* i3 = &p.idx[(size_t)t * 3];
        float u[3], v[3];
        for (int k = 0; k < 3; ++k) chartUv(c, P(p, i3[k]), u[k], v[k]);
        const float m = pass ? 1.6f : 0.0f;
        const int x0 = std::max(c.x, (int)std::floor(std::min({u[0], u[1], u[2]}) - m)), x1 = std::min(c.x + c.pw - 1, (int)std::ceil(std::max({u[0], u[1], u[2]}) + m));
        const int y0 = std::max(c.y, (int)std::floor(std::min({v[0], v[1], v[2]}) - m)), y1 = std::min(c.y + c.ph - 1, (int)std::ceil(std::max({v[0], v[1], v[2]}) + m));
        const float det = (u[1] - u[0]) * (v[2] - v[0]) - (u[2] - u[0]) * (v[1] - v[0]);
        if (std::fabs(det) < 1e-9f) continue;
        for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) {
          if (seen[(size_t)y * S + x]) continue;
          float fx = (float)x + 0.5f, fy = (float)y + 0.5f;
          auto bary = [&](float qx, float qy, float& b1, float& b2) { b1 = ((qx - u[0]) * (v[2] - v[0]) - (u[2] - u[0]) * (qy - v[0])) / det; b2 = ((u[1] - u[0]) * (qy - v[0]) - (qx - u[0]) * (v[1] - v[0])) / det; };
          float b1, b2;
          bary(fx, fy, b1, b2);
          if (b1 < 0 || b2 < 0 || b1 + b2 > 1) {
            if (!pass) continue;
            float best = 1e9f, bx = 0, by = 0;
            for (int k = 0; k < 3; ++k) {
              const int j = (k + 1) % 3;
              const float ex = u[j] - u[k], ey = v[j] - v[k], l = ex * ex + ey * ey;
              const float s = l > 0 ? clampf(((fx - u[k]) * ex + (fy - v[k]) * ey) / l, 0, 1) : 0, qx = u[k] + ex * s, qy = v[k] + ey * s, d = (qx - fx) * (qx - fx) + (qy - fy) * (qy - fy);
              if (d < best) { best = d; bx = qx; by = qy; }
            }
            if (best > 1.6f * 1.6f) continue;
            bary(bx, by, b1, b2);
          }
          const float b0 = 1 - b1 - b2;
          Texel q;
          q.x = x; q.y = y;
          q.p = P(p, i3[0]) * b0 + P(p, i3[1]) * b1 + P(p, i3[2]) * b2;
          q.n = normalize(N(p, i3[0]) * b0 + N(p, i3[1]) * b1 + N(p, i3[2]) * b2);
          // un poco hacia dentro de la carta: evita empezar justo en la arista con otra pared
          const Vec3 cen = (P(p, i3[0]) + P(p, i3[1]) + P(p, i3[2])) * (1.0f / 3) - q.p;
          const float cl = length(cen);
          if (cl > 1e-4f) q.p += cen * (std::min(0.02f, cl * 0.2f) / cl);
          seen[(size_t)y * S + x] = 1;
          o.push_back(q);
        }
      }
    }
    return o;
  }

  /// Luz que devuelve la superficie golpeada (irradiancia ya conocida por albedo).
  void gather(const Vec3& p, const Vec3& n, int nr, Rng& r, const std::vector<Px>& prev, Px& o, bool sphere) const {
    Vec3 t, b;
    if (!sphere) basis(n, t, b);
    float sky = 0, bnc = 0, rot = r.f();
    Vec3 lamp{0, 0, 0};
    int back = 0;
    for (int i = 0; i < nr; ++i) {
      const float u = ((float)i + r.f()) / (float)nr, a = 2 * kPi * (std::fmod((float)i * 0.61803399f, 1.0f) + rot);
      Vec3 d;
      if (sphere) { const float y = 1 - 2 * u, q = std::sqrt(std::max(0.0f, 1 - y * y)); d = {q * std::cos(a), y, q * std::sin(a)}; }
      else { const float q = std::sqrt(u); d = t * (q * std::cos(a)) + b * (q * std::sin(a)) + n * std::sqrt(std::max(0.0f, 1 - u)); }
      Hit h;
      if (!bvh.trace(p + (sphere ? d : n) * 0.01f, d, 400, h, false)) { sky += d.y > -0.05f ? 1.0f : 0.35f; continue; }
      if (h.back && !bvh.tris[(size_t)h.tri].thin) { if (h.t < (sphere ? 3.0f : 1.0f)) ++back; continue; }
      const int ch = triChart[(size_t)h.tri];
      if (ch < 0) continue;
      const auto& uv = triUv[(size_t)h.tri];
      const float w0 = 1 - h.u - h.v;
      const int x = std::clamp((int)(uv[0] * w0 + uv[2] * h.u + uv[4] * h.v), 0, S - 1), y = std::clamp((int)(uv[1] * w0 + uv[3] * h.u + uv[5] * h.v), 0, S - 1);
      const Px& q = prev[(size_t)y * S + x];
      const Vec3& al = albedo[(size_t)scene.prims[(size_t)bvh.tris[(size_t)h.tri].prim].material];
      const float g = (al.x + al.y + al.z) / 3;
      const float ndl = std::max(0.0f, dot(bvh.tris[(size_t)h.tri].n, sunJit[0]));
      sky += g * q.sky; bnc += g * (q.sun * ndl + q.bounce); lamp += mulv(al, q.lamp);
    }
    const float k = 1.0f / (float)std::max(1, nr - (sphere ? back : 0));
    o.sky = sky * k; o.bounce = bnc * k; o.lamp = lamp * k;
    o.ok = (float)back < 0.3f * (float)nr;
  }

  void run() {
    const std::vector<Texel> tx = texels();
    std::printf("  %zu texels\n", tx.size());
    std::vector<Px> base((size_t)S * S);
    parallel(tx.size(), [&](size_t i) {
      const Texel& t = tx[i];
      Rng r((uint32_t)i);
      Px& q = base[(size_t)t.y * S + t.x];
      q.sun = dot(t.n, sunJit[0]) > 0 ? sunAt(t.p, t.n, 16) : 0;
      q.lamp = lampAt(t.p, t.n, r);
      q.sky = 0.3f; q.ok = true;
    });
    std::printf("  luz directa lista\n"); std::fflush(stdout);
    std::vector<Px> prev = base;
    for (int it = 0; it < 2; ++it) {
      std::vector<Px> cur = base;
      const int nr = it == 0 ? 32 : rays;
      parallel(tx.size(), [&](size_t i) {
        const Texel& t = tx[i];
        Rng r((uint32_t)(i * 7 + 13 + (size_t)it));
        Px& q = cur[(size_t)t.y * S + t.x];
        const float sun = q.sun;
        const Vec3 l = q.lamp;
        gather(t.p, t.n, nr, r, prev, q, false);
        q.sun = sun; q.lamp += l;
      });
      prev.swap(cur);
      std::printf("  rebote %d listo\n", it + 1); std::fflush(stdout);
    }
    px = prev;
    denoise(tx);
    dilate();
    probes();
    save();
  }

  void denoise(const std::vector<Texel>& tx) {  // suavizado 5x5 que respeta la carta, la posición y los bordes de luz
    std::vector<int> own((size_t)S * S, -1);
    for (int i = 0; i < (int)tx.size(); ++i) own[(size_t)tx[(size_t)i].y * S + tx[(size_t)i].x] = i;
    std::vector<int> cid((size_t)S * S, -1);
    for (int i = 0; i < (int)charts.size(); ++i) { const Chart& c = charts[(size_t)i]; for (int y = c.y; y < c.y + c.ph; ++y) for (int x = c.x; x < c.x + c.pw; ++x) cid[(size_t)y * S + x] = i; }
    std::vector<Px> o = px;
    parallel(tx.size(), [&](size_t i) {
      const Texel& t = tx[i];
      const size_t c = (size_t)t.y * S + t.x;
      if (!px[c].ok) return;
      float w = 0, sky = 0, b = 0;
      Vec3 l{0, 0, 0};
      for (int dy = -2; dy <= 2; ++dy) for (int dx = -2; dx <= 2; ++dx) {
        const int x = t.x + dx, y = t.y + dy;
        if (x < 0 || y < 0 || x >= S || y >= S) continue;
        const size_t k = (size_t)y * S + x;
        if (cid[k] != cid[c] || own[k] < 0 || !px[k].ok) continue;
        const float g = std::exp(-(float)(dx * dx + dy * dy) / 3.0f) * std::max(0.05f, dot(t.n, tx[(size_t)own[k]].n));
        w += g; sky += px[k].sky * g; b += px[k].bounce * g; l += px[k].lamp * g;
      }
      if (w > 0) { o[c].sky = sky / w; o[c].bounce = b / w; o[c].lamp = l * (1 / w); }
    });
    px.swap(o);
  }

  void dilate() {  // rellena texels enterrados y márgenes desde sus vecinos de la misma carta
    std::vector<int> cid((size_t)S * S, -1);
    for (int i = 0; i < (int)charts.size(); ++i) { const Chart& c = charts[(size_t)i]; for (int y = c.y; y < c.y + c.ph; ++y) for (int x = c.x; x < c.x + c.pw; ++x) cid[(size_t)y * S + x] = i; }
    for (int it = 0; it < 24; ++it) {
      std::vector<Px> o = px;
      bool any = false;
      for (int y = 0; y < S; ++y) for (int x = 0; x < S; ++x) {
        const size_t c = (size_t)y * S + x;
        if (px[c].ok || cid[c] < 0) continue;
        Px a;
        int n = 0;
        for (int d = 0; d < 9; ++d) {
          const int xx = x + d % 3 - 1, yy = y + d / 3 - 1;
          if (xx < 0 || yy < 0 || xx >= S || yy >= S) continue;
          const size_t k = (size_t)yy * S + xx;
          if (cid[k] != cid[c] || !px[k].ok) continue;
          a.sky += px[k].sky; a.bounce += px[k].bounce; a.sun += px[k].sun; a.lamp += px[k].lamp; ++n;
        }
        if (!n) continue;
        const float q = 1.0f / (float)n;
        a.sky *= q; a.bounce *= q; a.sun *= q; a.lamp = a.lamp * q; a.ok = true;
        o[c] = a; any = true;
      }
      px.swap(o);
      if (!any) break;
    }
  }

  static uint8_t q8(float v) { return (uint8_t)std::lround(clampf(v, 0, 1) * 255.0f); }

  void probes() {
    Vec3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
    for (const Vec3& p : map.navNodes) { lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)}; hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)}; }
    lo = lo - Vec3{4, 0, 4}; hi = hi + Vec3{4, 4, 4};
    lo.y += 0.4f;
    const float cell[3] = {1.6f, 1.2f, 1.6f}, l[3] = {lo.x, lo.y, lo.z}, h[3] = {hi.x, hi.y, hi.z};
    for (int k = 0; k < 3; ++k) { out.org[k] = l[k]; out.cell[k] = cell[k]; out.dim[k] = std::max(1, (int)std::ceil((h[k] - l[k]) / cell[k]) + 1); }
    const size_t n = (size_t)out.dim[0] * out.dim[1] * out.dim[2];
    std::vector<Px> pr(n);
    parallel(n, [&](size_t i) {
      const int x = (int)(i % (size_t)out.dim[0]), z = (int)(i / (size_t)out.dim[0] % (size_t)out.dim[2]), y = (int)(i / (size_t)out.dim[0] / (size_t)out.dim[2]);
      const Vec3 p{l[0] + (float)x * cell[0], l[1] + (float)y * cell[1], l[2] + (float)z * cell[2]};
      Rng r((uint32_t)i * 31 + 5);
      gather(p, {0, 0, 0}, 192, r, px, pr[i], true);
      pr[i].sun = sunAt(p, {0, 0, 0}, 16);
      pr[i].lamp += lampAt(p, {0, 0, 0}, r);
    });
    for (int it = 0; it < 6; ++it) {  // las sondas dentro de paredes toman la media de sus vecinas válidas
      std::vector<Px> o = pr;
      for (size_t i = 0; i < n; ++i) {
        if (pr[i].ok) continue;
        const int c[3] = {(int)(i % (size_t)out.dim[0]), (int)(i / (size_t)out.dim[0] / (size_t)out.dim[2]), (int)(i / (size_t)out.dim[0] % (size_t)out.dim[2])};
        Px a;
        int k = 0;
        for (int d = 0; d < 6; ++d) {
          int q[3] = {c[0], c[1], c[2]};
          q[d / 2] += d % 2 ? 1 : -1;
          if (q[d / 2] < 0 || q[d / 2] >= out.dim[d / 2]) continue;
          const Px& s = pr[((size_t)q[1] * out.dim[2] + q[2]) * out.dim[0] + q[0]];
          if (!s.ok) continue;
          a.sky += s.sky; a.bounce += s.bounce; a.sun += s.sun; a.lamp += s.lamp; ++k;
        }
        if (!k) continue;
        const float f = 1.0f / (float)k;
        a.sky *= f; a.bounce *= f; a.sun *= f; a.lamp = a.lamp * f; a.ok = true;
        o[i] = a;
      }
      pr.swap(o);
    }
    out.probes.resize(n * 6);
    for (size_t i = 0; i < n; ++i) {
      uint8_t* o = &out.probes[i * 6];
      o[0] = q8(pr[i].sky); o[1] = q8(std::sqrt(pr[i].bounce)); o[2] = q8(pr[i].sun);
      o[3] = q8(std::sqrt(pr[i].lamp.x / kLampRange)); o[4] = q8(std::sqrt(pr[i].lamp.y / kLampRange)); o[5] = q8(std::sqrt(pr[i].lamp.z / kLampRange));
    }
    std::printf("  %zu sondas (%dx%dx%d)\n", n, out.dim[0], out.dim[1], out.dim[2]);
  }

  std::string dir;
  void save() {
    std::vector<uint8_t> a((size_t)S * S * 3), b((size_t)(S / 2) * (S / 2) * 3);
    for (size_t i = 0; i < px.size(); ++i) { a[i * 3] = q8(px[i].sky); a[i * 3 + 1] = q8(std::sqrt(px[i].bounce)); a[i * 3 + 2] = q8(px[i].sun); }
    for (int y = 0; y < S / 2; ++y) for (int x = 0; x < S / 2; ++x) {
      Vec3 s{0, 0, 0};
      int n = 0;
      for (int k = 0; k < 4; ++k) { const Px& q = px[(size_t)(y * 2 + k / 2) * S + (size_t)(x * 2 + k % 2)]; if (q.ok) { s += q.lamp; ++n; } }
      if (n) s = s * (1.0f / (float)n);
      uint8_t* o = &b[((size_t)y * (S / 2) + x) * 3];
      o[0] = q8(std::sqrt(s.x / kLampRange)); o[1] = q8(std::sqrt(s.y / kLampRange)); o[2] = q8(std::sqrt(s.z / kLampRange));
    }
    const std::string base = dir + "/native/light/" + id;
    stbi_write_jpg((base + "_a.jpg").c_str(), S, S, 3, a.data(), 93);
    stbi_write_jpg((base + "_b.jpg").c_str(), S / 2, S / 2, 3, b.data(), 93);
    const std::vector<uint8_t> f = lightEncode(out);
    if (FILE* fp = std::fopen((base + ".lit").c_str(), "wb")) { std::fwrite(f.data(), 1, f.size(), fp); std::fclose(fp); }
  }
};

}  // namespace

int main(int argc, char** argv) {
  std::string dir = ARENA_DATA_DIR;
  std::vector<std::string> ids;
  bool fast = false;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == "--data" && i + 1 < argc) dir = argv[++i];
    else if (a == "--fast") fast = true;
    else ids.push_back(a);
  }
  if (ids.empty()) { std::fprintf(stderr, "Uso: arena_bake [--data dir] [--fast] mapa...\n"); return 2; }
  assetSetBaseDir(dir);
  for (const std::string& id : ids) {
    std::printf("[bake] %s\n", id.c_str()); std::fflush(stdout);
    Baker b;
    b.id = id; b.dir = dir;
    if (fast) { b.rays = 48; }
    std::string err;
    if (!b.load(err)) { std::fprintf(stderr, "Error en %s: %s\n", id.c_str(), err.c_str()); return 1; }
    b.prepare();
    b.run();
  }
  return 0;
}
