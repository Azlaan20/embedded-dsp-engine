#include "edsp_stream.h"

namespace edsp {

DesignError Stream::begin(const Config& c) {
  ready_ = running_ = false;
  config_ = c;
  sections_ = Sections();
  counters_ = Counters();
  out_.clear();
  backwards_ = 0;
  if (!finite(c.fs) || c.fs < 1 || c.fs > 100000) return DesignError::SampleRate;
  if (!finite(c.full_scale) || c.full_scale <= 0) return DesignError::Gain;
  if (c.max_fill < 0 || c.max_fill > kMaxFill) return DesignError::Space;
  if (!(c.tolerance > 0 && c.tolerance < 0.5)) return DesignError::SampleRate;
  DesignError e = DesignError::None;
  if (c.notch != 0) e = add_notch(c.notch, c.notch_q, c.fs, &sections_);
  if (e == DesignError::None && c.filter) e = butterworth(c.kind, c.order, c.fs, c.f1, c.f2, &sections_);
  if (e != DesignError::None) return e;
  float_.design(sections_);
  fixed_.design(sections_);
  warm_up_ = sections_.count ? static_cast<uint32_t>(settling_samples(sections_, 0.01)) : 0;
  period_ = static_cast<int32_t>(256e6 / c.fs + 0.5);
  slack_ = static_cast<int32_t>(c.tolerance * period_);
  to_fixed_ = static_cast<float>(2147483648.0 / c.full_scale);
  to_value_ = static_cast<float>(c.full_scale / 2147483648.0);
  ready_ = true;
  return e;
}

float Stream::limit(float value) const {
  const float top = static_cast<float>(config_.full_scale);
  return value > top ? top : (value < -top ? -top : value);
}

int32_t Stream::fixed(float value) const {
  const float v = value * to_fixed_;
  return v >= 2147483520.0f ? INT32_MAX : (v <= -2147483648.0f ? INT32_MIN : static_cast<int32_t>(v));
}

void Stream::start(uint32_t time_us, float value) {
  value = limit(value);
  if (config_.format == Format::Float32)
    float_.reset(value);
  else
    fixed_.reset(fixed(value));
  settle_ = warm_up_;
  expected_ = period_;
  running_ = true;
  backwards_ = 0;
  step(time_us, value, kNewStart);
}

void Stream::step(uint32_t time_us, float value, uint8_t flags) {
  value = limit(value);
  if (value == limit(INFINITY) || value == limit(-INFINITY)) {
    flags |= kClipped;
    ++counters_.clipped;
  }
  if (settle_) {
    --settle_;
    flags |= kWarmUp;
  }
  const float y = config_.format == Format::Float32
                      ? float_.process(value)
                      : static_cast<float>(fixed_.process(fixed(value))) * to_value_;
  if (!out_.push({time_us, y, flags})) ++counters_.overruns;
  last_ = time_us;
  value_ = value;
}

PushResult Stream::push(uint32_t time_us, float value) {
  if (!ready_) return PushResult::NotReady;
  if (!(value - value == 0.0f)) {  // the time stamp of the next good sample shows how many are missing
    ++counters_.not_finite;
    return PushResult::Rejected;
  }
  if (!running_) {
    ++counters_.accepted;
    start(time_us, value);
    return PushResult::Ok;
  }
  // The difference is right over the overflow of the clock. More than half of the range means backwards.
  const int32_t since = static_cast<int32_t>(time_us - last_);
  int64_t error = static_cast<int64_t>(since) * 256 - expected_;
  if (error < -slack_) {  // twice the same, too early or backwards
    ++counters_.rejected;
    if (++backwards_ < 8) return PushResult::Rejected;
    ++counters_.gaps;     // eight in a row: the clock was set back, begin again
    ++counters_.accepted;
    start(time_us, value);
    return PushResult::Ok;
  }
  int64_t missing = 0;
  if (error > slack_) {
    missing = (error + period_ / 2) / period_;
    error -= missing * period_;
    if (missing > config_.max_fill) {
      ++counters_.gaps;
      ++counters_.accepted;
      start(time_us, value);
      return PushResult::Ok;
    }
    if (error > slack_ || error < -slack_) {  // between two places
      ++counters_.rejected;
      return PushResult::Rejected;
    }
  }
  backwards_ = 0;
  ++counters_.accepted;
  const uint32_t from = last_;
  const float before = value_;
  const int32_t parts = static_cast<int32_t>(missing) + 1;
  for (int32_t i = 1; i < parts; ++i) {
    ++counters_.filled;
    step(from + static_cast<uint32_t>(since / parts * i),
         before + (limit(value) - before) * static_cast<float>(i) / static_cast<float>(parts), kFilled);
  }
  step(time_us, value, 0);
  // A late time stamp makes the next distance shorter. The rest of 1/16 follows a clock that drifts.
  expected_ = period_ - static_cast<int32_t>(error - error / 16);
  return PushResult::Ok;
}

}  // namespace edsp
