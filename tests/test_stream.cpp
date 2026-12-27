#include <doctest.h>

#include <cmath>
#include <memory>
#include <vector>

#include "edsp_stream.h"
using namespace edsp;

namespace {
struct Bench {
  std::unique_ptr<Stream> s{new Stream};
  Config c;
  uint32_t t = 0;
  std::vector<Output> out;
  explicit Bench(Format f = Format::Float32) {
    c.fs = 250;
    c.format = f;
    REQUIRE(s->begin(c) == DesignError::None);
  }
  PushResult push(uint32_t time, float v) {
    const PushResult r = s->push(time, v);
    Output o;
    while (s->pop(&o)) out.push_back(o);
    t = time;
    return r;
  }
  void run(int n) {
    for (int i = 0; i < n; ++i) push(t + 4000, 50 * std::sin(static_cast<float>(i) * 0.25f));
  }
};
}  // namespace

TEST_CASE("ring buffer: order, full, empty, and running over the end") {
  Ring<int, 4> r;
  int v = 0, next = 0, in = 0;
  CHECK_FALSE(r.pop(&v));
  for (int turn = 0; turn < 50; ++turn) {
    for (int i = 0; i < 3; ++i) CHECK(r.push(in++));
    for (int i = 0; i < 3; ++i) {
      CHECK(r.pop(&v));
      CHECK(v == next++);
    }
  }
  for (int i = 0; i < 4; ++i) CHECK(r.push(i));
  CHECK_FALSE(r.push(9));
  CHECK(r.size() == 4);
  CHECK(r.pop(&v));
  CHECK(v == 0);
  r.clear();
  CHECK(r.size() == 0);
}

TEST_CASE("the result does not depend on the block size") {
  for (Format f : {Format::Float32, Format::Fixed32}) {
    std::vector<std::vector<float>> all;
    for (int block : {1, 7, 64, 256}) {
      Stream s;
      Config c;
      c.format = f;
      REQUIRE(s.begin(c) == DesignError::None);
      std::vector<float> y;
      Output o;
      for (int i = 0; i < 2000;) {
        for (int k = 0; k < block && i < 2000; ++k, ++i) s.push(static_cast<uint32_t>(i) * 4000u, static_cast<float>((i * 7919) % 201 - 100));
        while (s.pop(&o)) y.push_back(o.value);
      }
      all.push_back(y);
    }
    CHECK(all[0].size() == 2000);
    for (auto& y : all) CHECK(y == all[0]);
  }
}

TEST_CASE("missing samples: a short gap is filled with a straight line") {
  Bench b;
  b.run(100);
  b.out.clear();
  b.push(b.t + 4 * 4000, 10);
  REQUIRE(b.out.size() == 4);
  for (int i = 0; i < 3; ++i) CHECK((b.out[static_cast<size_t>(i)].flags & kFilled) != 0);
  CHECK((b.out[3].flags & (kFilled | kNewStart)) == 0);
  CHECK(b.out[1].time_us - b.out[0].time_us == 4000);
  CHECK(b.s->counters().filled == 3);
  CHECK(b.s->counters().gaps == 0);
}

TEST_CASE("a long gap starts the filter again and marks the warm-up") {
  Bench b;
  b.run(3000);
  CHECK((b.out.back().flags & kWarmUp) == 0);
  b.out.clear();
  b.push(b.t + 6 * 4000, 80);
  REQUIRE(b.out.size() == 1);
  CHECK((b.out[0].flags & kNewStart) != 0);
  CHECK(std::fabs(b.out[0].value) < 1e-3f);  // no jump
  CHECK(b.s->counters().gaps == 1);
  b.run(static_cast<int>(b.s->warm_up()) - 1);
  CHECK((b.out.back().flags & kWarmUp) != 0);
  b.run(1);
  CHECK((b.out.back().flags & kWarmUp) == 0);
}

TEST_CASE("time stamps: jitter is accepted, repeated and early ones are refused") {
  Bench b;
  b.push(0, 0);
  uint32_t t = 0;
  for (int i = 1; i < 500; ++i) {
    t += 4000;
    CHECK(b.push(t + static_cast<uint32_t>(i * 37 % 1000), 1) == PushResult::Ok);
  }
  const uint32_t last = b.t;
  CHECK(b.push(last, 1) == PushResult::Rejected);
  CHECK(b.s->push(last + 1000, 1) == PushResult::Rejected);
  CHECK(b.s->counters().rejected == 2);
  CHECK(b.s->counters().filled == 0);
}

TEST_CASE("a time stamp between two places is refused") {
  Bench b;
  b.run(10);
  CHECK(b.s->push(b.t + 6000, 1) == PushResult::Rejected);
  CHECK(b.s->push(b.t + 8000, 1) == PushResult::Ok);
  CHECK(b.s->counters().filled == 1);
}

