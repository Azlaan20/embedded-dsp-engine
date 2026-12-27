// Program for the emulated Cortex-M4F. Runs the same signal through every filter, prints a checksum of all
// results and the number of instructions per sample. Built for the PC as well: the checksums have to agree.
#include <stdint.h>
#include <string.h>

#include "edsp_spectrum.h"
#include "edsp_stream.h"

#ifdef __arm__
#define REG(a) (*reinterpret_cast<volatile uint32_t*>(a))
static void put(const char* s) {
  register int op asm("r0") = 4;  // semihosting: write a string
  register const char* p asm("r1") = s;
  asm volatile("bkpt 0xAB" : "+r"(op) : "r"(p) : "memory");
}
static uint32_t ticks() { return 0xFFFFFF - REG(0xE000E018); }
static void timer_start() {
  REG(0xE000E010) = 0;
  REG(0xE000E014) = 0xFFFFFF;
  REG(0xE000E018) = 0;
  REG(0xE000E010) = 5;
  while (REG(0xE000E018) == 0) {  // reads zero until the first tick
  }
}
#else
#include <stdio.h>
static void put(const char* s) { fputs(s, stdout); }
static uint32_t ticks() { return 0; }
static void timer_start() {}
#endif

using namespace edsp;

static uint32_t crc;
static void add(uint32_t v) {
  crc ^= v;
  for (int i = 0; i < 32; ++i) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
}
static void add(float v) {
  uint32_t u;
  memcpy(&u, &v, 4);
  add(u);
}
static void line(const char* name, uint32_t samples, uint32_t t) {
  static char s[80];
  char* p = s;
  while (*name) *p++ = *name++;
  *p++ = ' ';
  for (int k = 28; k >= 0; k -= 4) *p++ = "0123456789abcdef"[(crc >> k) & 15];
  // One tick of the 25 MHz timer is 40 instructions with -icount shift=0
  uint32_t v = static_cast<uint32_t>(static_cast<uint64_t>(t) * 400 / samples);  // tenths
  char d[12];
  int n = 0;
  do d[n++] = static_cast<char>('0' + v % 10);
  while ((v /= 10) || n < 2);
  *p++ = ' ';
  while (n > 1) *p++ = d[--n];
  *p++ = '.';
  *p++ = d[0];
  *p++ = '\n';
  *p = 0;
  put(s);
}

static uint32_t noise_state;
static float sample(uint32_t i) {  // triangle, mains-like square and noise, no library functions
  noise_state = noise_state * 1664525u + 1013904223u;
  const uint32_t a = i % 100, b = i % 5;
  return static_cast<float>(a < 50 ? a : 100 - a) * 2.0f - 50.0f + (b < 2 ? 20.0f : -10.0f) +
         static_cast<float>(noise_state >> 24) * 0.1f;
}

static Stream stream;
static Spectrum spectrum;
static double taps[101];
static FirFloat<101> fir_float;
static FirQ15<101> fir_fixed;
static float in[1024], out[1024];

int main() {
  constexpr int kN = 1024;
  const Format formats[] = {Format::Float32, Format::Fixed32};
  const char* names[] = {"stream_float", "stream_fixed"};
  for (int f = 0; f < 2; ++f) {
    Config c;
    c.format = formats[f];
    noise_state = 1;
    crc = 0xFFFFFFFFu;
    if (stream.begin(c) != DesignError::None) put("design failed\n");
    uint32_t t = 0, clock = 4294000000u;  // runs over on the way
    for (int block = 0; block < 4; ++block) {
      for (int i = 0; i < kN; ++i) in[i] = sample(static_cast<uint32_t>(block * kN + i));
      timer_start();
      const uint32_t a = ticks();
      for (int i = 0; i < kN; ++i) {
        stream.push(clock, in[i]);
        clock += 4000;
        Output o = {0, 0, 0};
        stream.pop(&o);
        out[i] = o.value;
      }
      t += ticks() - a;
      for (int i = 0; i < kN; ++i) add(out[i]);
    }
    line(names[f], 4 * kN, t);
  }

  fir(Kind::BandPass, 101, 60, 250, 5, 40, taps);
  fir_float.design(taps, 101);
  fir_fixed.design(taps, 101);
  crc = 0xFFFFFFFFu;
  timer_start();
  uint32_t a = ticks();
  for (int i = 0; i < kN; ++i) out[i] = fir_float.process(in[i]);
  uint32_t t = ticks() - a;
  for (int i = 0; i < kN; ++i) add(out[i]);
  line("fir_float_101", kN, t);

  crc = 0xFFFFFFFFu;
  timer_start();
  a = ticks();
  for (int i = 0; i < kN; ++i) out[i] = fir_fixed.process(static_cast<int16_t>(in[i] * 100.0f));
  t = ticks() - a;
  for (int i = 0; i < kN; ++i) add(out[i]);
  line("fir_q15_101", kN, t);

  crc = 0xFFFFFFFFu;
  spectrum.begin(256, 250);
  timer_start();
  a = ticks();
  for (int i = 0; i < kN; ++i) spectrum.add(in[i]);
  t = ticks() - a;
  for (int i = 0; i < spectrum.bins(); ++i) add(spectrum.density(i));
  line("welch_256", kN, t);
  return 0;
}
