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

// La cabecera (#version, precisión, AV_SHADOW/AV_DERIV/AV_FRAG_OUT) la pone shaderPrelude() en tiempo de ejecución según el contexto
// (ES 3, ES 2 o escritorio) y shaderTranslate() pasa el texto a GLSL ES 1.00 en ES 2. Los shaders se escriben en GLSL ES 3.00.
#define SHADER_HEAD ""

// Sombra del sol (mapa estático): común a la escena y a los objetos. 0 = apagada, 1 = una muestra con filtrado bilineal del hardware, 2 = 4 muestras (Alta).
#define SHADOW_FN "#ifdef AV_SHADOW\nuniform sampler2DShadow uShTex;\nuniform sampler2DShadow uDyTex;\nuniform vec2 uShCfg;\nuniform float uDynOn;\n" \
  "float dynShadowAt(vec3 s) {\n" \
  "  if (uDynOn < 0.5 || s.x < 0.0 || s.x > 1.0 || s.y < 0.0 || s.y > 1.0 || s.z > 1.0) return 1.0;\n" \
  "  return texture(uDyTex, vec3(s.xy, s.z - 0.0015));\n" \
  "}\n" \
  "float shadowAt(vec3 s) {\n" \
  "  if (uShCfg.x < 0.5 || s.x < 0.0 || s.x > 1.0 || s.y < 0.0 || s.y > 1.0 || s.z > 1.0) return 1.0;\n" \
  "  float z = s.z - 0.0012;\n" \
  "  if (uShCfg.x < 1.5) return texture(uShTex, vec3(s.xy, z));\n" \
  "  vec2 o = vec2(0.75 * uShCfg.y);\n" \
  "  return 0.25 * (texture(uShTex, vec3(s.xy + vec2(-o.x, -o.y), z)) + texture(uShTex, vec3(s.xy + vec2(o.x, -o.y), z)) +\n" \
  "                 texture(uShTex, vec3(s.xy + vec2(-o.x, o.y), z)) + texture(uShTex, vec3(s.xy + vec2(o.x, o.y), z)));\n" \
  "}\n" \
  "#else\n" \
  "uniform vec2 uShCfg;\nuniform float uDynOn;\n" \
  "float dynShadowAt(vec3 s) { return 1.0; }\nfloat shadowAt(vec3 s) { return 1.0; }\n" \
  "#endif\n"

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
out vec3 vN;
void main() {
  vec3 n = normalize(aNrm.xyz);
  vN = n;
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
in vec3 vN;
uniform sampler2D uTex;
uniform sampler2D uNrm;
uniform vec3 uEye, uFogCol, uBase, uEmit, uSunCol, uSunDir, uHemiS, uHemiG;
uniform float uFogDen, uAlpha, uSpec, uBump;
AV_FRAG_OUT
uniform vec4 uLP[4];
uniform vec3 uLC[4];
// luces de punto del mapa (kit nativo): 4 huecos fijos (los vacíos con color 0), caída cuadrática y Lambert
vec3 pointLights(vec3 P, vec3 N) {
  vec3 acc = vec3(0.0);
  for (int i = 0; i < 4; i++) {
    vec3 L = uLP[i].xyz - P;
    float dl = max(length(L), 0.001);
    float a = clamp(1.0 - dl / uLP[i].w, 0.0, 1.0);
    acc += uLC[i] * (a * a * max(dot(N, L / dl), 0.0));
  }
  return acc;
}
void main() {
  vec3 ev = uEye - vPos;
  float d = length(ev);
  float f = exp(-d * d * uFogDen * uFogDen);  // niebla EXP2 como Babylon
  vec3 N = normalize(vN);
  vec3 hemi = vHemi;
  float ndl = vNdl;
#ifdef AV_DERIV
  if (uBump > 0.0) {  // mapa de relieve (Media/Alta): marco tangente por derivadas, como el bump de Babylon (nivel 0,7)
    vec3 dp1 = dFdx(vPos), dp2 = dFdy(vPos);
    vec2 du1 = dFdx(vUV), du2 = dFdy(vUV);
    vec3 p2 = cross(dp2, N), p1 = cross(N, dp1);
    vec3 T = p2 * du1.x + p1 * du2.x, Bt = p2 * du1.y + p1 * du2.y;
    float inv = inversesqrt(max(max(dot(T, T), dot(Bt, Bt)), 1e-12));
    vec3 m = texture(uNrm, vUV).xyz * 2.0 - 1.0;
    m.xy *= uBump;
    N = normalize(mat3(T * inv, Bt * inv, N) * m);
    hemi = mix(uHemiG, uHemiS, N.y * 0.5 + 0.5);
    ndl = max(dot(N, -uSunDir), 0.0);
  }
#endif
  float sh = vNdl > 0.0 ? min(shadowAt(vSh), dynShadowAt(vSh)) : 1.0;
  vec3 lit = hemi + uSunCol * (ndl * sh) + pointLights(vPos, N);
  vec3 c = (uBase * lit + uEmit) * texture(uTex, vUV).rgb;
  // brillo especular del sol (Blinn-Phong, potencia 48 como StandardMaterial de la web); no lleva la textura
  if (uSpec > 0.0 && ndl > 0.0) c += uSunCol * (uSpec * sh * pow(max(dot(N, normalize(ev / d - uSunDir)), 0.0), 48.0));
  oCol = vec4(mix(uFogCol, c, f), uAlpha);
}
)";

