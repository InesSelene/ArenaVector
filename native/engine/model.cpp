#include "model.h"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <tuple>

#include <nlohmann/json.hpp>

#include "assets.h"
#include "cgltf.h"

namespace av {

static float toGammaF(float c) { return std::pow(c < 0 ? 0.0f : c, 1.0f / 2.2f); }
static int8_t q8(float f) { const float v = f * 127.0f; return (int8_t)(v < -127 ? -127 : (v > 127 ? 127 : std::lround(v))); }

/* ---------- armas ---------- */

bool loadWeaponModel(const std::string& key, WeaponModel& out, std::string& err) { return loadGlbModel("weapons/" + key + ".glb", key, out, err); }

bool loadGlbModel(const std::string& rel, const std::string& key, WeaponModel& out, std::string& err) {
  std::vector<uint8_t> bytes;
  if (!assetRead(rel, bytes)) { err = "no se encuentra " + rel; return false; }
  cgltf_options opt{};
  cgltf_data* g = nullptr;
  if (cgltf_parse(&opt, bytes.data(), bytes.size(), &g) != cgltf_result_success) { err = "glb de arma no válido: " + key; return false; }
  if (cgltf_load_buffers(&opt, g, nullptr) != cgltf_result_success) { cgltf_free(g); err = "búferes del arma: " + key; return false; }
  out = WeaponModel{};
  out.key = key;
  // paleta: una entrada por material (máx. 8)
  const int nm = (int)g->materials_count < 8 ? (int)g->materials_count : 8;
  for (int i = 0; i < nm; ++i) {
    const cgltf_material& m = g->materials[i];
    ModelPal& p = out.pal[i];
    const bool unlit = m.unlit != 0;
    if (unlit || (m.emissive_factor[0] + m.emissive_factor[1] + m.emissive_factor[2]) > 0.01f) {
      p.r = m.emissive_factor[0]; p.g = m.emissive_factor[1]; p.b = m.emissive_factor[2]; p.emit = 1.0f;  // emisivo: ya en gamma (la web lo declara con em:)
    } else if (m.has_pbr_metallic_roughness) {
      const float* c = m.pbr_metallic_roughness.base_color_factor;
      p.r = toGammaF(c[0]); p.g = toGammaF(c[1]); p.b = toGammaF(c[2]);
    }
    if (m.name) { out.palName[i] = m.name; if (std::strcmp(m.name, "tcPrev") == 0) out.teamSlot = i; }
  }
  out.palN = nm;
  auto boneOf = [](const cgltf_node* n) {
    for (; n; n = n->parent) {
      if (!n->name) continue;
      if (!std::strcmp(n->name, "mag")) return (int)WeaponModel::Mag;
      if (!std::strcmp(n->name, "bolt")) return (int)WeaponModel::Bolt;
      if (!std::strcmp(n->name, "slide")) return (int)WeaponModel::Slide;
    }
    return (int)WeaponModel::Fixed;
  };
  for (cgltf_size ni = 0; ni < g->nodes_count; ++ni) {
    const cgltf_node& n = g->nodes[ni];
    if (n.name) {
      float w[16];
      cgltf_node_transform_world(&n, w);
      const Vec3 p{w[12], w[13], w[14]};
      if (!std::strcmp(n.name, "muzzle")) out.muzzle = p;
      else if (!std::strcmp(n.name, "grip")) out.grip = p;
      else if (!std::strcmp(n.name, "fore")) out.fore = p;
      else if (!std::strcmp(n.name, "charge")) out.charge = p;
      else if (!std::strcmp(n.name, "optic_eye")) out.eye = p;
      else if (!std::strcmp(n.name, "mag")) { out.magRest = p; out.hasMag = true; }
      else if (!std::strcmp(n.name, "bolt")) out.hasBolt = true;
      else if (!std::strcmp(n.name, "slide")) out.hasSlide = true;
    }
    if (!n.mesh) continue;
    float w[16];
    cgltf_node_transform_world(&n, w);
    const int bone = boneOf(&n);
    for (cgltf_size pi = 0; pi < n.mesh->primitives_count; ++pi) {
      const cgltf_primitive& p = n.mesh->primitives[pi];
      if (p.type != cgltf_primitive_type_triangles || !p.indices) continue;
      const cgltf_accessor *apos = nullptr, *anrm = nullptr;
      for (cgltf_size a = 0; a < p.attributes_count; ++a) {
        if (p.attributes[a].type == cgltf_attribute_type_position) apos = p.attributes[a].data;
        else if (p.attributes[a].type == cgltf_attribute_type_normal) anrm = p.attributes[a].data;
      }
      if (!apos) continue;
      const int slot = p.material ? (int)(p.material - g->materials) : 0;
      const size_t nv = apos->count, base = out.v.size();
      std::vector<float> pos(nv * 3), nrm(nv * 3, 0.0f);
      cgltf_accessor_unpack_floats(apos, pos.data(), nv * 3);
      if (anrm && anrm->count == nv) cgltf_accessor_unpack_floats(anrm, nrm.data(), nv * 3);
      for (size_t i = 0; i < nv; ++i) {
        const float x = pos[i * 3], y = pos[i * 3 + 1], z = pos[i * 3 + 2], nx = nrm[i * 3], ny = nrm[i * 3 + 1], nz = nrm[i * 3 + 2];
        ModelVert mv{};
        mv.x = w[0] * x + w[4] * y + w[8] * z + w[12];
        mv.y = w[1] * x + w[5] * y + w[9] * z + w[13];
        mv.z = w[2] * x + w[6] * y + w[10] * z + w[14];
        const Vec3 nn = normalize({w[0] * nx + w[4] * ny + w[8] * nz, w[1] * nx + w[5] * ny + w[9] * nz, w[2] * nx + w[6] * ny + w[10] * nz});
        mv.nx = q8(nn.x); mv.ny = q8(nn.y); mv.nz = q8(nn.z);
        mv.joint = (uint8_t)bone; mv.slot = (uint8_t)(slot < 8 ? slot : 0);
        out.v.push_back(mv);
      }
      const size_t ic = p.indices->count / 3 * 3;
      for (size_t k = 0; k < ic; k += 3) {  // se invierte el sentido: el juego dibuja con espejo en z
        const uint32_t a = (uint32_t)cgltf_accessor_read_index(p.indices, k), b = (uint32_t)cgltf_accessor_read_index(p.indices, k + 1), c = (uint32_t)cgltf_accessor_read_index(p.indices, k + 2);
        out.idx.push_back((uint32_t)base + a); out.idx.push_back((uint32_t)base + c); out.idx.push_back((uint32_t)base + b);
      }
    }
  }
  cgltf_free(g);
  if (out.v.empty()) { err = "el arma no tiene geometría: " + key; return false; }
  out.bmin = out.bmax = {out.v[0].x, out.v[0].y, out.v[0].z};
  for (const ModelVert& q : out.v) {
    out.bmin = {std::fmin(out.bmin.x, q.x), std::fmin(out.bmin.y, q.y), std::fmin(out.bmin.z, q.z)};
    out.bmax = {std::fmax(out.bmax.x, q.x), std::fmax(out.bmax.y, q.y), std::fmax(out.bmax.z, q.z)};
  }
  return true;
}

/* ---------- accesorios ---------- */

static const char* const kAttSlotName[WeaponAtt::kSlots] = {"optic", "muzzle", "barrel", "mag", "grip", "stock"};
int WeaponAtt::slotIndex(const std::string& name) {
  for (int i = 0; i < kSlots; ++i) if (name == kAttSlotName[i]) return i;
  return -1;
}

static Vec3 jv3(const nlohmann::json& a) { return a.is_array() && a.size() >= 3 ? Vec3{a[0].get<float>(), a[1].get<float>(), a[2].get<float>()} : Vec3{0, 0, 0}; }

static void parseOpt(const nlohmann::json& j, WeaponAtt::Opt& o) {
  o.file = j.value("file", std::string());
  o.follow = j.value("followBarrel", false);
  o.tris = j.value("tris", 0);
  if (j.contains("hide")) for (const auto& h : j["hide"]) o.hide.emplace_back(h[0].get<uint32_t>(), h[1].get<uint32_t>());
  if (j.contains("d")) {
    const auto& d = j["d"];
    if (d.contains("muzzle")) o.dMuzzle = jv3(d["muzzle"]);
    if (d.contains("grip")) o.dGrip = jv3(d["grip"]);
    if (d.contains("fore")) o.dFore = jv3(d["fore"]);
    if (d.contains("charge")) o.dCharge = jv3(d["charge"]);
    if (d.contains("optic_eye")) o.dEye = jv3(d["optic_eye"]);
    if (d.contains("mag")) o.dMag = jv3(d["mag"]);
  }
}

bool loadWeaponAtt(WeaponAtt& out, std::string& err) {
  std::vector<uint8_t> b;
  if (!assetRead("weapons/attachments.json", b)) { err = "no se encuentra weapons/attachments.json"; return false; }
  out = WeaponAtt{};
  try {
    const auto j = nlohmann::json::parse(b.begin(), b.end());
    for (auto it = j["weapons"].begin(); it != j["weapons"].end(); ++it) {
      WeaponAtt::Weapon& w = out.weapons[it.key()];
      const auto& jw = it.value();
      w.factoryTris = jw.value("factoryTris", 0);
      for (auto d = jw["defaults"].begin(); d != jw["defaults"].end(); ++d) { const int s = WeaponAtt::slotIndex(d.key()); if (s >= 0) w.defaults[s] = d.value().get<std::string>(); }
      for (auto sl = jw["slots"].begin(); sl != jw["slots"].end(); ++sl) {
        const int s = WeaponAtt::slotIndex(sl.key());
        if (s < 0) continue;
        for (auto o = sl.value().begin(); o != sl.value().end(); ++o) parseOpt(o.value(), w.slot[s][o.key()]);
      }
      if (jw.contains("pairs")) for (const auto& p : jw["pairs"]) {
        WeaponAtt::Pair pr;
        const std::string a = p["a"].get<std::string>(), bb = p["b"].get<std::string>();
        const size_t ca = a.find(':'), cb = bb.find(':');
        pr.sa = WeaponAtt::slotIndex(a.substr(0, ca)); pr.ia = a.substr(ca + 1);
        pr.sb = WeaponAtt::slotIndex(bb.substr(0, cb)); pr.ib = bb.substr(cb + 1);
        if (pr.sa < 0 || pr.sb < 0) continue;
        parseOpt(p, pr.o);
        w.pairs.push_back(std::move(pr));
      }
    }
  } catch (const std::exception& e) { err = std::string("weapons/attachments.json no válido: ") + e.what(); return false; }
  out.loaded = true;
  return true;
}

static const WeaponModel* attPart(WeaponAtt& att, const std::string& file, std::string& err) {
  auto it = att.parts.find(file);
  if (it != att.parts.end()) return &it->second;
  WeaponModel m;
  if (!loadGlbModel("weapons/" + file, file, m, err)) return nullptr;
  return &att.parts.emplace(file, std::move(m)).first->second;
}

bool composeWeapon(WeaponAtt& att, const WeaponModel& base, const std::string* ids, WeaponModel& out, std::string& err) {
  out = base;
  out.gpu = -1;
  const auto wi = att.weapons.find(base.key);
  if (wi == att.weapons.end()) return true;  // sin datos de accesorios: de fábrica
  const WeaponAtt::Weapon& w = wi->second;
  if (w.factoryTris && (int)(base.idx.size() / 3) != w.factoryTris) { err = "el arma " + base.key + " no coincide con attachments.json (regenera data/)"; return false; }
  // opciones activas (distintas de la de fábrica); las parejas que interactúan sustituyen a las dos sueltas
  struct Use { const WeaponAtt::Opt* o; int slot; };
  std::vector<Use> use;
  bool taken[WeaponAtt::kSlots] = {};
  auto chosen = [&](int s) -> const std::string& { return ids[s]; };
  auto active = [&](int s) { return !ids[s].empty() && ids[s] != w.defaults[s]; };
  for (const WeaponAtt::Pair& p : w.pairs) if (active(p.sa) && active(p.sb) && chosen(p.sa) == p.ia && chosen(p.sb) == p.ib) { use.push_back({&p.o, -1}); taken[p.sa] = taken[p.sb] = true; }
  Vec3 dBarrel{0, 0, 0};
  for (int s = 0; s < WeaponAtt::kSlots; ++s) {
    if (!active(s)) continue;
    const auto it = w.slot[s].find(ids[s]);
    if (it == w.slot[s].end()) continue;
    if (s == 2) dBarrel = it->second.dMuzzle;
    if (!taken[s]) use.push_back({&it->second, s});
  }
  if (use.empty()) return true;
  // triángulos de fábrica ocultos
  std::vector<uint8_t> hide(base.idx.size() / 3, 0);
  for (const Use& u : use) for (const auto& h : u.o->hide) for (uint32_t i = h.first; i < h.first + h.second && i < hide.size(); ++i) hide[i] = 1;
  out.idx.clear();
  out.idx.reserve(base.idx.size());
  for (size_t t = 0; t < hide.size(); ++t) if (!hide[t]) out.idx.insert(out.idx.end(), base.idx.begin() + (long)t * 3, base.idx.begin() + (long)t * 3 + 3);
  for (const Use& u : use) {
    out.muzzle = out.muzzle + u.o->dMuzzle; out.grip = out.grip + u.o->dGrip; out.fore = out.fore + u.o->dFore;
    out.charge = out.charge + u.o->dCharge; out.eye = out.eye + u.o->dEye; out.magRest = out.magRest + u.o->dMag;
    if (u.o->file.empty()) continue;
    const WeaponModel* part = attPart(att, u.o->file, err);
    if (!part) return false;
    // paleta: por nombre de material; si no existe se añade (máx. 8) o se usa el color más parecido
    uint8_t remap[8];
    for (int i = 0; i < 8; ++i) {
      remap[i] = 0;
      if (i >= part->palN) continue;
      int found = -1;
      for (int k = 0; k < out.palN && found < 0; ++k) if (out.palName[k] == part->palName[i]) found = k;
      if (found < 0 && out.palN < 8) { found = out.palN++; out.pal[found] = part->pal[i]; out.palName[found] = part->palName[i]; }
      if (found < 0) {
        float best = 1e9f;
        for (int k = 0; k < out.palN; ++k) {
          const float dr = out.pal[k].r - part->pal[i].r, dg = out.pal[k].g - part->pal[i].g, db = out.pal[k].b - part->pal[i].b, dd = dr * dr + dg * dg + db * db;
          if (dd < best) { best = dd; found = k; }
        }
      }
      remap[i] = (uint8_t)found;
    }
    const Vec3 sh = u.o->follow ? dBarrel : Vec3{0, 0, 0};
    const uint32_t off = (uint32_t)out.v.size();
    for (ModelVert q : part->v) {
      q.x += sh.x; q.y += sh.y; q.z += sh.z;
      q.slot = remap[q.slot < 8 ? q.slot : 0];
      out.v.push_back(q);
    }
    for (uint32_t i : part->idx) out.idx.push_back(off + i);
  }
  out.bmin = out.bmax = {out.v[0].x, out.v[0].y, out.v[0].z};
  for (const ModelVert& q : out.v) {
    out.bmin = {std::fmin(out.bmin.x, q.x), std::fmin(out.bmin.y, q.y), std::fmin(out.bmin.z, q.z)};
    out.bmax = {std::fmax(out.bmax.x, q.x), std::fmax(out.bmax.y, q.y), std::fmax(out.bmax.z, q.z)};
  }
  return true;
}

/* ---------- soldado ---------- */

int SoldierModel::jointIndex(const char* name) const {
  for (int i = 0; i < jointCount; ++i) if (joint[i].name == name) return i;
  return -1;
}

const SoldierModel::Piece* SoldierModel::find(const std::string& name, int lod) const {
  for (const Piece& p : pieces) if (p.lod == lod && p.name == name) return &p;
  return nullptr;
}

void SoldierModel::gather(const char* const* names, int n, int lod, std::vector<uint32_t>& out) const {
  out.clear();
  for (int i = 0; i < n; ++i) {
    const Piece* p = find(names[i], lod);
    if (!p) continue;
    for (const Range& r : p->r) out.insert(out.end(), idx.begin() + r.first, idx.begin() + r.first + r.count);
  }
}

/// Placas redondeadas sin geometría extra: cada pieza suelta (las cajas del modelo traen normales planas por cara) se agrupa
/// soldando posiciones y sus normales se inclinan hacia las esquinas de su caja envolvente. Al interpolar, las caras se
/// sombrean como si tuvieran los bordes biselados. Coste cero en la GPU (mismo número de vértices). No toca el visor, el brillo ni el emblema.
void roundSoldierNormals(SoldierModel& m) {
  const size_t nv = m.v.size();
  std::vector<uint32_t> par(nv);
  for (size_t i = 0; i < nv; ++i) par[i] = (uint32_t)i;
  auto root = [&](uint32_t x) { while (par[x] != x) { par[x] = par[par[x]]; x = par[x]; } return x; };
  auto join = [&](uint32_t a, uint32_t b) { a = root(a); b = root(b); if (a != b) par[a] = b; };
  for (size_t k = 0; k + 2 < m.idx.size(); k += 3) { join(m.idx[k], m.idx[k + 1]); join(m.idx[k], m.idx[k + 2]); }
  {  // mismas posiciones (caras distintas de la misma caja) y mismo hueso y ranura -> misma pieza
    std::map<std::tuple<int, int, int, int>, uint32_t> weld;
    for (size_t i = 0; i < nv; ++i) {
      const ModelVert& v = m.v[i];
      const auto key = std::make_tuple((int)std::lround(v.x * 2000.0f), (int)std::lround(v.y * 2000.0f), (int)std::lround(v.z * 2000.0f), (int)v.joint * 16 + v.slot);
      auto it = weld.find(key);
      if (it == weld.end()) weld.emplace(key, (uint32_t)i); else join(it->second, (uint32_t)i);
    }
  }
  struct Box { float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f}; int n = 0; };
  std::map<uint32_t, Box> boxes;
  for (size_t i = 0; i < nv; ++i) {
    Box& b = boxes[root((uint32_t)i)];
    const float p[3] = {m.v[i].x, m.v[i].y, m.v[i].z};
    for (int a = 0; a < 3; ++a) { b.lo[a] = std::fmin(b.lo[a], p[a]); b.hi[a] = std::fmax(b.hi[a], p[a]); }
    ++b.n;
  }
  for (size_t i = 0; i < nv; ++i) {
    ModelVert& v = m.v[i];
    if (v.slot > 3) continue;  // 4/5 visor y brillo, 6 emblema: planos
    const Box& b = boxes[root((uint32_t)i)];
    if (b.n < 8) continue;
    const float p[3] = {v.x, v.y, v.z};
    float n[3] = {v.nx / 127.0f, v.ny / 127.0f, v.nz / 127.0f}, q[3];
    float minH = 1e9f;
    for (int a = 0; a < 3; ++a) minH = std::fmin(minH, (b.hi[a] - b.lo[a]) * 0.5f);
    for (int a = 0; a < 3; ++a) {
      const float c = (b.lo[a] + b.hi[a]) * 0.5f, h = std::fmax((b.hi[a] - b.lo[a]) * 0.5f, 1e-3f);
      q[a] = (p[a] - c) / h;
      // el radio del bisel es parecido en todos los ejes: en el eje largo solo se dobla cerca del borde
      const float edge = std::fmin(1.0f, minH * 1.6f / h);
      const float aq = std::fabs(q[a]), k = aq > 1.0f - edge ? (aq - (1.0f - edge)) / std::fmax(edge, 1e-3f) : 0.0f;
      q[a] = (q[a] < 0 ? -1.0f : 1.0f) * k;
    }
    const float bend = 0.55f;
    for (int a = 0; a < 3; ++a) n[a] += q[a] * bend;
    const float L = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (L < 1e-4f) continue;
    v.nx = (int8_t)std::lround(n[0] / L * 127.0f); v.ny = (int8_t)std::lround(n[1] / L * 127.0f); v.nz = (int8_t)std::lround(n[2] / L * 127.0f);
  }
}

