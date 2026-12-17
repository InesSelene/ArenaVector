#include "renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "gl_api.h"
#include "assets.h"

#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#ifdef ARENA_ANDROID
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
bool glLoadFunctions(void* (*getProc)(const char*)) {
  bool ok = true;
#define X(T, N) { N = (T)getProc(#N); if (!N) { LOGE("Falta la función GL %s", #N); ok = false; } }
  AV_GL_FUNCS(X)
#undef X
  return ok;
}
}  // namespace av
#endif

namespace av {

#ifdef ARENA_ANDROID
#define SHADER_HEAD "#version 300 es\nprecision highp float;\nprecision highp int;\n"
#else
#define SHADER_HEAD "#version 330 core\n"
#endif

// Sombra del sol (mapa estático): común a la escena y a los objetos. 0 = apagada, 1 = una muestra con filtrado bilineal del hardware, 2 = 4 muestras (Alta).
#define SHADOW_FN "uniform sampler2DShadow uShTex;\nuniform vec2 uShCfg;\n" \
  "float shadowAt(vec3 s) {\n" \
  "  if (uShCfg.x < 0.5 || s.x < 0.0 || s.x > 1.0 || s.y < 0.0 || s.y > 1.0 || s.z > 1.0) return 1.0;\n" \
  "  float z = s.z - 0.0012;\n" \
  "  if (uShCfg.x < 1.5) return texture(uShTex, vec3(s.xy, z));\n" \
  "  vec2 o = vec2(0.75 * uShCfg.y);\n" \
  "  return 0.25 * (texture(uShTex, vec3(s.xy + vec2(-o.x, -o.y), z)) + texture(uShTex, vec3(s.xy + vec2(o.x, -o.y), z)) +\n" \
  "                 texture(uShTex, vec3(s.xy + vec2(-o.x, o.y), z)) + texture(uShTex, vec3(s.xy + vec2(o.x, o.y), z)));\n" \
  "}\n"

static const char* kSceneVS = SHADER_HEAD R"(
layout(location=0) in vec3 aPos;
layout(location=1) in vec4 aNrm;
layout(location=2) in vec2 aUV;
uniform mat4 uVP, uShVP;
uniform vec3 uHemiS, uHemiG, uSunDir;
uniform vec2 uUVs;
out vec3 vHemi;
out float vNdl;
out vec3 vPos;
out vec2 vUV;
out vec3 vSh;
void main() {
  vec3 n = normalize(aNrm.xyz);
  vHemi = mix(uHemiG, uHemiS, n.y * 0.5 + 0.5);
  vNdl = max(dot(n, -uSunDir), 0.0);
  vPos = aPos;
  vUV = aUV * uUVs;
  vSh = (uShVP * vec4(aPos + n * 0.07, 1.0)).xyz * 0.5 + 0.5;
  gl_Position = uVP * vec4(aPos, 1.0);
}
)";

static const char* kSceneFS = SHADER_HEAD SHADOW_FN R"(
in vec3 vHemi;
in float vNdl;
in vec3 vPos;
in vec2 vUV;
in vec3 vSh;
uniform sampler2D uTex;
uniform vec3 uEye, uFogCol, uBase, uEmit, uSunCol;
uniform float uFogDen, uAlpha;
out vec4 oCol;
void main() {
  float d = length(vPos - uEye);
  float f = exp(-d * d * uFogDen * uFogDen);  // niebla EXP2 como Babylon
  float sh = vNdl > 0.0 ? shadowAt(vSh) : 1.0;
  vec3 lit = vHemi + uSunCol * (vNdl * sh);
  vec3 c = (uBase * lit + uEmit) * texture(uTex, vUV).rgb;
  oCol = vec4(mix(uFogCol, c, f), uAlpha);
}
)";

static const char* kShadowVS = SHADER_HEAD R"(
layout(location=0) in vec3 aPos;
uniform mat4 uSdVP;
void main() { gl_Position = uSdVP * vec4(aPos, 1.0); }
)";
static const char* kShadowFS = SHADER_HEAD R"(
out vec4 oCol;
void main() { oCol = vec4(1.0); }
)";

static const char* kSkyVS = SHADER_HEAD R"(
out vec2 vP;
void main() {
  vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
  vP = p * 2.0 - 1.0;
  gl_Position = vec4(vP, 1.0, 1.0);  // profundidad 1: solo donde no hay geometría
}
)";
static const char* kSkyFS = SHADER_HEAD R"(
in vec2 vP;
uniform sampler2D uTex;
uniform vec3 uR, uU, uF, uTint;
uniform float uRot;
out vec4 oCol;
void main() {
  vec3 d = normalize(uF + uR * vP.x + uU * vP.y);
  float t = acos(clamp(d.y, -1.0, 1.0)) * 0.31830989;
  float u = (atan(d.z, d.x) - uRot) * 0.15915494;  // equirrectangular como la esfera de Babylon (z de Babylon = -z nativa)
  oCol = vec4(texture(uTex, vec2(u, 1.0 - t)).rgb * uTint, 1.0);
}
)";

