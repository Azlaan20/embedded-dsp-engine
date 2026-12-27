#include "edsp_spectrum.h"

namespace edsp {

void fft(float* re, float* im, int n, const float* w, int stride) {
  for (int i = 1, j = 0; i < n; ++i) {
    int bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) {
      const float a = re[i], b = im[i];
      re[i] = re[j], im[i] = im[j];
      re[j] = a, im[j] = b;
    }
  }
  for (int size = 2; size <= n; size *= 2) {
    const int half = size / 2, jump = 2 * stride * (n / size);
    for (int k = 0; k < half; ++k) {
      const float c = w[k * jump], s = w[k * jump + 1];
      for (int i = k; i < n; i += size) {
        const int j = i + half;
        const float a = re[j] * c + im[j] * s, b = im[j] * c - re[j] * s;
        re[j] = re[i] - a, im[j] = im[i] - b;
        re[i] += a, im[i] += b;
      }
    }
  }
}

bool Spectrum::begin(int length, double fs) {
  length_ = 0;
  if (length < 32 || length > kMaxLength || (length & (length - 1)) || !finite(fs) || fs <= 0) return false;
  length_ = length;
  fs_ = fs;
  for (int k = 0; k < length / 2; ++k) {
    w_[2 * k] = static_cast<float>(cosine(2 * kPi * k / length));
    w_[2 * k + 1] = static_cast<float>(sine(2 * kPi * k / length));
  }
  double sum = 0;
  for (int i = 0; i <= length / 2; ++i) {
    const double h = 0.5 - 0.5 * cosine(2 * kPi * i / length);
    window_[i] = static_cast<float>(h);
    sum += (i == 0 || i == length / 2 ? 1 : 2) * h * h;
  }
  scale_ = static_cast<float>(1 / (fs * sum));
  reset();
  return true;
}

void Spectrum::reset() {
  at_ = averages_ = 0;
  for (float& s : sum_) s = 0;
}

void Spectrum::add(float x) {
  if (!length_) return;
  x_[at_++] = x;
  if (at_ < length_) return;
  segment();
  at_ = length_ / 2;
  for (int i = 0; i < at_; ++i) x_[i] = x_[i + at_];
}

void Spectrum::segment() {
  // A real signal of n values as n / 2 complex ones, separated again afterwards
  const int n = length_, m = n / 2;
  for (int i = 0; i < m; ++i) {
    re_[i] = x_[2 * i] * window_[2 * i <= m ? 2 * i : n - 2 * i];
    im_[i] = x_[2 * i + 1] * window_[2 * i + 1 <= m ? 2 * i + 1 : n - 2 * i - 1];
  }
  fft(re_, im_, m, w_, 2);
  for (int k = 0; k <= m; ++k) {
    const int a = k == m ? 0 : k, b = k == 0 || k == m ? 0 : m - k;
    const float er = 0.5f * (re_[a] + re_[b]), ei = 0.5f * (im_[a] - im_[b]);
    const float dr = 0.5f * (im_[a] + im_[b]), di = -0.5f * (re_[a] - re_[b]);
    const float c = k == m ? -1.0f : w_[2 * k], s = k == m ? 0.0f : w_[2 * k + 1];
    const float r = er + c * dr + s * di, i = ei + c * di - s * dr;
    sum_[k] += (r * r + i * i) * (k == 0 || k == m ? 1.0f : 2.0f);
  }
  ++averages_;
}

float Spectrum::density(int bin) const {
  return averages_ && bin >= 0 && bin < bins() ? sum_[bin] * scale_ / static_cast<float>(averages_) : 0.0f;
}

float Spectrum::band_power(double f1, double f2) const {
  float s = 0;
  for (int k = 0; k < bins(); ++k)
    if (frequency(k) >= f1 && frequency(k) < f2) s += density(k);
  return s * static_cast<float>(fs_ / length_);
}

int Spectrum::peak(double f1, double f2) const {
  int best = -1;
  for (int k = 0; k < bins(); ++k)
    if (frequency(k) >= f1 && frequency(k) < f2 && (best < 0 || sum_[k] > sum_[best])) best = k;
  return best;
}

Features features(const float* x, int n) {
  Features f = {0, 0, 0, 0};
  if (n < 1) return f;
  for (int i = 0; i < n; ++i) f.mean += x[i];
  f.mean /= static_cast<float>(n);
  for (int i = 0; i < n; ++i) {
    const float d = x[i] - f.mean;
    f.rms += d * d;
    if (i) {
      f.line_length += fabsf(x[i] - x[i - 1]);
      f.crossings += (d >= 0) != (x[i - 1] - f.mean >= 0);
    }
  }
  f.rms = sqrtf(f.rms / static_cast<float>(n));
  return f;
}

void normalise(float* x, int n) {
  const Features f = features(x, n);
  // Rounding leaves a tiny spread in a constant window
  const float least = 1e-6f * (fabsf(f.mean) + 1e-30f);
  for (int i = 0; i < n; ++i) x[i] = f.rms > least ? (x[i] - f.mean) / f.rms : 0.0f;
}

}  // namespace edsp
