"""Offline tests for the GhostTune VST3 using pedalboard. Usage: python test_plugin.py path/to/GhostTune.vst3"""
import sys, numpy as np, pedalboard
from scipy import signal

SR = 48000
rng = np.random.default_rng(0)

def synth_voice(f0, sr=SR):
    """Glottal-ish pulse train through vowel formants, with breath noise."""
    phase = np.cumsum(f0 / sr)
    saw = 2 * (phase % 1.0) - 1
    src = signal.lfilter([1], [1, -0.97], np.diff(saw, prepend=0) * -1)  # pulse-ish, tilted
    v = np.zeros_like(src)
    for fc, bw, g in ((700, 80, 1.0), (1220, 90, 0.6), (2600, 120, 0.3)):
        r = np.exp(-np.pi * bw / sr); th = 2 * np.pi * fc / sr
        v += g * signal.lfilter([1 - r], [1, -2 * r * np.cos(th), r * r], src)
    v += rng.normal(0, 0.002, len(v))
    v /= np.max(np.abs(v)) * 2
    return v.astype(np.float32)

def contour():
    segs = []
    def seg(sec, f): segs.append(np.full(int(sec * SR), f, float))
    seg(1.0, 218.0)                                   # A3 slightly flat (-16 ct)
    seg(1.0, 252.0)                                   # between B3 and C4 (B3 +36 ct)
    segs.append(np.geomspace(258, 300, SR))           # glide C4 -> D4-ish
    t = np.arange(SR) / SR
    segs.append(332 * 2 ** (0.4 * np.sin(2 * np.pi * 5.5 * t) / 12))  # E4 +13ct with +/-40ct vibrato
    return np.concatenate(segs)

def yin_track(x, sr=SR, W=2048, hop=256, fmin=70, fmax=900):
    out = []
    for s in range(0, len(x) - W, hop):
        fr = x[s:s + W].astype(float)
        if np.sqrt(np.mean(fr ** 2)) < 1e-3: out.append(np.nan); continue
        tmax = int(sr / fmin); tmin = int(sr / fmax)
        d = np.array([np.sum((fr[:W - tmax] - fr[t:t + W - tmax]) ** 2) for t in range(tmax + 1)])
        cm = d.copy(); cm[1:] = d[1:] * np.arange(1, tmax + 1) / np.maximum(np.cumsum(d[1:]), 1e-12); cm[0] = 1
        cand = np.where(cm[tmin:] < 0.15)[0]
        if cand.size == 0: out.append(np.nan); continue
        t = cand[0] + tmin
        while t + 1 <= tmax and cm[t + 1] < cm[t]: t += 1
        a, b, c = cm[t - 1], cm[t], cm[t + 1] if t + 1 <= tmax else cm[t]
        den = a - 2 * b + c
        tt = t + (0.5 * (a - c) / den if abs(den) > 1e-12 else 0)
        out.append(69 + 12 * np.log2(sr / tt / 440))
    return np.array(out)

C_MAJOR = {0, 2, 4, 5, 7, 9, 11}

def cents_off_scale(m, scale=C_MAJOR):
    res = []
    for v in m:
        if np.isnan(v): continue
        cands = [n for n in range(int(v) - 2, int(v) + 3) if n % 12 in scale]
        n = min(cands, key=lambda n: abs(v - n))
        res.append((v - n) * 100)
    return np.array(res)

def run(plug, x, **params):
    for k, v in params.items():
        setattr(plug, k, v)
    plug.reset()
    return plug(np.vstack([x, x]), SR)[0]

