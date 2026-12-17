// Lógica de armas (sin GL, determinista): 2 ranuras, cambio, cadencia, ráfaga, carga (riel), haz con calor (arco),
// recarga, apuntar (ADS), retroceso con patrón RC_PAT y floración de la dispersión. Porta Game.js (tickFire/afterShot/kickView).
// El juego llama a step() a paso fijo y consume los disparos de `ev` (rayos, proyectiles, sonidos, efectos).
#pragma once
#include <cstdint>

#include "data.h"
#include "vmath.h"

namespace av {

struct WeaponSlot {
  const WeaponDef* def = nullptr;
  int ammo = 0;      // en el cargador
  int reserve = 0;   // de reserva
  float heat = 0;    // 0..1 (armas con calor)
};

/// Entrada de un paso: nivel del gatillo y pulsaciones (flancos) ya consumidas por el juego.
struct WeaponInput {
  bool fire = false;       // gatillo mantenido
  bool firePressed = false;// se pulsó desde el paso anterior (aunque se soltara ya)
  bool ads = false;        // apuntar mantenido
  bool reload = false;     // flanco
  bool swap = false;       // flanco
};

/// Lo ocurrido en un paso. Se reinicia al inicio de cada step().
struct WeaponEvents {
  int shots = 0;            // disparos producidos (cada uno = lanzar `pellets` rayos o un proyectil)
  bool emptyClick = false;
  bool reloadStarted = false, reloadDone = false;
  bool overheated = false;
  bool chargeStarted = false;
  bool swapped = false;
};

/// RNG pequeño (xorshift32) para dispersión y retroceso: reproducible en capturas y pruebas.
struct Rng {
  uint32_t s = 2463534242u;
  uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
  float uni() { return (float)(next() >> 8) * (1.0f / 16777216.0f); }  // [0,1)
};

class WeaponState {
 public:
  static constexpr float kSwapTime = 0.38f;

  /// Equipa las armas de `startKeys` (cargador lleno y reserva completa).
  void init(const WeaponTable& table);
  void equip(int slot, const WeaponDef* def, int ammo, int reserve);
  const WeaponSlot& cur() const { return slots_[cur_]; }
  const WeaponSlot& other() const { return slots_[1 - cur_]; }
  WeaponSlot& curMut() { return slots_[cur_]; }
  int curIndex() const { return cur_; }
  bool valid() const { return slots_[cur_].def != nullptr; }

  void step(float dt, const WeaponInput& in, WeaponEvents& ev);

  bool startReload(WeaponEvents* ev = nullptr);
  void swapWeapon();
  /// Recoge munición (misma arma): suma hasta el tope 1.5 x reserva. false si no cabe nada.
  bool addAmmo(const WeaponDef* def, int amount);
  static int ammoCap(const WeaponDef& d) { return (int)std::lround(d.reserve * 1.5f); }

  // --- estado observable (HUD, vista, arma en pantalla) ---
  float ads() const { return ads_; }
  bool reloading() const { return reloadT_ > 0; }
  float reloadDur() const { return reloadDur_; }
  float reloadProgress() const { return reloadT_ > 0 ? 1.0f - reloadT_ / reloadDur_ : 0.0f; }
  float chargeFrac() const { return cur().def && cur().def->charge > 0 ? chargeT_ / cur().def->charge : 0.0f; }
  bool overheated() const { return overheated_; }
  float swapProgress() const { return swapT_; }  // 0..1
  float kick() const { return kick_; }           // retroceso del arma en pantalla 0..1
  float viewPitch() const { return rcP_; }       // se suma al pitch de la cámara
  float viewYaw() const { return rcY_; }         // se suma al yaw
  float bloom() const { return bloom_; }
  /// Dispersión actual (radio en componentes del vector de dirección, como `jitter` del juego web).
  float spread(float speed, bool grounded) const;
  /// Cuántos disparos totales se han hecho (estadística y pruebas).
  int totalShots() const { return totalShots_; }
  /// Dirección de un rayo del disparo: base con dispersión aleatoria (cubo ±sp en cada componente).
  Vec3 jitter(const Vec3& dir, float sp);
  Rng rng;

 private:
  bool tickFire(float dt, bool trig, bool edge, bool busy, WeaponEvents& ev);
  void afterShot(bool inBurst, WeaponEvents& ev);
  void kickView(const WeaponDef& w);
  void emptyClick(WeaponEvents& ev);
  void cancelAction();

  WeaponSlot slots_[2];
  int cur_ = 0;
  float fireT_ = 0, burstT_ = 0, reloadT_ = 0, reloadDur_ = 1, chargeT_ = 0, swapT_ = 1, ads_ = 0;
  int burstLeft_ = 0;
  bool overheated_ = false, needRelease_ = false, prevFire_ = false;
  float edgeBuf_ = 0;
  float rcP_ = 0, rcY_ = 0, bloom_ = 0, kick_ = 0, shotIdxT_ = 0;
  int shotIdx_ = 0, totalShots_ = 0;
  const std::vector<float>* pat_ = nullptr;
};

}  // namespace av
