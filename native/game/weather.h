// Partículas de clima (lluvia, nieve, ceniza) alrededor de la cámara. Sin estado por partícula: la posición es una función del tiempo
// y de la cámara (envuelta en una caja), así que no hay reservas ni asignaciones. Se dibujan con el lote de efectos del Renderer (1 llamada).
#pragma once
#include <string>

#include "renderer.h"
#include "vmath.h"

namespace av {

class Weather {
 public:
  static constexpr int kMax = 420;
  Weather();
  /// kind: "rain", "snow", "ash" o "" (nada). intensity 0..1. maxCount depende de la calidad (200/320/420).
  void draw(Renderer& r, const Vec3& eye, float time, const std::string& kind, float intensity, int maxCount);
  static int countFor(Quality q) { return q == Quality::Baja ? 140 : (q == Quality::Media ? 260 : 420); }

 private:
  struct P { float a, b, c, spd, size, var; };
  P p_[kMax];
};

}  // namespace av
