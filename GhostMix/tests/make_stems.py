"""Generate synthetic test stems at 140 BPM, 30 s."""
import os, sys
import numpy as np
import soundfile as sf
from scipy import signal

out = sys.argv[1]
os.makedirs(out, exist_ok=True)
sr = 44100
bpm = 140
beat = 60 / bpm
dur = 30
n = sr * dur
t = np.arange(n) / sr
rng = np.random.default_rng(1)

def hits(times, gen):
    y = np.zeros(n)
    for s in times:
        i = int(s * sr)
        g = gen()
        k = min(len(g), n - i)
        if k > 0:
            y[i:i + k] += g[:k]
    return y

def kick():
    tt = np.arange(int(0.35 * sr)) / sr
    f = 50 + 120 * np.exp(-tt * 30)
    return np.sin(2 * np.pi * np.cumsum(f) / sr) * np.exp(-tt * 9) * 0.9

def snare():
    tt = np.arange(int(0.25 * sr)) / sr
    return (rng.normal(0, 0.4, len(tt)) * np.exp(-tt * 18) + np.sin(2 * np.pi * 190 * tt) * np.exp(-tt * 25) * 0.5)

def hat():
    tt = np.arange(int(0.05 * sr)) / sr
    nz = rng.normal(0, 0.3, len(tt))
    sos = signal.butter(4, 7000, "highpass", fs=sr, output="sos")
    return signal.sosfilt(sos, nz) * np.exp(-tt * 80)

bars = int(dur / (4 * beat))
kt = [b * 4 * beat + o for b in range(bars) for o in (0, 1.5 * beat, 2.5 * beat)]
st = [b * 4 * beat + o for b in range(bars) for o in (beat, 3 * beat)]
ht = [i * beat / 2 for i in range(int(dur / (beat / 2)))]
sf.write(f"{out}/Kick.wav", hits(kt, kick), sr)
sf.write(f"{out}/Snare.wav", hits(st, snare), sr)
sf.write(f"{out}/Hi Hats.wav", hits(ht, hat) * 0.6, sr)

# 808 notes
y = np.zeros(n)
notes = [43.65, 43.65, 51.9, 38.9]
for b in range(bars):
    i = int(b * 4 * beat * sr)
    tt = np.arange(int(2 * beat * sr)) / sr
    f = notes[b % 4]
    g = np.tanh(2 * np.sin(2 * np.pi * f * tt)) * np.exp(-tt * 1.2) * 0.8
    k = min(len(g), n - i)
    y[i:i + k] += g[:k]
sf.write(f"{out}/808.wav", y, sr)

# piano chords (stereo)
chords = [[261.6, 311.1, 392.0], [233.1, 293.7, 349.2], [207.7, 261.6, 311.1], [196.0, 246.9, 293.7]]
L = np.zeros(n); R = np.zeros(n)
for b in range(bars):
    i = int(b * 4 * beat * sr)
    tt = np.arange(int(4 * beat * sr)) / sr
    g = sum(sum(np.sin(2 * np.pi * f * h * tt) / h ** 1.5 for h in range(1, 6)) for f in chords[b % 4]) * np.exp(-tt * 0.8) * 0.15
    k = min(len(g), n - i)
    L[i:i + k] += g[:k]; R[i:i + k] += np.roll(g, 30)[:k]
sf.write(f"{out}/Piano.wav", np.vstack([L, R]).T, sr)

# vocal-ish: sawtooth with vibrato, formant filters, phrase gating, sibilant bursts, a 2.2k resonance
f0 = 180 + 15 * np.sin(2 * np.pi * 5 * t) + 20 * np.sin(2 * np.pi * 0.3 * t)
saw = signal.sawtooth(2 * np.pi * np.cumsum(f0) / sr)
v = np.zeros(n)
for fc, q in ((700, 5), (1200, 6), (2600, 8)):
    b, a = signal.iirpeak(fc, q, fs=sr)
    v += signal.lfilter(b, a, saw)
b, a = signal.iirpeak(2200, 30, fs=sr)
v += signal.lfilter(b, a, saw) * 0.8
gate = (np.sin(2 * np.pi * t / (2 * beat)) > -0.2).astype(float)
gate = signal.lfilter([0.002], [1, -0.998], gate)
v *= gate
sib = np.zeros(n)
sos = signal.butter(4, 6000, "highpass", fs=sr, output="sos")
for s in np.arange(0.3, dur, beat * 1.7):
    i = int(s * sr); k = int(0.08 * sr)
    if i + k < n:
        sib[i:i + k] += signal.sosfilt(sos, rng.normal(0, 1, k)) * np.hanning(k) * 0.6
v = v * 0.2 + sib
sf.write(f"{out}/Lead Vocals.wav", v, sr)
sf.write(f"{out}/Adlibs.wav", np.roll(v, int(sr * beat)) * 0.4, sr)
print("ok")
