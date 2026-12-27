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

## Decisions

- **Double precision only at the start.** The design runs once. No sample needs a double, because the FPU of the Cortex-M4F has none.
- **No spectrum in fixed point.** Chips with an FPU calculate it in float, and the error to SciPy is below one in a million.
- **No second ECG project.** Finding heartbeats is part of [ecg-signal-validation](https://github.com/Azlaan20/ecg-signal-validation). This library stops at filters, spectra and simple features.