static const char* kShadowVS = SHADER_HEAD R"(
layout(location=0) in vec3 aPos;
uniform mat4 uSdVP;
void main() { gl_Position = uSdVP * vec4(aPos, 1.0); }
)";
static const char* kShadowFS = SHADER_HEAD R"(
AV_FRAG_OUT
void main() { oCol = vec4(1.0); }
)";

static const char* kModShadowVS = SHADER_HEAD R"(
layout(location=0) in vec3 aPos;
layout(location=2) in vec4 aJS;
uniform mat4 uSdVP;
uniform mat4 uBones[16];
void main() { gl_Position = uSdVP * (uBones[int(aJS.x + 0.5)] * vec4(aPos, 1.0)); }
)";

static const char* kSkyVS = SHADER_HEAD R"(
layout(location=0) in vec2 aCorner;
out vec2 vP;
void main() {
  vP = aCorner * 2.0 - 1.0;
  gl_Position = vec4(vP, 1.0, 1.0);  // profundidad 1: solo donde no hay geometría
}
)";
static const char* kSkyFS = SHADER_HEAD R"(
in vec2 vP;
uniform sampler2D uTex;
uniform vec3 uR, uU, uF, uTint;
uniform float uRot;
AV_FRAG_OUT
void main() {
  vec3 d = normalize(uF + uR * vP.x + uU * vP.y);
  float t = acos(clamp(d.y, -1.0, 1.0)) * 0.31830989;
  float u = (atan(d.z, d.x) - uRot) * 0.15915494;  // equirrectangular como la esfera de Babylon (z de Babylon = -z nativa)
  oCol = vec4(texture(uTex, vec2(u, 1.0 - t)).rgb * uTint, 0.0);  // alfa 0 = cielo: el resplandor lo ignora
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
out vec3 vN;
out vec3 vEU;
uniform vec3 uSunDir;
void main() {
  vEU = vec3(0.0);
  vec3 n = normalize(aNrm.xyz);
  vN = n;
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
in vec3 vN;
in vec3 vEU;
uniform sampler2D uEmb;
uniform vec3 uEye, uFogCol, uSunCol, uSunDir;
uniform float uFogDen, uSpec;
AV_FRAG_OUT
uniform vec4 uLP[4];
uniform vec3 uLC[4];
// luces de punto del mapa (kit nativo): 4 huecos fijos (los vacíos con color 0), caída cuadrática y Lambert
vec3 pointLights(vec3 P, vec3 N) {
  vec3 acc = vec3(0.0);
  for (int i = 0; i < 4; i++) {
    vec3 L = uLP[i].xyz - P;
    float dl = max(length(L), 0.001);
    float a = clamp(1.0 - dl / uLP[i].w, 0.0, 1.0);
    acc += uLC[i] * (a * a * max(dot(N, L / dl), 0.0));
  }
  return acc;
}
void main() {
  vec3 ev = uEye - vPos;
  float d = length(ev);
  float f = exp(-d * d * uFogDen * uFogDen);
  float sh = (vNdl > 0.0 && vEm < 0.5) ? min(shadowAt(vSh), dynShadowAt(vSh)) : 1.0;
  vec3 lit = mix(vHemi + uSunCol * (vNdl * sh) + pointLights(vPos, normalize(vN)), vec3(1.0), vEm);
  vec3 c = vCol * lit;
  if (uSpec > 0.0 && vNdl > 0.0 && vEm < 0.5) c += uSunCol * (uSpec * sh * pow(max(dot(normalize(vN), normalize(ev / max(d, 1e-4) - uSunDir)), 0.0), 48.0));
  if (vEU.z > 0.5) c = mix(vec3(0.02, 0.035, 0.047), vCol, texture(uEmb, vEU.xy).a);
  oCol = vec4(mix(uFogCol, c, f), 1.0);
}
)";

// Modelos (soldados y armas): luz por píxel con la normal interpolada (las placas redondeadas del soldado se ven suaves),
// especular por acabado en la armadura (uLook.x/y: Mate/Satinado/Metálico como FIN de soldier.js), y en soldados (uLook.z = 1)
// un borde de luz del cielo (Fresnel) y oclusión suave hacia los pies para que no parezcan de plástico plano.
static const char* kModFS = SHADER_HEAD SHADOW_FN R"(
in vec3 vHemi;
in float vNdl;
in vec3 vPos;
in vec3 vCol;
in vec3 vSh;
in float vEm;
in vec3 vN;
in vec3 vEU;
in float vArm;
in float vAO;
uniform sampler2D uEmb;
uniform vec3 uEye, uFogCol, uSunCol, uSunDir, uHemiS, uHemiG;
uniform float uFogDen, uSpec;
uniform vec4 uLook;
AV_FRAG_OUT
void main() {
  vec3 ev = uEye - vPos;
  float d = length(ev);
  vec3 V = ev / max(d, 1e-4);
  float f = exp(-d * d * uFogDen * uFogDen);
  vec3 n = normalize(vN);
  if (dot(n, V) < -0.2) n = -n;  // caras vistas por detrás (piezas finas): que no salgan negras
  float ndl = max(dot(n, -uSunDir), 0.0);
  vec3 hemi = mix(uHemiG, uHemiS, n.y * 0.5 + 0.5) * vAO;
  float sh = (ndl > 0.0 && vEm < 0.5) ? min(shadowAt(vSh), dynShadowAt(vSh)) : 1.0;
  vec3 lit = mix(hemi + uSunCol * (ndl * sh), vec3(1.0), vEm);
  vec3 c = vCol * lit;
  float sp = mix(uSpec, uLook.x, vArm), pw = mix(48.0, uLook.y, vArm);
  if (sp > 0.0 && ndl > 0.0 && vEm < 0.5) c += uSunCol * (sp * mix(1.0, 0.7, vArm) * sh * pow(max(dot(n, normalize(V - uSunDir)), 0.0), pw));
  if (uLook.z > 0.5 && vEm < 0.5) {
    float fr = 1.0 - max(dot(n, V), 0.0);
    c += uHemiS * (fr * fr * fr * (0.14 + 0.14 * vArm * uLook.x)) * vAO;          // borde de luz del cielo
    c += uHemiS * (vArm * uLook.x * 0.07 * max(n.y, 0.0));                          // reflejo del cielo en la armadura brillante
  }
  if (vEU.z > 0.5) c = mix(vec3(0.02, 0.035, 0.047), vCol, texture(uEmb, vEU.xy).a);
  oCol = vec4(mix(uFogCol, c, f), 1.0);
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
uniform vec4 uEmbRect;  // u0, v0, du, dv de la celda del emblema en el atlas (du = 0: sin emblema)
uniform vec4 uLook;
out float vArm;
out float vAO;
out vec3 vHemi;
out float vNdl;
out vec3 vPos;
out vec3 vCol;
out vec3 vSh;
out float vEm;
out vec3 vN;
out vec3 vEU;
void main() {
  mat4 B = uBones[int(aJS.x + 0.5)];
  float isE = step(5.5, aJS.y) * step(aJS.y, 6.5) * step(0.0001, uEmbRect.z);
  vEU = vec3(uEmbRect.x + aJS.z / 255.0 * uEmbRect.z, uEmbRect.y + (1.0 - aJS.w / 255.0) * uEmbRect.w, isE);
  vec4 pal = uPal[int(aJS.y + 0.5)];
  vec3 wp = (B * vec4(aPos, 1.0)).xyz;
  vec3 n = normalize(mat3(B[0].xyz, B[1].xyz, B[2].xyz) * aNrm.xyz);
  wp += n * (0.008 * isE);  // la calcomanía del emblema queda 8 mm por delante de la placa del pecho (coplanares: z-fighting)
  vN = n;
  vHemi = mix(uHemiG, uHemiS, n.y * 0.5 + 0.5);
  vNdl = max(dot(n, -uSunDir), 0.0);
  vEm = pal.a;
  vArm = uLook.z > 0.5 ? step(aJS.y, 1.5) : 0.0;  // ranuras 0/1: armadura (color primario y secundario)
  vAO = uLook.z > 0.5 ? mix(0.6, 1.0, smoothstep(0.05, 1.0, aPos.y)) : 1.0;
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
AV_FRAG_OUT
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
AV_FRAG_OUT
void main() {
  if (vUV.x < 0.0) { oCol = vCol; return; }
  if (vUV.y >= 4.0) {  // texto: campo de distancia (borde en 0,5); el suavizado sale de la derivada, así sirve a cualquier tamaño
    vec2 uv = vec2(vUV.x, vUV.y - 4.0);
    float d = texture(uFont, uv).r;
#ifdef AV_DERIV
    float w = clamp(fwidth(d) * 0.65, 0.015, 0.3);
#else
    float w = 0.08;  // sin derivadas (GLES2 sin OES_standard_derivatives): borde fijo
#endif
    float a = smoothstep(0.5 - w, 0.5 + w, d);
#ifdef AV_DERIV
    if (w > 0.11) {  // texto pequeño (una letra ocupa pocos píxeles): 4 muestras desplazadas medio píxel y promedio, sin bordes dentados
      vec2 dx = dFdx(uv) * 0.25, dy = dFdy(uv) * 0.25;
      float w2 = w * 0.6;
      a = 0.25 * (smoothstep(0.5 - w2, 0.5 + w2, texture(uFont, uv - dx - dy).r) + smoothstep(0.5 - w2, 0.5 + w2, texture(uFont, uv + dx - dy).r) +
                  smoothstep(0.5 - w2, 0.5 + w2, texture(uFont, uv - dx + dy).r) + smoothstep(0.5 - w2, 0.5 + w2, texture(uFont, uv + dx + dy).r));
    }
#endif
    oCol = vec4(vCol.rgb, vCol.a * a);
    return;
  }
  oCol = vCol * texture(uTex, vUV);
}
)";

static const char* kBlitVS = SHADER_HEAD R"(
layout(location=0) in vec2 aCorner;  // triángulo que cubre la pantalla: (0,0) (2,0) (0,2)
out vec2 vUV;
void main() {
  vUV = aCorner;
  gl_Position = vec4(aCorner * 2.0 - 1.0, 0.0, 1.0);
}
)";

static const char* kBlitFS = SHADER_HEAD R"(
in vec2 vUV;
uniform sampler2D uTex;
AV_FRAG_OUT
void main() { oCol = texture(uTex, vUV); }
)";

