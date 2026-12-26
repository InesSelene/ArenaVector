#include "renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "gl_api.h"
#include "assets.h"
#include "diag.h"
#include "gpu.h"
#include "shaders.h"

#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#ifdef ARENA_ANDROID
#include <EGL/egl.h>
#include <GLES2/gl2ext.h>
#include <android/log.h>
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "arenavector", __VA_ARGS__)
#else
#define LOGE(...) (std::fprintf(stderr, __VA_ARGS__), std::fputc('\n', stderr))
#endif

#ifndef ARENA_ANDROID
#define X(T, N) T N = nullptr;
AV_GL_FUNCS(X)
#undef X
namespace av {
static void* (*sGetProc)(const char*) = nullptr;
bool glLoadFunctions(void* (*getProc)(const char*)) {
  sGetProc = getProc;
  bool ok = true;
#define X(T, N) { N = (T)getProc(#N); if (!N) { LOGE("Falta la función GL %s", #N); ok = false; } }
  AV_GL_FUNCS(X)
#undef X
  return ok;
}
}  // namespace av
#endif

namespace av {

static std::string gDefs;  // AV_HQ / AV_PCF / AV_ULTRA según la calidad (lo fija buildQualityPrograms)

static unsigned compile(unsigned type, const char* body, bool fast, const char* fragBody = nullptr) {
  const bool frag = type == GL_FRAGMENT_SHADER;
  const std::string head = shaderPrelude(frag, fast) + gDefs, text = shaderTranslate(body, frag, fragBody, shaderFragMediump(fast));
  const char* srcs[2] = {head.c_str(), text.c_str()};
  unsigned s = glCreateShader(type);
  glShaderSource(s, 2, srcs, nullptr);
  glCompileShader(s);
  int ok = 0;
  glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char log[1024] = {0};
    glGetShaderInfoLog(s, sizeof log, nullptr, log);
    LOGE("Error de shader (%s): %s", frag ? "fragmento" : "vértice", log);
    diagLog("ERROR de shader (%s): %s", frag ? "fragmento" : "vértice", log);
    glDeleteShader(s);
    return 0;
  }
  return s;
}

/// Enlaza por nombre los atributos de las líneas «layout(location=N) in tipo nombre;» (GLSL ES 1.00 no tiene layout).
static void bindAttribs(unsigned p, const char* vs) {
  for (const char* q = std::strstr(vs, "layout(location="); q; q = std::strstr(q + 1, "layout(location=")) {
    const int loc = std::atoi(q + 16);
    const char* in = std::strstr(q, ") in ");
    const char* semi = in ? std::strchr(in, ';') : nullptr;
    if (!in || !semi) continue;
    const char* e = semi;
    while (e > in && (e[-1] == ' ')) --e;
    const char* b = e;
    while (b > in && b[-1] != ' ') --b;
    glBindAttribLocation(p, (unsigned)loc, std::string(b, e).c_str());
  }
}

static unsigned program(const char* vs, const char* fs, bool fast = false) {
  unsigned v = compile(GL_VERTEX_SHADER, vs, fast, fs), f = compile(GL_FRAGMENT_SHADER, fs, fast);
  if (!v || !f) { if (v) glDeleteShader(v); if (f) glDeleteShader(f); return 0; }
  unsigned p = glCreateProgram();
  glAttachShader(p, v); glAttachShader(p, f);
  bindAttribs(p, vs);
  glLinkProgram(p);
  glDeleteShader(v); glDeleteShader(f);
  int ok = 0;
  glGetProgramiv(p, GL_LINK_STATUS, &ok);
  if (!ok) {
    char log[1024] = {0};
    glGetProgramInfoLog(p, sizeof log, nullptr, log);
    LOGE("Error al enlazar: %s", log);
    diagLog("ERROR al enlazar un programa: %s", log);
    glDeleteProgram(p);
    return 0;
  }
  return p;
}

/// Formatos según el contexto: GLES2 solo admite formatos sin tamaño (GL_RGBA, GL_LUMINANCE) y profundidad de 16 bits sin OES_depth24.
/// Programas que cambian con la calidad (mapa, modelos, objetos y composición).
bool Renderer::buildQualityPrograms() {
  gDefs.clear();
  if (hqOf(quality_) && gpu().es != 2) gDefs += "#define AV_HQ 1\n";
  if (quality_ >= Quality::Alta) gDefs += "#define AV_PCF 1\n";
  if (quality_ == Quality::Ultra) gDefs += "#define AV_ULTRA 1\n";
  const unsigned sc = program(kSceneVS, kSceneFS), md = program(kModVS, kModFS), ob = program(kObjVS, kObjFS), bl = program(kBlitVS, kBlitFS);
  gDefs.clear();
  if (!sc || !md || !ob || !bl) { for (unsigned p : {sc, md, ob, bl}) if (p) glDeleteProgram(p); return false; }
  for (unsigned p : {progScene_, progMod_, progObj_, progBlit_}) if (p) glDeleteProgram(p);
  progScene_ = sc; progMod_ = md; progObj_ = ob; progBlit_ = bl;
  auto U = [](unsigned p, const char* n) { return glGetUniformLocation(p, n); };
  const unsigned pr[3] = {progScene_, progObj_, progMod_};
  for (int i = 0; i < 3; ++i) {
    LitLoc& l = lit_[i];
    const unsigned p = pr[i];
    l.vp = U(p, "uVP"); l.shVP = U(p, "uShVP"); l.eye = U(p, "uEye"); l.fogCol = U(p, "uFogCol"); l.sunCol = U(p, "uSunCol"); l.sunDir = U(p, "uSunDir");
    l.hemiS = U(p, "uHemiS"); l.hemiG = U(p, "uHemiG"); l.fog = U(p, "uFog"); l.shTex = U(p, "uShTex"); l.dyTex = U(p, "uDyTex"); l.shCfg = U(p, "uShCfg");
    l.dyXf = U(p, "uDyXf"); l.dyCfg = U(p, "uDyCfg"); l.sky = U(p, "uSky"); l.skyK = U(p, "uSkyK"); l.pr = U(p, "uPr"); l.prL = U(p, "uPrL"); l.prD = U(p, "uPrD");
  }
  uBase_ = U(progScene_, "uBase"); uEmit_ = U(progScene_, "uEmit"); uMat_ = U(progScene_, "uMat"); uTex_ = U(progScene_, "uTex"); uNrm_ = U(progScene_, "uNrm");
  uLA_ = U(progScene_, "uLA"); uLB_ = U(progScene_, "uLB"); uLK_ = U(progScene_, "uLK");
  umBones_ = U(progMod_, "uBones[0]"); umPal_ = U(progMod_, "uPal[0]"); umTint_ = U(progMod_, "uTint"); umLook_ = U(progMod_, "uLook"); umSpec_ = U(progMod_, "uSpec");
  umEmbRect_ = U(progMod_, "uEmbRect"); umEmbTex_ = U(progMod_, "uEmb"); umPaint_ = U(progMod_, "uPaint");
  uBlitTex_ = U(progBlit_, "uTex"); uBlitBloom_ = U(progBlit_, "uBloom"); uBlitPx_ = U(progBlit_, "uPx"); uBlitUvS_ = U(progBlit_, "uUvS");
  builtFor_ = quality_;
  return true;
}

static GLint texRGBA() { return gpu().es == 2 ? GL_RGBA : GL_RGBA8; }
static GLenum depthRbFmt() { return gpu().es == 2 && !gpu().depth24 ? GL_DEPTH_COMPONENT16 : GL_DEPTH_COMPONENT24; }
static bool isPot(int v) { return v > 0 && (v & (v - 1)) == 0; }

bool Renderer::init() {
  if (gpu().es == 2) quality_ = Quality::Baja;
  maxAniso_ = 1;
  progHud_ = program(kHudVS, kHudFS);
  progBloom_ = program(kBlitVS, kBloomFS, true);
  progModShadow_ = program(kModShadowVS, kShadowFS);
  progFx_ = program(kFxVS, kFxFS, true);
  progSky_ = program(kSkyVS, kSkyFS);
  progShadow_ = program(kShadowVS, kShadowFS);
  if (!progBloom_ || !progModShadow_ || !progHud_ || !progFx_ || !progSky_ || !progShadow_ || !buildQualityPrograms()) return false;
  auto U = [](unsigned p, const char* n) { return glGetUniformLocation(p, n); };
  uSkyTex_ = U(progSky_, "uTex"); uSkyR_ = U(progSky_, "uR"); uSkyU_ = U(progSky_, "uU"); uSkyF_ = U(progSky_, "uF"); uSkyTint_ = U(progSky_, "uTint"); uSkyRot_ = U(progSky_, "uRot");
  uSkyFog_ = U(progSky_, "uFogC"); uSkySunC_ = U(progSky_, "uSunC"); uSkySunD_ = U(progSky_, "uSunD");
  uSdVP_ = U(progShadow_, "uSdVP");
  uHudScr_ = U(progHud_, "uScr"); uHudTex_ = U(progHud_, "uTex"); uHudFont_ = U(progHud_, "uFont");
  ufVP_ = U(progFx_, "uVP");
  uBloomTex_ = U(progBloom_, "uTex"); uBloomDir_ = U(progBloom_, "uDir"); uBloomMode_ = U(progBloom_, "uMode"); uBloomUvS_ = U(progBloom_, "uUvS");
  uSdbVP_ = U(progModShadow_, "uSdVP"); uSdbBones_ = U(progModShadow_, "uBones[0]");
  casters_.reserve(24); castersPrev_.reserve(24);

  objVao_ = vaoNew();
  glGenBuffers(1, &objVbo_);
  vaoBind(objVao_);
  glBindBuffer(GL_ARRAY_BUFFER, objVbo_);
  glBufferData(GL_ARRAY_BUFFER, sizeof obj_, nullptr, GL_STREAM_DRAW);
  vaoAttrib(0, 3, GL_FLOAT, false, sizeof(ObjVert), 0);
  vaoAttrib(1, 4, GL_BYTE, true, sizeof(ObjVert), 12);
  vaoAttrib(2, 4, GL_UNSIGNED_BYTE, true, sizeof(ObjVert), 16);
  fxVao_ = vaoNew();
  glGenBuffers(1, &fxVbo_);
  vaoBind(fxVao_);
  glBindBuffer(GL_ARRAY_BUFFER, fxVbo_);
  glBufferData(GL_ARRAY_BUFFER, sizeof fxA_, nullptr, GL_STREAM_DRAW);
  vaoAttrib(0, 3, GL_FLOAT, false, sizeof(FxVert), 0);
  vaoAttrib(1, 4, GL_UNSIGNED_BYTE, true, sizeof(FxVert), 12);

  hudVao_ = vaoNew();
  glGenBuffers(1, &hudVbo_);
  vaoBind(hudVao_);
  glBindBuffer(GL_ARRAY_BUFFER, hudVbo_);
  glBufferData(GL_ARRAY_BUFFER, sizeof hudVerts_, nullptr, GL_STREAM_DRAW);
  vaoAttrib(0, 2, GL_FLOAT, false, 8 * sizeof(float), 0);
  vaoAttrib(1, 2, GL_FLOAT, false, 8 * sizeof(float), 2 * sizeof(float));
  vaoAttrib(2, 4, GL_FLOAT, false, 8 * sizeof(float), 4 * sizeof(float));
  blitVao_ = vaoNew();
  {  // triángulo de pantalla completa (cielo, copia, resplandor): en GLES2 no hay gl_VertexID
    const float corners[6] = {0, 0, 2, 0, 0, 2};
    glGenBuffers(1, &blitVbo_);
    vaoBind(blitVao_);
    glBindBuffer(GL_ARRAY_BUFFER, blitVbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof corners, corners, GL_STATIC_DRAW);
    vaoAttrib(0, 2, GL_FLOAT, false, 2 * sizeof(float), 0);
    vaoBind(0);
  }
  {  // textura blanca de 1x1 para los materiales sin textura
    const uint8_t white[4] = {255, 255, 255, 255};
    glGenTextures(1, &whiteTex_);
    glBindTexture(GL_TEXTURE_2D, whiteTex_);
    glTexImage2D(GL_TEXTURE_2D, 0, texRGBA(), 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, white);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  }
  inited_ = true;
  return true;
}

