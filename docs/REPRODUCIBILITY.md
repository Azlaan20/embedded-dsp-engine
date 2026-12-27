# Reproducibility

Tested on Ubuntu 24.04 (CI) and Windows 11, with Python 3.11 and 3.12, [xPack ARM GCC](https://github.com/xpack-dev-tools/arm-none-eabi-gcc-xpack) 14.2.1 and [xPack QEMU](https://github.com/xpack-dev-tools/qemu-arm-xpack) 9.2.4.

```bash
cmake -S . -B build/cmake -G Ninja && cmake --build build/cmake
ctest --test-dir build/cmake --output-on-failure
pip install --require-hashes -r requirements.txt

python tools/target.py                       # Cortex-M4F: same checksums as on the PC, instructions, memory
python tools/freeze.py                       # the frozen files are unchanged
python tools/repeat.py                       # the held-out run again, without the recordings
python tools/repeat.py --recordings          # everything, loads 50 MB from PhysioNet
```

The whole run takes about ten seconds, without the download. Repeating it confirms the stored result. It is not a new held-out test.

**Data.** [EEG Motor Movement/Imagery Dataset 1.0.0](https://doi.org/10.13026/C28G6P), G. Schalk, D. J. McFarland, T. Hinterberger, N. Birbaumer, J. R. Wolpaw, on [PhysioNet](https://physionet.org/content/eegmmidb/1.0.0/), [ODC-By 1.0](https://opendatacommons.org/licenses/by/1-0/). Channel Oz, runs 1 and 2. `tools/data.py` checks every file with the SHA-256 published there. Persons 88, 92 and 100 are left out because their sample rate is different. Only 20 s of person 1 are stored here, for the demo page.

**Synthetic signals** are described in `tools/evaluate.py`: noise, tones, hum, a sweep and steps, all from seeds.

**Figures and demo page**

```bash
python tools/figures.py
python tools/build_demo.py --data            # site/engine.wasm and site/eeg.json
python -m http.server -d site
```
