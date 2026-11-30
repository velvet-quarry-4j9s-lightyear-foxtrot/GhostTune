# 👻 GhostMix: channel strip (VST3 / AU)

One plugin for every mixer channel. Add it, open it, pick what's on the channel, and the whole chain loads, built from the idowhatever FL template. Then shape it with seven knobs, or open the pages to fine-tune every module.

## The pages
**MIX**
- **ON THIS CHANNEL:** 24 instrument presets in 5 groups.
  - **Drums:** Kick, Snare, Clap, Hi-Hats, Open Hat / Cymbals, Percussion, Drum Bus.
  - **Bass:** 808, Bass.
  - **Vocals:** Lead Vocal, Backing Vocals, Ad-libs, Vocal Bus.
  - **Music:** Piano / Keys, Synth Lead, Pad, Bells / Pluck, Guitar, Strings, Full Beat (2-track), FX / Risers, Music Bus.
  - **Master:** Master, plus Blank (everything off).
- **ARTIST SOUND:** 19 artist-style sounds, the same list as GhostTune, sorted into Rap & Trap, Melodic & Emo, Hyperpop & Alt, and R&B & Pop.
  - **Vocal channels:** on Lead Vocal, Backing Vocals and Ad-libs, it sets the whole effects chain the way that artist's vocals are usually treated: EQ, compression, de-essing, saturation, reverb, delay and width.
  - **Other channels:** only the vibe carries over (saturation, reverb, delay and top-end tone), scaled down so the beat doesn't drown.
  - **The pitch side:** pair it with the same-named GhostTune preset for pitch, formant and harmonies.
  - Artist names describe a vibe. The artists aren't affiliated with GhostMix.
- **STYLE:** PTOWN GHOST (your template), Clean, Bright & Modern, or Dark & Heavy.
- **AUTO LEVEL:** play the loudest part, then press the button.
  - **Step 1:** measures the input and sets the trim, so every preset's compressor sees about -20 LUFS.
  - **Step 2:** sets the output so the channel sits at its target. Example targets: Lead Vocal -22, 808 -22.5, Kick -23.5, Hi-Hats -31 LUFS. These are the GhostMix balance targets minus 6 dB, so the master keeps headroom.
  - **On the Master preset:** it drives the limiter to your target instead (default -11 LUFS).
- **The seven knobs:** each works as an offset from the preset (center = the preset).
  - **Punch:** transient shaper plus a slower compressor attack.
  - **Body:** low shelf up to ±4 dB, plus low-mid.
  - **Bright:** high shelf up to ±4 dB, plus presence ±1.5 dB.
  - **Smooth:** compressor threshold down up to 8 dB, plus more de-essing.
  - **Grit:** up to +18 dB of saturation drive.
  - **Space:** reverb and delay amount.
  - **Width:** stereo width.
- **Meters:** input, output, gain reduction, and 3-second loudness against the target.
- **Signal chain:** a one-line summary of what's switched on.

**EQ & DYNAMICS**
- A live EQ curve that includes the knob offsets.
- **Filters:** low cut 12, 24 or 48 dB/oct; high cut.
- **4-band EQ:** low shelf, two bells, high shelf.
- **Compressor:** soft knee, with a parallel mix control.
- **De-esser:** split-band, rebuilt without coloring the rest of the voice.
- **Transient shaper.**
- **Gate.**

**COLOR & SPACE**
- **Saturation:** Tape, Tube, Fuzz or Hard Clip. 2x oversampled, with the loudness auto-matched.
- **Stereo:** mono, width, pan, and mono-bass below 80–200 Hz.
- **Convolution reverb:** Plate, Room, Hall or Drown (dark), with pre-delay and tone.
- **Tempo-synced delay:** 1/32 up to 1 bar, including dotted and triplet values, with ping-pong.

**OUTPUT**
- **Sidechain duck:** kick → 808.
- **3-band multiband compressor:** 150 Hz and 4 kHz splits.
- **Soft clipper.**
- **True-peak look-ahead limiter.**
- **Output gain.**

**A/B COMPARE** plays the untouched input, delay-matched and loudness-matched to the processed sound, so you judge the tone instead of the volume.

## ASSIST (mix doctor)

The teal **ASSIST** tab is kept apart from the settings tabs on purpose: nothing in it changes a knob until you press APPLY.

- **Link:** every GhostMix in the project registers with the others (same plugin binary, same process), so the Master GhostMix can
  hear every track. It also gives "Linked: Kick" ducking with no sidechain routing.
- **ANALYZE** (Master only): captures 8/12/20 s of every track at once while the song plays, lined up on the host timeline, and
  analyses 1/3-octave spectra (8192-point FFT, 2048 hop), BS.1770 loudness and stereo width.
- **Checks:** kick vs 808/bass share of the low end during kick hits (-> linked duck, depth 3-8 dB, 90 ms release), lead vocal
  presence (1.6-5 kHz vs the beat while singing: boost up to +3 dB on the vocal, cuts up to -3 dB on the two biggest maskers),
  sibilance (5-10 kHz vs body), level vs each preset's balance target (> 2 dB off), mix tone vs the references or the built-in
  curve (up to 3 moves, fixed on the track that makes > 45 % of the excess when possible), loudness target from the references,
  stereo bass below 120 Hz, master width vs references.
- **Fixes** land in three ASSIST-only bell bands per track (+/-6 dB max from ASSIST), plus the existing out / de-esser / duck /
  mono bass / width / loudness target knobs. Undo, before/after and a per-track lock are included.
- **Translation check** and **song energy scan** on the Master.
- Old projects load unchanged: the new parameters default to "no fix".

## Latency
About 1.8 ms: look-ahead for the limiter plus the oversampler. It stays the same on every preset, and FL compensates for it automatically.

## Tests
- `tests/test_strip.py`: renders all 24 presets through the real VST3 and checks:
  - the Master limiter holds -1.0 dBTP;
  - A/B compare lines up sample-accurately.
- `tests/harness.cpp` (build with `-DGM_TESTS=ON`) checks:
  - Auto Level on a hot vocal lands within 1 LU of target;
  - Auto Level on the Master hits -11 LUFS at -1.0 dBTP;
  - the sidechain duck pulls the 808 down when the kick hits.
