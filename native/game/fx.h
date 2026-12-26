// Efectos baratos con reservas fijas (sin asignar por fotograma): trazadores, marcas de impacto, chispas, destellos, explosiones
// y números de daño. Todo se dibuja como triángulos con alfa por vértice (Renderer::fxVertex): 2 llamadas de dibujo en total.
#pragma once
#include "renderer.h"
#include "vmath.h"
#include "weapon.h"

namespace av {

class Fx {
 public:
  void clear();
  /// Trazador de `a` a `b` (tinte del arma). width en metros (se ensancha con la distancia para verse a cualquier rango).
  void tracer(const Vec3& a, const Vec3& b, const Vec3& col, float width, float life);
  /// Bala trazadora realista: un trazo corto y fino de color cálido que viaja del cañón al impacto (no una línea entera).
  void bullet(const Vec3& a, const Vec3& b, float width = 0.012f);
  static constexpr float kBulletSpeed = 340.0f;  // m/s visuales (más lento que una bala real para que se vea)
  /// Impacto en superficie: marca oscura + chispas + destello. `spark` = cantidad de chispas.
  void impact(const Vec3& p, const Vec3& n, const Vec3& col, int spark, bool decal);
  /// Impacto en un objetivo (sin marca): chispas de color + destello.
  void hitSpark(const Vec3& p, const Vec3& dirBack, const Vec3& col, int spark);
  void boom(const Vec3& c, float radius);
  void damageNumber(const Vec3& p, float value, bool head);
  void update(float dt);
  /// Añade los vértices al renderer (mundo). `eye` y los ejes de la cámara orientan los billboards.
  void draw(Renderer& r, const Vec3& eye);

  struct DmgNum { Vec3 pos; float value = 0, t = 0; bool head = false, on = false; };
  static constexpr int kNums = 12;
  const DmgNum* nums() const { return nums_; }

 private:
  struct Tracer { Vec3 a, b, col; float width = 0, life = 0, t = 0; bool on = false, streak = false; };
  struct Decal { Vec3 p, n; float t = 0, size = 0; bool on = false; };
  struct Spark { Vec3 p, v, col; float t = 0, life = 0, size = 0; bool on = false; };
  struct Glow { Vec3 p, col; float t = 0, life = 0, size = 0; bool on = false; };
  struct Boom { Vec3 p; float t = 0, radius = 0; bool on = false; };
  static constexpr int kTracers = 24, kDecals = 48, kSparks = 96, kGlows = 16, kBooms = 4;
  Tracer tr_[kTracers];
  Decal dc_[kDecals];
  Spark sp_[kSparks];
  Glow gl_[kGlows];
  Boom bm_[kBooms];
  DmgNum nums_[kNums];
  int trN_ = 0, dcN_ = 0, spN_ = 0, glN_ = 0, bmN_ = 0, numN_ = 0;
  Rng rng_;
  void spark(const Vec3& p, const Vec3& v, const Vec3& col, float life, float size);
  void glow(const Vec3& p, const Vec3& col, float life, float size);
};

}  // namespace av