static const char* kObjVS = SHADER_HEAD R"(
layout(location=0) in vec3 aPos;
layout(location=1) in vec4 aNrm;
layout(location=2) in vec4 aCol;
uniform mat4 uVP, uShVP;
uniform vec3 uHemiS, uHemiG;
out vec3 vHemi;
out float vNdl;
out vec3 vPos;
out vec3 vCol;
out vec3 vSh;
out float vEm;
uniform vec3 uSunDir;
void main() {
  vec3 n = normalize(aNrm.xyz);
  vHemi = mix(uHemiG, uHemiS, n.y * 0.5 + 0.5);
  vNdl = max(dot(n, -uSunDir), 0.0);
  vEm = aNrm.w;
  vCol = aCol.rgb;
  vPos = aPos;
  vSh = (uShVP * vec4(aPos + n * 0.07, 1.0)).xyz * 0.5 + 0.5;
  gl_Position = uVP * vec4(aPos, 1.0);
}
)";

static const char* kObjFS = SHADER_HEAD SHADOW_FN R"(
in vec3 vHemi;
in float vNdl;
in vec3 vPos;
in vec3 vCol;
in vec3 vSh;
in float vEm;
uniform vec3 uEye, uFogCol, uSunCol;
uniform float uFogDen;
out vec4 oCol;
void main() {
  float d = length(vPos - uEye);
  float f = exp(-d * d * uFogDen * uFogDen);
  float sh = (vNdl > 0.0 && vEm < 0.5) ? shadowAt(vSh) : 1.0;
  vec3 lit = mix(vHemi + uSunCol * (vNdl * sh), vec3(1.0), vEm);
  oCol = vec4(mix(uFogCol, vCol * lit, f), 1.0);
}
)";

static const char* kModVS = SHADER_HEAD R"(
layout(location=0) in vec3 aPos;
layout(location=1) in vec4 aNrm;
layout(location=2) in vec4 aJS;   // x = hueso, y = entrada de la paleta
uniform mat4 uVP, uShVP;
uniform mat4 uBones[16];
uniform vec4 uPal[8];
uniform vec3 uHemiS, uHemiG, uSunDir;
uniform vec4 uTint;
out vec3 vHemi;
out float vNdl;
out vec3 vPos;
out vec3 vCol;
out vec3 vSh;
out float vEm;
void main() {
  mat4 B = uBones[int(aJS.x + 0.5)];
  vec4 pal = uPal[int(aJS.y + 0.5)];
  vec3 wp = (B * vec4(aPos, 1.0)).xyz;
  vec3 n = normalize(mat3(B) * aNrm.xyz);
  vHemi = mix(uHemiG, uHemiS, n.y * 0.5 + 0.5);
  vNdl = max(dot(n, -uSunDir), 0.0);
  vEm = pal.a;
  vCol = mix(pal.rgb, uTint.rgb, uTint.a);
  vPos = wp;
  vSh = (uShVP * vec4(wp + n * 0.05, 1.0)).xyz * 0.5 + 0.5;
  gl_Position = uVP * vec4(wp, 1.0);
}
)";

static const char* kFxVS = SHADER_HEAD R"(
layout(location=0) in vec3 aPos;
layout(location=1) in vec4 aCol;
uniform mat4 uVP;
out vec4 vCol;
void main() {
  vCol = aCol;
  gl_Position = uVP * vec4(aPos, 1.0);
}
)";

static const char* kFxFS = SHADER_HEAD R"(
in vec4 vCol;
out vec4 oCol;
void main() { oCol = vCol; }
)";

static const char* kHudVS = SHADER_HEAD R"(
layout(location=0) in vec2 aPos;
layout(location=1) in vec2 aUV;
layout(location=2) in vec4 aCol;
uniform vec2 uScr;
out vec4 vCol;
out vec2 vUV;
void main() {
  vCol = aCol; vUV = aUV;
  gl_Position = vec4(aPos.x / uScr.x * 2.0 - 1.0, 1.0 - aPos.y / uScr.y * 2.0, 0.0, 1.0);
}
)";

static const char* kHudFS = SHADER_HEAD R"(
in vec4 vCol;
in vec2 vUV;
uniform sampler2D uTex;
uniform sampler2D uFont;
out vec4 oCol;
void main() {
  if (vUV.x < 0.0) { oCol = vCol; return; }
  if (vUV.y >= 4.0) {  // texto: campo de distancia (borde en 0,5); el suavizado sale de la derivada, así sirve a cualquier tamaño
    float d = texture(uFont, vec2(vUV.x, vUV.y - 4.0)).r;
    float w = clamp(fwidth(d) * 0.7, 0.02, 0.25);
    oCol = vec4(vCol.rgb, vCol.a * smoothstep(0.5 - w, 0.5 + w, d));
    return;
  }
  oCol = vCol * texture(uTex, vUV);
}
)";

