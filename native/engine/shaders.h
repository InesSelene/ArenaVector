// Shaders del renderizador (GLSL ES 3.00; gpu.cpp los traduce a ES 1.00 para GLES2). Luz en espacio lineal, tono ACES y salida en sRGB
// dentro del propio material: así el MSAA promedia colores ya comprimidos (bordes limpios) y no hace falta un búfer HDR.
// El alfa del búfer lleva cuánto resplandece cada píxel (lo lee el paso de brillo).
// AV_HQ (Media/Alta/Ultra): relieve, especular GGX y reflejos del cielo. AV_PCF (Alta/Ultra): sombras de 4/8 muestras.
#pragma once

namespace av {

#define GLSL_COMMON \
  "uniform vec3 uEye, uFogCol, uSunCol, uSunDir, uHemiS, uHemiG;\n" \
  "uniform vec4 uFog;\n"  /* x densidad, y exposición, z brillo del sol en la niebla */ \
  "vec3 toLin(vec3 c) { return c * c * (c * 0.3 + 0.7); }\n" \
  "vec4 finish(vec3 c, vec3 ev, float d) {\n" \
  "  float f = exp(-d * d * uFog.x * uFog.x);\n" \
  "  float s = max(dot(ev, uSunDir) / max(d, 0.001), 0.0); s *= s; s *= s;\n" \
  "  c = mix(uFogCol + uSunCol * (s * s * uFog.z), c * uFog.y, f);\n" \
  "  float m = max(c.r, max(c.g, c.b));\n" \
  "  c = (c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14);\n" \
  "  return vec4(pow(clamp(c, 0.0, 1.0), vec3(0.4545)), clamp((m - 1.1) * 0.22, 0.0, 1.0));\n" \
  "}\n"

// Reflejo del cielo (equirrectangular con mipmaps: más rugoso = nivel más borroso) y especular GGX (aproximaciones de Karis).
#define GLSL_SPEC \
  "#ifdef AV_HQ\n" \
  "uniform sampler2D uSky;\n" \
  "uniform vec4 uSkyK;\n"  /* tinte lineal, giro */ \
  "vec3 skyRef(vec3 r, float rough) {\n" \
  "  vec2 uv = vec2((atan(r.z, r.x) - uSkyK.w) * 0.15915494, 1.0 - acos(clamp(r.y, -1.0, 1.0)) * 0.31830989);\n" \
  "  return toLin(textureLod(uSky, uv, 1.0 + rough * 7.0).rgb) * uSkyK.rgb;\n" \
  "}\n" \
  "vec3 envF(vec3 f0, float rough, float nv) {\n" \
  "  vec4 r = rough * vec4(-1.0, -0.0275, -0.572, 0.022) + vec4(1.0, 0.0425, 1.04, -0.04);\n" \
  "  float a = min(r.x * r.x, exp2(-9.28 * nv)) * r.x + r.y;\n" \
  "  vec2 ab = vec2(-1.04, 1.04) * a + r.zw;\n" \
  "  return f0 * ab.x + ab.y;\n" \
  "}\n" \
  "float ggx(vec3 n, vec3 v, vec3 l, float rough) {\n" \
  "  vec3 h = normalize(v + l);\n" \
  "  float a = rough * rough, nh = max(dot(n, h), 0.0), lh = max(dot(l, h), 0.05), d = nh * nh * (a * a - 1.0) + 1.0001;\n" \
  "  return min(a * a / (d * d * max(0.1, lh * lh) * (rough * 4.0 + 2.0)), 24.0);\n" \
  "}\n" \
  "#endif\n"

// Sombras del sol: mapa estático (uShTex) y mapa de los soldados alrededor de la cámara (uDyTex, uDyXf = escala y desplazamiento).
// uShCfg.x: 0 = sin mapa estático, 1 = una muestra, 2 = suavizada; y = tamaño de texel.
#define GLSL_SHADOW \
  "#ifdef AV_SHADOW\n" \
  "uniform sampler2DShadow uShTex;\nuniform sampler2DShadow uDyTex;\nuniform vec2 uShCfg;\nuniform vec4 uDyXf;\nuniform vec2 uDyCfg;\n" \
  "float dynShadowAt(vec3 s) {\n" \
  "  vec2 q = s.xy * uDyXf.xy + uDyXf.zw;\n" \
  "  if (uDyCfg.x < 0.5 || q.x < 0.004 || q.x > 0.996 || q.y < 0.004 || q.y > 0.996 || s.z > 1.0) return 1.0;\n" \
  "  float z = s.z - 0.0010;\n" \
  "#ifdef AV_PCF\n" \
  "  vec2 o = vec2(0.9 * uDyCfg.y);\n" \
  "  return 0.25 * (texture(uDyTex, vec3(q + vec2(-o.x, -o.y * 0.4), z)) + texture(uDyTex, vec3(q + vec2(o.x * 0.4, -o.y), z)) +\n" \
  "                 texture(uDyTex, vec3(q + vec2(-o.x * 0.4, o.y), z)) + texture(uDyTex, vec3(q + vec2(o.x, o.y * 0.4), z)));\n" \
  "#else\n" \
  "  return texture(uDyTex, vec3(q, z));\n" \
  "#endif\n" \
  "}\n" \
  "float shadowAt(vec3 s) {\n" \
  "  if (uShCfg.x < 0.5 || s.x < 0.0 || s.x > 1.0 || s.y < 0.0 || s.y > 1.0 || s.z > 1.0) return 1.0;\n" \
  "  float z = s.z - 0.0010;\n" \
  "#ifdef AV_PCF\n" \
  "  vec2 o = vec2(uShCfg.x * uShCfg.y);\n" \
  "  float r = texture(uShTex, vec3(s.xy + o * vec2(-0.94, -0.40), z)) + texture(uShTex, vec3(s.xy + o * vec2(0.40, -0.94), z)) +\n" \
  "            texture(uShTex, vec3(s.xy + o * vec2(0.94, 0.40), z)) + texture(uShTex, vec3(s.xy + o * vec2(-0.40, 0.94), z));\n" \
  "#ifdef AV_ULTRA\n" \
  "  r += texture(uShTex, vec3(s.xy + o * vec2(-0.35, -0.15), z)) + texture(uShTex, vec3(s.xy + o * vec2(0.15, -0.35), z)) +\n" \
  "       texture(uShTex, vec3(s.xy + o * vec2(0.35, 0.15), z)) + texture(uShTex, vec3(s.xy + o * vec2(-0.15, 0.35), z));\n" \
  "  return r * 0.125;\n" \
  "#else\n" \
  "  return r * 0.25;\n" \
  "#endif\n" \
  "#else\n" \
  "  return texture(uShTex, vec3(s.xy, z));\n" \
  "#endif\n" \
  "}\n" \
  "#else\n" \
  "uniform vec2 uShCfg;\n" \
  "float dynShadowAt(vec3 s) { return 1.0; }\nfloat shadowAt(vec3 s) { return 1.0; }\n" \
  "#endif\n"

// ---- mapa ----
static const char* kSceneVS = R"(
layout(location=0) in vec3 aPos;
layout(location=1) in vec4 aNrm;
layout(location=2) in vec2 aUV;
layout(location=3) in vec2 aLM;
uniform mat4 uVP, uShVP;
out vec3 vPos;
out vec2 vUV;
out vec2 vLM;
out vec3 vSh;
out vec4 vN;
void main() {
  vec3 n = normalize(aNrm.xyz);
  vN = vec4(n, 1.0 + aNrm.w);
  vPos = aPos;
  vUV = aUV;
  vLM = aLM;
  vSh = (uShVP * vec4(aPos + n * 0.06, 1.0)).xyz * 0.5 + 0.5;
  gl_Position = uVP * vec4(aPos, 1.0);
}
)";

