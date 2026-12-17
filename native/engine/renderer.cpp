#include "renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "gl_api.h"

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

static const char* kSceneVS = SHADER_HEAD R"(
layout(location=0) in vec3 aPos;
layout(location=1) in vec4 aNrm;
uniform mat4 uVP;
uniform vec3 uHemiS, uHemiG, uSunDir, uSunCol;
out vec3 vLit;
out vec3 vPos;
void main() {
  vec3 n = normalize(aNrm.xyz);
  vec3 hemi = mix(uHemiG, uHemiS, n.y * 0.5 + 0.5);
  vLit = hemi + uSunCol * max(dot(n, -uSunDir), 0.0);
  vPos = aPos;
  gl_Position = uVP * vec4(aPos, 1.0);
}
)";

static const char* kSceneFS = SHADER_HEAD R"(
in vec3 vLit;
in vec3 vPos;
uniform vec3 uEye, uFogCol, uBase, uEmit;
uniform float uFogDen, uAlpha;
out vec4 oCol;
void main() {
  float d = length(vPos - uEye);
  float f = exp(-d * d * uFogDen * uFogDen);  // niebla EXP2 como Babylon
  vec3 c = uBase * vLit + uEmit;
  oCol = vec4(mix(uFogCol, c, f), uAlpha);
}
)";

static const char* kObjVS = SHADER_HEAD R"(
layout(location=0) in vec3 aPos;
layout(location=1) in vec4 aNrm;
layout(location=2) in vec4 aCol;
uniform mat4 uVP;
uniform vec3 uHemiS, uHemiG, uSunDir, uSunCol;
out vec3 vLit;
out vec3 vPos;
out vec3 vCol;
void main() {
  vec3 n = normalize(aNrm.xyz);
  vec3 hemi = mix(uHemiG, uHemiS, n.y * 0.5 + 0.5);
  vec3 lit = hemi + uSunCol * max(dot(n, -uSunDir), 0.0);
  vLit = mix(lit, vec3(1.0), aNrm.w);
  vCol = aCol.rgb;
  vPos = aPos;
  gl_Position = uVP * vec4(aPos, 1.0);
}
)";

static const char* kObjFS = SHADER_HEAD R"(
in vec3 vLit;
in vec3 vPos;
in vec3 vCol;
uniform vec3 uEye, uFogCol;
uniform float uFogDen;
out vec4 oCol;
void main() {
  float d = length(vPos - uEye);
  float f = exp(-d * d * uFogDen * uFogDen);
  oCol = vec4(mix(uFogCol, vCol * vLit, f), 1.0);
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
layout(location=1) in vec4 aCol;
uniform vec2 uScr;
out vec4 vCol;
void main() {
  vCol = aCol;
  gl_Position = vec4(aPos.x / uScr.x * 2.0 - 1.0, 1.0 - aPos.y / uScr.y * 2.0, 0.0, 1.0);
}
)";

static const char* kHudFS = SHADER_HEAD R"(
in vec4 vCol;
out vec4 oCol;
void main() { oCol = vCol; }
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
  if (!progScene_ || !progHud_ || !progBlit_ || !progObj_ || !progFx_) return false;
  auto U = [](unsigned p, const char* n) { return glGetUniformLocation(p, n); };
  uVP_ = U(progScene_, "uVP"); uEye_ = U(progScene_, "uEye"); uHemiS_ = U(progScene_, "uHemiS"); uHemiG_ = U(progScene_, "uHemiG");
  uSunDir_ = U(progScene_, "uSunDir"); uSunCol_ = U(progScene_, "uSunCol"); uFogCol_ = U(progScene_, "uFogCol"); uFogDen_ = U(progScene_, "uFogDen");
  uBase_ = U(progScene_, "uBase"); uEmit_ = U(progScene_, "uEmit"); uAlpha_ = U(progScene_, "uAlpha");
  uHudScr_ = U(progHud_, "uScr"); uBlitTex_ = U(progBlit_, "uTex");
  uoVP_ = U(progObj_, "uVP"); uoEye_ = U(progObj_, "uEye"); uoHemiS_ = U(progObj_, "uHemiS"); uoHemiG_ = U(progObj_, "uHemiG");
  uoSunDir_ = U(progObj_, "uSunDir"); uoSunCol_ = U(progObj_, "uSunCol"); uoFogCol_ = U(progObj_, "uFogCol"); uoFogDen_ = U(progObj_, "uFogDen");
  ufVP_ = U(progFx_, "uVP");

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
  glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
  glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(2 * sizeof(float)));
  glGenVertexArrays(1, &blitVao_);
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

