# Test protocol, fixed before the held-out run

**What is tested:** the C++ engine in `lib/edsp`, against SciPy in double precision. SciPy designs its filters itself, no coefficient is shared.

**What is fixed:** all files listed with their SHA-256 in [configs/freeze.json](../configs/freeze.json), and the 21 limits in [configs/criteria.json](../configs/criteria.json).

**Development data:** random filters and signals from ten fixed seeds, and the recordings of persons 1 to 5. The limits were set after looking at these results, so they say "stays this good on new filters, signals and persons" and not "reaches a requirement from outside".

**Held-out data**
- 500 random IIR filters (100 to 4,000 samples per second, corners from a thousandth of the sample rate), 200 FIR filters, 40 notches, 6 long runs and 100 disturbed streams, all from new seeds
- EEG of 20 other persons, channel Oz, eyes open and closed, from the [EEG Motor Movement/Imagery Dataset](https://doi.org/10.13026/C28G6P) (PhysioNet, ODC-By 1.0)

Seeds and persons come from the hash of the commit that contains this freeze. The hash does not exist before the commit, so nobody can look at them first.

**Rules**
1. The held-out run is made once. Its result stays in `results/heldout_1.json`, also if limits are missed.
2. No limit is changed afterwards. A later version needs a new freeze and new seeds.
3. 16-bit and 32-bit samples end at full scale. For these the reference is limited to the same range.
4. The comparison filters get the same coefficients as the engine, only in another structure.

**What it cannot show:** the Cortex-M4F is emulated. QEMU counts instructions, not clock cycles, so there is no measured time on real hardware. The EEG only serves as a real signal. Nothing here is a medical statement.
