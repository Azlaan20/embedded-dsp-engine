#include "edsp_design.h"

namespace edsp {
namespace {

struct Complex {
  double re, im;
};
Complex root(Complex z) {  // square root with positive real part
  const double r = sqrt(z.re * z.re + z.im * z.im);
  Complex w = {sqrt((r + z.re) / 2), sqrt((r - z.re) / 2)};
  if (z.im < 0) w.im = -w.im;
  return w;
}

// Section with s^2 + k w s + w^2 below, and n2 s^2 + n1 w s + n0 w^2 above. w is the warped frequency.
Section section(double w, double k, double n2, double n1, double n0) {
  Section s;
  s.g = w;
  s.k = k;
  s.m0 = n2;
  s.m1 = n1 - k * n2;
  s.m2 = n0 - n2;
  const double d = 1 / (1 + k * w + w * w);
  s.b0 = (n2 + n1 * w + n0 * w * w) * d;
  s.b1 = 2 * (n0 * w * w - n2) * d;
  s.b2 = (n2 - n1 * w + n0 * w * w) * d;
  s.a1 = 2 * (w * w - 1) * d;
  s.a2 = (1 - k * w + w * w) * d;
  return s;
}

// Frequency as a share of the sample rate, from g = tan(pi f)
double angle_of(double g) {
  double lo = 0, hi = 0.5;
  for (int i = 0; i < 50; ++i) {
    const double m = (lo + hi) / 2;
    (tangent(kPi * m) < g ? lo : hi) = m;
  }
  return (lo + hi) / 2;
}

bool frequency_ok(double f, double fs) { return finite(f) && f > 0 && f < fs / 2; }

}  // namespace

DesignError butterworth(Kind kind, int order, double fs, double f1, double f2, Sections* out) {
  if (!finite(fs) || fs <= 0) return DesignError::SampleRate;
  if (!frequency_ok(f1, fs)) return DesignError::Frequency;
  const bool band = kind == Kind::BandPass;
  if (band && (!frequency_ok(f2, fs) || f2 <= f1)) return DesignError::Frequency;
  if (order < 1 || order > 2 * kMaxSections || (!band && order % 2 != 0)) return DesignError::Order;
  if (band && order % 2 != 0) return DesignError::Order;
  if (out->count + (band ? order : order / 2) > kMaxSections) return DesignError::Space;

  const double w1 = tangent(kPi * f1 / fs);
  if (!band) {
    for (int i = 0; i < order / 2; ++i) {
      const double k = 2 * sine(kPi * (2 * i + 1) / (2.0 * order));
      out->s[out->count++] = kind == Kind::LowPass ? section(w1, k, 0, 0, 1) : section(w1, k, 1, 0, 0);
    }
    return check(*out);
  }

  // Every pole pair of the low-pass becomes two pairs, one near each edge.
  const double w2 = tangent(kPi * f2 / fs);
  const double width = w2 - w1, square = w1 * w2;
  for (int i = 0; i < order / 2; ++i) {
    const double t = kPi * (2 * i + 1) / (2.0 * order);
    const Complex p = {-sine(t) * width / 2, cosine(t) * width / 2};
    const Complex d = root({p.re * p.re - p.im * p.im - square, 2 * p.re * p.im});
    const Complex poles[2] = {{p.re + d.re, p.im + d.im}, {p.re - d.re, p.im - d.im}};
    double w[2], k[2];
    for (int j = 0; j < 2; ++j) {
      w[j] = sqrt(poles[j].re * poles[j].re + poles[j].im * poles[j].im);
      k[j] = -2 * poles[j].re / w[j];
    }
    const int lo = w[0] < w[1] ? 0 : 1, hi = 1 - lo;
    if (width > w[hi] / 2) {
      // Wide band: a high-pass and a low-pass. As two band-passes one of them would be very loud.
      out->s[out->count++] = section(w[lo], k[lo], 1, 0, 0);
      out->s[out->count++] = section(w[hi], k[hi], 0, 0, width * width / (w[hi] * w[hi]));
    } else {
      out->s[out->count++] = section(w[lo], k[lo], 0, width / w[lo], 0);
      out->s[out->count++] = section(w[hi], k[hi], 0, width / w[hi], 0);
    }
  }
  return check(*out);
}

DesignError add_notch(double f, double q, double fs, Sections* out) {
  if (!finite(fs) || fs <= 0) return DesignError::SampleRate;
  if (!frequency_ok(f, fs)) return DesignError::Frequency;
  if (!finite(q) || q < 0.5 || q > 200) return DesignError::Quality;
  if (out->count >= kMaxSections) return DesignError::Space;
  // The bandwidth f / q is set on the digital side, as in SciPy's iirnotch.
  const double w = tangent(kPi * f / fs);
  const double k = tangent(kPi * f / q / fs) * (1 + w * w) / w;
  out->s[out->count++] = section(w, k, 1, 0, 1);
  return check(*out);
}

double gain(const Sections& s, double f, double fs) {
  // On the warped axis, so that nothing cancels at low frequencies
  const double v = tangent(kPi * f / fs);
  double g = 1;
  for (int i = 0; i < s.count; ++i) {
    const Section& c = s.s[i];
    const double n2 = c.m0, n1 = c.m1 + c.k * c.m0, n0 = c.m2 + c.m0;
    const double w = c.g;
    const double nr = n0 * w * w - n2 * v * v, ni = n1 * w * v;
    const double dr = w * w - v * v, di = c.k * w * v;
    g *= sqrt((nr * nr + ni * ni) / (dr * dr + di * di));
  }
  return g;
}

DesignError check(const Sections& s) {
  for (int i = 0; i < s.count; ++i) {
    const Section& c = s.s[i];
    const double all[] = {c.b0, c.b1, c.b2, c.a1, c.a2, c.g, c.k, c.m0, c.m1, c.m2};
    for (double v : all)
      if (!finite(v)) return DesignError::Unstable;
    if (!(c.a2 < 1 && c.a2 > -1 && (c.a1 < 0 ? -c.a1 : c.a1) < 1 + c.a2)) return DesignError::Unstable;
    if (!(c.g > 0 && c.k > 0)) return DesignError::Unstable;
    // Limits of the fixed-point filter, see FixedCascade::process
    if (fabs(c.b0) >= 2 || fabs(c.b1) >= 2 || fabs(c.b2) >= 2) return DesignError::Gain;
    if (fabs(c.b0) + fabs(c.b1) + fabs(c.b2) > 4.9) return DesignError::Gain;
  }
  // Loudest frequency after every stage. The fixed-point filter has room for a factor of 8.
  Sections part;
  for (int i = 0; i < s.count; ++i) {
    part.s[part.count++] = s.s[i];
    for (int j = 0; j <= i; ++j) {
      const double f = angle_of(s.s[j].g);
      if (gain(part, f, 1) > 8) return DesignError::Gain;
    }
  }
  return DesignError::None;
}

long settling_samples(const Sections& s, double share) {
  double slowest = 0;
  for (int i = 0; i < s.count; ++i) {
    const Section& c = s.s[i];
    // Slowest pole in the s plane, then its radius in the z plane
    const double d = c.k * c.k / 4 - 1;
    const double re = -c.g * (d > 0 ? c.k / 2 - sqrt(d) : c.k / 2);
    const double im = d > 0 ? 0 : c.g * sqrt(-d);
    const double r2 = ((1 + re) * (1 + re) + im * im) / ((1 - re) * (1 - re) + im * im);
    if (r2 > slowest) slowest = r2;
  }
  return slowest > 0 ? static_cast<long>(ceil(2 * log(share) / log(slowest))) : 1;
}

DesignError fir(Kind kind, int taps, double attenuation_db, double fs, double f1, double f2, double* out) {
  if (!finite(fs) || fs <= 0) return DesignError::SampleRate;
  if (!frequency_ok(f1, fs)) return DesignError::Frequency;
  const bool band = kind == Kind::BandPass;
  if (band && (!frequency_ok(f2, fs) || f2 <= f1)) return DesignError::Frequency;
  if (taps < 3 || taps > kMaxTaps || taps % 2 == 0) return DesignError::Order;
  if (!(attenuation_db >= 21 && attenuation_db <= 120)) return DesignError::Quality;

  const double a = attenuation_db;
  const double beta = a > 50 ? 0.1102 * (a - 8.7) : 0.5842 * pow(a - 21, 0.4) + 0.07886 * (a - 21);
  const int m = taps / 2;
  auto bessel = [](double x) {
    double t = 1, s = 1;
    for (int k = 1; k < 60; ++k) {
      t *= (x / 2 / k) * (x / 2 / k);
      s += t;
    }
    return s;
  };
  // sin(2 pi f n) with the angle brought to 0 to pi
  auto sine_turns = [](double turns) {
    turns -= floor(turns);
    return turns > 0.5 ? -sine(2 * kPi * (turns - 0.5)) : sine(2 * kPi * turns);
  };
  auto low = [&](double f, int n) { return n == 0 ? 2 * f / fs : sine_turns(f / fs * n) / (kPi * n); };
  double sum = 0;
  const double centre = kind == Kind::LowPass ? 0 : (band ? (f1 + f2) / 2 / fs : 0.5);
  for (int i = 0; i < taps; ++i) {
    const int n = i > m ? i - m : m - i;
    double h = kind == Kind::LowPass ? low(f1, n) : (band ? low(f2, n) - low(f1, n) : (n == 0) - low(f1, n));
    const double x = static_cast<double>(n) / m;
    h *= bessel(beta * sqrt(1 - x * x)) / bessel(beta);
    out[i] = h;
    sum += h * sine_turns(centre * n + 0.25);
  }
  for (int i = 0; i < taps; ++i) out[i] /= sum;
  return DesignError::None;
}

}  // namespace edsp