static const char* kBlitVS = SHADER_HEAD R"(
out vec2 vUV;
void main() {
  vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
  vUV = p;
  gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";

static const char* kBlitFS = SHADER_HEAD R"(
in vec2 vUV;
uniform sampler2D uTex;
out vec4 oCol;
void main() { oCol = texture(uTex, vUV); }
)";

static unsigned compile(unsigned type, const char* src) {
  unsigned s = glCreateShader(type);
  glShaderSource(s, 1, &src, nullptr);
  glCompileShader(s);
  int ok = 0;
  glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
  if (!ok) { char log[1024]; glGetShaderInfoLog(s, sizeof log, nullptr, log); LOGE("Error de shader: %s", log); glDeleteShader(s); return 0; }
  return s;
}

static unsigned program(const char* vs, const char* fs) {
  unsigned v = compile(GL_VERTEX_SHADER, vs), f = compile(GL_FRAGMENT_SHADER, fs);
  if (!v || !f) return 0;
  unsigned p = glCreateProgram();
  glAttachShader(p, v); glAttachShader(p, f);
  glLinkProgram(p);
  glDeleteShader(v); glDeleteShader(f);
  int ok = 0;
  glGetProgramiv(p, GL_LINK_STATUS, &ok);
  if (!ok) { char log[1024]; glGetProgramInfoLog(p, sizeof log, nullptr, log); LOGE("Error al enlazar: %s", log); glDeleteProgram(p); return 0; }
  return p;
}

bool Renderer::init() {
  progScene_ = program(kSceneVS, kSceneFS);
  progHud_ = program(kHudVS, kHudFS);
  progBlit_ = program(kBlitVS, kBlitFS);
  progObj_ = program(kObjVS, kObjFS);
  progFx_ = program(kFxVS, kFxFS);
  progSky_ = program(kSkyVS, kSkyFS);
  progShadow_ = program(kShadowVS, kShadowFS);
  progMod_ = program(kModVS, kObjFS);
  if (!progMod_) return false;
  if (!progScene_ || !progHud_ || !progBlit_ || !progObj_ || !progFx_ || !progSky_ || !progShadow_) return false;
  auto U = [](unsigned p, const char* n) { return glGetUniformLocation(p, n); };
  uVP_ = U(progScene_, "uVP"); uEye_ = U(progScene_, "uEye"); uHemiS_ = U(progScene_, "uHemiS"); uHemiG_ = U(progScene_, "uHemiG");
  uSunDir_ = U(progScene_, "uSunDir"); uSunCol_ = U(progScene_, "uSunCol"); uFogCol_ = U(progScene_, "uFogCol"); uFogDen_ = U(progScene_, "uFogDen");
  uBase_ = U(progScene_, "uBase"); uEmit_ = U(progScene_, "uEmit"); uAlpha_ = U(progScene_, "uAlpha");
  uTex_ = U(progScene_, "uTex"); uUVs_ = U(progScene_, "uUVs"); uShVP_ = U(progScene_, "uShVP"); uShOn_ = U(progScene_, "uShCfg"); uShTex_ = U(progScene_, "uShTex");
  uoShVP_ = U(progObj_, "uShVP"); uoShOn_ = U(progObj_, "uShCfg"); uoShTex_ = U(progObj_, "uShTex");
  uSkyTex_ = U(progSky_, "uTex"); uSkyR_ = U(progSky_, "uR"); uSkyU_ = U(progSky_, "uU"); uSkyF_ = U(progSky_, "uF"); uSkyTint_ = U(progSky_, "uTint"); uSkyRot_ = U(progSky_, "uRot");
  uSdVP_ = U(progShadow_, "uSdVP");
  uHudScr_ = U(progHud_, "uScr"); uHudTex_ = U(progHud_, "uTex"); uHudFont_ = U(progHud_, "uFont"); uBlitTex_ = U(progBlit_, "uTex");
  uoVP_ = U(progObj_, "uVP"); uoEye_ = U(progObj_, "uEye"); uoHemiS_ = U(progObj_, "uHemiS"); uoHemiG_ = U(progObj_, "uHemiG");
  uoSunDir_ = U(progObj_, "uSunDir"); uoSunCol_ = U(progObj_, "uSunCol"); uoFogCol_ = U(progObj_, "uFogCol"); uoFogDen_ = U(progObj_, "uFogDen");
  ufVP_ = U(progFx_, "uVP");
  umVP_ = U(progMod_, "uVP"); umShVP_ = U(progMod_, "uShVP"); umShOn_ = U(progMod_, "uShCfg"); umShTex_ = U(progMod_, "uShTex"); umEye_ = U(progMod_, "uEye");
  umHemiS_ = U(progMod_, "uHemiS"); umHemiG_ = U(progMod_, "uHemiG"); umSunDir_ = U(progMod_, "uSunDir"); umSunCol_ = U(progMod_, "uSunCol");
  umFogCol_ = U(progMod_, "uFogCol"); umFogDen_ = U(progMod_, "uFogDen"); umBones_ = U(progMod_, "uBones[0]"); umPal_ = U(progMod_, "uPal[0]"); umTint_ = U(progMod_, "uTint");

  glGenVertexArrays(1, &objVao_);
  glGenBuffers(1, &objVbo_);
  glBindVertexArray(objVao_);
  glBindBuffer(GL_ARRAY_BUFFER, objVbo_);
  glBufferData(GL_ARRAY_BUFFER, sizeof obj_, nullptr, GL_STREAM_DRAW);
  glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(ObjVert), (void*)0);
  glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_BYTE, GL_TRUE, sizeof(ObjVert), (void*)12);
  glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(ObjVert), (void*)16);
  glGenVertexArrays(1, &fxVao_);
  glGenBuffers(1, &fxVbo_);
  glBindVertexArray(fxVao_);
  glBindBuffer(GL_ARRAY_BUFFER, fxVbo_);
  glBufferData(GL_ARRAY_BUFFER, sizeof fxA_, nullptr, GL_STREAM_DRAW);
  glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(FxVert), (void*)0);
  glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(FxVert), (void*)12);

  glGenVertexArrays(1, &hudVao_);
  glGenBuffers(1, &hudVbo_);
  glBindVertexArray(hudVao_);
  glBindBuffer(GL_ARRAY_BUFFER, hudVbo_);
  glBufferData(GL_ARRAY_BUFFER, sizeof hudVerts_, nullptr, GL_STREAM_DRAW);
  glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)0);
  glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(2 * sizeof(float)));
  glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(4 * sizeof(float)));
  glGenVertexArrays(1, &blitVao_);
  {  // textura blanca de 1x1 para los materiales sin textura
    const uint8_t white[4] = {255, 255, 255, 255};
    glGenTextures(1, &whiteTex_);
    glBindTexture(GL_TEXTURE_2D, whiteTex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, white);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  }
  inited_ = true;
  return true;
}

