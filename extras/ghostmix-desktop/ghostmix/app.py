"""GhostMix local app (runs in your browser, fully offline on your computer)."""
import os

os.environ.setdefault("GRADIO_ANALYTICS_ENABLED", "False")

import datetime
import platform
import subprocess
from pathlib import Path

import gradio as gr

from .analysis import ROLES
from .engine import Settings, Stem, analyze_files, run
from .presets import STYLES, DEFAULT_STYLE

OUT_ROOT = Path.home() / "GhostMix Output"
LABEL_TO_ROLE = {v.lower(): k for k, v in ROLES.items()}

ROLE_HELP = "**Roles you can type in the table:** " + " · ".join(f"`{k}` = {v}" for k, v in ROLES.items())

INTRO = """
# 👻 GhostMix
Local auto mix + master. Drop your **stems** (exported from FL Studio, all starting at bar 1) for a full mix + master,
or **one stereo bounce** for mastering only. Nothing leaves your computer.

**1.** Add files → **2.** Analyze and check the roles → **3.** Mix & Master.
"""


def _role(v):
    v = str(v or "").strip().lower()
    if v in ROLES:
        return v
    return LABEL_TO_ROLE.get(v, "other")


def do_analyze(files):
    if not files:
        raise gr.Error("Add some audio files first.")
    paths = [f if isinstance(f, str) else f.name for f in files]
    rows = []
    for p, role, how in analyze_files(paths):
        rows.append([os.path.basename(p), role, 0.0])
    msg = f"Found {len(rows)} file(s). Fix any wrong roles (type a role name from the list below), " \
          f"nudge levels in dB if you want, then hit **Mix & Master**."
    if len(rows) == 1 and rows[0][1] == "fullmix":
        msg = "One stereo file detected → **master-only** mode. Change the role if this is actually a single stem."
    return rows, paths, msg


def do_run(paths, table, style, target, ceiling, bpm, reverb, duck, ref_file, ref_amt, ref_loud, title,
           progress=gr.Progress()):
    if not paths:
        raise gr.Error("Add files and press Analyze first.")
    rows = table.values.tolist() if hasattr(table, "values") else list(table)
    by_name = {}
    for r in rows:
        if r and r[0]:
            try:
                off = float(r[2]) if len(r) > 2 and str(r[2]).strip() != "" else 0.0
            except ValueError:
                off = 0.0
            by_name[str(r[0])] = (_role(r[1]), off)
    stems = []
    for p in paths:
        role, off = by_name.get(os.path.basename(p), ("other", 0.0))
        stems.append(Stem(path=p, role=role, offset_db=off, name=os.path.basename(p)))
    if len(stems) > 1:
        stems = [s for s in stems if s.role != "fullmix"] or stems
        for s in stems:
            if s.role == "fullmix":
                s.role = "beat"
    ref = None
    if ref_file:
        ref = ref_file if isinstance(ref_file, str) else ref_file.name
    s = Settings(style=style, target_lufs=float(target), ceiling_dbtp=float(ceiling), bpm=float(bpm or 0),
                 reverb_amount=float(reverb), duck_db=float(duck), reference_path=ref,
                 reference_amount=float(ref_amt), match_reference_loudness=bool(ref_loud))
    t = (title or "").strip() or os.path.splitext(stems[0].name)[0]
    stamp = datetime.datetime.now().strftime("%Y-%m-%d %H-%M-%S")
    out = OUT_ROOT / f"{t} {stamp}"
    files, text, data = run(stems, s, str(out), t, progress=lambda f, m: progress(f, desc=m))
    o = data["master"].get("output", {})
    summary = (f"### ✅ Done — {o.get('lufs', float('nan')):.1f} LUFS, {o.get('true_peak_db', float('nan')):.1f} dBTP\n"
               f"Saved to `{out}`")
    downloads = [files[k] for k in ("master", "mix", "stems", "report") if k in files]
    return files["master"], downloads, text, summary, str(out)


