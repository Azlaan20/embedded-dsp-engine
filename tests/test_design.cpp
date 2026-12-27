#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest.h>

#include <cmath>

#include "edsp_design.h"
using namespace edsp;

static double db(double g) { return 20 * std::log10(g); }

TEST_CASE("sine and cosine agree with the standard library") {
  for (int i = 0; i <= 1000; ++i) {
    const double x = kPi * i / 1000;
    CHECK(std::fabs(sine(x) - std::sin(x)) < 1e-15);
    CHECK(std::fabs(cosine(x) - std::cos(x)) < 1e-15);
  }
}

TEST_CASE("Butterworth: -3 dB at the corner, flat in the pass band, 6 dB per octave and order") {
  for (int order : {2, 4, 8}) {
    Sections low, high;
    REQUIRE(butterworth(Kind::LowPass, order, 1000, 20, 0, &low) == DesignError::None);
    REQUIRE(butterworth(Kind::HighPass, order, 1000, 20, 0, &high) == DesignError::None);
    CHECK(db(gain(low, 20, 1000)) == doctest::Approx(-3.0103).epsilon(1e-4));
    CHECK(db(gain(high, 20, 1000)) == doctest::Approx(-3.0103).epsilon(1e-4));
    CHECK(gain(low, 0.01, 1000) == doctest::Approx(1).epsilon(1e-6));
    CHECK(gain(high, 490, 1000) == doctest::Approx(1).epsilon(1e-6));
    CHECK(db(gain(low, 40, 1000)) < -6.0 * order);
    CHECK(db(gain(high, 10, 1000)) < -6.0 * order);
  }
}

TEST_CASE("band-pass: both edges at -3 dB, wide and narrow") {
  const double edges[][2] = {{0.5, 40}, {8, 12}, {0.5, 4}, {49, 51}, {1, 110}};
  for (auto& e : edges)
    for (int order : {2, 4}) {
      Sections s;
      REQUIRE(butterworth(Kind::BandPass, order, 250, e[0], e[1], &s) == DesignError::None);
      CHECK(s.count == order);
      CHECK(db(gain(s, e[0], 250)) == doctest::Approx(-3.0103).epsilon(1e-4));
      CHECK(db(gain(s, e[1], 250)) == doctest::Approx(-3.0103).epsilon(1e-4));
    }
}

TEST_CASE("notch: nothing left in the middle, -3 dB at the edges of f / Q") {
  Sections s;
  REQUIRE(add_notch(50, 25, 500, &s) == DesignError::None);
  CHECK(gain(s, 50, 500) < 1e-6);
  CHECK(gain(s, 10, 500) == doctest::Approx(1).epsilon(2e-3));
  double lo = 40, hi = 50;
  for (int i = 0; i < 60; ++i) (gain(s, (lo + hi) / 2, 500) > std::sqrt(0.5) ? lo : hi) = (lo + hi) / 2;
  double lo2 = 50, hi2 = 60;
  for (int i = 0; i < 60; ++i) (gain(s, (lo2 + hi2) / 2, 500) < std::sqrt(0.5) ? lo2 : hi2) = (lo2 + hi2) / 2;
  CHECK(hi2 - lo == doctest::Approx(2).epsilon(1e-3));
}

TEST_CASE("the two forms of a section have the same frequency response") {
  Sections s;
  REQUIRE(butterworth(Kind::BandPass, 4, 250, 0.5, 40, &s) == DesignError::None);
  for (double f : {0.3, 1.0, 10.0, 60.0, 120.0}) {
    const double w = 2 * kPi * f / 250;
    double g = 1;
    for (int i = 0; i < s.count; ++i) {
      const Section& c = s.s[i];
      const double nr = c.b0 + c.b1 * std::cos(w) + c.b2 * std::cos(2 * w), ni = c.b1 * std::sin(w) + c.b2 * std::sin(2 * w);
      const double dr = 1 + c.a1 * std::cos(w) + c.a2 * std::cos(2 * w), di = c.a1 * std::sin(w) + c.a2 * std::sin(2 * w);
      g *= std::sqrt((nr * nr + ni * ni) / (dr * dr + di * di));
    }
    CHECK(gain(s, f, 250) == doctest::Approx(g).epsilon(1e-9));
  }
}

