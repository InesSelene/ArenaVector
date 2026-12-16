// Colisión contra los triángulos del mapa (mallas "col_" del glb) con rejilla uniforme en XZ.
#pragma once
#include <cstdint>
#include <vector>

#include "gltf_loader.h"
#include "vmath.h"

namespace av {

class CollisionWorld {
 public:
  /// Reúne los triángulos de las primitivas con colisión y construye la rejilla.
  void build(const GltfScene& scene, float cellSize = 4.0f);
  size_t triangleCount() const { return tris_.size() / 9; }

  /// Empuja la esfera fuera de los triángulos que la solapan. Devuelve cuántos contactos hubo.
  /// `normals` (opcional, máx. `maxN`) recibe las normales de empuje, para saber si hay suelo/techo/pared.
  int pushOutSphere(Vec3& center, float radius, Vec3* normals, int maxN) const;

  /// Rayo contra los triángulos: distancia del primer impacto (o -1). Para disparos y visibilidad de bots (N2/N3).
  float raycast(const Vec3& origin, const Vec3& dir, float maxDist) const;

 private:
  std::vector<float> tris_;           // 9 floats por triángulo
  std::vector<uint32_t> cellStart_;   // CSR: inicio por celda (size = cells+1)
  std::vector<uint32_t> cellTris_;
  float minX_ = 0, minZ_ = 0, cell_ = 4;
  int nx_ = 0, nz_ = 0;
  mutable std::vector<uint32_t> stamp_;
  mutable uint32_t stampId_ = 0;
};

}  // namespace av