static const char* kSceneFS = GLSL_COMMON GLSL_SPEC GLSL_SHADOW R"(
in vec3 vPos;
in vec2 vUV;
in vec2 vLM;
in vec3 vSh;
in vec4 vN;
uniform sampler2D uTex;
uniform sampler2D uNrm;
uniform sampler2D uLA;
uniform sampler2D uLB;
uniform vec3 uBase, uEmit;
uniform vec4 uMat;   // rugosidad, metal, relieve, alfa
uniform vec2 uLK;    // rango de la luz de lámparas, ¿sol horneado? (1) o mapa de sombras (0)
AV_FRAG_OUT
void main() {
  vec3 ev = uEye - vPos;
  float d = length(ev);
  vec3 V = ev / max(d, 0.001);
  vec3 N = normalize(vN.xyz);
  vec3 tex = toLin(texture(uTex, vUV).rgb);
  vec3 alb = uBase * tex * vN.w;
  vec3 la = texture(uLA, vLM).rgb;
  vec3 lb = texture(uLB, vLM).rgb;
  vec3 L = -uSunDir;
  float gn = dot(N, L);
  float sh = gn > 0.0 ? min(mix(shadowAt(vSh), la.b, uLK.y), dynShadowAt(vSh)) : 0.0;
#ifdef AV_HQ
  vec3 q = texture(uNrm, vUV).xyz;
  vec3 dp1 = dFdx(vPos), dp2 = dFdy(vPos);
  vec2 du1 = dFdx(vUV), du2 = dFdy(vUV);
  vec3 p2 = cross(dp2, N), p1 = cross(N, dp1);
  vec3 T = p2 * du1.x + p1 * du2.x, B = p2 * du1.y + p1 * du2.y;
  float inv = inversesqrt(max(max(dot(T, T), dot(B, B)), 1e-14));
  vec2 m = (q.xy * 2.0 - 1.0) * uMat.z;
  N = normalize(N * sqrt(max(0.05, 1.0 - dot(m, m))) + (T * m.x + B * m.y) * inv);
  float rough = clamp(q.z * uMat.x, 0.05, 1.0), metal = uMat.y;
#else
  float rough = 0.55, metal = uMat.y * 0.35;
#endif
  float ndl = max(dot(N, L), 0.0);
  // luz ambiente: cielo visible horneado (con contacto en esquinas), rebote del sol y lámparas
  vec3 amb = mix(uHemiG, uHemiS, N.y * 0.5 + 0.5) * (la.r * 0.92 + 0.08) + uSunCol * (la.g * la.g) + lb * lb * uLK.x;
  vec3 c = alb * (1.0 - metal) * (amb + uSunCol * (ndl * sh));
#ifdef AV_HQ
  float nv = max(dot(N, V), 0.02);
  vec3 f0 = mix(vec3(0.04), alb, metal);
  float occ = la.r * la.r;
  vec3 R = reflect(-V, N);
  vec3 env = skyRef(R, rough) * occ + (lb * lb * uLK.x + uSunCol * (la.g * la.g)) * 0.7;
  c += env * envF(f0, rough, nv);
  if (sh > 0.0) c += uSunCol * f0 * (ggx(N, V, L, rough) * ndl * sh);
#else
  c += alb * metal * amb;
#endif
  c += uEmit * tex;
  vec4 o = finish(c, ev, d);
  oCol = uMat.w < 0.999 ? vec4(o.rgb, uMat.w) : o;
}
)";