void Renderer::destroyTargets() {
  if (fbo_) glDeleteFramebuffers(1, &fbo_);
  if (colorTex_) glDeleteTextures(1, &colorTex_);
  if (depthRb_) glDeleteRenderbuffers(1, &depthRb_);
  fbo_ = colorTex_ = depthRb_ = 0;
}

void Renderer::createTargets() {
  destroyTargets();
  float sc = renderScaleOf(quality_);
  rw_ = std::max(1, (int)(w_ * sc)); rh_ = std::max(1, (int)(h_ * sc));
  if (sc >= 0.999f) { rw_ = w_; rh_ = h_; return; }  // Alta: directo a pantalla, sin FBO
  glGenTextures(1, &colorTex_);
  glBindTexture(GL_TEXTURE_2D, colorTex_);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, rw_, rh_, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glGenRenderbuffers(1, &depthRb_);
  glBindRenderbuffer(GL_RENDERBUFFER, depthRb_);
  glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, rw_, rh_);
  glGenFramebuffers(1, &fbo_);
  glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorTex_, 0);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depthRb_);
  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
    LOGE("FBO incompleto: se renderiza a pantalla completa");
    destroyTargets();
    rw_ = w_; rh_ = h_;
  }
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Renderer::resize(int w, int h) {
  w_ = w; h_ = h;
  if (inited_) createTargets();
}

void Renderer::setQuality(Quality q) {
  quality_ = q;
  if (inited_ && w_ > 0) createTargets();
}

unsigned Renderer::loadTexture(const std::string& rel, bool repeat) {
  std::vector<uint8_t> file;
  if (!assetRead(rel, file)) { LOGE("Falta la textura %s", rel.c_str()); return 0; }
  int w = 0, h = 0, n = 0;
  uint8_t* px = stbi_load_from_memory(file.data(), (int)file.size(), &w, &h, &n, 4);
  if (!px) { LOGE("Textura no válida: %s", rel.c_str()); return 0; }
  unsigned t = 0;
  glGenTextures(1, &t);
  glBindTexture(GL_TEXTURE_2D, t);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
  stbi_image_free(px);
  if (repeat) glGenerateMipmap(GL_TEXTURE_2D);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, repeat ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
  return t;
}

