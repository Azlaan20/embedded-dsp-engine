# Design

```mermaid
flowchart LR
  A[Sample and<br>time stamp] --> B{Time stamp<br>plausible?}
  B -->|repeated, too early| X[Refused and counted]
  B -->|short gap| F[Filled by a<br>straight line]
  B -->|long gap| R[New start,<br>warm-up marked]
  B -->|yes| L[Limited to<br>full scale]
  F --> L
  R --> L
  L --> N[Notch] --> P[Band-pass] --> O[Ring buffer<br>value and flags]
  O --> S[Spectrum,<br>features]
```

## Why this filter structure

A filter from 0.5 Hz at 500 samples per second has its poles 0.4 % away from the edge of stability. How they are stored decides about the error.

| Structure | What goes wrong |
|---|---|
| One fraction (`b`, `a`) | All poles come from one polynomial. A rounding error in its last digit moves them past the edge |
| Biquads, direct form | The gain at low frequencies depends on 1 + a1 + a2, a small difference of large numbers |
| **State variable filter** (engine, float) | Stores tan(π f / fs) itself, so a low corner keeps all its digits |
| **Biquads, 32 bit, error feedback** (engine, fixed point) | 30 digits after the point are enough for the poles. The part cut off is added to the next sample, which moves the rounding noise away from low frequencies |

**Wide band-pass filters** are split into a high-pass and a low-pass part. As two band-passes, one stage of a filter from 0.5 to 40 Hz would be about 80 times too loud for fixed point.

## Frequency response and delay

<p align="center"><img src="figures/response.png" width="820" alt="Gain and group delay of the notch and band-pass from 0.5 to 40 Hz. SciPy, float and fixed point lie on top of each other."></p>

Notch at 50 Hz and band-pass from 0.5 to 40 Hz at 250 samples per second, measured with an impulse that runs through the C++ filters.

| Frequency | 1 Hz | 2 Hz | 5 Hz | 10 Hz | 20 Hz | 30 Hz |
|---|---|---|---|---|---|---|
| Delay | 248 ms | 64 ms | 18 ms | 12 ms | 12 ms | 16 ms |

Low frequencies come out later than high ones, so the shape of a slow wave changes. This is the price of a filter that does not know the future. A FIR filter with 101 coefficients delays every frequency by the same 200 ms at this rate.

The delay comes from the filter and not from the computer. A stream gives out every accepted sample in the same call, also after a gap.

## No overflow

- The input is divided by 16. Every stage may then be 8 times louder than the largest input, and `check()` refuses filters that need more.
- `check()` also limits the coefficients, so that the 64-bit sum cannot run over. The reason is written at the place in the code.
- Results outside the range stop at the end of the range and are counted. Nothing wraps around.

## Time stamps

- Accepted if at most 0.4 sample distances away from the expected time. The expectation follows a clock that drifts.
- Up to 4 missing samples are filled (setting, at most 16). A longer gap starts the filter again.
- After a start, the filter begins as if the first value had always been there. This avoids a jump. Samples are marked until the rest of the transient is below 1 %.
- Eight refused samples in a row mean that the clock was set back. The stream starts again.
- Values that are not finite never reach the filter. The next good time stamp shows that they are missing.

## The same numbers everywhere

Sine and tangent are written out, and fused multiply-add is off. PC, emulated Cortex-M4F and browser then give the same bits. This makes a test on the PC a test of the code for the chip.

## Time on a real chip, estimated

| Step | Value |
|---|---|
| Counted | 380 instructions per sample, fixed point, five stages |
| Assumed | 3 clock cycles per instruction, a careful guess for a Cortex-M4 |
| Result | about 14 µs per sample at 84 MHz |
| Available at 250 samples per second | 4,000 µs |

This suggests that the time is enough by a wide margin. It is an estimate. Flash wait states and interrupts have to be measured on the real board.

**Measured on a PC** (AMD Ryzen 5 5600H, GCC, one core): about 34 ns per sample in float and 40 ns in fixed point, median of 15 runs with 2 million samples each. That is 25 to 30 million samples per second. It shows that the code is light, and says nothing about the time on a microcontroller.

## Decisions

- **Double precision only at the start.** The design runs once. No sample needs a double, because the FPU of the Cortex-M4F has none.
- **No spectrum in fixed point.** Chips with an FPU calculate it in float, and the error to SciPy is below one in a million.
- **No second ECG project.** Finding heartbeats is part of [ecg-signal-validation](https://github.com/Azlaan20/ecg-signal-validation). This library stops at filters, spectra and simple features.
