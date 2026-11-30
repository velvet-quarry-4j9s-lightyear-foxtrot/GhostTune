"""Low-level DSP building blocks for GhostMix.

All audio is handled as numpy arrays shaped (2, n_samples), float64, stereo.
"""
from __future__ import annotations

import numpy as np
from scipy import signal
import pyloudnorm as pyln
from pedalboard import (
    Pedalboard, Compressor, PeakFilter, HighShelfFilter, LowShelfFilter,
    Reverb, Chorus, Distortion,
)

EPS = 1e-12


# ----------------------------------------------------------------- helpers
def db(x):
    return 20.0 * np.log10(np.maximum(np.abs(x), EPS))


def undb(d):
    return 10.0 ** (np.asarray(d) / 20.0)


def peak_db(x) -> float:
    return float(db(np.max(np.abs(x)))) if x.size else -120.0


def lufs(x: np.ndarray, sr: int) -> float:
    """Integrated loudness (ITU-R BS.1770-4, gated). Returns -inf for silence."""
    if x.shape[1] < int(0.5 * sr):
        x = np.pad(x, ((0, 0), (0, int(0.5 * sr) - x.shape[1])))
    meter = pyln.Meter(sr)
    try:
        return float(meter.integrated_loudness(x.T))
    except Exception:
        return float("-inf")


def true_peak_db(x: np.ndarray) -> float:
    """4x oversampled peak (approximates dBTP)."""
    up = signal.resample_poly(x, 4, 1, axis=1)
    return peak_db(up)


def run_board(x: np.ndarray, sr: int, plugins) -> np.ndarray:
    if not plugins:
        return x
    y = Pedalboard(list(plugins))(x.astype(np.float32), sr)
    return y.astype(np.float64)


def highpass(x, sr, f, order=4):
    sos = signal.butter(order, f, "highpass", fs=sr, output="sos")
    return signal.sosfilt(sos, x, axis=-1)


def lowpass(x, sr, f, order=2):
    f = min(f, sr * 0.45)
    sos = signal.butter(order, f, "lowpass", fs=sr, output="sos")
    return signal.sosfilt(sos, x, axis=-1)


def eq(x, sr, bands):
    """bands: list of (kind, freq, gain_db, q) with kind in peak/hs/ls."""
    plugs = []
    for kind, f, g, q in bands:
        if abs(g) < 0.05:
            continue
        f = float(min(f, sr * 0.45))
        if kind == "peak":
            plugs.append(PeakFilter(cutoff_frequency_hz=f, gain_db=float(g), q=float(q)))
        elif kind == "hs":
            plugs.append(HighShelfFilter(cutoff_frequency_hz=f, gain_db=float(g), q=float(q)))
        elif kind == "ls":
            plugs.append(LowShelfFilter(cutoff_frequency_hz=f, gain_db=float(g), q=float(q)))
    return run_board(x, sr, plugs)


# ------------------------------------------------------------ stereo tools
def to_mono(x):
    m = x.mean(axis=0)
    return np.vstack([m, m])


def set_width(x, w):
    m = (x[0] + x[1]) * 0.5
    s = (x[0] - x[1]) * 0.5 * w
    return np.vstack([m + s, m - s])


def pan(x, p):
    """Constant-power pan/balance, p in [-1, 1]. Center = unity on both sides."""
    p = float(np.clip(p, -1, 1))
    ang = (p + 1) * np.pi / 4
    gl, gr = np.cos(ang) * np.sqrt(2), np.sin(ang) * np.sqrt(2)
    return np.vstack([x[0] * gl, x[1] * gr])


def mono_below(x, sr, f=150.0):
    """Remove stereo width below f (side channel high-passed)."""
    m = (x[0] + x[1]) * 0.5
    s = (x[0] - x[1]) * 0.5
    s = highpass(s, sr, f, order=4)
    return np.vstack([m + s, m - s])


def lr4_split(x, sr, f):
    """Linkwitz-Riley 24 dB/oct crossover. low + high sums flat."""
    lp = signal.butter(2, f, "lowpass", fs=sr, output="sos")
    hp = signal.butter(2, f, "highpass", fs=sr, output="sos")
    low = signal.sosfilt(lp, signal.sosfilt(lp, x, axis=-1), axis=-1)
    high = signal.sosfilt(hp, signal.sosfilt(hp, x, axis=-1), axis=-1)
    return low, high


