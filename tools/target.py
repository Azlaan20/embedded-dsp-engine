"""Builds the program for the Cortex-M4F, runs it in QEMU and compares it with the same program on the PC."""

import json
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
FLAGS = "-mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard -std=c++14 -O2 -ffp-contract=off -Wall -Wextra"
FLAGS += " -ffunction-sections -fdata-sections -fno-exceptions -fno-rtti -fno-threadsafe-statics"


def text(*cmd: str) -> str:
    return subprocess.run(cmd, capture_output=True, text=True, check=True, timeout=120).stdout


def measure() -> dict:
    out = ROOT / "build/target"
    out.mkdir(parents=True, exist_ok=True)
    elf = out / "engine.elf"
    sources = [*sorted((ROOT / "lib/edsp/src").glob("*.cpp")), ROOT / "firmware/main.cpp", ROOT / "firmware/start.cpp"]
    link = ["-nostartfiles", "--specs=nano.specs", "--specs=nosys.specs", "-Wl,--gc-sections", f"-Wl,-Map={out / 'engine.map'}", "-T", str(ROOT / "firmware/link.ld")]
    text("arm-none-eabi-g++", *FLAGS.split(), f"-I{ROOT / 'lib/edsp/src'}", *map(str, sources), *link, "-o", str(elf))
    qemu = ["qemu-system-arm", "-M", "mps2-an386", "-nographic", "-monitor", "none", "-serial", "none"]
    qemu += ["-semihosting-config", "enable=on,target=native", "-icount", "shift=0", "-kernel", str(elf)]
    run = subprocess.run(qemu, capture_output=True, text=True, timeout=120)
    lines = [x.split() for x in (run.stdout + run.stderr).splitlines() if re.match(r"\w+ [0-9a-f]{8} ", x)]
    host = next(p for p in (ROOT / "build/cmake/target_on_host", ROOT / "build/cmake/target_on_host.exe") if p.exists())
    expected = {x.split()[0]: x.split()[1] for x in text(str(host)).splitlines()}
    result = {n: {"checksum": c, "same_as_pc": expected.get(n) == c, "instructions_per_sample": float(v)} for n, c, v in lines}
    if len(result) != len(expected):
        raise SystemExit("the program did not finish: " + run.stdout + run.stderr)
    size = text("arm-none-eabi-size", str(elf)).splitlines()[1].split()
    symbols = [x.split() for x in text("arm-none-eabi-nm", "-S", "-C", str(elf)).splitlines()]
    ram = {x[3]: int(x[1], 16) for x in symbols if len(x) == 4 and x[2] in "bB" and x[3] in ("stream", "spectrum", "fir_float", "fir_fixed")}
    return {"filters": result, "flash": int(size[0]) + int(size[1]), "ram_bytes": ram, "compiler": text("arm-none-eabi-g++", "-dumpfullversion").strip()}


if __name__ == "__main__":
    r = measure()
    print(json.dumps(r, indent=2))
    sys.exit(not all(f["same_as_pc"] for f in r["filters"].values()))
