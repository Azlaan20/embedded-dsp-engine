"""Evaluation of the engine against SciPy.

python tools/evaluate.py <40-character commit> --out results/heldout.json
The commit of the freeze gives the seeds and the subjects, so nobody could know them before it.
"""

import argparse
import hashlib
import json
import operator
import re

import numpy as np
from scipy import signal as sg

import data
import target
from engine import KERNELS, KINDS, ROOT, design, fir, run, spec, stream, welch

BANDS = {"delta": (0.5, 4), "theta": (4, 8), "alpha": (8, 13), "beta": (13, 30)}
OPS = {">=": operator.ge, "<=": operator.le}


def db(x):
    return 20 * np.log10(np.maximum(x, 1e-300))


def rms(x):
    return float(np.sqrt(np.mean(np.square(x))))


def reference(s: tuple) -> np.ndarray:
    kind, order, fs, f1, f2, notch, q = s
    parts = [sg.tf2sos(*sg.iirnotch(notch, q, fs))] if notch else []
    if order:
        parts.append(sg.butter(order, [f1, f2] if kind == 2 else f1, KINDS[kind], fs=fs, output="sos"))
    return np.vstack(parts)


def random_spec(rng) -> tuple:
    fs = float(np.exp(rng.uniform(np.log(100), np.log(4000))))
    kind = KINDS[rng.integers(3)]
    order = int(rng.choice([2, 4] if kind == "bandpass" else [2, 4, 6, 8]))
    f1 = float(np.exp(rng.uniform(np.log(fs / 1000), np.log(fs * 0.3))))
    f2 = float(min(fs * 0.45, f1 * np.exp(rng.uniform(np.log(1.3), np.log(100)))))
    notch = float(rng.choice([0, 50, 60]))
    return spec(kind, order, fs, f1, f2, notch if notch < 0.45 * fs else 0.0)


def random_signal(rng, s: tuple, n: int) -> np.ndarray:
    """Noise, tones, mains, steps and a sweep, at most 0.9."""
    fs, t = s[2], np.arange(n) / s[2]
    x = 0.1 * rng.normal(size=n)
    for f in rng.uniform(0.002, 0.48, 4) * fs:
        x += 0.1 * np.sin(2 * np.pi * f * t + rng.uniform(0, 6))
    x += 0.1 * np.sin(2 * np.pi * 50 * t) + 0.1 * sg.chirp(t, fs / 1000, t[-1], fs * 0.45, "logarithmic")
    x += 0.15 * np.sign(np.sin(2 * np.pi * t * rng.uniform(1, 5) / t[-1]))
    return np.clip(x, -0.9, 0.9)


def filters(seed: int, count: int) -> dict:
    rng = np.random.default_rng(seed)
    response, over, peak = [], [], []
    errors = {k: [] for k in KERNELS}
    for _ in range(count):
        s = random_spec(rng)
        ref = reference(s)
        f = np.geomspace(s[2] / 2000, s[2] * 0.499, 1000)
        h, g = (abs(sg.sosfreqz(c, f, fs=s[2])[1]) for c in (ref, design(s)))
        response.append(float(np.max(abs(db(g[h > 1e-3]) - db(h[h > 1e-3])))))
        over.append(float(db(g.max())))
        x = random_signal(rng, s, 20000)
        y = sg.sosfilt(ref, x)
        for k in KERNELS:
            with np.errstate(all="ignore"):
                # 32 and 16 bit samples end at 1, as documented
                e = run(k, s, x) - (np.clip(y, -1, 1) if k in ("fixed", "biquads 16 bit") else y)
                r = rms(e) / rms(y)
            errors[k].append(float(db(r)) if np.isfinite(r) else 999.0)
            if k in ("float", "fixed"):
                peak.append(float(np.max(abs(e))))
    share = {k: float(np.mean(np.array(v) > -40)) for k, v in errors.items()}
    return {
        "response_db": max(response),
        "over_0_db": max(over),
        "largest_error": max(peak),
        "error_db": {k: {"median": float(np.median(v)), "worst": max(v)} for k, v in errors.items()},
        "error_above_1_percent": share,
    }


