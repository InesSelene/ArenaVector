// Cargador de mapas .glb (cgltf). Convierte todo a espacio de mundo y aplana por primitiva.
// Convención de datos/ (la fija tools/export-data.mjs): mallas cuyo nombre empieza por "col_" tienen colisión; "vis_" son solo visuales; "hid_" son colisión invisible (no se dibujan).
// El .glb viene en sistema derecho (z invertida respecto a Babylon); los .json van en coordenadas de Babylon: ver babylonToWorld().
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "vmath.h"

namespace av {

struct GltfMaterial {
  std::string name;
  float base[3] = {0.7f, 0.7f, 0.7f};  // color base en gamma (el glb lo guarda lineal; se convierte al cargar)
  float emissive[3] = {0, 0, 0};
  float alpha = 1.0f;
  bool blend = false;
  bool doubleSided = false;
};

struct GltfPrim {
  int material = 0;
  bool collision = false;
  bool hidden = false;          // hid_: colisión invisible, no se dibuja
  std::vector<float> pos;       // 3 por vértice, mundo
  std::vector<float> nrm;       // 3 por vértice, mundo
  std::vector<float> uv;        // 2 por vértice (convención glTF: v hacia abajo); vacío si no hay
  std::vector<uint32_t> idx;    // triángulos
};

struct GltfScene {
  std::vector<GltfMaterial> materials;
  std::vector<GltfPrim> prims;
  size_t triangleCount() const { size_t n = 0; for (auto& p : prims) n += p.idx.size() / 3; return n; }
  size_t collisionTriangleCount() const { size_t n = 0; for (auto& p : prims) if (p.collision) n += p.idx.size() / 3; return n; }
};

/// Carga un .glb desde memoria. En error devuelve false y rellena `err`.
bool loadGlb(const uint8_t* data, size_t size, GltfScene& out, std::string& err);
/// Carga data/<rel> mediante assetRead().
bool loadGlbAsset(const std::string& rel, GltfScene& out, std::string& err);

/// Punto en coordenadas de Babylon (izquierdo, usado en los .json) -> mundo nativo (derecho, z invertida).
inline Vec3 babylonToWorld(float x, float y, float z) { return {x, y, -z}; }

}  // namespace av
