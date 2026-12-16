// Renderizador GLES 3.0 / GL 3.3 core: mapa estático en pocos VBO agrupados por material, niebla EXP2 y luz hemisférica + direccional.
// Escala de render por preset de calidad (FBO reducido + blit). Sin asignaciones por fotograma.
#pragma once
#include <cstdint>
#include <vector>

#include "data.h"
#include "gltf_loader.h"
#include "vmath.h"

namespace av {

enum class Quality { Baja = 0, Media = 1, Alta = 2 };
inline float renderScaleOf(Quality q) { return q == Quality::Baja ? 0.6f : (q == Quality::Media ? 0.8f : 1.0f); }
inline const char* qualityName(Quality q) { return q == Quality::Baja ? "Baja" : (q == Quality::Media ? "Media" : "Alta"); }

struct CameraView { Vec3 eye; float yaw = 0, pitch = 0, fovY = 72.0f * kDeg; };

class Renderer {
 public:
  /// Crea programas y búferes (requiere contexto GL activo). Devuelve false si falla (log en stderr/logcat).
  bool init();
  /// Libera todos los recursos GL (al perder el contexto o cerrar).
  void destroy();
  void resize(int w, int h);  // tamaño de la superficie en píxeles
  void setQuality(Quality q);
  Quality quality() const { return quality_; }

  /// Sube el mapa (posiciones/normales comprimidas) y fija el ambiente (niebla, luces).
  void uploadMap(const GltfScene& scene, const MapEnv& env);

  void beginFrame(const CameraView& cam);  // dibuja el mapa en el FBO de escala (o directo) y lo copia a pantalla
  void hudRect(float x, float y, float w, float h, float r, float g, float b, float a);  // píxeles de pantalla, origen arriba-izquierda
  void endFrame();  // dibuja el HUD sobre la pantalla completa

  int width() const { return w_; }
  int height() const { return h_; }
  /// Lee la pantalla (RGBA, origen abajo-izquierda) tras endFrame().
  void readPixels(std::vector<uint8_t>& rgba) const;

 private:
  struct Batch { unsigned vao = 0, vbo = 0, ibo = 0; int count = 0; bool idx32 = false; int material = 0; };
  void createTargets();
  void destroyTargets();
  void drawBatches(bool blendPass);

  Quality quality_ = Quality::Alta;
  int w_ = 0, h_ = 0, rw_ = 0, rh_ = 0;
  unsigned progScene_ = 0, progHud_ = 0, progBlit_ = 0;
  int uVP_ = -1, uEye_ = -1, uHemiS_ = -1, uHemiG_ = -1, uSunDir_ = -1, uSunCol_ = -1, uFogCol_ = -1, uFogDen_ = -1, uBase_ = -1, uEmit_ = -1, uAlpha_ = -1;
  int uHudScr_ = -1, uBlitTex_ = -1;
  unsigned fbo_ = 0, colorTex_ = 0, depthRb_ = 0;
  unsigned hudVao_ = 0, hudVbo_ = 0, blitVao_ = 0;
  std::vector<Batch> batches_;
  std::vector<GltfMaterial> mats_;
  MapEnv env_;
  Mat4 vp_{};
  Vec3 eye_;
  bool mapReady_ = false;
  static constexpr int kMaxHudRects = 64;
  float hudVerts_[kMaxHudRects * 6 * 6];  // 6 vértices por rect: x,y,r,g,b,a
  int hudCount_ = 0;
  bool inited_ = false;
};

}  // namespace av