static const char* kShadowVS = R"(
layout(location=0) in vec3 aPos;
uniform mat4 uSdVP;
void main() { gl_Position = uSdVP * vec4(aPos, 1.0); }
)";
static const char* kShadowFS = R"(
AV_FRAG_OUT
void main() { oCol = vec4(1.0); }
)";

static const char* kModShadowVS = R"(
layout(location=0) in vec3 aPos;
layout(location=2) in vec4 aJS;
uniform mat4 uSdVP;
uniform mat4 uBones[16];
void main() { gl_Position = uSdVP * (uBones[int(aJS.x + 0.5)] * vec4(aPos, 1.0)); }
)";

// ---- cielo ----
static const char* kSkyVS = R"(
layout(location=0) in vec2 aCorner;
out vec2 vP;
void main() {
  vP = aCorner * 2.0 - 1.0;
  gl_Position = vec4(vP, 1.0, 1.0);  // profundidad 1: solo donde no hay geometría
}
)";
static const char* kSkyFS = R"(
in vec2 vP;
uniform sampler2D uTex;
uniform vec3 uR, uU, uF, uTint, uFogC, uSunC, uSunD;
uniform vec2 uRot;   // giro, mezcla de niebla en el horizonte
AV_FRAG_OUT
void main() {
  vec3 d = normalize(uF + uR * vP.x + uU * vP.y);
  float t = acos(clamp(d.y, -1.0, 1.0)) * 0.31830989;
  float u = (atan(d.z, d.x) - uRot.x) * 0.15915494;  // equirrectangular
  vec3 c = texture(uTex, vec2(u, 1.0 - t)).rgb;
  c = c * c * (c * 0.3 + 0.7) * uTint;
  c = mix(c, uFogC, clamp(exp(-max(d.y, 0.0) * 9.0) * uRot.y, 0.0, 1.0));
  float s = max(dot(d, -uSunD), 0.0), s2 = s * s, s8 = s2 * s2 * s2 * s2, s64 = s8 * s8; s64 *= s64; s64 *= s64;
  float disc = smoothstep(0.99965, 0.99985, s);
  c += uSunC * (s8 * 0.035 + s64 * 0.22 + disc * 9.0);
  float m = max(c.r, max(c.g, c.b));
  c = (c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14);
  oCol = vec4(pow(clamp(c, 0.0, 1.0), vec3(0.4545)), clamp((m - 1.6) * 0.15, 0.0, 1.0));
}
)";

