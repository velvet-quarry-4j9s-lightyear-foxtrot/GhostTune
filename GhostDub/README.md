# GhostDub: voice to MIDI (VST3 / AU / Standalone)

Sing, hum or beatbox into your mic and GhostDub turns it into MIDI in real time, Dubler-style.

| Mode | What it does |
|---|---|
| **NOTES** | Every note you sing becomes a MIDI note. Snap to key, stability (ignores vibrato), speed vs accuracy, octave / transpose, velocity from how loud you sing, optional pitch bend and legato. |
| **CHORDS** | Every note you sing plays a chord from your key: triads, 7ths, 9ths, power, sus2/4, always major/minor, or a custom chord for each scale degree. Smooth / root / open / wide voicings, a bass note below, strum, and the option to keep your sung note on top. |
| **BEATBOX** | Train six pads (kick, snare, hi-hat, open hat, clap, perc) on your own mouth sounds with 8 examples each. Each pad sends its own MIDI note. |

Also included:
- Key finder that works out your key from what you sing.
- Follow GhostChords: picks up the key from GhostLink.
- Auto threshold.
- Volume and vowel sent as CC.
- A built-in monitor synth and drum kit.
- A **take recorder** that records in time with FL, compensates for latency and quantizes. You drag the take straight onto the piano roll.

## Pitch tracking
The tracker is a YIN / NSDF hybrid built for voices:
- **Gain-invariant difference function.** A note that is still swelling up isn't misread.
- **Shortest-good-lag period choice, plus a check on the double.** This prevents both octave-down errors (common on hums and high notes) and octave-up errors (where formants boost the 2nd or 3rd harmonic on "ah" and "mm").
- **Fast onset path.** It only analyses the voiced part of the window, so the first note doesn't wait for a full 40 ms buffer.
- **Range-limited window.** The window is limited to your voice range.
- **5-frame median, then hysteresis.** Key-aware hysteresis follows the median, so vibrato and wobble stay on one note.

`tests/harness.cpp` checks the tracker with synthetic singers: glottal source, formants, vibrato, jitter, breath and room noise. It covers E2–C6 in four vowels ("ah", "ee", "oo", hum), a noisy room with 60 Hz mains hum, legato lines, key snapping, chords, beatbox recognition, take timing and state.

Run it with `cmake -DGDB_TESTS=ON` and target `GhostDubTest`.