void Renderer::uploadMap(const GltfScene& scene, const MapEnv& env) {
  for (auto& b : batches_) { glDeleteBuffers(1, &b.vbo); glDeleteBuffers(1, &b.ibo); glDeleteVertexArrays(1, &b.vao); }
  batches_.clear();
  mats_ = scene.materials;
  env_ = env;
  for (int m = 0; m < (int)mats_.size(); ++m) {
    size_t nv = 0, ni = 0;
    for (auto& p : scene.prims) if (p.material == m && !p.hidden) { nv += p.pos.size() / 3; ni += p.idx.size(); }
    if (!ni) continue;
    const bool idx32 = nv > 65535;
    std::vector<uint8_t> vb(nv * 16);
    std::vector<uint8_t> ib(ni * (idx32 ? 4 : 2));
    size_t vo = 0, io = 0, base = 0;
    for (auto& p : scene.prims) {
      if (p.hidden) continue;  // hid_: solo colisión
      if (p.material != m) continue;
      const size_t n = p.pos.size() / 3;
      for (size_t v = 0; v < n; ++v) {
        uint8_t* d = &vb[(vo + v) * 16];
        std::memcpy(d, &p.pos[v * 3], 12);
        for (int c = 0; c < 3; ++c) d[12 + c] = (uint8_t)(int8_t)std::lround(clampf(p.nrm[v * 3 + c], -1, 1) * 127.0f);
        d[15] = 0;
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
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 16, (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_BYTE, GL_TRUE, 16, (void*)12);
    batches_.push_back(b);
  }
  glBindVertexArray(0);
  mapReady_ = true;
}

void Renderer::drawBatches(bool blendPass) {
  for (const Batch& b : batches_) {
    const GltfMaterial& m = mats_[b.material];
    if (m.blend != blendPass) continue;
    glUniform3f(uBase_, m.base[0], m.base[1], m.base[2]);
    glUniform3f(uEmit_, m.emissive[0], m.emissive[1], m.emissive[2]);
    glUniform1f(uAlpha_, m.alpha);
    if (m.doubleSided) glDisable(GL_CULL_FACE); else glEnable(GL_CULL_FACE);
    glBindVertexArray(b.vao);
    glDrawElements(GL_TRIANGLES, b.count, b.idx32 ? GL_UNSIGNED_INT : GL_UNSIGNED_SHORT, nullptr);
  }
}

void Renderer::beginFrame(const CameraView& cam) {
  hudCount_ = 0; objN_ = fxAN_ = fxBN_ = 0;
  {
    Vec3 f = forwardFromAngles(cam.yaw, cam.pitch);
    camR_ = normalize(cross(f, Vec3{0, 1, 0}));
    camU_ = cross(camR_, f);
  }
  glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
  glViewport(0, 0, rw_, rh_);
  glDisable(GL_BLEND);
  glEnable(GL_DEPTH_TEST);
  glDepthMask(GL_TRUE);
  glFrontFace(GL_CCW);
  glCullFace(GL_BACK);
  glClearColor(env_.clear.x, env_.clear.y, env_.clear.z, 1);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  if (!mapReady_) return;
  eye_ = cam.eye;
  float aspect = h_ > 0 ? (float)w_ / (float)h_ : 1.0f;
  vp_ = mul(perspective(cam.fovY, aspect, 0.08f, 600.0f), viewFromAngles(cam.eye, cam.yaw, cam.pitch));
  glUseProgram(progScene_);
  worldVP_ = vp_;
  glUniformMatrix4fv(uVP_, 1, GL_FALSE, vp_.m);
  glUniform3f(uEye_, eye_.x, eye_.y, eye_.z);
  glUniform3f(uHemiS_, env_.hemiSky.x, env_.hemiSky.y, env_.hemiSky.z);
  glUniform3f(uHemiG_, env_.hemiGround.x, env_.hemiGround.y, env_.hemiGround.z);
  glUniform3f(uSunDir_, env_.sunDir.x, env_.sunDir.y, env_.sunDir.z);
  glUniform3f(uSunCol_, env_.sunColor.x, env_.sunColor.y, env_.sunColor.z);
  glUniform3f(uFogCol_, env_.fog.x, env_.fog.y, env_.fog.z);
  glUniform1f(uFogDen_, env_.density);
  drawBatches(false);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glDepthMask(GL_FALSE);
  drawBatches(true);
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
}

void Renderer::pushHud(const float* v, int n) {
  if (hudCount_ + n > kMaxHudVerts) return;
  std::memcpy(&hudVerts_[hudCount_ * 6], v, (size_t)n * 6 * sizeof(float));
  hudCount_ += n;
}

void Renderer::hudRect(float x, float y, float w, float h, float r, float g, float b, float a) {
  if (hudCount_ + 6 > kMaxHudVerts) return;
  float* v = &hudVerts_[hudCount_ * 6];
  hudCount_ += 6;
  const float xs[6] = {x, x + w, x, x + w, x + w, x}, ys[6] = {y, y, y + h, y, y + h, y + h};
  for (int i = 0; i < 6; ++i) { v[i * 6] = xs[i]; v[i * 6 + 1] = ys[i]; v[i * 6 + 2] = r; v[i * 6 + 3] = g; v[i * 6 + 4] = b; v[i * 6 + 5] = a; }
}

void Renderer::hudTri(float x0, float y0, float x1, float y1, float x2, float y2, float r, float g, float b, float a) {
  const float v[18] = {x0, y0, r, g, b, a, x1, y1, r, g, b, a, x2, y2, r, g, b, a};
  pushHud(v, 3);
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

void Renderer::setObjUniforms(const Mat4& vp, float fogDen) {
  glUseProgram(progObj_);
  glUniformMatrix4fv(uoVP_, 1, GL_FALSE, vp.m);
  glUniform3f(uoEye_, eye_.x, eye_.y, eye_.z);
  glUniform3f(uoHemiS_, env_.hemiSky.x, env_.hemiSky.y, env_.hemiSky.z);
  glUniform3f(uoHemiG_, env_.hemiGround.x, env_.hemiGround.y, env_.hemiGround.z);
  glUniform3f(uoSunDir_, env_.sunDir.x, env_.sunDir.y, env_.sunDir.z);
  glUniform3f(uoSunCol_, env_.sunColor.x, env_.sunColor.y, env_.sunColor.z);
  glUniform3f(uoFogCol_, env_.fog.x, env_.fog.y, env_.fog.z);
  glUniform1f(uoFogDen_, fogDen);
}

void Renderer::drawDyn(const Mat4& vp, float fogDen) {
  glEnable(GL_DEPTH_TEST);
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
  glEnable(GL_CULL_FACE);
  if (objN_) {
    setObjUniforms(vp, fogDen);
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
  drawDyn(worldVP_, env_.density);
}

void Renderer::beginViewmodel(const CameraView& cam, float fovY, float zn, float zf) {
  objN_ = fxAN_ = fxBN_ = 0;
  glClear(GL_DEPTH_BUFFER_BIT);
  float aspect = h_ > 0 ? (float)w_ / (float)h_ : 1.0f;
  vp_ = mul(perspective(fovY, aspect, zn, zf), viewFromAngles(cam.eye, cam.yaw, cam.pitch));
}

void Renderer::flushViewmodel() {
  if (!mapReady_) { objN_ = fxAN_ = fxBN_ = 0; return; }
  drawDyn(vp_, 0.0f);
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
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(hudCount_ * 6 * sizeof(float)), hudVerts_, GL_STREAM_DRAW);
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
  if (objVbo_) glDeleteBuffers(1, &objVbo_);
  if (objVao_) glDeleteVertexArrays(1, &objVao_);
  if (fxVbo_) glDeleteBuffers(1, &fxVbo_);
  if (fxVao_) glDeleteVertexArrays(1, &fxVao_);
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
  mapReady_ = false;
  inited_ = false;
}

}  // namespace av
