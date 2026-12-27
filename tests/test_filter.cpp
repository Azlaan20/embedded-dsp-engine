#include <doctest.h>

#include <cmath>
#include <vector>

#include "edsp_filter.h"
using namespace edsp;

static Sections band(double fs = 250, double f1 = 0.5, double f2 = 40, double notch = 50) {
  Sections s;
  REQUIRE(add_notch(notch, 30, fs, &s) == DesignError::None);
  REQUIRE(butterworth(Kind::BandPass, 4, fs, f1, f2, &s) == DesignError::None);
  return s;
}
static uint32_t seed = 1;
static double noise() {
  seed = seed * 1664525u + 1013904223u;
  return (seed >> 8) / 8388608.0 - 1;
}

TEST_CASE("impulse response of the state variable filter equals the difference equation") {
  const Sections s = band();
  StateVariable<double> f;
  f.design(s);
  std::vector<double> z(static_cast<size_t>(2 * s.count), 0.0);
  for (int n = 0; n < 2000; ++n) {
    double x = n == 0, y = f.process(x);
    for (int i = 0; i < s.count; ++i) {
      const Section& c = s.s[i];
      double* w = &z[static_cast<size_t>(2 * i)];
      const double v = c.b0 * x + w[0];
      w[0] = c.b1 * x - c.a1 * v + w[1];
      w[1] = c.b2 * x - c.a2 * v;
      x = v;
    }
    CHECK(std::fabs(y - x) < 1e-12);
  }
}

TEST_CASE("float and fixed point follow double precision") {
  const Sections s = band();
  StateVariable<double> d;
  StateVariable<float> f;
  FixedCascade q;
  d.design(s), f.design(s), q.design(s);
  double ef = 0, eq = 0, p = 0;
  for (int i = 0; i < 50000; ++i) {
    const double x = 0.4 * noise() + 0.3 * std::sin(i * 0.2);
    const double y = d.process(x);
    ef += std::pow(f.process(static_cast<float>(x)) - y, 2);
    eq += std::pow(q.process(to_q31(x)) / 2147483648.0 - y, 2);
    p += y * y;
  }
  CHECK(10 * std::log10(ef / p) < -110);
  CHECK(10 * std::log10(eq / p) < -110);
  CHECK(q.saturations() == 0);
}

TEST_CASE("step response of a high-pass goes back to zero, of a low-pass to the step") {
  Sections h, l;
  REQUIRE(butterworth(Kind::HighPass, 4, 250, 1, 0, &h) == DesignError::None);
  REQUIRE(butterworth(Kind::LowPass, 4, 250, 1, 0, &l) == DesignError::None);
  StateVariable<float> a, b;
  FixedCascade c, d;
  a.design(h), b.design(l), c.design(h), d.design(l);
  float ya = 0, yb = 0;
  int32_t yc = 0, yd = 0;
  for (int i = 0; i < 5000; ++i) ya = a.process(0.5f), yb = b.process(0.5f), yc = c.process(1 << 30), yd = d.process(1 << 30);
  CHECK(std::fabs(ya) < 1e-6f);
  CHECK(yb == doctest::Approx(0.5).epsilon(1e-6));
  CHECK(std::abs(yc) < 1000);
  CHECK(yd / 2147483648.0 == doctest::Approx(0.5).epsilon(1e-6));
}

TEST_CASE("reset: starts settled, and gives the same output again") {
  const Sections s = band();
  StateVariable<float> f;
  FixedCascade q;
  f.design(s), q.design(s);
  f.reset(0.7f), q.reset(to_q31(0.7));
  for (int i = 0; i < 2000; ++i) {
    CHECK(std::fabs(f.process(0.7f)) < 1e-5f);
    CHECK(std::fabs(q.process(to_q31(0.7)) / 2147483648.0) < 1e-5);
  }
  auto run = [&] {
    f.reset(0), q.reset(0), seed = 5;
    std::vector<double> y;
    for (int i = 0; i < 500; ++i) {
      const double x = 0.5 * noise();
      y.push_back(f.process(static_cast<float>(x)));
      y.push_back(q.process(to_q31(x)));
    }
    return y;
  };
  CHECK(run() == run());
}