def fir_filters(seed: int, count: int) -> dict:
    rng = np.random.default_rng(seed)
    pass_float, stop_float, pass_q15, stop_q15, same = [], [], [], [], []
    for _ in range(count):
        taps, att = int(rng.integers(30, 128)) * 2 + 1, float(rng.uniform(40, 80))
        half = (att - 7.95) / (2.285 * 2 * np.pi) / (taps - 1) / 2 * 1.15
        kind = KINDS[rng.integers(3)]
        lo = float(rng.uniform(2.2 * half, 0.5 - 2.2 * half) if kind != "bandpass" else rng.uniform(2.2 * half, 0.45 - 4.4 * half))
        hi = float(rng.uniform(lo + 2.2 * half, 0.5 - 2.2 * half)) if kind == "bandpass" else 0.4
        impulse = np.zeros(taps + 1)
        impulse[0] = 0.999
        h, y = fir(kind, taps, att, 1.0, lo, hi, impulse)
        ref = sg.firwin(taps, [lo, hi] if kind == "bandpass" else lo, window=("kaiser", sg.kaiser_beta(att)), pass_zero=kind == "lowpass", fs=1.0)
        same.append(float(np.max(abs(h - ref))))
        f = np.linspace(0, 0.5, 2000)
        good = {"lowpass": f <= lo - half, "highpass": f >= lo + half, "bandpass": (f >= lo + half) & (f <= hi - half)}[kind]
        stop = {"lowpass": f >= lo + half, "highpass": f <= lo - half, "bandpass": (f <= lo - half) | (f >= hi + half)}[kind]
        for out, p, q in ((y, pass_float, stop_float), (fir(kind, taps, att, 1.0, lo, hi, impulse, fixed=True)[1], pass_q15, stop_q15)):
            g = db(abs(sg.freqz(out / 0.999, 1, f, fs=1.0)[1]))
            p.append(float(np.max(abs(g[good]))))
            # what is missing to the attenuation asked for, 16 bits are only asked for 60 dB
            q.append(float(max(0.0, g[stop].max() + (att if q is stop_float else min(att, 60)))))
    return {
        "coefficients": max(same),
        "ripple_float_db": max(pass_float),
        "missing_float_db": max(stop_float),
        "ripple_q15_db": max(pass_q15),
        "missing_q15_db": max(stop_q15),
    }


def notches(seed: int, count: int) -> dict:
    rng = np.random.default_rng(seed)
    left = {"float": [], "fixed": []}
    for i in range(count):
        mains = 50.0 if i % 2 else 60.0
        s = spec(order=0, fs=float(rng.uniform(130, 2000)), notch=mains, q=float(rng.uniform(5, 40)))
        n = int(20 * s[2])
        x = 0.8 * np.sin(2 * np.pi * mains * np.arange(n) / s[2] + rng.uniform(0, 6))
        for k in left:
            left[k].append(float(db(rms(run(k, s, x)[-int(s[2]) :]) / rms(x))))
    return {k: max(v) for k, v in left.items()}


def long_runs(seed: int) -> dict:
    rng = np.random.default_rng(seed)
    late, rest = [], []
    for _ in range(6):
        s = random_spec(rng)
        n = 1_000_000
        x = np.clip(0.2 * rng.normal(size=n) + 0.2, -0.9, 0.9)
        y = sg.sosfilt(reference(s), x)
        quiet = np.concatenate([x[:20000], np.zeros(200_000)])
        for k in ("float", "fixed"):
            late.append(float(np.max(abs((run(k, s, x) - y)[-50000:]))))
            rest.append(float(np.max(abs(run(k, s, quiet)[-1000:]))))
    return {"error_after_a_million": max(late), "left_after_silence": max(rest)}


