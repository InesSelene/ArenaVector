#include "gltf_loader.h"

#include <cmath>
#include <cstring>

#include "assets.h"

#define CGLTF_IMPLEMENTATION
#include "cgltf.h"

namespace av {

static float toGamma(float c) { return std::pow(c < 0 ? 0.0f : c, 1.0f / 2.2f); }

bool loadGlb(const uint8_t* data, size_t size, GltfScene& out, std::string& err) {
  cgltf_options opt{};
  cgltf_data* g = nullptr;
  if (cgltf_parse(&opt, data, size, &g) != cgltf_result_success) { err = "glb no válido"; return false; }
  if (cgltf_load_buffers(&opt, g, nullptr) != cgltf_result_success) { cgltf_free(g); err = "no se pudieron cargar los búferes del glb"; return false; }

  out = GltfScene{};
  for (cgltf_size i = 0; i < g->materials_count; ++i) {
    const cgltf_material& m = g->materials[i];
    GltfMaterial gm;
    gm.name = m.name ? m.name : "";
    if (m.has_pbr_metallic_roughness) {
      const float* c = m.pbr_metallic_roughness.base_color_factor;
      for (int k = 0; k < 3; ++k) gm.base[k] = toGamma(c[k]);
      gm.alpha = c[3];
    }
    for (int k = 0; k < 3; ++k) gm.emissive[k] = m.emissive_factor[k];
    gm.blend = m.alpha_mode == cgltf_alpha_mode_blend;
    gm.doubleSided = m.double_sided != 0;
    out.materials.push_back(gm);
  }
  GltfMaterial def; def.name = "default";
  const int defaultMat = (int)out.materials.size();
  out.materials.push_back(def);

  for (cgltf_size ni = 0; ni < g->nodes_count; ++ni) {
    const cgltf_node& n = g->nodes[ni];
    if (!n.mesh) continue;
    float w[16];
    cgltf_node_transform_world(&n, w);  // columna-mayor
    const bool hid = n.name && std::strncmp(n.name, "hid_", 4) == 0;
    const bool col = hid || (n.name && std::strncmp(n.name, "col_", 4) == 0);
    for (cgltf_size pi = 0; pi < n.mesh->primitives_count; ++pi) {
      const cgltf_primitive& p = n.mesh->primitives[pi];
      if (p.type != cgltf_primitive_type_triangles) continue;
      const cgltf_accessor *apos = nullptr, *anrm = nullptr, *auv = nullptr;
      for (cgltf_size a = 0; a < p.attributes_count; ++a) {
        if (p.attributes[a].type == cgltf_attribute_type_position) apos = p.attributes[a].data;
        else if (p.attributes[a].type == cgltf_attribute_type_normal) anrm = p.attributes[a].data;
        else if (p.attributes[a].type == cgltf_attribute_type_texcoord && p.attributes[a].index == 0) auv = p.attributes[a].data;
      }
      if (!apos) continue;
      GltfPrim gp;
      gp.collision = col;
      gp.hidden = hid;
      gp.material = p.material ? (int)(p.material - g->materials) : defaultMat;
      const size_t nv = apos->count;
      gp.pos.resize(nv * 3);
      cgltf_accessor_unpack_floats(apos, gp.pos.data(), nv * 3);
      for (size_t v = 0; v < nv; ++v) {
        float x = gp.pos[v * 3], y = gp.pos[v * 3 + 1], z = gp.pos[v * 3 + 2];
        gp.pos[v * 3] = w[0] * x + w[4] * y + w[8] * z + w[12];
        gp.pos[v * 3 + 1] = w[1] * x + w[5] * y + w[9] * z + w[13];
        gp.pos[v * 3 + 2] = w[2] * x + w[6] * y + w[10] * z + w[14];
      }
      gp.nrm.assign(nv * 3, 0.0f);
      if (anrm && anrm->count == nv) {
        cgltf_accessor_unpack_floats(anrm, gp.nrm.data(), nv * 3);
        for (size_t v = 0; v < nv; ++v) {  // solo rotación/escala uniforme: se renormaliza
          float x = gp.nrm[v * 3], y = gp.nrm[v * 3 + 1], z = gp.nrm[v * 3 + 2];
          Vec3 r = normalize({w[0] * x + w[4] * y + w[8] * z, w[1] * x + w[5] * y + w[9] * z, w[2] * x + w[6] * y + w[10] * z});
          gp.nrm[v * 3] = r.x; gp.nrm[v * 3 + 1] = r.y; gp.nrm[v * 3 + 2] = r.z;
        }
      } else {
        for (size_t v = 0; v < nv; ++v) gp.nrm[v * 3 + 1] = 1.0f;
      }
      if (auv && auv->count == nv) { gp.uv.resize(nv * 2); cgltf_accessor_unpack_floats(auv, gp.uv.data(), nv * 2); }
      if (p.indices) {
        gp.idx.resize(p.indices->count);
        for (size_t k = 0; k < p.indices->count; ++k) gp.idx[k] = (uint32_t)cgltf_accessor_read_index(p.indices, k);
      } else {
        gp.idx.resize(nv);
        for (size_t k = 0; k < nv; ++k) gp.idx[k] = (uint32_t)k;
      }
      gp.idx.resize(gp.idx.size() / 3 * 3);
      for (uint32_t k : gp.idx) if (k >= nv) { cgltf_free(g); err = "índice fuera de rango en el glb"; return false; }
      // Un determinante negativo (espejo) invierte el sentido de los triángulos.
      float det = w[0] * (w[5] * w[10] - w[9] * w[6]) - w[4] * (w[1] * w[10] - w[9] * w[2]) + w[8] * (w[1] * w[6] - w[5] * w[2]);
      if (det < 0) for (size_t k = 0; k + 2 < gp.idx.size(); k += 3) std::swap(gp.idx[k + 1], gp.idx[k + 2]);
      out.prims.push_back(std::move(gp));
    }
  }
  cgltf_free(g);
  if (out.prims.empty()) { err = "el glb no contiene geometría"; return false; }
  return true;
}

bool loadGlbAsset(const std::string& rel, GltfScene& out, std::string& err) {
  std::vector<uint8_t> b;
  if (!assetRead(rel, b)) { err = "no se encuentra " + rel; return false; }
  return loadGlb(b.data(), b.size(), out, err);
}

}  // namespace av
