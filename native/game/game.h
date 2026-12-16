// Juego nativo (independiente de la plataforma): carga datos, simula a paso fijo y dibuja.
#pragma once
#include <string>

#include "collision.h"
#include "controller.h"
#include "data.h"
#include "gltf_loader.h"
#include "input.h"
#include "renderer.h"

namespace av {

class Game {
 public:
  /// Carga data/weapons.json y el mapa (CPU). No toca GL.
  bool loadData(const std::string& mapId, std::string& err);
  /// Crea los recursos GL (llamar con contexto activo; se puede repetir tras perder el contexto).
  bool initGL(int w, int h);
  void shutdownGL();
  void resize(int w, int h);
  void setQuality(Quality q) { renderer_.setQuality(q); }
  Quality quality() const { return renderer_.quality(); }

  /// Avanza `dt` segundos de reloj (acumula y ejecuta pasos fijos de 1/60 s). Consume el movimiento de la vista de `in`.
  void update(float dt, InputState& in);
  void render(const InputState& in);

  void respawn(int index);
  void placeAt(const Vec3& babylonPos, float yawDeg, float pitchDeg);  // para capturas de depuración

  const WeaponTable& weapons() const { return weapons_; }
  const MapData& map() const { return map_; }
  Renderer& renderer() { return renderer_; }
  const PlayerState& player() const { return player_; }
  float lookSensitivity = 0.0022f;  // rad por píxel

 private:
  WeaponTable weapons_;
  MapData map_;
  GltfScene scene_;
  CollisionWorld world_;
  ControllerParams params_;
  PlayerState player_;
  Renderer renderer_;
  float acc_ = 0;
  int spawnIndex_ = 0;
  bool glReady_ = false;
};

}  // namespace av
