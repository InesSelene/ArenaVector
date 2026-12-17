#include "model.h"

#include <cmath>
#include <cstdlib>
#include <cstring>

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
    if (m.name && std::strcmp(m.name, "tcPrev") == 0) out.teamSlot = i;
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
  const float pq = ex.value("posScale", 1e-4f);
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
      for (size_t i = 0; i < pc; ++i) {
        int16_t p[3];
        std::memcpy(p, &b[po + i * ps], 6);
        ModelVert mv{};
        mv.x = (float)p[0] * pq; mv.y = (float)p[1] * pq; mv.z = (float)p[2] * pq;
        std::memcpy(&mv.nx, &b[no + i * ns], 3);
        mv.joint = b[jo + i * js]; mv.slot = slot;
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
        out.idx.push_back(base + t[0]); out.idx.push_back(base + t[2]); out.idx.push_back(base + t[1]);  // sentido invertido (espejo en z al dibujar)
      }
      r.count = (uint32_t)out.idx.size() - r.first;
      piece->r.push_back(r);
    }
  } catch (const std::exception& e) { err = std::string("soldier.glb: ") + e.what(); return false; }
  if (out.v.empty() || out.jointCount < 16) { err = "soldier.glb sin geometría o sin esqueleto"; return false; }
  return true;
}

}  // namespace av
