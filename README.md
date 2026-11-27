# 👻 GhostTune: real-time autotune VST3 (Windows + Mac)

GhostTune is a pitch-correction plugin for FL Studio, or any DAW that loads VST3 or AU plugins. It covers the whole range, from full robotic hard tune (T-Pain) to correction you can't hear.

**How it works:**
- **Pitch detection:** a YIN detector, the standard method in pitch-correction plugins, runs every 2.7 ms.
- **Pitch shifting:** TD-PSOLA moves the pitch one voice cycle at a time. Your voice keeps its natural tone, so moving it up doesn't make you sound like a chipmunk unless you want that.
- **Latency:** about 44 ms. FL Studio compensates automatically when you play back your tracks.

---

## Install
See **INSTALL.txt** that comes with the build. In short:
- **Windows:** copy `GhostTune.vst3` into `C:\Program Files\Common Files\VST3`, then click **Find installed plugins** in FL.
- **Mac:** copy `GhostTune.vst3` into `/Library/Audio/Plug-Ins/VST3`, then remove the quarantine flag (the command is in INSTALL.txt).

Put GhostTune on the **mixer insert of your lead vocal**. It should be the **first** plugin in the chain, before EQ, compression and reverb.

---

## The controls

| Control | What it does | Range |
|---|---|---|
| **Key / Scale** | The notes GhostTune is allowed to snap to. **Set this to your song's key.** If you don't know the key, choose **Chromatic**: every semitone is allowed, so it still sounds tuned but won't follow the song's melody. | 12 keys × 10 scales (Major, Minor, Harmonic Minor, Major/Minor Pentatonic, Blues, Dorian, Phrygian, Mixolydian, Chromatic) |
| **Input Type** | The pitch range the detector listens for. Matching your voice cuts down on glitches. | Soprano/High 150–1100 Hz · **Alto/Tenor 85–700 Hz** · Low Male 60–420 Hz · Instrument 60–1200 Hz |
| **Retune Speed** | How fast an off-pitch note gets pulled to the right note. **0 ms = instant: robotic T-Pain jumps, with vibrato flattened.** 5–15 ms = modern trap. 40–80 ms = natural. 100–400 ms = barely there. | 0–400 ms |
| **Humanize** | Slows the correction down on long held notes, so sustains don't sound frozen while quick notes still snap. | 0–100 % (adds up to 250 ms on held notes) |
| **Flex Tune** | Leaves notes alone while you're far from the target and only corrects as you get close. This keeps scoops, slides and expressive bends. 0 = off. | 0–100 % |
| **Amount** | How much of the correction gets applied. 100 % lands exactly on the note. 70 % moves you 70 % of the way there. | 0–100 % |
| **Transpose** | Shifts the tuned vocal up or down in semitones. | -12 to +12 st |
| **Formant** | Changes the character of the voice without changing the pitch. Negative = bigger, darker, deeper. Positive = smaller, brighter, younger. | -12 to +12 st |
| **Vibrato / Vib Rate** | Adds an artificial vibrato, which works best with hard tune. It fades in on held notes after 0.15 s. | 0–100 cents · 1–10 Hz |
| **Mix** | Blend between your original voice and the tuned voice. The original is delay-matched, so blending doesn't cause phasing. | 0–100 % |
| **Output** | Output level. | -24 to +12 dB |
| **MIDI control** | When this is on, MIDI notes you send to GhostTune choose the target notes instead of the scale. Play the melody on a keyboard or draw it in the piano roll. | on/off |

The **graph** shows your voice in grey and the tuned result in purple. Brighter lines mark the notes in the scale. The box in the top right shows the note you're on and how many cents sharp (+) or flat (−) you sang it.

---

## Recipes

| Sound | Retune | Humanize | Flex | Amount | Other |
|---|---|---|---|---|---|
| **T-Pain / hard tune** | **0 ms** | 0 % | 0 % | 100 % | Key must be right. Singing "between" notes on purpose creates the classic jumps. |
| Hard tune + wobble | 0 ms | 0 % | 0 % | 100 % | Vibrato 30–40 ct, 5.5 Hz |
| Melodic trap | 5–10 ms | 10 % | 0 % | 100 % | |
| Modern pop / R&B | 20–30 ms | 30 % | 15 % | 100 % | |
| **Natural** | **50–80 ms** | 40–60 % | 20–40 % | 85–95 % | |
| Invisible polish | 100–150 ms | 70 % | 50 % | 60–70 % | |
| Robot | 0 ms | 0 % | 0 % | 100 % | Formant -2 to -3 st |
| Dark pitched-down | 15 ms | 20 % | 0 % | 100 % | Transpose -4, Formant -2.5 |
| Thick double | 5 ms | 0 % | 0 % | 100 % | Formant +0.3, Mix 50 % (or put it on a duplicated vocal track and pan it) |

All of these are built in as **presets**. Pick one from the Preset menu in the plugin, or from FL's preset arrow on the plugin window. Presets don't change your Key, Scale or Input Type.

### Tips
- **Tune before you compress.** Compression and saturation in front of GhostTune make pitch detection harder.
- **Cut the low end first.** Use a high-pass around 80–100 Hz before GhostTune, because rumble confuses the detector.
- **Fixing glitches:** if a note warbles or jumps an octave, switch Input Type to match your voice, or set Retune Speed a little higher (5–10 ms).
- **Breaths and S sounds aren't tuned.** GhostTune lets unpitched sounds through untouched, the same way real autotune does.
- **Recording through it live:** the 44 ms delay is noticeable if you monitor yourself through the plugin. Record dry and tune on playback, or monitor with Mix at 0 % while you're recording.

### Using MIDI control in FL Studio
1. Add a **MIDI Out** channel to the Channel Rack and set its **Port** to, say, 1.
2. On GhostTune's plugin window, click the gear icon (wrapper settings). Under **MIDI**, set **Input port** to the same number.
3. Turn on **MIDI control** in GhostTune.
4. Draw your melody in the MIDI Out channel's piano roll. While a note is held, GhostTune snaps your voice to that note in whatever octave you're singing. When no notes are held, it goes back to using the scale.

---

## Building it yourself
GitHub builds everything automatically (`.github/workflows/build.yml`) on every push, and the result appears under the repo's **Actions** tab:
- **Windows:** `GhostTune.vst3` and a standalone `GhostTune.exe`.
- **Mac (universal: Apple Silicon and Intel):** `GhostTune.vst3`, `GhostTune.component` (AU) and `GhostTune.app`.
- **Linux:** a build that also runs the automated pitch tests.

To build locally (needs CMake 3.22+ and Visual Studio 2022 on Windows, or Xcode on Mac):
```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```
The first configure downloads JUCE 9.0.6 automatically.

**Tests:** `python tests/test_plugin.py build/GhostTune_artefacts/Release/VST3/GhostTune.vst3`. This needs `pip install pedalboard scipy`. It renders a synthetic out-of-tune vocal through the actual plugin and checks the results:
- Hard tune lands within a few cents of the scale.
- Natural mode keeps the vibrato.
- Transpose and formant work.
- Latency is compensated.

Built with JUCE. If you ever sell GhostTune, check JUCE's license terms first.
