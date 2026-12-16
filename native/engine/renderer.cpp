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
  if (!progScene_ || !progHud_ || !progBlit_) return false;
  auto U = [](unsigned p, const char* n) { return glGetUniformLocation(p, n); };
  uVP_ = U(progScene_, "uVP"); uEye_ = U(progScene_, "uEye"); uHemiS_ = U(progScene_, "uHemiS"); uHemiG_ = U(progScene_, "uHemiG");
  uSunDir_ = U(progScene_, "uSunDir"); uSunCol_ = U(progScene_, "uSunCol"); uFogCol_ = U(progScene_, "uFogCol"); uFogDen_ = U(progScene_, "uFogDen");
  uBase_ = U(progScene_, "uBase"); uEmit_ = U(progScene_, "uEmit"); uAlpha_ = U(progScene_, "uAlpha");
  uHudScr_ = U(progHud_, "uScr"); uBlitTex_ = U(progBlit_, "uTex");

  glGenVertexArrays(1, &hudVao_);
  glGenBuffers(1, &hudVbo_);
  glBindVertexArray(hudVao_);
  glBindBuffer(GL_ARRAY_BUFFER, hudVbo_);
  glBufferData(GL_ARRAY_BUFFER, sizeof hudVerts_, nullptr, GL_DYNAMIC_DRAW);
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
  hudCount_ = 0;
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

void Renderer::hudRect(float x, float y, float w, float h, float r, float g, float b, float a) {
  if (hudCount_ >= kMaxHudRects) return;
  float* v = &hudVerts_[hudCount_++ * 36];
  const float xs[6] = {x, x + w, x, x + w, x + w, x}, ys[6] = {y, y, y + h, y, y + h, y + h};
  for (int i = 0; i < 6; ++i) { v[i * 6] = xs[i]; v[i * 6 + 1] = ys[i]; v[i * 6 + 2] = r; v[i * 6 + 3] = g; v[i * 6 + 4] = b; v[i * 6 + 5] = a; }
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
    glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)(hudCount_ * 36 * sizeof(float)), hudVerts_);
    glDrawArrays(GL_TRIANGLES, 0, hudCount_ * 6);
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
