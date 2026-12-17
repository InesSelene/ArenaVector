// Ciclo día/noche y clima en tiempo real (port de client/src/game/maps/ambience.js).
// Todo sale de {fase del día, semilla, segundos}: sin ajustes de usuario. De noche (o con luz muy baja) se activa sola la visión nocturna.
#pragma once
#include <cmath>
#include <cstdint>
#include <string>

#include "data.h"
#include "renderer.h"

namespace av {

class Ambience {
 public:
  /// phase: fase del día 0..1 (0 = mediodía, 0.5 = medianoche). seed: semilla del clima.
  void init(const MapData& map, float phase, uint32_t seed);
  /// Fuerza un clima fijo ("rain", "snow", "ash", "fog", "clear") con intensidad 1 (capturas y pruebas); "" = automático.
  void forceWeather(const std::string& key) { forced_ = key; }
  /// Avanza dt segundos y recalcula el aspecto (barato: unas pocas decenas de operaciones).
  void update(float dt);

  const Look& look() const { return look_; }
  float nightVision() const { return nv_; }
  float night() const { return night_; }
  float dayPhase() const { return phase_; }
  /// Tipo de partículas del clima actual ("", "rain", "snow", "ash") e intensidad 0..1.
  const std::string& fx() const { return fx_; }
  float fxIntensity() const { return fxI_; }
  /// Estado de red (como `ambience.state()` / `sync()` de la web): fase base, semilla y segundos.
  void netState(float& p, uint32_t& s, float& t) const { p = phase0_; s = seed_; t = t_; }
  void sync(float p, uint32_t s, float t) { phase0_ = p - std::floor(p); seed_ = s; t_ = t; apply(1.0f); }
  const std::string& weatherKey() const { return wkey_; }
  float time() const { return t_; }

  /// Estado en el instante t (sin efectos secundarios): fase, noche, crepúsculo, clima e intensidad. Publicado para pruebas.
  struct State { float p = 0, night = 0, dusk = 0, wi = 0; const WeatherDef* w = nullptr; };
  State stateAt(float t) const;

 private:
  void apply(float step);
  const MapData* map_ = nullptr;
  float phase0_ = 0, t_ = 0, phase_ = 0, nv_ = 0, night_ = 0, fxI_ = 0;
  uint32_t seed_ = 0;
  std::string forced_, fx_, wkey_;
  Look look_;
  float totalW_ = 0;
};

}  // namespace av
