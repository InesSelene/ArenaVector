#include "nav.h"

#include <algorithm>
#include <cmath>

namespace av {

float NavGraph::ground(float x, float y, float z) const {
  const float d = w_->raycast({x, y + 1.0f, z}, {0, -1, 0}, 2.4f);
  return d < 0 ? -1e9f : y + 1.0f - d;
}

bool NavGraph::blocked(const Vec3& o, const Vec3& d, float len) const { return w_->raycast(o, d, len) >= 0; }

bool NavGraph::nodeOk(const Vec3& n) const {
  const float g = ground(n.x, n.y, n.z);
  if (g < -1e8f || std::fabs(g - n.y) > 0.45f) return false;
  {  // el punto no debe quedar dentro de un sólido: un rayo desde arriba no puede chocar por encima del suelo del nodo
    const float d = w_->raycast({n.x, n.y + 1.85f, n.z}, {0, -1, 0}, 2.25f);
    if (d >= 0 && n.y + 1.85f - d > n.y + 0.45f) return false;
  }
  if (blocked({n.x, n.y + 0.2f, n.z}, {0, 1, 0}, 1.7f)) return false;
  static const float dirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
  for (auto& d : dirs) if (blocked({n.x, n.y + 0.5f, n.z}, {d[0], 0, d[1]}, 0.5f)) return false;
  return true;
}

bool NavGraph::edgeOk(const Vec3& a, const Vec3& b) const {
  const float dx = b.x - a.x, dz = b.z - a.z, dy = b.y - a.y, L = std::sqrt(dx * dx + dz * dz);
  if (L < 0.5f) return false;
  const float ux = dx / L, uz = dz / L, px = -uz * 0.38f, pz = ux * 0.38f;
  const float slope = dy / L;
  const bool flat = a.y == 0 && b.y == 0;
  if (std::fabs(slope) > 0.55f) return false;
  // obstáculos a la altura de la rodilla y del pecho, con ancho de cuerpo
  const float L3 = std::sqrt(L * L + dy * dy);
  const Vec3 s{dx / L3, dy / L3, dz / L3};  // los rayos siguen la pendiente
  for (float h : {0.5f, 1.4f})
    for (int o = -1; o <= 1; ++o)
      if (blocked({a.x + px * (float)o, a.y + h, a.z + pz * (float)o}, s, L3)) return false;
  if (flat && !hazard_) return true;
  // suelo continuo y a la altura esperada (rampas, puentes)
  for (float d = 1; d < L; d += flat ? 1.5f : 1.0f) {
    const float t = d / L, y = a.y + dy * t, g = ground(a.x + dx * t, y, a.z + dz * t);
    if (g < -1e8f || std::fabs(g - y) > 0.5f) return false;
  }
  return true;
}

bool NavGraph::shortcutExists(int a, int b, float d) const {
  for (int m : adj_[(size_t)a]) {
    const auto& am = adj_[(size_t)m];
    if (std::find(am.begin(), am.end(), b) != am.end()) return true;
    if (m != b && dist(m, b) + dist(a, m) < d * 1.2f)
      for (int q : am) { const auto& aq = adj_[(size_t)q]; if (std::find(aq.begin(), aq.end(), b) != aq.end()) return true; }
  }
  return false;
}

int NavGraph::nearest(const Vec3& p, float maxD) const {
  int best = -1;
  float bd = maxD;
  for (int i = 0; i < (int)nodes_.size(); ++i) {
    if (off_[(size_t)i]) continue;
    const Vec3& n = nodes_[(size_t)i];
    const float d = std::hypot(n.x - p.x, n.z - p.z) + std::fabs(n.y - p.y) * 2.5f;
    if (d < bd) { bd = d; best = i; }
  }
  return best;
}

void NavGraph::build(const MapData& map, const CollisionWorld& world) {
  w_ = &world;
  hazard_ = map.killY > -1e8f;
  nodes_.clear(); adj_.clear(); pickNode_.clear();
  dropped_ = edges_ = comps_ = 0;
  // nodos a mano + puntos de armas (para ir a recogerlas)
  std::vector<Vec3> cand = map.navNodes;
  for (const MapPick& p : map.picks) {
    bool dup = false;
    for (const Vec3& n : cand) if (n.x == p.pos.x && n.y == p.pos.y && n.z == p.pos.z) { dup = true; break; }
    if (!dup) cand.push_back(p.pos);
  }
  for (const Vec3& n : cand) { if (nodeOk(n)) nodes_.push_back(n); else ++dropped_; }
  const size_t N = nodes_.size();
  adj_.assign(N, {});
  off_.assign(N, 0);
  for (const MapPick& p : map.picks) {
    int j = -1;
    for (size_t i = 0; i < N; ++i) if (nodes_[i].x == p.pos.x && nodes_[i].y == p.pos.y && nodes_[i].z == p.pos.z) { j = (int)i; break; }
    pickNode_.push_back(j);
  }
  struct Pair { int a, b; float d; };
  std::vector<Pair> pairs;
  for (size_t a = 0; a < N; ++a)
    for (size_t b = a + 1; b < N; ++b) {
      const float d = std::hypot(nodes_[a].x - nodes_[b].x, nodes_[a].z - nodes_[b].z);
      if (d <= 13.5f && std::fabs(nodes_[a].y - nodes_[b].y) <= 4) pairs.push_back({(int)a, (int)b, d});
    }
  std::stable_sort(pairs.begin(), pairs.end(), [](const Pair& x, const Pair& y) { return x.d < y.d; });
  for (const Pair& p : pairs) {
    if (p.d > 7 && shortcutExists(p.a, p.b, p.d)) continue;  // evita aristas largas redundantes
    if (edgeOk(nodes_[(size_t)p.a], nodes_[(size_t)p.b])) { adj_[(size_t)p.a].push_back(p.b); adj_[(size_t)p.b].push_back(p.a); ++edges_; }
  }
  addSpecial(map);
  diagnose();
  g_.assign(N, 0); f_.assign(N, 0); from_.assign(N, -1); state_.assign(N, 0); open_.reserve(N);
}

void NavGraph::addSpecial(const MapData& map) {
  // plataformas de salto -> cima de la torre (un solo sentido) y bajada por el lado abierto
  for (const MapPad& p : map.pads) {
    const float sg = p.vel.z > 0 ? 1.0f : -1.0f;  // (en mundo nativo la z va invertida respecto a la web)
    const int top = nearest({p.pos.x, 5.5f, p.pos.z + sg * 6.4f}, 4), pad = nearest({p.pos.x, 0, p.pos.z}, 3);
    if (top < 0 || pad < 0 || nodes_[(size_t)top].y < 5) continue;
    adj_[(size_t)pad].push_back(top);
    const int gnd = nearest({nodes_[(size_t)top].x, 0, nodes_[(size_t)top].z - sg * 4.8f}, 6);
    if (gnd >= 0 && gnd != pad && nodes_[(size_t)gnd].y == 0) adj_[(size_t)top].push_back(gnd);
  }
  // saltos al vacío (bajar de una plataforma a otra más baja), un solo sentido
  for (const auto& l : map.links) {
    const int i = nearest(l.first, 2.5f), j = nearest(l.second, 2.5f);
    if (i >= 0 && j >= 0 && i != j && std::find(adj_[(size_t)i].begin(), adj_[(size_t)i].end(), j) == adj_[(size_t)i].end()) adj_[(size_t)i].push_back(j);
  }
}

void NavGraph::diagnose() {
  const size_t n = nodes_.size();
  std::vector<std::vector<int>> und(n);
  for (size_t a = 0; a < n; ++a) for (int b : adj_[a]) { und[a].push_back(b); und[(size_t)b].push_back((int)a); }
  std::vector<int> comp(n, -1), sizes;
  for (size_t s = 0; s < n; ++s) {
    if (comp[s] >= 0) continue;
    std::vector<int> q{(int)s};
    comp[s] = (int)sizes.size();
    int c = 0;
    while (!q.empty()) {
      const int x = q.back(); q.pop_back(); ++c;
      for (int y : und[(size_t)x]) if (comp[(size_t)y] < 0) { comp[(size_t)y] = comp[s]; q.push_back(y); }
    }
    sizes.push_back(c);
  }
  int main = 0;
  for (size_t i = 0; i < sizes.size(); ++i) if (sizes[i] > sizes[(size_t)main]) main = (int)i;
  comps_ = (int)sizes.size();
  for (size_t i = 0; i < n; ++i) off_[i] = comp[i] != main;  // los aislados no se usan como destino
}

int NavGraph::path(int a, int b, int* out, int maxLen) const {
  const int N = (int)nodes_.size();
  if (a < 0 || b < 0 || a >= N || b >= N || maxLen < 1) return 0;
  if (a == b) { out[0] = a; return 1; }
  std::fill(state_.begin(), state_.end(), (char)0);
  open_.clear();
  g_[(size_t)a] = 0; f_[(size_t)a] = dist(a, b); from_[(size_t)a] = -1; state_[(size_t)a] = 1;
  open_.push_back(a);
  while (!open_.empty()) {
    size_t bi = 0;
    for (size_t i = 1; i < open_.size(); ++i) if (f_[(size_t)open_[i]] < f_[(size_t)open_[bi]]) bi = i;
    const int cur = open_[bi];
    open_[bi] = open_.back(); open_.pop_back();
    if (cur == b) {
      int len = 0;
      for (int c = cur; c >= 0; c = from_[(size_t)c]) ++len;
      if (len > maxLen) return 0;
      int k = len;
      for (int c = cur; c >= 0; c = from_[(size_t)c]) out[--k] = c;
      return len;
    }
    state_[(size_t)cur] = 2;
    for (int nb : adj_[(size_t)cur]) {
      if (state_[(size_t)nb] == 2) continue;
      const float ng = g_[(size_t)cur] + dist(cur, nb) + (nodes_[(size_t)nb].y - nodes_[(size_t)cur].y > 0 ? 0.5f : 0.0f);
      if (state_[(size_t)nb] == 0 || ng < g_[(size_t)nb]) {
        g_[(size_t)nb] = ng; from_[(size_t)nb] = cur; f_[(size_t)nb] = ng + dist(nb, b);
        if (state_[(size_t)nb] == 0) { state_[(size_t)nb] = 1; open_.push_back(nb); }
      }
    }
  }
  return 0;
}

int NavGraph::reach(int a) const {
  std::vector<char> seen(nodes_.size(), 0);
  std::vector<int> q{a};
  seen[(size_t)a] = 1;
  int n = 1;
  while (!q.empty()) {
    const int c = q.back(); q.pop_back();
    for (int x : adj_[(size_t)c]) if (!seen[(size_t)x]) { seen[(size_t)x] = 1; ++n; q.push_back(x); }
  }
  return n;
}

}  // namespace av
