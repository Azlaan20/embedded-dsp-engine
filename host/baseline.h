// What the engine is compared with: the textbook forms.
#pragma once
#include "edsp_filter.h"

namespace baseline {

// One fraction with all poles, as from iirfilter(output="ba"), direct form II transposed.
template <class T>
class TransferFunction {
 public:
  void design(const edsp::Sections& s) {
    double b[2 * edsp::kMaxSections + 1] = {1}, a[2 * edsp::kMaxSections + 1] = {1};
    n_ = 2 * s.count;
    for (int i = 0; i < s.count; ++i) {
      const edsp::Section& c = s.s[i];
      for (int k = 2 * i + 2; k >= 0; --k) {
        b[k] = c.b0 * b[k] + (k > 0 ? c.b1 * b[k - 1] : 0) + (k > 1 ? c.b2 * b[k - 2] : 0);
        a[k] = a[k] + (k > 0 ? c.a1 * a[k - 1] : 0) + (k > 1 ? c.a2 * a[k - 2] : 0);
      }
    }
    for (int k = 0; k <= n_; ++k) b_[k] = static_cast<T>(b[k]), a_[k] = static_cast<T>(a[k]), z_[k] = 0;
  }
  T process(T x) {
    const T y = b_[0] * x + z_[0];
    for (int k = 1; k <= n_; ++k) z_[k - 1] = b_[k] * x - a_[k] * y + (k < n_ ? z_[k] : T(0));
    return y;
  }

 private:
  T b_[2 * edsp::kMaxSections + 1], a_[2 * edsp::kMaxSections + 1], z_[2 * edsp::kMaxSections + 1];
  int n_ = 0;
};

// Cascade of biquads, direct form II transposed.
template <class T>
class Biquads {
 public:
  void design(const edsp::Sections& s) {
    n_ = s.count;
    for (int i = 0; i < n_; ++i) {
      const edsp::Section& c = s.s[i];
      c_[i] = {static_cast<T>(c.b0), static_cast<T>(c.b1), static_cast<T>(c.b2), static_cast<T>(c.a1),
               static_cast<T>(c.a2), 0, 0};
    }
  }
  T process(T x) {
    for (int i = 0; i < n_; ++i) {
      C& c = c_[i];
      const T y = c.b0 * x + c.z1;
      c.z1 = c.b1 * x - c.a1 * y + c.z2;
      c.z2 = c.b2 * x - c.a2 * y;
      x = y;
    }
    return x;
  }

 private:
  struct C {
    T b0, b1, b2, a1, a2, z1, z2;
  };
  C c_[edsp::kMaxSections];
  int n_ = 0;
};

// 16-bit biquads: coefficients with 14 bits after the point, result cut off.
class Biquads16 {
 public:
  void design(const edsp::Sections& s) {
    n_ = s.count;
    for (int i = 0; i < n_; ++i) {
      const edsp::Section& c = s.s[i];
      const double v[5] = {c.b0, c.b1, c.b2, c.a1, c.a2};
      for (int k = 0; k < 5; ++k) c_[i].c[k] = edsp::to_q15(v[k] / 2);
      c_[i].x1 = c_[i].x2 = c_[i].y1 = c_[i].y2 = 0;
    }
  }
  int16_t process(int16_t x) {
    for (int i = 0; i < n_; ++i) {
      C& c = c_[i];
      int64_t s = static_cast<int32_t>(c.c[0]) * x;
      s += static_cast<int32_t>(c.c[1]) * c.x1;
      s += static_cast<int32_t>(c.c[2]) * c.x2;
      s -= static_cast<int32_t>(c.c[3]) * c.y1;
      s -= static_cast<int32_t>(c.c[4]) * c.y2;
      c.x2 = c.x1, c.x1 = x, c.y2 = c.y1;
      x = edsp::saturate16(edsp::saturate32(s >> 14));
      c.y1 = x;
    }
    return x;
  }

 private:
  struct C {
    int16_t c[5];
    int16_t x1, x2, y1, y2;
  };
  C c_[edsp::kMaxSections];
  int n_ = 0;
};

}  // namespace baseline
