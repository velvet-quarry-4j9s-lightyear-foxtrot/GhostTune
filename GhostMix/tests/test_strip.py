"""Render every GhostMix instrument preset through the real VST3 (pedalboard) and check it behaves.
Usage: python test_strip.py path/to/GhostMix.vst3 stems_dir"""
import sys, numpy as np, pedalboard, soundfile as sf, pyloudnorm as pyln
from scipy import signal

plug = pedalboard.load_plugin(sys.argv[1])
stems = sys.argv[2]
def load(name, sr=48000):
    x, s = sf.read(f"{stems}/{name}", always_2d=True)
    x = signal.resample_poly(x, sr, s, axis=0) if s != sr else x
    x = x.T.astype(np.float32)
    if x.shape[0] == 1: x = np.vstack([x, x])
    return x
SR = 48000
src = {k: load(v) for k, v in {"kick": "Kick.wav", "snare": "Snare.wav", "hats": "Hi Hats.wav", "808": "808.wav", "keys": "Piano.wav", "vox": "Lead Vocals.wav", "adlib": "Adlibs.wav"}.items()}
n = min(x.shape[1] for x in src.values())
mixdown = sum(x[:, :n] for x in src.values())
pick = {"Kick": "kick", "Snare": "snare", "Clap": "snare", "Hi-Hats": "hats", "Open Hat / Cymbals": "hats", "Percussion": "hats", "Drum Bus": "kick",
        "808": "808", "Bass": "808", "Lead Vocal": "vox", "Backing Vocals": "vox", "Ad-libs": "adlib", "Vocal Bus": "vox",
        "Piano / Keys": "keys", "Synth Lead": "keys", "Pad": "keys", "Bells / Pluck": "keys", "Guitar": "keys", "Strings": "keys",
        "Full Beat (2-track)": "mix", "FX / Risers": "keys", "Music Bus": "keys", "Master": "mix", "Blank (everything off)": "vox"}
meter = pyln.Meter(SR)
def lufs(x): return meter.integrated_loudness(x.T.astype(np.float64))
def tp(x): return 20 * np.log10(np.abs(signal.resample_poly(x, 4, 1, axis=1)).max() + 1e-12)
print("params:", len(plug.parameters), " programs:", len(plug.parameters["program"].valid_values) if "program" in plug.parameters else "n/a")
ok = True
for name in plug.parameters["program"].valid_values:
    plug.program = name
    x = mixdown if pick[name] == "mix" else src[pick[name]]
    x = x / (10 ** ((lufs(x) + 20) / 20))           # feed everything at -20 LUFS
    plug.reset()
    y = plug(x, SR)
    fin = bool(np.all(np.isfinite(y)))
    lo = lufs(y) if fin else float("nan")
    pk = 20 * np.log10(np.abs(y).max() + 1e-12) if fin else float("inf")
    bad = (not fin) or pk > 6 or not (-45 < lo < -3)
    ok &= not bad
    print(f"  {'FAIL' if bad else 'ok  '} {name:24s} out {lo:6.1f} LUFS  peak {pk:5.1f} dBFS")

# master preset with drive: limiter must hold the true-peak ceiling
plug.program = "Master"; plug.limiter_drive = 12.0
x = mixdown / (10 ** ((lufs(mixdown) + 16) / 20))
plug.reset(); y = plug(x, SR)
t = tp(y[:, SR:])
print(f"Master + 12 dB drive: {lufs(y):.1f} LUFS, true peak {t:.2f} dBTP (ceiling -1.0)")
ok &= t <= -0.85

# latency + compare: bypass (level matched) must line up with the input
plug.program = "Lead Vocal"; plug.compare_bypass_level_matched = True
x = src["vox"] / 4
plug.reset(); y = plug(x, SR)
lag = np.argmax(signal.correlate(y[0, :SR * 2], x[0, :SR * 2], mode="full")) - (SR * 2 - 1)
print("compare-mode alignment vs input:", lag, "samples (pedalboard compensates the reported latency)")
plug.compare_bypass_level_matched = False
ok &= abs(lag) <= 1
print("PASS" if ok else "FAIL")
sys.exit(0 if ok else 1)
