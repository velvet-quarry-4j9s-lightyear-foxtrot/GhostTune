# 👻 GhostMix — local auto mix + master

GhostMix takes your stems and gives you back a mixed, mastered song with a full report of every setting it used. It runs entirely on your computer, with no uploads and no subscription. The same folder works on Windows and on Mac.

The default style, **PTOWN GHOST**, is built from your idowhatever FL Studio template. That means the top end is rolled off, the center stays solid while the edges are blurred, the 808 is the loudest melodic element, the reverb is dark and pre-delayed, and nothing below 150 Hz is wide. The master aims for -11 LUFS with a ceiling of -1.0 dBTP.

---

## 1. One-time setup

### Windows
1. Install **Python 3.12** from https://www.python.org/downloads/windows/. On the first installer screen, **tick "Add python.exe to PATH"**.
2. Unzip GhostMix somewhere permanent, such as `Documents\GhostMix`.
3. Double-click **`Start GhostMix (Windows).bat`**.
   - The first launch installs everything it needs. That takes 2–5 minutes and needs internet.
   - Every launch after that opens in a few seconds and works offline.
   - If Windows shows "Windows protected your PC", click **More info → Run anyway**.

### Mac
1. Install **Python 3.12** from https://www.python.org/downloads/macos/ (use the official installer, not the Xcode one).
2. Unzip GhostMix somewhere permanent, such as `Documents/GhostMix`.
3. Double-click **`Start GhostMix (Mac).command`**.
   - If macOS says it "can't be opened because it is from an unidentified developer", **right-click → Open → Open**. You only need to do this once. If that doesn't work, go to System Settings → Privacy & Security, scroll down, and click **Open Anyway**.
   - If it says "permission denied", open Terminal, type `chmod +x ` (with a space after it), drag the .command file into the window, and press Enter.
   - The first launch takes 2–5 minutes. Every launch after that is fast and works offline.

Once it's running, your browser opens to **http://127.0.0.1:7860**. That page is the app, and it's served by your own computer. To quit, close the black terminal window.

---

## 2. Exporting stems from FL Studio

1. **File → Export → WAV**.
2. Tick **Split mixer tracks**. This gives you one WAV per mixer insert.
3. Use 24-bit (or 32-bit float), and set it to the project's sample rate.
4. **Mute or bypass the plugins on your master track** before exporting, because GhostMix does the master itself.
5. All stems must start at the same point (bar 1). FL does this automatically.
6. Name your mixer tracks clearly (Kick, 808, Snare, Hats, Lead Vox, Adlibs, Piano and so on). GhostMix reads the file names to work out each stem's role.

If you only have **beat + vocals**, that works too. Export the beat as one file named "beat" and the vocals as their own files.

To **master only**, drop a single stereo bounce into the app. GhostMix detects this and skips the mixing step.

---

## 3. Using it

1. **Add files.** Drag in all the stems, or one bounce.
2. **Analyze.** A table shows the role GhostMix guessed for each file.
   - If a guess is wrong, type the correct role in the **Role** column.
   - Use **Level ± dB** to nudge a stem. For example, `+1.5` makes the vocal louder and `-2` makes the hats quieter.
3. Set the **target loudness** and choose a **style**.
4. Click **Mix & Master**. A 3-minute song with 10–15 stems takes about 1–3 minutes, depending on your computer.
5. Listen in the preview, then download your files or click **Open output folder**.

Output goes to `GhostMix Output` in your home folder, with one folder per run:

| File | What it is |
|---|---|
| `… - MASTER.wav` | The release file: 24-bit, at your loudness target, with true peak at or below the ceiling |
| `… - MIX (unmastered, -3 dBFS peak).wav` | The mix before mastering, with 3 dB of headroom, in case you want to master somewhere else |
| `… - processed stems.zip` | Every stem after its processing and level setting (32-bit float), plus the PLATE, DROWN and DELAY returns. Drop them into FL at 0 dB faders to keep tweaking |
| `… - report.txt` | Every move GhostMix made, with exact numbers and the reason for each |

