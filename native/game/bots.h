// Bots: soldados de cajas con IA de patrulla/persecución/combate/cobertura (port de client/src/game/bots.js, dificultad fija «Veterano»).
// Usan el mismo WeaponState que el jugador (cadencia, recarga, ráfaga, calor) y el mismo grafo de navegación (game/nav.h).
#pragma once
#include "controller.h"
#include "interp.h"
#include "loadout.h"
#include "rules.h"
#include "vmath.h"
#include "weapon.h"

namespace av {

/// Dificultad fija «tryhard» (el dueño no quiere selector): entre «Veterano» (web: DIFFS[3], BOT_DIFF = 3) y «Leyenda» (DIFFS[4]).
struct BotDiff {
  float react0 = 0.13f, react1 = 0.2f;   // reacción al ver a un enemigo (s)   (web Veterano 0.17-0.25)
  float acc = 0.22f;                     // multiplicador de dispersión        (0.38; Leyenda 0.26)
  float turn = 12.0f;                    // velocidad de giro                  (10)
  float dmg = 1.2f;                      // multiplicador de daño             (1.0)
  float head = 0.35f;                    // probabilidad de apuntar a la cabeza (0.28)
  float hear = 60.0f;                    // radio al que oyen disparos (m)     (55)
  float flank = 0.65f;                   // probabilidad de flanquear          (0.6)
  float retreat = 45.0f;                 // escudo bajo el que se retiran a cubrirse
  float agg = 0.9f;                      // agresividad 0..1                   (0.85)
  float scan = 0.12f;                    // s entre miradas                    (0.14)
  float gren = 0.55f;                    // probabilidad de lanzar granada     (0.5)
};

struct Bot {
  enum State { Patrol, Chase, Combat, Cover, Dead };
  static constexpr int kPath = 64;
  const char* name = "Bot";
  char nameBuf[16] = "";        // nombre propio (jugadores de red); si está vacío vale `name`
  Loadout lo;                    // atuendo (aleatorio en los bots, el del jugador remoto en red)
  Vec3 color{1, 0.3f, 0.3f};
  PlayerState ps;                // pies, velocidad, yaw del cuerpo, pitch
  Vitals vit;
  WeaponState wpn;
  float nrT = 0, nrD = 1, nAds = 0;      // jugador remoto: recarga en curso (restante/duración, mensaje `reload`) y apuntado (`ads`)
  bool nrSent = false;                   // anfitrión: ya se difundió la recarga de este bot
  float hitSide = 0;                     // lado del último golpe (-1 izq., +1 der.): el torso se tuerce hacia ahí (soldierHit)
  int fallDir = -1;                      // caída al morir: -1 atrás, +1 delante, 0 de rodillas (sin sitio) (soldierFall)
  float fallRoll = 0.15f;                // giro lateral de la caída
  mutable float wallD = 1.3f, wallT = 0; // metros libres delante (rayo cada 0,1 s): cerca de una pared recoge el arma
  bool crouch = false, remote = false;  // remote: jugador de red (sin IA; su estado llega por la red)
  bool gone = false;             // hueco libre (el jugador de red salió): ni se dibuja ni cuenta
  char nid[12] = "";             // id de red del protocolo LAN ("h", "p1", "bot0"...)
  int team = 1;                  // equipo: 0 = azul, 1 = rojo
  bool batch = false;            // anfitrión: el cliente entiende el estado agrupado (`sn`); la web no
  int conn = -1;                 // anfitrión: conexión TCP del jugador remoto (-1 = bot propio)
  Vec3 tp;                       // destino recibido por la red (se suaviza hacia él)
  float tyaw = 0, tpitch = 0;
  bool tvalid = false, tair = false;
  SnapBuf snaps;                 // últimos estados recibidos (interp.h)
  NetClock clk;                  // anfitrión: reloj de este jugador
  int spawnN = 0;                // anfitrión: nº de aparición; descarta estados anteriores a ella
  int ping = 0;                  // ms de ida y vuelta con el anfitrión
  double lastRx = 0;             // anfitrión: último mensaje recibido (reloj real)
  bool pings = false;            // manda `ping`: se le puede exigir que siga vivo
  char wk[12] = "";              // clave del arma que lleva (red)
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
  int grens = 2;
  float grenCd = 0;
  float strafeT = 0, jumpT = 2, pauseT = 0, pulseT = 0, refT = 0, rpT = 0, lost = 0, animT = 0, flash = 0, muzzle = 0, deadT = 0;
  int strafe = 1, stuck = 0;
  // vigilante de atascos largos: si en 4 s no avanza 1 m, se replanifica y sale andando hacia un nodo libre
  Vec3 wdPos;
  float wdT = 0, escT = 0, escX = 0, escZ = 0;
  bool flanked = false;
  Vec3 ref;
  // --- arma que busca ---
  bool hasWant = false;
  int wantPick = -1;
  Vec3 wantPos;
};

}  // namespace av
