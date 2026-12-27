"""Python access to the C++ engine, for the evaluation."""

import ctypes as ct
import pathlib

import numpy as np

ROOT = pathlib.Path(__file__).resolve().parent.parent
KINDS = ["lowpass", "highpass", "bandpass"]
KERNELS = {"float": 0, "fixed": 1, "double": 2, "fraction float": 3, "biquads float": 4, "biquads 16 bit": 5, "fraction double": 6}
COUNTERS = ["accepted", "filled", "gaps", "rejected", "not_finite", "clipped", "overruns", "warm_up"]
D, F, N = ct.POINTER(ct.c_double), ct.c_double, ct.c_int


def _load() -> ct.CDLL:
    names = [ROOT / "build/cmake" / n for n in ("edsp_host.dll", "libedsp_host.dll", "libedsp_host.so", "libedsp_host.dylib")]
    lib = ct.CDLL(str(next(p for p in names if p.exists())))
    f = [N, N, F, F, F, F, F]
    lib.design.argtypes = [*f, D]
    lib.settling.argtypes, lib.settling.restype = [*f, F], ct.c_long
    lib.filter.argtypes = [N, *f, D, D, N]
    lib.fir_filter.argtypes = [N, N, N, F, F, F, F, D, D, D, N]
    lib.stream.argtypes = [N, *f, F, N, ct.c_void_p, D, N, ct.c_void_p, D, ct.c_void_p, ct.c_void_p]
    lib.welch.argtypes = [N, F, D, N, D]
    lib.speed.argtypes, lib.speed.restype = [N, N], F
    return lib


LIB = _load()


def ptr(a: np.ndarray):
    return a.ctypes.data_as(D)


class DesignError(ValueError):
    pass


def spec(kind="bandpass", order=4, fs=250.0, f1=0.5, f2=40.0, notch=0.0, q=30.0) -> tuple:
    return (KINDS.index(kind), order, fs, f1, f2, notch, q)


def _ok(code: int) -> int:
    if code < 0:
        raise DesignError(["", "sample rate", "frequency", "order", "quality", "unstable", "gain", "space"][-code])
    return code


def design(s: tuple) -> np.ndarray:
    out = np.zeros(48)
    n = _ok(LIB.design(*s, ptr(out)))
    return out[: 6 * n].reshape(n, 6)


def run(kernel: str, s: tuple, x: np.ndarray) -> np.ndarray:
    x = np.ascontiguousarray(x, float)
    y = np.empty_like(x)
    _ok(LIB.filter(KERNELS[kernel], *s, ptr(x), ptr(y), len(x)))
    return y


def fir(kind: str, taps: int, att: float, fs: float, f1: float, f2: float, x: np.ndarray, fixed=False) -> tuple[np.ndarray, np.ndarray]:
    x = np.ascontiguousarray(x, float)
    y, h = np.empty_like(x), np.zeros(taps)
    _ok(LIB.fir_filter(int(fixed), KINDS.index(kind), taps, att, fs, f1, f2, ptr(h), ptr(x), ptr(y), len(x)))
    return h, y


def stream(s: tuple, t: np.ndarray, x: np.ndarray, fixed=False, full=1000.0, max_fill=4):
    t, x = np.ascontiguousarray(t, np.uint32), np.ascontiguousarray(x, float)
    m = len(x) * 17
    to, y, flags, c = np.empty(m, np.uint32), np.empty(m), np.empty(m, np.uint8), np.empty(8, np.uint32)
    n = _ok(LIB.stream(int(fixed), *s, full, max_fill, t.ctypes.data, ptr(x), len(x), to.ctypes.data, ptr(y), flags.ctypes.data, c.ctypes.data))
    return to[:n], y[:n], flags[:n], dict(zip(COUNTERS, c.tolist()))


def welch(x: np.ndarray, length: int, fs: float) -> np.ndarray:
    x = np.ascontiguousarray(x, float)
    p = np.empty(length // 2 + 1)
    if LIB.welch(length, fs, ptr(x), len(x), ptr(p)) < 1:
        raise ValueError("length")
    return p


