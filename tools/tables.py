"""Writes the table of docs/RESULTS.md from the stored result. With --check it only compares."""

import json
import sys

from freeze import ROOT


def main() -> int:
    criteria = json.loads((ROOT / "results/heldout_2.json").read_text(encoding="utf8"))["criteria"]
    rows = ["| | Measured | Limit | Result | |", "|---|---|---|---|---|"]
    for c in criteria:
        limit = c["limit"].replace(">=", "≥").replace("<=", "≤").replace("-", "−")
        rows.append(f"| {c['id']} | {c['what']} | {limit} | {c['value']:g} | {'met' if c['met'] else '**missed**'} |".replace("| -", "| −"))
    path = ROOT / "docs/RESULTS.md"
    old = path.read_text(encoding="utf8")
    start, end = "<!-- limits -->\n", "\n<!-- end limits -->"
    text = old[: old.index(start) + len(start)] + "\n" + "\n".join(rows) + "\n" + old[old.index(end) :]
    if "--check" in sys.argv:
        return int(text != old)
    path.write_text(text, encoding="utf8", newline="\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