void Renderer::uploadMap(const GltfScene& scene, const MapData& map) {
  for (auto& b : batches_) { glDeleteBuffers(1, &b.vbo); glDeleteBuffers(1, &b.ibo); glDeleteVertexArrays(1, &b.vao); }
  batches_.clear();
  for (unsigned t : texIds_) glDeleteTextures(1, &t);
  texIds_.clear();
  if (skyTex_) { glDeleteTextures(1, &skyTex_); skyTex_ = 0; }
  look_.env = map.env;
  // --- materiales: tabla del JSON (valores del juego web) o, si falta, los del .glb ---
  rmats_.clear();
  std::map<std::string, int> texIndex;
  for (const GltfMaterial& gm : scene.materials) {
    RMat r;
    auto it = map.mats.find(gm.name);
    if (it != map.mats.end()) {
      const MapMat& m = it->second;
      r.base = m.base; r.emit = m.emit; r.alpha = m.alpha; r.unlit = m.unlit; r.u = m.uScale; r.v = m.vScale;
      for (int k = 0; k < 3; ++k) r.pulse[k] = m.pulse[k];
      if (!m.tex.empty()) {
        auto ti = texIndex.find(m.tex);
        if (ti == texIndex.end()) {
          unsigned t = loadTexture("textures/" + m.tex + ".png", true);
          if (t) { texIds_.push_back(t); ti = texIndex.emplace(m.tex, (int)texIds_.size() - 1).first; }
        }
        if (ti != texIndex.end()) r.tex = ti->second;
      }
    } else {
      r.base = {gm.base[0], gm.base[1], gm.base[2]}; r.emit = {gm.emissive[0], gm.emissive[1], gm.emissive[2]}; r.alpha = gm.alpha;
    }
    r.blend = r.alpha < 0.999f || gm.blend;
    r.doubleSided = gm.doubleSided;
    rmats_.push_back(r);
  }
  hasSky_ = false;
  if (!map.skyFile.empty()) {
    skyTex_ = loadTexture(map.skyFile, false);
    hasSky_ = skyTex_ != 0;
    skyRot_ = map.skyRotY;
  }
  // --- geometría por material: 24 bytes por vértice (pos 3f, normal 3b + 1, uv 2f) ---
  bmin_ = {1e9f, 1e9f, 1e9f}; bmax_ = {-1e9f, -1e9f, -1e9f};
  for (int m = 0; m < (int)rmats_.size(); ++m) {
    size_t nv = 0, ni = 0;
    for (auto& p : scene.prims) if (p.material == m && !p.hidden) { nv += p.pos.size() / 3; ni += p.idx.size(); }
    if (!ni) continue;
    const bool idx32 = nv > 65535;
    std::vector<uint8_t> vb(nv * 24);
    std::vector<uint8_t> ib(ni * (idx32 ? 4 : 2));
    size_t vo = 0, io = 0, base = 0;
    for (auto& p : scene.prims) {
      if (p.hidden) continue;  // hid_: solo colisión
      if (p.material != m) continue;
      const size_t n = p.pos.size() / 3;
      for (size_t v = 0; v < n; ++v) {
        uint8_t* d = &vb[(vo + v) * 24];
        std::memcpy(d, &p.pos[v * 3], 12);
        for (int c = 0; c < 3; ++c) d[12 + c] = (uint8_t)(int8_t)std::lround(clampf(p.nrm[v * 3 + c], -1, 1) * 127.0f);
        d[15] = 0;
        const float uv[2] = {p.uv.empty() ? 0.0f : p.uv[v * 2], p.uv.empty() ? 0.0f : p.uv[v * 2 + 1]};
        std::memcpy(d + 16, uv, 8);
        bmin_ = {std::min(bmin_.x, p.pos[v * 3]), std::min(bmin_.y, p.pos[v * 3 + 1]), std::min(bmin_.z, p.pos[v * 3 + 2])};
        bmax_ = {std::max(bmax_.x, p.pos[v * 3]), std::max(bmax_.y, p.pos[v * 3 + 1]), std::max(bmax_.z, p.pos[v * 3 + 2])};
      }
      for (uint32_t k : p.idx) {
        uint32_t id = (uint32_t)base + k;
        if (idx32) std::memcpy(&ib[io * 4], &id, 4); else { uint16_t s = (uint16_t)id; std::memcpy(&ib[io * 2], &s, 2); }
        ++io;
      }
      vo += n; base += n;
    }
    Batch b;
    b.material = m; b.count = (int)ni; b.idx32 = idx32;
    glGenVertexArrays(1, &b.vao); glGenBuffers(1, &b.vbo); glGenBuffers(1, &b.ibo);
    glBindVertexArray(b.vao);
    glBindBuffer(GL_ARRAY_BUFFER, b.vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)vb.size(), vb.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, b.ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)ib.size(), ib.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 24, (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_BYTE, GL_TRUE, 24, (void*)12);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 24, (void*)16);
    batches_.push_back(b);
  }
  glBindVertexArray(0);
  mapReady_ = true;
  shadowDirty_ = true;
}

