// The engine for the browser: the same files as on the microcontroller.
#include "../host/baseline.h"
#include "edsp_spectrum.h"
#include "edsp_stream.h"
#define API extern "C" __attribute__((visibility("default")))
using namespace edsp;

namespace {
constexpr int kMax = 8192;
float in[kMax], out[kMax], ref[kMax];
uint32_t times[kMax], out_times[kMax];
uint8_t flags[kMax];
uint32_t counts[8];
float density[Spectrum::kMaxLength / 2 + 1];
double curve[512];
Sections sections;
Stream stream;
Spectrum spectrum;
StateVariable<double> exact;
baseline::TransferFunction<float> fraction;
baseline::Biquads16 biquads;
}  // namespace

API float* input() { return in; }
API uint32_t* clock() { return times; }
API uint32_t* out_clock() { return out_times; }
API float* output() { return out; }
API float* reference() { return ref; }
API uint8_t* marks() { return flags; }
API uint32_t* counters() { return counts; }
API float* spectrum_data() { return density; }
API double* response() { return curve; }

// kernel 0 float, 1 fixed point, 2 one fraction in float, 3 biquads with 16 bits.
// Returns the number of outputs or a negative error.
API int process(int kernel, int kind, int order, double fs, double f1, double f2, double notch, double full, int n) {
  Config c;
  c.fs = fs, c.kind = static_cast<Kind>(kind), c.order = order, c.f1 = f1, c.f2 = f2, c.notch = notch;
  c.full_scale = full, c.format = kernel == 1 ? Format::Fixed32 : Format::Float32;
  const DesignError e = stream.begin(c);
  if (e != DesignError::None) return -static_cast<int>(e);
  sections = stream.sections();
  if (n > kMax) return -99;
  int m = 0;
  if (kernel < 2) {
    Output o;
    for (int i = 0; i < n; ++i) {
      stream.push(times[i], in[i]);
      while (stream.pop(&o) && m < kMax) out[m] = o.value, flags[m] = o.flags, out_times[m] = o.time_us, ++m;
    }
  } else {
    fraction.design(sections), biquads.design(sections);
    for (; m < n; ++m) {
      out[m] = kernel == 2 ? fraction.process(in[m])
                           : static_cast<float>(biquads.process(to_q15(in[m] / full)) / 32768.0 * full);
      flags[m] = 0, out_times[m] = times[m];
    }
  }
  const Counters& k = stream.counters();
  const uint32_t v[8] = {k.accepted, k.filled, k.gaps, k.rejected, k.not_finite, k.clipped, k.overruns, stream.warm_up()};
  for (int i = 0; i < 8; ++i) counts[i] = v[i];
  return m;
}

// The same filter in double precision over n values of the input, started like the engine.
API void exact_filter(int n, int settled) {
  exact.design(sections);
  exact.reset(settled ? static_cast<double>(in[0]) : 0);
  for (int i = 0; i < n; ++i) ref[i] = static_cast<float>(exact.process(in[i]));
}
API int welch(int which, int length, double fs, int n) {
  if (!spectrum.begin(length, fs)) return 0;
  const float* x = which ? out : in;
  for (int i = 0; i < n; ++i) spectrum.add(x[i]);
  for (int i = 0; i < spectrum.bins(); ++i) density[i] = spectrum.density(i);
  return spectrum.averages();
}
API void gain_curve(double fs, int points, double f1, double f2) {
  for (int i = 0; i < points && i < 512; ++i) curve[i] = gain(sections, f1 + (f2 - f1) * i / (points - 1), fs);
}