void Renderer::destroyTargets() {
  if (fbo_) glDeleteFramebuffers(1, &fbo_);
  if (resFbo_) glDeleteFramebuffers(1, &resFbo_);
  if (colorTex_) glDeleteTextures(1, &colorTex_);
  if (depthRb_) glDeleteRenderbuffers(1, &depthRb_);
  if (msColorRb_) glDeleteRenderbuffers(1, &msColorRb_);
  for (int i = 0; i < 2; ++i) {
    if (bloomFbo_[i]) glDeleteFramebuffers(1, &bloomFbo_[i]);
    if (bloomTex_[i]) glDeleteTextures(1, &bloomTex_[i]);
    bloomFbo_[i] = bloomTex_[i] = 0;
  }
  fbo_ = resFbo_ = colorTex_ = depthRb_ = msColorRb_ = 0;
  msaa_ = 0; needTex_ = false; msrtt_ = false;
}

static void texFilter(unsigned t, int filter) {
  glBindTexture(GL_TEXTURE_2D, t);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

// --- EXT_multisampled_render_to_texture (resolución implícita del MSAA) ---
typedef void (*MsRbFn)(GLenum, GLsizei, GLenum, GLsizei, GLsizei);
typedef void (*MsTexFn)(GLenum, GLenum, GLenum, GLuint, GLint, GLsizei);
static MsRbFn sMsRb = nullptr;
static MsTexFn sMsTex = nullptr;
static bool sMsOff = false;
static bool msrttInit() {
  if (sMsOff || gpu().es != 3 || !gpu().hasExt("GL_EXT_multisampled_render_to_texture")) return false;
#ifdef ARENA_ANDROID
  sMsRb = (MsRbFn)eglGetProcAddress("glRenderbufferStorageMultisampleEXT"); sMsTex = (MsTexFn)eglGetProcAddress("glFramebufferTexture2DMultisampleEXT");
#else
  sMsRb = (MsRbFn)sGetProc("glRenderbufferStorageMultisampleEXT"); sMsTex = (MsTexFn)sGetProc("glFramebufferTexture2DMultisampleEXT");
#endif
  return sMsRb && sMsTex;
}
static void msrttDepth(int samples, int w, int h) { sMsRb(GL_RENDERBUFFER, samples, GL_DEPTH_COMPONENT24, w, h); }
static void msrttColor(unsigned tex, int samples) { sMsTex(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0, samples); }
static void msrttOff() { sMsOff = true; }
/// La profundidad no se usa después del fotograma: que la GPU no la escriba a RAM.
static void discardDepth() {
#ifdef ARENA_ANDROID
  if (gpu().es == 3) { const GLenum a = GL_DEPTH_ATTACHMENT; glInvalidateFramebuffer(GL_FRAMEBUFFER, 1, &a); }
#endif
}

/// Objetivos de render: escena (multimuestra en Media/Alta), textura de resolución (escala < 1 o resplandor) y dos texturas de 1/4 para el resplandor.
void Renderer::createTargets() {
  destroyTargets();
  const float sc = renderScaleOf(quality_);
  rw_ = std::max(1, (int)(w_ * sc)); rh_ = std::max(1, (int)(h_ * sc));
  if (sc >= 0.999f) { rw_ = w_; rh_ = h_; }
  needTex_ = true;  // la composición final (nitidez, resplandor, tramado) lee siempre de la textura
  int samples = gpu().msaa ? msaaOf(quality_) : 0;
  if (samples > 0) {
    GLint maxS = 0;
    glGetIntegerv(GL_MAX_SAMPLES, &maxS);
    samples = std::min(samples, (int)maxS);
    if (samples < 2) samples = 0;
  }
  auto fail = [&]() { LOGE("FBO incompleto: se renderiza a pantalla completa"); destroyTargets(); rw_ = w_; rh_ = h_; };
  if (needTex_) {
    glGenTextures(1, &colorTex_);
    glBindTexture(GL_TEXTURE_2D, colorTex_);
    glTexImage2D(GL_TEXTURE_2D, 0, texRGBA(), rw_, rh_, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    texFilter(colorTex_, GL_LINEAR);
  }
  glGenFramebuffers(1, &fbo_);
  glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
  glGenRenderbuffers(1, &depthRb_);
  glBindRenderbuffer(GL_RENDERBUFFER, depthRb_);
  msrtt_ = samples && msrttInit();
  if (msrtt_) {  // MSAA resuelto dentro de la memoria de tile (Adreno/Mali/PowerVR): no se escribe el búfer multimuestra a RAM
    msrttDepth(samples, rw_, rh_);
    msrttColor(colorTex_, samples);
  } else if (samples) {
    glGenRenderbuffers(1, &msColorRb_);
    glBindRenderbuffer(GL_RENDERBUFFER, msColorRb_);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA8, rw_, rh_);
    glBindRenderbuffer(GL_RENDERBUFFER, depthRb_);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH_COMPONENT24, rw_, rh_);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, msColorRb_);
  } else {
    glRenderbufferStorage(GL_RENDERBUFFER, depthRbFmt(), rw_, rh_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorTex_, 0);
  }
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depthRb_);
  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (msrtt_) { msrttOff(); createTargets(); return; }
    if (samples) {  // sin MSAA en este equipo: se reintenta sin multimuestra
      destroyTargets();
      const int keep = 0; (void)keep;
      rw_ = std::max(1, (int)(w_ * sc)); rh_ = std::max(1, (int)(h_ * sc));
      if (sc >= 0.999f) { rw_ = w_; rh_ = h_; }
      needTex_ = true;  // sin multimuestra hay que pasar por textura
      glGenTextures(1, &colorTex_);
      glBindTexture(GL_TEXTURE_2D, colorTex_);
      glTexImage2D(GL_TEXTURE_2D, 0, texRGBA(), rw_, rh_, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
      texFilter(colorTex_, GL_LINEAR);
      glGenFramebuffers(1, &fbo_);
      glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
      glGenRenderbuffers(1, &depthRb_);
      glBindRenderbuffer(GL_RENDERBUFFER, depthRb_);
      glRenderbufferStorage(GL_RENDERBUFFER, depthRbFmt(), rw_, rh_);
      glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorTex_, 0);
      glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depthRb_);
      if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { fail(); return; }
      samples = 0;
    } else { fail(); return; }
  }
  msaa_ = samples;
  if (samples && !msrtt_) {  // destino de la resolución del multimuestra
    glGenFramebuffers(1, &resFbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, resFbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorTex_, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { glBindFramebuffer(GL_FRAMEBUFFER, 0); fail(); return; }
  }
  if (bloomOf(quality_)) {
    const int div = quality_ >= Quality::Alta ? 4 : 8;  // Media: mitad de resolución que Alta (más barato)
    bw_ = std::max(1, rw_ / div); bh_ = std::max(1, rh_ / div);
    for (int i = 0; i < 2; ++i) {
      glGenTextures(1, &bloomTex_[i]);
      glBindTexture(GL_TEXTURE_2D, bloomTex_[i]);
      glTexImage2D(GL_TEXTURE_2D, 0, texRGBA(), bw_, bh_, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
      texFilter(bloomTex_[i], GL_LINEAR);
      glGenFramebuffers(1, &bloomFbo_[i]);
      glBindFramebuffer(GL_FRAMEBUFFER, bloomFbo_[i]);
      glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, bloomTex_[i], 0);
    }
  }
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Renderer::resize(int w, int h) {
  w_ = w; h_ = h;
  if (inited_) createTargets();
}

void Renderer::reloadMapTextures() {
  for (size_t i = 0; i < texNames_.size(); ++i) {
    if (texIds_[i]) glDeleteTextures(1, &texIds_[i]);
    if (nrmIds_[i]) glDeleteTextures(1, &nrmIds_[i]);
    unsigned nt = 0;
    texIds_[i] = loadMapTexture(texNames_[i], nt);
    nrmIds_[i] = nt;
  }
  loadLightTextures();
  applyAniso();
}

void Renderer::setQuality(Quality q) {
  if (gpu().es == 2) q = Quality::Baja;  // GLES2: sin sombras, MSAA, resplandor ni relieve; solo la escala de Baja
  const bool shadowChange = shadowSizeOf(q) != shadowSizeOf(quality_);
  const bool texChange = texSizeOf(q) != texSizeOf(quality_) || bumpOf(q) != bumpOf(quality_);
  quality_ = q;
  if (inited_ && builtFor_ != q && !buildQualityPrograms()) { quality_ = builtFor_; LOGE("Los shaders de esa calidad no compilan: se mantiene la anterior"); return; }
  dynK_ = 1.0f; slowT_ = fastT_ = 0;
  if (inited_ && mapReady_ && texChange) reloadMapTextures();
  if (inited_ && w_ > 0) createTargets();
  if (inited_) { applyAniso(); if (shadowChange || dynShadowSizeOf(q) != dynSize_) shadowDirty_ = true; }
}

/// Filtrado anisotrópico de las texturas del mapa según la calidad (si el equipo lo ofrece: EXT_texture_filter_anisotropic).
void Renderer::applyAniso() {
  if (maxAniso_ <= 0) return;
  if (!gpu().aniso && gpu().es != 0) { maxAniso_ = 0; return; }
  if (maxAniso_ == 1) {  // primera vez: preguntar el máximo (si la extensión no existe se limpia el error y se queda en 0)
    GLfloat mx = 0;
    while (glGetError() != GL_NO_ERROR) {}
    glGetFloatv(0x84FF /* GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT */, &mx);
    if (glGetError() != GL_NO_ERROR || mx < 1) { maxAniso_ = 0; return; }
    maxAniso_ = mx;
  }
  const float a = std::min(anisoOf(quality_), maxAniso_);
  for (unsigned t : texIds_) { glBindTexture(GL_TEXTURE_2D, t); glTexParameterf(GL_TEXTURE_2D, 0x84FE /* GL_TEXTURE_MAX_ANISOTROPY_EXT */, a); }
  for (unsigned t : nrmIds_) if (t) { glBindTexture(GL_TEXTURE_2D, t); glTexParameterf(GL_TEXTURE_2D, 0x84FE /* GL_TEXTURE_MAX_ANISOTROPY_EXT */, a); }
}

/// Decodifica PNG/JPEG a RGBA y lo reduce a la mitad hasta que quepa en maxSide (0 = sin límite).
static bool decodeImage(const std::string& rel, int maxSide, std::vector<uint8_t>& px, int& w, int& h) {
  std::vector<uint8_t> file;
  if (!assetRead(rel, file)) return false;
  int n = 0;
  uint8_t* raw = stbi_load_from_memory(file.data(), (int)file.size(), &w, &h, &n, 4);
  if (!raw) { LOGE("Textura no válida: %s", rel.c_str()); return false; }
  px.assign(raw, raw + (size_t)w * h * 4);
  stbi_image_free(raw);
  while (maxSide > 0 && (w > maxSide || h > maxSide) && w % 2 == 0 && h % 2 == 0) {  // reducción 2x2 (promedio) en el sitio
    const int W2 = w / 2, H2 = h / 2;
    for (int y = 0; y < H2; ++y) for (int x = 0; x < W2; ++x) for (int c = 0; c < 4; ++c) {
      const size_t i0 = ((size_t)(2 * y) * w + 2 * x) * 4 + c;
      px[((size_t)y * W2 + x) * 4 + c] = (uint8_t)((px[i0] + px[i0 + 4] + px[i0 + (size_t)w * 4] + px[i0 + (size_t)w * 4 + 4] + 2) / 4);
    }
    w = W2; h = H2;
  }
  return true;
}

static unsigned uploadRGBA(const uint8_t* px, int w, int h, bool mips, bool repeatU, bool repeatV) {
  unsigned t = 0;
  glGenTextures(1, &t);
  glBindTexture(GL_TEXTURE_2D, t);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glTexImage2D(GL_TEXTURE_2D, 0, texRGBA(), w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
  // GLES2 sin OES_texture_npot: una textura NPOT con repetición o mipmaps queda «incompleta» (negra). Se usa sujeción y sin mipmaps.
  const bool npotLimit = !gpu().npot && (!isPot(w) || !isPot(h));
  if (npotLimit) mips = repeatU = repeatV = false;
  if (mips) glGenerateMipmap(GL_TEXTURE_2D);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mips ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, repeatU ? GL_REPEAT : GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, repeatV ? GL_REPEAT : GL_CLAMP_TO_EDGE);
  return t;
}

unsigned Renderer::loadTexture(const std::string& rel, bool repeat) {
  std::vector<uint8_t> px;
  int w = 0, h = 0;
  if (!decodeImage(rel, 0, px, w, h)) { LOGE("Falta la textura %s", rel.c_str()); return 0; }
  return uploadRGBA(px.data(), w, h, repeat, true, repeat);
}

/// Textura del mapa (data/native/textures/<n>_c.jpg y, en Media o más, <n>_n.jpg con normal y rugosidad).
unsigned Renderer::loadMapTexture(const std::string& name, unsigned& normalTex) {
  normalTex = 0;
  std::vector<uint8_t> px;
  int w = 0, h = 0;
  const int side = texSizeOf(quality_);
  if (!decodeImage("native/textures/" + name + "_c.jpg", side, px, w, h) && !decodeImage("textures/" + name + ".png", side, px, w, h)) { LOGE("Falta la textura %s", name.c_str()); return 0; }
  const unsigned color = uploadRGBA(px.data(), w, h, true, true, true);
  if (bumpOf(quality_) && decodeImage("native/textures/" + name + "_n.jpg", side, px, w, h)) normalTex = uploadRGBA(px.data(), w, h, true, true, true);
  return color;
}

/// Mapas de luz horneada del mapa actual (mitad de tamaño en Baja) o, si faltan, un color neutro.
void Renderer::loadLightTextures() {
  for (unsigned& t : lightTex_) { if (t) glDeleteTextures(1, &t); t = 0; }
  const uint8_t neutral[2][4] = {{190, 90, 255, 255}, {0, 0, 0, 255}};
  for (int i = 0; i < 2; ++i) {
    std::vector<uint8_t> px;
    int w = 0, h = 0;
    const int side = (quality_ == Quality::Baja ? 1024 : 2048) >> i;
    if (light_.ok() && decodeImage("native/light/" + mapId_ + (i ? "_b.jpg" : "_a.jpg"), side, px, w, h)) {
      lightTex_[i] = uploadRGBA(px.data(), w, h, gpu().es != 2, false, false);
      if (gpu().es != 2) glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 2);  // más reducción mezclaría cartas vecinas
    } else lightTex_[i] = uploadRGBA(neutral[i], 1, 1, false, false, false);
  }
}

