// Renderizador GLES 3.0 / GL 3.3 core: mapa estático en pocos VBO agrupados por material, niebla EXP2 y luz hemisférica + direccional.
// Escala de render por preset de calidad (FBO reducido + blit). Sin asignaciones por fotograma.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "data.h"
#include "gltf_loader.h"
#include "lightdata.h"
#include "model.h"
#include "vmath.h"

namespace av {

enum class Quality { Baja = 0, Media = 1, Alta = 2, Ultra = 3 };
constexpr int kQualityMax = 3;
inline Quality qualityFromInt(int q) { return (Quality)(q < 0 ? 0 : (q > kQualityMax ? kQualityMax : q)); }
inline float renderScaleOf(Quality q) { return q == Quality::Baja ? 0.65f : (q == Quality::Media ? 0.8f : 1.0f); }
inline const char* qualityName(Quality q) { return q == Quality::Baja ? "Baja" : (q == Quality::Media ? "Media" : (q == Quality::Alta ? "Alta" : "Ultra")); }

struct CameraView { Vec3 eye; float yaw = 0, pitch = 0, fovY = 72.0f * kDeg; };

/// Estado visual dinámico (ciclo día/noche y clima): lo calcula el juego y se aplica al render sin tocar la geometría.
struct Look {
  MapEnv env;                       // niebla, luces y color de fondo ya modulados
  Vec3 skyTint{1, 1, 1};            // multiplica la textura del cielo
  Vec3 emitTint{1, 1, 1};           // multiplica el emisivo de los materiales con luz (los «unlit» no cambian)
  float nv = 0;                     // visión nocturna 0..1 (capa verde en pantalla)
};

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
  /// Intensidad global de las luces de punto del mapa (el juego la sube de noche; 0 = apagadas, p. ej. en el Armero).
  void setLightScale(float k) { lampK_ = k; }
  /// Luz de presentación (0..1) sobre los modelos: soldado y armas de los menús.
  void setStudioLight(float k) { studio_ = k; }
  /// Resolución dinámica: se llama una vez por fotograma con lo que tardó y lo que debería tardar (segundos).
  void adaptResolution(float dt, float targetDt);
  float dynamicScale() const { return dynK_; }
  Quality quality() const { return quality_; }