### Roles
`kick`, `snare` (also covers claps), `hats`, `openhat`, `perc`, `808`, `bass`, `keys` (piano, synths, guitar), `bells` (also plucks), `pad`, `vox_lead`, `vox_back` (doubles and harmonies), `adlib`, `beat` (a full 2-track instrumental), `fx`, `other`, and `fullmix` (master only).

---

## 4. The settings, explained

**Target loudness (LUFS integrated).** This is how loud the finished master is, averaged over the whole song.
- **-12 to -10**: the range from your template. It's loud but still has punch. The default is -11.
- **-9 to -7**: very loud rap/trap. Expect the limiter to work harder, and the 808 can start to crunch.
- **-14**: the level Spotify and YouTube play everything at. If you master louder, they turn you down, so the extra loudness only costs you punch.

**True-peak ceiling (dBTP).** The highest level the waveform can reach, including the peaks that appear *between* samples. **-1.0** keeps the song from clipping after Spotify or Apple convert it to a compressed streaming format. If you hear distortion after uploading, use -1.2 to -1.5.

**Style**
- **PTOWN GHOST**: your template, with dark tops, soft clipping on the kick and 808, an 808 grit layer, chorus on the keys, and heavy DROWN reverb.
- **Clean / Neutral**: the same EQ moves and levels, but with no clipping, grit, chorus or tape, 40% less reverb, and a brighter top end.

**BPM.** Leave it at 0 and GhostMix detects the tempo. The tempo is only used to time the dotted-1/8 ping-pong delay. If the delay feels off-beat, type in the real BPM.

**Reverb/delay amount.** Multiplies every send in the template. At 1.0, the lead vocal sends 12% to PLATE and 10% to DELAY, and the keys send 40% to DROWN. 0.5 cuts all sends in half, and 1.5 makes them 50% wetter.

**Kick → 808 sidechain depth.** How far the 808 dips each time the kick hits (attack 1 ms, release 100 ms). The default of 4 dB sits inside your template's 3–5 dB range. Raise it if the kick gets buried, and lower it if the 808 starts to pump.

**Reference track.** Load a finished song you want to sound like. GhostMix compares the tone in 9 bands (60 Hz to 12 kHz) and pulls your master toward it. **Strength** controls how much of the difference it corrects (0.5 = half), and no band moves more than ±4 dB. **Match its loudness** also sets your target to the reference's LUFS.

---

## 5. What happens to each stem (PTOWN GHOST)

Every compressor setting is **auto-calibrated**. GhostMix searches for the threshold that produces the gain reduction listed here on the loud parts, the same amount a GR meter would show, so the settings hold up no matter how hot your stems are.

