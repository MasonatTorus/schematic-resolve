// Small numeric helpers shared by the core. Formulas mirror the prototype
// (prototype/engine.js) bit-for-bit where layout values must match it.
#pragma once
#include <algorithm>
#include <cmath>

namespace sr {

constexpr double kPi = 3.14159265358979323846;

struct Vec2 {
  double x = 0, y = 0;
};

inline double clamp01(double v) { return std::max(0.0, std::min(1.0, v)); }
inline double clampd(double v, double a, double b) { return std::max(a, std::min(b, v)); }
inline double lerp(double a, double b, double t) { return a + (b - a) * t; }

// smoothstep on [0,1] (prototype `smooth`).
inline double smooth01(double t) {
  t = clamp01(t);
  return t * t * (3 - 2 * t);
}

// Back-ease with overshoot c = 1.9 (prototype `eback`).
inline double easeBack(double t) {
  t = clamp01(t);
  const double c = 1.9;
  return 1 + (c + 1) * std::pow(t - 1, 3) + c * std::pow(t - 1, 2);
}

// JavaScript Math.round: halves round toward +infinity.
inline double jsRound(double v) { return std::floor(v + 0.5); }

}  // namespace sr
