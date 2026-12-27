# Embedded DSP engine

[![CI](https://github.com/Azlaan20/embedded-dsp-engine/actions/workflows/ci.yml/badge.svg)](https://github.com/Azlaan20/embedded-dsp-engine/actions/workflows/ci.yml)

A small C++ library that filters sensor signals sample by sample on a microcontroller and calculates their spectrum. It works in float and in fixed point, needs no heap, and notices missing samples. Every result is compared with SciPy.

> **Run on an emulated Cortex-M4F, not yet on real hardware.** The EEG recordings are only an example of a real signal. Not for diagnosis.

**[Try it in the browser](https://azlaan20.github.io/embedded-dsp-engine/)**: change the filter, add mains hum or gaps · [Results](docs/RESULTS.md) · [Design](docs/DESIGN.md)

<p align="center"><img src="docs/figures/eeg.png" width="820" alt="Three seconds of an EEG recording with added 60 Hz hum, before and after the filter, and both spectra. The hum is gone, the peak at 10 Hz stays."></p>

*Data: person 1 of the [EEG Motor Movement/Imagery Dataset](https://doi.org/10.13026/C28G6P), PhysioNet, ODC-By 1.0. The hum was added.*

## At a glance

| | |
|---|---|
| **Goal** | Filters for microcontrollers that stay accurate where the usual textbook forms fail |
| **My role** | Solo project, developed with AI-assisted programming tools |
| **Result** | Error below 0.005 % against SciPy for 500 random filters. The same filters written as one fraction in float failed in 47 % of the cases |
| **What I learned** | How the structure of a filter decides about its rounding errors |
| **Technology stack** | C++11, fixed point, ARM GCC, QEMU, SciPy, CMake, WebAssembly, GitHub Actions |

## Results

Code, comparison and [21 limits](configs/criteria.json) were fixed and published before the test data was chosen. Each version was scored once.

- **First version: 21 of 21 limits met.** [Protocol](docs/PROTOCOL.md), [result](results/heldout_1.json)
- **Version 1.0.1: 21 of 21 met**, with new filters and 20 new persons. A repair of the code after the first run made this second one necessary. [Protocol](docs/PROTOCOL_2.md), [result](results/heldout_2.json)

<p align="center"><img src="docs/figures/accuracy.png" width="820" alt="Error to SciPy over the lower corner of a band-pass. The engine stays below minus 105 dB. The textbook forms lose accuracy at low corners, two of them completely."></p>

*30 dB stands for "grows without end".*

| 500 random filters | Typical error | Worst error |
|---|---|---|
| **Engine, fixed point 32 bit** | −138 dB | **−86 dB** |
| **Engine, float** | −129 dB | **−98 dB** |
| Textbook: biquads, float | −108 dB | −56 dB |
| Textbook: one fraction, float | −50 dB | grows without end |
| Textbook: biquads, 16 bit | −38 dB | larger than the signal |

| Notch and band-pass on the emulated Cortex-M4F | Float | Fixed point |
|---|---|---|
| Instructions per sample | 326 | 380 |
| Same output as on the PC | bit by bit | bit by bit |

- **100 disturbed streams** with jitter, gaps, repeated samples, invalid values and clipping: no wrong decision
- **EEG of 20 persons:** error to SciPy below −110 dB, added 60 Hz hum reduced by at least 63 dB
- **Memory:** 4.5 KB RAM for a stream, 16.4 KB for spectra up to 1,024 samples, 28 KB flash for the test program with everything

## Use

```cpp
#include <edsp_stream.h>

edsp::Stream stream;

void setup() {
  edsp::Config c;
  c.fs = 250;                    // samples per second
  c.f1 = 0.5, c.f2 = 40;         // band-pass
  c.notch = 50;                  // mains
  c.format = edsp::Format::Fixed32;
  if (stream.begin(c) != edsp::DesignError::None) stop();
}

void on_sample(uint32_t time_us, float value) {
  stream.push(time_us, value);
  edsp::Output o;
  while (stream.pop(&o)) use(o.value, o.flags);   // flags: filled, warm-up, clipped, new start
}
```

| Folder | Content |
|---|---|
| `lib/edsp` | the library |
| `host` | textbook filters for the comparison, interface for Python |
| `firmware` | test program for the Cortex-M4F |
| `tests`, `tools` | 37 test cases, evaluation, figures |

## Build and test

You need CMake, Ninja and a C++ compiler.

```bash
cmake -S . -B build/cmake -G Ninja
cmake --build build/cmake
ctest --test-dir build/cmake --output-on-failure
```

The comparison with SciPy and the program for the Cortex-M4F are described in [REPRODUCIBILITY.md](docs/REPRODUCIBILITY.md).

## Limits

- QEMU counts instructions, not clock cycles. There is no measured time on real hardware.
- Filters are causal and delay the signal. A zero-phase filter needs the whole recording and is not included.
- Butterworth, notch and Kaiser window only. The spectrum exists in float only.
- The limits were set after looking at development data. They are no requirement from outside.
- No independent person has reviewed it.

## Background

The idea comes from a [course project from 2024](https://github.com/Azlaan20/DSP_Semester_Project) by Azlaan Ranjha, Bilal Younas Chaudhary and Rana Abdullah Azhar, which filtered EEG in MATLAB. No code, text or data from it is used here.

## License

[MIT](LICENSE)
