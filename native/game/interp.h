// Movimiento fluido de los combatientes que llegan por la red. Cada estado trae la hora del emisor; se guardan los últimos y se dibuja un poco en el
// pasado, entre dos estados reales. Así los tirones de la red (estados que llegan juntos o tarde) no se ven. Sin dependencias: se prueba aislado.
#pragma once
#include <algorithm>
#include <cmath>

#include "vmath.h"

namespace av {

/// Relaciona el reloj de un emisor con el propio y decide con cuánto retraso se reproduce (0,1 s con buena red; hasta 0,3 s si hay tirones).
class NetClock {
 public:
  static constexpr double kMinDelay = 0.1, kMaxDelay = 0.3;
  void reset() { *this = NetClock(); }
  /// Llegó un estado enviado a la hora `sent` (reloj del emisor) en el instante `now` (reloj propio).
  void push(double sent, double now) {
    const double d = now - sent;
    if (!ok_ || std::fabs(d - off_) > 1.0) { off_ = d; jit_ = 0; if (!ok_) play_ = now - off_ - delay(); ok_ = true; return; }
    if (d < off_) off_ = d; else off_ += std::min(d - off_, 0.0005);   // el menor retraso visto; sube despacio por si los relojes se separan
    const double late = d - off_;
    jit_ = late > jit_ ? late : jit_ + (late - jit_) * 0.01;
  }
  double delay() const { return std::min(kMaxDelay, std::max(kMinDelay, 0.06 + jit_)); }
  /// Avanza la reproducción: corre hasta un 15 % más rápido o más lento para ajustarse sin saltos.
  void step(double now, double dt) {
    if (!ok_) return;
    const double want = now - off_ - delay(), e = want - play_ - dt;
    if (std::fabs(e) > 0.5) play_ = want;
    else play_ += dt * (1.0 + std::min(0.15, std::max(-0.15, e * 2.0)));
  }
  double play() const { return play_; }
  bool valid() const { return ok_; }

 private:
  bool ok_ = false;
  double off_ = 0, jit_ = 0, play_ = 0;
};

/// Últimos estados de un combatiente.
class SnapBuf {
 public:
  struct Snap { double t = 0; Vec3 p; float yaw = 0, pitch = 0; bool air = false; };
  static constexpr int kMax = 16;
  static constexpr float kTeleport = 6.0f;       // un salto mayor entre dos estados no se desliza
  static constexpr double kExtra = 0.12;         // s que se prolonga el movimiento si falta el siguiente estado
  void clear() { n_ = 0; }
  int size() const { return n_; }
  void push(const Snap& s) {
    if (n_ && s.t <= s_[n_ - 1].t) { if (s_[n_ - 1].t - s.t < 1.0) return; n_ = 0; }  // repetido o atrasado; un salto grande atrás = emisor reiniciado
    if (n_ == kMax) { for (int i = 1; i < kMax; ++i) s_[i - 1] = s_[i]; --n_; }
    s_[n_++] = s;
  }
  bool sample(double t, Snap& o) const {
    if (!n_) return false;
    if (t <= s_[0].t) { o = s_[0]; return true; }
    for (int i = 1; i < n_; ++i) {
      if (t > s_[i].t) continue;
      const Snap &a = s_[i - 1], &b = s_[i];
      if (length(b.p - a.p) > kTeleport) { o = b; return true; }
      const float k = (float)((t - a.t) / (b.t - a.t)), dy = b.yaw - a.yaw;
      o.t = t; o.p = a.p + (b.p - a.p) * k;
      o.yaw = a.yaw + std::atan2(std::sin(dy), std::cos(dy)) * k; o.pitch = a.pitch + (b.pitch - a.pitch) * k; o.air = k < 0.5f ? a.air : b.air;
      return true;
    }
    o = s_[n_ - 1];
    if (n_ < 2) return true;
    const Snap& a = s_[n_ - 2];
    const Vec3 d = o.p - a.p;
    const double seg = o.t - a.t;
    if (seg > 0.01 && seg < 0.5 && length(d) <= kTeleport) {
      const float k = (float)(std::min(t - o.t, kExtra) / seg);
      o.p.x += d.x * k; o.p.z += d.z * k;
      if (o.air) o.p.y += d.y * k;
    }
    return true;
  }

 private:
  Snap s_[kMax];
  int n_ = 0;
};

}  // namespace av