// ---- objetos sueltos (cajas y prismas) ----
static const char* kObjVS = R"(
layout(location=0) in vec3 aPos;
layout(location=1) in vec4 aNrm;
layout(location=2) in vec4 aCol;
uniform mat4 uVP, uShVP;
out vec3 vPos;
out vec3 vCol;
out vec3 vSh;
out vec4 vNE;
void main() {
  vec3 n = normalize(aNrm.xyz);
  vNE = vec4(n, aNrm.w);
  vCol = aCol.rgb;
  vPos = aPos;
  vSh = (uShVP * vec4(aPos + n * 0.06, 1.0)).xyz * 0.5 + 0.5;
  gl_Position = uVP * vec4(aPos, 1.0);
}
)";

static const char* kObjFS = GLSL_COMMON GLSL_SHADOW R"(
in vec3 vPos;
in vec3 vCol;
in vec3 vSh;
in vec4 vNE;
uniform vec4 uPr;    // sonda: cielo, rebote, sol
uniform vec3 uPrL;   // sonda: lámparas
AV_FRAG_OUT
void main() {
  vec3 ev = uEye - vPos;
  float d = length(ev);
  vec3 N = normalize(vNE.xyz), col = toLin(vCol);
  float ndl = max(dot(N, -uSunDir), 0.0);
  float sh = ndl > 0.0 ? min(shadowAt(vSh), dynShadowAt(vSh)) : 0.0;
  vec3 amb = mix(uHemiG, uHemiS, N.y * 0.5 + 0.5) * uPr.x + uSunCol * uPr.y + uPrL;
  vec3 c = mix(col * (amb + uSunCol * (ndl * sh * uPr.z)), col * (3.0 / uFog.y), vNE.w);
  oCol = finish(c, ev, d);
}
)";

// ---- modelos (soldados y armas) ----
// Acabado de la armadura (uLook.x/y: Mate/Satinado/Metálico), desgaste con la textura «paint» proyectada en el espacio de la pieza,
// luz ambiente de la sonda horneada más cercana, GGX + reflejo del cielo y borde de luz en los soldados (uLook.z = 1).
static const char* kModVS = R"(
layout(location=0) in vec3 aPos;
layout(location=1) in vec4 aNrm;
layout(location=2) in vec4 aJS;   // x = hueso, y = entrada de la paleta
uniform mat4 uVP, uShVP;
uniform mat4 uBones[16];
uniform vec4 uPal[8];
uniform vec4 uTint;
uniform vec4 uEmbRect;  // u0, v0, du, dv de la celda del emblema en el atlas (du = 0: sin emblema)
uniform vec4 uLook;
out vec3 vPos;
out vec4 vCol;     // color, emisivo
out vec3 vSh;
out vec3 vN;
out vec3 vEU;
out vec3 vOP;
out vec3 vON;
out vec2 vAA;      // armadura, oclusión hacia los pies
void main() {
  mat4 B = uBones[int(aJS.x + 0.5)];
  float isE = step(5.5, aJS.y) * step(aJS.y, 6.5) * step(0.0001, uEmbRect.z);
  vEU = vec3(uEmbRect.x + aJS.z / 255.0 * uEmbRect.z, uEmbRect.y + (1.0 - aJS.w / 255.0) * uEmbRect.w, isE);
  vec4 pal = uPal[int(aJS.y + 0.5)];
  vec3 wp = (B * vec4(aPos, 1.0)).xyz;
  vec3 n = normalize(mat3(B[0].xyz, B[1].xyz, B[2].xyz) * aNrm.xyz);
  wp += n * (0.008 * isE);  // la calcomanía del emblema queda 8 mm por delante de la placa del pecho (coplanares: z-fighting)
  vN = n;
  vOP = aPos; vON = aNrm.xyz;
  vAA = vec2(uLook.z > 0.5 ? step(aJS.y, 1.5) : 0.0, uLook.z > 0.5 ? mix(0.55, 1.0, smoothstep(0.05, 1.0, aPos.y)) : 1.0);
  vCol = vec4(mix(pal.rgb, uTint.rgb, uTint.a), pal.a);
  vPos = wp;
  vSh = (uShVP * vec4(wp + n * 0.04, 1.0)).xyz * 0.5 + 0.5;
  gl_Position = uVP * vec4(wp, 1.0);
}
)";

