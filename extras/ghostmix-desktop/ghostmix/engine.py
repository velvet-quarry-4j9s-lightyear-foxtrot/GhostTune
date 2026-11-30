"""The GhostMix mix + master engine."""
from __future__ import annotations

import json
import os
import time
import zipfile
from collections import Counter
from dataclasses import dataclass, asdict, field

import numpy as np
import soundfile as sf
from scipy import signal

from . import dsp
from .analysis import (ROLES, load_audio, resample, role_from_name, role_from_audio,
                       describe, resonances, estimate_bpm)
from .presets import get_style, RETURNS, DEFAULT_STYLE

TAIL_S = 3.0
ROLE_ORDER = ["kick", "snare", "hats", "openhat", "perc", "808", "bass", "beat", "keys", "bells",
              "pad", "vox_lead", "vox_back", "adlib", "fx", "other", "fullmix"]


@dataclass
class Settings:
    style: str = DEFAULT_STYLE
    target_lufs: float = -11.0
    ceiling_dbtp: float = -1.0
    bpm: float = 0.0               # 0 = auto-detect
    reverb_amount: float = 1.0     # scales all sends
    duck_db: float = 4.0           # kick -> 808 sidechain depth
    reference_path: str | None = None
    reference_amount: float = 0.5  # 0..1 how hard to pull tone toward the reference
    match_reference_loudness: bool = False
    output_sr: int = 0             # 0 = keep project rate


@dataclass
class Stem:
    path: str
    role: str
    offset_db: float = 0.0
    name: str = ""
    log: list = field(default_factory=list)


def analyze_files(paths):
    """Return [(path, role, how)] guesses for the UI table."""
    out = []
    for p in paths:
        r = role_from_name(p)
        how = "file name"
        if r is None:
            try:
                x, sr = load_audio(p)
                r = role_from_audio(x[:, : sr * 60], sr)
                how = "sound"
            except Exception:
                r, how = "other", "unreadable?"
        out.append((p, r, how))
    if len(out) == 1 and out[0][1] not in ("fullmix",):
        p, r, how = out[0]
        if r in ("beat", "other"):
            out[0] = (p, "fullmix", "single file")
    return out


def _f(v, unit="", nd=1):
    if v is None or (isinstance(v, float) and not np.isfinite(v)):
        return "n/a"
    return f"{v:+.{nd}f}{unit}" if unit in (" dB",) else f"{v:.{nd}f}{unit}"


