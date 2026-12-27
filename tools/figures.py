"""Figures of the README. Needs the recordings of the development persons."""

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np
from scipy import signal as sg

import data
from engine import ROOT, run, spec, stream
from evaluate import db, random_signal, reference, rms

OUT = ROOT / "docs/figures"
BLUE, ORANGE, GREEN, GREY, INK = "#0068a8", "#b84a00", "#1c7c3c", "#8a949d", "#15181b"
plt.rcParams.update({"font.size": 11, "axes.spines.top": False, "axes.spines.right": False})


def accuracy() -> None:
    lines = {
        "biquads 16 bit": ("textbook: biquads, 16 bit", GREEN, "^"),
        "fraction float": ("textbook: one fraction, float", ORANGE, "s"),
        "biquads float": ("textbook: biquads, float", GREY, "D"),
        "float": ("engine, float", BLUE, "o"),
        "fixed": ("engine, fixed point 32 bit", INK, "v"),
    }
    corners = np.geomspace(1e-3, 0.1, 13)
    fs, errors = 250.0, {k: [] for k in lines}
    for c in corners:
        s = spec("bandpass", 4, fs, c * fs, 0.3 * fs)
        x = random_signal(np.random.default_rng(1), s, 40000)
        y = sg.sosfilt(reference(s), x)
        for k in lines:
            with np.errstate(all="ignore"):
                r = rms(run(k, s, x) - y) / rms(y)
            errors[k].append(min(30.0, float(db(r))) if np.isfinite(r) else 30.0)
    fig, ax = plt.subplots(figsize=(8.6, 4.8), layout="constrained")
    for k, (label, colour, marker) in lines.items():
        ax.plot(corners, errors[k], marker + "-", color=colour, ms=6, lw=1.6, label=label)
    ax.axhline(0, color="#d5dbe0", lw=1, zorder=0)
    ax.text(0.1, 2, "error as large as the signal", ha="right", color="#55606b", fontsize=9.5)
    ax.set_xscale("log")
    ax.set_xticks([1e-3, 1e-2, 1e-1], ["1/1000", "1/100", "1/10"])
    ax.set_xlabel("lower corner of the band-pass, share of the sample rate")
    ax.set_ylabel("RMS error to SciPy, dB")
    ax.set_ylim(-160, 34)
    ax.legend(frameon=False, loc="upper left", bbox_to_anchor=(1, 0.8), fontsize=10)
    fig.set_size_inches(10, 4.6)
    fig.savefig(OUT / "accuracy.png", dpi=150)


def eeg() -> None:
    x, fs = data.load(1, 2)
    n = np.arange(len(x))
    x = x + 60 * np.sin(2 * np.pi * 60 * n / fs)
    s = spec("bandpass", 4, fs, 0.5, 40.0, 60.0)
    y = stream(s, (n * 6250).astype(np.uint32), x, fixed=True)[1]
    fig, ax = plt.subplots(1, 2, figsize=(11, 3.8), layout="constrained", width_ratios=[1.5, 1])
    part = (n >= 20 * fs) & (n < 23 * fs)
    ax[0].plot(n[part] / fs, x[part], color="#c2c9cf", lw=1, label="input with 60 Hz hum")
    ax[0].plot(n[part] / fs, y[part], color=BLUE, lw=1.8, label="after notch and band-pass, fixed point")
    ax[0].set(xlabel="s", ylabel="µV")
    ax[0].legend(frameon=False, loc="lower left", bbox_to_anchor=(0, 1), ncols=2)
    for v, colour, width in ((x, "#a9b2ba", 1.2), (y, BLUE, 1.8)):
        f, p = sg.welch(v[int(5 * fs) :], fs, nperseg=512)
        ax[1].plot(f, 10 * np.log10(p + 1e-12), color=colour, lw=width)
    ax[1].set(xlabel="Hz", ylabel="dB (µV²/Hz)", ylim=(-60, 40), xlim=(0, 80))
    fig.savefig(OUT / "eeg.png", dpi=150)


def response() -> None:
    """Magnitude and delay, measured with an impulse that runs through the C++ filters."""
    fs, n = 250.0, 1 << 17
    s = spec("bandpass", 4, fs, 0.5, 40.0, 50.0)
    x = np.zeros(n)
    x[0] = 0.5
    f = np.fft.rfftfreq(n, 1 / fs)
    exact = sg.sosfreqz(reference(s), f, fs=fs)[1]
    fig, ax = plt.subplots(1, 2, figsize=(11, 3.9), layout="constrained")
    delays = {}
    for name, colour, width in (("double", "#c2c9cf", 5), ("float", BLUE, 2), ("fixed", ORANGE, 1)):
        h = exact if name == "double" else np.fft.rfft(run(name, s, x)) / 0.5
        label = {"double": "SciPy", "float": "engine, float", "fixed": "engine, fixed point"}[name]
        ax[0].semilogx(f[1:], np.maximum(db(np.abs(h[1:])), -140), color=colour, lw=width, label=label)
        delay = -np.diff(np.unwrap(np.angle(h))) / np.diff(2 * np.pi * f) * 1000
        ax[1].semilogx(f[1:], delay, color=colour, lw=width)
        delays[label] = {hz: round(float(delay[int(hz * n / fs)]), 1) for hz in (1, 2, 5, 10, 20, 30)}
    for a, ticks in zip(ax, ([0.1, 1, 10, 100], [0.5, 1, 10, 40]), strict=True):
        a.set_xticks(ticks, [f"{t:g}" for t in ticks])
        a.minorticks_off()
        a.set_xlabel("Hz")
    ax[0].set(ylabel="gain, dB", ylim=(-100, 5), xlim=(0.05, 125))
    ax[1].set(ylabel="group delay, ms", ylim=(0, 900), xlim=(0.4, 45))
    ax[0].legend(frameon=False, loc="lower center")
    fig.savefig(OUT / "response.png", dpi=150)
    print(delays)


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    response()
    accuracy()
    eeg()