TEST_CASE("fixed point: too large values saturate and do not wrap around") {
  CHECK(saturate32(int64_t(1) << 40) == INT32_MAX);
  CHECK(saturate32(-(int64_t(1) << 40)) == INT32_MIN);
  CHECK(saturate16(40000) == 32767);
  CHECK(saturate16(-40000) == -32768);
  CHECK(to_q31(1.0) == INT32_MAX);
  CHECK(to_q31(-1.0) == INT32_MIN);
  CHECK(to_q31(7.0) == INT32_MAX);
  CHECK(to_q15(1.0) == 32767);
  CHECK(to_q15(-3.0) == -32768);
  CHECK(to_q31(0.5) == 1 << 30);

  // A square wave at the end of the range overshoots
  Sections s;
  REQUIRE(butterworth(Kind::LowPass, 4, 250, 20, 0, &s) == DesignError::None);
  FixedCascade q;
  q.design(s);
  int32_t top = 0, bottom = 0;
  for (int i = 0; i < 1000; ++i) {
    const int32_t y = q.process(i / 25 % 2 ? INT32_MAX : INT32_MIN);
    top = y > top ? y : top;
    bottom = y < bottom ? y : bottom;
  }
  CHECK(top == INT32_MAX);
  CHECK(bottom == INT32_MIN);
  CHECK(q.saturations() > 0);
}

TEST_CASE("fixed point: no oscillation is left when the input stops") {
  const Sections s = band();
  FixedCascade q;
  q.design(s);
  for (int i = 0; i < 5000; ++i) q.process(to_q31(0.9 * noise()));
  for (int i = 0; i < 20000; ++i) q.process(0);
  int32_t most = 0;
  for (int i = 0; i < 1000; ++i) most = std::max(most, std::abs(q.process(0)));
  CHECK(most <= 4096);  // 2 parts in a million of the range
}

TEST_CASE("one million samples: no drift against double precision") {
  const Sections s = band(500, 0.5, 100, 60);
  StateVariable<double> d;
  StateVariable<float> f;
  FixedCascade q;
  d.design(s), f.design(s), q.design(s);
  double ef = 0, eq = 0;
  for (int i = 0; i < 1000000; ++i) {
    const double x = 0.5 * noise() + 0.3, y = d.process(x);
    const double a = std::fabs(f.process(static_cast<float>(x)) - y), b = std::fabs(q.process(to_q31(x)) / 2147483648.0 - y);
    if (i > 990000) ef = std::max(ef, a), eq = std::max(eq, b);
  }
  CHECK(ef < 1e-5);
  CHECK(eq < 1e-5);
}

TEST_CASE("FIR: impulse gives the coefficients, also after the buffer has gone round") {
  double h[31];
  REQUIRE(fir(Kind::LowPass, 31, 50, 250, 30, 0, h) == DesignError::None);
  FirFloat<31> f;
  FirQ15<31> q;
  f.design(h, 31), q.design(h, 31);
  for (int turn = 0; turn < 3; ++turn) {
    for (int i = 0; i < 31 + 7; ++i) {
      const float y = f.process(i == 0 ? 1.0f : 0.0f);
      const int16_t r = q.process(i == 0 ? 32767 : 0);
      CHECK(y == (i < 31 ? static_cast<float>(h[i]) : 0.0f));
      CHECK(std::fabs(r / 32768.0 - (i < 31 ? h[i] : 0)) < 5e-5);
    }
  }
  f.reset(0.5f);
  q.reset(16384);
  CHECK(f.process(0.5f) == doctest::Approx(0.5).epsilon(1e-6));
  CHECK(std::abs(q.process(16384) - 16384) <= 2);
}

TEST_CASE("FIR in 16 bits saturates") {
  double h[5];
  REQUIRE(fir(Kind::HighPass, 5, 30, 100, 20, 0, h) == DesignError::None);
  FirQ15<5> q;
  q.design(h, 5);
  double sum = 0;
  int16_t y = 0;
  for (double v : h) sum += std::fabs(v);
  for (int i = 0; i < 5; ++i) y = q.process(h[4 - i] < 0 ? -32768 : 32767);
  CHECK(sum > 1.05);
  CHECK(y == 32767);
}