/// Follaje: reparte hojas (rombos doblados, geometría opaca: sin transparencias ni alpha test, baratas en GPU móvil) sobre las bolas de las
/// copas y arbustos. Heredan la luz horneada del punto de la bola donde nacen. perM2 = hojas por metro cuadrado.
static void addLeaves(std::vector<uint8_t>& vb, std::vector<uint32_t>& idx, float perM2) {
  const std::vector<uint32_t> base = idx;
  uint32_t rs = 2463534242u ^ (uint32_t)vb.size();
  auto rnd = [&] { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return (float)(rs & 0xffffff) / 16777216.0f; };
  struct V { Vec3 p; int8_t n[4]; float uv[2]; uint16_t lm[2]; };
  static_assert(sizeof(V) == 28, "formato de vértice del mapa");
  float acc = 0;
  for (size_t t = 0; t + 2 < base.size(); t += 3) {
    V v[3];
    for (int k = 0; k < 3; ++k) std::memcpy(&v[k], &vb[(size_t)base[t + k] * 28], 28);
    const Vec3 c = cross(v[1].p - v[0].p, v[2].p - v[0].p);
    acc += length(c) * 0.5f * perM2;
    for (; acc >= 1.0f; acc -= 1.0f) {
      float a = rnd(), b = rnd();
      if (a + b > 1) { a = 1 - a; b = 1 - b; }
      const float w[3] = {1 - a - b, a, b};
      Vec3 p{0, 0, 0}, n{0, 0, 0};
      float lu = 0, lv = 0;
      for (int k = 0; k < 3; ++k) {
        p = p + v[k].p * w[k]; n = n + Vec3{(float)v[k].n[0], (float)v[k].n[1], (float)v[k].n[2]} * w[k];
        lu += (float)v[k].lm[0] * w[k]; lv += (float)v[k].lm[1] * w[k];
      }
      n = normalize(n);
      const Vec3 rv = normalize(Vec3{rnd() - 0.5f, rnd() - 0.5f, rnd() - 0.5f} + Vec3{0.001f, 0, 0});
      const Vec3 dir = normalize(n * (0.35f + rnd() * 0.7f) + rv * 0.9f), side = normalize(cross(dir, normalize(n + rv * 0.7f)));
      const float L = 0.16f + rnd() * 0.16f, W = L * (0.24f + rnd() * 0.12f);
      const Vec3 up = cross(side, dir), o = p - n * 0.03f;
      const Vec3 q[4] = {o, o + dir * (L * 0.5f) + side * W + up * (W * 0.35f), o + dir * L - n * (L * 0.12f), o + dir * (L * 0.5f) - side * W + up * (W * 0.35f)};
      Vec3 ln = normalize(n + up * 0.45f + rv * 0.2f);
      const float tone = rnd() * 66.0f - 26.0f;
      const uint32_t i0 = (uint32_t)(vb.size() / 28);
      for (int k = 0; k < 4; ++k) {
        V o2;
        o2.p = q[k];
        o2.n[0] = (int8_t)(ln.x * 127); o2.n[1] = (int8_t)(ln.y * 127); o2.n[2] = (int8_t)(ln.z * 127);
        o2.n[3] = (int8_t)(tone + (k == 0 ? -34.0f : (k == 2 ? 16.0f : 0.0f)));
        o2.uv[0] = (float)(k == 1) * 0.1f + a; o2.uv[1] = (float)(k == 2) * 0.1f + b;
        o2.lm[0] = (uint16_t)lu; o2.lm[1] = (uint16_t)lv;
        const uint8_t* s = (const uint8_t*)&o2;
        vb.insert(vb.end(), s, s + 28);
      }
      for (uint32_t k : {0u, 1u, 2u, 0u, 2u, 3u}) idx.push_back(i0 + k);
    }
  }
}