static const char* kModFS = GLSL_COMMON GLSL_SPEC GLSL_SHADOW R"(
in vec3 vPos;
in vec4 vCol;
in vec3 vSh;
in vec3 vN;
in vec3 vEU;
in vec3 vOP;
in vec3 vON;
in vec2 vAA;
uniform sampler2D uEmb;
uniform sampler2D uPaint;
uniform vec4 uLook, uPr;
uniform vec3 uPrL, uPrD;
uniform float uSpec;
AV_FRAG_OUT
void main() {
  vec3 ev = uEye - vPos;
  float d = length(ev);
  vec3 V = ev / max(d, 0.0001);
  vec3 N = normalize(vN);
  if (dot(N, V) < -0.2) N = -N;  // caras vistas por detrás (piezas finas): que no salgan negras
  vec3 col = toLin(vCol.rgb);
  float wear = 0.8;
#ifdef AV_HQ
  vec3 a = abs(vON);
  vec2 uv = a.y > a.x && a.y > a.z ? vOP.xz : (a.x > a.z ? vOP.zy : vOP.xy);
  wear = texture(uPaint, uv * 1.7).r;
#endif
  vec3 L = -uSunDir;
  float ndl = max(dot(N, L), 0.0);
  float sh = ndl > 0.0 ? min(shadowAt(vSh), dynShadowAt(vSh)) * uPr.z : 0.0;
  float sp = mix(uSpec, uLook.x, vAA.x);
  float metal = clamp(sp * 0.9, 0.0, 0.75);
  col *= mix(1.0, wear * wear * 1.35, 0.8);
  vec3 lamp = uPrL * max(1.0 - length(uPrD) * 0.6 + dot(N, uPrD) * 1.7, 0.05);
  vec3 amb = (mix(uHemiG, uHemiS, N.y * 0.5 + 0.5) * uPr.x + uSunCol * uPr.y + lamp) * vAA.y;
  vec3 c;
#ifdef AV_HQ
  float rough = clamp(mix(0.78, 0.26, sp) + (0.88 - wear) * 0.9, 0.12, 1.0);
  float nv = max(dot(N, V), 0.02);
  vec3 f0 = mix(vec3(0.04), col, metal);
  c = col * (1.0 - metal) * (amb + uSunCol * (ndl * sh));
  c += (skyRef(reflect(-V, N), rough) * uPr.x + uPrL + uSunCol * uPr.y * 0.5) * envF(f0, rough, nv) * vAA.y;
  if (sh > 0.0) c += uSunCol * f0 * (ggx(N, V, L, rough) * ndl * sh);
  if (uLook.z > 0.5) { float fr = 1.0 - nv; c += uHemiS * (fr * fr * fr * 0.16 * uPr.x * vAA.y); }  // borde de luz del cielo
#else
  c = col * (amb + uSunCol * (ndl * sh));
  if (ndl > 0.0 && sp > 0.0) c += uSunCol * (sp * 0.25 * sh * pow(max(dot(N, normalize(V + L)), 0.0), 32.0));
#endif
  c = mix(c, toLin(vCol.rgb) * (2.6 / uFog.y), vCol.a);
  if (vEU.z > 0.5) { float k = texture(uEmb, vEU.xy).a; c = mix(c * 0.25, toLin(vCol.rgb) * (amb + uSunCol * (ndl * sh) + vec3(0.25)), k); }
  oCol = finish(c, ev, d);
}
)";