/// Mapa de sombras del sol: proyección ortográfica que encaja la caja del mapa. Se dibuja una sola vez (la dirección del sol no cambia).
void Renderer::buildShadow() {
  shadowDirty_ = false;
  if (shadowTex_) { glDeleteTextures(1, &shadowTex_); shadowTex_ = 0; }
  if (shadowFbo_) { glDeleteFramebuffers(1, &shadowFbo_); shadowFbo_ = 0; }
  shadowSize_ = shadowSizeOf(quality_);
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
    glBindVertexArray(b.vao);
    glDrawElements(GL_TRIANGLES, b.count, b.idx32 ? GL_UNSIGNED_INT : GL_UNSIGNED_SHORT, nullptr);
  }
  glDisable(GL_POLYGON_OFFSET_FILL);
  glEnable(GL_CULL_FACE);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Renderer::drawBatches(bool blendPass) {
  glActiveTexture(GL_TEXTURE0);
  int lastTex = -2;
  for (const Batch& b : batches_) {
    const RMat& m = rmats_[b.material];
    if (m.blend != blendPass) continue;
    Vec3 em = m.emit;
    if (!m.unlit) em = {em.x * look_.emitTint.x, em.y * look_.emitTint.y, em.z * look_.emitTint.z};
    if (m.pulse[2] > 0) { const float k = m.pulse[0] + m.pulse[1] * std::sin(timeSeconds * 1000.0f / m.pulse[2]); em = em * k; }
    glUniform3f(uBase_, m.base.x, m.base.y, m.base.z);
    glUniform3f(uEmit_, em.x, em.y, em.z);
    glUniform1f(uAlpha_, m.alpha);
    if (m.tex != lastTex) {
      glBindTexture(GL_TEXTURE_2D, m.tex >= 0 ? texIds_[(size_t)m.tex] : whiteTex_);
      glUniform2f(uUVs_, m.tex >= 0 ? m.u : 1.0f, m.tex >= 0 ? m.v : 1.0f);
      lastTex = m.tex;
    } else glUniform2f(uUVs_, m.tex >= 0 ? m.u : 1.0f, m.tex >= 0 ? m.v : 1.0f);
    if (m.doubleSided) glDisable(GL_CULL_FACE); else glEnable(GL_CULL_FACE);
    glBindVertexArray(b.vao);
    glDrawElements(GL_TRIANGLES, b.count, b.idx32 ? GL_UNSIGNED_INT : GL_UNSIGNED_SHORT, nullptr);
  }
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
  glUniform3f(uSkyTint_, look_.skyTint.x, look_.skyTint.y, look_.skyTint.z);
  glUniform1f(uSkyRot_, skyRot_);
  glDepthMask(GL_FALSE);
  glDepthFunc(GL_LEQUAL);
  glDisable(GL_CULL_FACE);
  glBindVertexArray(blitVao_);
  glDrawArrays(GL_TRIANGLES, 0, 3);
  glDepthFunc(GL_LESS);
  glDepthMask(GL_TRUE);
}

void Renderer::beginFrame(const CameraView& cam) {
  hudCount_ = 0; objN_ = fxAN_ = fxBN_ = 0;
  {
    Vec3 f = forwardFromAngles(cam.yaw, cam.pitch);
    camR_ = normalize(cross(f, Vec3{0, 1, 0}));
    camU_ = cross(camR_, f);
  }
  if (shadowDirty_) buildShadow();
  const MapEnv& env = look_.env;
  glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
  glViewport(0, 0, rw_, rh_);
  glDisable(GL_BLEND);
  glEnable(GL_DEPTH_TEST);
  glDepthMask(GL_TRUE);
  glFrontFace(GL_CCW);
  glCullFace(GL_BACK);
  glClearColor(env.clear.x, env.clear.y, env.clear.z, 1);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  if (!mapReady_) return;
  eye_ = cam.eye;
  float aspect = h_ > 0 ? (float)w_ / (float)h_ : 1.0f;
  vp_ = mul(perspective(cam.fovY, aspect, 0.08f, 600.0f), viewFromAngles(cam.eye, cam.yaw, cam.pitch));
  glUseProgram(progScene_);
  worldVP_ = vp_;
  curVP_ = vp_; curFog_ = env.density; curShadows_ = true;
  glUniformMatrix4fv(uVP_, 1, GL_FALSE, vp_.m);
  glUniformMatrix4fv(uShVP_, 1, GL_FALSE, shadowVP_.m);
  glUniform3f(uEye_, eye_.x, eye_.y, eye_.z);
  glUniform3f(uHemiS_, env.hemiSky.x, env.hemiSky.y, env.hemiSky.z);
  glUniform3f(uHemiG_, env.hemiGround.x, env.hemiGround.y, env.hemiGround.z);
  glUniform3f(uSunDir_, env.sunDir.x, env.sunDir.y, env.sunDir.z);
  glUniform3f(uSunCol_, env.sunColor.x, env.sunColor.y, env.sunColor.z);
  glUniform3f(uFogCol_, env.fog.x, env.fog.y, env.fog.z);
  glUniform1f(uFogDen_, env.density);
  glUniform1i(uTex_, 0);
  glUniform1i(uShTex_, 1);
  glUniform2f(uShOn_, shadowSize_ ? (quality_ == Quality::Alta ? 2.0f : 1.0f) : 0.0f, shadowSize_ ? 1.0f / (float)shadowSize_ : 0.0f);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, shadowSize_ ? shadowTex_ : whiteTex_);
  if (!shadowSize_) {  // sin sombras: whiteTex_ no tiene comparación; el shader no la usa (uShCfg.x = 0)
  }
  glActiveTexture(GL_TEXTURE0);
  if (mapVisible_) { drawBatches(false); drawSky(cam, aspect); }
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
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
  glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, w, h, 0, GL_RED, GL_UNSIGNED_BYTE, px);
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
  const MapEnv& env_ = look_.env;
  glUseProgram(progObj_);
  glUniformMatrix4fv(uoVP_, 1, GL_FALSE, vp.m);
  glUniformMatrix4fv(uoShVP_, 1, GL_FALSE, shadowVP_.m);
  glUniform1i(uoShTex_, 1);
  glUniform2f(uoShOn_, shadows && shadowSize_ ? (quality_ == Quality::Alta ? 2.0f : 1.0f) : 0.0f, shadowSize_ ? 1.0f / (float)shadowSize_ : 0.0f);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, shadowSize_ ? shadowTex_ : whiteTex_);
  glActiveTexture(GL_TEXTURE0);
  glUniform3f(uoEye_, eye_.x, eye_.y, eye_.z);
  glUniform3f(uoHemiS_, env_.hemiSky.x, env_.hemiSky.y, env_.hemiSky.z);
  glUniform3f(uoHemiG_, env_.hemiGround.x, env_.hemiGround.y, env_.hemiGround.z);
  glUniform3f(uoSunDir_, env_.sunDir.x, env_.sunDir.y, env_.sunDir.z);
  glUniform3f(uoSunCol_, env_.sunColor.x, env_.sunColor.y, env_.sunColor.z);
  glUniform3f(uoFogCol_, env_.fog.x, env_.fog.y, env_.fog.z);
  glUniform1f(uoFogDen_, fogDen);
}

