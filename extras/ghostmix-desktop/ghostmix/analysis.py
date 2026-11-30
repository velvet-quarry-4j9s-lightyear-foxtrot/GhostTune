"""Loading, stem-role detection and signal analysis."""
from __future__ import annotations

import os
import re
from math import gcd

import numpy as np
import soundfile as sf
from scipy import signal

from .dsp import db, lufs, peak_db, true_peak_db, EPS

AUDIO_EXT = (".wav", ".aif", ".aiff", ".flac", ".mp3", ".ogg")

# role id -> human label
ROLES = {
    "kick": "Kick",
    "snare": "Snare / Clap",
    "hats": "Hi-hats",
    "openhat": "Open hat / Cymbal",
    "perc": "Percussion",
    "808": "808",
    "bass": "Bass (non-808)",
    "keys": "Keys / Piano / Synth / Guitar",
    "bells": "Bells / Plucks",
    "pad": "Pad / Atmosphere",
    "vox_lead": "Lead vocal",
    "vox_back": "Backing vocal / Doubles",
    "adlib": "Ad-libs",
    "beat": "Full beat / Instrumental (2-track)",
    "fx": "FX / Risers / Transitions",
    "other": "Other",
    "fullmix": "Finished mix (master only)",
}

# ordered: first match wins
_KEYWORDS = [
    ("fullmix", r"\b(master|premaster|pre master|full ?mix|final mix|bounce|mixdown)\b"),
    ("beat", r"\b(beat|instrumental|inst|instr|2 ?trk|2 ?track|two ?track)\b"),
    ("adlib", r"(ad ?libs?|adlib|\badl\b)"),
    ("vox_back", r"(bgv|\bbvs?\b|backing|background|harmon|double|\bdbl\b|stack|\bchoir\b)"),
    ("vox_lead", r"(vox|vocal|\bvoc\b|\blead vo|\bverse\b|\bhook\b|\brap\b|\bvo\b|\bmain\b)"),
    ("808", r"808"),
    ("kick", r"(kick|\bkik\b|\bbd\b|bassdrum|bass drum)"),
    ("snare", r"(snare|\bsnr\b|clap|\brim\b|rimshot)"),
    ("openhat", r"(open ?hat|\boh\b|cymbal|crash|\bride\b)"),
    ("hats", r"(hat|\bhh\b|hihat|hi hat)"),
    ("perc", r"(perc|shaker|tamb|conga|bongo|\btoms?\b|snap|block|cowbell)"),
    ("bass", r"(bass|\bsub\b)"),
    ("bells", r"(bell|glock|celest|mallet|marimba|music ?box|pluck|kalimba|xylo)"),
    ("pad", r"(\bpad|atmo|ambien|drone|texture|\bair\b)"),
    ("fx", r"(\bfx\b|\bsfx\b|riser|sweep|impact|noise|transition|vinyl|reverse|\bsweeps?\b|downlifter|uplifter)"),
    ("keys", r"(piano|keys?\b|rhodes|organ|synth|guitar|\bgtr\b|melod|\bmel\b|chord|string|violin|cello|flute|sample|lead|arp|horn|brass|sax)"),
]


def _clean_name(path: str) -> str:
    base = os.path.splitext(os.path.basename(path))[0].lower()
    return re.sub(r"[_\-\.\(\)\[\]]+", " ", base)


def role_from_name(path: str):
    name = _clean_name(path)
    for role, pat in _KEYWORDS:
        if re.search(pat, name):
            return role
    return None


