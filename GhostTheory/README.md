# GhostTheory: music theory course + Ghost plugin lessons (VST3 / AU / Standalone)

An instrument plugin for FL Studio that teaches music theory from the first note to expert level, and teaches every Ghost plugin knob by knob, with a real GhostSynth built in for the sound design course.

## Tabs
| Tab | What's in it |
|---|---|
| **LEARN** | 19 units, 74 lessons, ~13,000 words, 240 interactive examples and 309 questions. The order follows a university theory sequence (Open Music Theory's fundamentals -> diatonic harmony -> chromaticism -> form -> jazz/pop -> post-tonal), with FL Studio producer moves throughout. |
| **PRACTICE** | Daily Review (spaced repetition: Leitner boxes at 1, 3, 7, 16, 35 days, interleaved across topics) and 18 endless drills with Easy / Medium / Hard pools. |
| **TOOLS** | Scale + chord explorer for 25 scales (diatonic triads / 7ths with Roman numerals, drag MIDI), circle of fifths, chord finder. |
| **GHOST PLUGINS** | 14 units / 31 lessons: every Ghost plugin and control, then five Sound Design units on a live embedded GhostSynth (oscillators, unison, warp, filter, envelopes, LFOs, mod matrix, voicing, FX, recipes), taught as general synthesis so it works on any synth. |
| **PROGRESS** | XP and ranks, daily streak, unit progress, first-try accuracy per skill, settings (FL octave names, volume). |

## How lessons work
- Lessons are plain-text `.gtl` files in `Content/` (format documented at the top of `Source/Lesson.h`).
- Every note, interval, scale, chord and Roman numeral is computed by `Source/Theory.h` with correct spelling (letter + accidental), so examples and generated questions can't be misspelled. Augmented sixths, the Neapolitan, applied chords (`V7/vi`, `viio7/V`), inversions (`V65`, `I64`) and borrowed chords (`bVI`) are supported.
- Question types: multiple choice, spell (chords / scales / key signatures with engineered wrong spellings), build on the keyboard (any octave, optional bass note), ear training (intervals melodic/harmonic, chord qualities, sevenths, scales, progressions, cadences), name it (intervals, chords, Roman numerals, staff notes), melody playback, and rhythm tapping (graded against the beat with tolerance).
- Notation is drawn with the Bravura music font (SIL Open Font License, `Resources/Bravura-OFL.txt`).
- The sound design lab compiles GhostSynth in (`GHOSTSYNTH_EMBEDDED`), so lab patches sound exactly like GhostSynth and can be saved to GhostSynth's USER presets.
- Progress is stored per computer: `%APPDATA%/ptwn.ghst/GhostTheory/progress.xml` (Windows) or `~/Library/ptwn.ghst/GhostTheory/progress.xml` (Mac).

## Tests
`cmake -DGTH_TESTS=ON`, target `GhostTheoryTest`:
- ~80 theory engine facts (spellings in every key, intervals, inversions, key signatures, chord and Roman numeral spelling, prime forms, negative harmony, rhythm parsing).
- Every lesson parses; every media example's notes, chords and numerals are valid; every GhostSynth parameter, choice and preset named in a lab exists; every question generates 25 times with valid, unique options.
- Grading (inversions, tap timing, melody order), audio (keys, clicks, the lab synth, host MIDI reaching quizzes), progress save/load and streaks.
- `--shots <dir> "tab:lesson:page,..."` writes UI screenshots.