void Renderer::uploadMap(const GltfScene& scene, const MapData& map) {
  for (auto& b : batches_) { glDeleteBuffers(1, &b.vbo); glDeleteBuffers(1, &b.ibo); vaoFree(b.vao); }
  batches_.clear();
  for (unsigned t : texIds_) glDeleteTextures(1, &t);
  for (unsigned t : nrmIds_) if (t) glDeleteTextures(1, &t);
  texIds_.clear(); nrmIds_.clear(); texNames_.clear();
  if (skyTex_) { glDeleteTextures(1, &skyTex_); skyTex_ = 0; }
  look_.env = map.env;
  mapId_ = map.id;
  if (!lightLoad(map.id, scene, light_)) { LOGE("Sin luz horneada para %s (ejecuta arena_bake)", map.id.c_str()); diagLog("aviso: sin luz horneada para %s", map.id.c_str()); }
  // --- materiales: tabla del JSON (valores del juego web) o, si falta, los del .glb ---
  rmats_.clear();
  std::map<std::string, int> texIndex;
  auto texId = [&](const std::string& name) {
    auto ti = texIndex.find(name);
    if (ti != texIndex.end()) return ti->second;
    unsigned nt = 0, t = loadMapTexture(name, nt);
    if (!t) return -1;
    texIds_.push_back(t); nrmIds_.push_back(nt); texNames_.push_back(name);
    return texIndex[name] = (int)texIds_.size() - 1;
  };
  paintTex_ = texId("paint");
  for (const GltfMaterial& gm : scene.materials) {
    RMat r;
    std::string tex;
    float spec = 0.3f;
    auto it = map.mats.find(gm.name);
    if (it != map.mats.end()) {
      const MapMat& m = it->second;
      tex = m.tex; spec = m.spec;
      r.base = toLin(m.base); r.alpha = m.alpha; r.unlit = m.unlit; r.u = m.uScale; r.v = m.vScale;
      r.glow = matGlows(m) && m.alpha > 0.999f;
      r.emit = r.glow ? toLin(m.emit) * 3.4f : (m.alpha < 0.999f && m.unlit ? toLin(m.emit) : Vec3{0, 0, 0});  // el «emit» suave de la web lo sustituye la luz horneada
      if (m.unlit) r.base = {0, 0, 0};
      for (int k = 0; k < 3; ++k) r.pulse[k] = m.pulse[k];
    } else {
      r.base = toLin(Vec3{gm.base[0], gm.base[1], gm.base[2]}); r.emit = toLin(Vec3{gm.emissive[0], gm.emissive[1], gm.emissive[2]}); r.alpha = gm.alpha;
    }
    r.blend = r.alpha < 0.999f || gm.blend;
    // superficie: rugosidad (multiplica la del mapa), metal, relieve y metros por repetición
    r.metal = 0; r.rough = 1; r.bump = 1; r.tile = 4;
    if (tex == "metal") { r.metal = 0.78f; r.tile = 2.4f; }
    else if (tex == "wall") r.metal = 0.22f;
    else if (tex == "trim") { r.metal = 0.05f; r.tile = 2; }
    else if (tex == "crate") { r.metal = 0.15f; r.tile = 0; }
    else if (tex == "leaf") { r.tile = 1.6f; r.u = 5; r.v = 3; }
    else if (tex == "water") { r.tile = 7; }
    else if (tex == "lava") { r.tile = 6; }
    else if (tex.empty() && !r.blend && !r.unlit) { tex = "paint"; r.tile = 2; r.metal = spec >= 0.45f ? 0.7f : 0.1f; r.rough = 1.35f - spec; }
    if (!tex.empty()) r.tex = texId(tex);
    r.doubleSided = gm.doubleSided;
    if (gm.name.find("Leaf") != std::string::npos) {  // copas y arbustos: verde natural y hojas sueltas (ver addLeaves)
      r.leaves = true; r.doubleSided = true; r.metal = 0; r.rough = 1.1f;
      r.base = gm.name.back() == '2' ? Vec3{0.30f, 0.42f, 0.09f} : Vec3{0.13f, 0.29f, 0.075f};
    }
    rmats_.push_back(r);
  }
  hasSky_ = false;
  {  // cielo propio del nativo (con mipmaps: los reflejos leen los niveles borrosos) o el de la web
    std::vector<uint8_t> px;
    int w = 0, h = 0;
    skyRot_ = 0;
    bool ok = decodeImage("native/skies/" + map.id + ".jpg", quality_ == Quality::Baja ? 1024 : 2048, px, w, h);
    if (!ok && !map.skyFile.empty()) { ok = decodeImage(map.skyFile, 0, px, w, h); skyRot_ = map.skyRotY; }
    if (ok) { skyTex_ = uploadRGBA(px.data(), w, h, gpu().es != 2, true, false); hasSky_ = true; if (gpu().es != 2) glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); }
  }
  loadLightTextures();
  // --- geometría por material: 28 bytes por vértice (pos 3f, normal 3b + 1, uv 2f, uv de luz 2 x u16) ---
  bmin_ = {1e9f, 1e9f, 1e9f}; bmax_ = {-1e9f, -1e9f, -1e9f};
  struct Mesh { std::vector<uint8_t> vb; std::vector<uint32_t> idx; };
  std::vector<Mesh> meshes(scene.prims.size());
  for (size_t i = 0; i < scene.prims.size(); ++i) {
    const GltfPrim& p = scene.prims[i];
    if (p.hidden || p.idx.empty()) continue;  // hid_: solo colisión
    const RMat& r = rmats_[(size_t)p.material];
    const LightPrim* lp = light_.ok() && !light_.prims[i].remap.empty() ? &light_.prims[i] : nullptr;
    Mesh& M = meshes[i];
    const size_t n = lp ? lp->remap.size() : p.pos.size() / 3;
    M.idx = lp ? lp->idx : p.idx;
    auto src = [&](size_t v) { return lp ? (size_t)lp->remap[v] : v; };
    auto P = [&](size_t v) { const float* q = &p.pos[src(v) * 3]; return Vec3{q[0], q[1], q[2]}; };
    auto N = [&](size_t v) { const float* q = &p.nrm[src(v) * 3]; return Vec3{q[0], q[1], q[2]}; };
    std::vector<float> uv(n * 2, 0.0f);
    for (size_t v = 0; v < n && !p.uv.empty(); ++v) { uv[v * 2] = p.uv[src(v) * 2] * r.u; uv[v * 2 + 1] = p.uv[src(v) * 2 + 1] * r.v; }
    if (r.tile <= 0 && !p.uv.empty()) for (size_t t = 0; t + 2 < M.idx.size(); t += 3) {
      // cajas: el dibujo ocupa la cara entera; en caras alargadas se repite un número entero de veces para que no salga estirado
      const uint32_t* q = &M.idx[t];
      float len[2] = {0, 0};
      for (int k = 0; k < 3; ++k) {
        const size_t a = src(q[k]) * 2, b = src(q[(k + 1) % 3]) * 2;
        const float du = std::fabs(p.uv[a] - p.uv[b]), dv = std::fabs(p.uv[a + 1] - p.uv[b + 1]), l = length(P(q[k]) - P(q[(k + 1) % 3]));
        if (du > 0.01f && dv < 0.01f) len[0] = l / du; else if (dv > 0.01f && du < 0.01f) len[1] = l / dv;
      }
      if (len[0] <= 0 || len[1] <= 0) continue;
      const float ku = std::max(1.0f, std::round(len[0] / len[1])), kv = std::max(1.0f, std::round(len[1] / len[0]));
      for (int k = 0; k < 3; ++k) { uv[q[k] * 2] = p.uv[src(q[k]) * 2] * ku; uv[q[k] * 2 + 1] = p.uv[src(q[k]) * 2 + 1] * kv; }
    }
    if (r.tile > 0 && r.tex >= 0) for (size_t t = 0; t + 2 < M.idx.size(); t += 3) {
      // caras planas: UV en metros del mundo (misma escala en todas las piezas, sin estirar); las curvas conservan las suyas
      const uint32_t* q = &M.idx[t];
      Vec3 f = normalize(cross(P(q[1]) - P(q[0]), P(q[2]) - P(q[0])));
      if (dot(f, N(q[0])) < 0) f = f * -1.0f;
      if (dot(f, N(q[0])) < 0.995f || dot(f, N(q[1])) < 0.995f || dot(f, N(q[2])) < 0.995f) continue;
      const Vec3 T = std::fabs(f.y) > 0.98f ? Vec3{1, 0, 0} : normalize(cross(Vec3{0, 1, 0}, f)), B = cross(T, f);
      for (int k = 0; k < 3; ++k) { uv[q[k] * 2] = dot(P(q[k]), T) / r.tile; uv[q[k] * 2 + 1] = dot(P(q[k]), B) / r.tile; }
    }
    M.vb.resize(n * 28);
    for (size_t v = 0; v < n; ++v) {
      uint8_t* d = &M.vb[v * 28];
      const Vec3 a = P(v), nn = N(v);
      std::memcpy(d, &a, 12);
      const float nc[3] = {nn.x, nn.y, nn.z};
      for (int c = 0; c < 3; ++c) d[12 + c] = (uint8_t)(int8_t)std::lround(clampf(nc[c], -1, 1) * 127.0f);
      d[15] = r.leaves ? (uint8_t)(int8_t)-70 : 0;  // tono por vértice: el interior del follaje queda oscuro
      std::memcpy(d + 16, &uv[v * 2], 8);
      const uint16_t l0[2] = {0, 0};
      std::memcpy(d + 24, lp ? &lp->uv[v * 2] : l0, 4);
      bmin_ = {std::min(bmin_.x, a.x), std::min(bmin_.y, a.y), std::min(bmin_.z, a.z)};
      bmax_ = {std::max(bmax_.x, a.x), std::max(bmax_.y, a.y), std::max(bmax_.z, a.z)};
    }
    if (r.leaves) addLeaves(M.vb, M.idx, quality_ == Quality::Baja ? 14.0f : 34.0f);
  }
  // Sin índices de 32 bits (GLES2 sin OES_element_index_uint) cada lote se parte en trozos de 65 535 vértices como máximo.
  const size_t maxVerts = gpu().uint32Idx ? SIZE_MAX : 65535;
  for (int m = 0; m < (int)rmats_.size(); ++m) {
    size_t pi = 0;
    std::vector<const Mesh*> list, group;
    for (size_t i = 0; i < meshes.size(); ++i) if (scene.prims[i].material == m && !meshes[i].idx.empty()) list.push_back(&meshes[i]);
    while (pi < list.size()) {
      group.clear();
      size_t nv = 0, ni = 0;
      while (pi < list.size()) {
        const size_t n = list[pi]->vb.size() / 28;
        if (!group.empty() && nv + n > maxVerts) break;
        if (n > maxVerts) { diagLog("aviso: pieza del mapa de %zu vértices sin índices de 32 bits: se omite", n); ++pi; continue; }
        group.push_back(list[pi++]); nv += n; ni += group.back()->idx.size();
      }
      if (!ni) continue;
      const bool idx32 = nv > 65535;
      std::vector<uint8_t> vb, ib(ni * (idx32 ? 4 : 2));
      vb.reserve(nv * 28);
      size_t base = 0;
      std::vector<uint32_t> all;
      all.reserve(ni);
      for (const Mesh* g : group) {
        vb.insert(vb.end(), g->vb.begin(), g->vb.end());
        for (uint32_t k : g->idx) all.push_back((uint32_t)base + k);
        base += g->vb.size() / 28;
      }
      Batch b;
      // triángulos agrupados por casilla en planta (el cristal no: su orden de dibujo se ve en la mezcla)
      auto pos = [&](uint32_t v) { Vec3 q; std::memcpy(&q, &vb[(size_t)v * 28], 12); return q; };
      std::map<std::pair<int, int>, std::vector<uint32_t>> cells;
      for (size_t t = 0; t + 2 < all.size(); t += 3) {
        const Vec3 c = (pos(all[t]) + pos(all[t + 1]) + pos(all[t + 2])) * (1.0f / 3.0f);
        const std::pair<int, int> key = rmats_[(size_t)m].blend ? std::pair<int, int>{0, 0} : std::pair<int, int>{(int)std::floor(c.x / kChunk), (int)std::floor(c.z / kChunk)};
        cells[key].insert(cells[key].end(), &all[t], &all[t] + 3);
      }
      size_t io = 0;
      for (const auto& [key, list3] : cells) {
        Chunk c;
        c.first = (int)io; c.count = (int)list3.size();
        c.lo = {1e9f, 1e9f, 1e9f}; c.hi = {-1e9f, -1e9f, -1e9f};
        for (uint32_t id : list3) {
          const Vec3 q = pos(id);
          c.lo = {std::min(c.lo.x, q.x), std::min(c.lo.y, q.y), std::min(c.lo.z, q.z)};
          c.hi = {std::max(c.hi.x, q.x), std::max(c.hi.y, q.y), std::max(c.hi.z, q.z)};
          if (idx32) std::memcpy(&ib[io * 4], &id, 4); else { uint16_t s16 = (uint16_t)id; std::memcpy(&ib[io * 2], &s16, 2); }
          ++io;
        }
        b.chunks.push_back(c);
      }
      b.material = m; b.count = (int)ni; b.idx32 = idx32;
      b.vao = vaoNew(); glGenBuffers(1, &b.vbo); glGenBuffers(1, &b.ibo);
      vaoBind(b.vao);
      glBindBuffer(GL_ARRAY_BUFFER, b.vbo);
      glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)vb.size(), vb.data(), GL_STATIC_DRAW);
      vaoElements(b.ibo);
      glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)ib.size(), ib.data(), GL_STATIC_DRAW);
      vaoAttrib(0, 3, GL_FLOAT, false, 28, 0);
      vaoAttrib(1, 4, GL_BYTE, true, 28, 12);
      vaoAttrib(2, 2, GL_FLOAT, false, 28, 16);
      vaoAttrib(3, 2, GL_UNSIGNED_SHORT, true, 28, 24);
      batches_.push_back(std::move(b));
    }
  }
  vaoBind(0);
  for (LightPrim& p : light_.prims) p = LightPrim{};  // ya están en la GPU: solo se conservan las sondas
  mapReady_ = true;
  shadowDirty_ = true;
  applyAniso();
}

/// Mapa de sombras del sol: proyección ortográfica que encaja la caja del mapa. Se dibuja una sola vez (la dirección del sol no cambia).
void Renderer::buildShadow() {
  shadowDirty_ = false;
  if (shadowTex_) { glDeleteTextures(1, &shadowTex_); shadowTex_ = 0; }
  if (shadowFbo_) { glDeleteFramebuffers(1, &shadowFbo_); shadowFbo_ = 0; }
  if (dynTex_) { glDeleteTextures(1, &dynTex_); dynTex_ = 0; }
  if (dynFbo_) { glDeleteFramebuffers(1, &dynFbo_); dynFbo_ = 0; }
  dynSize_ = 0;
  shadowSize_ = gpu().shadow ? shadowSizeOf(quality_) : 0;  // GLES2: sin texturas de profundidad con comparación
  if (!shadowSize_ || !mapReady_ || batches_.empty()) { shadowSize_ = 0; return; }
  const Vec3 f = normalize(look_.env.sunDir);
  const Vec3 up = std::fabs(f.y) > 0.99f ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
  const Vec3 r = normalize(cross(f, up)), u = cross(r, f);
  float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f, z0 = 1e9f, z1 = -1e9f;
  for (int i = 0; i < 8; ++i) {
    const Vec3 p{(i & 1) ? bmax_.x : bmin_.x, (i & 2) ? bmax_.y : bmin_.y, (i & 4) ? bmax_.z : bmin_.z};
    const float x = dot(r, p), y = dot(u, p), z = -dot(f, p);
    x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); z0 = std::min(z0, z); z1 = std::max(z1, z);
  }
  const float nearP = -z1 - 2.0f, farP = -z0 + 2.0f;
  Mat4 view = Mat4::identity();
  view.m[0] = r.x; view.m[4] = r.y; view.m[8] = r.z;
  view.m[1] = u.x; view.m[5] = u.y; view.m[9] = u.z;
  view.m[2] = -f.x; view.m[6] = -f.y; view.m[10] = -f.z;
  Mat4 pr{};
  pr.m[0] = 2.0f / (x1 - x0); pr.m[5] = 2.0f / (y1 - y0); pr.m[10] = -2.0f / (farP - nearP);
  pr.m[12] = -(x1 + x0) / (x1 - x0); pr.m[13] = -(y1 + y0) / (y1 - y0); pr.m[14] = -(farP + nearP) / (farP - nearP); pr.m[15] = 1;
  shadowVP_ = mul(pr, view);
  shW_ = x1 - x0; shH_ = y1 - y0;
  glGenTextures(1, &shadowTex_);
  glBindTexture(GL_TEXTURE_2D, shadowTex_);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, shadowSize_, shadowSize_, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
  glGenFramebuffers(1, &shadowFbo_);
  glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo_);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadowTex_, 0);
  const GLenum none = GL_NONE;
  glDrawBuffers(1, &none);
  glReadBuffer(GL_NONE);
  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
    LOGE("FBO de sombras incompleto: sin sombras");
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &shadowFbo_); glDeleteTextures(1, &shadowTex_);
    shadowFbo_ = shadowTex_ = 0; shadowSize_ = 0;
    return;
  }
  glViewport(0, 0, shadowSize_, shadowSize_);
  glDisable(GL_BLEND);
  glEnable(GL_DEPTH_TEST);
  glDepthMask(GL_TRUE);
  glDisable(GL_CULL_FACE);
  glEnable(GL_POLYGON_OFFSET_FILL);
  glPolygonOffset(2.0f, 4.0f);
  glClear(GL_DEPTH_BUFFER_BIT);
  glUseProgram(progShadow_);
  glUniformMatrix4fv(uSdVP_, 1, GL_FALSE, shadowVP_.m);
  for (const Batch& b : batches_) {
    if (rmats_[b.material].blend) continue;  // el cristal no proyecta sombra
    vaoBind(b.vao);
    glDrawElements(GL_TRIANGLES, b.count, b.idx32 ? GL_UNSIGNED_INT : GL_UNSIGNED_SHORT, nullptr);
  }
  glDisable(GL_POLYGON_OFFSET_FILL);
  glEnable(GL_CULL_FACE);
  // sombra dinámica de los soldados (solo Alta): mismo volumen, mapa propio que se repinta cada fotograma
  if (dynShadowSizeOf(quality_) > 0) {
    dynSize_ = dynShadowSizeOf(quality_);
    glGenTextures(1, &dynTex_);
    glBindTexture(GL_TEXTURE_2D, dynTex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, dynSize_, dynSize_, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glGenFramebuffers(1, &dynFbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, dynFbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, dynTex_, 0);
    glDrawBuffers(1, &none);
    glReadBuffer(GL_NONE);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
      glBindFramebuffer(GL_FRAMEBUFFER, 0);
      glDeleteFramebuffers(1, &dynFbo_); glDeleteTextures(1, &dynTex_);
      dynFbo_ = dynTex_ = 0; dynSize_ = 0;
    } else {
      glClear(GL_DEPTH_BUFFER_BIT);
    }
  }
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

