"""Repeats the held-out run and compares it with the stored result. With --recordings also the EEG (50 MB download).

Another compiler for the chip or another SciPy may change the last digits, so 2 % of difference are allowed.
Decisions, checksums and counts have to be equal. The comparison filters in double precision are left out:
their errors are the rounding errors of SciPy itself and change with its version.
"""

import hashlib
import json
import sys

import evaluate
import target
from engine import ROOT


def places(a, b, at: str) -> list[str]:
    if isinstance(b, dict):
        return [p for k in b for p in places(a[k], b[k], f"{at}/{k}")]
    if isinstance(b, float) and not float(b).is_integer():
        # decibels: a tenth. Errors at the end of the number range: a factor of two.
        close = abs(a - b) <= 0.1 if at.endswith(("median", "worst", "float", "fixed")) else abs(a - b) <= max(0.02 * abs(b), 1e-7)
        return [] if close else [f"{at}: {a} instead of {b}"]
    return [] if a == b else [f"{at}: {a} instead of {b}"]


def main() -> int:
    stored = json.loads((ROOT / "results/heldout_2.json").read_text(encoding="utf8"))
    seed = int(hashlib.sha256(stored["freeze_commit"].encode()).hexdigest()[:12], 16)
    new = {
        "filters": evaluate.filters(seed + 1, 500),
        "fir": evaluate.fir_filters(seed + 2, 200),
        "notch": evaluate.notches(seed + 3, 40),
        "long": evaluate.long_runs(seed + 4),
        "streams": evaluate.streams(seed + 5, 100),
        "target": target.measure(),
    }
    if "--recordings" in sys.argv:
        new["recordings"] = evaluate.recordings(stored["recordings"]["subjects"], seed + 6)
    for r in (new, stored):
        for table in ("error_db", "error_above_1_percent"):
            for name in ("double", "fraction double"):
                r["filters"][table].pop(name, None)
    wrong = [p for k in new for p in places(new[k], stored[k], k)]
    print(f"{len(wrong)} different:", *wrong, sep="\n") if wrong else print("same result: " + ", ".join(new))
    return bool(wrong)


if __name__ == "__main__":
    raise SystemExit(main())