  /// Sube el mapa (posiciones/normales/UV comprimidos), carga las texturas de `data/textures` y el cielo, y prepara la sombra estática.
  void uploadMap(const GltfScene& scene, const MapData& map);
  /// Ambiente actual (se puede llamar en cada fotograma; solo cambia uniformes).
  void setLook(const Look& l) { look_ = l; }
  /// false: beginFrame no dibuja el mapa ni el cielo (pantalla del Armero: solo taller y objetos).
  void setMapVisible(bool v) { mapVisible_ = v; }
  /// Sombras: Baja = apagadas, Media 1024, Alta 2048 (mapa estático, se dibuja una vez por cambio de calidad).
  static int shadowSizeOf(Quality q) { return q == Quality::Baja ? 0 : (q == Quality::Media ? 1024 : (q == Quality::Alta ? 2048 : 4096)); }
  float timeSeconds = 0;  // reloj para el pulso de la lava
  /// Brillo especular de los modelos (soldados 0.3, armas 0.55): como el `specularColor` de los StandardMaterial de la web.
  void setModelSpec(float s) { modelSpec_ = s; }
  /// Aspecto del siguiente drawModel: especular y potencia de la armadura (acabado) y soldado (borde de luz y oclusión). resetModelLook() para armas.
  void setModelLook(float armorSpec, float armorPow, bool soldier) { modelLook_[0] = armorSpec; modelLook_[1] = armorPow; modelLook_[2] = soldier ? 1.0f : 0.0f; }
  void resetModelLook() { modelLook_[0] = modelSpec_; modelLook_[1] = 48.0f; modelLook_[2] = 0.0f; }
  /// Muestras de MSAA por calidad: Baja 0 (sin suavizado), Media y Alta 4 (si el equipo lo permite).
  static int msaaOf(Quality q) { return q == Quality::Baja ? 0 : 4; }
  /// Anisotropía de texturas por calidad: Baja 1 (trilineal), Media 4, Alta 8.
  static float anisoOf(Quality q) { return q == Quality::Baja ? 1.0f : (q == Quality::Media ? 4.0f : (q == Quality::Alta ? 8.0f : 16.0f)); }
  /// Resplandor de emisivos: Media (1/8 de resolución, un desenfoque) y Alta (1/4, dos desenfoques). Baja no lo lleva.
  static bool bloomOf(Quality q) { return q != Quality::Baja; }
  /// Texturas del mapa: Baja 256 px sin relieve, Media 512, Alta y Ultra 1024 (con normal y rugosidad).
  static int texSizeOf(Quality q) { return q == Quality::Baja ? 256 : (q == Quality::Media ? 512 : 1024); }
  /// Shaders completos (relieve, GGX, reflejos del cielo): Media o más.
  static bool hqOf(Quality q) { return q != Quality::Baja; }
  static bool bumpOf(Quality q) { return q != Quality::Baja; }
  /// Media y Alta: los soldados proyectan y reciben sombra dinámica (mapa de profundidad 1024 con los modelos del fotograma anterior).
  static int dynShadowSizeOf(Quality q) { return q == Quality::Baja ? 0 : (q == Quality::Ultra ? 2048 : 1024); }
  /// El mapa de sombras dinámico se repinta cada N fotogramas (la web: Alto 2, Medio 3).
  static int shadowEveryOf(Quality q) { return q == Quality::Ultra ? 1 : (q == Quality::Alta ? 2 : 3); }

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
  // --- Modelos con huesos rígidos (soldado, armas): VBO/IBO en GPU, un dibujo por modelo ---
  /// Sube un modelo (vértices + índices uint32). Devuelve su id o -1. `cloneModel` comparte el VBO y tiene IBO propio (un atuendo por soldado).
  int createModel(const ModelVert* v, int nv, const uint32_t* idx, int ni);
  int cloneModel(int base);
  /// Libera un modelo creado con createModel/cloneModel (su id se reutiliza). Los clones de un modelo liberado dejan de ser válidos.
  void destroyModel(int id);
  /// Atlas de emblemas (data/ui/emblems.png, cols x rows celdas de máscara en el alfa) y celda activa para los dibujos de soldado siguientes (-1 = ninguna).
  /// La pieza del emblema del pecho (paleta 6) lleva sus UV en los bytes p0/p1 del vértice.
  bool loadEmblemAtlas(const std::string& rel, int cols, int rows);
  void setEmblem(int cell);
  void setModelIndices(int id, const uint32_t* idx, int ni);
  /// Dibuja ahora (pasada actual: mundo o arma en pantalla). bones: matrices completas (modelo -> mundo), máx. 16. tint: mezcla con un color (destello de daño).
  void drawModel(int id, const Mat4* bones, int nBones, const ModelPal* pal, int nPal, const Vec3& tint = {0, 0, 0}, float tintAmt = 0);
  /// ¿Se ve (al menos en parte) una esfera del mundo con la cámara del último beginFrame?
  bool inView(const Vec3& c, float r) const;
  /// Distancia (m) hasta la que la sombra de un soldado fuera de cuadro puede asomar en la imagen (0 = sin sombras dinámicas).
  float casterRange() const { return dynFbo_ ? 14.0f : 0.0f; }
  /// true: los drawModel siguientes no se dibujan, solo proyectan su sombra (soldado justo fuera de cuadro).
  void setCasterOnly(bool on) { casterOnly_ = on; }
  /// Medición del último fotograma: llamadas de dibujo del mapa y de modelos, y triángulos enviados.
  struct Stats { int mapDraws = 0, mapTris = 0, modelDraws = 0, modelTris = 0; };
  const Stats& stats() const { return stats_; }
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
  /// Cuadro con textura del atlas del HUD (UV 0..1; `tint` multiplica el color). Con u0 < 0 es un cuadrado liso.
  void hudSprite(float x, float y, float w, float h, float u0, float v0, float u1, float v1, float r, float g, float b, float a);
  /// Carga el atlas de iconos (data/ui/icons.png). Hay que llamarlo tras init(); se pierde con destroy().
  bool loadHudAtlas(const std::string& rel);
  /// Carga el atlas SDF de fuentes (data/ui/fonts.png, un canal). Tras init(); se pierde con destroy().
  bool loadHudFont(const std::string& rel);
  /// Vértices crudos del HUD: 8 floats cada uno (x, y, u, v, r, g, b, a). u < 0 = color liso; v >= 4 = texto SDF (UV del atlas de fuentes con v + 4).
  void hudRaw(const float* v, int n);
  void endFrame();  // dibuja el HUD sobre la pantalla completa