// Resplandor (Alta): paso de brillo (emisivos neón saturados) a 1/4 de resolución y desenfoque separable de 9 toques con filtrado lineal.
static const char* kBloomFS = SHADER_HEAD R"(
in vec2 vUV;
uniform sampler2D uTex;
uniform vec2 uDir;      // desplazamiento de un texel (desenfoque) en UV
uniform float uMode;    // 0 = paso de brillo, 1 = desenfoque
AV_FRAG_OUT
void main() {
  if (uMode < 0.5) {
    vec4 t4 = texture(uTex, vUV);
    vec3 c = t4.rgb * smoothstep(0.4, 0.9, t4.a);
    float mx = max(c.r, max(c.g, c.b)), mn = min(c.r, min(c.g, c.b));
    float sat = (mx - mn) / max(mx, 1e-3);
    float k = smoothstep(0.72, 0.98, mx) * smoothstep(0.55, 0.85, sat) * (c.b >= c.r ? 1.0 : 0.3);  // neón cian/azul a tope; cálidos (franjas, lava) muy poco  // solo lo muy brillante y de color (neón), no el cielo ni la niebla
    oCol = vec4(c * k, 1.0);
    return;
  }
  vec3 s = texture(uTex, vUV).rgb * 0.2270;
  s += (texture(uTex, vUV + uDir * 1.3846).rgb + texture(uTex, vUV - uDir * 1.3846).rgb) * 0.3162;
  s += (texture(uTex, vUV + uDir * 3.2308).rgb + texture(uTex, vUV - uDir * 3.2308).rgb) * 0.0703;
  oCol = vec4(s, 1.0);
}
)";