void Renderer::drawDyn(const Mat4& vp, float fogDen, bool shadows) {
  glEnable(GL_DEPTH_TEST);
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
  glEnable(GL_CULL_FACE);
  if (objN_) {
    setObjUniforms(vp, fogDen, shadows);
    glBindVertexArray(objVao_);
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
    glBindVertexArray(fxVao_);
    glBindBuffer(GL_ARRAY_BUFFER, fxVbo_);
    if (fxAN_) {
      glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
      glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(fxAN_ * sizeof(FxVert)), fxA_, GL_STREAM_DRAW);
      glDrawArrays(GL_TRIANGLES, 0, fxAN_);
    }
    if (fxBN_) {
      glBlendFunc(GL_SRC_ALPHA, GL_ONE);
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
  curVP_ = vp_; curFog_ = 0.0f; curShadows_ = false;
}

void Renderer::flushViewmodel() {
  if (!mapReady_) { objN_ = fxAN_ = fxBN_ = 0; return; }
  drawDyn(vp_, 0.0f, false);
}

static void modelAttribs(unsigned vbo) {
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVert), (void*)0);
  glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_BYTE, GL_TRUE, sizeof(ModelVert), (void*)12);       // nx,ny,nz,joint (el cuarto no se usa como normal)
  glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_FALSE, sizeof(ModelVert), (void*)15);  // joint, slot, 0, 0
}

int Renderer::createModel(const ModelVert* v, int nv, const uint32_t* idx, int ni) {
  GpuModel m;
  m.owner = true; m.used = true; m.count = ni;
  glGenVertexArrays(1, &m.vao); glGenBuffers(1, &m.vbo); glGenBuffers(1, &m.ibo);
  glBindVertexArray(m.vao);
  glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
  glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)nv * sizeof(ModelVert)), v, GL_STATIC_DRAW);
  modelAttribs(m.vbo);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.ibo);
  glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)ni * sizeof(uint32_t)), idx, GL_STATIC_DRAW);
  glBindVertexArray(0);
  for (size_t i = 0; i < models_.size(); ++i) if (!models_[i].used) { models_[i] = m; return (int)i; }
  models_.push_back(m);
  return (int)models_.size() - 1;
}

int Renderer::cloneModel(int base) {
  if (base < 0 || base >= (int)models_.size() || !models_[(size_t)base].used) return -1;
  GpuModel m;
  m.owner = false; m.used = true; m.vbo = models_[(size_t)base].vbo; m.count = 0;
  glGenVertexArrays(1, &m.vao); glGenBuffers(1, &m.ibo);
  glBindVertexArray(m.vao);
  modelAttribs(m.vbo);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.ibo);
  glBindVertexArray(0);
  models_.push_back(m);
  return (int)models_.size() - 1;
}

void Renderer::setModelIndices(int id, const uint32_t* idx, int ni) {
  if (id < 0 || id >= (int)models_.size()) return;
  GpuModel& m = models_[(size_t)id];
  glBindVertexArray(m.vao);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.ibo);
  glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)ni * sizeof(uint32_t)), idx, GL_STATIC_DRAW);
  m.count = ni;
  glBindVertexArray(0);
}