  int width() const { return w_; }
  int height() const { return h_; }
  /// Lee la pantalla (RGBA, origen abajo-izquierda) tras endFrame().
  void readPixels(std::vector<uint8_t>& rgba) const;

 private:
  bool mapVisible_ = true;
  /// Trozo de un lote (casilla de kChunk metros en planta): tramo de índices y su caja, para no dibujar lo que queda fuera de cuadro.
  struct Chunk { int first = 0, count = 0; Vec3 lo, hi; };
  static constexpr float kChunk = 20.0f;
  void setFrustum(const Mat4& vp);
  bool boxInView(const Vec3& lo, const Vec3& hi) const;
  float planes_[5][4] = {};          // izquierda, derecha, abajo, arriba y cerca (n·p + d >= 0 dentro)
  bool casterOnly_ = false, litSame_ = false;
  Stats stats_;
  struct Batch { unsigned vao = 0, vbo = 0, ibo = 0; int count = 0; bool idx32 = false; int material = 0; std::vector<Chunk> chunks; };
  /// Material listo para dibujar (tabla `mats` del JSON o, si falta, el del .glb).
  struct RMat { Vec3 base, emit; float alpha = 1, u = 1, v = 1; bool unlit = false, blend = false, doubleSided = false, glow = false, leaves = false; int tex = -1; float rough = 1, metal = 0, bump = 1, tile = 4; float pulse[3] = {0, 0, 0}; };
  unsigned loadTexture(const std::string& rel, bool repeat);
  unsigned loadMapTexture(const std::string& name, unsigned& normalTex);
  void reloadMapTextures();
  void buildShadow();
  void drawSky(const CameraView& cam, float aspect);
  void createTargets();
  void destroyTargets();
  void drawBatches(bool blendPass);
  void setObjUniforms(const Mat4& vp, float fogDen, bool shadows);
  void drawDyn(const Mat4& vp, float fogDen, bool shadows);
  void pushHud(const float* v, int n);
  void applyAniso();
  void renderDynShadows();
  void bloomPass();