def main(path):
    plug = pedalboard.load_plugin(path)
    f0 = contour()
    x = synth_voice(f0)
    m_in = yin_track(x)
    ok = True
    print(f"input : median |dev| from C major = {np.median(np.abs(cents_off_scale(m_in))):5.1f} ct, "
          f"p95 = {np.percentile(np.abs(cents_off_scale(m_in)), 95):5.1f} ct")

    tests = {
        "hard tune (0 ms)": dict(retune_speed_ms="0 ms (hard)", humanize=0, flex_tune=0, correction_amount=100, transpose_st="0 st", formant_st="0.0 st", mix=100),
        "melodic (8 ms)":   dict(retune_speed_ms="8.0 ms"),
        "natural (60 ms, flex 30, humanize 50)": dict(retune_speed_ms="60 ms", humanize=50, flex_tune=30, correction_amount=90),
    }
    common = dict(key="C", scale="Major", input_type="Alto / Tenor")
    for name, prm in tests.items():
        y = run(plug, x, **common, **prm)
        assert np.all(np.isfinite(y)), "NaN in output"
        m = yin_track(y)
        dev = np.abs(cents_off_scale(m))
        voiced = np.mean(~np.isnan(m))
        # vibrato kept? std of pitch in last second (E4 section)
        last = m[-int(SR / 256 * 0.8):]
        vib = np.nanstd(last) * 100
        print(f"{name:40s}: median |dev| {np.median(dev):5.1f} ct, p95 {np.percentile(dev, 95):5.1f} ct, "
              f"vibrato std {vib:5.1f} ct, voiced {voiced:4.0%}, peak {np.max(np.abs(y)):.2f}")
        if name.startswith("hard") and np.median(dev) > 5: ok = False

    # transpose +7 with hard tune: should land 7 semitones up and still in C major (+7 from C major = G major; check G major)
    y = run(plug, x, **common, retune_speed_ms="0 ms (hard)", humanize=0, flex_tune=0, correction_amount=100, transpose_st="+7 st")
    m = yin_track(y); mi = yin_track(x)
    shift = np.nanmedian(m - mi)
    print(f"transpose +7                            : median shift {shift:5.2f} st")
    if abs(shift - 7) > 0.6: ok = False
    # formant shift must not change pitch
    y = run(plug, x, **common, retune_speed_ms="0 ms (hard)", transpose_st="0 st", formant_st="+4.0 st")
    print(f"formant +4 (pitch should stay tuned)    : median |dev| {np.median(np.abs(cents_off_scale(yin_track(y)))):5.1f} ct")
    # latency compensation: dry path (mix 0) should line up with input
    y = run(plug, x, **common, formant_st="0.0 st", mix=0)
    lag = np.argmax(signal.correlate(y[:SR], x[:SR], mode="full")) - (SR - 1)
    print(f"mix 0 (dry) alignment vs input          : {lag} samples offset")
    plug.mix = 100
    ok &= test_presets(plug, x)
    ok &= test_harmony(plug, x)
    print("PASS" if ok else "FAIL")
    return ok

def test_presets(plug, x):
    """Render every factory preset: no NaNs, no blow-ups, not silent, level within reason."""
    ok = True
    names = plug.parameters["program"].valid_values
    rms_in = np.sqrt(np.mean(x ** 2))
    print(f"\n{len(names)} presets:")
    for name in names:
        plug.program = name
        plug.key = "C"; plug.scale = "Major"
        plug.reset()
        y = plug(np.vstack([x, x]), SR)
        finite = bool(np.all(np.isfinite(y)))
        peak = float(np.max(np.abs(y))) if finite else float("inf")
        rms = float(np.sqrt(np.mean(y ** 2))) if finite else 0.0
        gain = 20 * np.log10(rms / rms_in + 1e-12)
        bad = (not finite) or peak > 2.5 or gain < -18 or gain > 14
        ok &= not bad
        print(f"  {'FAIL' if bad else 'ok  '} {name:55s} peak {peak:5.2f}  level {gain:+5.1f} dB")
    return ok

def test_harmony(plug, x):
    """Octave-up harmony voice should add energy one octave above the tuned voice."""
    plug.program = names0 = plug.parameters["program"].valid_values[0]  # Hard Tune, fx off
    plug.key = "C"; plug.scale = "Major"
    plug.reset(); dry = plug(np.vstack([x, x]), SR)[0]
    plug.voice_1_interval = 12.0; plug.voice_1_level = 100.0; plug.voice_1_pan = "C"
    plug.reset(); y = plug(np.vstack([x, x]), SR)[0]
    harm = y - dry
    m = yin_track(harm); m0 = yin_track(dry)
    diff = np.nanmedian(m - m0)
    print(f"\nharmony +12 voice: median pitch above lead = {diff:5.2f} st")
    plug.voice_1_level = 0.0
    return abs(diff - 12) < 0.5

if __name__ == "__main__":
    sys.exit(0 if main(sys.argv[1]) else 1)
