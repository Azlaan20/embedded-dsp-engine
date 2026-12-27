"""Compiles the demo to WebAssembly with Zig. With --data also the recording and its result from SciPy."""

import json
import subprocess
import sys

from freeze import ROOT

EXPORTS = "input clock out_clock output reference marks counters spectrum_data response process exact_filter welch gain_curve".split()


def main() -> None:
    sources = [str(p) for p in sorted((ROOT / "lib/edsp/src").glob("*.cpp"))] + [str(ROOT / "demo/api.cpp")]
    out = ROOT / "site/engine.wasm"
    cmd = [sys.executable, "-m", "ziglang", "c++", "-target", "wasm32-wasi", "-mexec-model=reactor", "-std=c++14", "-O2", "-s"]
    cmd += ["-ffp-contract=off", "-fno-exceptions", f"-I{ROOT / 'lib/edsp/src'}", *sources, "-o", str(out)]
    subprocess.run([*cmd, *(f"-Wl,--export={e}" for e in EXPORTS)], check=True)
    print(f"{out.name}: {out.stat().st_size} bytes")
    if "--data" in sys.argv:
        import numpy as np
        from scipy import signal as sg

        import data
        from engine import spec
        from evaluate import reference

        x, fs = data.load(1, 2)
        x = x[1600 : 1600 + 3200]
        ref = reference(spec("bandpass", 4, fs, 0.5, 40.0, 60.0))
        recording = {"fs": fs, "x": np.round(x, 1).tolist(), "scipy": []}
        x = np.array(recording["x"])
        y = sg.sosfilt(ref, x, zi=sg.sosfilt_zi(ref) * x[0])[0]
        recording["scipy"] = np.round(y, 5).tolist()
        (ROOT / "site/eeg.json").write_text(json.dumps(recording, separators=(",", ":")) + "\n", newline="\n")


if __name__ == "__main__":
    main()
