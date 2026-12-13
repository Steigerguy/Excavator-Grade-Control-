// Small 3-vector helper. Pure C++, no Arduino dependency.
#pragma once
#include <math.h>

namespace grade {

struct Vec3 {
  float x = 0, y = 0, z = 0;
  Vec3() = default;
  Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}

  Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
  Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
  Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
  Vec3 operator-() const { return {-x, -y, -z}; }

  float dot(const Vec3& o) const { return x * o.x + y * o.y + z * o.z; }
  Vec3 cross(const Vec3& o) const {
    return {y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x};
  }
  float norm() const { return sqrtf(dot(*this)); }
  Vec3 normalized() const {
    float n = norm();
    return n > 1e-9f ? (*this) * (1.0f / n) : Vec3(0, 0, 0);
  }
};

// Rotate v about unit axis k by angle a (radians), Rodrigues' formula.
inline Vec3 rotateAbout(const Vec3& v, const Vec3& k, float a) {
  float c = cosf(a), s = sinf(a);
  return v * c + k.cross(v) * s + k * (k.dot(v) * (1.0f - c));
}

constexpr float kDeg = 3.14159265358979f / 180.0f;
constexpr float kRad = 180.0f / 3.14159265358979f;

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

// Wrap an angle in radians to (-pi, pi].
inline float wrapPi(float a) {
  while (a > 3.14159265358979f) a -= 6.28318530717959f;
  while (a <= -3.14159265358979f) a += 6.28318530717959f;
  return a;
}

}  // namespace grade