def streams(seed: int, count: int) -> dict:
    """Jitter, a wrong clock, short and long gaps, repeated samples, values that are not finite, clipping."""
    rng = np.random.default_rng(seed)
    wrong, after, ends, times = 0, [], [], []
    for i in range(count):
        fs = float(rng.choice([125, 160, 250, 500, 1000]))
        s = spec("bandpass", int(rng.choice([2, 4])), fs, float(rng.uniform(0.5, 5)), float(rng.uniform(20, 0.4 * fs)), 50.0)
        n = int(60 * fs)
        x = 200 * random_signal(rng, s, n)
        clock = 1e6 / fs * (1 + rng.uniform(-0.003, 0.003))
        t = (rng.integers(2**32) + np.arange(n) * clock + rng.uniform(-0.15, 0.15, n) * clock).astype(np.uint64) % 2**32
        keep, truth = np.ones(n, bool), {"filled": 0, "gaps": 0, "not_finite": 0, "rejected": 0, "clipped": 0}
        starts, order, value = [], [], x.copy()
        at = int(5 * fs)
        while at < n - 12 * fs:
            what = rng.integers(5)
            if what == 0:
                k = int(rng.integers(1, 5))
                keep[at : at + k] = False
                truth["filled"] += k
            elif what == 1:
                k = int(rng.integers(5, 3 * fs))
                keep[at : at + k] = False
                truth["gaps"] += 1
                starts.append(at + k)
                at += k
            elif what == 2:
                value[at] = rng.choice([np.nan, np.inf, -np.inf])
                truth["not_finite"] += 1
                truth["filled"] += 1
            elif what == 3:
                order.append(at)
                truth["rejected"] += 1
            else:
                value[at] = rng.choice([-1, 1]) * 5000
                truth["clipped"] += 1
            at += int(rng.uniform(1, 6) * fs)
        index = np.sort(np.concatenate([np.flatnonzero(keep), np.array(order, int)]))
        to, y, flags, count_ = stream(s, t[index], value[index], fixed=bool(i % 2))
        wrong += sum(count_[k] != v for k, v in truth.items()) + count_["overruns"]
        # place of every output in the original signal
        place = np.arange(n)
        for a in starts:
            place = place[(place >= a) | (place < a - _gap(keep, a))]
        if len(place) != len(y):
            wrong += 1
            continue
        first = np.concatenate([[0], np.flatnonzero(flags & 8)[1:], [len(y)]]).astype(int)
        for a, b in zip(first[:-1], first[1:]):
            part = np.flatnonzero((flags[a:b] & 2) == 0) + a
            # the same samples, but the filter has seen the whole signal without the long gap
            if len(part) and a:
                clean = x.copy()
                clean[place] = np.where(np.isfinite(value[place]) & keep[place], np.clip(value[place], -1000, 1000), np.nan)
                bad = np.isnan(clean)
                clean[bad] = np.interp(np.flatnonzero(bad), np.flatnonzero(~bad), clean[~bad])
                ref = sg.sosfilt(reference(s), clean)
                after.append(float(np.max(abs(y[part] - ref[place[part]])) / 200))
                times.append(count_["warm_up"] / fs)
        ends.append(bool(np.isfinite(y).all()))
    return {"wrong_decisions": wrong, "all_finite": all(ends), "error_after_warm_up": max(after), "long_gaps": len(after), "longest_warm_up_s": max(times)}


def _gap(keep: np.ndarray, end: int) -> int:
    k = 0
    while not keep[end - 1 - k]:
        k += 1
    return k


def recordings(subjects: list[int], seed: int) -> dict:
    data.fetch(subjects)
    rng = np.random.default_rng(seed)
    err, band_err, gain, alpha = {"float": [], "fixed": []}, [], [], []
    for subject in subjects:
        power = []
        for r in (1, 2):
            x, fs = data.load(subject, r)
            if fs != 160:
                raise SystemExit(f"subject {subject}: {fs} samples per second")
            s = spec("bandpass", 4, fs, 0.5, 40.0, 60.0)
            t = (np.arange(len(x)) * 6250).astype(np.uint32)
            start = sg.sosfilt_zi(reference(s)) * x[0]
            ref = sg.sosfilt(reference(s), x, zi=start)[0]
            hum = 50 * np.sin(2 * np.pi * 60 * np.arange(len(x)) / fs + rng.uniform(0, 6))
            for k in err:
                y = stream(s, t, x, fixed=k == "fixed")[1]
                err[k].append(float(db(rms(y - ref) / rms(ref))))
                z = stream(s, t, x + hum, fixed=k == "fixed")[1]
                n = int(5 * fs)
                gain.append(float(db(rms(ref[n:]) / rms((z - ref)[n:])) - db(rms(x - x.mean()) / rms(hum))))
            p = welch(y, 256, fs)
            q = sg.welch(ref, fs, "hann", 256, detrend=False)[1]
            f = np.arange(129) * fs / 256
            for lo, hi in BANDS.values():
                m = (f >= lo) & (f < hi)
                band_err.append(float(abs(p[m].sum() / q[m].sum() - 1)))
            m = (f >= 8) & (f < 13)
            power.append(float(p[m].sum()))
        alpha.append(power[1] > power[0])
    return {
        "subjects": subjects,
        "error_db": {k: max(v) for k, v in err.items()},
        "band_power_error": max(band_err),
        "hum_gain_db": min(gain),
        "more_alpha_with_eyes_closed": f"{sum(alpha)} of {len(alpha)}",
    }