void Renderer::drawModel(int id, const Mat4* bones, int nBones, const ModelPal* pal, int nPal, const Vec3& tint, float tintAmt) {
  if (!mapReady_ || id < 0 || id >= (int)models_.size() || !models_[(size_t)id].count) return;
  const GpuModel& m = models_[(size_t)id];
  const MapEnv& env = look_.env;
  glEnable(GL_DEPTH_TEST); glDepthMask(GL_TRUE); glDisable(GL_BLEND); glEnable(GL_CULL_FACE);
  glUseProgram(progMod_);
  glUniformMatrix4fv(umVP_, 1, GL_FALSE, curVP_.m);
  glUniformMatrix4fv(umShVP_, 1, GL_FALSE, shadowVP_.m);
  glUniform1i(umShTex_, 1);
  glUniform2f(umShOn_, curShadows_ && shadowSize_ ? (quality_ == Quality::Alta ? 2.0f : 1.0f) : 0.0f, shadowSize_ ? 1.0f / (float)shadowSize_ : 0.0f);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, shadowSize_ ? shadowTex_ : whiteTex_);
  glActiveTexture(GL_TEXTURE0);
  glUniform3f(umEye_, eye_.x, eye_.y, eye_.z);
  glUniform3f(umHemiS_, env.hemiSky.x, env.hemiSky.y, env.hemiSky.z);
  glUniform3f(umHemiG_, env.hemiGround.x, env.hemiGround.y, env.hemiGround.z);
  glUniform3f(umSunDir_, env.sunDir.x, env.sunDir.y, env.sunDir.z);
  glUniform3f(umSunCol_, env.sunColor.x, env.sunColor.y, env.sunColor.z);
  glUniform3f(umFogCol_, env.fog.x, env.fog.y, env.fog.z);
  glUniform1f(umFogDen_, curFog_);
  glUniform4f(umTint_, tint.x, tint.y, tint.z, tintAmt);
  glUniformMatrix4fv(umBones_, nBones < 16 ? nBones : 16, GL_FALSE, bones[0].m);
  float p4[32];
  for (int i = 0; i < 8; ++i) {
    const ModelPal& q = pal[i < nPal ? i : 0];
    p4[i * 4] = q.r; p4[i * 4 + 1] = q.g; p4[i * 4 + 2] = q.b; p4[i * 4 + 3] = q.emit;
  }
  glUniform4fv(umPal_, 8, p4);
  glBindVertexArray(m.vao);
  glDrawElements(GL_TRIANGLES, m.count, GL_UNSIGNED_INT, nullptr);
  glBindVertexArray(0);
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

void Renderer::endFrame() {
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glViewport(0, 0, w_, h_);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_CULL_FACE);
  if (fbo_) {  // copia el FBO reducido a pantalla con filtrado lineal
    glUseProgram(progBlit_);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, colorTex_);
    glUniform1i(uBlitTex_, 0);
    glBindVertexArray(blitVao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
  }
  if (hudCount_) {
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(progHud_);
    glUniform2f(uHudScr_, (float)w_, (float)h_);
    glBindVertexArray(hudVao_);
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
  for (auto& b : batches_) { glDeleteBuffers(1, &b.vbo); glDeleteBuffers(1, &b.ibo); glDeleteVertexArrays(1, &b.vao); }
  batches_.clear();
  destroyTargets();
  for (auto& m : models_) if (m.used) { if (m.owner) glDeleteBuffers(1, &m.vbo); glDeleteBuffers(1, &m.ibo); glDeleteVertexArrays(1, &m.vao); }
  models_.clear();
  if (progMod_) glDeleteProgram(progMod_);
  progMod_ = 0;
  if (objVbo_) glDeleteBuffers(1, &objVbo_);
  if (objVao_) glDeleteVertexArrays(1, &objVao_);
  if (fxVbo_) glDeleteBuffers(1, &fxVbo_);
  if (fxVao_) glDeleteVertexArrays(1, &fxVao_);
  for (unsigned t : texIds_) glDeleteTextures(1, &t);
  texIds_.clear();
  if (skyTex_) glDeleteTextures(1, &skyTex_);
  if (hudTex_) glDeleteTextures(1, &hudTex_);
  if (fontTex_) glDeleteTextures(1, &fontTex_);
  if (whiteTex_) glDeleteTextures(1, &whiteTex_);
  if (shadowTex_) glDeleteTextures(1, &shadowTex_);
  if (shadowFbo_) glDeleteFramebuffers(1, &shadowFbo_);
  if (progSky_) glDeleteProgram(progSky_);
  if (progShadow_) glDeleteProgram(progShadow_);
  skyTex_ = whiteTex_ = shadowTex_ = shadowFbo_ = progSky_ = progShadow_ = 0;
  if (progObj_) glDeleteProgram(progObj_);
  if (progFx_) glDeleteProgram(progFx_);
  objVbo_ = objVao_ = fxVbo_ = fxVao_ = progObj_ = progFx_ = 0;
  if (hudVbo_) glDeleteBuffers(1, &hudVbo_);
  if (hudVao_) glDeleteVertexArrays(1, &hudVao_);
  if (blitVao_) glDeleteVertexArrays(1, &blitVao_);
  if (progScene_) glDeleteProgram(progScene_);
  if (progHud_) glDeleteProgram(progHud_);
  if (progBlit_) glDeleteProgram(progBlit_);
  hudVbo_ = hudVao_ = blitVao_ = progScene_ = progHud_ = progBlit_ = 0;
  hudTex_ = fontTex_ = 0;
  mapReady_ = false;
  inited_ = false;
}

}  // namespace av