TEST_CASE("a clock that is 0.5 % wrong is followed") {
  Bench b;
  uint32_t t = 0;
  for (int i = 0; i < 20000; ++i, t += 4020) CHECK(b.push(t, 1) == PushResult::Ok);
  for (int i = 0; i < 20000; ++i, t += 3980) CHECK(b.push(t, 1) == PushResult::Ok);
  CHECK(b.s->counters().filled == 0);
  CHECK(b.s->counters().rejected == 0);
}

TEST_CASE("the clock may run over") {
  Bench b;
  b.push(4294967295u - 20000u, 0);
  b.run(50);
  CHECK(b.s->counters().rejected == 0);
  CHECK(b.s->counters().gaps == 0);
  CHECK(b.out.size() == 51);
}

TEST_CASE("a clock that was set back leads to a new start, not to silence") {
  Bench b;
  b.t = 100000000;
  b.push(b.t, 0);
  b.run(10);
  b.t = 1000;
  b.run(20);
  CHECK(b.s->counters().rejected == 8);
  CHECK(b.s->counters().gaps == 1);
  CHECK((b.out.back().flags & kFilled) == 0);
  CHECK(b.out.back().time_us == b.t);
}

TEST_CASE("values that are not finite never reach the filter") {
  for (Format f : {Format::Float32, Format::Fixed32}) {
    Bench b(f);
    b.run(100);
    CHECK(b.push(b.t + 4000, std::nanf("")) == PushResult::Rejected);
    CHECK(b.push(b.t + 4000, HUGE_VALF) == PushResult::Rejected);
    CHECK(b.push(b.t + 4000, -HUGE_VALF) == PushResult::Rejected);
    b.run(500);
    CHECK(b.s->counters().not_finite == 3);
    CHECK(b.s->counters().filled == 3);
    for (const Output& o : b.out) CHECK(std::isfinite(o.value));
  }
}

TEST_CASE("clipping is limited, counted and marked") {
  for (Format f : {Format::Float32, Format::Fixed32}) {
    Bench b(f);
    b.run(10);
    b.push(b.t + 4000, 5000);
    CHECK((b.out.back().flags & kClipped) != 0);
    b.push(b.t + 4000, -1e30f);
    CHECK((b.out.back().flags & kClipped) != 0);
    b.push(b.t + 4000, 10);
    CHECK((b.out.back().flags & kClipped) == 0);
    CHECK(b.s->counters().clipped == 2);
    CHECK(std::fabs(b.out.back().value) < 3000);
  }
}

TEST_CASE("a full output buffer loses samples, counts them and goes on") {
  Stream s;
  REQUIRE(s.begin(Config()) == DesignError::None);
  for (uint32_t i = 0; i < 300; ++i) s.push(i * 4000, 1);
  CHECK(s.waiting() == Stream::kBuffer);
  CHECK(s.counters().overruns == 300 - Stream::kBuffer);
  Output o;
  CHECK(s.pop(&o));
  CHECK(o.time_us == 0);
}

TEST_CASE("wrong settings: the stream does not start") {
  Stream s;
  CHECK(s.push(0, 1) == PushResult::NotReady);
  auto with = [](void (*change)(Config&)) {
    Config c;
    change(c);
    return c;
  };
  CHECK(s.begin(with([](Config& c) { c.fs = 0; })) == DesignError::SampleRate);
  CHECK(s.begin(with([](Config& c) { c.fs = std::nan(""); })) == DesignError::SampleRate);
  CHECK(s.begin(with([](Config& c) { c.full_scale = 0; })) == DesignError::Gain);
  CHECK(s.begin(with([](Config& c) { c.max_fill = 17; })) == DesignError::Space);
  CHECK(s.begin(with([](Config& c) { c.tolerance = 0.6; })) == DesignError::SampleRate);
  CHECK(s.begin(with([](Config& c) { c.f2 = 200; })) == DesignError::Frequency);
  CHECK(s.begin(with([](Config& c) { c.notch = 130; })) == DesignError::Frequency);
  CHECK(s.push(0, 1) == PushResult::NotReady);
  CHECK(s.begin(with([](Config& c) { c.filter = false, c.notch = 0; })) == DesignError::None);
  Output o;
  CHECK(s.push(0, 12) == PushResult::Ok);
  CHECK(s.pop(&o));
  CHECK(o.value == 12);
  CHECK(o.flags == kNewStart);
}

TEST_CASE("mains hum is removed at 50 and 60 Hz") {
  for (double mains : {50.0, 60.0})
    for (Format f : {Format::Float32, Format::Fixed32}) {
      Bench b(f);
      b.c.notch = mains;
      REQUIRE(b.s->begin(b.c) == DesignError::None);
      float most = 0;
      for (int i = 0; i < 3000; ++i) {
        b.push(b.t + 4000, static_cast<float>(100 * std::sin(2 * kPi * mains * i / 250)));
        if (i > 2500) most = std::max(most, std::fabs(b.out.back().value));
      }
      CHECK(most < 0.01f);
    }
}
