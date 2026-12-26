// Grafo de navegación de un mapa (port de client/src/game/nav.js): nodos a mano (navNodes + puntos de armas) y aristas validadas con
// rayos contra la colisión real; nodos dentro de un bloque o aristas tapadas se descartan. Búsqueda A* con búferes reservados al construir.
#pragma once
#include <vector>

#include "collision.h"
#include "data.h"
#include "vmath.h"

namespace av {

class NavGraph {
 public:
  /// Construye el grafo (a la carga del mapa; unas decenas de ms). hazard: el mapa tiene abismo (las aristas planas también comprueban el suelo).
  void build(const MapData& map, const CollisionWorld& world);
  int nodeCount() const { return (int)nodes_.size(); }
  const Vec3& node(int i) const { return nodes_[(size_t)i]; }
  bool off(int i) const { return off_[(size_t)i] != 0; }   // aislado: no se usa como destino
  const std::vector<int>& adj(int i) const { return adj_[(size_t)i]; }
  /// Nodo más cercano (distancia horizontal + 2,5 x diferencia de altura) dentro de maxD; -1 si no hay.
  int nearest(const Vec3& p, float maxD = 1e9f) const;
  /// A*: escribe en `out` (hasta maxLen) los nodos desde a hasta b incluidos y devuelve cuántos; 0 si no hay camino.
  int path(int a, int b, int* out, int maxLen) const;
  /// Nodos alcanzables desde a (diagnóstico y pruebas).
  int reach(int a) const;
  int components() const { return comps_; }
  int droppedNodes() const { return dropped_; }
  int edgeCount() const { return edges_; }
  /// Índice de nodo del punto de arma i del mapa (o -1).
  int pickNode(int i) const { return i >= 0 && i < (int)pickNode_.size() ? pickNode_[(size_t)i] : -1; }
  float dist(int a, int b) const { return length(nodes_[(size_t)a] - nodes_[(size_t)b]); }

  /// ¿Cabe un cuerpo andando en línea recta de `a` a `b` (pies), con suelo debajo?
  bool walkable(const Vec3& a, const Vec3& b) const { return edgeOk(a, b); }
 private:
  float ground(float x, float y, float z) const;  // altura del suelo bajo (x,y); -1e9 si no hay
  bool blocked(const Vec3& o, const Vec3& d, float len) const;
  bool nodeOk(const Vec3& n) const;
  bool edgeOk(const Vec3& a, const Vec3& b) const;
  bool shortcutExists(int a, int b, float d) const;
  void addSpecial(const MapData& map);
  void diagnose();
  const CollisionWorld* w_ = nullptr;
  bool hazard_ = false;
  std::vector<Vec3> nodes_;
  std::vector<std::vector<int>> adj_;
  std::vector<char> off_;
  std::vector<int> pickNode_;
  int comps_ = 0, dropped_ = 0, edges_ = 0;
  // búferes de A* (reservados en build)
  mutable std::vector<float> g_, f_;
  mutable std::vector<int> from_;
  mutable std::vector<char> state_;
  mutable std::vector<int> open_;
};

}  // namespace av