/// Pinta en el mapa de sombras dinámico los modelos del fotograma anterior (un fotograma de retraso: imperceptible, y sin tocar el juego).
void Renderer::renderDynShadows() {
  if (!dynFbo_ || !dynSize_) { casters_.clear(); castersPrev_.clear(); return; }
  // como la web (`shadowEvery`): el mapa de sombras se repinta cada 2 (Alta) o 3 (Media) fotogramas; los intermedios reutilizan el anterior
  if (++shadowFrame_ % shadowEveryOf(quality_) != 0) { casters_.clear(); return; }
  castersPrev_.swap(casters_);
  casters_.clear();
  glBindFramebuffer(GL_FRAMEBUFFER, dynFbo_);
  glViewport(0, 0, dynSize_, dynSize_);
  glDisable(GL_BLEND);
  glEnable(GL_DEPTH_TEST);
  glDepthMask(GL_TRUE);
  glDisable(GL_CULL_FACE);
  glEnable(GL_POLYGON_OFFSET_FILL);
  glPolygonOffset(2.0f, 4.0f);
  glClear(GL_DEPTH_BUFFER_BIT);
  glUseProgram(progModShadow_);
  {  // el mapa de los soldados cubre 60 m alrededor de la cámara (ajustado a texels para que la sombra no tiemble)
    const float cover = 60.0f, sx = std::max(1.0f, shW_ / cover), sy = std::max(1.0f, shH_ / cover), tx = 2.0f / (float)dynSize_;
    const float* q = shadowVP_.m;
    const Vec3 c = eye_ + forwardFromAngles(camYaw_, 0) * 18.0f;
    float ox = -(q[0] * c.x + q[4] * c.y + q[8] * c.z + q[12]) * sx, oy = -(q[1] * c.x + q[5] * c.y + q[9] * c.z + q[13]) * sy;
    ox = std::round(ox / tx) * tx; oy = std::round(oy / tx) * tx;
    Mat4 k = Mat4::identity();
    k.m[0] = sx; k.m[5] = sy; k.m[12] = ox; k.m[13] = oy;
    const Mat4 dv = mul(k, shadowVP_);
    glUniformMatrix4fv(uSdbVP_, 1, GL_FALSE, dv.m);
    dynXf_[0] = sx; dynXf_[1] = sy; dynXf_[2] = 0.5f - 0.5f * sx + 0.5f * ox; dynXf_[3] = 0.5f - 0.5f * sy + 0.5f * oy;
  }
  for (const DynCaster& c : castersPrev_) {
    if (c.id < 0 || c.id >= (int)models_.size() || !models_[(size_t)c.id].count) continue;
    glUniformMatrix4fv(uSdbBones_, c.n, GL_FALSE, c.bones[0].m);
    vaoBind(models_[(size_t)c.id].vao);
    glDrawElements(GL_TRIANGLES, models_[(size_t)c.id].count, models_[(size_t)c.id].idx16 ? GL_UNSIGNED_SHORT : GL_UNSIGNED_INT, nullptr);
  }
  vaoBind(0);
  glDisable(GL_POLYGON_OFFSET_FILL);
  glEnable(GL_CULL_FACE);
}

void Renderer::drawBatches(bool blendPass) {
  int lastTex = -2;
  for (const Batch& b : batches_) {
    const RMat& m = rmats_[b.material];
    if (m.blend != blendPass) continue;
    // tramos visibles; los seguidos en el búfer, o con un hueco de pocos triángulos, van en una sola llamada (cada llamada cuesta más que ese hueco)
    runs_.clear();
    for (const Chunk& c : b.chunks) {
      if (!boxInView(c.lo, c.hi)) continue;
      if (!runs_.empty() && c.first - runs_.back().first - runs_.back().second <= 3 * 400) runs_.back().second = c.first + c.count - runs_.back().first;
      else runs_.emplace_back(c.first, c.count);
    }
    if (runs_.empty()) continue;
    Vec3 em = m.emit * (m.glow ? glowK_ : 1.0f);
    if (m.pulse[2] > 0) { const float k = m.pulse[0] + m.pulse[1] * std::sin(timeSeconds * 1000.0f / m.pulse[2]); em = em * k; }
    glUniform3f(uBase_, m.base.x, m.base.y, m.base.z);
    glUniform3f(uEmit_, em.x, em.y, em.z);
    glUniform4f(uMat_, m.rough, m.metal, m.tex >= 0 && nrmIds_[(size_t)m.tex] ? m.bump : 0.0f, m.alpha);
    if (m.tex != lastTex) {
      const unsigned nrm = m.tex >= 0 ? nrmIds_[(size_t)m.tex] : 0;
      glActiveTexture(GL_TEXTURE3);
      glBindTexture(GL_TEXTURE_2D, nrm ? nrm : whiteTex_);
      glActiveTexture(GL_TEXTURE0);
      glBindTexture(GL_TEXTURE_2D, m.tex >= 0 ? texIds_[(size_t)m.tex] : whiteTex_);
      lastTex = m.tex;
    }
    if (m.doubleSided) glDisable(GL_CULL_FACE); else glEnable(GL_CULL_FACE);
    vaoBind(b.vao);
    for (const auto& [first, count] : runs_) {
      glDrawElements(GL_TRIANGLES, count, b.idx32 ? GL_UNSIGNED_INT : GL_UNSIGNED_SHORT, (const void*)((size_t)first * (b.idx32 ? 4 : 2)));
      ++stats_.mapDraws; stats_.mapTris += count / 3;
    }
  }
}

void Renderer::setFrustum(const Mat4& vp) {
  const float* m = vp.m;
  for (int i = 0; i < 5; ++i) {
    const int row = i / 2;
    const float s = i & 1 ? -1.0f : 1.0f;
    float* p = planes_[i];
    for (int c = 0; c < 4; ++c) p[c] = m[c * 4 + 3] + s * m[c * 4 + row];
    const float l = std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
    for (int c = 0; c < 4 && l > 0; ++c) p[c] /= l;
  }
}

bool Renderer::boxInView(const Vec3& lo, const Vec3& hi) const {
  for (const auto& p : planes_)  // el vértice de la caja más hacia dentro de cada plano
    if (p[0] * (p[0] > 0 ? hi.x : lo.x) + p[1] * (p[1] > 0 ? hi.y : lo.y) + p[2] * (p[2] > 0 ? hi.z : lo.z) + p[3] < 0) return false;
  return true;
}

bool Renderer::inView(const Vec3& c, float r) const {
  for (const auto& p : planes_) if (p[0] * c.x + p[1] * c.y + p[2] * c.z + p[3] < -r) return false;
  return true;
}

static float maxc(const Vec3& c) { return std::max(1e-5f, std::max(c.x, std::max(c.y, c.z))); }
static float lum(const Vec3& c) { return c.x * 0.2126f + c.y * 0.7152f + c.z * 0.0722f; }
/// Color * intensidad (como lo da el ambiente del juego) -> lineal, conservando la intensidad.
static Vec3 lightLin(const Vec3& c) { const float m = maxc(c); return toLin(c * (1.0f / m)) * m; }

/// Pasa el ambiente (colores del juego web) a luz lineal y calcula la exposición: de noche el «ojo» se adapta en parte.
void Renderer::setupLight() {
  const MapEnv& e = look_.env;
  sunL_ = lightLin(e.sunColor) * 3.0f;
  skyL_ = lightLin(e.hemiSky) * 1.9f;
  gndL_ = lightLin(e.hemiGround) * 1.3f;
  const float L = lum(sunL_) * 0.42f + lum(skyL_) * 0.9f + 0.02f;
  expo_ = 0.72f * std::pow(1.9f / L, 0.78f);
  fogL_ = toLin(e.fog) * 0.8f;
  const Vec3 st = toLin(look_.skyTint);
  skyTintL_ = st;
  // el cielo reflejado, en las mismas unidades que la luz del mapa
  skyRefK_ = st * (0.95f / std::max(0.25f, expo_));
  glowK_ = 1.0f / expo_;  // los neones se ven igual de intensos de día y de noche
}

/// Uniformes comunes de luz, niebla, sombras y cielo para el mapa (0), los objetos (1) y los modelos (2).
void Renderer::applyLit(int i, const Mat4& vp, float fogDen, bool shadows, const ProbeSample& pr) {
  const LitLoc& l = lit_[i];
  const MapEnv& e = look_.env;
  const bool st = shadows && shadowSize_ > 0;
  if (i != 2 || !litSame_) {  // los modelos comparten todo menos la sonda: se envía una vez por pasada
    litSame_ = i == 2 || litSame_;
    glUniformMatrix4fv(l.vp, 1, GL_FALSE, vp.m);
    glUniformMatrix4fv(l.shVP, 1, GL_FALSE, shadowVP_.m);
    glUniform3f(l.eye, eye_.x, eye_.y, eye_.z);
    glUniform3f(l.fogCol, fogL_.x, fogL_.y, fogL_.z);
    glUniform3f(l.sunCol, sunL_.x, sunL_.y, sunL_.z);
    glUniform3f(l.sunDir, e.sunDir.x, e.sunDir.y, e.sunDir.z);
    glUniform3f(l.hemiS, skyL_.x, skyL_.y, skyL_.z);
    glUniform3f(l.hemiG, gndL_.x, gndL_.y, gndL_.z);
    glUniform4f(l.fog, fogDen, expo_, 0.045f, 0);
    glUniform1i(l.shTex, 1);
    glUniform1i(l.dyTex, 2);
    glUniform2f(l.shCfg, st ? (quality_ == Quality::Ultra ? 2.2f : 1.2f) : 0.0f, shadowSize_ ? 1.0f / (float)shadowSize_ : 0.0f);
    glUniform4f(l.dyXf, dynXf_[0], dynXf_[1], dynXf_[2], dynXf_[3]);
    glUniform2f(l.dyCfg, shadows && dynFbo_ ? 1.0f : 0.0f, dynSize_ ? 1.0f / (float)dynSize_ : 0.0f);
    glUniform1i(l.sky, 4);
    glUniform4f(l.skyK, skyRefK_.x, skyRefK_.y, skyRefK_.z, skyRot_);
  }
  // los modelos con mapa de sombras no necesitan además el sol de la sonda (es más tosco)
  glUniform4f(l.pr, pr.sky, pr.bounce, st ? 1.0f : pr.sun, 0);
  if (l.prD >= 0) glUniform3f(l.prD, pr.dir.x, pr.dir.y, pr.dir.z);
  glUniform3f(l.prL, pr.lamp.x * lampK_, pr.lamp.y * lampK_, pr.lamp.z * lampK_);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, shadowSize_ ? shadowTex_ : whiteTex_);
  glActiveTexture(GL_TEXTURE2);
  glBindTexture(GL_TEXTURE_2D, dynFbo_ ? dynTex_ : (shadowSize_ ? shadowTex_ : whiteTex_));
  glActiveTexture(GL_TEXTURE4);
  glBindTexture(GL_TEXTURE_2D, skyTex_ ? skyTex_ : whiteTex_);
  glActiveTexture(GL_TEXTURE0);
}

