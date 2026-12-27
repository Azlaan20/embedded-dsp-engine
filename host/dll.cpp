// C interface for the Python evaluation. Signals are arrays of double, filters start at rest.
#include <chrono>

#include "baseline.h"
#include "edsp_spectrum.h"
#include "edsp_stream.h"
#ifdef _WIN32
#define API extern "C" __declspec(dllexport)
#else
#define API extern "C" __attribute__((visibility("default")))
#endif
using namespace edsp;

API int design(int kind, int order, double fs, double f1, double f2, double notch, double q, double* sos) {
  Sections s;
  DesignError e = notch > 0 ? add_notch(notch, q, fs, &s) : DesignError::None;
  if (e == DesignError::None && order > 0) e = butterworth(static_cast<Kind>(kind), order, fs, f1, f2, &s);
  if (e != DesignError::None) return -static_cast<int>(e);
  for (int i = 0; i < s.count; ++i) {
    const Section& c = s.s[i];
    const double v[6] = {c.b0, c.b1, c.b2, 1, c.a1, c.a2};
    for (int k = 0; k < 6; ++k) sos[6 * i + k] = v[k];
  }
  return s.count;
}
API long settling(int kind, int order, double fs, double f1, double f2, double notch, double q, double share) {
  Sections s;
  if (notch > 0) add_notch(notch, q, fs, &s);
  if (order > 0) butterworth(static_cast<Kind>(kind), order, fs, f1, f2, &s);
  return settling_samples(s, share);
}

// kernel 0 engine float, 1 engine fixed, 2 engine double, 3 one fraction float, 4 biquads float,
// 5 biquads 16 bit, 6 one fraction double. The input has to stay inside -1 to 1.
API int filter(int kernel, int kind, int order, double fs, double f1, double f2, double notch, double q,
               const double* x, double* y, int n) {
  Sections s;
  DesignError e = notch > 0 ? add_notch(notch, q, fs, &s) : DesignError::None;
  if (e == DesignError::None && order > 0) e = butterworth(static_cast<Kind>(kind), order, fs, f1, f2, &s);
  if (e != DesignError::None) return -static_cast<int>(e);
#define RUN(Type, In, back)                                     \
  {                                                             \
    static Type f;                                              \
    f.design(s);                                                \
    for (int i = 0; i < n; ++i) y[i] = f.process(In(x[i])) back; \
  }
  switch (kernel) {
    case 0: RUN(StateVariable<float>, static_cast<float>, ) break;
    case 1: RUN(FixedCascade, to_q31, / 2147483648.0) break;
    case 2: RUN(StateVariable<double>, , ) break;
    case 3: RUN(baseline::TransferFunction<float>, static_cast<float>, ) break;
    case 4: RUN(baseline::Biquads<float>, static_cast<float>, ) break;
    case 5: RUN(baseline::Biquads16, to_q15, / 32768.0) break;
    case 6: RUN(baseline::TransferFunction<double>, , ) break;
    default: return -99;
  }
  return 0;
}

API int fir_filter(int kernel, int kind, int taps, double att, double fs, double f1, double f2, double* h,
                   const double* x, double* y, int n) {
  const DesignError e = fir(static_cast<Kind>(kind), taps, att, fs, f1, f2, h);
  if (e != DesignError::None) return -static_cast<int>(e);
  static FirFloat<kMaxTaps> a;
  static FirQ15<kMaxTaps> b;
  a.design(h, taps);
  b.design(h, taps);
  for (int i = 0; i < n; ++i)
    y[i] = kernel == 0 ? a.process(static_cast<float>(x[i])) : b.process(to_q15(x[i])) / 32768.0;
  return 0;
}

// Returns the number of outputs. counters: accepted filled gaps rejected not_finite clipped overruns warm_up
API int stream(int format, int kind, int order, double fs, double f1, double f2, double notch, double q,
               double full, int max_fill, const uint32_t* t, const double* x, int n, uint32_t* to, double* y,
               uint8_t* flags, uint32_t* counters) {
  static Stream s;
  Config c;
  c.format = static_cast<Format>(format), c.kind = static_cast<Kind>(kind), c.order = order, c.fs = fs;
  c.f1 = f1, c.f2 = f2, c.notch = notch, c.notch_q = q, c.full_scale = full, c.max_fill = max_fill;
  c.filter = order > 0;
  const DesignError e = s.begin(c);
  if (e != DesignError::None) return -static_cast<int>(e);
  int m = 0;
  Output o;
  for (int i = 0; i < n; ++i) {
    s.push(t[i], static_cast<float>(x[i]));
    while (s.pop(&o)) to[m] = o.time_us, y[m] = o.value, flags[m++] = o.flags;
  }
  const Counters& k = s.counters();
  const uint32_t v[8] = {k.accepted, k.filled, k.gaps, k.rejected, k.not_finite, k.clipped, k.overruns, s.warm_up()};
  for (int i = 0; i < 8; ++i) counters[i] = v[i];
  return m;
}

API int welch(int length, double fs, const double* x, int n, double* density) {
  static Spectrum s;
  if (!s.begin(length, fs)) return -1;
  for (int i = 0; i < n; ++i) s.add(static_cast<float>(x[i]));
  for (int k = 0; k < s.bins(); ++k) density[k] = s.density(k);
  return s.averages();
}

// Nanoseconds per sample on this computer
API double speed(int format, int n) {
  static Stream s;
  Config c;
  c.format = static_cast<Format>(format);
  s.begin(c);
  Output o;
  float sum = 0;
  const auto a = std::chrono::steady_clock::now();
  for (int i = 0; i < n; ++i) {
    s.push(static_cast<uint32_t>(i) * 4000u, static_cast<float>((i * 7919) % 201 - 100));
    while (s.pop(&o)) sum += o.value;
  }
  const std::chrono::duration<double, std::nano> d = std::chrono::steady_clock::now() - a;
  return sum == 12345.0f ? 0 : d.count() / n;
}