bool loadSoldierModel(SoldierModel& out, std::string& err) {
  std::vector<uint8_t> b;
  if (!assetRead("soldier.glb", b)) { err = "no se encuentra soldier.glb"; return false; }
  auto rd32 = [&](size_t o) { uint32_t v; std::memcpy(&v, &b[o], 4); return v; };
  if (b.size() < 28 || rd32(0) != 0x46546c67) { err = "soldier.glb no es un glb"; return false; }
  const uint32_t jl = rd32(12);
  using nlohmann::json;
  const json j = json::parse(b.begin() + 20, b.begin() + 20 + jl, nullptr, false);
  if (j.is_discarded()) { err = "soldier.glb: JSON inválido"; return false; }
  const size_t bin = 20 + jl + 8;
  const json& ex = j["asset"]["extras"];
  const float pq = ex.value("posScale", 1e-4f), uvs = ex.value("uvScale", 8.0f);
  out = SoldierModel{};
  try {
    const json& sk = j["skins"][0];
    const auto& jn = sk["joints"];
    out.jointCount = (int)jn.size();
    if (out.jointCount > SoldierModel::kJoints) { err = "soldier.glb: demasiados huesos"; return false; }
    for (int i = 0; i < out.jointCount; ++i) {
      const json& nd = j["nodes"][jn[(size_t)i].get<size_t>()];
      SoldierModel::Joint& jt = out.joint[i];
      jt.name = nd.value("name", "");
      if (nd.contains("translation")) jt.t = {nd["translation"][0].get<float>(), nd["translation"][1].get<float>(), nd["translation"][2].get<float>()};
    }
    for (int i = 0; i < out.jointCount; ++i) {
      const json& nd = j["nodes"][jn[(size_t)i].get<size_t>()];
      if (!nd.contains("children")) continue;
      for (const json& c : nd["children"]) for (int k = 0; k < out.jointCount; ++k) if (jn[(size_t)k].get<int>() == c.get<int>()) out.joint[k].parent = i;
    }
    for (int i = 0; i < out.jointCount; ++i) out.joint[i].world = (out.joint[i].parent >= 0 ? out.joint[out.joint[i].parent].world : Vec3{0, 0, 0}) + out.joint[i].t;
    auto acc = [&](int ai, size_t& off, size_t& stride, size_t& count) {
      const json& a = j["accessors"][(size_t)ai];
      const json& bv = j["bufferViews"][a["bufferView"].get<size_t>()];
      off = bin + bv.value("byteOffset", 0) + a.value("byteOffset", 0);
      stride = bv.value("byteStride", 0);
      count = a["count"].get<size_t>();
    };
    for (const json& nd : j["nodes"]) {
      if (!nd.contains("mesh")) continue;
      const std::string name = nd.value("name", "");
      const size_t p1 = name.find('|'), p2 = name.rfind('|');
      if (p1 == std::string::npos || p2 == p1) continue;
      const json& pr = j["meshes"][nd["mesh"].get<size_t>()]["primitives"][0];
      size_t po, ps, pc, no, ns, nc, jo, js, jc, io, is, ic;
      acc(pr["attributes"]["POSITION"], po, ps, pc); acc(pr["attributes"]["NORMAL"], no, ns, nc); acc(pr["attributes"]["JOINTS_0"], jo, js, jc); acc(pr["indices"], io, is, ic);
      if (!ps) ps = 6;
      if (!ns) ns = 3;
      if (!js) js = 4;
      const uint8_t slot = (uint8_t)pr.value("material", 0);
      const uint32_t base = (uint32_t)out.v.size();
      size_t uo = 0, us = 0, uc = 0;  // UV de la calcomanía del emblema (solo la pieza con material E las trae): se guardan en p0/p1 como u8
      if (pr["attributes"].contains("TEXCOORD_0")) { acc(pr["attributes"]["TEXCOORD_0"], uo, us, uc); if (!us) us = 4; }
      for (size_t i = 0; i < pc; ++i) {
        int16_t p[3];
        std::memcpy(p, &b[po + i * ps], 6);
        ModelVert mv{};
        mv.x = (float)p[0] * pq; mv.y = (float)p[1] * pq; mv.z = (float)p[2] * pq;
        std::memcpy(&mv.nx, &b[no + i * ns], 3);
        mv.joint = b[jo + i * js]; mv.slot = slot;
        if (uc > i) {
          int16_t t[2];
          std::memcpy(t, &b[uo + i * us], 4);
          auto q = [&](int16_t v) { const float f = (float)v / 32767.0f * uvs * 255.0f; return (uint8_t)(f < 0 ? 0 : (f > 255 ? 255 : std::lround(f))); };
          mv.p0 = q(t[0]); mv.p1 = q(t[1]);
        }
        out.v.push_back(mv);
      }
      SoldierModel::Piece* piece = nullptr;
      const std::string pname = name.substr(0, p1);
      const int lod = std::atoi(name.c_str() + p2 + 1);
      for (auto& pc2 : out.pieces) if (pc2.lod == lod && pc2.name == pname) piece = &pc2;
      if (!piece) { out.pieces.push_back({}); piece = &out.pieces.back(); piece->name = pname; piece->lod = lod; }
      SoldierModel::Range r;
      r.first = (uint32_t)out.idx.size(); r.slot = slot;
      for (size_t k = 0; k + 2 < ic; k += 3) {
        uint16_t t[3];
        std::memcpy(t, &b[io + k * 2], 6);
        // Mismo orden que el .glb: la piel ya lleva el espejo en z (flipZ en soldier_rig) y eso deja las caras hacia fuera.
        // Antes se invertía (salvo el emblema) y el soldado se dibujaba del revés: se veían las caras interiores
        // de cada pieza (botas como garras, piezas "sueltas").
        out.idx.push_back(base + t[0]); out.idx.push_back(base + t[1]); out.idx.push_back(base + t[2]);
      }
      r.count = (uint32_t)out.idx.size() - r.first;
      piece->r.push_back(r);
    }
  } catch (const std::exception& e) { err = std::string("soldier.glb: ") + e.what(); return false; }
  if (out.v.empty() || out.jointCount < 16) { err = "soldier.glb sin geometría o sin esqueleto"; return false; }
  roundSoldierNormals(out);
  return true;
}

}  // namespace av
