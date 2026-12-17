#include "collision.h"

#include <algorithm>
#include <cmath>

namespace av {

static Vec3 closestPointTriangle(const Vec3& p, const Vec3& a, const Vec3& b, const Vec3& c) {
  Vec3 ab = b - a, ac = c - a, ap = p - a;
  float d1 = dot(ab, ap), d2 = dot(ac, ap);
  if (d1 <= 0 && d2 <= 0) return a;
  Vec3 bp = p - b;
  float d3 = dot(ab, bp), d4 = dot(ac, bp);
  if (d3 >= 0 && d4 <= d3) return b;
  float vc = d1 * d4 - d3 * d2;
  if (vc <= 0 && d1 >= 0 && d3 <= 0) return a + ab * (d1 / (d1 - d3));
  Vec3 cp = p - c;
  float d5 = dot(ab, cp), d6 = dot(ac, cp);
  if (d6 >= 0 && d5 <= d6) return c;
  float vb = d5 * d2 - d1 * d6;
  if (vb <= 0 && d2 >= 0 && d6 <= 0) return a + ac * (d2 / (d2 - d6));
  float va = d3 * d6 - d5 * d4;
  if (va <= 0 && (d4 - d3) >= 0 && (d5 - d6) >= 0) return b + (c - b) * ((d4 - d3) / ((d4 - d3) + (d5 - d6)));
  float denom = 1.0f / (va + vb + vc);
  return a + ab * (vb * denom) + ac * (vc * denom);
}

void CollisionWorld::build(const GltfScene& scene, float cellSize) {
  tris_.clear(); metal_.clear();
  for (const GltfPrim& p : scene.prims) {
    if (!p.collision) continue;
    uint8_t metal = 0;
    if (p.material >= 0 && (size_t)p.material < scene.materials.size()) {
      const std::string& nm = scene.materials[(size_t)p.material].name;
      for (const char* key : {"Metal", "Rib", "Trim", "Ring", "Core"}) if (nm.find(key) != std::string::npos) metal = 1;
    }
    for (size_t k = 0; k + 2 < p.idx.size(); k += 3) {
      metal_.push_back(metal);
      for (int v = 0; v < 3; ++v)
        for (int c = 0; c < 3; ++c) tris_.push_back(p.pos[p.idx[k + v] * 3 + c]);
    }
  }
  const size_t n = tris_.size() / 9;
  cell_ = cellSize;
  if (!n) { nx_ = nz_ = 0; cellStart_.assign(1, 0); cellTris_.clear(); stamp_.clear(); return; }
  float maxX = -1e30f, maxZ = -1e30f;
  minX_ = 1e30f; minZ_ = 1e30f;
  for (size_t i = 0; i < n; ++i)
    for (int v = 0; v < 3; ++v) {
      float x = tris_[i * 9 + v * 3], z = tris_[i * 9 + v * 3 + 2];
      minX_ = std::min(minX_, x); maxX = std::max(maxX, x); minZ_ = std::min(minZ_, z); maxZ = std::max(maxZ, z);
    }
  minX_ -= 1; minZ_ -= 1; maxX += 1; maxZ += 1;
  nx_ = std::max(1, (int)std::ceil((maxX - minX_) / cell_));
  nz_ = std::max(1, (int)std::ceil((maxZ - minZ_) / cell_));
  const size_t cells = (size_t)nx_ * nz_;
  std::vector<uint32_t> counts(cells + 1, 0);
  auto range = [&](size_t i, int& x0, int& x1, int& z0, int& z1) {
    float lx = 1e30f, hx = -1e30f, lz = 1e30f, hz = -1e30f;
    for (int v = 0; v < 3; ++v) {
      float x = tris_[i * 9 + v * 3], z = tris_[i * 9 + v * 3 + 2];
      lx = std::min(lx, x); hx = std::max(hx, x); lz = std::min(lz, z); hz = std::max(hz, z);
    }
    x0 = std::clamp((int)((lx - minX_) / cell_), 0, nx_ - 1); x1 = std::clamp((int)((hx - minX_) / cell_), 0, nx_ - 1);
    z0 = std::clamp((int)((lz - minZ_) / cell_), 0, nz_ - 1); z1 = std::clamp((int)((hz - minZ_) / cell_), 0, nz_ - 1);
  };
  for (size_t i = 0; i < n; ++i) {
    int x0, x1, z0, z1; range(i, x0, x1, z0, z1);
    for (int z = z0; z <= z1; ++z) for (int x = x0; x <= x1; ++x) counts[(size_t)z * nx_ + x + 1]++;
  }
  for (size_t c = 0; c < cells; ++c) counts[c + 1] += counts[c];
  cellStart_ = counts;
  cellTris_.assign(counts[cells], 0);
  std::vector<uint32_t> fill(counts.begin(), counts.end() - 1);
  for (size_t i = 0; i < n; ++i) {
    int x0, x1, z0, z1; range(i, x0, x1, z0, z1);
    for (int z = z0; z <= z1; ++z) for (int x = x0; x <= x1; ++x) cellTris_[fill[(size_t)z * nx_ + x]++] = (uint32_t)i;
  }
  stamp_.assign(n, 0);
  stampId_ = 0;
}

int CollisionWorld::pushOutSphere(Vec3& c, float r, Vec3* normals, int maxN) const {
  if (stamp_.empty()) return 0;
  int x0 = std::clamp((int)((c.x - r - minX_) / cell_), 0, nx_ - 1), x1 = std::clamp((int)((c.x + r - minX_) / cell_), 0, nx_ - 1);
  int z0 = std::clamp((int)((c.z - r - minZ_) / cell_), 0, nz_ - 1), z1 = std::clamp((int)((c.z + r - minZ_) / cell_), 0, nz_ - 1);
  if (++stampId_ == 0) { std::fill(stamp_.begin(), stamp_.end(), 0); stampId_ = 1; }
  int hits = 0;
  for (int z = z0; z <= z1; ++z)
    for (int x = x0; x <= x1; ++x) {
      size_t cell = (size_t)z * nx_ + x;
      for (uint32_t k = cellStart_[cell]; k < cellStart_[cell + 1]; ++k) {
        uint32_t t = cellTris_[k];
        if (stamp_[t] == stampId_) continue;
        stamp_[t] = stampId_;
        const float* f = &tris_[(size_t)t * 9];
        Vec3 a{f[0], f[1], f[2]}, b{f[3], f[4], f[5]}, cc{f[6], f[7], f[8]};
        Vec3 q = closestPointTriangle(c, a, b, cc);
        Vec3 d = c - q;
        float d2 = dot(d, d);
        if (d2 >= r * r) continue;
        Vec3 n;
        float dist = std::sqrt(d2);
        if (dist > 1e-5f) n = d * (1.0f / dist);
        else { n = normalize(cross(b - a, cc - a)); dist = 0; }
        c += n * (r - dist);
        if (normals && hits < maxN) normals[hits] = n;
        ++hits;
      }
    }
  return hits;
}

float CollisionWorld::hitTri(size_t i, const Vec3& o, const Vec3& dir) const {
  const float* f = &tris_[i * 9];
  Vec3 a{f[0], f[1], f[2]}, e1 = Vec3{f[3], f[4], f[5]} - a, e2 = Vec3{f[6], f[7], f[8]} - a;
  Vec3 p = cross(dir, e2);
  float det = dot(e1, p);
  if (std::fabs(det) < 1e-9f) return -1;
  float inv = 1.0f / det;
  Vec3 t = o - a;
  float u = dot(t, p) * inv;
  if (u < 0 || u > 1) return -1;
  Vec3 q = cross(t, e1);
  float v = dot(dir, q) * inv;
  if (v < 0 || u + v > 1) return -1;
  float s = dot(e2, q) * inv;
  return s > 1e-4f ? s : -1;
}

float CollisionWorld::raycastBrute(const Vec3& o, const Vec3& dir, float maxDist) const {
  float best = maxDist;
  bool hit = false;
  const size_t n = tris_.size() / 9;
  for (size_t i = 0; i < n; ++i) {
    float s = hitTri(i, o, dir);
    if (s > 0 && s < best) { best = s; hit = true; }
  }
  return hit ? best : -1.0f;
}

bool CollisionWorld::raycast(const Vec3& o, const Vec3& dir, float maxDist, float& dist, Vec3& normal) const {
  if (stamp_.empty()) return false;
  // Recorte del rayo contra la caja de la rejilla en XZ.
  const float gx0 = minX_, gz0 = minZ_, gx1 = minX_ + nx_ * cell_, gz1 = minZ_ + nz_ * cell_;
  float t0 = 0, t1 = maxDist;
  const float oo[2] = {o.x, o.z}, dd[2] = {dir.x, dir.z}, lo[2] = {gx0, gz0}, hi[2] = {gx1, gz1};
  for (int a = 0; a < 2; ++a) {
    if (std::fabs(dd[a]) < 1e-9f) { if (oo[a] < lo[a] || oo[a] > hi[a]) return false; continue; }
    float ta = (lo[a] - oo[a]) / dd[a], tb = (hi[a] - oo[a]) / dd[a];
    if (ta > tb) std::swap(ta, tb);
    t0 = std::max(t0, ta); t1 = std::min(t1, tb);
    if (t0 > t1) return false;
  }
  // DDA (Amanatides-Woo). Se arranca un poco dentro de la caja.
  const float ts = t0 + 1e-4f;
  int cx = std::clamp((int)std::floor((o.x + dir.x * ts - minX_) / cell_), 0, nx_ - 1);
  int cz = std::clamp((int)std::floor((o.z + dir.z * ts - minZ_) / cell_), 0, nz_ - 1);
  const int stepX = dir.x > 0 ? 1 : -1, stepZ = dir.z > 0 ? 1 : -1;
  const float inf = 1e30f;
  float tMaxX = std::fabs(dir.x) < 1e-9f ? inf : ((minX_ + (cx + (stepX > 0 ? 1 : 0)) * cell_) - o.x) / dir.x;
  float tMaxZ = std::fabs(dir.z) < 1e-9f ? inf : ((minZ_ + (cz + (stepZ > 0 ? 1 : 0)) * cell_) - o.z) / dir.z;
  const float tDX = std::fabs(dir.x) < 1e-9f ? inf : cell_ / std::fabs(dir.x), tDZ = std::fabs(dir.z) < 1e-9f ? inf : cell_ / std::fabs(dir.z);
  if (++stampId_ == 0) { std::fill(stamp_.begin(), stamp_.end(), 0); stampId_ = 1; }
  float best = t1;
  long bestTri = -1;
  while (true) {
    const size_t cell = (size_t)cz * nx_ + cx;
    for (uint32_t k = cellStart_[cell]; k < cellStart_[cell + 1]; ++k) {
      uint32_t t = cellTris_[k];
      if (stamp_[t] == stampId_) continue;
      stamp_[t] = stampId_;
      float s = hitTri(t, o, dir);
      if (s > 0 && s < best) { best = s; bestTri = (long)t; }
    }
    const float tExit = std::min(tMaxX, tMaxZ);
    if (bestTri >= 0 && best <= tExit) break;  // el impacto está dentro de esta celda: nada más cercano en las siguientes
    if (tExit > t1) break;
    if (tMaxX < tMaxZ) { cx += stepX; tMaxX += tDX; if (cx < 0 || cx >= nx_) break; }
    else { cz += stepZ; tMaxZ += tDZ; if (cz < 0 || cz >= nz_) break; }
  }
  if (bestTri < 0) return false;
  const float* f = &tris_[(size_t)bestTri * 9];
  Vec3 a{f[0], f[1], f[2]}, b{f[3], f[4], f[5]}, c{f[6], f[7], f[8]};
  Vec3 n = normalize(cross(b - a, c - a));
  if (dot(n, dir) > 0) n = n * -1.0f;
  dist = best; normal = n;
  lastMetal_ = (size_t)bestTri < metal_.size() && metal_[(size_t)bestTri] != 0;
  return true;
}

float CollisionWorld::raycast(const Vec3& o, const Vec3& dir, float maxDist) const {
  float d;
  Vec3 n;
  return raycast(o, dir, maxDist, d, n) ? d : -1.0f;
}

}  // namespace av
