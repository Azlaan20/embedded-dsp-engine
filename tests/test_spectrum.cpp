#include <initializer_list>
#include <doctest.h>

#include <cmath>
#include <memory>

#include "edsp_spectrum.h"
using namespace edsp;

TEST_CASE("transform equals the sum it stands for") {
  constexpr int n = 32;
  float re[n], im[n], w[n], a[n], b[n];
  for (int i = 0; i < n; ++i) a[i] = re[i] = static_cast<float>((i * 13) % 7 - 3), b[i] = im[i] = static_cast<float>((i * 5) % 11 - 5);
  for (int k = 0; k < n / 2; ++k) w[2 * k] = static_cast<float>(std::cos(2 * kPi * k / n)), w[2 * k + 1] = static_cast<float>(std::sin(2 * kPi * k / n));
  fft(re, im, n, w, 1);
  for (int k = 0; k < n; ++k) {
    double x = 0, y = 0;
    for (int i = 0; i < n; ++i) {
      const double t = 2 * kPi * k * i / n;
      x += a[i] * std::cos(t) + b[i] * std::sin(t);
      y += b[i] * std::cos(t) - a[i] * std::sin(t);
    }
    CHECK(std::fabs(re[k] - x) < 1e-4);
    CHECK(std::fabs(im[k] - y) < 1e-4);
  }
}

TEST_CASE("the power of a sine is found at its frequency") {
  std::unique_ptr<Spectrum> s(new Spectrum);
  for (int length : {64, 256, 1024}) {
    REQUIRE(s->begin(length, 256));
    for (int i = 0; i < 4096; ++i) s->add(static_cast<float>(3 * std::sin(2 * kPi * 32 * i / 256)));
    CHECK(s->averages() == 2 * 4096 / length - 1);
    CHECK(s->frequency(s->peak(1, 128)) == 32);
    CHECK(s->band_power(20, 44.5) == doctest::Approx(4.5).epsilon(1e-3));
    CHECK(s->band_power(60, 120) < 1e-6f);
  }
}

TEST_CASE("the spectrum adds up to the power of the signal") {
  std::unique_ptr<Spectrum> s(new Spectrum);
  REQUIRE(s->begin(256, 250));
  uint32_t seed = 3;
  double p = 0;
  const int n = 100000;
  for (int i = 0; i < n; ++i) {
    seed = seed * 1664525u + 1013904223u;
    const float x = static_cast<float>(seed >> 8) / 8388608.0f - 1;
    p += x * x / n;
    s->add(x);
  }
  CHECK(s->band_power(0, 126) == doctest::Approx(p).epsilon(0.02));
}

TEST_CASE("spectrum: wrong lengths, no data, reset") {
  std::unique_ptr<Spectrum> s(new Spectrum);
  for (int n : {0, 16, 100, 2048, -64}) CHECK_FALSE(s->begin(n, 250));
  CHECK_FALSE(s->begin(256, 0));
  s->add(1);
  CHECK(s->averages() == 0);
  REQUIRE(s->begin(64, 250));
  CHECK(s->density(3) == 0);
  CHECK(s->density(-1) == 0);
  CHECK(s->peak(200, 300) == -1);
  for (int i = 0; i < 64; ++i) s->add(1);
  CHECK(s->averages() == 1);
  s->reset();
  CHECK(s->averages() == 0);
}

TEST_CASE("features of a known signal, and normalisation") {
  float x[1000];
  for (int i = 0; i < 1000; ++i) x[i] = 5 + 2 * std::sin(static_cast<float>(2 * kPi * 10 * (i + 0.5) / 1000));
  const Features f = features(x, 1000);
  CHECK(f.mean == doctest::Approx(5).epsilon(1e-4));
  CHECK(f.rms == doctest::Approx(std::sqrt(2)).epsilon(1e-4));
  CHECK(f.line_length == doctest::Approx(80).epsilon(0.01));
  CHECK(f.crossings == doctest::Approx(19));
  normalise(x, 1000);
  const Features g = features(x, 1000);
  CHECK(std::fabs(g.mean) < 1e-5);
  CHECK(g.rms == doctest::Approx(1).epsilon(1e-4));
  float same[50];
  for (float& v : same) v = 0.1f;
  normalise(same, 50);
  for (float v : same) CHECK(v == 0);
  CHECK(features(x, 0).rms == 0);
}
