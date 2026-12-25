// Luz horneada de los mapas (data/native/light/<id>.lit + <id>_a.jpg + <id>_b.jpg), generada en PC con `arena_bake`.
//   _a: R = cielo visible (con rebote), G = rebote del sol (raíz cuadrada), B = sol directo visible.
//   _b: luz RGB de neones, lámparas y lava (raíz cuadrada de luz / kLampRange).
// El .lit lleva las UV del mapa de luz (con los vértices partidos por carta) y una rejilla de sondas para soldados y armas.
// Las UV se guardan en lugar de recalcularse: el empaquetado depende de redondeos que pueden variar entre ARM y x86.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "data.h"
#include "gltf_loader.h"

namespace av {

constexpr float kLampRange = 6.0f;

struct LightPrim {
  float lo[3] = {0, 0, 0}, hi[3] = {0, 0, 0};  // caja de la pieza al hornear (para detectar mapas cambiados)
  uint32_t srcVerts = 0, srcIdx = 0;
  std::vector<uint32_t> remap;                 // vértice nuevo -> vértice de la pieza (vacío: pieza sin mapa de luz)
  std::vector<uint16_t> uv;                    // 2 por vértice nuevo, 0..65535
  std::vector<uint32_t> idx;
};

/// Luz en un punto (para objetos que se mueven): cielo, rebote de sol, sol directo y lámparas.
struct ProbeSample { float sky = 0.8f, bounce = 0.1f, sun = 1.0f; Vec3 lamp{0, 0, 0}, dir{0, 0, 0}; };  // dir: de dónde viene la luz de lámpara (módulo 0..1; la rellena el renderizador)

struct LightData {
  std::vector<LightPrim> prims;
  float org[3] = {0, 0, 0}, cell[3] = {1, 1, 1};
  int dim[3] = {0, 0, 0};
  std::vector<uint8_t> probes;                 // 6 por sonda: cielo, rebote, sol, lámpara RGB
  bool ok() const { return !prims.empty(); }
  ProbeSample sample(const Vec3& p) const;     // trilineal; valores neutros si no hay rejilla
};

bool lightDecode(const std::vector<uint8_t>& file, LightData& out);
std::vector<uint8_t> lightEncode(const LightData& d);
/// ¿La luz horneada corresponde a esta geometría? (piezas, vértices, índices y cajas con 1 cm de tolerancia)
bool lightMatches(const LightData& d, const GltfScene& scene);
/// Lee data/native/light/<id>.lit y comprueba que corresponde al mapa. false = sin luz horneada (se usa la luz simple).
bool lightLoad(const std::string& id, const GltfScene& scene, LightData& out);

/// ¿Material con luz propia de verdad? (los «emit» suaves de la web solo aclaraban la pared: con luz horneada sobran)
bool matGlows(const MapMat& m);
/// Color sRGB aproximado -> lineal.
inline float toLin(float c) { return c * c * (c * 0.3f + 0.7f); }
inline Vec3 toLin(const Vec3& c) { return {toLin(c.x), toLin(c.y), toLin(c.z)}; }

}  // namespace av
