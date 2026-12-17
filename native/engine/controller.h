// Controlador en primera persona: caminar, saltar, gravedad y colisión (3 esferas apiladas) a paso fijo.
#pragma once
#include "collision.h"
#include "vmath.h"

namespace av {

struct ControllerParams {
  float radius = 0.4f, height = 1.8f, eye = 1.62f;
  float speed = 6.5f, groundAccel = 60.0f, airAccel = 14.0f;
  float gravity = 24.0f, jumpSpeed = 8.2f, snapDown = 0.12f;
  float fallLimit = -40.0f;  // por debajo de esto el juego reaparece al jugador
};

struct PlayerState {
  Vec3 pos;  // pies
  Vec3 vel;
  float yaw = 0, pitch = 0;
  bool grounded = false;
  Vec3 eyePos(const ControllerParams& p) const { return {pos.x, pos.y + p.eye, pos.z}; }
};

/// Un paso fijo. moveFwd/moveRight en -1..1 (ya con zona muerta); jump = pulsado.
void controllerStep(PlayerState& s, const ControllerParams& p, const CollisionWorld& world, float dt, float moveFwd, float moveRight, bool jump);

/// Igual, con la dirección deseada ya en el mundo (módulo <= 1): la usan los bots.
void controllerStepWish(PlayerState& s, const ControllerParams& p, const CollisionWorld& world, float dt, const Vec3& wish, bool jump);

}  // namespace av
