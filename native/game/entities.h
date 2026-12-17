// Entidades simples del juego en reservas fijas: muñecos de prueba, armas del suelo, proyectiles. Sin lógica de GL.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

#include "data.h"
#include "vmath.h"

namespace av {

/// Rayo contra caja alineada a los ejes (método de las losas). Devuelve true y la distancia de entrada; `n` es la normal de la cara.
inline bool rayBox(const Vec3& o, const Vec3& d, const Vec3& c, const Vec3& h, float maxT, float& tOut, Vec3& n) {
  float t0 = 0, t1 = maxT;
  int axis = -1;
  float sign = 1;
  const float oo[3] = {o.x - c.x, o.y - c.y, o.z - c.z}, dd[3] = {d.x, d.y, d.z}, hh[3] = {h.x, h.y, h.z};
  for (int a = 0; a < 3; ++a) {
    if (std::fabs(dd[a]) < 1e-9f) { if (std::fabs(oo[a]) > hh[a]) return false; continue; }
    float ta = (-hh[a] - oo[a]) / dd[a], tb = (hh[a] - oo[a]) / dd[a];
    float s = -1;  // normal -eje al entrar por el lado negativo
    if (ta > tb) { std::swap(ta, tb); s = 1; }
    if (ta > t0) { t0 = ta; axis = a; sign = s; }
    t1 = std::min(t1, tb);
    if (t0 > t1) return false;
  }
  tOut = t0;
  n = {0, 0, 0};
  if (axis == 0) n.x = sign; else if (axis == 1) n.y = sign; else if (axis == 2) n.z = sign; else n = d * -1.0f;
  return true;
}

/// Muñeco de prueba: dos cajas (cuerpo y cabeza). pos = pies.
struct Dummy {
  Vec3 pos;
  float yaw = 0;
  float hp = 100, maxHp = 100, flash = 0, respawnT = 0;
  bool dead = false;
  Vec3 bodyCenter() const { return {pos.x, pos.y + 0.65f, pos.z}; }
  Vec3 headCenter() const { return {pos.x, pos.y + 1.5f, pos.z}; }
  static Vec3 bodyHalf() { return {0.42f, 0.65f, 0.24f}; }
  static Vec3 headHalf() { return {0.16f, 0.16f, 0.16f}; }
  Vec3 chest() const { return {pos.x, pos.y + 1.0f, pos.z}; }
};

/// Arma en el suelo: punto fijo del mapa (respawn) o arma soltada (ttl).
struct PickSpot {
  const WeaponDef* def = nullptr;
  Vec3 pos;           // pies (suelo)
  bool on = true, drop = false, used = false;
  float respawnT = 0, ttl = 0;
  int ammo = 0, reserve = 0;  // solo soltadas
  char did[20] = {0};         // id de red de la soltada (la web: "d<N><jugador>")
};

struct Projectile {
  Vec3 pos, vel;
  const WeaponDef* def = nullptr;
  float life = 0;
  int owner = 0;   // combatiente que la disparó (0 = jugador)
  bool on = false;
};

/// Granada en vuelo (port de grenade.js / Game.js: tickGrenades). Gravedad 19, mecha 1,8 s, rebota contra el mapa.
struct Grenade {
  Vec3 pos, vel, w;     // w: velocidad angular (solo visual)
  Vec3 rot;             // ángulos acumulados
  float t = 1.8f, ph = 0, bt = 0;
  int owner = 0;
  bool on = false, ground = false;
};

}  // namespace av
