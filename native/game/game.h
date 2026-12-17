// Juego nativo (independiente de la plataforma): carga datos, simula a paso fijo y dibuja.
// N2: armas (WeaponState), disparo hitscan/proyectil contra el mapa y muñecos de prueba, arma en pantalla, recogida de armas, HUD.
#pragma once
#include <string>
#include <vector>

#include "collision.h"
#include "controller.h"
#include "data.h"
#include "ambience.h"
#include "entities.h"
#include "fx.h"
#include "gltf_loader.h"
#include "hud.h"
#include "input.h"
#include "renderer.h"
#include "weapon.h"
#include "weather.h"

namespace av {

/// Resultado de un rayo contra mapa + muñecos.
struct RayResult {
  enum Kind { None, World, Dummy } kind = None;
  float dist = 0;
  Vec3 normal;
  int dummy = -1;
  bool head = false;
};

class Game {
 public:
  static constexpr float kBaseFov = 72.0f * kDeg;
  static constexpr int kMaxProjectiles = 8, kMaxDrops = 8, kMaxDummies = 8;

  /// Carga data/weapons.json y el mapa (CPU). No toca GL.
  bool loadData(const std::string& mapId, std::string& err);
  /// Crea los recursos GL (llamar con contexto activo; se puede repetir tras perder el contexto).
  bool initGL(int w, int h);
  void shutdownGL();
  void resize(int w, int h);
  void setQuality(Quality q) { renderer_.setQuality(q); }
  Quality quality() const { return renderer_.quality(); }

  /// Avanza `dt` segundos de reloj (acumula y ejecuta pasos fijos de 1/60 s). Consume el movimiento de la vista y los flancos de `in`.
  void update(float dt, InputState& in);
  void render(const InputState& in);

  void respawn(int index);
  void placeAt(const Vec3& babylonPos, float yawDeg, float pitchDeg);  // para capturas de depuración
  /// Equipa `key` en la ranura actual con munición completa (capturas y pruebas). false si no existe.
  bool giveWeapon(const std::string& key);

  const WeaponTable& weapons() const { return weapons_; }
  const MapData& map() const { return map_; }
  Renderer& renderer() { return renderer_; }
  const PlayerState& player() const { return player_; }
  const CollisionWorld& world() const { return world_; }
  WeaponState& weaponState() { return wpn_; }
  const std::vector<Dummy>& dummies() const { return dummies_; }
  std::vector<Dummy>& dummiesMut() { return dummies_; }
  const std::vector<PickSpot>& picks() const { return picks_; }
  int kills() const { return kills_; }
  /// Ciclo día/noche y clima: fase inicial (0 = mediodía, 0.5 = medianoche; negativa = al azar según el reloj) y clima fijo ("" = automático).
  void setAmbience(float phase, const std::string& weather);
  const Ambience& ambience() const { return amb_; }
  float lookSensitivity = 0.0022f;  // rad por píxel

  /// Rayo contra el mapa y los muñecos vivos.
  RayResult castRay(const Vec3& o, const Vec3& d, float maxDist) const;
  Vec3 aimDir() const;  // dirección de la mira (incluye el retroceso de la vista)
  Vec3 eye() const { return player_.eyePos(params_); }

 private:
  void stepFixed(InputState& in, bool firstStep);
  void fireShot();
  void spawnProjectile(const Vec3& o, const Vec3& dir);
  void updateProjectiles(float dt);
  void explode(const Projectile& p, const Vec3& c);
  bool damageDummy(int i, float dmg, bool head);
  void updatePickups(float dt, InputState& in, bool pressPickup);
  void spawnDrop(const WeaponSlot& s);
  void setupObjects();
  void setTip(const char* msg);

  WeaponTable weapons_;
  MapData map_;
  GltfScene scene_;
  CollisionWorld world_;
  ControllerParams params_;
  PlayerState player_;
  Renderer renderer_;
  WeaponState wpn_;
  WeaponEvents ev_;
  Fx fx_;
  Ambience amb_;
  Weather weather_;
  float ambPhase_ = -1;
  std::string ambWeather_;
  std::vector<Dummy> dummies_;
  std::vector<PickSpot> picks_;
  Projectile proj_[kMaxProjectiles];
  float acc_ = 0, time_ = 0, fov_ = kBaseFov, flashT_ = 0, flashRot_ = 0, hitT_ = 0, killT_ = 0, tipT_ = 0, pickCd_ = 0, ammoReq_ = 0, fps_ = 60;
  bool hitHead_ = false, enemyAimed_ = false;
  int kills_ = 0, nearPick_ = -1, spawnIndex_ = 0;
  size_t mapPickCount_ = 0;  // las primeras entradas de picks_ son del mapa; después, hasta kMaxDrops soltadas
  char tip_[64] = "";
  char prompt_[96] = "";
  bool hasPrompt_ = false;
  Vec3 muzzle_;
  bool glReady_ = false;
};

}  // namespace av