// ---- efectos ----
static const char* kFxVS = R"(
layout(location=0) in vec3 aPos;
layout(location=1) in vec4 aCol;
uniform mat4 uVP;
out vec4 vCol;
void main() {
  vCol = aCol;
  gl_Position = uVP * vec4(aPos, 1.0);
}
)";

static const char* kFxFS = R"(
in vec4 vCol;
AV_FRAG_OUT
void main() { oCol = vCol; }
)";

static const char* kHudVS = R"(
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

static const char* kHudFS = R"(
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

static const char* kBlitVS = R"(
layout(location=0) in vec2 aCorner;  // triángulo que cubre la pantalla: (0,0) (2,0) (0,2)
uniform vec2 uUvS;                   // parte usada de la textura (resolución dinámica)
out vec2 vUV;
out vec2 vP;
void main() {
  vP = aCorner;
  vUV = aCorner * uUvS;
  gl_Position = vec4(aCorner * 2.0 - 1.0, 0.0, 1.0);
}
)";

// Composición final: realce de nitidez (más cuanto menor es la escala de render), resplandor, contraste, viñeta y tramado
// (rompe las bandas de los degradados oscuros en pantallas de 8 bits).
static const char* kBlitFS = R"(
in vec2 vUV;
in vec2 vP;
uniform sampler2D uTex;
uniform sampler2D uBloom;
uniform vec4 uPx;    // tamaño de texel, nitidez, resplandor
AV_FRAG_OUT
void main() {
  vec3 c = texture(uTex, vUV).rgb;
#ifdef AV_HQ
  vec3 n = texture(uTex, vUV + vec2(0.0, uPx.y)).rgb, s = texture(uTex, vUV - vec2(0.0, uPx.y)).rgb;
  vec3 e = texture(uTex, vUV + vec2(uPx.x, 0.0)).rgb, w = texture(uTex, vUV - vec2(uPx.x, 0.0)).rgb;
  vec3 lo = min(c, min(min(n, s), min(e, w))), hi = max(c, max(max(n, s), max(e, w)));
  c = clamp(c + (c * 4.0 - n - s - e - w) * uPx.z, lo - 0.03, hi + 0.03);  // sin halos
#endif
  if (uPx.w > 0.0) { vec3 b = texture(uBloom, vP).rgb * uPx.w; c = c + b - c * b; }
  c = mix(vec3(dot(c, vec3(0.299, 0.587, 0.114))), c, 1.06);
  vec2 q = vP - 0.5;
  c *= 1.0 - dot(q, q) * 0.36;
  float r = fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715))));
  oCol = vec4(c + (r - 0.5) / 170.0, 1.0);
}
)";

// Resplandor: lo que supera el blanco (alfa del búfer) a baja resolución y desenfoque separable de 9 toques con filtrado lineal.
static const char* kBloomFS = R"(
in vec2 vUV;
in vec2 vP;
uniform sampler2D uTex;
uniform vec2 uDir;
uniform float uMode;    // 0 = paso de brillo, 1 = desenfoque
AV_FRAG_OUT
void main() {
  if (uMode < 0.5) {
    vec4 a = texture(uTex, vUV + uDir), b = texture(uTex, vUV - uDir), c = texture(uTex, vUV + vec2(uDir.x, -uDir.y)), d = texture(uTex, vUV + vec2(-uDir.x, uDir.y));
    oCol = vec4((a.rgb * a.a + b.rgb * b.a + c.rgb * c.a + d.rgb * d.a) * 0.42, 1.0);
    return;
  }
  vec3 s = texture(uTex, vUV).rgb * 0.2270;
  s += (texture(uTex, vUV + uDir * 1.3846).rgb + texture(uTex, vUV - uDir * 1.3846).rgb) * 0.3162;
  s += (texture(uTex, vUV + uDir * 3.2308).rgb + texture(uTex, vUV - uDir * 3.2308).rgb) * 0.0703;
  oCol = vec4(s, 1.0);
}
)";

}  // namespace av
