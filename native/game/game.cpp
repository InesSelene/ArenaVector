#include "game.h"

#include <cmath>
#include <cstdio>

namespace av {

static constexpr float kStep = 1.0f / 60.0f;

bool Game::loadData(const std::string& mapId, std::string& err) {
  if (!loadWeapons(weapons_, err)) return false;
  if (!loadMapData(mapId, map_, err)) return false;
  if (map_.spawns.empty()) { err = "el mapa no tiene puntos de aparición"; return false; }
  if (!loadGlbAsset("maps/" + mapId + ".glb", scene_, err)) return false;
  world_.build(scene_);
  respawn(0);
  std::printf("[arena] mapa %s: %zu triángulos (%zu con colisión), %zu armas, arma inicial: %s\n", map_.id.c_str(), scene_.triangleCount(),
              world_.triangleCount(), weapons_.list.size(), weapons_.list.empty() ? "-" : weapons_.list[0].name.c_str());
  return true;
}

bool Game::initGL(int w, int h) {
  if (!renderer_.init()) return false;
  renderer_.resize(w, h);
  renderer_.uploadMap(scene_, map_.env);
  glReady_ = true;
  return true;
}

void Game::shutdownGL() {
  if (glReady_) renderer_.destroy();
  glReady_ = false;
}

void Game::resize(int w, int h) { if (glReady_) renderer_.resize(w, h); }

void Game::respawn(int index) {
  const size_t n = map_.spawns.size();
  spawnIndex_ = (int)(((size_t)index) % n);
  Vec3 s = map_.spawns[spawnIndex_];
  player_ = PlayerState{};
  player_.pos = {s.x, s.y + 0.05f, s.z};
  // mira hacia el centro del mapa
  Vec3 d{-s.x, 0, -s.z};
  if (length(d) < 1e-3f) d = {0, 0, -1};
  player_.yaw = std::atan2(-d.x, -d.z);
  acc_ = 0;
}

void Game::placeAt(const Vec3& b, float yawDeg, float pitchDeg) {
  Vec3 p = babylonToWorld(b.x, b.y, b.z);
  player_.pos = p; player_.vel = {0, 0, 0};
  player_.yaw = yawDeg * kDeg; player_.pitch = pitchDeg * kDeg;
}

void Game::update(float dt, InputState& in) {
  // Vista: se aplica por fotograma (menor latencia) y se consume.
  player_.yaw -= in.lookDX * lookSensitivity;
  player_.pitch = clampf(player_.pitch - in.lookDY * lookSensitivity, -1.5f, 1.5f);
  in.lookDX = in.lookDY = 0;
  acc_ += dt > 0.1f ? 0.1f : dt;
  int guard = 0;
  while (acc_ >= kStep && guard++ < 6) {
    controllerStep(player_, params_, world_, kStep, in.moveY, in.moveX, in.jump);
    if (player_.pos.y < params_.fallLimit) respawn(spawnIndex_ + 1);
    acc_ -= kStep;
  }
}

void Game::render(const InputState& in) {
  if (!glReady_) return;
  CameraView cam;
  cam.eye = player_.eyePos(params_);
  cam.yaw = player_.yaw; cam.pitch = player_.pitch;
  renderer_.beginFrame(cam);
  // HUD mínimo: mira central (4 trazos y punto)
  const float W = (float)renderer_.width(), H = (float)renderer_.height(), cx = W * 0.5f, cy = H * 0.5f;
  const float t = std::fmax(2.0f, H / 360.0f), gap = 4 * t, len = 7 * t;
  renderer_.hudRect(cx - gap - len, cy - t * 0.5f, len, t, 1, 1, 1, 0.9f);
  renderer_.hudRect(cx + gap, cy - t * 0.5f, len, t, 1, 1, 1, 0.9f);
  renderer_.hudRect(cx - t * 0.5f, cy - gap - len, t, len, 1, 1, 1, 0.9f);
  renderer_.hudRect(cx - t * 0.5f, cy + gap, t, len, 1, 1, 1, 0.9f);
  if (in.touch.enabled) {
    const TouchHud& th = in.touch;
    const float jr = th.jumpR;
    renderer_.hudRect(th.jumpX - jr, th.jumpY - jr, jr * 2, jr * 2, 1, 1, 1, th.jumpDown ? 0.45f : 0.2f);
    if (th.joyActive) {
      renderer_.hudRect(th.joyBaseX - th.joyRadius, th.joyBaseY - th.joyRadius, th.joyRadius * 2, th.joyRadius * 2, 1, 1, 1, 0.12f);
      const float kr = th.joyRadius * 0.4f;
      renderer_.hudRect(th.joyKnobX - kr, th.joyKnobY - kr, kr * 2, kr * 2, 1, 1, 1, 0.4f);
    }
  }
  renderer_.endFrame();
}

}  // namespace av
