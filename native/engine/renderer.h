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

/// Vértice de objetos dinámicos (cajas/prismas con color y luz hemisférica+sol): 20 bytes.
struct ObjVert { float x, y, z; int8_t nx, ny, nz, emit; uint8_t r, g, b, a; };
/// Vértice de efectos (color con alfa por vértice, sin luz): 16 bytes.
struct FxVert { float x, y, z; uint8_t r, g, b, a; };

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

  // --- Objetos dinámicos y efectos: se acumulan en la CPU (sin asignar) y se dibujan con 1-3 llamadas por pasada ---
  /// Caja con semitamaños `half` transformada por `m` (la escala de `m` debe ser uniforme). `emit` 0..1 = sin sombreado.
  void objBox(const Mat4& m, const Vec3& half, const Vec3& col, float emit = 0);
  /// Prisma de `sides` lados con eje en Z local, de longitud 2*halfLen.
  void objPrism(const Mat4& m, float radius, float halfLen, int sides, const Vec3& col, float emit = 0);
  /// Un vértice de efecto (se añaden de tres en tres). additive: mezcla aditiva; si no, alfa normal (marcas).
  void fxVertex(bool additive, const Vec3& p, float r, float g, float b, float a);
  /// Dibuja los objetos y efectos acumulados con niebla sobre el mapa y vacía los lotes.
  void flushWorld();
  /// Pasada del arma en pantalla: borra la profundidad y usa su propio FOV y planos (el arma no atraviesa paredes).
  void beginViewmodel(const CameraView& cam, float fovY, float zn, float zf);
  void flushViewmodel();
  /// Proyecta un punto del mundo a píxeles de pantalla (con la vista del mundo). false si queda detrás de la cámara.
  bool project(const Vec3& p, float& sx, float& sy) const;
  /// Ejes de la cámara del último beginFrame (para billboards).
  Vec3 camRight() const { return camR_; }
  Vec3 camUp() const { return camU_; }
  int objVertexCount() const { return objN_; }

  void hudRect(float x, float y, float w, float h, float r, float g, float b, float a);  // píxeles de pantalla, origen arriba-izquierda
  void hudTri(float x0, float y0, float x1, float y1, float x2, float y2, float r, float g, float b, float a);
  void hudLine(float x0, float y0, float x1, float y1, float width, float r, float g, float b, float a);
  /// Anillo (o disco con r0=0) entre radios, de `segs` segmentos, solo el arco a0..a1 (radianes).
  void hudRing(float cx, float cy, float r0, float r1, int segs, float a0, float a1, float r, float g, float b, float a);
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
  void setObjUniforms(const Mat4& vp, float fogDen);
  void drawDyn(const Mat4& vp, float fogDen);
  void pushHud(const float* v, int n);

  Quality quality_ = Quality::Alta;
  int w_ = 0, h_ = 0, rw_ = 0, rh_ = 0;
  unsigned progScene_ = 0, progHud_ = 0, progBlit_ = 0, progObj_ = 0, progFx_ = 0;
  int uVP_ = -1, uEye_ = -1, uHemiS_ = -1, uHemiG_ = -1, uSunDir_ = -1, uSunCol_ = -1, uFogCol_ = -1, uFogDen_ = -1, uBase_ = -1, uEmit_ = -1, uAlpha_ = -1;
  int uHudScr_ = -1, uBlitTex_ = -1;
  int uoVP_ = -1, uoEye_ = -1, uoHemiS_ = -1, uoHemiG_ = -1, uoSunDir_ = -1, uoSunCol_ = -1, uoFogCol_ = -1, uoFogDen_ = -1, ufVP_ = -1;
  unsigned objVao_ = 0, objVbo_ = 0, fxVao_ = 0, fxVbo_ = 0;
  unsigned fbo_ = 0, colorTex_ = 0, depthRb_ = 0;
  unsigned hudVao_ = 0, hudVbo_ = 0, blitVao_ = 0;
  std::vector<Batch> batches_;
  std::vector<GltfMaterial> mats_;
  MapEnv env_;
  Mat4 vp_{};
  Vec3 eye_;
  bool mapReady_ = false;
  static constexpr int kMaxObjVerts = 16384, kMaxFxVerts = 6144, kMaxHudVerts = 12000;
  ObjVert obj_[kMaxObjVerts];
  FxVert fxA_[kMaxFxVerts], fxB_[kMaxFxVerts];  // A: alfa normal (marcas), B: aditivo
  int objN_ = 0, fxAN_ = 0, fxBN_ = 0;
  Vec3 camR_{1, 0, 0}, camU_{0, 1, 0};
  Mat4 worldVP_{};
  float hudVerts_[kMaxHudVerts * 6];  // x,y,r,g,b,a por vértice
  int hudCount_ = 0;                  // vértices
  bool inited_ = false;
};

}  // namespace av