def main() -> None:
    p = argparse.ArgumentParser()
    p.add_argument("commit")
    p.add_argument("--out", required=True)
    p.add_argument("--rehearsal", action="store_true", help="only the development recordings")
    a = p.parse_args()
    if not re.fullmatch(r"[0-9a-f]{40}", a.commit):
        raise SystemExit("full commit hash needed")
    seed = int(hashlib.sha256(a.commit.encode()).hexdigest()[:12], 16)
    first = json.loads((ROOT / "results/heldout_1.json").read_text(encoding="utf8"))["recordings"]["subjects"]
    pool = [s for s in range(6, 110) if s not in data.OTHER_RATE and s not in first]
    subjects = sorted(int(s) for s in np.random.default_rng(seed).choice(pool, 20, replace=False))
    if a.rehearsal:
        subjects = data.DEVELOPMENT
    r = {
        "filters": filters(seed + 1, 500),
        "fir": fir_filters(seed + 2, 200),
        "notch": notches(seed + 3, 40),
        "long": long_runs(seed + 4),
        "streams": streams(seed + 5, 100),
        "recordings": recordings(subjects, seed + 6),
        "target": target.measure(),
    }
    chip = r["target"]
    slow = max(chip["filters"][k]["instructions_per_sample"] for k in ("stream_float", "stream_fixed"))
    e = r["filters"]["error_db"]
    values = {
        "D1": r["filters"]["response_db"],
        "D2": r["filters"]["over_0_db"],
        "D3": e["float"]["worst"],
        "D4": e["fixed"]["worst"],
        "D5": r["filters"]["largest_error"],
        "D6": r["filters"]["error_above_1_percent"]["fraction float"],
        "D7": e["biquads float"]["worst"] - e["float"]["worst"],
        "D8": max(r["fir"]["ripple_float_db"], r["fir"]["ripple_q15_db"]),
        "D9": max(r["fir"]["missing_float_db"], r["fir"]["missing_q15_db"]),
        "D10": max(r["notch"].values()),
        "D11": r["long"]["error_after_a_million"],
        "D12": r["long"]["left_after_silence"],
        "D13": r["streams"]["wrong_decisions"],
        "D14": r["streams"]["error_after_warm_up"],
        "D15": max(r["recordings"]["error_db"].values()),
        "D16": r["recordings"]["band_power_error"],
        "D17": r["recordings"]["hum_gain_db"],
        "D18": sum(not f["same_as_pc"] for f in chip["filters"].values()),
        "D19": slow,
        "D20": chip["flash"],
        "D21": sum(chip["ram_bytes"][k] for k in ("stream", "spectrum")),
    }
    criteria = json.loads((ROOT / "configs/criteria.json").read_text(encoding="utf8"))
    verdict = []
    for c in criteria:
        sign, limit = c["limit"].split()
        v = float(f"{values[c['id']]:.4g}")
        verdict.append(c | {"value": v, "met": bool(OPS[sign](v, float(limit)))})
        print(f"{c['id']:>4} {'met   ' if verdict[-1]['met'] else 'MISSED'} {v:>10} {c['limit']:>10}  {c['what']}")
    print(f"{sum(c['met'] for c in verdict)} of {len(verdict)} limits met")
    out = {"freeze_commit": a.commit, "criteria": verdict} | r
    path = ROOT / a.out
    path.parent.mkdir(exist_ok=True)
    path.write_text(json.dumps(out, indent=1) + "\n", encoding="utf8", newline="\n")


if __name__ == "__main__":
    main()
