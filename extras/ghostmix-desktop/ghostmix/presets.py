"""Mix styles. The default style is built from Ray's idowhatever FL Studio template:
top rolled off, center solid / edges blurred, 808 is the loudest melodic element,
dark pre-delayed reverb, nothing below 150 Hz wide.

Per-role fields
  target     : loudness the stem is set to after processing (LUFS, relative scale)
  hp / hp_order / lp : high-pass (24 dB/oct default) and low-pass (12 dB/oct) in Hz
  eq         : list of (kind, Hz, dB, Q); kind = peak | hs (high shelf) | ls (low shelf)
  resonance  : auto-detect and notch ringing/room resonances (resonance_min = lowest Hz searched)
  deess      : max dB of de-essing on 5-10 kHz
  chorus     : chorus mix 0-1
  drive      : parallel saturation amount 0-1
  comp       : (ratio, attack ms, release ms, target dB of gain reduction on loud parts)
  clip       : soft-clipper peak shave in dB
  grit       : parallel distorted copy level (808 GRIT) 0-1
  duck       : True = ducked by the kick (sidechain)
  mono / pan / width : stereo placement. width 1 = as recorded, >1 wider, 0 mono
  alt_pan    : pan alternates L/R when there are several stems of this role
  pocket     : carve a small dip at 2.5-3 kHz for the lead vocal (only if a lead vocal exists)
  sends      : {"plate":, "drown":, "delay":} send levels 0-1
  bus        : drum | keys | vox | None (straight to master)
"""
from copy import deepcopy

PTOWN = {
    "kick": dict(target=-17.5, hp=30, eq=[("peak", 300, -3, 1.4), ("peak", 65, 2, 1.0), ("hs", 4000, 2, 0.7)],
                 clip=3.0, mono=True, bus="drum"),
    "snare": dict(target=-19.5, hp=170, lp=13000, eq=[("peak", 500, -3, 1.4)], resonance=True, resonance_min=400,
                  drive=0.2, comp=(4, 15, 60, 2.5), sends={"plate": 0.20, "drown": 0.10}, bus="drum"),
    "hats": dict(target=-25.0, hp=450, lp=15000, eq=[("peak", 7000, -2.5, 1.4)],
                 comp=(3, 5, 40, 2.0), pan=0.06, bus="drum"),
    "openhat": dict(target=-26.0, hp=450, lp=12000, eq=[("peak", 7000, -2.5, 1.4)],
                    comp=(3, 5, 40, 1.5), pan=-0.22, bus="drum"),
    "perc": dict(target=-25.0, hp=300, lp=12000, pan=0.45, alt_pan=True,
                 sends={"plate": 0.10}, bus="drum"),
    "808": dict(target=-16.5, hp=28, hp_order=8, eq=[("peak", 250, -2, 1.4)],
                comp=(4, 1, 100, 2.0), duck=True, clip=2.0, grit=0.30, mono=True),
    "bass": dict(target=-17.5, hp=28, hp_order=8, eq=[("peak", 250, -2, 1.4)],
                 comp=(4, 5, 100, 2.0), duck=True, clip=1.0, mono=True),
    "keys": dict(target=-21.0, hp=140, lp=10000, eq=[("peak", 350, -3, 1.4)], chorus=0.25, drive=0.15,
                 width=1.3, pocket=True, sends={"drown": 0.40, "plate": 0.10, "delay": 0.15}, bus="keys"),
    "bells": dict(target=-23.0, hp=220, lp=13000, chorus=0.25, pan=0.20, width=1.2, pocket=True,
                  sends={"drown": 0.30, "delay": 0.15}, bus="keys"),
    "pad": dict(target=-25.0, hp=260, lp=7000, width=1.4, pocket=True, sends={"drown": 0.50}, bus="keys"),
    "vox_lead": dict(target=-16.0, hp=110, eq=[("peak", 300, -3, 1.4), ("hs", 9000, 1.0, 0.7)],
                     resonance=True, deess=6.0, comp=(4, 5, 80, 5.0), mono=True,
                     sends={"plate": 0.12, "delay": 0.10}, bus="vox"),
    "vox_back": dict(target=-22.0, hp=150, eq=[("peak", 300, -3, 1.4), ("hs", 10000, -2, 0.7)],
                     resonance=True, deess=6.0, comp=(4, 5, 80, 4.0), width=1.5,
                     sends={"plate": 0.15, "drown": 0.15}, bus="vox"),
    "adlib": dict(target=-22.5, hp=200, lp=12000, eq=[("peak", 300, -3, 1.4)], deess=6.0,
                  comp=(4, 5, 80, 4.0), pan=0.30, alt_pan=True, mono=True,
                  sends={"delay": 0.25, "plate": 0.15}, bus="vox"),
    "beat": dict(target=-16.5, hp=25, pocket=True),
    "fx": dict(target=-27.0, hp=200, lp=12000, width=1.3, sends={"drown": 0.20}),
    "other": dict(target=-22.0, hp=40),
}

BUSSES_PTOWN = {
    "drum": dict(comp=(2, 10, 100, 1.5)),
    "keys": dict(hp=90, lp=14000, tape=0.15),
    "vox": dict(comp=(2.5, 10, 120, 2.0), eq=[("peak", 250, -2, 1.4)]),
}

RETURNS = {
    # Reeverb-2-style sends from the template
    "plate": dict(room=0.55, damping=0.55, predelay_ms=20, lo_cut=300, hi_cut=6000, mod=0.0),
    "drown": dict(room=0.90, damping=0.75, predelay_ms=45, lo_cut=400, hi_cut=3500, mod=0.4),
}

MASTER_PTOWN = dict(hp=24, mono_below=150, low_comp=(3, 30, 150, 2.0), low_xover=150,
                    glue=(2, 30, 200, 1.5), top_shelf=("hs", 15000, -1.5, 0.7), release_ms=80)


def _clean_variant():
    roles = deepcopy(PTOWN)
    for r in roles.values():
        r["clip"] = 0.0
        r["grit"] = 0.0
        r["chorus"] = 0.0
        r["drive"] = 0.0
        if r.get("lp"):
            r["lp"] = max(r["lp"], 16000)
        if "sends" in r:
            r["sends"] = {k: v * 0.6 for k, v in r["sends"].items()}
    busses = deepcopy(BUSSES_PTOWN)
    busses["keys"]["tape"] = 0.0
    busses["keys"]["lp"] = 18000
    master = dict(MASTER_PTOWN, top_shelf=None, mono_below=120)
    return roles, busses, master


STYLES = {
    "PTOWN GHOST (idowhatever template)": (PTOWN, BUSSES_PTOWN, MASTER_PTOWN),
    "Clean / Neutral": _clean_variant(),
}
DEFAULT_STYLE = "PTOWN GHOST (idowhatever template)"


def get_style(name):
    roles, busses, master = STYLES.get(name, STYLES[DEFAULT_STYLE])
    return deepcopy(roles), deepcopy(busses), deepcopy(master)