TEST_CASE("wrong settings are refused") {
  Sections s;
  const double nan = std::nan(""), inf = HUGE_VAL;
  CHECK(butterworth(Kind::LowPass, 4, 0, 10, 0, &s) == DesignError::SampleRate);
  CHECK(butterworth(Kind::LowPass, 4, nan, 10, 0, &s) == DesignError::SampleRate);
  CHECK(butterworth(Kind::LowPass, 4, inf, 10, 0, &s) == DesignError::SampleRate);
  CHECK(butterworth(Kind::LowPass, 4, 100, 50, 0, &s) == DesignError::Frequency);
  CHECK(butterworth(Kind::LowPass, 4, 100, -1, 0, &s) == DesignError::Frequency);
  CHECK(butterworth(Kind::BandPass, 4, 100, 20, 10, &s) == DesignError::Frequency);
  CHECK(butterworth(Kind::LowPass, 3, 100, 10, 0, &s) == DesignError::Order);
  CHECK(butterworth(Kind::LowPass, 0, 100, 10, 0, &s) == DesignError::Order);
  CHECK(butterworth(Kind::BandPass, 10, 100, 10, 20, &s) == DesignError::Space);
  CHECK(add_notch(50, 30, 90, &s) == DesignError::Frequency);
  CHECK(add_notch(50, 0, 500, &s) == DesignError::Quality);
  CHECK(add_notch(50, nan, 500, &s) == DesignError::Quality);
  CHECK(s.count == 0);
}

TEST_CASE("coefficients that are unstable or not finite are refused") {
  Sections s;
  REQUIRE(butterworth(Kind::LowPass, 2, 100, 10, 0, &s) == DesignError::None);
  Sections t = s;
  t.s[0].a2 = 1.01;
  CHECK(check(t) == DesignError::Unstable);
  t = s;
  t.s[0].a1 = -2.1;
  CHECK(check(t) == DesignError::Unstable);
  t = s;
  t.s[0].b1 = std::nan("");
  CHECK(check(t) == DesignError::Unstable);
  t = s;
  t.s[0].b0 = 2.5;
  CHECK(check(t) == DesignError::Gain);
  t = s;
  t.s[0].m2 = 20;
  CHECK(check(t) == DesignError::Gain);
}

TEST_CASE("settling time matches the transient") {
  Sections s;
  REQUIRE(butterworth(Kind::LowPass, 2, 1000, 5, 0, &s) == DesignError::None);
  // exp(-2 pi 5 sin(45 deg) t) = 0.01
  CHECK(settling_samples(s, 0.01) == doctest::Approx(207).epsilon(0.02));
}

TEST_CASE("FIR: linear phase, gain 1 and the attenuation asked for") {
  double h[101];
  REQUIRE(fir(Kind::BandPass, 101, 60, 250, 20, 60, h) == DesignError::None);
  for (int i = 0; i < 50; ++i) CHECK(h[i] == h[100 - i]);
  auto g = [&](double f) {
    double re = 0;
    for (int i = 0; i < 101; ++i) re += h[i] * std::cos(2 * kPi * f / 250 * (i - 50));
    return std::fabs(re);
  };
  CHECK(g(40) == doctest::Approx(1).epsilon(1e-9));
  for (double f = 27; f <= 53; f += 0.5) CHECK(std::fabs(db(g(f))) < 0.03);
  for (double f = 0; f <= 125; f += 0.5)
    if (f <= 14 || f >= 66) CHECK(db(g(f)) < -58);
  CHECK(fir(Kind::LowPass, 100, 60, 250, 20, 0, h) == DesignError::Order);
  CHECK(fir(Kind::LowPass, 257, 60, 250, 20, 0, h) == DesignError::Order);
  CHECK(fir(Kind::LowPass, 101, 10, 250, 20, 0, h) == DesignError::Quality);
  CHECK(fir(Kind::LowPass, 101, 60, 250, 130, 0, h) == DesignError::Frequency);
  CHECK(fir(Kind::BandPass, 101, 60, 250, 60, 20, h) == DesignError::Frequency);
  CHECK(fir(Kind::LowPass, 101, 60, -1, 20, 0, h) == DesignError::SampleRate);
}