ProbeSample Renderer::probeAt(const Vec3& p) const {
  ProbeSample s;
  if (mapVisible_ && light_.ok()) s = light_.sample(p);
  if (mapVisible_ && light_.ok()) {
    // de dónde viene la luz de las lámparas: gradiente entre sondas vecinas (da volumen a los soldados junto a los neones)
    auto L = [&](float x, float y, float z) { return std::sqrt(lum(light_.sample(p + Vec3{x, y, z}).lamp)); };
    const Vec3 g{L(1.6f, 0, 0) - L(-1.6f, 0, 0), L(0, 1.6f, 0) - L(0, -1.6f, 0), L(0, 0, 1.6f) - L(0, 0, -1.6f)};
    const float l = lum(s.lamp), gl = length(g);
    if (gl > 1e-4f) s.dir = g * (std::min(0.85f, gl / (2.0f * std::sqrt(l) + 1e-3f)) / gl);
    s.lamp = s.lamp * (1.0f / (1.0f + l * lampK_ * expo_ * 1.3f));  // pegado a un neón la sonda se dispara: se comprime
  }
  if (studio_ > 0) {  // luz de presentación del menú: arriba a la izquierda de la cámara
    const float k = studio_ * 0.55f / (expo_ * std::max(0.1f, lampK_)), o = k / (k + lum(s.lamp) + 1e-4f);
    const Vec3 f = forwardFromAngles(camYaw_, 0), key = normalize(f * -0.7f + Vec3{0, 0.8f, 0} + cross(Vec3{0, 1, 0}, f) * 0.6f);
    s.lamp = s.lamp + Vec3{1.0f, 0.96f, 0.9f} * k;
    s.dir = s.dir * (1 - o) + key * (0.95f * o);
  }
  return s;
}

void Renderer::adaptResolution(float dt, float targetDt) {
  // Resolución dinámica: baja un paso si el fotograma tarda más de lo previsto durante medio segundo y lo recupera tras varios segundos buenos.
  if (!inited_ || dt <= 0 || dt > 0.25f) return;
  avgDt_ += (dt - avgDt_) * 0.08f;
  if (avgDt_ > targetDt * 1.12f) { slowT_ += dt; fastT_ = 0; } else { slowT_ = std::max(0.0f, slowT_ - dt); if (avgDt_ < targetDt * 1.04f) fastT_ += dt; }
  if (slowT_ > 0.5f && dynK_ > 0.62f) {
    dynK_ = std::max(0.6f, dynK_ - 0.08f); slowT_ = 0; fastT_ = 0;
    if (sinceUp_ < 6.0f) upWait_ = std::min(60.0f, upWait_ * 2);  // la subida anterior no aguantó: esperar más antes de repetirla
  } else if (fastT_ > upWait_ && dynK_ < 1.0f) { dynK_ = std::min(1.0f, dynK_ + 0.08f); fastT_ = 0; sinceUp_ = 0; }
  sinceUp_ += dt;
}

void Renderer::drawSky(const CameraView& cam, float aspect) {
  if (!hasSky_) return;
  const Vec3 f = forwardFromAngles(cam.yaw, cam.pitch), r = normalize(cross(f, Vec3{0, 1, 0})), u = cross(r, f);
  const float th = std::tan(cam.fovY * 0.5f);
  glUseProgram(progSky_);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, skyTex_);
  glUniform1i(uSkyTex_, 0);
  glUniform3f(uSkyF_, f.x, f.y, f.z);
  glUniform3f(uSkyR_, r.x * th * aspect, r.y * th * aspect, r.z * th * aspect);
  glUniform3f(uSkyU_, u.x * th, u.y * th, u.z * th);
  glUniform3f(uSkyTint_, skyTintL_.x, skyTintL_.y, skyTintL_.z);
  glUniform3f(uSkyFog_, fogL_.x, fogL_.y, fogL_.z);
  const Vec3 sc = sunL_ * expo_;
  glUniform3f(uSkySunC_, sc.x * 0.5f, sc.y * 0.5f, sc.z * 0.5f);
  glUniform3f(uSkySunD_, look_.env.sunDir.x, look_.env.sunDir.y, look_.env.sunDir.z);
  glUniform2f(uSkyRot_, skyRot_, clampf(look_.env.density * 90.0f, 0.0f, 1.0f) * 0.8f);
  glDepthMask(GL_FALSE);
  glDepthFunc(GL_LEQUAL);
  glDisable(GL_CULL_FACE);
  vaoBind(blitVao_);
  glDrawArrays(GL_TRIANGLES, 0, 3);
  glDepthFunc(GL_LESS);
  glDepthMask(GL_TRUE);
}

void Renderer::beginFrame(const CameraView& cam) {
  hudCount_ = 0; objN_ = fxAN_ = fxBN_ = 0;
  litSame_ = casterOnly_ = false; stats_ = Stats{};
  {
    Vec3 f = forwardFromAngles(cam.yaw, cam.pitch);
    camR_ = normalize(cross(f, Vec3{0, 1, 0}));
    camU_ = cross(camR_, f);
  }
  camYaw_ = cam.yaw; eye_ = cam.eye;
  if (shadowDirty_) buildShadow();
  renderDynShadows();
  aw_ = std::max(1, (int)((float)rw_ * dynK_)); ah_ = std::max(1, (int)((float)rh_ * dynK_));
  const MapEnv& env = look_.env;
  glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
  glViewport(0, 0, aw_, ah_);
  glDisable(GL_BLEND);
  glEnable(GL_DEPTH_TEST);
  glDepthMask(GL_TRUE);
  glFrontFace(GL_CCW);
  glCullFace(GL_BACK);
  glClearColor(env.clear.x, env.clear.y, env.clear.z, 0);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  if (!mapReady_) return;
  eye_ = cam.eye;
  float aspect = h_ > 0 ? (float)w_ / (float)h_ : 1.0f;
  vp_ = mul(perspective(cam.fovY, aspect, 0.08f, 600.0f), viewFromAngles(cam.eye, cam.yaw, cam.pitch));
  glUseProgram(progScene_);
  worldVP_ = vp_;
  setFrustum(vp_);
  curVP_ = vp_; curFog_ = env.density; curShadows_ = true;
  setupLight();
  eyeProbe_ = probeAt(cam.eye - Vec3{0, 0.4f, 0});
  applyLit(0, vp_, env.density, true, ProbeSample{});
  glUniform1i(uTex_, 0); glUniform1i(uNrm_, 3); glUniform1i(uLA_, 5); glUniform1i(uLB_, 6);
  glUniform2f(uLK_, kLampRange * lampK_, light_.ok() && quality_ < Quality::Alta ? 1.0f : (shadowSize_ ? 0.0f : 1.0f));
  glActiveTexture(GL_TEXTURE5);
  glBindTexture(GL_TEXTURE_2D, lightTex_[0] ? lightTex_[0] : whiteTex_);
  glActiveTexture(GL_TEXTURE6);
  glBindTexture(GL_TEXTURE_2D, lightTex_[1] ? lightTex_[1] : whiteTex_);
  glActiveTexture(GL_TEXTURE0);
  if (mapVisible_) { drawBatches(false); drawSky(cam, aspect); }
  glEnable(GL_BLEND);
  glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
  glDepthMask(GL_FALSE);
  glUseProgram(progScene_);
  if (mapVisible_) drawBatches(true);
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
}

void Renderer::pushHud(const float* v, int n) {  // v: x, y, r, g, b, a por vértice (sin textura)
  if (hudCount_ + n > kMaxHudVerts) return;
  float* o = &hudVerts_[hudCount_ * 8];
  for (int i = 0; i < n; ++i, o += 8) { o[0] = v[i * 6]; o[1] = v[i * 6 + 1]; o[2] = -1; o[3] = 0; o[4] = v[i * 6 + 2]; o[5] = v[i * 6 + 3]; o[6] = v[i * 6 + 4]; o[7] = v[i * 6 + 5]; }
  hudCount_ += n;
}

void Renderer::hudRect(float x, float y, float w, float h, float r, float g, float b, float a) {
  hudSprite(x, y, w, h, -1, 0, -1, 0, r, g, b, a);
}

void Renderer::hudSprite(float x, float y, float w, float h, float u0, float v0, float u1, float v1, float r, float g, float b, float a) {
  if (hudCount_ + 6 > kMaxHudVerts) return;
  float* v = &hudVerts_[hudCount_ * 8];
  hudCount_ += 6;
  const float xs[6] = {x, x + w, x, x + w, x + w, x}, ys[6] = {y, y, y + h, y, y + h, y + h};
  const float us[6] = {u0, u1, u0, u1, u1, u0}, vs[6] = {v0, v0, v1, v0, v1, v1};
  for (int i = 0; i < 6; ++i) { float* o = v + i * 8; o[0] = xs[i]; o[1] = ys[i]; o[2] = us[i]; o[3] = vs[i]; o[4] = r; o[5] = g; o[6] = b; o[7] = a; }
}

void Renderer::hudTri(float x0, float y0, float x1, float y1, float x2, float y2, float r, float g, float b, float a) {
  const float v[18] = {x0, y0, r, g, b, a, x1, y1, r, g, b, a, x2, y2, r, g, b, a};
  pushHud(v, 3);
}

void Renderer::hudRaw(const float* v, int n) {
  if (hudCount_ + n > kMaxHudVerts) return;
  std::memcpy(&hudVerts_[hudCount_ * 8], v, (size_t)n * 8 * sizeof(float));
  hudCount_ += n;
}

bool Renderer::loadHudFont(const std::string& rel) {
  if (fontTex_) { glDeleteTextures(1, &fontTex_); fontTex_ = 0; }
  std::vector<uint8_t> file;
  if (!assetRead(rel, file)) { LOGE("Falta la fuente %s", rel.c_str()); return false; }
  int w = 0, h = 0, n = 0;
  uint8_t* px = stbi_load_from_memory(file.data(), (int)file.size(), &w, &h, &n, 1);
  if (!px) { LOGE("Atlas de fuente no válido: %s", rel.c_str()); return false; }
  glGenTextures(1, &fontTex_);
  glBindTexture(GL_TEXTURE_2D, fontTex_);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  if (gpu().es == 2) glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE, w, h, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, px);  // .r = luminancia
  else glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, w, h, 0, GL_RED, GL_UNSIGNED_BYTE, px);
  stbi_image_free(px);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  return true;
}

bool Renderer::loadHudAtlas(const std::string& rel) {
  if (hudTex_) { glDeleteTextures(1, &hudTex_); hudTex_ = 0; }
  hudTex_ = loadTexture(rel, false);
  return hudTex_ != 0;
}

void Renderer::hudLine(float x0, float y0, float x1, float y1, float width, float r, float g, float b, float a) {
  float dx = x1 - x0, dy = y1 - y0, l = std::sqrt(dx * dx + dy * dy);
  if (l < 1e-4f) return;
  const float nx = -dy / l * width * 0.5f, ny = dx / l * width * 0.5f;
  hudTri(x0 + nx, y0 + ny, x0 - nx, y0 - ny, x1 + nx, y1 + ny, r, g, b, a);
  hudTri(x1 + nx, y1 + ny, x0 - nx, y0 - ny, x1 - nx, y1 - ny, r, g, b, a);
}

