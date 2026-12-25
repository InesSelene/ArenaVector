#include "soldier_rig.h"

#include <cmath>
#include <cstdio>
#include <cstring>

namespace av {

namespace {

inline float clampk(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
inline float wrap(float a) { return std::atan2(std::sin(a), std::cos(a)); }
inline float damp(float cur, float tgt, float rate, float dt) { return cur + (tgt - cur) * (1.0f - std::exp(-rate * dt)); }
inline float sstep(float k, float a, float b) { const float x = clampk((k - a) / (b - a), 0, 1); return x * x * (3 - 2 * x); }
inline float bump(float k, float a, float b, float c, float d) { return sstep(k, a, b) * (1 - sstep(k, c, d)); }

Mat4 matT(float x, float y, float z) { Mat4 m = Mat4::identity(); m.m[12] = x; m.m[13] = y; m.m[14] = z; return m; }
Mat4 matT(const Vec3& v) { return matT(v.x, v.y, v.z); }
/// Babylon: rotation.x/y/z -> R = Ry * Rx * Rz (vectores columna).
Mat4 matR(float rx, float ry, float rz) {
  const float cx = std::cos(rx), sx = std::sin(rx), cy = std::cos(ry), sy = std::sin(ry), cz = std::cos(rz), sz = std::sin(rz);
  Mat4 m = Mat4::identity();
  // Rx*Rz
  const float a00 = cz, a01 = -sz, a02 = 0, a10 = cx * sz, a11 = cx * cz, a12 = -sx, a20 = sx * sz, a21 = sx * cz, a22 = cx;
  // Ry * (Rx*Rz)
  m.m[0] = cy * a00 + sy * a20; m.m[4] = cy * a01 + sy * a21; m.m[8] = cy * a02 + sy * a22;
  m.m[1] = a10; m.m[5] = a11; m.m[9] = a12;
  m.m[2] = -sy * a00 + cy * a20; m.m[6] = -sy * a01 + cy * a21; m.m[10] = -sy * a02 + cy * a22;
  return m;
}
Mat4 matFrame(const Vec3& x, const Vec3& y, const Vec3& z, const Vec3& o) {
  Mat4 m = Mat4::identity();
  m.m[0] = x.x; m.m[1] = x.y; m.m[2] = x.z; m.m[4] = y.x; m.m[5] = y.y; m.m[6] = y.z; m.m[8] = z.x; m.m[9] = z.y; m.m[10] = z.z;
  m.m[12] = o.x; m.m[13] = o.y; m.m[14] = o.z;
  return m;
}
Vec3 xf(const Mat4& m, const Vec3& p) {
  return {m.m[0] * p.x + m.m[4] * p.y + m.m[8] * p.z + m.m[12], m.m[1] * p.x + m.m[5] * p.y + m.m[9] * p.z + m.m[13], m.m[2] * p.x + m.m[6] * p.y + m.m[10] * p.z + m.m[14]};
}
Mat4 scaleM(float s) { Mat4 m = Mat4::identity(); m.m[0] = m.m[5] = m.m[10] = s; return m; }
Mat4 flipZ() { Mat4 m = Mat4::identity(); m.m[10] = -1; return m; }

// estilo de recarga por arma (soldier.js: RSTYLE)
const char* styleOf(const char* k) {
  if (!std::strcmp(k, "pistol")) return "pistol";
  if (!std::strcmp(k, "shotgun")) return "shells";
  if (!std::strcmp(k, "rail")) return "bolt";
  if (!std::strcmp(k, "launcher")) return "breach";
  if (!std::strcmp(k, "arc")) return "vent";
  return "mag";
}

struct RPose { float ax = 0, az = 0, ay = 0, pz = 0, py = 0, lx = 0, lz = 0, ly = 0; };
RPose reloadPose(const char* style, float k) {
  RPose o;
  if (k <= 0) return o;
  const float tilt = bump(k, 0, 0.15f, 0.85f, 1);
  if (!std::strcmp(style, "mag") || !std::strcmp(style, "pistol")) {
    const float p = !std::strcmp(style, "pistol") ? 0.7f : 1.0f;
    o.ax = 0.28f * tilt * p; o.az = -0.45f * tilt * p; o.py = -0.03f * tilt;
    const float down = bump(k, 0.14f, 0.34f, 0.5f, 0.68f);
    o.lx = 1.05f * down * p; o.lz = 0.35f * down; o.ly = -0.25f * down;
    const float ins = bump(k, 0.66f, 0.7f, 0.72f, 0.8f); o.ax -= ins * 0.1f; o.py += ins * 0.02f;
    const float ch = bump(k, 0.8f, 0.86f, 0.9f, 0.98f); o.lz -= ch * 0.25f; o.ly += ch * 0.35f; o.ax -= ch * 0.06f;
  } else if (!std::strcmp(style, "shells")) {
    o.ax = 0.18f * tilt; o.az = -0.6f * tilt; o.ay = 0.25f * tilt;
    const float w = bump(k, 0.12f, 0.18f, 0.82f, 0.88f), c = 0.5f - 0.5f * std::cos(clampk((k - 0.15f) / 0.7f, 0, 1) * 4 * 2 * kPi);
    o.lx = (0.25f + 0.55f * c) * w; o.lz = 0.25f * c * w;
    o.pz = -0.06f * bump(k, 0.86f, 0.9f, 0.92f, 0.98f);
  } else if (!std::strcmp(style, "bolt")) {
    o.ax = 0.2f * tilt; o.az = -0.3f * tilt;
    const float down = bump(k, 0.12f, 0.3f, 0.5f, 0.65f); o.lx = 0.9f * down; o.lz = 0.3f * down;
    const float bolt = bump(k, 0.7f, 0.76f, 0.82f, 0.9f); o.pz = -0.07f * bolt; o.ly = 0.3f * bolt;
  } else if (!std::strcmp(style, "breach")) {
    o.ax = -0.5f * tilt; o.py = 0.06f * tilt; o.pz = -0.05f * tilt;
    const float back = bump(k, 0.2f, 0.35f, 0.6f, 0.78f); o.lx = -0.6f * back; o.ly = 0.5f * back; o.lz = -0.3f * back;
    o.ax += bump(k, 0.8f, 0.84f, 0.86f, 0.94f) * 0.15f;
  } else {
    o.ax = 0.45f * tilt; o.az = 0.2f * std::sin(k * 40) * tilt * 0.3f; o.py = -0.06f * tilt;
  }
  return o;
}

/// Cinemática inversa de dos huesos (soldierModel.js: solveArm). S hombro, T objetivo (espacio del torso), side +1 derecho. Devuelve codo y muñeca alcanzable.
void solveArm(const Vec3& S, const Vec3& T0, int side, Vec3& E, Vec3& T) {
  const float L1 = 0.3f, L2 = 0.27f;
  Vec3 d = T0 - S;
  float D = length(d);
  const float maxD = L1 + L2 - 0.004f, minD = std::fabs(L1 - L2) + 0.02f;
  if (D < 1e-4f) { d = {0, -1, 0}; D = 1e-4f; } else d = d * (1.0f / D);
  const float Dc = std::fmin(maxD, std::fmax(minD, D));
  T = S + d * Dc;
  const float a = (L1 * L1 - L2 * L2 + Dc * Dc) / (2 * Dc), h = std::sqrt(std::fmax(0.0f, L1 * L1 - a * a));
  const Vec3 pole = side > 0 ? Vec3{0.5f, -1, -0.35f} : Vec3{-0.5f, -1, -0.35f};
  const float pk = dot(pole, d);
  Vec3 pn{pole.x - d.x * pk, pole.y - d.y * pk, pole.z - d.z * pk};
  if (dot(pn, pn) < 1e-6f) pn = {(float)side, 0, 0};
  pn = normalize(pn);
  E = S + d * a + pn * h;
}

/// Base con +y hacia `yv` y la cara externa hacia `hint` (soldierModel.js: basisFrom).
void basisFrom(const Vec3& yv, const Vec3& hint, Vec3& x, Vec3& y, Vec3& z) {
  y = normalize(yv);
  Vec3 h = hint;
  float k = dot(h, y);
  h = {h.x - y.x * k, h.y - y.y * k, h.z - y.z * k};
  if (dot(h, h) < 1e-6f) { h = {0, 0, 1}; k = dot(h, y); h = {h.x - y.x * k, h.y - y.y * k, h.z - y.z * k}; }
  x = normalize(h);
  z = cross(x, y);
}

}  // namespace

void animateSoldier(SoldierRig& s, const SoldierModel& M, const WeaponModel* wm, const char* wkey, float dt, const Vec3& pos, float yaw, const SoldierPose& st, SoldierOut& out) {
  dt = std::fmin(dt, 0.1f);
  const float ry = -yaw;  // yaw nativo -> giro de Babylon
  if (!s.init) { s.init = true; s.footYaw = ry; s.lastRy = ry; s.t = std::fmod(pos.x * 7.3f + pos.z * 3.1f, 6.0f); }
  const float fy = std::sin(ry), fyc = std::cos(ry);
  const float vxl = st.vx, vzl = -st.vz;  // a Babylon
  float vf = vxl * fy + vzl * fyc, vs = vxl * fyc - vzl * fy;
  const float pvf = s.vf, pvs = s.vs;
  s.vf = damp(pvf, vf, 10, dt); s.vs = damp(pvs, vs, 10, dt);
  s.af = damp(s.af, clampk((s.vf - pvf) / std::fmax(dt, 1e-3f), -30, 30), 6, dt);
  s.as = damp(s.as, clampk((s.vs - pvs) / std::fmax(dt, 1e-3f), -30, 30), 6, dt);
  const float spd = std::hypot(s.vf, s.vs);
  const bool dead = st.dead;
  s.amt = damp(s.amt, dead ? 0.0f : std::fmin(1.0f, spd / 6.0f), 8, dt);
  const float amt = s.amt;
  s.t += dt;
  s.crouchK = damp(s.crouchK, st.crouch && !dead ? 1.0f : 0.0f, 10, dt);
  const bool air = st.air && !dead;
  if (s.wasAir && !air) s.landK = std::fmin(1.0f, 0.4f + s.airT * 1.2f);
  s.airT = air ? s.airT + dt : 0; s.wasAir = air;
  s.airK = damp(s.airK, air ? 1.0f : 0.0f, 12, dt);
  s.landK = damp(s.landK, 0, 7, dt);
  s.kick = std::fmax(damp(s.kick, 0, 14, dt), st.kick);
  s.hitK = std::fmax(damp(s.hitK, 0, 7, dt), st.hit);
  // pared delante: el arma se recoge y se levanta para no atravesarla
  s.wallK = damp(s.wallK, clampk((1.25f - st.wall) / 0.75f, 0, 1), 10, dt);
  const float hs = st.hitSide;
  const int fd = st.fallDir;
  if (dead) s.deadT += dt; else s.deadT = 0;
  const float dT = s.deadT, buckle = sstep(dT, 0, 0.22f), topple = dead ? clampk((dT - 0.12f) / 0.55f, 0, 1) : 0.0f;
  const float dk = dead ? std::fmax(buckle, topple) : 0.0f;
  const float cr = s.crouchK * (1 - dk), ak = s.airK * (1 - dk), ld = s.landK;

  float ang = spd > 0.4f ? std::atan2(s.vs, s.vf) : 0.0f, back = 1;
  if (std::fabs(ang) > kPi / 2 + 0.25f) { ang = wrap(ang - kPi); back = -1; }
  const float legYaw = clampk(ang, -0.75f, 0.75f) * amt, side = std::sin(ang - legYaw) * amt;
  const float twist = wrap(s.footYaw - ry);
  if (dead) s.footYaw = ry;
  else if (amt > 0.3f) s.footYaw = ry + wrap(s.footYaw - ry) * std::exp(-dt * 10);
  else if (std::fabs(twist) > 0.6f || s.stepT > 0) { s.stepT = s.stepT > 0 ? s.stepT - dt : 0.25f; s.footYaw = ry + wrap(s.footYaw - ry) * std::exp(-dt * 14); }
  const float yawRate = wrap(ry - s.lastRy) / std::fmax(dt, 1e-3f); s.lastRy = ry;
  s.yawRate = damp(s.yawRate, clampk(yawRate, -8, 8), 10, dt);
  const float hipYaw = wrap(s.footYaw - ry) * (1 - amt) + legYaw;
  const float stepLift = s.stepT > 0 ? std::sin((1 - s.stepT / 0.25f) * kPi) : 0.0f;
  s.phase += dt * (spd * (1.55f - cr * 0.35f) + stepLift * 6) * back;
  const float sw = std::sin(s.phase), cw = std::cos(s.phase), idle = (1 - amt) * (1 - dk);
  const float br = std::sin(s.t * 1.9f) * idle, shift = std::sin(s.t * 0.55f) * idle;
  const float stride = 0.62f * amt * (1 - cr * 0.4f);
  float h0 = -sw * stride, h1 = sw * stride;
  float k0 = (0.1f + std::fmax(0.0f, std::sin(s.phase + 1.3f)) * 1.0f) * amt + stepLift * 0.4f * (sw > 0 ? 1.0f : 0.0f);
  float k1 = (0.1f + std::fmax(0.0f, -std::sin(s.phase + 1.3f)) * 1.0f) * amt + stepLift * 0.4f * (sw > 0 ? 0.0f : 1.0f);
  k0 += 0.08f * idle + shift * 0.04f; k1 += 0.08f * idle - shift * 0.04f; h0 -= 0.04f * idle; h1 -= 0.04f * idle;
  h0 = h0 * (1 - ak) - 0.65f * ak; h1 = h1 * (1 - ak) - 0.2f * ak; k0 = k0 * (1 - ak) + 1.0f * ak; k1 = k1 * (1 - ak) + 0.55f * ak;
  // agachado: muslos adelante, rodillas flexionadas
  h0 = h0 * (1 - cr) + (-1.0f + h0 * 0.5f) * cr; h1 = h1 * (1 - cr) + (-1.0f + h1 * 0.5f) * cr;
  k0 = k0 * (1 - cr) + (1.65f + k0 * 0.3f) * cr; k1 = k1 * (1 - cr) + (1.65f + k1 * 0.3f) * cr;
  h0 -= ld * 0.45f; h1 -= ld * 0.45f; k0 += ld * 0.85f; k1 += ld * 0.85f;
  const float bk = buckle * (1 - topple);
  h0 += bk * -0.6f + topple * 0.1f; h1 += bk * 0.1f - topple * 0.15f; k0 += bk * 1.1f + topple * 0.15f; k1 += bk * 0.6f + topple * 0.3f;
  const float kneel = dead && fd == 0 ? sstep(dT, 0.15f, 0.6f) : 0.0f;  // sin sitio para caer: de rodillas
  h0 -= kneel * 0.7f; h1 -= kneel * 0.9f; k0 += kneel * 0.6f; k1 += kneel * 1.0f;
  const float hipZ0 = -side * 0.25f * std::fmax(0.0f, -sw) - 0.03f * idle, hipZ1 = -side * 0.25f * std::fmax(0.0f, sw) + 0.03f * idle;

  const float hipsY = 0.98f - std::fabs(cw) * 0.05f * amt - cr * 0.3f - ld * 0.14f + ak * 0.02f + br * 0.004f - bk * 0.32f - kneel * 0.3f;
  const float hipsX = shift * 0.018f + sw * 0.02f * amt;
  const float hipsRZ = -sw * 0.05f * amt - shift * 0.025f + clampk(-s.as * 0.012f, -0.12f, 0.12f);
  const float hipsRX = clampk(s.af * 0.008f, -0.1f, 0.12f) * (1 - cr);
  const float pitch = dead ? 0.0f : -st.pitchUp;  // la web: + = hacia abajo
  const float hit = s.hitK, kick = s.kick;
  const float torRY = -hipYaw + sw * 0.07f * amt * (1 - st.ads * 0.7f) + hit * hs * 0.12f * (1 - dk);
  const float torRX = pitch * 0.45f + 0.14f * amt * (back > 0 ? 1.0f : 0.3f) + 0.3f * cr + st.ads * 0.04f + br * 0.012f + ld * 0.16f + clampk(s.af * 0.012f, -0.12f, 0.18f) - kick * 0.05f - hit * 0.28f + bk * 0.35f;
  const float torRZ = std::sin(s.phase) * 0.035f * amt + clampk(s.as * 0.01f, -0.12f, 0.12f) + hit * hs * 0.14f;
  const float headRX = pitch * 0.35f - 0.06f * amt - 0.1f * cr - cw * 0.03f * amt - hit * 0.2f + bk * 0.3f;
  const float headRY = clampk(s.yawRate * 0.05f, -0.35f, 0.35f) * (1 - dk), headRZ = -torRZ * 0.6f + hit * hs * 0.15f;

  // --- cadena de huesos (Babylon)
  const float g = topple * topple * (fd == 0 ? 0.0f : 1.0f), bounce = topple >= 1 ? std::sin(std::fmin(1.0f, (dT - 0.67f) / 0.25f) * kPi) * 0.06f * std::exp(-(dT - 0.67f) * 4) : 0.0f;
  const float rootRX = dead ? (float)fd * (kPi / 2 - 0.08f) * g - (float)fd * bounce : 0.0f, rootRZ = dead ? st.fallRoll * g : 0.0f;
  const Vec3 pL{pos.x, pos.y + (dead ? 0.14f * g : 0.0f), -pos.z};
  const Mat4 Wroot = mul(mul(matT(pL), matR(rootRX, ry, rootRZ)), scaleM(0.94f));
  const Mat4 Whips = mul(Wroot, mul(matT(hipsX, hipsY, 0), matR(hipsRX, hipYaw, hipsRZ)));
  Mat4 breathe = Mat4::identity(); breathe.m[5] = 1 + br * 0.012f; breathe.m[10] = 1 + br * 0.008f;  // respiración
  const Mat4 Wtorso = mul(Whips, mul(mul(matT(0, 0.1f, 0), matR(torRX, torRY, torRZ)), breathe));
  const Mat4 Whead = mul(Wtorso, mul(matT(0, 0.82f, 0), matR(headRX, headRY, headRZ)));
  // separación de las caderas desde el modelo (soldado v3: 0,13; v2: 0,115)
  const int jhl = M.jointIndex("hip_L"), jhr = M.jointIndex("hip_R");
  const float hipX = jhr >= 0 ? M.joint[jhr].t.x : 0.115f, hipXL = jhl >= 0 ? M.joint[jhl].t.x : -0.115f;
  const Mat4 WhipL = mul(Whips, mul(matT(hipXL, -0.06f, 0), matR(h0, 0, hipZ0)));
  const Mat4 WkneeL = mul(WhipL, mul(matT(0, -0.44f, 0), matR(k0, 0, 0)));
  const Mat4 WhipR = mul(Whips, mul(matT(hipX, -0.06f, 0), matR(h1, 0, hipZ1)));
  const Mat4 WkneeR = mul(WhipR, mul(matT(0, -0.44f, 0), matR(k1, 0, 0)));

  // --- arma y brazos (espacio del torso)
  const char* style = styleOf(wkey ? wkey : "rifle");
  const float rk = st.reload > 0 ? std::fmin(1.0f, st.reload) : 0.0f;
  const RPose rp = reloadPose(style, rk);
  s.rBlend = damp(s.rBlend, rk > 0 ? 1.0f : 0.0f, 14, dt);
  const float rb = s.rBlend, flop = dk * 0.3f, bob = cw * 0.012f * amt, sway = sw * 0.015f * amt;
  s.anY = damp(s.anY, st.ads * 0.045f + rp.py * rb + br * 0.004f - flop * 0.1f - ld * 0.03f, 16, dt);
  s.anZ = damp(s.anZ, st.ads * 0.05f + rp.pz * rb - flop * 0.05f, 16, dt);
  const float wk = s.wallK;
  const float anY = s.anY + wk * 0.08f, anZ = s.anZ - kick * 0.035f - wk * 0.34f;
  const float anRX = pitch * 0.55f - st.ads * 0.05f + rp.ax * rb + br * 0.01f + flop * 0.9f - std::fabs(sw) * 0.03f * amt + 0.25f * amt * (1 - st.ads) * (st.speed > 5.5f ? 1.0f : 0.4f) * (1 - rb) - kick * 0.16f + ld * 0.08f + bob * 2 - wk * 1.05f * (1 - flop);
  const float anRY = rp.ay * rb + sway * 0.6f, anRZ = rp.az * rb + flop * 0.3f - torRZ * 0.5f - hit * hs * 0.1f;
  const Vec3 piv{0, 0.5f, 0};
  const Mat4 AN = mul(mul(matT(sway, anY, anZ), matT(piv)), mul(matR(anRX, anRY, anRZ), matT(piv * -1.0f)));
  const Vec3 Wp{0.13f, 0.37f, 0.2f};  // porte natural: arma al costado derecho y algo retrasada (la mano izq. llega sin cruzar el pecho)
  const Vec3 grip = wm ? wm->grip : Vec3{0, -0.12f, -0.12f}, fore = wm ? wm->fore : Vec3{0, -0.07f, 0.22f};
  const Vec3 wrist{0, -0.03f, -0.05f};
  const Vec3 laPos{-0.35f, 0.53f, 0};
  const Mat4 LA = mul(matT(laPos), matR(rp.lx * rb + flop * 0.6f, rp.ly * rb, rp.lz * rb - flop * 0.4f));
  const Vec3 rT = xf(AN, Wp + grip + wrist), lT = xf(AN, xf(LA, Wp + fore + wrist - laPos));
  const Vec3 SR{0.35f, 0.55f, 0}, SL{-0.35f, 0.55f, 0};
  Vec3 ER, TR, EL, TL;
  solveArm(SR, rT, 1, ER, TR);
  solveArm(SL, lT, -1, EL, TL);

  // --- matrices de mundo de cada articulación (modelo) y de piel: W * T(-reposo)
  Mat4 W[SoldierModel::kJoints];
  for (int i = 0; i < SoldierModel::kJoints; ++i) W[i] = Wroot;
  auto setW = [&](const char* n, const Mat4& m) { const int i = M.jointIndex(n); if (i >= 0) W[i] = m; };
  setW("root", Wroot); setW("hips", Whips); setW("torso", Wtorso); setW("head", Whead);
  setW("hip_L", WhipL); setW("knee_L", WkneeL); setW("hip_R", WhipR); setW("knee_R", WkneeR);
  for (int sd = 0; sd < 2; ++sd) {
    const Vec3 S = sd ? SL : SR, E = sd ? EL : ER, T = sd ? TL : TR;
    const Vec3 hint = sd ? Vec3{-0.5f, 1, 0} : Vec3{0.5f, 1, 0};
    Vec3 xa, ya, za, xb, yb, zb;
    basisFrom(S - E, hint, xa, ya, za);
    basisFrom(E - T, hint, xb, yb, zb);
    const char sfx = sd ? 'L' : 'R';
    char nm[24];
    std::snprintf(nm, sizeof nm, "shoulder_%c", sfx); setW(nm, mul(Wtorso, matT(S)));
    std::snprintf(nm, sizeof nm, "upperarm_%c", sfx); setW(nm, mul(Wtorso, matFrame(xa, ya, za, S)));
    std::snprintf(nm, sizeof nm, "forearm_%c", sfx); setW(nm, mul(Wtorso, matFrame(xb, yb, zb, E)));
    std::snprintf(nm, sizeof nm, "hand_%c", sfx); setW(nm, mul(Wtorso, matFrame(xb, yb, zb, T)));
  }
  const Mat4 Z = flipZ();
  for (int i = 0; i < M.jointCount; ++i) out.bones[i] = mul(Z, mul(W[i], matT(M.joint[i].world * -1.0f)));
  out.weapon = mul(Z, mul(mul(Wtorso, AN), matT(Wp)));
}

}  // namespace av
