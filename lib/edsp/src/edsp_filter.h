// The filters. All take one sample and give one sample, so any block size gives the same result.
#pragma once
#include "edsp_design.h"

namespace edsp {

// Cascade of state variable filters, for float or double. Each section keeps two integrator states.
// The coefficients stay exact when the corner is far below the sample rate, where 1 + a1 + a2 of a
// normal biquad is the small difference of large numbers.
template <class T>
class StateVariable {
 public:
  void design(const Sections& s) {
    count_ = s.count;
    for (int i = 0; i < count_; ++i) {
      const Section& c = s.s[i];
      const double d = 1 / (1 + c.g * (c.g + c.k));
      c_[i] = {static_cast<T>(d), static_cast<T>(c.g * d), static_cast<T>(c.g * c.g * d),
               static_cast<T>(c.m0), static_cast<T>(c.m1), static_cast<T>(c.m2)};
    }
    reset(0);
  }
  // State as if the input had been x for ever: no jump at the start.
  void reset(T x) {
    for (int i = 0; i < count_; ++i) {
      z_[i] = {T(0), x};
      x = (c_[i].m0 + c_[i].m2) * x;
    }
  }
  T process(T x) {
    for (int i = 0; i < count_; ++i) {
      const C& c = c_[i];
      Z& z = z_[i];
      const T v3 = x - z.low;
      const T v1 = c.a1 * z.band + c.a2 * v3;
      const T v2 = z.low + c.a2 * z.band + c.a3 * v3;
      z.band = T(2) * v1 - z.band;
      z.low = T(2) * v2 - z.low;
      x = c.m0 * x + c.m1 * v1 + c.m2 * v2;
    }
    return x;
  }

 private:
  struct C {
    T a1, a2, a3, m0, m1, m2;
  };
  struct Z {
    T band, low;
  };
  C c_[kMaxSections];
  Z z_[kMaxSections];
  int count_ = 0;
};

// Fixed-point cascade: 32-bit samples, coefficients with 30 bits after the point, 64-bit sum.
// The bits that are cut off are added again to the next sample (error feedback), which keeps the
// rounding noise away from low frequencies. The input is divided by 16 as headroom for the stages.
class FixedCascade {
 public:
  void design(const Sections& s);
  void reset(int32_t x);
  int32_t process(int32_t x);        // Q31 in, Q31 out, saturated
  uint32_t saturations() const { return saturations_; }

 private:
  static constexpr int kHeadroom = 4;
  static constexpr int64_t kStageTop = (int64_t(1) << 30) - 1;  // 8 times the largest input
  struct C {
    int32_t b0, b1, b2, a1, a2;
  };
  struct Z {
    int32_t x1, x2, y1, y2;
    int32_t rest;
  };
  int32_t limit(int64_t v, int64_t top) {
    if (v >= -top - 1 && v <= top) return static_cast<int32_t>(v);
    ++saturations_;
    return static_cast<int32_t>(v < 0 ? -top - 1 : top);
  }
  C c_[kMaxSections];
  Z z_[kMaxSections];
  double dc_[kMaxSections];
  int count_ = 0;
  uint32_t saturations_ = 0;
};

// FIR filter over a circular buffer.
template <int N>
class FirFloat {
 public:
  void design(const double* h, int taps) {
    taps_ = taps;
    for (int i = 0; i < taps; ++i) h_[i] = static_cast<float>(h[i]);
    reset(0);
  }
  void reset(float x) {
    for (int i = 0; i < taps_; ++i) z_[i] = x;
    at_ = 0;
  }
  float process(float x) {
    z_[at_] = x;
    at_ = at_ + 1 == taps_ ? 0 : at_ + 1;
    float s = 0;
    const int first = taps_ - at_;  // oldest sample at at_, the filter is symmetric
    for (int i = 0; i < first; ++i) s += h_[i] * z_[at_ + i];
    for (int i = first; i < taps_; ++i) s += h_[i] * z_[i - first];
    return s;
  }

 private:
  float h_[N], z_[N];
  int taps_ = 0, at_ = 0;
};

// 16-bit samples and coefficients, 64-bit sum. The coefficients are scaled to use the 16 bits.
template <int N>
class FirQ15 {
 public:
  void design(const double* h, int taps) {
    taps_ = taps;
    double top = 0;
    for (int i = 0; i < taps; ++i) top = h[i] > top ? h[i] : (-h[i] > top ? -h[i] : top);
    shift_ = 0;
    double scale = 1;
    while (shift_ < 14 && top * scale * 2 < 0.99) {
      scale *= 2;
      ++shift_;
    }
    for (int i = 0; i < taps; ++i) h_[i] = to_q15(h[i] * scale);
    reset(0);
  }
  void reset(int16_t x) {
    for (int i = 0; i < taps_; ++i) z_[i] = x;
    at_ = 0;
  }
  int16_t process(int16_t x) {
    z_[at_] = x;
    at_ = at_ + 1 == taps_ ? 0 : at_ + 1;
    int64_t s = 0;
    const int first = taps_ - at_;
    for (int i = 0; i < first; ++i) s += static_cast<int32_t>(h_[i]) * z_[at_ + i];
    for (int i = first; i < taps_; ++i) s += static_cast<int32_t>(h_[i]) * z_[i - first];
    const int bits = 15 + shift_;
    return saturate16(saturate32((s + (int64_t(1) << (bits - 1))) >> bits));
  }

 private:
  int16_t h_[N], z_[N];
  int taps_ = 0, at_ = 0, shift_ = 0;
};

}  // namespace edsp
