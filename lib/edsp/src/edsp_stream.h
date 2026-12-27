// Samples with time stamps in, filtered samples with flags out. All memory is fixed.
#pragma once
#include "edsp_filter.h"

namespace edsp {

// For one writer and one reader, for example an interrupt and the main loop. N is a power of two.
template <class T, uint32_t N>
class Ring {
  static_assert(N >= 2 && (N & (N - 1)) == 0, "N has to be a power of two");

 public:
  bool push(const T& v) {
    if (size() == N) return false;
    data_[head_ & (N - 1)] = v;
    head_ = head_ + 1;
    return true;
  }
  bool pop(T* v) {
    if (size() == 0) return false;
    *v = data_[tail_ & (N - 1)];
    tail_ = tail_ + 1;
    return true;
  }
  uint32_t size() const { return head_ - tail_; }  // also right when the counters run over
  void clear() { tail_ = head_; }

 private:
  T data_[N] = {};
  volatile uint32_t head_ = 0, tail_ = 0;
};

enum class Format : uint8_t { Float32, Fixed32 };

struct Config {
  double fs = 250;              // samples per second
  Format format = Format::Float32;
  double full_scale = 1000;     // largest input value, also the end of the fixed-point range
  bool filter = true;
  Kind kind = Kind::BandPass;
  int order = 4;
  double f1 = 0.5, f2 = 40;
  double notch = 50;            // 0: none
  double notch_q = 30;
  int max_fill = 4;             // missing samples that are filled by a straight line
  double tolerance = 0.4;       // largest error of a time stamp, in sample distances
};

enum Flag : uint8_t {
  kFilled = 1,     // the sample was missing and is estimated
  kWarmUp = 2,     // the filter still settles after a start or a long gap
  kClipped = 4,    // the input was at the end of the range
  kNewStart = 8    // first sample after a start or a long gap
};

struct Output {
  uint32_t time_us;
  float value;
  uint8_t flags;
};

struct Counters {
  uint32_t accepted = 0, filled = 0, gaps = 0, rejected = 0, not_finite = 0, clipped = 0, overruns = 0;
};

enum class PushResult : uint8_t { Ok, Rejected, NotReady };

class Stream {
 public:
  static constexpr uint32_t kBuffer = 256;
  static constexpr int kMaxFill = 16;

  DesignError begin(const Config& c);
  // time_us may run over after 71 minutes. A value that is not finite counts as missing.
  PushResult push(uint32_t time_us, float value);
  bool pop(Output* out) { return out_.pop(out); }
  uint32_t waiting() const { return out_.size(); }

  const Counters& counters() const { return counters_; }
  const Sections& sections() const { return sections_; }
  uint32_t warm_up() const { return warm_up_; }

 private:
  void start(uint32_t time_us, float value);
  float limit(float value) const;
  int32_t fixed(float value) const;
  void step(uint32_t time_us, float value, uint8_t flags);

  Config config_;
  Sections sections_;
  StateVariable<float> float_;
  FixedCascade fixed_;
  Ring<Output, kBuffer> out_;
  Counters counters_;
  bool ready_ = false, running_ = false;
  float to_fixed_ = 1, to_value_ = 1;
  // Times in 1/256 us, so that no double is needed for each sample
  int32_t period_ = 0, slack_ = 0, expected_ = 0;  // expected_: from last_ to the next sample
  uint32_t last_ = 0;                     // time stamp of the last accepted sample
  float value_ = 0;
  uint32_t warm_up_ = 0, settle_ = 0;
  uint8_t backwards_ = 0;
};

}  // namespace edsp