| Role | Chain |
|---|---|
| Kick | mono → HP 30 Hz → -3 dB @ 300 Hz, +2 dB @ 65 Hz, high shelf +2 dB @ 4 kHz → soft clip ~3 dB → **-17.5 LUFS** → drum bus |
| Snare/clap | HP 170 Hz, LP 13 kHz → -3 dB @ 500 Hz → auto resonance notches → 20% parallel saturation → comp 4:1, 15 ms / 60 ms, 2.5 dB GR → -19.5 LUFS → PLATE 20%, DROWN 10% → drum bus |
| Hats | HP 450 Hz, LP 15 kHz → -2.5 dB @ 7 kHz → comp 3:1, 5 / 40 ms, 2 dB GR → -25 LUFS → pan 6% right → drum bus |
| Open hat | same as hats but LP 12 kHz, 1.5 dB GR → -26 LUFS → pan 22% left |
| Perc | HP 300 Hz, LP 12 kHz → -25 LUFS → pan ±45%, alternating L/R → PLATE 10% |
| 808 | mono → HP 28 Hz (48 dB/oct) → -2 dB @ 250 Hz → comp 4:1, 1 / 100 ms, 2 dB GR → sidechained to kick → soft clip ~2 dB → **GRIT layer** (HP 150 Hz, +3 dB @ 1.5 kHz, distortion, LP 8 kHz, blended about 6 dB under the sub) → **-16.5 LUFS** (loudest melodic element) → straight to master |
| Keys | HP 140 Hz, LP 10 kHz → -3 dB @ 350 Hz, -1.5 dB @ 3 kHz (vocal pocket) → chorus 25% → 15% saturation → -21 LUFS → width ×1.3 → DROWN 40%, PLATE 10%, DELAY 15% → keys bus |
| Bells | HP 220 Hz, LP 13 kHz → chorus 25% → -23 LUFS → pan 20% right, width ×1.2 → DROWN 30%, DELAY 15% |
| Pad | HP 260 Hz, LP 7 kHz → -25 LUFS → width ×1.4 → DROWN 50% |
| Lead vocal | mono → HP 110 Hz → -3 dB @ 300 Hz, +1 dB shelf @ 9 kHz → auto resonance notches → de-esser (5–10 kHz, max 6 dB) → comp 4:1, 5 / 80 ms, **5 dB GR** → **-16 LUFS** → PLATE 12%, DELAY 10% → vox bus |
| Backing vocals | HP 150 Hz → -3 dB @ 300 Hz, -2 dB shelf @ 10 kHz → de-ess → comp 4 dB GR → -22 LUFS → width ×1.5 → PLATE 15%, DROWN 15% |
| Ad-libs | HP 200 Hz, LP 12 kHz → de-ess → comp 4 dB GR → -22.5 LUFS → pan ±30% alternating → DELAY 25%, PLATE 15% |
| Beat (2-track) | HP 25 Hz → -2 dB @ 2.5 kHz pocket (only if there's a lead vocal) → -16.5 LUFS |

**Busses**
- DRUM: 2:1, 10 / 100 ms, 1.5 dB GR.
- KEYS: HP 90 Hz, LP 14 kHz, 15% tape saturation.
- VOX: -2 dB @ 250 Hz, then 2.5:1 at 2 dB GR.

**Returns**
- PLATE: 20 ms pre-delay, lows cut at 300 Hz, highs cut at 6 kHz.
- DROWN: long and dark, with 45 ms pre-delay, lows cut at 400 Hz, highs cut at 3.5 kHz, and slow pitch modulation for the detuned feel.
- DELAY: ping-pong, dotted 1/8, 25% feedback, filtered to 200 Hz – 5 kHz.

**Master chain**
1. Gain-stage to -6 dBFS peak.
2. HP 24 Hz.
3. Mono below 150 Hz.
4. (Optional) reference tone match.
5. Low-band compressor below 150 Hz: 3:1, 30 / 150 ms, 2 dB GR.
6. Glue compressor: 2:1, 30 / 200 ms, 1.5 dB GR.
7. High shelf -1.5 dB @ 15 kHz.
8. Look-ahead true-peak limiter (4× oversampled, 5 ms look-ahead, 80 ms release). It's pushed automatically until the song hits your LUFS target.

All of these numbers live in `ghostmix/presets.py`. Edit them to make your own style.

---

## 6. Limits (be realistic)

- GhostMix is rule-based DSP, not a trained AI. It makes consistent, template-driven decisions and gets you an 80–90% mix fast. It won't make creative calls, like riding a vocal up on one word or muting the 808 for a drop.
- Always check the master on headphones, in the car and on a phone. If something sounds off, fix it with **Level ± dB** and run it again. Each run only takes a couple of minutes.
- The report flags the limiter when it's working hard. If the 808 crunches, lower the target by 1–2 LUFS.

## 7. Command line (optional)

```
# Windows
.venv\Scripts\python -m ghostmix.cli "C:\path\to\stems folder" --lufs -11
# Mac
.venv/bin/python -m ghostmix.cli ~/Music/stems --lufs -11 --reference ~/Music/ref.wav
```
Add `--help` to see every option, including `--role "file.wav=vox_lead"`, `--master-only`, `--style`, `--bpm` and `--duck`.

## Troubleshooting
- **The setup failed partway through:** delete the `.venv` folder and launch again.
- **The page didn't open:** go to http://127.0.0.1:7860 yourself. If 7860 is busy, the terminal window shows the port it used instead.
- **An MP3 won't load:** convert it to WAV first.
- **You moved the GhostMix folder:** delete `.venv` and launch again so it rebuilds.