def role_from_audio(x: np.ndarray, sr: int) -> str:
    """Fallback guess from the sound itself when the file name says nothing."""
    m = x.mean(axis=0)
    if np.max(np.abs(m)) < 1e-6:
        return "other"
    f, P = signal.welch(m, sr, nperseg=4096)
    tot = P.sum() + EPS
    sub = P[f < 150].sum() / tot
    high = P[f > 5000].sum() / tot
    # duty cycle: share of 20 ms frames within 20 dB of the loudest frame
    hop = int(sr * 0.02)
    n = (len(m) // hop) * hop
    fr = np.sqrt(np.mean(m[:n].reshape(-1, hop) ** 2, axis=1) + EPS)
    act = fr[db(fr) > db(fr.max()) - 50]
    duty = np.mean(db(act) > db(fr.max()) - 20) if act.size else 0
    if sub > 0.55:
        return "kick" if duty < 0.25 else "808"
    if high > 0.5:
        return "hats"
    centroid = (f * P).sum() / tot
    if centroid < 2000 and sub > 0.2:
        return "beat"
    return "other"


def load_audio(path: str):
    data, sr = sf.read(path, always_2d=True, dtype="float64")
    x = data.T
    if x.shape[0] == 1:
        x = np.vstack([x[0], x[0]])
    elif x.shape[0] > 2:
        x = x[:2]
    return x, sr


def resample(x, sr_from, sr_to):
    if sr_from == sr_to:
        return x
    g = gcd(int(sr_from), int(sr_to))
    return signal.resample_poly(x, sr_to // g, sr_from // g, axis=1)


def describe(x, sr, tp=True):
    m = x.mean(axis=0)
    s = (x[0] - x[1]) * 0.5
    side_ratio = float(np.sqrt(np.mean(s ** 2)) / (np.sqrt(np.mean(m ** 2)) + EPS))
    return dict(
        lufs=lufs(x, sr),
        peak_db=peak_db(x),
        true_peak_db=true_peak_db(x) if tp else peak_db(x),
        stereo_width=side_ratio,  # 0 = mono
    )


def resonances(x, sr, fmin=150.0, fmax=8000.0, max_cuts=2):
    """Find narrow, persistent spectral peaks (room/ring resonances). Returns list of (freq, cut_db)."""
    m = x.mean(axis=0)
    if np.max(np.abs(m)) < 1e-6:
        return []
    f, P = signal.welch(m, sr, nperseg=8192)
    Pdb = 10 * np.log10(P + EPS)
    idx = np.where((f >= fmin) & (f <= fmax))[0]
    if idx.size < 10:
        return []
    smooth = np.empty(idx.size)
    for j, i in enumerate(idx):
        lo, hi = f[i] / 2 ** (1 / 6), f[i] * 2 ** (1 / 6)
        sel = (f >= lo) & (f <= hi)
        smooth[j] = np.median(Pdb[sel])
    excess = Pdb[idx] - smooth
    peaks, props = signal.find_peaks(excess, height=6.0)
    if peaks.size == 0:
        return []
    order = np.argsort(props["peak_heights"])[::-1]
    chosen = []
    for k in order:
        fr = float(f[idx[peaks[k]]])
        if all(abs(np.log2(fr / c[0])) > 1 / 3 for c in chosen):
            h = float(props["peak_heights"][k])
            chosen.append((fr, -min(3.0, round((h - 4) * 0.5, 1))))
        if len(chosen) >= max_cuts:
            break
    return chosen


def estimate_bpm(x, sr):
    m = x.mean(axis=0)
    hop = 512
    n = (len(m) // hop) * hop
    if n < hop * 50:
        return 140.0
    fr = np.sqrt(np.mean(m[:n].reshape(-1, hop) ** 2, axis=1) + EPS)
    onset = np.maximum(0, np.diff(np.log(fr + 1e-6)))
    onset -= onset.mean()
    ac = np.fft.irfft(np.abs(np.fft.rfft(onset, 2 * len(onset))) ** 2)[: len(onset)]
    frate = sr / hop
    lags = np.arange(int(60 * frate / 180), int(60 * frate / 70) + 1)
    lags = lags[lags < len(ac)]
    if lags.size == 0:
        return 140.0
    ac = ac / (ac[0] + EPS)
    # comb score: a true beat period also lines up at 2x, 3x, 4x the lag
    def score(l):
        tot = 0.0
        for k in (1, 2, 3, 4):
            j = int(round(l * k))
            if j < len(ac):
                tot += ac[j] / k ** 0.5
        return tot
    scores = np.array([score(l) for l in lags])
    best = lags[int(np.argmax(scores))]
    bpm = 60 * frate / best
    while bpm < 85:
        bpm *= 2
    while bpm > 170:
        bpm /= 2
    return float(round(bpm, 1))
