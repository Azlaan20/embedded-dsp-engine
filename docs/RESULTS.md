# Results

One held-out run, made once with the commit `a389864b85fa36938f52b339083f158d679e257c`.

<!-- limits -->

| | Measured | Limit | Result | |
|---|---|---|---|---|
| D1 | 500 random filters: largest difference of the frequency response to SciPy, dB | ≤ 0.001 | 4.129e-09 | met |
| D2 | 500 random filters: gain above 0 dB, dB | ≤ 0.01 | 4.974e-12 | met |
| D3 | 500 random filters: RMS error to SciPy, float, worst, dB | ≤ −80 | −95.21 | met |
| D4 | 500 random filters: RMS error to SciPy, fixed point, worst, dB | ≤ −80 | −86.99 | met |
| D5 | 500 random filters: largest single error, share of the full range | ≤ 0.0001 | 8.298e-06 | met |
| D6 | Comparison: share of the filters with more than 1 % error as one fraction in float | ≥ 0.25 | 0.454 | met |
| D7 | Comparison: worst error of ordinary float biquads above that of the engine, dB | ≥ 20 | 43.05 | met |
| D8 | 200 random FIR filters: ripple in the pass band, float and 16 bit, dB | ≤ 0.2 | 0.1185 | met |
| D9 | 200 random FIR filters: missing to the attenuation asked for (16 bit: at most 60 dB asked), dB | ≤ 4 | 2.288 | met |
| D10 | Mains tone at 50 or 60 Hz behind the notch, float and fixed point, dB | ≤ −60 | −100.3 | met |
| D11 | Largest error after a million samples, share of the full range | ≤ 0.00001 | 1.118e-06 | met |
| D12 | Left over after the input has stopped, share of the full range | ≤ 0.000001 | 2.98e-08 | met |
| D13 | 100 disturbed streams: wrong decisions about gaps, repeats, clipping and invalid values | ≤ 0 | 0 | met |
| D14 | 100 disturbed streams: error after the warm-up that follows a long gap, share of the signal range | ≤ 0.03 | 0.003837 | met |
| D15 | EEG of 20 persons: RMS error to SciPy, float and fixed point, dB | ≤ −80 | −108.9 | met |
| D16 | EEG of 20 persons: error of the band powers to SciPy, share | ≤ 0.001 | 2.848e-07 | met |
| D17 | EEG with added mains hum: gain in signal-to-noise ratio, worst, dB | ≥ 40 | 63.72 | met |
| D18 | Emulated Cortex-M4F: filters with another result than on the PC | ≤ 0 | 0 | met |
| D19 | Emulated Cortex-M4F: instructions per sample for notch and band-pass | ≤ 1000 | 379.7 | met |
| D20 | Cortex-M4F: flash of the test program with everything, bytes | ≤ 32768 | 27970 | met |
| D21 | Cortex-M4F: RAM of stream and spectrum, bytes | ≤ 24576 | 20960 | met |

<!-- end limits -->

## Reading the numbers

- **dB:** −80 dB is an error of 0.01 %, −100 dB of 0.001 %.
- **D4, fixed point:** the worst cases are narrow filters that leave little of the signal. The error is small against the range, but larger against what is left.
- **D6 and D7** compare with textbook forms that get the same coefficients. They show why the structure matters. They do not say that every textbook filter fails: with corners above a tenth of the sample rate all float forms are good.
- **D9:** the formula of Kaiser for the number of coefficients is an estimate, so up to 2.3 dB are missing to the attenuation asked for.
- **D14:** after a long gap the rest of the transient is 0.4 % of the signal range at most.
- **D17:** the hum is reduced by 63.7 dB in the worst recording, measured after 5 s of settling.

In all 20 persons the power between 8 and 13 Hz was larger with closed eyes, as is known for this kind of recording. This only shows that the signal chain works on real data. It is no medical statement.

## Failure cases

- **Clipped input:** the filter cannot bring back what is cut off. The samples are marked.
- **After a long gap** the output is marked as settling, up to 2.5 s in the test streams. A narrow filter needs longer.
- **Filled samples** are a straight line. Fast signals inside a gap are lost.
- **16-bit FIR filters** reach about 60 dB, not more.
