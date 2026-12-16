// Matemáticas mínimas: vectores y matrices 4x4 (columna-mayor, como OpenGL). Mundo: derecho, +Y arriba, -Z adelante (glTF).
#pragma once
#include <cmath>

namespace av {

constexpr float kPi = 3.14159265358979f;
constexpr float kDeg = kPi / 180.0f;

struct Vec3 {
  float x = 0, y = 0, z = 0;
  Vec3() = default;
  constexpr Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
  Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
  Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
  Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
  Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
  Vec3& operator-=(const Vec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
};

inline float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(const Vec3& a, const Vec3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float length(const Vec3& a) { return std::sqrt(dot(a, a)); }
inline Vec3 normalize(const Vec3& a) { float l = length(a); return l > 1e-12f ? a * (1.0f / l) : Vec3{0, 0, 0}; }
inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

struct Mat4 {
  float m[16];  // m[col*4 + row]
  static Mat4 identity() { Mat4 r{}; r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1; return r; }
};

inline Mat4 mul(const Mat4& a, const Mat4& b) {
  Mat4 r;
  for (int c = 0; c < 4; ++c)
    for (int rr = 0; rr < 4; ++rr) {
      float s = 0;
      for (int k = 0; k < 4; ++k) s += a.m[k * 4 + rr] * b.m[c * 4 + k];
      r.m[c * 4 + rr] = s;
    }
  return r;
}

/// Proyección en perspectiva (fov vertical en radianes), profundidad -1..1 de OpenGL.
inline Mat4 perspective(float fovY, float aspect, float zn, float zf) {
  Mat4 r{};
  float f = 1.0f / std::tan(fovY * 0.5f);
  r.m[0] = f / aspect; r.m[5] = f;
  r.m[10] = (zf + zn) / (zn - zf); r.m[11] = -1;
  r.m[14] = 2 * zf * zn / (zn - zf);
  return r;
}

/// Vista de un jugador: ojo, yaw (giro a la izquierda positivo) y pitch (mirar arriba positivo).
inline Vec3 forwardFromAngles(float yaw, float pitch) {
  float cp = std::cos(pitch);
  return {-std::sin(yaw) * cp, std::sin(pitch), -std::cos(yaw) * cp};
}

inline Mat4 viewFromAngles(const Vec3& eye, float yaw, float pitch) {
  Vec3 f = forwardFromAngles(yaw, pitch);
  Vec3 s = normalize(cross(f, Vec3{0, 1, 0}));
  Vec3 u = cross(s, f);
  Mat4 r = Mat4::identity();
  r.m[0] = s.x; r.m[4] = s.y; r.m[8] = s.z;
  r.m[1] = u.x; r.m[5] = u.y; r.m[9] = u.z;
  r.m[2] = -f.x; r.m[6] = -f.y; r.m[10] = -f.z;
  r.m[12] = -dot(s, eye); r.m[13] = -dot(u, eye); r.m[14] = dot(f, eye);
  return r;
}

}  // namespace av
