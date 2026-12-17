// Bots: soldados de cajas con IA de patrulla/persecución/combate/cobertura (port de client/src/game/bots.js, dificultad fija «Veterano»).
// Usan el mismo WeaponState que el jugador (cadencia, recarga, ráfaga, calor) y el mismo grafo de navegación (game/nav.h).
#pragma once
#include "controller.h"
#include "rules.h"
#include "vmath.h"
#include "weapon.h"

namespace av {

/// Dificultad (web: DIFFS[3] «Veterano», fija en Game.js: BOT_DIFF = 3). El dueño no quiere selector.
struct BotDiff {
  float react0 = 0.17f, react1 = 0.25f;  // reacción al ver a un enemigo (s)
  float acc = 0.38f;                     // multiplicador de dispersión
  float turn = 10.0f;                    // velocidad de giro
  float dmg = 1.0f;                      // multiplicador de daño
  float head = 0.28f;                    // probabilidad de apuntar a la cabeza
  float hear = 55.0f;                    // radio al que oyen disparos (m)
  float flank = 0.6f;                    // probabilidad de flanquear
  float retreat = 45.0f;                 // escudo bajo el que se retiran a cubrirse
  float agg = 0.85f;                     // agresividad 0..1
  float scan = 0.14f;                    // s entre miradas
};

struct Bot {
  enum State { Patrol, Chase, Combat, Cover, Dead };
  static constexpr int kPath = 64;
  const char* name = "Bot";
  Vec3 color{1, 0.3f, 0.3f};
  PlayerState ps;                // pies, velocidad, yaw del cuerpo, pitch
  Vitals vit;
  WeaponState wpn;
  State st = Patrol;
  // --- navegación ---
  int path[kPath] = {};
  int plen = 0, pi = 0, goal = -1, bad = -1, gk = 0;  // gk: 1 = yendo a un nodo de flanqueo
  float goalT = 0, badT = 0;
  // --- percepción y combate ---
  int tid = -1;                  // objetivo (id de combatiente) o -1
  bool hasLast = false, hasThreat = false;
  Vec3 lastSeen, threat;
  float think = 0, scan = 0, react = 0, seenT = 0, lostT = 0, chaseT = 0, lookT = 0, coverT = 0, coverCd = 0, hurtAt = -99;
  float strafeT = 0, jumpT = 2, pauseT = 0, pulseT = 0, refT = 0, rpT = 0, lost = 0, animT = 0, flash = 0, muzzle = 0, deadT = 0;
  int strafe = 1, stuck = 0;
  bool flanked = false;
  Vec3 ref;
  // --- arma que busca ---
  bool hasWant = false;
  int wantPick = -1;
  Vec3 wantPos;
};

}  // namespace av