class Engine:
    def __init__(self, settings: Settings, progress=None):
        self.s = settings
        self.progress = progress or (lambda frac, msg: None)
        self.roles, self.busses, self.master_cfg = get_style(settings.style)
        self.report = []
        self.data = {"settings": asdict(settings), "stems": [], "master": {}}

    def say(self, line=""):
        self.report.append(line)

    # ----------------------------------------------------------- loading
    def _load_all(self, stems):
        loaded = []
        for st in stems:
            x, sr = load_audio(st.path)
            loaded.append((st, x, sr))
        rates = Counter(sr for _, _, sr in loaded)
        self.sr = rates.most_common(1)[0][0]
        n = 0
        out = []
        for st, x, sr in loaded:
            if sr != self.sr:
                x = resample(x, sr, self.sr)
                st.log.append(f"Resampled {sr} Hz -> {self.sr} Hz")
            n = max(n, x.shape[1])
            out.append((st, x))
        n += int(TAIL_S * self.sr)
        return [(st, np.pad(x, ((0, 0), (0, n - x.shape[1])))) for st, x in out], n

    # ------------------------------------------------------ stem chain
    def _process_stem(self, st: Stem, x, cfg, ctx):
        sr = self.sr
        L = st.log
        a = describe(x, sr, tp=False)
        st.input = a
        L.append(f"Input: {_f(a['lufs'], ' LUFS')}, peak {_f(a['peak_db'], ' dBFS')}, "
                 f"stereo width {a['stereo_width']:.2f} (0 = mono)")
        if not np.isfinite(a["lufs"]):
            L.append("Silent file - skipped.")
            return None
        if a["peak_db"] > -0.1:
            L.append("WARNING: input peaks at 0 dBFS - it may already be clipped. Re-export at a lower level if you can.")

        if cfg.get("mono"):
            x = dsp.to_mono(x)
            L.append("Summed to mono - keeps the center solid and low end focused.")
        if cfg.get("hp"):
            order = cfg.get("hp_order", 4)
            x = dsp.highpass(x, sr, cfg["hp"], order)
            L.append(f"High-pass {cfg['hp']} Hz ({order * 6} dB/oct) - clears rumble/low junk below where this sound lives.")
        if cfg.get("lp"):
            x = dsp.lowpass(x, sr, cfg["lp"], 2)
            L.append(f"Low-pass {cfg['lp']} Hz (12 dB/oct) - rolls the top off so it sits darker and stays out of the hats' way.")

        bands = list(cfg.get("eq", []))
        if cfg.get("pocket") and ctx["has_lead"]:
            if st.role == "beat":
                bands.append(("peak", 2500, -2.0, 1.0))
            else:
                bands.append(("peak", 3000, -1.5, 1.0))
        if cfg.get("resonance"):
            for fr, cut in resonances(x, sr, fmin=cfg.get("resonance_min", 150.0)):
                bands.append(("peak", fr, cut, 5.0))
                L.append(f"Resonance found at {fr:,.0f} Hz -> notch {cut:+.1f} dB (Q 5) - tames ringing/boxy room tone.")
        if bands:
            x = dsp.eq(x, sr, bands)
            desc = ", ".join(f"{'shelf ' if k != 'peak' else ''}{g:+.1f} dB @ {f:,.0f} Hz (Q {q})"
                             for k, f, g, q in bands if abs(g) >= 0.05 and not (k == "peak" and q == 5.0))
            if desc:
                L.append(f"EQ: {desc}.")
            if cfg.get("pocket") and ctx["has_lead"]:
                L.append("Vocal pocket: small dip at 2.5-3 kHz so the lead vocal's presence range has room.")

        if cfg.get("deess"):
            x, red = dsp.deess(x, sr, max_db=cfg["deess"])
            L.append(f"De-esser 5-10 kHz, max {cfg['deess']:.0f} dB, ratio 4:1 -> avg {red:.1f} dB off harsh 's'/'t' sounds.")
        if cfg.get("chorus"):
            x = dsp.chorus(x, sr, cfg["chorus"])
            L.append(f"Chorus {cfg['chorus'] * 100:.0f}% mix, depth 20%, 0.8 Hz - slight detune/blur at the edges.")
        if cfg.get("drive"):
            x = dsp.saturate_parallel(x, cfg["drive"])
            L.append(f"Parallel saturation {cfg['drive'] * 100:.0f}% - adds harmonics/grit without crushing transients.")
        if cfg.get("comp"):
            ratio, att, rel, gr = cfg["comp"]
            x, th, got = dsp.compress_to_gr(x, sr, ratio, att, rel, gr)
            L.append(f"Compressor {ratio}:1, attack {att} ms, release {rel} ms, threshold {th:.1f} dB "
                     f"-> {got:.1f} dB gain reduction on the loud parts (target {gr}).")
        if cfg.get("duck") and ctx.get("kick") is not None and self.s.duck_db > 0:
            x, gr = dsp.duck(x, sr, ctx["kick"], self.s.duck_db)
            L.append(f"Sidechain to kick: ducks up to {self.s.duck_db:.1f} dB (1 ms attack, 100 ms release), "
                     f"avg {gr:.1f} dB on kick hits - kick punches through the 808.")
        if cfg.get("clip"):
            before = dsp.peak_db(x)
            x = dsp.soft_clip(x, cfg["clip"])
            L.append(f"Soft clipper shaving ~{before - dsp.peak_db(x):.1f} dB off peaks - more weight at the same peak level.")
        if cfg.get("grit"):
            g = dsp.highpass(x, sr, 150, 4)
            g = dsp.eq(g, sr, [("peak", 1500, 3.0, 1.0)])
            g = dsp.distortion(g, sr, 18.0)
            g = dsp.lowpass(g, sr, 8000, 2)
            g, _ = dsp.match_lufs(g, sr, dsp.lufs(x, sr) - 6.0)
            g = g * (cfg["grit"] / 0.3)
            x = x + g
            L.append(f"808 GRIT layer: copy high-passed at 150 Hz, +3 dB @ 1.5 kHz, distorted (18 dB drive), "
                     f"low-passed 8 kHz, blended ~6 dB under the sub so it reads on phone/laptop speakers.")

        tgt = cfg["target"] + st.offset_db
        x, g = dsp.match_lufs(x, sr, tgt)
        L.append(f"Level set to {tgt:.1f} LUFS (gain {g:+.1f} dB)"
                 + (f", includes your {st.offset_db:+.1f} dB adjustment." if st.offset_db else "."))

        p = cfg.get("pan", 0.0)
        if cfg.get("alt_pan"):
            k = ctx["alt_count"].get(st.role, 0)
            ctx["alt_count"][st.role] = k + 1
            p = p if k % 2 == 0 else -p
        if cfg.get("width") and cfg["width"] != 1.0 and not cfg.get("mono"):
            x = dsp.set_width(x, cfg["width"])
            L.append(f"Stereo width x{cfg['width']:.1f} - pushes it to the edges, leaving the center for vocal/kick/808.")
        if p:
            x = dsp.pan(x, p)
            L.append(f"Pan {abs(p) * 100:.0f}% {'right' if p > 0 else 'left'}.")
        return x

    # ------------------------------------------------------------ busses
    def _process_bus(self, name, x, cfg):
        sr = self.sr
        lines = []
        if cfg.get("hp"):
            x = dsp.highpass(x, sr, cfg["hp"], 2)
            lines.append(f"high-pass {cfg['hp']} Hz")
        if cfg.get("lp"):
            x = dsp.lowpass(x, sr, cfg["lp"], 2)
            lines.append(f"low-pass {cfg['lp']} Hz")
        if cfg.get("eq"):
            x = dsp.eq(x, sr, cfg["eq"])
            lines.append(", ".join(f"{g:+.1f} dB @ {f} Hz" for _, f, g, _ in cfg["eq"]))
        if cfg.get("tape"):
            x = dsp.saturate_parallel(x, cfg["tape"])
            lines.append(f"tape-style saturation {cfg['tape'] * 100:.0f}%")
        if cfg.get("comp"):
            ratio, att, rel, gr = cfg["comp"]
            pre = dsp.lufs(x, sr)
            x, th, got = dsp.compress_to_gr(x, sr, ratio, att, rel, gr)
            x, _ = dsp.match_lufs(x, sr, pre)  # makeup gain back to where it was
            lines.append(f"glue compressor {ratio}:1, {att} ms / {rel} ms, {got:.1f} dB GR, makeup to original level")
        return x, lines

    # ------------------------------------------------------------- mixing
    def mix(self, stems):
        self.progress(0.02, "Loading stems")
        loaded, n = self._load_all(stems)
        sr = self.sr
        loaded.sort(key=lambda t: ROLE_ORDER.index(t[0].role) if t[0].role in ROLE_ORDER else 99)
        ctx = dict(has_lead=any(st.role == "vox_lead" for st, _ in loaded), kick=None, alt_count={})

        bpm = self.s.bpm
        if not bpm:
            drums = [x for st, x in loaded if st.role in ("kick", "snare", "hats", "beat", "perc")]
            src = sum(drums) if drums else sum(x for _, x in loaded)
            bpm = estimate_bpm(src[:, : sr * 90], sr)
            self.bpm_note = f"{bpm:.1f} BPM (auto-detected - set it manually if delays feel off)"
        else:
            self.bpm_note = f"{bpm:.1f} BPM (you set this)"
        self.bpm = bpm

        bus_in = {k: np.zeros((2, n)) for k in self.busses}
        direct = np.zeros((2, n))
        sends = {"plate": np.zeros((2, n)), "drown": np.zeros((2, n)), "delay": np.zeros((2, n))}
        self.printed = []

        for i, (st, x) in enumerate(loaded):
            self.progress(0.05 + 0.6 * i / max(1, len(loaded)), f"Mixing {st.name} ({ROLES[st.role]})")
            cfg = self.roles.get(st.role, self.roles["other"])
            y = self._process_stem(st, x, cfg, ctx)
            if y is None:
                continue
            if st.role == "kick":
                ctx["kick"] = y if ctx["kick"] is None else ctx["kick"] + y
            bus = cfg.get("bus")
            (bus_in[bus] if bus in bus_in else direct)[:] += y
            for k, v in cfg.get("sends", {}).items():
                amt = v * self.s.reverb_amount
                if amt > 0:
                    sends[k] += y * amt
            snd = ", ".join(f"{k.upper()} {v * self.s.reverb_amount * 100:.0f}%" for k, v in cfg.get("sends", {}).items())
            if snd:
                st.log.append(f"Sends: {snd}.")
            st.log.append(f"Routed to {bus.upper() + ' BUS' if bus else 'MASTER (direct)'}.")
            self.printed.append((st, y))

        self.progress(0.68, "Busses and reverbs")
        self.bus_logs = {}
        mixbus = direct.copy()
        for name, x in bus_in.items():
            if np.max(np.abs(x)) < 1e-9:
                continue
            y, lines = self._process_bus(name, x, self.busses[name])
            self.bus_logs[name] = lines
            mixbus += y

        self.return_logs = []
        returns = {}
        for name in ("plate", "drown"):
            x = sends[name]
            if np.max(np.abs(x)) < 1e-9:
                continue
            c = RETURNS[name]
            y = dsp.reverb_return(x, sr, c["room"], c["damping"], c["predelay_ms"], c["lo_cut"], c["hi_cut"], c["mod"])
            y, _ = dsp.match_lufs(y, sr, dsp.lufs(x, sr))  # send % = level of the return
            returns[name] = y
            self.return_logs.append(
                f"{name.upper()}: reverb room {c['room']}, damping {c['damping']}, pre-delay {c['predelay_ms']} ms, "
                f"low cut {c['lo_cut']} Hz, high cut {c['hi_cut']} Hz" + (", slow pitch-mod (detuned)" if c["mod"] else "") + ".")
        if np.max(np.abs(sends["delay"])) > 1e-9:
            d = 0.75 * 60.0 / bpm  # dotted 1/8 = 3/4 of a beat
            y = dsp.pingpong(sends["delay"], sr, d, feedback=0.25)
            returns["delay"] = y
            self.return_logs.append(f"DELAY: ping-pong dotted 1/8 = {d * 1000:.0f} ms at {bpm:.1f} BPM, feedback 25%, "
                                    f"filtered 200 Hz - 5 kHz.")
        for y in returns.values():
            mixbus += y
        self.returns = returns
        self.n = n
        return mixbus

    # ----------------------------------------------------------- mastering
    def master(self, x, mix_mode=True):
        sr = self.sr
        c = self.master_cfg
        lines = []
        pre = describe(x, sr)
        self.data["master"]["input"] = pre
        lines.append(f"Input to master: {_f(pre['lufs'], ' LUFS')}, true peak {_f(pre['true_peak_db'], ' dBTP')}.")

        # headroom before processing
        x = x * float(dsp.undb(-6.0 - dsp.peak_db(x)))
        lines.append("Gain-staged to -6 dBFS peak so the processing below has headroom.")

        x = dsp.highpass(x, sr, c["hp"], 4)
        lines.append(f"High-pass {c['hp']} Hz (24 dB/oct) - removes sub-rumble that eats loudness but you can't hear.")
        if c.get("mono_below"):
            x = dsp.mono_below(x, sr, c["mono_below"])
            lines.append(f"Mono below {c['mono_below']} Hz - low end stays centered (club/car/phone safe).")

        if self.s.reference_path:
            x, ref_lines, ref_lufs = self._reference_match(x)
            lines += ref_lines
            if self.s.match_reference_loudness and np.isfinite(ref_lufs):
                self.s.target_lufs = float(np.clip(ref_lufs, -20, -5))
                lines.append(f"Loudness target set from reference: {self.s.target_lufs:.1f} LUFS.")

        ratio, att, rel, gr = c["low_comp"]
        low, high = dsp.lr4_split(x, sr, c["low_xover"])
        low, th, got = dsp.compress_to_gr(low, sr, ratio, att, rel, gr)
        x = low + high
        lines.append(f"Low-band compressor below {c['low_xover']} Hz (Linkwitz-Riley split): {ratio}:1, "
                     f"{att} ms / {rel} ms, {got:.1f} dB GR - holds kick + 808 steady so the limiter works less.")

        ratio, att, rel, gr = c["glue"]
        x, th, got = dsp.compress_to_gr(x, sr, ratio, att, rel, gr)
        lines.append(f"Glue compressor {ratio}:1, attack {att} ms (lets transients through), release {rel} ms, "
                     f"{got:.1f} dB GR - glues everything together.")

        if c.get("top_shelf"):
            k, f, g, q = c["top_shelf"]
            x = dsp.eq(x, sr, [c["top_shelf"]])
            lines.append(f"High shelf {g:+.1f} dB @ {f / 1000:.0f} kHz - keeps the top rolled-off and dark (template rule).")

        self.progress(0.85, "Limiting to target loudness")
        y, info = dsp.limit_to_lufs(x, sr, self.s.target_lufs, self.s.ceiling_dbtp, c.get("release_ms", 80))
        lines.append(f"Limiter: ceiling {self.s.ceiling_dbtp:.1f} dBTP (4x oversampled, 5 ms look-ahead, "
                     f"{c.get('release_ms', 80)} ms release), drive {info['input_gain_db']:+.1f} dB -> "
                     f"max {info['limiter_max_gr_db']:.1f} dB / avg {info['limiter_avg_gr_db']:.1f} dB gain reduction.")
        self.data["master"].update(info)
        out = describe(y, sr)
        plr = out["true_peak_db"] - out["lufs"]
        lines.append(f"RESULT: {out['lufs']:.1f} LUFS integrated, {out['true_peak_db']:.1f} dBTP, "
                     f"PLR {plr:.1f} dB (peak-to-loudness; under ~8 = very squashed).")
        warn = []
        if info["limiter_avg_gr_db"] > 3 or info["limiter_max_gr_db"] > 10:
            warn.append(f"Limiter is working hard ({info['limiter_max_gr_db']:.1f} dB max / {info['limiter_avg_gr_db']:.1f} dB avg). "
                        f"If the 808 or snare sounds crunchy, lower the target by 1-2 LUFS (e.g. {self.s.target_lufs - 1.5:.1f}).")
        if abs(out["lufs"] - self.s.target_lufs) > 0.5:
            warn.append("Could not reach the loudness target exactly without breaking the ceiling.")
        if out["lufs"] > -14:
            warn.append(f"Streaming note: Spotify/YouTube turn this down to about -14 LUFS "
                        f"({out['lufs'] + 14:.1f} dB quieter), Apple Music to -16.")
        self.master_lines = lines
        self.master_warn = warn
        self.data["master"]["output"] = out
        return y

    def _reference_match(self, x):
        sr = self.sr
        lines = []
        r, rsr = load_audio(self.s.reference_path)
        r = resample(r, rsr, sr)
        ref_lufs = dsp.lufs(r, sr)
        centers = [60, 120, 250, 500, 1000, 2000, 4000, 8000, 12000]
        def bands_db(sig):
            m = sig.mean(axis=0)
            f, P = signal.welch(m, sr, nperseg=8192)
            out = []
            for c in centers:
                sel = (f >= c / 2 ** 0.5) & (f < c * 2 ** 0.5)
                out.append(10 * np.log10(P[sel].mean() + 1e-20))
            return np.array(out)
        mx, _ = dsp.match_lufs(x, sr, -14.0)
        rr, _ = dsp.match_lufs(r, sr, -14.0)
        diff = bands_db(rr) - bands_db(mx)
        diff -= np.median(diff)
        moves = np.clip(diff * self.s.reference_amount, -4, 4)
        bands = []
        for c, g in zip(centers, moves):
            kind = "ls" if c == 60 else "hs" if c == 12000 else "peak"
            bands.append((kind, c, float(g), 0.9))
        x = dsp.eq(x, sr, bands)
        desc = ", ".join(f"{g:+.1f} dB @ {c if c < 1000 else str(c // 1000) + 'k'}" for c, g in zip(centers, moves) if abs(g) >= 0.2)
        lines.append(f"Reference match ({os.path.basename(self.s.reference_path)}, {self.s.reference_amount * 100:.0f}% strength, "
                     f"max +/-4 dB): {desc or 'already close - no moves needed'}.")
        lines.append(f"Reference loudness: {ref_lufs:.1f} LUFS.")
        return x, lines, ref_lufs


