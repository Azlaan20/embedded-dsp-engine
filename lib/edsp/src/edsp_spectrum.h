// Power spectrum by the method of Welch: Hann window, half overlap. Float, for chips with an FPU.
#pragma once
#include "edsp_num.h"

namespace edsp {

// Transform in place of n complex values, n is a power of two. w holds pairs of cos and sin of
// 2 pi k / (n * stride).
void fft(float* re, float* im, int n, const float* w, int stride);

class Spectrum {
 public:
  static constexpr int kMaxLength = 1024;
  bool begin(int length, double fs);   // 32 to 1024, power of two
  void reset();
  void add(float x);
  int averages() const { return averages_; }
  int bins() const { return length_ / 2 + 1; }
  double frequency(int bin) const { return bin * fs_ / length_; }
  float density(int bin) const;        // units^2 / Hz
  float band_power(double f1, double f2) const;  // units^2, frequencies f1 <= f < f2
  int peak(double f1, double f2) const;          // loudest bin

 private:
  void segment();
  int length_ = 0, at_ = 0, averages_ = 0;
  double fs_ = 1;
  float scale_ = 0;
  float x_[kMaxLength], re_[kMaxLength / 2], im_[kMaxLength / 2];
  float w_[kMaxLength], window_[kMaxLength / 2 + 1];
  float sum_[kMaxLength / 2 + 1];
};

// Values that describe a window of samples
struct Features {
  float mean;
  float rms;          // without the mean
  float line_length;  // sum of the steps between neighbours
  float crossings;    // changes of side of the mean
};
Features features(const float* x, int n);
// Mean 0 and standard deviation 1. A window without any change becomes zero.
void normalise(float* x, int n);

}  // namespace edsp