# --------------------------------------------------------------- dynamics
def _frame_rms(mono, hop):
    n = (len(mono) // hop) * hop
    if n == 0:
        return np.array([EPS])
    fr = mono[:n].reshape(-1, hop)
    return np.sqrt(np.mean(fr ** 2, axis=1) + EPS)


def compress_to_gr(x, sr, ratio, attack_ms, release_ms, target_gr_db):
    """Find the compressor threshold that gives ~target dB of gain reduction on
    the loud parts (what a GR meter shows on hits/phrases). Returns (y, threshold, gr)."""
    hop = max(1, int(sr * 0.05))
    rin = _frame_rms(x.mean(axis=0), hop)
    top = db(rin.max())
    loud = db(rin) > top - 10
    pk = peak_db(x)

    def run(th):
        return run_board(x, sr, [Compressor(threshold_db=float(th), ratio=float(ratio),
                                            attack_ms=float(attack_ms), release_ms=float(release_ms))])

    def gr_of(y):
        rout = _frame_rms(y.mean(axis=0), hop)
        k = min(len(rin), len(rout))
        return float(np.mean(db(rin[:k][loud[:k]]) - db(rout[:k][loud[:k]])))

    lo, hi = pk - 45.0, pk  # lo = lots of GR, hi = none
    best = (x, pk, 0.0)
    for _ in range(9):
        mid = (lo + hi) / 2
        y = run(mid)
        g = gr_of(y)
        best = (y, mid, g)
        if g > target_gr_db:
            lo = mid
        else:
            hi = mid
    return best


def _follow(env, att_c, rel_c):
    out = np.empty_like(env)
    g = 0.0
    for i, v in enumerate(env):
        c = att_c if v > g else rel_c
        g += (v - g) * c
        out[i] = g
    return out


def _block_env(mono, sr, block, att_ms, rel_ms):
    nb = int(np.ceil(len(mono) / block))
    padded = np.pad(np.abs(mono), (0, nb * block - len(mono)))
    pk = padded.reshape(nb, block).max(axis=1)
    bs = block / sr
    att_c = 1 - np.exp(-bs / max(att_ms / 1000, 1e-5))
    rel_c = 1 - np.exp(-bs / max(rel_ms / 1000, 1e-5))
    return _follow(pk, att_c, rel_c), nb


def _blocks_to_samples(g_blocks, block, n):
    centers = np.arange(len(g_blocks)) * block + block / 2
    return np.interp(np.arange(n), centers, g_blocks)


def duck(x, sr, key, depth_db, att_ms=1.0, rel_ms=100.0):
    """Sidechain-style ducking of x whenever key (e.g. kick) hits. Returns (y, avg_gr_on_hits)."""
    if depth_db <= 0:
        return x, 0.0
    block = 32
    env, nb = _block_env(key.mean(axis=0), sr, block, att_ms, rel_ms)
    active = env[env > env.max() * 0.01]
    ref = np.percentile(active, 95) if active.size else env.max() + EPS
    amt = np.clip(env / (ref + EPS), 0, 1)
    gr = depth_db * amt
    g = _blocks_to_samples(undb(-gr), block, x.shape[1])
    hits = gr[amt > 0.8]
    return x * g, float(hits.mean()) if hits.size else 0.0


def deess(x, sr, lo=5000.0, hi=10000.0, max_db=6.0, ratio=4.0):
    """Split-band de-esser. Returns (y, avg_reduction_on_esses)."""
    hi = min(hi, sr * 0.45)
    sos = signal.butter(2, [lo, hi], "bandpass", fs=sr, output="sos")
    band = signal.sosfiltfilt(sos, x, axis=-1)
    block = 32
    env, nb = _block_env(band.mean(axis=0), sr, block, 1.0, 60.0)
    active = env[env > env.max() * 0.003]
    if active.size < 10:
        return x, 0.0
    thr = db(np.percentile(active, 85))
    over = np.maximum(0.0, db(env) - thr)
    gr = np.minimum(max_db, over * (1 - 1 / ratio))
    g = _blocks_to_samples(undb(-gr), block, x.shape[1])
    y = x - band * (1 - g)
    hits = gr[gr > 0.5]
    return y, float(hits.mean()) if hits.size else 0.0


def soft_clip(x, shave_db):
    """tanh soft clipper that shaves roughly `shave_db` off the peaks; quiet parts untouched."""
    if shave_db <= 0:
        return x
    pk = np.max(np.abs(x))
    if pk < EPS:
        return x
    d = float(undb(shave_db))
    return np.tanh(x * d / pk) * pk / d


def saturate_parallel(x, amount):
    """Gentle tape-ish saturation blended in parallel (amount 0..1)."""
    if amount <= 0:
        return x
    pk = np.max(np.abs(x)) + EPS
    wet = np.tanh(x / pk * 2.0) * pk / 2.0 * 1.3
    return x * (1 - amount) + wet * amount


def limiter(x, sr, ceiling_db=-1.0, release_ms=80.0, lookahead_ms=5.0, pk=None):
    """Look-ahead true-peak-aware brickwall limiter. Returns (y, max_gr_db, avg_gr_db).
    `pk` may be a precomputed per-sample oversampled peak array for x (for speed)."""
    n = x.shape[1]
    ceiling = float(undb(ceiling_db))
    if pk is None:
        pk = oversampled_peaks(x)
    req = np.minimum(1.0, ceiling / (pk + EPS))
    B = 16
    nb = int(np.ceil(n / B))
    req_b = np.pad(req, (0, nb * B - n), constant_values=1.0).reshape(nb, B).min(axis=1)
    L = max(1, int(np.ceil(lookahead_ms / 1000 * sr / B)))
    win = np.lib.stride_tricks.sliding_window_view(np.pad(req_b, (0, L), constant_values=1.0), L + 1)
    m = win.min(axis=1)
    rc = 1 - np.exp(-B / (release_ms / 1000 * sr))
    g = np.empty_like(m)
    cur = 1.0
    for i, v in enumerate(m):
        cur = cur + (1.0 - cur) * rc
        if v < cur:
            cur = v
        g[i] = cur
    # pad the past with the first gain value so a hit at t=0 is still caught
    gs = np.convolve(np.pad(g, (L, 0), constant_values=g[0]), np.ones(L + 1) / (L + 1), mode="valid")[:nb]
    gs = np.minimum(gs, np.append(gs[1:], gs[-1]))
    gain = _blocks_to_samples(gs, B, n)
    y = x * gain
    # safety: sample-level hard ceiling
    y = np.clip(y, -ceiling, ceiling)
    grs = -db(gs)
    return y, float(grs.max()), float(grs[grs > 0.1].mean()) if np.any(grs > 0.1) else 0.0


def oversampled_peaks(x):
    n = x.shape[1]
    up = np.abs(signal.resample_poly(x, 4, 1, axis=1)).max(axis=0)
    up = np.pad(up, (0, max(0, n * 4 - len(up))))[: n * 4]
    return np.maximum(up.reshape(n, 4).max(axis=1), np.abs(x).max(axis=0))


def limit_to_lufs(x, sr, target_lufs, ceiling_db, release_ms=80.0):
    """Binary-search input gain into the limiter until integrated loudness hits target."""
    pk = oversampled_peaks(x)
    lo, hi = -24.0, 30.0
    best = None
    for _ in range(12):
        gdb = (lo + hi) / 2
        g = float(undb(gdb))
        y, mx, avg = limiter(x * g, sr, ceiling_db, release_ms, pk=pk * g)
        L = lufs(y, sr)
        if best is None or abs(L - target_lufs) < abs(best[4] - target_lufs):
            best = (y, gdb, mx, avg, L)
        if abs(L - target_lufs) < 0.08:
            break
        if L < target_lufs:
            lo = gdb
        else:
            hi = gdb
    y, gdb, mx, avg, L = best
    tp = true_peak_db(y)
    if tp > ceiling_db:  # tiny inter-sample overshoot: trim it
        y = y * float(undb(ceiling_db - tp - 0.02))
        L = lufs(y, sr)
        tp = true_peak_db(y)
    return y, dict(input_gain_db=gdb, limiter_max_gr_db=mx, limiter_avg_gr_db=avg,
                   lufs=L, true_peak_db=tp)


# ------------------------------------------------------------- space / fx
def reverb_return(x, sr, room, damping, predelay_ms, lo_cut, hi_cut, mod=0.0):
    pd = int(predelay_ms / 1000 * sr)
    xin = np.pad(x, ((0, 0), (pd, 0)))[:, : x.shape[1]]
    plugs = [Reverb(room_size=room, damping=damping, wet_level=1.0, dry_level=0.0, width=1.0)]
    if mod > 0:
        plugs.append(Chorus(rate_hz=0.25, depth=mod, centre_delay_ms=12.0, feedback=0.0, mix=0.5))
    y = run_board(xin, sr, plugs)
    y = highpass(y, sr, lo_cut, order=2)
    y = lowpass(y, sr, hi_cut, order=2)
    return y


def pingpong(x, sr, delay_s, feedback=0.25, repeats=8, lp=5000.0, hp=200.0):
    m = x.mean(axis=0)
    out = np.zeros((2, len(m)))
    d = int(delay_s * sr)
    if d <= 0 or d >= len(m):
        return out
    for k in range(1, repeats + 1):
        s = k * d
        if s >= len(m):
            break
        out[(k + 1) % 2, s:] += m[:-s] * feedback ** (k - 1)
    out = highpass(out, sr, hp, order=2)
    return lowpass(out, sr, lp, order=2)


def chorus(x, sr, mix, depth=0.2):
    if mix <= 0:
        return x
    return run_board(x, sr, [Chorus(rate_hz=0.8, depth=depth, centre_delay_ms=7.0, feedback=0.0, mix=mix)])


def distortion(x, sr, drive_db):
    return run_board(x, sr, [Distortion(drive_db=drive_db)])


def match_lufs(x, sr, target, current=None):
    cur = lufs(x, sr) if current is None else current
    if not np.isfinite(cur):
        return x, 0.0
    g = target - cur
    return x * float(undb(g)), g
