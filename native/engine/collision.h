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

  /// Rayo contra los triángulos (dos caras): distancia del primer impacto (o -1). Recorre la rejilla en XZ (DDA), sin recorrer todos los triángulos.
  float raycast(const Vec3& origin, const Vec3& dir, float maxDist) const;
  /// Igual, y devuelve la normal del triángulo orientada hacia el origen del rayo. `dir` debe estar normalizado.
  bool raycast(const Vec3& origin, const Vec3& dir, float maxDist, float& dist, Vec3& normal) const;
  /// ¿El último impacto de raycast() con normal fue en un material metálico (Metal|Rib|Trim|Ring|Core, como kindOf de la web)?
  bool lastHitMetal() const { return lastMetal_; }
  /// Referencia lenta (todos los triángulos): solo para comprobar el DDA en las pruebas.
  float raycastBrute(const Vec3& origin, const Vec3& dir, float maxDist) const;

 private:
  /// Möller-Trumbore sobre el triángulo i: distancia o -1.
  float hitTri(size_t i, const Vec3& o, const Vec3& dir) const;
  std::vector<float> tris_;           // 9 floats por triángulo
  std::vector<uint8_t> metal_;        // por triángulo: material metálico
  mutable bool lastMetal_ = false;
  std::vector<uint32_t> cellStart_;   // CSR: inicio por celda (size = cells+1)
  std::vector<uint32_t> cellTris_;
  float minX_ = 0, minZ_ = 0, cell_ = 4;
  int nx_ = 0, nz_ = 0;
  mutable std::vector<uint32_t> stamp_;
  mutable uint32_t stampId_ = 0;
};

}  // namespace av
