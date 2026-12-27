// Filter design: Butterworth low-pass, high-pass and band-pass, notch, and linear-phase FIR filters.
// Runs once at the start, in double precision. No heap.
#pragma once
#include "edsp_num.h"

namespace edsp {

constexpr int kMaxSections = 8;
constexpr int kMaxTaps = 255;

enum class Kind : uint8_t { LowPass, HighPass, BandPass };
enum class DesignError : uint8_t { None, SampleRate, Frequency, Order, Quality, Unstable, Gain, Space };

// One second-order section, in both forms that the filters use.
struct Section {
  // H(z) = (b0 + b1/z + b2/z^2) / (1 + a1/z + a2/z^2)
  double b0, b1, b2, a1, a2;
  // The same as a state variable filter: g = tan(pi f / fs), damping k, output m0 x + m1 band + m2 low
  double g, k, m0, m1, m2;
};

struct Sections {
  int count = 0;
  Section s[kMaxSections];
};

// f2 is only used for the band-pass. The order counts as in SciPy: a band-pass of order n has 2 n poles.
DesignError butterworth(Kind kind, int order, double fs, double f1, double f2, Sections* out);
DesignError add_notch(double f, double q, double fs, Sections* out);
DesignError check(const Sections& s);  // finite, stable, and no stage louder than the headroom

// Kaiser window. The number of taps has to be odd.
DesignError fir(Kind kind, int taps, double attenuation_db, double fs, double f1, double f2, double* out);

// |H| at a frequency, from the coefficients.
double gain(const Sections& s, double f, double fs);
// Samples until the slowest part of the transient has fallen to the given share.
long settling_samples(const Sections& s, double share);

}  // namespace edsp