  Quality quality_ = Quality::Alta;
  int w_ = 0, h_ = 0, rw_ = 0, rh_ = 0;
  unsigned progScene_ = 0, progHud_ = 0, progBlit_ = 0, progObj_ = 0, progFx_ = 0;
  struct GpuModel {
    unsigned vao = 0, vbo = 0, ibo = 0; int count = 0, nv = 0; bool owner = false, used = false, idx16 = false;
    // GLES2 sin índices de 32 bits y más de 65 536 vértices (soldado con todas las piezas): copia en CPU compartida y un VBO propio
    // con solo los vértices que usa este atuendo (renumerados a 16 bits)
    std::shared_ptr<std::vector<ModelVert>> cpu;
    unsigned privVbo = 0;
  };
  void uploadModelIndices(GpuModel& m, const uint32_t* idx, int ni);
  std::vector<uint16_t> idx16_;
  std::vector<int32_t> remap_;
  std::vector<ModelVert> remapVerts_;  // conversión de índices para GLES2 sin índices de 32 bits
  std::vector<GpuModel> models_;
  unsigned progMod_ = 0, progBloom_ = 0, progModShadow_ = 0;
  float modelSpec_ = 0.3f;
  float modelLook_[3] = {0.3f, 48.0f, 0.0f};
  int umLook_ = -1;
  int msaa_ = 0;                      // muestras reales del búfer multimuestra (0 = sin MSAA)
  bool needTex_ = false;              // hay textura de resolución (escala < 1 o resplandor)
  unsigned resFbo_ = 0, msColorRb_ = 0, bloomTex_[2] = {0, 0}, bloomFbo_[2] = {0, 0};
  int bw_ = 0, bh_ = 0;
  unsigned dynTex_ = 0, dynFbo_ = 0;
  // luz horneada, luz lineal del ambiente y resolución dinámica
  struct LitLoc { int vp, shVP, eye, fogCol, sunCol, sunDir, hemiS, hemiG, fog, shTex, dyTex, shCfg, dyXf, dyCfg, sky, skyK, pr, prL, prD; };
  LitLoc lit_[3]{};
  bool buildQualityPrograms();
  void loadLightTextures();
  void setupLight();
  void applyLit(int prog, const Mat4& vp, float fogDen, bool shadows, const ProbeSample& pr);
  ProbeSample probeAt(const Vec3& p) const;
  Quality builtFor_ = Quality::Alta;
  LightData light_;
  std::string mapId_;
  unsigned lightTex_[2] = {0, 0};
  int paintTex_ = -1;
  ProbeSample eyeProbe_;
  Vec3 sunL_, skyL_, gndL_, fogL_, skyTintL_, skyRefK_;
  float studio_ = 0, expo_ = 1, glowK_ = 1, lampK_ = 1, camYaw_ = 0, shW_ = 100, shH_ = 100, dynXf_[4] = {1, 1, 0, 0};
  bool msrtt_ = false;
  int aw_ = 1, ah_ = 1;               // parte del búfer que se dibuja este fotograma
  float dynK_ = 1, avgDt_ = 0.016f, slowT_ = 0, fastT_ = 0, sinceUp_ = 100, upWait_ = 6;
  int shadowFrame_ = 0, dynSize_ = 0, uBloomTex_ = -1, uBloomDir_ = -1, uBloomMode_ = -1, uBloomUvS_ = -1, uSdbVP_ = -1, uSdbBones_ = -1;
  int uMat_ = -1, uLA_ = -1, uLB_ = -1, uLK_ = -1, umSpec_ = -1, umPaint_ = -1, uSkyFog_ = -1, uSkySunC_ = -1, uSkySunD_ = -1, uBlitBloom_ = -1, uBlitPx_ = -1, uBlitUvS_ = -1;
  float maxAniso_ = 1;
  struct DynCaster { int id; int n; Mat4 bones[16]; };
  std::vector<DynCaster> casters_, castersPrev_;
  int umBones_ = -1, umPal_ = -1, umTint_ = -1;
  Mat4 curVP_{};
  float curFog_ = 0;
  bool curShadows_ = true;
  unsigned progSky_ = 0, progShadow_ = 0, whiteTex_ = 0, skyTex_ = 0, shadowFbo_ = 0, shadowTex_ = 0;
  int shadowSize_ = 0;
  bool shadowDirty_ = false, hasSky_ = false;
  float skyRot_ = 0;
  Look look_;
  Mat4 shadowVP_{};
  Vec3 bmin_, bmax_;
  std::vector<unsigned> texIds_, nrmIds_;  // texturas del mapa (índice = RMat::tex) y sus mapas de normales (0 = sin relieve)
  std::vector<std::string> texNames_;
  std::vector<RMat> rmats_;
  int uNrm_ = -1, uTex_ = -1, uSkyTex_ = -1, uSkyR_ = -1, uSkyU_ = -1, uSkyF_ = -1, uSkyTint_ = -1, uSkyRot_ = -1, uSdVP_ = -1, uBase_ = -1, uEmit_ = -1;
  int uHudScr_ = -1, uHudTex_ = -1, uHudFont_ = -1, uBlitTex_ = -1;
  int ufVP_ = -1;
  unsigned objVao_ = 0, objVbo_ = 0, fxVao_ = 0, fxVbo_ = 0;
  unsigned fbo_ = 0, colorTex_ = 0, depthRb_ = 0;
  unsigned embTex_ = 0;
  int embCols_ = 1, embRows_ = 1, umEmbRect_ = -1, umEmbTex_ = -1;
  float embRect_[4] = {0, 0, 0, 0};
  unsigned hudVao_ = 0, hudVbo_ = 0, blitVao_ = 0, blitVbo_ = 0, hudTex_ = 0, fontTex_ = 0;
  std::vector<Batch> batches_;
  std::vector<std::pair<int, int>> runs_;  // drawBatches: tramos visibles (primero, cuántos)
  Mat4 vp_{};
  Vec3 eye_;
  bool mapReady_ = false;
  static constexpr int kMaxObjVerts = 16384, kMaxFxVerts = 12288, kMaxHudVerts = 48000;
  ObjVert obj_[kMaxObjVerts];
  FxVert fxA_[kMaxFxVerts], fxB_[kMaxFxVerts];  // A: alfa normal (marcas), B: aditivo
  int objN_ = 0, fxAN_ = 0, fxBN_ = 0;
  Vec3 camR_{1, 0, 0}, camU_{0, 1, 0};
  Mat4 worldVP_{};
  float hudVerts_[kMaxHudVerts * 8];  // x,y,u,v,r,g,b,a por vértice
  int hudCount_ = 0;                  // vértices
  bool inited_ = false;
};

}  // namespace av
