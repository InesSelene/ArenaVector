#include "viewmodel.h"

#include <cmath>
#include <cstring>

namespace av {

Mat4 makeTRS(const Vec3& t, float rx, float ry, float rz, float s) {
  const float cx = std::cos(rx), sx = std::sin(rx), cy = std::cos(ry), sy = std::sin(ry), cz = std::cos(rz), sz = std::sin(rz);
  // R = Rz * Ry * Rx
  const float r00 = cz * cy, r01 = cz * sy * sx - sz * cx, r02 = cz * sy * cx + sz * sx;
  const float r10 = sz * cy, r11 = sz * sy * sx + cz * cx, r12 = sz * sy * cx - cz * sx;
  const float r20 = -sy, r21 = cy * sx, r22 = cy * cx;
  Mat4 m = Mat4::identity();
  m.m[0] = r00 * s; m.m[1] = r10 * s; m.m[2] = r20 * s;
  m.m[4] = r01 * s; m.m[5] = r11 * s; m.m[6] = r21 * s;
  m.m[8] = r02 * s; m.m[9] = r12 * s; m.m[10] = r22 * s;
  m.m[12] = t.x; m.m[13] = t.y; m.m[14] = t.z;
  return m;
}

Mat4 camToWorldMatrix(const Vec3& eye, float yaw, float pitch) {
  Vec3 f = forwardFromAngles(yaw, pitch);
  Vec3 s = normalize(cross(f, Vec3{0, 1, 0}));
  Vec3 u = cross(s, f);
  Mat4 m = Mat4::identity();
  m.m[0] = s.x; m.m[1] = s.y; m.m[2] = s.z;
  m.m[4] = u.x; m.m[5] = u.y; m.m[6] = u.z;
  m.m[8] = -f.x; m.m[9] = -f.y; m.m[10] = -f.z;
  m.m[12] = eye.x; m.m[13] = eye.y; m.m[14] = eye.z;
  return m;
}

static Vec3 xform(const Mat4& m, const Vec3& p) {
  return {m.m[0] * p.x + m.m[4] * p.y + m.m[8] * p.z + m.m[12], m.m[1] * p.x + m.m[5] * p.y + m.m[9] * p.z + m.m[13], m.m[2] * p.x + m.m[6] * p.y + m.m[10] * p.z + m.m[14]};
}

namespace {

enum Col : uint8_t { DK, MID, LT, TEAM, GLOW, SHELL };
enum Kind : uint8_t { BOX, PRISM };

// Convención del modelo (como la web): x derecha, y arriba, z hacia delante (cañón en +z). Se dibuja con z invertida (mundo: -z delante).
struct Part {
  Kind kind;
  float x, y, z;       // centro
  float a, b, c;       // caja: ancho, alto, largo | prisma: diámetro, largo, (lados)
  float rx;            // inclinación sobre x
  Col col;
  bool mag;            // se anima en la recarga
};

constexpr Part B_(float x, float y, float z, float w, float h, float d, Col c, float rx = 0, bool mag = false) { return {BOX, x, y, z, w, h, d, rx, c, mag}; }
constexpr Part Y_(float x, float y, float z, float dm, float len, Col c, bool mag = false) { return {PRISM, x, y, z, dm, len, 8, 0, c, mag}; }

struct Model {
  const char* key;
  const Part* parts;
  int n;
  float muzzleY, muzzleZ;   // cañón
  float sightY, sightZ;     // alza (línea de mira) para apuntar
  float frontZ;             // z del punto de mira
  float handR[3], handL[3]; // manos (agarre y guardamanos)
  float flashSize;          // tamaño del fogonazo
  int flashStyle;           // 0 estrella, 1 abanico, 2 anillo, 3 humo, 4 brillo
};

const Part kRifle[] = {
  B_(0, 0, 0, .09f, .12f, .52f, DK), B_(0, .08f, -.02f, .1f, .05f, .42f, TEAM), Y_(0, .01f, .4f, .045f, .32f, MID), B_(0, 0, .24f, .11f, .1f, .14f, DK),
  B_(.058f, 0, .24f, .02f, .03f, .1f, GLOW), B_(0, -.14f, .08f, .07f, .2f, .09f, DK, .3f, true), B_(0, -.11f, -.13f, .06f, .15f, .07f, DK, -.3f),
  B_(0, -.01f, -.36f, .07f, .1f, .24f, MID), Y_(0, .01f, .56f, .06f, .04f, DK), B_(.062f, .075f, 0, .026f, .016f, .05f, LT),
};
const Part kPistol[] = {
  B_(0, .02f, .06f, .06f, .09f, .3f, DK), B_(0, .075f, .06f, .065f, .04f, .26f, TEAM), Y_(0, .03f, .24f, .03f, .1f, MID), B_(0, -.09f, -.06f, .055f, .15f, .08f, DK, -.25f),
  B_(.035f, .03f, .06f, .015f, .02f, .12f, GLOW), B_(0, -.1f, -.06f, .05f, .13f, .07f, DK, -.25f, true),
};
const Part kSmg[] = {
  B_(0, 0, .02f, .08f, .12f, .4f, DK), B_(0, .08f, 0, .085f, .04f, .3f, TEAM), Y_(0, .02f, .32f, .04f, .2f, MID), Y_(0, .02f, .4f, .065f, .12f, DK),
  B_(0, -.2f, .06f, .05f, .3f, .08f, DK, .04f, true), B_(0, -.1f, -.14f, .055f, .14f, .07f, DK, -.28f), B_(0, 0, -.3f, .06f, .07f, .26f, MID),
  B_(.043f, .01f, .08f, .015f, .03f, .18f, GLOW),
};
const Part kCarbine[] = {
  B_(0, 0, .06f, .075f, .11f, .62f, DK), B_(0, .075f, .04f, .08f, .04f, .5f, TEAM), Y_(0, .02f, .5f, .035f, .5f, MID), B_(.043f, 0, .22f, .03f, .05f, .16f, GLOW),
  B_(0, -.14f, .06f, .06f, .19f, .08f, DK, .12f, true), B_(0, -.11f, -.14f, .055f, .15f, .07f, DK, -.3f), B_(0, -.015f, -.4f, .065f, .1f, .3f, MID), Y_(0, .02f, .77f, .05f, .05f, DK),
};
const Part kShotgun[] = {
  B_(0, 0, 0, .12f, .13f, .5f, DK), Y_(-.032f, .03f, .4f, .06f, .46f, MID), Y_(.032f, .03f, .4f, .06f, .46f, MID), B_(0, -.06f, .3f, .14f, .07f, .22f, TEAM),
  B_(.066f, .06f, .3f, .012f, .012f, .2f, GLOW), B_(0, -.11f, -.13f, .07f, .15f, .08f, DK, -.3f), B_(0, -.02f, -.36f, .09f, .12f, .26f, TEAM),
  Y_(0, -.08f, .02f, .04f, .09f, SHELL, true),
};
const Part kRail[] = {
  B_(0, 0, .05f, .08f, .12f, .7f, DK), B_(0, .085f, 0, .09f, .05f, .5f, TEAM), Y_(0, .02f, .32f, .1f, .025f, MID), Y_(0, .02f, .4f, .1f, .025f, GLOW), Y_(0, .02f, .48f, .1f, .025f, MID),
  Y_(0, .02f, .56f, .1f, .025f, GLOW), Y_(0, .02f, .66f, .03f, .42f, MID), B_(0, -.12f, -.13f, .07f, .15f, .08f, DK, -.3f), B_(0, -.02f, -.42f, .07f, .12f, .28f, MID),
  B_(0, -.07f, .14f, .07f, .08f, .14f, GLOW, 0, true), Y_(0, .16f, .02f, .055f, .3f, DK), Y_(0, .16f, .19f, .075f, .06f, MID), Y_(0, .16f, -.14f, .06f, .05f, MID),
};
const Part kLauncher[] = {
  Y_(0, .03f, .12f, .17f, .62f, DK), Y_(0, .03f, .46f, .21f, .14f, MID), Y_(0, .03f, .54f, .14f, .04f, GLOW), B_(0, .14f, .1f, .09f, .06f, .36f, TEAM),
  B_(0, -.11f, -.1f, .07f, .15f, .08f, DK, -.3f), B_(0, 0, -.3f, .1f, .11f, .2f, MID), B_(0, -.1f, .22f, .07f, .07f, .2f, DK),
  B_(-.0875f, .03f, .2f, .008f, .06f, .34f, GLOW), B_(.0875f, .03f, .2f, .008f, .06f, .34f, GLOW), B_(0, .19f, .04f, .056f, .05f, .09f, DK),
  Y_(0, 0, .1f, .12f, .14f, TEAM, true),
};
const Part kArc[] = {
  B_(0, 0, 0, .09f, .13f, .4f, DK), B_(0, .09f, 0, .1f, .05f, .3f, TEAM), Y_(0, .17f, .62f, .09f, .004f, GLOW), Y_(0, .17f, .62f, .06f, .005f, LT),
  Y_(0, .02f, .24f, .14f, .02f, LT), Y_(0, .02f, .315f, .128f, .02f, GLOW), Y_(0, .02f, .39f, .116f, .02f, LT), Y_(0, .02f, .465f, .104f, .02f, GLOW),
  B_(.065f, .045f, .4f, .02f, .02f, .34f, MID), B_(.065f, -.005f, .4f, .02f, .02f, .34f, MID), B_(-.065f, .045f, .4f, .02f, .02f, .34f, MID), B_(-.065f, -.005f, .4f, .02f, .02f, .34f, MID),
  Y_(0, .02f, .52f, .07f, .07f, GLOW), B_(0, -.11f, -.13f, .07f, .15f, .08f, DK, -.3f), B_(0, -.015f, -.3f, .08f, .1f, .22f, MID), B_(.047f, 0, .12f, .02f, .025f, .16f, GLOW),
  Y_(0, .105f, -.03f, .06f, .05f, GLOW, true),
};

#define MODEL(k, arr, ...) {k, arr, (int)(sizeof(arr) / sizeof(arr[0])), __VA_ARGS__}
const Model kModels[] = {
  MODEL("rifle", kRifle, .01f, .6f, 0.155f, -.2f, .5f, {0, -.12f, -.12f}, {0, -.07f, .22f}, .34f, 0),
  MODEL("pistol", kPistol, .03f, .31f, 0.135f, -.06f, .24f, {0, -.1f, -.06f}, {0, -.13f, -.02f}, .27f, 0),
  MODEL("smg", kSmg, .02f, .47f, 0.155f, -.1f, .38f, {0, -.1f, -.14f}, {0, -.06f, .2f}, .22f, 0),
  MODEL("carbine", kCarbine, .02f, .8f, 0.150f, -.1f, .7f, {0, -.11f, -.14f}, {0, -.07f, .3f}, .27f, 0),
  MODEL("shotgun", kShotgun, .03f, .64f, 0.125f, -.04f, .6f, {0, -.11f, -.13f}, {0, -.1f, .3f}, .58f, 1),
  MODEL("rail", kRail, .02f, .88f, 0.220f, -.2f, .7f, {0, -.12f, -.13f}, {0, -.08f, .25f}, .44f, 2),
  MODEL("launcher", kLauncher, .03f, .62f, 0.255f, -.1f, .5f, {0, -.11f, -.1f}, {0, -.12f, .22f}, .62f, 3),
  MODEL("arc", kArc, .02f, .66f, 0.170f, -.1f, .55f, {0, -.11f, -.13f}, {0, -.075f, .2f}, .15f, 4),
};
#undef MODEL

const Model& modelOf(const WeaponDef& d) {
  for (const Model& m : kModels) if (std::strcmp(m.key, d.key.c_str()) == 0) return m;
  return kModels[0];
}

Vec3 colorOf(Col c, const WeaponDef& d) {
  switch (c) {
    case DK: return {0.13f, 0.15f, 0.18f};
    case MID: return {0.37f, 0.41f, 0.45f};
    case LT: return {0.6f, 0.65f, 0.7f};
    case TEAM: return {0.16f, 0.42f, 0.78f};
    case SHELL: return {0.77f, 0.28f, 0.18f};
    case GLOW: default: return d.rgb();
  }
}

constexpr float kScale = 0.42f;  // tamaño del arma en pantalla (como SC de la web)

float smooth(float x) { x = clampf(x, 0, 1); return x * x * (3 - 2 * x); }

/// Posición vertical relativa del cargador durante la recarga (0 = en su sitio, 1 = fuera) y si es visible.
void magAnim(float p, float& off, bool& vis) {
  vis = true;
  if (p <= 0) { off = 0; return; }
  if (p < 0.12f) off = 0;
  else if (p < 0.33f) off = smooth((p - 0.12f) / 0.21f);
  else if (p < 0.5f) { off = 1; vis = false; }
  else if (p < 0.75f) off = 1 - smooth((p - 0.5f) / 0.25f);
  else off = 0;
}

}  // namespace

void drawWeaponModel(Renderer& r, const WeaponDef& def, const Mat4& base, float magOffset, bool hands, float emitBoost, float hideBehindZ) {
  const Model& md = modelOf(def);
  const float p = magOffset;
  float moff = 0;
  bool mvis = true;
  magAnim(p, moff, mvis);
  for (int i = 0; i < md.n; ++i) {
    const Part& pt = md.parts[i];
    if (pt.mag && !mvis) continue;
    if (pt.z < hideBehindZ) continue;
    float y = pt.y - (pt.mag ? moff * 0.3f : 0.0f);
    const Vec3 pos{pt.x, y, -pt.z};
    const bool glow = pt.col == GLOW;
    const float em = glow ? 0.85f : emitBoost;
    Mat4 m = mul(base, makeTRS(pos, pt.kind == BOX ? -pt.rx : 0.0f, 0, 0, 1));
    if (pt.kind == BOX) r.objBox(m, {pt.a * 0.5f, pt.b * 0.5f, pt.c * 0.5f}, colorOf(pt.col, def), em);
    else r.objPrism(m, pt.a * 0.5f, pt.b * 0.5f, 8, colorOf(pt.col, def), em);
  }
  // alza y punto de mira sencillos (guía de apuntado)
  {
    const float sy = md.sightY, rz = md.sightZ, fz = md.frontZ;
    if (!def.scope) {
      for (int s = -1; s <= 1; s += 2) r.objBox(mul(base, makeTRS({s * 0.017f, sy - 0.016f, -rz}, 0, 0, 0)), {0.006f, 0.016f, 0.012f}, colorOf(LT, def), 0);
      r.objBox(mul(base, makeTRS({0, sy - 0.015f, -fz}, 0, 0, 0)), {0.004f, 0.015f, 0.008f}, colorOf(GLOW, def), 0.9f);
    }
  }
  if (hands) {
    const Vec3 glove{0.12f, 0.13f, 0.15f}, skin{0.2f, 0.24f, 0.3f};
    r.objBox(mul(base, makeTRS({md.handR[0], md.handR[1] + 0.02f, -md.handR[2]}, 0, 0, 0)), {0.036f, 0.04f, 0.04f}, glove, 0);
    r.objBox(mul(base, makeTRS({md.handR[0] + 0.04f, md.handR[1] - 0.1f, -md.handR[2] + 0.2f}, 0.55f, 0.1f, 0)), {0.034f, 0.034f, 0.16f}, skin, 0);
    r.objBox(mul(base, makeTRS({md.handL[0], md.handL[1] + 0.01f, -md.handL[2]}, 0, 0, 0)), {0.042f, 0.034f, 0.05f}, glove, 0);
    r.objBox(mul(base, makeTRS({md.handL[0] - 0.06f, md.handL[1] - 0.06f, -md.handL[2] + 0.3f}, 0.35f, -0.25f, 0)), {0.034f, 0.032f, 0.2f}, skin, 0);
  }
}

void weaponAnim(float t, float kick, float& magY, bool& magHide, float& slideZ) {
  magY = 0; magHide = false; slideZ = -0.035f * kick;
  if (t <= 0) return;
  auto seg = [](float v, float a, float b) { return clampf((v - a) / (b - a), 0, 1); };
  magY = -0.3f * smooth(seg(t, 0.22f, 0.42f)) + 0.3f * (1 - smooth(seg(t, 0.55f, 0.78f))) * (t > 0.5f ? 1.0f : 0.0f);
  magHide = t > 0.44f && t < 0.55f;
  slideZ -= 0.06f * std::sin(seg(t, 0.82f, 0.96f) * kPi);
}

void drawWeaponGlb(Renderer& r, const WeaponModel& w, const Mat4& base, const Vec3& team, float magY, bool magHide, float slideZ, float emitBoost, const Vec3& tint, float tintAmt) {
  WeaponPose p;
  p.mag.y = magY; p.magHide = magHide; p.boltZ = p.slideZ = slideZ;
  drawWeaponGlb(r, w, base, team, p, emitBoost, tint, tintAmt);
}

void drawWeaponGlb(Renderer& r, const WeaponModel& w, const Mat4& base, const Vec3& team, const WeaponPose& ps, float emitBoost, const Vec3& tint, float tintAmt) {
  if (w.gpu < 0) return;
  Mat4 Z = Mat4::identity(); Z.m[10] = -1;
  const Mat4 B = mul(base, Z);
  Mat4 bones[4] = {B, B, B, B};
  if (ps.magHide) bones[1] = mul(B, makeTRS({0, 0, 0}, 0, 0, 0, 0.0001f));
  else {  // gira alrededor del punto del nodo «mag» y luego se desplaza
    const Vec3 c = w.magRest;
    bones[1] = mul(B, mul(makeTRS(c + ps.mag, ps.magTilt, 0, ps.magSpin, 1), makeTRS({-c.x, -c.y, -c.z}, 0, 0, 0, 1)));
  }
  Mat4 bolt = makeTRS({0, 0, ps.boltZ}, 0, 0, 0, 1);
  if (ps.finSpread != 1) bolt.m[0] = ps.finSpread;  // las dos aletas se separan del eje
  bones[2] = mul(B, bolt);
  bones[3] = mul(B, makeTRS({0, 0, ps.slideZ}, 0, 0, 0, 1));
  ModelPal pal[8];
  for (int i = 0; i < 8; ++i) pal[i] = w.pal[i];
  if (w.teamSlot >= 0) { pal[w.teamSlot].r = team.x; pal[w.teamSlot].g = team.y; pal[w.teamSlot].b = team.z; }
  (void)emitBoost;
  r.setModelSpec(0.55f);  // armas: metal con brillo
  r.drawModel(w.gpu, bones, 4, pal, 8, tint, tintAmt);
  r.setModelSpec(0.3f);
}

// Mano con guante (origen del modelo = punto de agarre) en el espacio del arma: misma escala y giro que el arma.
void drawHandGlb(Renderer& r, const WeaponModel& h, const Mat4& base, const Vec3& at, const Vec3& team) {
  if (h.gpu < 0) return;
  Mat4 Z = Mat4::identity(); Z.m[10] = -1;
  const Mat4 B = mul(mul(base, makeTRS({at.x, at.y, -at.z}, 0, 0, 0, 1)), Z);
  Mat4 bones[4] = {B, B, B, B};
  ModelPal pal[8];
  for (int i = 0; i < 8; ++i) pal[i] = h.pal[i];
  if (h.teamSlot >= 0) { pal[h.teamSlot].r = team.x; pal[h.teamSlot].g = team.y; pal[h.teamSlot].b = team.z; }
  r.setModelSpec(0.12f);  // tela y cuero: casi sin brillo
  r.drawModel(h.gpu, bones, 4, pal, 8, {0, 0, 0}, 0);
  r.setModelSpec(0.3f);
}

namespace {
// Etapas de la recarga por arma (fracción de la recarga): el cargador sale en `out`, entra y queda asentado en `in`, se monta en `rack`.
// Mismos valores que kRl de game_sound.cpp (los sonidos caen justo en el gesto).
struct RlAnim { const char* key; float out, in, rack; };
const RlAnim kRlAnim[] = {{"pistol", 0.12f, 0.7f, 0.9f}, {"rifle", 0.3f, 0.77f, 0.93f}, {"smg", 0.3f, 0.75f, 0.9f}, {"carbine", 0.24f, 0.62f, 0.78f},
                          {"rail", 0.3f, 0.75f, 0.88f}, {"launcher", 0.4f, 0.84f, 0.92f}};
float seg01(float v, float a, float b) { return clampf((v - a) / (b - a), 0, 1); }
float bump(float v, float a, float b) { const float u = seg01(v, a, b); return std::sin(u * kPi); }
}  // namespace

void weaponPose(const std::string& key, float t, float kick, bool empty, WeaponPose& o) {
  o = WeaponPose{};
  const bool reloading = t > 0;
  // disparo: corredera/cerrojo atrás con el retroceso
  if (key == "pistol") o.slideZ = -0.045f * kick;
  else if (key == "shotgun") o.boltZ = -0.075f * bump(1 - kick, 0.25f, 1.0f);  // bombea tras cada disparo
  else o.boltZ = -0.035f * kick;
  if (key == "pistol" && empty && !reloading) o.slideZ = -0.045f;  // corredera bloqueada atrás con el cargador vacío
  if (!reloading) return;
  if (key == "shotgun") {  // cartucho a cartucho por la ventana y bombeo al final (sonidos: Shell cada 0,172, Pump a 0,9)
    if (t < 0.86f) {
      const float c = std::fmod(t / 0.86f * 5.0f, 1.0f);
      o.mag = {0, -0.07f * (1 - smooth(seg01(c, 0.0f, 0.55f))), 0.035f * (1 - smooth(seg01(c, 0.0f, 0.55f)))};
      o.magTilt = -0.5f * (1 - smooth(seg01(c, 0.1f, 0.6f)));
      o.magHide = c > 0.7f;
    } else o.magHide = true;
    o.boltZ = -0.08f * bump(t, 0.88f, 1.0f);
    return;
  }
  if (key == "arc") {  // ventila: las aletas se abren, el depósito de calor sale y vuelve
    const float open = smooth(seg01(t, 0.04f, 0.2f)) * (1 - smooth(seg01(t, 0.8f, 0.96f)));
    o.finSpread = 1 + 0.55f * open;
    o.mag.y = 0.03f * open;
    o.magSpin = 1.2f * open;
    return;
  }
  RlAnim a{"", 0.3f, 0.77f, 0.93f};
  for (const RlAnim& q : kRlAnim) if (key == q.key) a = q;
  if (key == "launcher") {  // el tambor sale de lado, gira un tercio de vuelta por cohete y vuelve a su sitio
    const float outk = smooth(seg01(t, a.out - 0.12f, a.out)) * (1 - smooth(seg01(t, a.in - 0.08f, a.in)));
    o.mag.x = 0.05f * outk;
    o.magSpin = 2.0944f * smooth(seg01(t, a.out, a.in - 0.1f));
    o.mag.y = 0.004f * bump(t, a.in, a.in + 0.04f);
    return;
  }
  const bool pistol = key == "pistol";
  const float drop = pistol ? 0.22f : 0.3f, tilt = pistol ? 0.0f : 0.45f;
  // sale: cae inclinado
  const float out = smooth(seg01(t, a.out, a.out + 0.14f));
  // entra: sube desde abajo, inclinado, y se asienta en `in` con un golpe de palma
  const float inn = smooth(seg01(t, a.in - 0.2f, a.in));
  if (t < a.in - 0.2f) { o.mag.y = -drop * out; o.mag.z = -0.03f * out; o.magTilt = tilt * out; o.magHide = out > 0.98f; }
  else { o.mag.y = -drop * 0.5f * (1 - inn) + 0.006f * bump(t, a.in, a.in + 0.05f); o.magTilt = tilt * 0.6f * (1 - inn); }
  // montar: corredera/cerrojo atrás y suelta
  const float rk = bump(t, a.rack - 0.05f, a.rack + 0.05f);
  if (pistol) o.slideZ = empty ? -0.045f * (t < a.rack ? 1.0f : 1 - smooth(seg01(t, a.rack, a.rack + 0.05f))) : 0.0f;  // suelta la corredera
  else o.boltZ = -0.06f * rk;
}

// Mano izquierda durante la recarga, propia de cada arma: saca el cargador y lo acompaña, trae uno nuevo y lo golpea,
// monta el cerrojo o la corredera; en la escopeta mete cartucho a cartucho; en el lanzador empuja el tambor; en el arco abre la ventila.
static Vec3 reloadHand(const std::string& key, float t, const WeaponModel& wm, const WeaponPose& ps, const Vec3& fore) {
  auto mix3 = [](const Vec3& a, const Vec3& b, float u) { u = smooth(clampf(u, 0, 1)); return a + (b - a) * u; };
  const Vec3 mag = wm.magRest + ps.mag;
  const Vec3 pouch = fore + Vec3{-0.06f, -0.34f, -0.12f};  // fuera de la pantalla: el portacargadores del chaleco
  if (key == "shotgun") {
    if (t >= 0.86f) return mix3(pouch, fore, seg01(t, 0.86f, 0.92f));
    const float c = std::fmod(t / 0.86f * 5.0f, 1.0f);
    const Vec3 shell = mag + Vec3{-0.015f, -0.035f, 0.0f};
    const Vec3 low = fore + Vec3{-0.05f, -0.16f, -0.08f};  // coge el siguiente cartucho de la cartuchera
    if (t < 0.05f) return mix3(fore, shell, t / 0.05f);
    if (c < 0.62f) return shell;
    return c < 0.8f ? mix3(shell, low, seg01(c, 0.62f, 0.8f)) : mix3(low, shell, seg01(c, 0.8f, 1.0f));
  }
  if (key == "arc") {  // abre la ventila con la mano encima del depósito
    const Vec3 vent = wm.charge + Vec3{-0.035f, 0.01f, 0.0f};
    return mix3(mix3(fore, vent, seg01(t, 0.0f, 0.14f)), fore, seg01(t, 0.84f, 0.98f));
  }
  RlAnim a{"", 0.3f, 0.77f, 0.93f};
  for (const RlAnim& q : kRlAnim) if (key == q.key) a = q;
  const Vec3 grab = mag + Vec3{-0.03f, -0.06f, 0.0f};
  if (key == "launcher") {  // empuja el tambor hacia fuera, lo gira y lo cierra con la palma
    const Vec3 drum = mag + Vec3{-0.07f, -0.01f, 0.0f};
    if (t < a.out) return mix3(fore, drum, seg01(t, a.out - 0.2f, a.out - 0.05f));
    if (t < a.in + 0.04f) return drum;
    return mix3(drum, fore, seg01(t, a.in + 0.04f, a.in + 0.14f));
  }
  if (!wm.hasMag) return fore;
  const bool pistol = key == "pistol";
  // 1) baja al cargador; 2) lo acompaña al caer y se va al chaleco; 3) sube con el nuevo y lo golpea
  if (t < a.out) return mix3(fore, grab, seg01(t, a.out - 0.16f, a.out - 0.02f));
  if (t < a.in - 0.2f) return ps.magHide ? mix3(grab, pouch, 1.0f) : grab;
  if (t < a.in + 0.05f) return grab + Vec3{0, 0.012f * bump(t, a.in - 0.02f, a.in + 0.05f), 0};
  // 4) monta: cerrojo (rifles) o corredera (pistola) atrás y suelta; 5) vuelve al guardamanos
  const Vec3 ch = pistol ? Vec3{wm.charge.x - 0.03f, wm.charge.y + 0.01f, wm.charge.z - 0.03f} : Vec3{wm.charge.x - 0.035f, wm.charge.y - 0.01f, wm.charge.z};
  const Vec3 pull = ch + Vec3{0, 0, pistol ? ps.slideZ - 0.02f * bump(t, a.rack - 0.05f, a.rack + 0.05f) : ps.boltZ};
  if (t < a.rack + 0.05f) return mix3(grab, pull, seg01(t, a.in + 0.05f, a.rack - 0.05f));
  return mix3(pull, fore, seg01(t, a.rack + 0.05f, std::min(1.0f, a.rack + 0.15f)));
}

static Vec3 viewmodelGlb(Renderer& r, const Mat4& c2w, const ViewmodelParams& p) {
  const WeaponDef& def = *p.def;
  const WeaponModel& wm = *p.wm;
  constexpr float SC = 0.52f;
  const float ads = smooth(p.ads);
  const float spd = clampf(p.speed / 7.2f, 0, 1) * (1 - ads * 0.85f) * (p.grounded ? 1.0f : 0.4f);
  const float bob = p.time * (6 + p.speed * 0.9f);
  const Vec3 hip{0.165f, -0.158f, -0.41f};  // algo más alto: la mano derecha se ve en la empuñadura
  const Vec3 adsP{0, -SC * wm.eye.y, SC * wm.eye.z};  // el ojo de la mira (optic_eye) queda sobre el eje de la cámara
  Vec3 pos{hip.x + (adsP.x - hip.x) * ads, hip.y + (adsP.y - hip.y) * ads, hip.z + (adsP.z - hip.z) * ads};
  pos.x += std::sin(p.time * 0.9f) * 0.0007f * ads + std::sin(p.time * 2.3f) * 0.0003f * ads + std::sin(bob) * 0.01f * spd;
  pos.y += std::sin(p.time * 1.55f) * 0.0006f * ads + std::fabs(std::cos(bob)) * 0.012f * spd + std::sin(bob * 0.5f) * 0.002f * (1 - spd);
  pos.z += p.kick * 0.05f * (1 - ads * 0.5f);
  float rx = p.kick * 0.09f * (1 - ads * 0.4f), rz = 0;
  const float sw = 1 - smooth(p.swapT);
  pos.y -= sw * 0.3f; rx -= sw * 0.7f;
  float ry = 0;
  if (p.melee > 0) { const float m = std::sin((1 - p.melee / 1.0f) * 3.14159f); pos.z -= m * 0.2f; ry += m * 0.7f; rz += m * 0.35f; }  // golpe: el arma se lanza y gira
  if (p.reloadP > 0) {  // recarga: el arma se acerca y se gira para enseñar el pozo del cargador (o la ventana de carga)
    const float t = p.reloadP, tilt = smooth(t / 0.15f) * (1 - smooth((t - 0.85f) / 0.15f));
    rx -= 0.06f * tilt; rz += 0.5f * tilt; ry += 0.3f * tilt; pos.y += 0.02f * tilt; pos.x -= 0.05f * tilt; pos.z += 0.03f * tilt;
  }
  const Mat4 base = mul(c2w, makeTRS(pos, rx, ry, rz, SC));
  Mat4 Z = Mat4::identity(); Z.m[10] = -1;
  const Mat4 BZ = mul(base, Z);
  const Vec3 mzWorld = xform(BZ, wm.muzzle);
  if (!hidesWhenScoped(def, p.ads) && !(p.ocular && p.ads > 0.9f)) {
    WeaponPose pose;
    weaponPose(def.key, p.reloadP, p.kick, p.empty, pose);
    drawWeaponGlb(r, wm, base, def.rgb(), pose, def.hasHeat ? p.heat * 0.5f : 0.0f);
    // manos: la derecha en la empuñadura; la izquierda en el guardamanos (sigue al corredor de la escopeta y va al cargador al recargar)
    Vec3 fore = wm.fore;
    if (def.key == "shotgun") fore.z += pose.boltZ;
    if (p.reloadP > 0) fore = reloadHand(def.key, p.reloadP, wm, pose, fore);
    if (p.hands[0] && p.hands[1]) {
      drawHandGlb(r, *p.hands[0], base, wm.grip, def.rgb());
      drawHandGlb(r, *p.hands[p.vgrip && p.hands[2] ? 2 : 1], base, fore, def.rgb());
    } else if (p.ads < 0.5f) {  // reserva: guantes en caja
      const Vec3 glove{0.10f, 0.11f, 0.13f};
      Mat4 hm = mul(c2w, makeTRS(pos, rx, ry, rz, 1.0f));
      auto hand = [&](const Vec3& pt, float hx, float hy, float hz) {
        const Vec3 q = xform(BZ, pt);
        Mat4 m = hm; m.m[12] = q.x; m.m[13] = q.y; m.m[14] = q.z;
        r.objBox(m, {hx, hy, hz}, glove, 0);
      };
      hand({wm.grip.x, wm.grip.y - 0.02f, wm.grip.z}, 0.03f, 0.05f, 0.035f);
      hand({fore.x - 0.01f, fore.y - 0.03f, fore.z}, 0.04f, 0.035f, 0.055f);
    }
    if (p.flash > 0) {
      // fogonazo: pequeño, cálido y de forma irregular (armas de energía: su color)
      const bool energy = def.type == "beam" || def.key == "rail" || def.key == "arc";
      const float k = (def.key == "shotgun" ? 0.55f : 0.36f) * (0.7f + 0.6f * std::fabs(std::sin(p.flashRot * 12.9f))) * (1 - ads * 0.6f) * 0.5f;
      const Vec3 R{c2w.m[0], c2w.m[1], c2w.m[2]}, U{c2w.m[4], c2w.m[5], c2w.m[6]};
      const Vec3 col = energy ? def.rgb() : Vec3{1.0f, 0.55f, 0.18f};
      const Vec3 hot = energy ? Vec3{col.x * 0.5f + 0.5f, col.y * 0.5f + 0.5f, col.z * 0.5f + 0.5f} : Vec3{1.0f, 0.92f, 0.7f};
      const float a = p.flashRot * 6.28f, fade = clampf(p.flash, 0, 1);
      for (int i = 0; i < 8; ++i) {
        const float a0 = a + 2 * kPi * (float)i / 8.0f, a1 = a + 2 * kPi * ((float)i + 0.5f) / 8.0f;
        const float rnd = std::fabs(std::sin((float)i * 7.31f + p.flashRot * 91.7f));
        const float len = k * (i % 2 ? 0.5f : 1.0f) * (0.45f + 0.75f * rnd) * 0.36f;
        const Vec3 d0 = (R * std::cos(a0) + U * std::sin(a0)) * len, d1 = (R * std::cos(a1) + U * std::sin(a1)) * (k * 0.1f);
        r.fxVertex(true, mzWorld, hot.x, hot.y, hot.z, fade * 0.85f);
        r.fxVertex(true, mzWorld + d0, col.x, col.y, col.z, 0);
        r.fxVertex(true, mzWorld + d1, col.x, col.y, col.z, fade * 0.5f);
      }
      for (int i = 0; i < 10; ++i) {
        const float a0 = 2 * kPi * (float)i / 10.0f, a1 = 2 * kPi * (float)(i + 1) / 10.0f, rr = k * 0.16f;
        r.fxVertex(true, mzWorld, 1, 1, 1, fade);
        r.fxVertex(true, mzWorld + (R * std::cos(a0) + U * std::sin(a0)) * rr, col.x, col.y, col.z, 0);
        r.fxVertex(true, mzWorld + (R * std::cos(a1) + U * std::sin(a1)) * rr, col.x, col.y, col.z, 0);
      }
    }
  }
  return mzWorld;
}

Vec3 drawViewmodel(Renderer& r, const Mat4& c2w, const ViewmodelParams& p) {
  if (!p.def) return {0, 0, 0};
  if (p.wm && p.wm->gpu >= 0) return viewmodelGlb(r, c2w, p);
  const WeaponDef& def = *p.def;
  const Model& md = modelOf(def);
  const float ads = smooth(p.ads);
  const float spd = clampf(p.speed / 7.2f, 0, 1) * (1 - ads * 0.85f) * (p.grounded ? 1.0f : 0.4f);
  const float bob = p.time * (6 + p.speed * 0.9f);
  // posición del arma en cámara (z invertida respecto a la web: -z delante)
  const Vec3 hip{0.15f, -0.16f, -0.62f};
  const Vec3 adsP{0, -kScale * md.sightY, kScale * (md.sightZ - 0.6f)};
  Vec3 pos{hip.x + (adsP.x - hip.x) * ads, hip.y + (adsP.y - hip.y) * ads, hip.z + (adsP.z - hip.z) * ads};
  // balanceo y respiración al apuntar; vaivén al caminar
  pos.x += std::sin(p.time * 0.9f) * 0.0007f * ads + std::sin(p.time * 2.3f) * 0.0003f * ads + std::sin(bob) * 0.01f * spd;
  pos.y += std::sin(p.time * 1.55f) * 0.0006f * ads + std::fabs(std::cos(bob)) * 0.012f * spd + std::sin(bob * 0.5f) * 0.002f * (1 - spd);
  pos.z += p.kick * 0.05f * (1 - ads * 0.5f);
  float rx = p.kick * 0.09f * (1 - ads * 0.4f), ry = 0, rz = 0;
  // sacar el arma
  const float sw = 1 - smooth(p.swapT);
  pos.y -= sw * 0.3f; rx -= sw * 0.7f;
  // recarga: se inclina y baja; el cargador sale y entra
  float reloadMag = 0;
  if (p.reloadP > 0) {
    const float t = p.reloadP, tilt = smooth(t / 0.15f) * (1 - smooth((t - 0.85f) / 0.15f));
    rx += 0.25f * tilt; rz += 0.45f * tilt; pos.y -= 0.07f * tilt; pos.x -= 0.03f * tilt;
    reloadMag = t;
  }
  Mat4 local = makeTRS(pos, rx, ry, rz, kScale);
  Mat4 base = mul(c2w, local);
  const Vec3 mzWorld = xform(base, {0, md.muzzleY, -md.muzzleZ});
  if (!hidesWhenScoped(def, p.ads)) {
    drawWeaponModel(r, def, base, reloadMag, p.ads < 0.5f, def.hasHeat ? p.heat * 0.5f : 0.0f, p.ads > 0.4f ? md.sightZ - 0.08f : -1000.0f);
    // fogonazo (aditivo) delante del cañón
    if (p.flash > 0) {
      const float k = md.flashSize * (0.85f + 0.3f * std::fabs(std::sin(p.flashRot * 12.9f))) * (1 - ads * 0.45f) * 0.5f;
      const Vec3 mw = mzWorld;
      const Vec3 R{c2w.m[0], c2w.m[1], c2w.m[2]}, U{c2w.m[4], c2w.m[5], c2w.m[6]};
      const Vec3 col = def.rgb();
      const Vec3 hot{col.x * 0.5f + 0.5f, col.y * 0.5f + 0.5f, col.z * 0.5f + 0.5f};
      const int spikes = md.flashStyle == 1 ? 11 : (md.flashStyle == 4 ? 6 : 8);
      const float a = p.flashRot * 6.28f, fade = clampf(p.flash, 0, 1);
      for (int i = 0; i < spikes; ++i) {
        const float a0 = a + 2 * kPi * (float)i / (float)spikes, a1 = a + 2 * kPi * ((float)i + 0.5f) / (float)spikes;
        const float len = k * (md.flashStyle == 1 ? (0.7f + 0.3f * (float)(i % 3)) : (i % 2 ? 0.55f : 1.0f)) * 0.4f;
        const Vec3 d0 = (R * std::cos(a0) + U * std::sin(a0)) * len, d1 = (R * std::cos(a1) + U * std::sin(a1)) * (k * 0.12f);
        r.fxVertex(true, mw, hot.x, hot.y, hot.z, fade);
        r.fxVertex(true, mw + d0, col.x, col.y, col.z, 0);
        r.fxVertex(true, mw + d1, col.x, col.y, col.z, fade * 0.5f);
      }
      // núcleo blando
      const int N = 10;
      for (int i = 0; i < N; ++i) {
        const float a0 = 2 * kPi * (float)i / (float)N, a1 = 2 * kPi * (float)(i + 1) / (float)N, rr = k * 0.16f;
        r.fxVertex(true, mw, 1, 1, 1, fade);
        r.fxVertex(true, mw + (R * std::cos(a0) + U * std::sin(a0)) * rr, col.x, col.y, col.z, 0);
        r.fxVertex(true, mw + (R * std::cos(a1) + U * std::sin(a1)) * rr, col.x, col.y, col.z, 0);
      }
    }
  }
  return mzWorld;
}

}  // namespace av