# ===================================================================== run
def _trim_point(x, sr):
    a = np.abs(x).max(axis=0)
    idx = np.where(a > dsp.undb(-70))[0]
    if idx.size == 0:
        return x.shape[1]
    return min(x.shape[1], idx[-1] + int(0.1 * sr))


def _fade_out(x, sr, ms=50):
    k = min(x.shape[1], int(ms / 1000 * sr))
    if k > 0:
        x = x.copy()
        x[:, -k:] *= np.linspace(1, 0, k)
    return x


def _safe(name):
    return "".join(ch if ch.isalnum() or ch in " -_." else "_" for ch in name).strip() or "track"


def run(stems: list[Stem], settings: Settings, out_dir: str, title: str = "", progress=None):
    t0 = time.time()
    os.makedirs(out_dir, exist_ok=True)
    eng = Engine(settings, progress)
    for st in stems:
        st.name = st.name or os.path.basename(st.path)
    title = _safe(title or os.path.splitext(stems[0].name)[0])

    master_only = len(stems) == 1 and stems[0].role == "fullmix"
    files = {}
    if master_only:
        x, sr = load_audio(stems[0].path)
        eng.sr = sr
        eng.bpm_note = "n/a (master-only)"
        eng.printed, eng.bus_logs, eng.return_logs = [], {}, []
        mixbus = np.pad(x, ((0, 0), (0, int(0.5 * sr))))
    else:
        mixbus = eng.mix(stems)
    sr = eng.sr

    y = eng.master(mixbus)
    end = _trim_point(y, sr)
    y = _fade_out(y[:, :end], sr)

    out_sr = settings.output_sr or sr
    ym = resample(y, sr, out_sr) if out_sr != sr else y
    ym = np.clip(ym, -1, 1)
    files["master"] = os.path.join(out_dir, f"{title} - MASTER.wav")
    sf.write(files["master"], ym.T, out_sr, subtype="PCM_24")

    if not master_only:
        scale = float(dsp.undb(-3.0 - dsp.peak_db(mixbus)))
        mix = _fade_out(mixbus[:, :end] * scale, sr)
        files["mix"] = os.path.join(out_dir, f"{title} - MIX (unmastered, -3 dBFS peak).wav")
        sf.write(files["mix"], mix.T, sr, subtype="PCM_24")
        zpath = os.path.join(out_dir, f"{title} - processed stems.zip")
        with zipfile.ZipFile(zpath, "w", zipfile.ZIP_STORED) as z:
            tmp = os.path.join(out_dir, "_tmp_stem.wav")
            for st, s in eng.printed:
                sf.write(tmp, (s[:, :end] * scale).T, sr, subtype="FLOAT")
                z.write(tmp, f"{_safe(os.path.splitext(st.name)[0])} [{st.role}].wav")
            for name, s in eng.returns.items():
                sf.write(tmp, (s[:, :end] * scale).T, sr, subtype="FLOAT")
                z.write(tmp, f"RETURN - {name.upper()}.wav")
            os.remove(tmp)
        files["stems"] = zpath

    # ---------------------------------------------------------- report
    R = []
    R.append(f"GHOSTMIX REPORT - {title}")
    R.append("=" * 60)
    R.append(f"Style: {settings.style}")
    R.append(f"Target: {settings.target_lufs:.1f} LUFS, ceiling {settings.ceiling_dbtp:.1f} dBTP, sample rate {sr} Hz")
    R.append(f"Tempo: {eng.bpm_note}")
    R.append(f"Processing time: {time.time() - t0:.0f} s")
    R.append("")
    if not master_only:
        R.append("STEMS (in processing order)")
        R.append("-" * 60)
        for st, _ in eng.printed:
            R.append(f"[{ROLES[st.role].upper()}] {st.name}")
            for l in st.log:
                R.append(f"   - {l}")
            R.append("")
            eng.data["stems"].append(dict(file=st.name, role=st.role, offset_db=st.offset_db, steps=st.log))
        R.append("BUSSES")
        R.append("-" * 60)
        for b, lines in eng.bus_logs.items():
            R.append(f"{b.upper()} BUS: " + "; ".join(lines) + ".")
        R.append("")
        R.append("SEND RETURNS")
        R.append("-" * 60)
        R += eng.return_logs or ["(none)"]
        R.append("")
    R.append("MASTER CHAIN")
    R.append("-" * 60)
    R += [f"{i + 1}. {l}" for i, l in enumerate(eng.master_lines)]
    if eng.master_warn:
        R.append("")
        R.append("NOTES")
        R += [f"! {w}" for w in eng.master_warn]
    R.append("")
    R.append("Files: MASTER = release file (24-bit WAV). MIX = unmastered mix with 3 dB headroom if you want to master "
             "elsewhere. Processed stems = each channel after its chain + level (32-bit float, pre-bus) plus reverb/delay "
             "returns - drop them in FL at 0 dB to keep tweaking.")
    text = "\n".join(R)
    files["report"] = os.path.join(out_dir, f"{title} - report.txt")
    with open(files["report"], "w", encoding="utf-8") as fh:
        fh.write(text)
    with open(os.path.join(out_dir, f"{title} - report.json"), "w", encoding="utf-8") as fh:
        json.dump(eng.data, fh, indent=2, default=float)
    if progress:
        progress(1.0, "Done")
    return files, text, eng.data
