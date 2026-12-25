#include "lightdata.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "assets.h"

namespace av {

namespace {
constexpr uint32_t kMagic = 0x314C5641;  // "AVL1"

struct Reader {
  const std::vector<uint8_t>& b;
  size_t p = 0;
  bool ok = true;
  void raw(void* d, size_t n) { if (!ok || n > b.size() - p) { ok = false; return; } std::memcpy(d, b.data() + p, n); p += n; }
  uint32_t u32() { uint32_t v = 0; raw(&v, 4); return v; }
  template <class T> void vec(std::vector<T>& v, size_t n) {
    if (!ok || n > (b.size() - p) / sizeof(T)) { ok = false; return; }
    v.resize(n);
    if (n) raw(v.data(), n * sizeof(T));
  }
};
void put(std::vector<uint8_t>& o, const void* d, size_t n) { const uint8_t* q = (const uint8_t*)d; o.insert(o.end(), q, q + n); }
void put32(std::vector<uint8_t>& o, uint32_t v) { put(o, &v, 4); }

void bounds(const GltfPrim& p, float lo[3], float hi[3]) {
  for (int k = 0; k < 3; ++k) { lo[k] = 1e9f; hi[k] = -1e9f; }
  for (size_t i = 0; i < p.pos.size(); ++i) { lo[i % 3] = std::min(lo[i % 3], p.pos[i]); hi[i % 3] = std::max(hi[i % 3], p.pos[i]); }
}
}  // namespace

std::vector<uint8_t> lightEncode(const LightData& d) {
  std::vector<uint8_t> o;
  put32(o, kMagic); put32(o, (uint32_t)d.prims.size());
  for (const LightPrim& p : d.prims) {
    put(o, p.lo, 12); put(o, p.hi, 12); put32(o, p.srcVerts); put32(o, p.srcIdx);
    put32(o, (uint32_t)p.remap.size()); put32(o, (uint32_t)p.idx.size());
    put(o, p.remap.data(), p.remap.size() * 4); put(o, p.uv.data(), p.uv.size() * 2); put(o, p.idx.data(), p.idx.size() * 4);
  }
  put(o, d.org, 12); put(o, d.cell, 12); put(o, d.dim, 12);
  put(o, d.probes.data(), d.probes.size());
  return o;
}

bool lightDecode(const std::vector<uint8_t>& file, LightData& out) {
  out = LightData{};
  Reader r{file};
  if (r.u32() != kMagic) return false;
  const uint32_t n = r.u32();
  if (n > 100000) return false;
  for (uint32_t i = 0; i < n && r.ok; ++i) {
    LightPrim p;
    r.raw(p.lo, 12); r.raw(p.hi, 12); p.srcVerts = r.u32(); p.srcIdx = r.u32();
    const uint32_t nv = r.u32(), ni = r.u32();
    r.vec(p.remap, nv); r.vec(p.uv, (size_t)nv * 2); r.vec(p.idx, ni);
    for (uint32_t v : p.remap) if (v >= p.srcVerts) r.ok = false;
    for (uint32_t v : p.idx) if (v >= nv) r.ok = false;
    out.prims.push_back(std::move(p));
  }
  r.raw(out.org, 12); r.raw(out.cell, 12); r.raw(out.dim, 12);
  for (int k = 0; k < 3; ++k) if (out.dim[k] < 1 || out.dim[k] > 512) r.ok = false;
  if (r.ok) r.vec(out.probes, (size_t)out.dim[0] * out.dim[1] * out.dim[2] * 6);
  if (!r.ok) { out = LightData{}; return false; }
  return true;
}

bool lightMatches(const LightData& d, const GltfScene& scene) {
  if (d.prims.size() != scene.prims.size()) return false;
  for (size_t i = 0; i < d.prims.size(); ++i) {
    const LightPrim& a = d.prims[i];
    const GltfPrim& b = scene.prims[i];
    if (a.srcVerts != b.pos.size() / 3 || a.srcIdx != b.idx.size()) return false;
    if (b.pos.empty()) continue;
    float lo[3], hi[3];
    bounds(b, lo, hi);
    for (int k = 0; k < 3; ++k) if (std::fabs(lo[k] - a.lo[k]) > 0.01f || std::fabs(hi[k] - a.hi[k]) > 0.01f) return false;
  }
  return true;
}

bool lightLoad(const std::string& id, const GltfScene& scene, LightData& out) {
  out = LightData{};
  std::vector<uint8_t> f;
  if (!assetRead("native/light/" + id + ".lit", f)) return false;
  if (lightDecode(f, out) && lightMatches(out, scene)) return true;
  out = LightData{};
  return false;
}

ProbeSample LightData::sample(const Vec3& p) const {
  ProbeSample s;
  if (probes.empty()) return s;
  const float q[3] = {p.x, p.y, p.z};
  int i0[3], i1[3];
  float f[3];
  for (int k = 0; k < 3; ++k) {
    const float t = clampf((q[k] - org[k]) / cell[k], 0.0f, (float)(dim[k] - 1));
    i0[k] = (int)t; i1[k] = std::min(i0[k] + 1, dim[k] - 1); f[k] = t - (float)i0[k];
  }
  float v[6] = {0, 0, 0, 0, 0, 0};
  for (int c = 0; c < 8; ++c) {
    const int x = c & 1 ? i1[0] : i0[0], y = c & 2 ? i1[1] : i0[1], z = c & 4 ? i1[2] : i0[2];
    const float w = (c & 1 ? f[0] : 1 - f[0]) * (c & 2 ? f[1] : 1 - f[1]) * (c & 4 ? f[2] : 1 - f[2]);
    const uint8_t* b = &probes[((size_t)(y * dim[2] + z) * (size_t)dim[0] + (size_t)x) * 6];
    for (int k = 0; k < 6; ++k) v[k] += w * (float)b[k] / 255.0f;
  }
  s.sky = v[0]; s.bounce = v[1] * v[1]; s.sun = v[2];
  s.lamp = {v[3] * v[3] * kLampRange, v[4] * v[4] * kLampRange, v[5] * v[5] * kLampRange};
  return s;
}

bool matGlows(const MapMat& m) {
  const float e = std::max(m.emit.x, std::max(m.emit.y, m.emit.z)), b = std::max(m.base.x, std::max(m.base.y, m.base.z));
  return e > 0.02f && (m.unlit || e > b);
}

}  // namespace av
