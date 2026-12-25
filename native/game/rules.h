// Reglas de vida y escudo (port de client/src/game/rules.js): daño primero al escudo, regeneración tras 4 s sin recibir daño
// (escudo +40/s y, con el escudo lleno, vida +12/s), autodaño al 50 % y reaparición a los 3,5 s. Sin dependencias: se prueba aislado.
#pragma once

namespace av {

constexpr float kShieldMax = 100.0f, kHealthMax = 100.0f;
constexpr float kRegenDelay = 4.0f;      // s sin daño antes de regenerar
constexpr float kShieldRegen = 40.0f;    // por segundo
constexpr float kHealthRegen = 12.0f;    // por segundo (solo con el escudo lleno)
constexpr float kRespawnDelay = 3.5f;    // s muerto
constexpr float kMeleeDamage = 50.0f;    // golpe de cuchillo (MELEE de rules.js)
constexpr float kSelfDamage = 0.5f;      // multiplicador del daño propio (cohete)

// Partida por equipos (6 contra 6)
constexpr int kTeamSize = 6;             // combatientes por equipo (los puestos libres los ocupan bots)
constexpr int kTeamKillLimit = 75;       // bajas del equipo para ganar
constexpr float kCountdown = 3.0f;       // s de cuenta atrás al empezar la ronda
constexpr float kSpawnShield = 1.5f;     // s sin recibir daño al reaparecer (se pierde al disparar)

struct Vitals {
  float hp = kHealthMax, sh = kShieldMax;
  float regenAt = 0;     // instante (reloj de la partida, s) desde el que regenera
  float respawnAt = 0;   // instante en que reaparece (si dead)
  bool dead = false;
  int kills = 0, deaths = 0, assists = 0;

  void reset() { hp = kHealthMax; sh = kShieldMax; regenAt = 0; dead = false; }
  /// Aplica daño en el instante `now`. Devuelve true si esta herida mata.
  bool damage(float amt, bool self, float now) {
    if (dead || !(amt > 0)) return false;
    if (self) amt *= kSelfDamage;
    regenAt = now + kRegenDelay;
    float a = amt;
    if (sh > 0) { const float s = a < sh ? a : sh; sh -= s; a -= s; }
    hp -= a;
    if (hp <= 0) { hp = 0; dead = true; ++deaths; respawnAt = now + kRespawnDelay; return true; }
    return false;
  }
  /// Regeneración (llamar a cada paso con el reloj actual).
  void tick(float now, float dt) {
    if (dead || now <= regenAt) return;
    if (sh < kShieldMax) { sh += kShieldRegen * dt; if (sh > kShieldMax) sh = kShieldMax; }
    else if (hp < kHealthMax) { hp += kHealthRegen * dt; if (hp > kHealthMax) hp = kHealthMax; }
  }
};

}  // namespace av
