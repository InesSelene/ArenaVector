// Animación del soldado en tercera persona: port de animateSoldier()/solveArm() de client/src/game/soldier.js y soldierModel.js.
// Todo el cálculo se hace en el sistema de Babylon (izquierdo, z+ delante) con las mismas fórmulas que la web; la salida son las matrices
// de piel «modelo -> mundo nativo» (ya con el espejo en z), una por hueso, listas para Renderer::drawModel.
#pragma once
#include "model.h"
#include "vmath.h"

namespace av {

struct SoldierRig {
  float phase = 0, t = 0, vf = 0, vs = 0, af = 0, as = 0, amt = 0;
  float crouchK = 0, airK = 0, landK = 0, airT = 0, kick = 0, hitK = 0, deadT = 0;
  float footYaw = 0, stepT = 0, lastRy = 0, yawRate = 0;
  float rBlend = 0, wallK = 0, anY = 0, anZ = 0;
  bool wasAir = false, init = false;
};

struct SoldierPose {
  float speed = 0;         // módulo de la velocidad horizontal
  float vx = 0, vz = 0;    // velocidad horizontal en el mundo nativo
  float pitchUp = 0;       // inclinación de la mirada (rad, + = arriba)
  bool air = false, dead = false, crouch = false;
  float reload = 0;        // progreso 0..1 (0 = no recarga)
  float ads = 0;
  float kick = 0;          // retroceso reciente 0..1
  float hit = 0;           // golpe recibido 0..1
  float hitSide = 0;       // lado del golpe (-1/+1)
  int fallDir = -1;        // -1 cae hacia atrás, +1 hacia delante, 0 se desploma de rodillas
  float fallRoll = 0.15f;  // giro lateral de la caída
  float wall = 1.3f;       // metros libres delante (>= 1,25: sin pared)
};

/// Resultado: huesos del soldado y matriz del arma (modelo del arma en espacio de Babylon -> mundo nativo).
struct SoldierOut {
  Mat4 bones[SoldierModel::kJoints];
  Mat4 weapon;
};

/// pos/yaw en el mundo nativo (yaw: convención del jugador, adelante = (-sin, -cos)). `w` = arma en mano (puede ser null).
void animateSoldier(SoldierRig& r, const SoldierModel& m, const WeaponModel* w, const char* weaponKey, float dt, const Vec3& pos, float yaw, const SoldierPose& p, SoldierOut& out);

}  // namespace av
