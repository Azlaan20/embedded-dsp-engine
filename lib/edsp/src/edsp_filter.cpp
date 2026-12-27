#include "edsp_filter.h"

namespace edsp {

static int32_t q30(double x) {
  const double v = x * 1073741824.0;
  return static_cast<int32_t>(v < 0 ? v - 0.5 : v + 0.5);
}

void FixedCascade::design(const Sections& s) {
  count_ = s.count;
  for (int i = 0; i < count_; ++i) {
    const Section& c = s.s[i];
    c_[i] = {q30(c.b0), q30(c.b1), q30(c.b2), q30(c.a1), q30(c.a2)};
    dc_[i] = c.m0 + c.m2;
  }
  saturations_ = 0;
  reset(0);
}

void FixedCascade::reset(int32_t x) {
  double v = static_cast<double>(x >> kHeadroom);
  for (int i = 0; i < count_; ++i) {
    const int32_t in = static_cast<int32_t>(v);
    v *= dc_[i];
    const int32_t out = static_cast<int32_t>(v);
    z_[i] = {in, in, out, out, 0};
  }
}

int32_t FixedCascade::process(int32_t x) {
  x >>= kHeadroom;
  for (int i = 0; i < count_; ++i) {
    const C& c = c_[i];
    Z& z = z_[i];
    // Samples stay below 2^30. check() keeps |b0| + |b1| + |b2| below 4.9 and |a1| + |a2| below 3, both
    // times 2^30, so the sum stays below 2^63.
    int64_t s = z.rest;
    s += static_cast<int64_t>(c.b0) * x;
    s += static_cast<int64_t>(c.b1) * z.x1;
    s += static_cast<int64_t>(c.b2) * z.x2;
    s -= static_cast<int64_t>(c.a1) * z.y1;
    s -= static_cast<int64_t>(c.a2) * z.y2;
    const int64_t y = s >> 30;
    z.rest = static_cast<int32_t>(s - y * (int64_t(1) << 30));
    z.x2 = z.x1;
    z.x1 = x;
    z.y2 = z.y1;
    x = limit(y, kStageTop);
    z.y1 = x;
  }
  return limit(static_cast<int64_t>(x) * (1 << kHeadroom), INT32_MAX);
}

}  // namespace edsp