void Renderer::hudRing(float cx, float cy, float r0, float r1, int segs, float a0, float a1, float r, float g, float b, float a) {
  for (int i = 0; i < segs; ++i) {
    const float t0 = a0 + (a1 - a0) * (float)i / (float)segs, t1 = a0 + (a1 - a0) * (float)(i + 1) / (float)segs;
    const float c0 = std::cos(t0), s0 = std::sin(t0), c1 = std::cos(t1), s1 = std::sin(t1);
    if (r0 <= 0) { hudTri(cx, cy, cx + c0 * r1, cy + s0 * r1, cx + c1 * r1, cy + s1 * r1, r, g, b, a); continue; }
    hudTri(cx + c0 * r0, cy + s0 * r0, cx + c0 * r1, cy + s0 * r1, cx + c1 * r1, cy + s1 * r1, r, g, b, a);
    hudTri(cx + c0 * r0, cy + s0 * r0, cx + c1 * r1, cy + s1 * r1, cx + c1 * r0, cy + s1 * r0, r, g, b, a);
  }
}

// ---- objetos dinámicos ----
static inline int8_t q8(float v) { return (int8_t)std::lround(clampf(v, -1, 1) * 127.0f); }
static inline uint8_t u8(float v) { return (uint8_t)std::lround(clampf(v, 0, 1) * 255.0f); }

static inline Vec3 xformP(const Mat4& m, float x, float y, float z) {
  return {m.m[0] * x + m.m[4] * y + m.m[8] * z + m.m[12], m.m[1] * x + m.m[5] * y + m.m[9] * z + m.m[13], m.m[2] * x + m.m[6] * y + m.m[10] * z + m.m[14]};
}
static inline Vec3 xformN(const Mat4& m, float x, float y, float z) {
  return normalize(Vec3{m.m[0] * x + m.m[4] * y + m.m[8] * z, m.m[1] * x + m.m[5] * y + m.m[9] * z, m.m[2] * x + m.m[6] * y + m.m[10] * z});
}

void Renderer::objBox(const Mat4& m, const Vec3& h, const Vec3& col, float emit) {
  if (objN_ + 36 > kMaxObjVerts) return;
  // 6 caras: normal, eje u, eje v (u x v = normal)
  static const float F[6][9] = {{1, 0, 0, 0, 0, -1, 0, 1, 0}, {-1, 0, 0, 0, 0, 1, 0, 1, 0}, {0, 1, 0, 1, 0, 0, 0, 0, -1},
                                {0, -1, 0, 1, 0, 0, 0, 0, 1}, {0, 0, 1, 1, 0, 0, 0, 1, 0}, {0, 0, -1, -1, 0, 0, 0, 1, 0}};
  const uint8_t R = u8(col.x), G = u8(col.y), B = u8(col.z);
  const int8_t em = (int8_t)std::lround(clampf(emit, 0, 1) * 127.0f);
  static const int quad[6][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, -1}, {1, 1}, {-1, 1}};
  for (int f = 0; f < 6; ++f) {
    const float* d = F[f];
    Vec3 n = xformN(m, d[0], d[1], d[2]);
    const int8_t nx = q8(n.x), ny = q8(n.y), nz = q8(n.z);
    for (int k = 0; k < 6; ++k) {
      const float su = (float)quad[k][0], sv = (float)quad[k][1];
      const float lx = d[0] * h.x + d[3] * su * h.x + d[6] * sv * h.x, ly = d[1] * h.y + d[4] * su * h.y + d[7] * sv * h.y, lz = d[2] * h.z + d[5] * su * h.z + d[8] * sv * h.z;
      Vec3 p = xformP(m, lx, ly, lz);
      obj_[objN_++] = ObjVert{p.x, p.y, p.z, nx, ny, nz, em, R, G, B, 255};
    }
  }
}

void Renderer::objPrism(const Mat4& m, float radius, float hl, int sides, const Vec3& col, float emit) {
  sides = std::clamp(sides, 3, 16);
  if (objN_ + sides * 12 > kMaxObjVerts) return;
  const uint8_t R = u8(col.x), G = u8(col.y), B = u8(col.z);
  const int8_t em = (int8_t)std::lround(clampf(emit, 0, 1) * 127.0f);
  auto put = [&](float x, float y, float z, const Vec3& n) {
    Vec3 p = xformP(m, x, y, z);
    obj_[objN_++] = ObjVert{p.x, p.y, p.z, q8(n.x), q8(n.y), q8(n.z), em, R, G, B, 255};
  };
  const Vec3 nF = xformN(m, 0, 0, 1), nB = xformN(m, 0, 0, -1);
  for (int i = 0; i < sides; ++i) {
    const float a0 = 2 * kPi * (float)i / (float)sides, a1 = 2 * kPi * (float)(i + 1) / (float)sides, am = (a0 + a1) * 0.5f;
    const float c0 = std::cos(a0) * radius, s0 = std::sin(a0) * radius, c1 = std::cos(a1) * radius, s1 = std::sin(a1) * radius;
    const Vec3 n = xformN(m, std::cos(am), std::sin(am), 0);
    put(c0, s0, -hl, n); put(c1, s1, -hl, n); put(c1, s1, hl, n);
    put(c0, s0, -hl, n); put(c1, s1, hl, n); put(c0, s0, hl, n);
    put(0, 0, hl, nF); put(c0, s0, hl, nF); put(c1, s1, hl, nF);
    put(0, 0, -hl, nB); put(c1, s1, -hl, nB); put(c0, s0, -hl, nB);
  }
}

void Renderer::fxVertex(bool additive, const Vec3& p, float r, float g, float b, float a) {
  FxVert v{p.x, p.y, p.z, u8(r), u8(g), u8(b), u8(a)};
  if (additive) { if (fxBN_ < kMaxFxVerts) fxB_[fxBN_++] = v; }
  else if (fxAN_ < kMaxFxVerts) fxA_[fxAN_++] = v;
}

void Renderer::setObjUniforms(const Mat4& vp, float fogDen, bool shadows) {
  glUseProgram(progObj_);
  applyLit(1, vp, fogDen, shadows, eyeProbe_);
}

void Renderer::drawDyn(const Mat4& vp, float fogDen, bool shadows) {
  glEnable(GL_DEPTH_TEST);
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
  glEnable(GL_CULL_FACE);
  if (objN_) {
    setObjUniforms(vp, fogDen, shadows);
    vaoBind(objVao_);
    glBindBuffer(GL_ARRAY_BUFFER, objVbo_);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(objN_ * sizeof(ObjVert)), obj_, GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, objN_);
  }
  if (fxAN_ || fxBN_) {
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glUseProgram(progFx_);
    glUniformMatrix4fv(ufVP_, 1, GL_FALSE, vp.m);
    vaoBind(fxVao_);
    glBindBuffer(GL_ARRAY_BUFFER, fxVbo_);
    if (fxAN_) {
      glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
      glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(fxAN_ * sizeof(FxVert)), fxA_, GL_STREAM_DRAW);
      glDrawArrays(GL_TRIANGLES, 0, fxAN_);
    }
    if (fxBN_) {
      glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ONE, GL_ONE);  // el alfa hace que fogonazos y trazadoras resplandezcan
      glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(fxBN_ * sizeof(FxVert)), fxB_, GL_STREAM_DRAW);
      glDrawArrays(GL_TRIANGLES, 0, fxBN_);
    }
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
  }
  objN_ = fxAN_ = fxBN_ = 0;
}

void Renderer::flushWorld() {
  if (!mapReady_) { objN_ = fxAN_ = fxBN_ = 0; return; }
  drawDyn(worldVP_, look_.env.density, true);
}

void Renderer::beginViewmodel(const CameraView& cam, float fovY, float zn, float zf) {
  objN_ = fxAN_ = fxBN_ = 0;
  glClear(GL_DEPTH_BUFFER_BIT);
  float aspect = h_ > 0 ? (float)w_ / (float)h_ : 1.0f;
  vp_ = mul(perspective(fovY, aspect, zn, zf), viewFromAngles(cam.eye, cam.yaw, cam.pitch));
  curVP_ = vp_; curFog_ = 0.0f; curShadows_ = false; litSame_ = false;
}

void Renderer::flushViewmodel() {
  if (!mapReady_) { objN_ = fxAN_ = fxBN_ = 0; return; }
  drawDyn(vp_, 0.0f, false);
}


static void modelAttribs(unsigned vbo) {
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  vaoAttrib(0, 3, GL_FLOAT, false, sizeof(ModelVert), 0);
  vaoAttrib(1, 4, GL_BYTE, true, sizeof(ModelVert), 12);       // nx,ny,nz,joint (el cuarto no se usa como normal)
  vaoAttrib(2, 4, GL_UNSIGNED_BYTE, false, sizeof(ModelVert), 15);  // joint, slot, 0, 0
}

/// Sube los índices de un modelo: uint32 si el equipo lo admite; si no (GLES2 sin OES_element_index_uint, p. ej. Mali-400) se pasan a uint16.
void Renderer::uploadModelIndices(GpuModel& m, const uint32_t* idx, int ni) {
  vaoElements(m.ibo);
  m.idx16 = !gpu().uint32Idx;
  m.count = ni;
  if (!m.idx16) { glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)ni * sizeof(uint32_t)), idx, GL_STATIC_DRAW); return; }
  idx16_.resize((size_t)ni);
  if (m.nv > 65536) {  // renumera: VBO propio con los vértices usados
    if (!m.cpu) { diagLog("aviso: modelo de %d vértices sin copia en CPU: no se dibuja", m.nv); m.count = 0; return; }
    remap_.assign((size_t)m.nv, -1);
    remapVerts_.clear();
    for (int i = 0; i < ni; ++i) {
      const uint32_t k = idx[i];
      if (k >= (uint32_t)m.nv) { m.count = 0; return; }
      if (remap_[k] < 0) { remap_[k] = (int32_t)remapVerts_.size(); remapVerts_.push_back((*m.cpu)[k]); }
      idx16_[(size_t)i] = (uint16_t)remap_[k];
    }
    if (remapVerts_.size() > 65536) { diagLog("aviso: atuendo de %zu vértices sin índices de 32 bits: no se dibuja", remapVerts_.size()); m.count = 0; return; }
    if (!m.privVbo) glGenBuffers(1, &m.privVbo);
    glBindBuffer(GL_ARRAY_BUFFER, m.privVbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(remapVerts_.size() * sizeof(ModelVert)), remapVerts_.data(), GL_STATIC_DRAW);
    modelAttribs(m.privVbo);
    vaoElements(m.ibo);
  } else {
    for (int i = 0; i < ni; ++i) idx16_[(size_t)i] = (uint16_t)idx[i];
  }
  glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)ni * sizeof(uint16_t)), idx16_.data(), GL_STATIC_DRAW);
}

int Renderer::createModel(const ModelVert* v, int nv, const uint32_t* idx, int ni) {
  GpuModel m;
  m.owner = true; m.used = true; m.count = ni; m.nv = nv;
  if (!gpu().uint32Idx && nv > 65536) m.cpu = std::make_shared<std::vector<ModelVert>>(v, v + nv);
  m.vao = vaoNew(); glGenBuffers(1, &m.vbo); glGenBuffers(1, &m.ibo);
  vaoBind(m.vao);
  glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
  glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)nv * sizeof(ModelVert)), v, GL_STATIC_DRAW);
  modelAttribs(m.vbo);
  uploadModelIndices(m, idx, ni);
  vaoBind(0);
  for (size_t i = 0; i < models_.size(); ++i) if (!models_[i].used) { models_[i] = m; return (int)i; }
  models_.push_back(m);
  return (int)models_.size() - 1;
}

int Renderer::cloneModel(int base) {
  if (base < 0 || base >= (int)models_.size() || !models_[(size_t)base].used) return -1;
  GpuModel m;
  m.owner = false; m.used = true; m.vbo = models_[(size_t)base].vbo; m.count = 0; m.nv = models_[(size_t)base].nv; m.idx16 = !gpu().uint32Idx; m.cpu = models_[(size_t)base].cpu;
  m.vao = vaoNew(); glGenBuffers(1, &m.ibo);
  vaoBind(m.vao);
  modelAttribs(m.vbo);
  vaoElements(m.ibo);
  vaoBind(0);
  models_.push_back(m);
  return (int)models_.size() - 1;
}

