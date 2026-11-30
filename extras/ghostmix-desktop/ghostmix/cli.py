"""Command-line GhostMix.

Examples
  python -m ghostmix.cli "C:/stems/My Song" --lufs -11
  python -m ghostmix.cli song_bounce.wav --master-only --reference ref.wav
"""
import argparse
import glob
import os
import sys

from .analysis import AUDIO_EXT, ROLES
from .engine import Settings, Stem, analyze_files, run
from .presets import STYLES, DEFAULT_STYLE


def main(argv=None):
    ap = argparse.ArgumentParser(prog="ghostmix", description="Local auto mix + master")
    ap.add_argument("inputs", nargs="+", help="stem files and/or a folder of stems")
    ap.add_argument("--out", default=None, help="output folder (default: <input>/GhostMix Output)")
    ap.add_argument("--title", default="")
    ap.add_argument("--style", default=DEFAULT_STYLE, choices=list(STYLES))
    ap.add_argument("--lufs", type=float, default=-11.0, help="target integrated loudness")
    ap.add_argument("--ceiling", type=float, default=-1.0, help="true-peak ceiling dBTP")
    ap.add_argument("--bpm", type=float, default=0.0, help="0 = auto")
    ap.add_argument("--reverb", type=float, default=1.0, help="send amount multiplier (0-2)")
    ap.add_argument("--duck", type=float, default=4.0, help="kick->808 sidechain dB")
    ap.add_argument("--reference", default=None)
    ap.add_argument("--ref-amount", type=float, default=0.5)
    ap.add_argument("--match-ref-loudness", action="store_true")
    ap.add_argument("--master-only", action="store_true")
    ap.add_argument("--role", action="append", default=[],
                    help='override a role: --role "Lead Vocals.wav=vox_lead" (roles: ' + ", ".join(ROLES) + ")")
    a = ap.parse_args(argv)

    paths = []
    for p in a.inputs:
        if os.path.isdir(p):
            paths += sorted(f for f in glob.glob(os.path.join(p, "*")) if f.lower().endswith(AUDIO_EXT))
        else:
            paths.append(p)
    if not paths:
        sys.exit("No audio files found.")
    overrides = dict(r.split("=", 1) for r in a.role)
    guesses = analyze_files(paths)
    stems = []
    for p, role, how in guesses:
        role = overrides.get(os.path.basename(p), role)
        if a.master_only:
            role = "fullmix"
        print(f"  {os.path.basename(p):40s} -> {role:9s} ({how})")
        stems.append(Stem(path=p, role=role))
    out = a.out or os.path.join(os.path.dirname(os.path.abspath(paths[0])), "GhostMix Output")
    s = Settings(style=a.style, target_lufs=a.lufs, ceiling_dbtp=a.ceiling, bpm=a.bpm, reverb_amount=a.reverb,
                 duck_db=a.duck, reference_path=a.reference, reference_amount=a.ref_amount,
                 match_reference_loudness=a.match_ref_loudness)
    files, text, _ = run(stems, s, out, a.title, progress=lambda f, m: print(f"[{f * 100:5.1f}%] {m}"))
    print()
    print(text)
    print()
    for k, v in files.items():
        print(f"{k:7s}: {v}")


if __name__ == "__main__":
    main()