static unsigned compile(unsigned type, const char* body, bool fast, const char* fragBody = nullptr) {
  const bool frag = type == GL_FRAGMENT_SHADER;
  const std::string head = shaderPrelude(frag, fast), text = shaderTranslate(body, frag, fragBody, shaderFragMediump(fast));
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
static GLint texRGBA() { return gpu().es == 2 ? GL_RGBA : GL_RGBA8; }
static GLenum depthRbFmt() { return gpu().es == 2 && !gpu().depth24 ? GL_DEPTH_COMPONENT16 : GL_DEPTH_COMPONENT24; }
static bool isPot(int v) { return v > 0 && (v & (v - 1)) == 0; }

bool Renderer::init() {
  if (gpu().es == 2) quality_ = Quality::Baja;
  maxAniso_ = 1;
  progScene_ = program(kSceneVS, kSceneFS);
  progHud_ = program(kHudVS, kHudFS);
  progBlit_ = program(kBlitVS, kBlitFS);
  progBloom_ = program(kBlitVS, kBloomFS, true);
  progModShadow_ = program(kModShadowVS, kShadowFS);
  progObj_ = program(kObjVS, kObjFS);
  progFx_ = program(kFxVS, kFxFS, true);
  progSky_ = program(kSkyVS, kSkyFS);
  progShadow_ = program(kShadowVS, kShadowFS);
  progMod_ = program(kModVS, kModFS);
  if (!progMod_) return false;
  if (!progBloom_ || !progModShadow_ || !progScene_ || !progHud_ || !progBlit_ || !progObj_ || !progFx_ || !progSky_ || !progShadow_) return false;
  auto U = [](unsigned p, const char* n) { return glGetUniformLocation(p, n); };
  uVP_ = U(progScene_, "uVP"); uEye_ = U(progScene_, "uEye"); uHemiS_ = U(progScene_, "uHemiS"); uHemiG_ = U(progScene_, "uHemiG");
  uSunDir_ = U(progScene_, "uSunDir"); uSunCol_ = U(progScene_, "uSunCol"); uFogCol_ = U(progScene_, "uFogCol"); uFogDen_ = U(progScene_, "uFogDen");
  uBase_ = U(progScene_, "uBase"); uBump_ = U(progScene_, "uBump"); uNrm_ = U(progScene_, "uNrm"); uEmit_ = U(progScene_, "uEmit"); uAlpha_ = U(progScene_, "uAlpha");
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

  uBloomTex_ = U(progBloom_, "uTex"); uBloomDir_ = U(progBloom_, "uDir"); uBloomMode_ = U(progBloom_, "uMode");
  lpLoc_[0] = U(progScene_, "uLP"); lcLoc_[0] = U(progScene_, "uLC"); lpLoc_[1] = U(progObj_, "uLP"); lcLoc_[1] = U(progObj_, "uLC"); lpLoc_[2] = U(progMod_, "uLP"); lcLoc_[2] = U(progMod_, "uLC");
  umLook_ = U(progMod_, "uLook");
  umSpec_ = U(progMod_, "uSpec"); uSpec_ = U(progScene_, "uSpec"); uoSpec_ = U(progObj_, "uSpec");
  uoDyTex_ = U(progObj_, "uDyTex"); uoDynOn_ = U(progObj_, "uDynOn"); uDyTex_ = U(progScene_, "uDyTex"); uDynOn_ = U(progScene_, "uDynOn");
  umEmbRect_ = U(progMod_, "uEmbRect"); umEmbTex_ = U(progMod_, "uEmb");
  umDyTex_ = U(progMod_, "uDyTex"); umDynOn_ = U(progMod_, "uDynOn");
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
  msaa_ = 0; needTex_ = false;
}

static void texFilter(unsigned t, int filter) {
  glBindTexture(GL_TEXTURE_2D, t);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

/// Objetivos de render: escena (multimuestra en Media/Alta), textura de resolución (escala < 1 o resplandor) y dos texturas de 1/4 para el resplandor.
void Renderer::createTargets() {
  destroyTargets();
  const float sc = renderScaleOf(quality_);
  rw_ = std::max(1, (int)(w_ * sc)); rh_ = std::max(1, (int)(h_ * sc));
  if (sc >= 0.999f) { rw_ = w_; rh_ = h_; }
  needTex_ = sc < 0.999f || bloomOf(quality_);
  int samples = gpu().msaa ? msaaOf(quality_) : 0;
  if (samples > 0) {
    GLint maxS = 0;
    glGetIntegerv(GL_MAX_SAMPLES, &maxS);
    samples = std::min(samples, (int)maxS);
    if (samples < 2) samples = 0;
  }
  if (!samples && !needTex_) return;  // Baja a escala completa nunca ocurre; sin objetivos: directo a pantalla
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
  if (samples) {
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
  if (samples && needTex_) {  // destino de la resolución del multimuestra
    glGenFramebuffers(1, &resFbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, resFbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorTex_, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { glBindFramebuffer(GL_FRAMEBUFFER, 0); fail(); return; }
  }
  if (bloomOf(quality_)) {
    const int div = quality_ == Quality::Alta ? 4 : 8;  // Media: mitad de resolución que Alta (más barato)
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
  applyAniso();
}

void Renderer::setQuality(Quality q) {
  if (gpu().es == 2) q = Quality::Baja;  // GLES2: sin sombras, MSAA, resplandor ni relieve; solo la escala de Baja
  const bool shadowChange = shadowSizeOf(q) != shadowSizeOf(quality_);
  const bool texChange = texSizeOf(q) != texSizeOf(quality_) || bumpOf(q) != bumpOf(quality_);
  quality_ = q;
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
  glTexImage2D(GL_TEXTURE_2D, 0, texRGBA(), w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
  stbi_image_free(px);
  // GLES2 sin OES_texture_npot: una textura NPOT con repetición o mipmaps queda «incompleta» (negra). Se usa sujeción y sin mipmaps.
  const bool npotLimit = !gpu().npot && (!isPot(w) || !isPot(h));
  if (repeat && !npotLimit) glGenerateMipmap(GL_TEXTURE_2D);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, repeat && !npotLimit ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, npotLimit ? GL_CLAMP_TO_EDGE : GL_REPEAT);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, repeat && !npotLimit ? GL_REPEAT : GL_CLAMP_TO_EDGE);
  return t;
}

/// Intensidad del relieve de cada textura procedural (Textures.js: `bump`).
static float bumpStrengthOf(const std::string& name) {
  if (name == "floor" || name == "crate") return 2.5f;
  if (name == "wall" || name == "metal") return 3.0f;
  if (name == "trim") return 1.5f;
  if (name == "armor") return 2.0f;
  if (name == "suit") return 4.0f;
  return 2.0f;
}

/// Textura del mapa según la calidad: Baja 256 px sin relieve; Media/Alta 512 px (la del PNG) con mapa de normales generado al cargar
/// con el mismo algoritmo que Textures.js (luminancia envolvente, diferencias centrales), de modo que no cuesta nada en el APK.
unsigned Renderer::loadMapTexture(const std::string& name, unsigned& normalTex) {
  normalTex = 0;
  std::vector<uint8_t> file;
  const std::string rel = "textures/" + name + ".png";
  if (!assetRead(rel, file)) { LOGE("Falta la textura %s", rel.c_str()); return 0; }
  int w = 0, h = 0, n = 0;
  uint8_t* raw = stbi_load_from_memory(file.data(), (int)file.size(), &w, &h, &n, 4);
  if (!raw) { LOGE("Textura no válida: %s", rel.c_str()); return 0; }
  std::vector<uint8_t> px(raw, raw + (size_t)w * h * 4);
  stbi_image_free(raw);
  const bool bump = bumpOf(quality_);
  const int maxSide = texSizeOf(quality_);
  while (w > maxSide && h > maxSide && w % 2 == 0 && h % 2 == 0) {  // reducción 2x2 (promedio)
    std::vector<uint8_t> r((size_t)(w / 2) * (h / 2) * 4);
    for (int y = 0; y < h / 2; ++y) for (int x = 0; x < w / 2; ++x) for (int c = 0; c < 4; ++c) {
      const int i0 = ((2 * y) * w + 2 * x) * 4 + c;
      r[((size_t)y * (w / 2) + x) * 4 + c] = (uint8_t)((px[i0] + px[i0 + 4] + px[i0 + w * 4] + px[i0 + w * 4 + 4] + 2) / 4);
    }
    px.swap(r); w /= 2; h /= 2;
  }
  auto upload = [&](const uint8_t* data) {
    unsigned t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, texRGBA(), w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    return t;
  };
  const unsigned color = upload(px.data());
  if (bump) {
    const float k = bumpStrengthOf(name);
    std::vector<float> lum((size_t)w * h);
    for (size_t i = 0; i < lum.size(); ++i) lum[i] = (px[i * 4] + px[i * 4 + 1] + px[i * 4 + 2]) / 765.0f;
    auto L = [&](int x, int y) { return lum[(size_t)((y + h) % h) * w + (size_t)((x + w) % w)]; };
    std::vector<uint8_t> nm((size_t)w * h * 4);
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
      const float dx = (L(x + 1, y) - L(x - 1, y)) * k, dy = (L(x, y + 1) - L(x, y - 1)) * k, l = std::sqrt(dx * dx + dy * dy + 1.0f);
      uint8_t* o = &nm[((size_t)y * w + x) * 4];
      o[0] = (uint8_t)((-dx / l * 0.5f + 0.5f) * 255.0f); o[1] = (uint8_t)((dy / l * 0.5f + 0.5f) * 255.0f); o[2] = (uint8_t)((1.0f / l * 0.5f + 0.5f) * 255.0f); o[3] = 255;
    }
    normalTex = upload(nm.data());
  }
  return color;
}

void Renderer::uploadMap(const GltfScene& scene, const MapData& map) {
  for (auto& b : batches_) { glDeleteBuffers(1, &b.vbo); glDeleteBuffers(1, &b.ibo); vaoFree(b.vao); }
  batches_.clear();
  for (unsigned t : texIds_) glDeleteTextures(1, &t);
  for (unsigned t : nrmIds_) if (t) glDeleteTextures(1, &t);
  texIds_.clear(); nrmIds_.clear(); texNames_.clear();
  if (skyTex_) { glDeleteTextures(1, &skyTex_); skyTex_ = 0; }
  look_.env = map.env;
  mlights_ = map.lights;
  // --- materiales: tabla del JSON (valores del juego web) o, si falta, los del .glb ---
  rmats_.clear();
  std::map<std::string, int> texIndex;
  for (const GltfMaterial& gm : scene.materials) {
    RMat r;
    auto it = map.mats.find(gm.name);
    if (it != map.mats.end()) {
      const MapMat& m = it->second;
      r.base = m.base; r.emit = m.emit; r.alpha = m.alpha; r.unlit = m.unlit; r.spec = m.unlit ? 0.0f : m.spec; r.u = m.uScale; r.v = m.vScale;
      for (int k = 0; k < 3; ++k) r.pulse[k] = m.pulse[k];
      if (!m.tex.empty()) {
        auto ti = texIndex.find(m.tex);
        if (ti == texIndex.end()) {
          unsigned nt = 0, t = loadMapTexture(m.tex, nt);
          if (t) { texIds_.push_back(t); nrmIds_.push_back(nt); texNames_.push_back(m.tex); ti = texIndex.emplace(m.tex, (int)texIds_.size() - 1).first; }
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
  // Sin índices de 32 bits (GLES2 sin OES_element_index_uint) cada lote se parte en trozos de 65 535 vértices como máximo.
  const size_t maxVerts = gpu().uint32Idx ? SIZE_MAX : 65535;
  std::vector<const GltfPrim*> group;
  for (int m = 0; m < (int)rmats_.size(); ++m) {
    size_t pi = 0;
    std::vector<const GltfPrim*> prims;
    for (auto& p : scene.prims) if (p.material == m && !p.hidden && !p.idx.empty()) prims.push_back(&p);  // hid_: solo colisión
    while (pi < prims.size()) {
      group.clear();
      size_t nv = 0, ni = 0;
      while (pi < prims.size()) {
        const size_t n = prims[pi]->pos.size() / 3;
        if (!group.empty() && nv + n > maxVerts) break;
        if (n > maxVerts) { diagLog("aviso: pieza del mapa de %zu vértices sin índices de 32 bits: se omite", n); ++pi; continue; }
        group.push_back(prims[pi++]); nv += n; ni += group.back()->idx.size();
      }
      if (!ni) continue;
      const bool idx32 = nv > 65535;
      std::vector<uint8_t> vb(nv * 24);
      std::vector<uint8_t> ib(ni * (idx32 ? 4 : 2));
      size_t vo = 0, io = 0, base = 0;
      for (const GltfPrim* pp : group) {
        const GltfPrim& p = *pp;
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
          if (idx32) std::memcpy(&ib[io * 4], &id, 4); else { uint16_t s16 = (uint16_t)id; std::memcpy(&ib[io * 2], &s16, 2); }
          ++io;
        }
        vo += n; base += n;
      }
      Batch b;
      b.material = m; b.count = (int)ni; b.idx32 = idx32;
      b.vao = vaoNew(); glGenBuffers(1, &b.vbo); glGenBuffers(1, &b.ibo);
      vaoBind(b.vao);
      glBindBuffer(GL_ARRAY_BUFFER, b.vbo);
      glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)vb.size(), vb.data(), GL_STATIC_DRAW);
      vaoElements(b.ibo);
      glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)ib.size(), ib.data(), GL_STATIC_DRAW);
      vaoAttrib(0, 3, GL_FLOAT, false, 24, 0);
      vaoAttrib(1, 4, GL_BYTE, true, 24, 12);
      vaoAttrib(2, 2, GL_FLOAT, false, 24, 16);
      batches_.push_back(b);
    }
  }
  vaoBind(0);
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
  glUniformMatrix4fv(uSdbVP_, 1, GL_FALSE, shadowVP_.m);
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
    glUniform1f(uSpec_, m.spec);
    if (m.tex != lastTex) {
      const unsigned nrm = m.tex >= 0 && !m.blend ? nrmIds_[(size_t)m.tex] : 0;
      glActiveTexture(GL_TEXTURE3);
      glBindTexture(GL_TEXTURE_2D, nrm ? nrm : whiteTex_);
      glActiveTexture(GL_TEXTURE0);
      glUniform1f(uBump_, nrm ? 0.7f : 0.0f);
      glBindTexture(GL_TEXTURE_2D, m.tex >= 0 ? texIds_[(size_t)m.tex] : whiteTex_);
      glUniform2f(uUVs_, m.tex >= 0 ? m.u : 1.0f, m.tex >= 0 ? m.v : 1.0f);
      lastTex = m.tex;
    } else glUniform2f(uUVs_, m.tex >= 0 ? m.u : 1.0f, m.tex >= 0 ? m.v : 1.0f);
    if (m.doubleSided) glDisable(GL_CULL_FACE); else glEnable(GL_CULL_FACE);
    vaoBind(b.vao);
    glDrawElements(GL_TRIANGLES, b.count, b.idx32 ? GL_UNSIGNED_INT : GL_UNSIGNED_SHORT, nullptr);
  }
}

/// Elige las luces de punto más cercanas al ojo (4 en Media/Alta, 2 en Baja) con un fundido por distancia para que
/// no aparezcan de golpe al cambiar de hueco. lightScale_ (día/noche, lo pone el juego) multiplica la intensidad.
void Renderer::selectLights(const Vec3& eye) {
  for (int i = 0; i < 4; ++i) { lp_[i * 4] = 0; lp_[i * 4 + 1] = -1000; lp_[i * 4 + 2] = 0; lp_[i * 4 + 3] = 1; lc_[i * 3] = lc_[i * 3 + 1] = lc_[i * 3 + 2] = 0; }
  if (mlights_.empty() || lightScale_ <= 0.001f) return;
  const int slots = quality_ == Quality::Baja ? 2 : 4;
  int best[4] = {-1, -1, -1, -1};
  float bd[4] = {1e9f, 1e9f, 1e9f, 1e9f};
  for (int i = 0; i < (int)mlights_.size(); ++i) {
    const float d = length(mlights_[(size_t)i].p - eye) - mlights_[(size_t)i].r;
    for (int k = 0; k < slots; ++k) if (d < bd[k]) {
      for (int m = slots - 1; m > k; --m) { bd[m] = bd[m - 1]; best[m] = best[m - 1]; }
      bd[k] = d; best[k] = i; break;
    }
  }
  for (int k = 0; k < slots; ++k) {
    if (best[k] < 0) continue;
    const MapLight& L = mlights_[(size_t)best[k]];
    const float fade = clampf((40.0f - bd[k]) / 15.0f, 0.0f, 1.0f) * lightScale_ * L.i;
    lp_[k * 4] = L.p.x; lp_[k * 4 + 1] = L.p.y; lp_[k * 4 + 2] = L.p.z; lp_[k * 4 + 3] = std::max(0.5f, L.r);
    lc_[k * 3] = L.c.x * fade; lc_[k * 3 + 1] = L.c.y * fade; lc_[k * 3 + 2] = L.c.z * fade;
  }
}

void Renderer::applyLights(int prog) {
  if (lpLoc_[prog] >= 0) glUniform4fv(lpLoc_[prog], 4, lp_);
  if (lcLoc_[prog] >= 0) glUniform3fv(lcLoc_[prog], 4, lc_);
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
  vaoBind(blitVao_);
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
  renderDynShadows();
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
  glUniform1i(uNrm_, 3);
  glUniform1i(uShTex_, 1);
  glUniform1i(uDyTex_, 2);
  glUniform1f(uDynOn_, dynFbo_ ? 1.0f : 0.0f);
  selectLights(cam.eye);
  applyLights(0);
  glActiveTexture(GL_TEXTURE2);
  glBindTexture(GL_TEXTURE_2D, dynFbo_ ? dynTex_ : (shadowSize_ ? shadowTex_ : whiteTex_));
  glActiveTexture(GL_TEXTURE0);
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
  const MapEnv& env_ = look_.env;
  glUseProgram(progObj_);
  applyLights(1);
  glUniformMatrix4fv(uoVP_, 1, GL_FALSE, vp.m);
  glUniformMatrix4fv(uoShVP_, 1, GL_FALSE, shadowVP_.m);
  glUniform1i(uoShTex_, 1);
  glUniform1i(uoDyTex_, 2);
  glUniform1f(uoDynOn_, shadows && dynFbo_ ? 1.0f : 0.0f);
  glUniform1f(uoSpec_, 0.0f);
  glActiveTexture(GL_TEXTURE2);
  glBindTexture(GL_TEXTURE_2D, dynFbo_ ? dynTex_ : (shadowSize_ ? shadowTex_ : whiteTex_));
  glActiveTexture(GL_TEXTURE0);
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
  const MapEnv& env = look_.env;
  glEnable(GL_DEPTH_TEST); glDepthMask(GL_TRUE); glDisable(GL_BLEND); glEnable(GL_CULL_FACE);
  glUseProgram(progMod_);
  applyLights(2);
  glUniformMatrix4fv(umVP_, 1, GL_FALSE, curVP_.m);
  glUniformMatrix4fv(umShVP_, 1, GL_FALSE, shadowVP_.m);
  glUniform1i(umShTex_, 1);
  glUniform1i(umDyTex_, 2);
  glUniform1i(umEmbTex_, 3);
  glUniform4f(umEmbRect_, embRect_[0], embRect_[1], embRect_[2], embRect_[3]);
  glActiveTexture(GL_TEXTURE3);
  glBindTexture(GL_TEXTURE_2D, embTex_ ? embTex_ : whiteTex_);
  glActiveTexture(GL_TEXTURE0);
  glUniform1f(umDynOn_, curShadows_ && dynFbo_ ? 1.0f : 0.0f);  // los soldados reciben la sombra del mapa y la de los demás (y la propia)
  glUniform1f(umSpec_, modelSpec_);
  glUniform4f(umLook_, modelLook_[0], modelLook_[1], modelLook_[2], 0.0f);
  glActiveTexture(GL_TEXTURE2);
  glBindTexture(GL_TEXTURE_2D, dynFbo_ ? dynTex_ : (shadowSize_ ? shadowTex_ : whiteTex_));
  glActiveTexture(GL_TEXTURE0);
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
  vaoBind(m.vao);
  glDrawElements(GL_TRIANGLES, m.count, m.idx16 ? GL_UNSIGNED_SHORT : GL_UNSIGNED_INT, nullptr);
  vaoBind(0);
  if (dynFbo_ && curShadows_ && casters_.size() < 24 && tintAmt < 1.0f) {  // proyecta sombra al fotograma siguiente
    casters_.emplace_back();
    DynCaster& c = casters_.back();
    c.id = id; c.n = nBones < 16 ? nBones : 16;
    for (int i = 0; i < c.n; ++i) c.bones[i] = bones[i];
  }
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
  glUniform1f(uBloomMode_, 0.0f); glUniform2f(uBloomDir_, 0, 0);
  glDrawArrays(GL_TRIANGLES, 0, 3);
  glUniform1f(uBloomMode_, 1.0f);
  for (int it = 0, nIt = quality_ == Quality::Alta ? 2 : 1; it < nIt; ++it) {
    glBindFramebuffer(GL_FRAMEBUFFER, bloomFbo_[1]);
    glBindTexture(GL_TEXTURE_2D, bloomTex_[0]);
    glUniform2f(uBloomDir_, 1.0f / (float)bw_, 0);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindFramebuffer(GL_FRAMEBUFFER, bloomFbo_[0]);
    glBindTexture(GL_TEXTURE_2D, bloomTex_[1]);
    glUniform2f(uBloomDir_, 0, 1.0f / (float)bh_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
  }
}

void Renderer::endFrame() {
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_CULL_FACE);
  glDisable(GL_BLEND);
  if (fbo_) {
    if (msaa_) {  // resuelve el multimuestra: a la textura (escala < 1 o resplandor) o directo a pantalla
      glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo_);
      glBindFramebuffer(GL_DRAW_FRAMEBUFFER, needTex_ ? resFbo_ : 0);
      glBlitFramebuffer(0, 0, rw_, rh_, 0, 0, rw_, rh_, GL_COLOR_BUFFER_BIT, GL_NEAREST);
      glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    }
    if (needTex_ && bloomFbo_[0]) bloomPass();
  }
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glViewport(0, 0, w_, h_);
  if (fbo_ && needTex_) {  // copia la textura a pantalla (filtrado lineal) y suma el resplandor
    glUseProgram(progBlit_);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, colorTex_);
    glUniform1i(uBlitTex_, 0);
    vaoBind(blitVao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    if (bloomFbo_[0]) {
      glEnable(GL_BLEND);
      glBlendFunc(GL_ONE, GL_ONE);
      glBindTexture(GL_TEXTURE_2D, bloomTex_[0]);
      glDrawArrays(GL_TRIANGLES, 0, 3);
      glDisable(GL_BLEND);
    }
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