bool Renderer::loadEmblemAtlas(const std::string& rel, int cols, int rows) {
  if (embTex_) glDeleteTextures(1, &embTex_);
  embTex_ = loadTexture(rel, false);
  embCols_ = cols > 0 ? cols : 1; embRows_ = rows > 0 ? rows : 1;
  setEmblem(-1);
  return embTex_ != 0;
}

void Renderer::setEmblem(int cell) {
  if (cell < 0 || !embTex_) { embRect_[0] = embRect_[1] = embRect_[2] = embRect_[3] = 0; return; }
  embRect_[2] = 1.0f / (float)embCols_; embRect_[3] = 1.0f / (float)embRows_;
  embRect_[0] = (float)(cell % embCols_) * embRect_[2]; embRect_[1] = (float)(cell / embCols_) * embRect_[3];
}

void Renderer::destroyModel(int id) {
  if (id < 0 || id >= (int)models_.size() || !models_[(size_t)id].used) return;
  GpuModel& m = models_[(size_t)id];
  if (m.owner) glDeleteBuffers(1, &m.vbo);
  if (m.privVbo) glDeleteBuffers(1, &m.privVbo);
  glDeleteBuffers(1, &m.ibo); vaoFree(m.vao);
  m = GpuModel{};
}

void Renderer::setModelIndices(int id, const uint32_t* idx, int ni) {
  if (id < 0 || id >= (int)models_.size()) return;
  GpuModel& m = models_[(size_t)id];
  vaoBind(m.vao);
  uploadModelIndices(m, idx, ni);
  vaoBind(0);
}

void Renderer::drawModel(int id, const Mat4* bones, int nBones, const ModelPal* pal, int nPal, const Vec3& tint, float tintAmt) {
  if (!mapReady_ || id < 0 || id >= (int)models_.size() || !models_[(size_t)id].count) return;
  const GpuModel& m = models_[(size_t)id];
  if (dynFbo_ && curShadows_ && casters_.size() < 24 && tintAmt < 1.0f) {  // proyecta sombra al fotograma siguiente
    casters_.emplace_back();
    DynCaster& c = casters_.back();
    c.id = id; c.n = nBones < 16 ? nBones : 16;
    for (int i = 0; i < c.n; ++i) c.bones[i] = bones[i];
  }
  if (casterOnly_) return;
  ++stats_.modelDraws; stats_.modelTris += m.count / 3;
  glEnable(GL_DEPTH_TEST); glDepthMask(GL_TRUE); glDisable(GL_BLEND); glEnable(GL_CULL_FACE);
  glUseProgram(progMod_);
  ProbeSample pr = eyeProbe_;
  if (curShadows_) { const Mat4& b0 = bones[0]; pr = probeAt({b0.m[12], b0.m[13] + (modelLook_[2] > 0.5f ? 0.3f : 0.1f), b0.m[14]}); }
  applyLit(2, curVP_, curFog_, curShadows_, pr);
  glUniform1i(umEmbTex_, 3);
  glUniform1i(umPaint_, 0);
  glUniform4f(umEmbRect_, embRect_[0], embRect_[1], embRect_[2], embRect_[3]);
  glActiveTexture(GL_TEXTURE3);
  glBindTexture(GL_TEXTURE_2D, embTex_ ? embTex_ : whiteTex_);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, paintTex_ >= 0 ? texIds_[(size_t)paintTex_] : whiteTex_);
  glUniform1f(umSpec_, modelSpec_);
  glUniform4f(umLook_, modelLook_[0], modelLook_[1], modelLook_[2], 0.0f);
  glUniform4f(umTint_, tint.x, tint.y, tint.z, tintAmt);
  glUniformMatrix4fv(umBones_, nBones < 16 ? nBones : 16, GL_FALSE, bones[0].m);
  float p4[32];
  for (int i = 0; i < 8; ++i) {
    const ModelPal& q = pal[i < nPal ? i : 0];
    p4[i * 4] = q.r; p4[i * 4 + 1] = q.g; p4[i * 4 + 2] = q.b; p4[i * 4 + 3] = q.emit;
  }
  glUniform4fv(umPal_, 8, p4);
  vaoBind(m.vao);
  glDrawElements(GL_TRIANGLES, m.count, m.idx16 ? GL_UNSIGNED_SHORT : GL_UNSIGNED_INT, nullptr);
  vaoBind(0);
}

bool Renderer::project(const Vec3& p, float& sx, float& sy) const {
  const float* m = worldVP_.m;
  const float cw = m[3] * p.x + m[7] * p.y + m[11] * p.z + m[15];
  if (cw <= 0.05f) return false;
  const float cx = (m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12]) / cw, cy = (m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13]) / cw;
  sx = (cx * 0.5f + 0.5f) * (float)w_;
  sy = (0.5f - cy * 0.5f) * (float)h_;
  return true;
}

/// Resplandor: brillo a 1/4, dos pasadas de desenfoque separable (H y V) por iteración. El resultado queda en bloomTex_[0].
void Renderer::bloomPass() {
  glViewport(0, 0, bw_, bh_);
  glUseProgram(progBloom_);
  glUniform1i(uBloomTex_, 0);
  glActiveTexture(GL_TEXTURE0);
  vaoBind(blitVao_);
  glBindFramebuffer(GL_FRAMEBUFFER, bloomFbo_[0]);
  glBindTexture(GL_TEXTURE_2D, colorTex_);
  glUniform1f(uBloomMode_, 0.0f); glUniform2f(uBloomDir_, 1.0f / (float)rw_, 1.0f / (float)rh_);
  glUniform2f(uBloomUvS_, (float)aw_ / (float)rw_, (float)ah_ / (float)rh_);
  glDrawArrays(GL_TRIANGLES, 0, 3);
  glUniform1f(uBloomMode_, 1.0f);
  glUniform2f(uBloomUvS_, 1, 1);
  for (int it = 0, nIt = quality_ >= Quality::Alta ? 3 : 1; it < nIt; ++it) {
    glBindFramebuffer(GL_FRAMEBUFFER, bloomFbo_[1]);
    glBindTexture(GL_TEXTURE_2D, bloomTex_[0]);
    glUniform2f(uBloomDir_, (1.0f + (float)it) / (float)bw_, 0);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindFramebuffer(GL_FRAMEBUFFER, bloomFbo_[0]);
    glBindTexture(GL_TEXTURE_2D, bloomTex_[1]);
    glUniform2f(uBloomDir_, 0, (1.0f + (float)it) / (float)bh_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
  }
}

void Renderer::endFrame() {
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_CULL_FACE);
  glDisable(GL_BLEND);
  if (fbo_) {
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    discardDepth();
    if (msaa_ && !msrtt_) {  // resuelve el multimuestra a la textura
      glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo_);
      glBindFramebuffer(GL_DRAW_FRAMEBUFFER, resFbo_);
      glBlitFramebuffer(0, 0, aw_, ah_, 0, 0, aw_, ah_, GL_COLOR_BUFFER_BIT, GL_NEAREST);
      glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    }
    if (bloomFbo_[0]) bloomPass();
  }
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glViewport(0, 0, w_, h_);
  if (fbo_) {  // composición: escala a pantalla, nitidez, resplandor y tramado en una sola pasada
    glUseProgram(progBlit_);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, bloomFbo_[0] ? bloomTex_[0] : whiteTex_);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, colorTex_);
    glUniform1i(uBlitTex_, 0);
    glUniform1i(uBlitBloom_, 1);
    glUniform2f(uBlitUvS_, (float)aw_ / (float)rw_, (float)ah_ / (float)rh_);
    const float sc = (float)aw_ / (float)std::max(1, w_);
    glUniform4f(uBlitPx_, 1.0f / (float)rw_, 1.0f / (float)rh_, 0.07f + clampf(1.0f - sc, 0.0f, 0.5f) * 0.3f, bloomFbo_[0] ? 0.9f : 0.0f);
    vaoBind(blitVao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
  }
  if (hudCount_) {
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(progHud_);
    glUniform2f(uHudScr_, (float)w_, (float)h_);
    vaoBind(hudVao_);
    glBindBuffer(GL_ARRAY_BUFFER, hudVbo_);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, hudTex_ ? hudTex_ : whiteTex_);
    glUniform1i(uHudTex_, 0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, fontTex_ ? fontTex_ : whiteTex_);
    glUniform1i(uHudFont_, 1);
    glActiveTexture(GL_TEXTURE0);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(hudCount_ * 8 * sizeof(float)), hudVerts_, GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, hudCount_);
    glDisable(GL_BLEND);
  }
}

void Renderer::readPixels(std::vector<uint8_t>& rgba) const {
  rgba.resize((size_t)w_ * h_ * 4);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glPixelStorei(GL_PACK_ALIGNMENT, 1);
  glReadPixels(0, 0, w_, h_, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
}

void Renderer::destroy() {
  for (auto& b : batches_) { glDeleteBuffers(1, &b.vbo); glDeleteBuffers(1, &b.ibo); vaoFree(b.vao); }
  batches_.clear();
  destroyTargets();
  for (auto& m : models_) if (m.used) { if (m.owner) glDeleteBuffers(1, &m.vbo); if (m.privVbo) glDeleteBuffers(1, &m.privVbo); glDeleteBuffers(1, &m.ibo); vaoFree(m.vao); }
  models_.clear();
  if (embTex_) { glDeleteTextures(1, &embTex_); embTex_ = 0; }
  if (progMod_) glDeleteProgram(progMod_);
  progMod_ = 0;
  if (objVbo_) glDeleteBuffers(1, &objVbo_);
  if (objVao_) vaoFree(objVao_);
  if (fxVbo_) glDeleteBuffers(1, &fxVbo_);
  if (fxVao_) vaoFree(fxVao_);
  for (unsigned t : texIds_) glDeleteTextures(1, &t);
  for (unsigned t : nrmIds_) if (t) glDeleteTextures(1, &t);
  texIds_.clear(); nrmIds_.clear(); texNames_.clear();
  if (skyTex_) glDeleteTextures(1, &skyTex_);
  if (hudTex_) glDeleteTextures(1, &hudTex_);
  if (fontTex_) glDeleteTextures(1, &fontTex_);
  if (whiteTex_) glDeleteTextures(1, &whiteTex_);
  if (shadowTex_) glDeleteTextures(1, &shadowTex_);
  if (shadowFbo_) glDeleteFramebuffers(1, &shadowFbo_);
  if (progSky_) glDeleteProgram(progSky_);
  if (progShadow_) glDeleteProgram(progShadow_);
  if (progBloom_) glDeleteProgram(progBloom_);
  if (progModShadow_) glDeleteProgram(progModShadow_);
  if (dynTex_) glDeleteTextures(1, &dynTex_);
  if (dynFbo_) glDeleteFramebuffers(1, &dynFbo_);
  for (unsigned& t : lightTex_) { if (t) glDeleteTextures(1, &t); t = 0; }
  paintTex_ = -1;
  progBloom_ = progModShadow_ = dynTex_ = dynFbo_ = 0; dynSize_ = 0;
  skyTex_ = whiteTex_ = shadowTex_ = shadowFbo_ = progSky_ = progShadow_ = 0;
  if (progObj_) glDeleteProgram(progObj_);
  if (progFx_) glDeleteProgram(progFx_);
  objVbo_ = objVao_ = fxVbo_ = fxVao_ = progObj_ = progFx_ = 0;
  if (hudVbo_) glDeleteBuffers(1, &hudVbo_);
  if (hudVao_) vaoFree(hudVao_);
  if (blitVao_) vaoFree(blitVao_);
  if (blitVbo_) glDeleteBuffers(1, &blitVbo_);
  blitVbo_ = 0;
  if (progScene_) glDeleteProgram(progScene_);
  if (progHud_) glDeleteProgram(progHud_);
  if (progBlit_) glDeleteProgram(progBlit_);
  hudVbo_ = hudVao_ = blitVao_ = progScene_ = progHud_ = progBlit_ = 0;
  hudTex_ = fontTex_ = 0;
  mapReady_ = false;
  inited_ = false;
}

}  // namespace av
