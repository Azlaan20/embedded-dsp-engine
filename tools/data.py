"""Public EEG recordings: EEG Motor Movement/Imagery Dataset 1.0.0 (Schalk et al., PhysioNet, ODC-By 1.0).

Each file is checked with the SHA-256 that PhysioNet publishes. Nothing is stored in this repository.
"""

import hashlib
import pathlib
import urllib.request
from concurrent.futures import ThreadPoolExecutor

import numpy as np

ROOT = pathlib.Path(__file__).resolve().parent.parent
BASE = "https://physionet.org/files/eegmmidb/1.0.0/"
SUMS = "SHA256SUMS.txt"
FOLDER = ROOT / "build/data"
DEVELOPMENT = [1, 2, 3, 4, 5]
OTHER_RATE = {88, 92, 100}  # recorded with 128 samples per second


def _get(name: str) -> pathlib.Path:
    target = FOLDER / name.replace("/", "_")
    if not target.exists():
        FOLDER.mkdir(parents=True, exist_ok=True)
        with urllib.request.urlopen(BASE + name, timeout=60) as r:
            data = r.read()
        target.write_bytes(data)
    return target


def load(subject: int, run: int) -> tuple[np.ndarray, float]:
    """Channel Oz in microvolts, eyes open (run 1) or closed (run 2)."""
    import pyedflib

    name = f"S{subject:03d}/S{subject:03d}R{run:02d}.edf"
    path = _get(name)
    sums = dict(reversed(line.split(maxsplit=1)) for line in _get(SUMS).read_text().splitlines())
    if hashlib.sha256(path.read_bytes()).hexdigest() != sums[name]:
        path.unlink()
        raise SystemExit(f"{name}: wrong checksum")
    with pyedflib.EdfReader(str(path)) as f:
        channel = [x.strip(". ").lower() for x in f.getSignalLabels()].index("oz")
        x, fs = f.readSignal(channel), f.getSampleFrequency(channel)
    used = np.flatnonzero(x)  # some files end with zeros
    return x[: used[-1] + 1], fs


def fetch(subjects: list[int]) -> None:
    _get(SUMS)
    with ThreadPoolExecutor(4) as pool:
        list(pool.map(_get, [f"S{s:03d}/S{s:03d}R{r:02d}.edf" for s in subjects for r in (1, 2)]))


if __name__ == "__main__":
    fetch(DEVELOPMENT)
    for s in DEVELOPMENT:
        for r in (1, 2):
            x, fs = load(s, r)
            print(s, r, fs, len(x), f"{x.std():.1f} uV")