def open_folder(path):
    path = path or str(OUT_ROOT)
    os.makedirs(path, exist_ok=True)
    try:
        if platform.system() == "Windows":
            os.startfile(path)  # noqa
        elif platform.system() == "Darwin":
            subprocess.Popen(["open", path])
        else:
            subprocess.Popen(["xdg-open", path])
    except Exception as e:
        raise gr.Error(f"Couldn't open folder: {e}")


def build():
    with gr.Blocks(title="GhostMix") as demo:
        gr.Markdown(INTRO)
        paths_state = gr.State([])
        out_state = gr.State("")
        with gr.Row():
            with gr.Column(scale=3):
                files = gr.File(label="Stems or one stereo bounce (WAV / AIFF / FLAC / MP3)",
                                file_count="multiple", type="filepath")
                analyze_btn = gr.Button("2. Analyze", variant="secondary")
                status = gr.Markdown()
                table = gr.Dataframe(headers=["File", "Role", "Level ± dB"], datatype=["str", "str", "number"],
                                     type="array", interactive=True, label="Stem roles (editable)",
                                     static_columns=[0], wrap=True)
                gr.Markdown(ROLE_HELP)
            with gr.Column(scale=2):
                title = gr.Textbox(label="Song title (used for file names)", placeholder="e.g. UBERMENSCH")
                style = gr.Dropdown(list(STYLES), value=DEFAULT_STYLE, label="Style")
                target = gr.Slider(-16, -6, value=-11, step=0.5, label="Target loudness (LUFS integrated)",
                                   info="-12 to -10 = your template. -9 or louder = very loud rap. -14 = streaming level.")
                ceiling = gr.Slider(-2.0, -0.1, value=-1.0, step=0.1, label="True-peak ceiling (dBTP)",
                                    info="-1.0 keeps it clean after Spotify/Apple encode it.")
                with gr.Accordion("Mix options", open=False):
                    bpm = gr.Number(value=0, label="BPM (0 = auto-detect) — sets the delay time")
                    reverb = gr.Slider(0, 2, value=1.0, step=0.05, label="Reverb/delay amount (x template sends)")
                    duck = gr.Slider(0, 8, value=4.0, step=0.5, label="Kick → 808 sidechain depth (dB)")
                with gr.Accordion("Reference track (optional)", open=False):
                    ref_file = gr.File(label="A finished song you want to sound like", file_count="single",
                                       type="filepath")
                    ref_amt = gr.Slider(0, 1, value=0.5, step=0.05, label="Tone match strength")
                    ref_loud = gr.Checkbox(value=False, label="Also match its loudness (overrides target)")
                go = gr.Button("3. Mix & Master", variant="primary", size="lg")
        summary = gr.Markdown()
        with gr.Row():
            player = gr.Audio(label="Master preview", type="filepath", interactive=False)
            downloads = gr.File(label="Your files", file_count="multiple", interactive=False)
        open_btn = gr.Button("Open output folder")
        report = gr.Textbox(label="What GhostMix did (every setting, explained)", lines=24, max_lines=60)

        analyze_btn.click(do_analyze, [files], [table, paths_state, status])
        files.upload(do_analyze, [files], [table, paths_state, status])
        go.click(do_run, [paths_state, table, style, target, ceiling, bpm, reverb, duck, ref_file, ref_amt,
                          ref_loud, title], [player, downloads, report, summary, out_state])
        open_btn.click(open_folder, [out_state], None)
    return demo


def main():
    OUT_ROOT.mkdir(parents=True, exist_ok=True)
    demo = build()
    print("\nGhostMix is running. If your browser didn't open, go to http://127.0.0.1:7860\n"
          "Close this window to quit.\n")
    demo.queue().launch(inbrowser=True, server_name="127.0.0.1", server_port=None,
                        allowed_paths=[str(OUT_ROOT)], theme=gr.themes.Soft(primary_hue="violet"))


if __name__ == "__main__":
    main()
