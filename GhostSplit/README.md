# GhostSplit: stem splitter + drum splitter (VST3 / AU / Standalone)

**SONG mode** splits a mixed song into Vocals, Drums, Bass, Guitar, Piano and Other. It can then split the drums further into Kick, Snare / Clap, Hi-Hats / Cymbals and Toms / Perc.

**DRUM LOOP mode** splits a drum loop or break into those four parts. It can optionally strip out bass and melody first with the AI model.

## How it works
- **AI separation:** this uses Demucs v4 (Hybrid Transformer, Meta AI, MIT) as ONNX graphs, exported by [demucs-onnx](https://github.com/StemSplit/demucs-onnx) (MIT). It runs on ONNX Runtime on the CPU.
  - **FAST** = `htdemucs_6s`, all 6 stems in one pass.
  - **BEST** = the `htdemucs_ft` specialist bag (one fine-tuned model per stem), plus `htdemucs_6s` for guitar and piano.
- **Chunked inference:** audio is processed in 7.8 s segments with 25% overlap and triangular crossfades. That's the same scheme Demucs uses.
- **Downloads:** the models and the ONNX Runtime library are downloaded once into a shared folder.
  - The runtime is unpacked from Microsoft's official release archive.
  - It is loaded at run time, so the plugin never links against it.
  - `Source/OrtMin.h` declares the few C-API entries used. The tests check them against a real runtime.
- **Post-processing:**
  - Whatever the models leave out of the mix is shared between the stems by energy (in the STFT domain), so the stems always add back up to the original.
  - "Bleed cleanup" blends toward sharper spectral masks, and the stems still add back up exactly.
- **Drum splitter:** semi-supervised NMF deconvolution on a log-frequency spectrogram.
  - Each drum starts from spectro-temporal templates (a kick's pitch drop, a snare's body + noise, a hat's short hiss…).
  - Each template is restricted to the frequency range where that drum can have energy.
  - Hits can only start at detected onsets.
  - Templates adapt to the actual kit.
  - Hit-level rules sort out the classic confusions: a distorted kick vs a tom (sub-bass test), and snare sizzle vs an open hat.
  - The result is turned into soft masks, so the four parts sum to the input.

## Tests
`cmake -DGSP_TESTS=ON`, target `GhostSplitTest`.

The tests cover:
- the drum splitter on 3 synthesized kits × 2 grooves (SDR vs the true parts, reconstruction, speed)
- residual sharing and clean-up
- ONNX Runtime plumbing with a dummy model (`tests/mkdummy.py`): chunking, cancel, a bad model
- the .tgz / .zip engine unpacking
- the plugin flow: load at 48 kHz, split, lanes, WAVs, preview / solo / master, following FL's transport, save / restore
- real Demucs separation of a synthetic song, run in CI with the downloaded FAST model
