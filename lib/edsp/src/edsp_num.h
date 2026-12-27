// Number helpers. Sine and tangent are written out, so that every compiler, the microcontroller and the
// browser calculate exactly the same coefficients.
#pragma once
#include <math.h>
#include <stdint.h>

namespace edsp {

constexpr double kPi = 3.14159265358979323846;

// For 0 <= x <= pi. Error below 1e-15.
inline double cosine(double x) {
  const bool flip = x > kPi / 2;
  if (flip) x = kPi - x;
  const double q = x * x;
  double t = 1.0, s = 1.0;
  for (int k = 1; k <= 13; ++k) {
    t *= -q / ((2.0 * k - 1.0) * (2.0 * k));
    s += t;
  }
  return flip ? -s : s;
}
inline double sine(double x) {
  if (x > kPi / 2) x = kPi - x;
  const double q = x * x;
  double t = x, s = x;
  for (int k = 1; k <= 13; ++k) {
    t *= -q / ((2.0 * k) * (2.0 * k + 1.0));
    s += t;
  }
  return s;
}
inline double tangent(double x) { return sine(x) / cosine(x); }

inline bool finite(double x) { return x - x == 0.0; }

// Fixed point. Every conversion saturates, nothing wraps around.
inline int32_t saturate32(int64_t v) {
  return v > INT32_MAX ? INT32_MAX : (v < INT32_MIN ? INT32_MIN : static_cast<int32_t>(v));
}
inline int16_t saturate16(int32_t v) {
  return v > INT16_MAX ? INT16_MAX : (v < INT16_MIN ? INT16_MIN : static_cast<int16_t>(v));
}
// x in -1 to 1. Rounds to the nearest step.
inline int32_t to_q31(double x) {
  const double v = x * 2147483648.0;
  if (v >= 2147483647.0) return INT32_MAX;
  if (v <= -2147483648.0) return INT32_MIN;
  return static_cast<int32_t>(v < 0 ? v - 0.5 : v + 0.5);
}
inline int16_t to_q15(double x) {
  const double v = x * 32768.0;
  if (v >= 32767.0) return INT16_MAX;
  if (v <= -32768.0) return INT16_MIN;
  return static_cast<int16_t>(v < 0 ? v - 0.5 : v + 0.5);
}

}  // namespace edsp
