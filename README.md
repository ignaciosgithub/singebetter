# SingeBetter

A real-time **Singing Voice Beautifier** plugin (VST3 + Standalone) for FL Studio and any other
VST3-capable DAW, inspired by SVB research (NSVB, ConTuner): improve intonation and vocal tone in
real time while keeping the singer's original timbre and lyrics.

## Features

### Real-time voice beautifier
- **Pitch correction**: YIN pitch detection + low-latency time-domain pitch shifting.
  Snaps to the selected **Key** and **Scale** (Major / Minor / Chromatic), with
  **Strength** (how far toward the target note) and **Retune Speed** (natural glide vs. hard tune).
- **Tone enhancement chain**: high-pass rumble filter, **De-Ess**, **Warmth** (soft saturation),
  **Presence** and **Air** EQ shelves, gentle **Compression**, and a dry/wet **Mix**.
- Live pitch readout (detected Hz → target Hz), separate bypasses for tuning and tone.
- Latency (~40 ms grain) is reported to the host so the DAW compensates automatically.

### Melodyne-style clip editor (offline, render to audio)
1. **Capture** — record the incoming vocal into the plugin (up to 60 s).
2. **Analyse** — detects the pitch curve and segments it into notes shown on a piano-roll.
3. **Edit** — drag notes up/down in semitones (double-click resets), set **Snap** (pull each note
   to its exact centre) and **Flatten** (reduce vibrato/drift).
4. **Preview** — hear the corrected clip through the plugin output.
5. **Render WAV** — export the corrected clip as a 24-bit WAV to drop back into your DAW.

## Building

Requires CMake ≥ 3.22 and a C++17 compiler. JUCE is fetched automatically.

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Artifacts land in `build/SingeBetter_artefacts/Release/` (`VST3/SingeBetter.vst3` and a
Standalone app). On Linux install the usual JUCE dev packages first (see
`.github/workflows/build.yml`). CI builds Windows, macOS and Linux binaries on every push —
grab them from the workflow artifacts.

### Installing in FL Studio (Windows)
Copy `SingeBetter.vst3` to `C:\Program Files\Common Files\VST3\`, then run
*Options → Manage plugins → Find plugins*. Load **SingeBetter** as an effect on your vocal
mixer track.

## Notes on the approach

Full neural SVB models (NSVB's CVAE, ConTuner's diffusion decoder) are not real-time-safe inside
a DAW audio callback. SingeBetter implements the classic-DSP core of the same pipeline —
pitch tracking, scale-aware pitch mapping and time-domain resynthesis that preserves timbre —
in real time, and moves the heavier "note-level" editing (as in SADTW-aligned template
correction) to the offline clip editor where edits are previewed and rendered to audio clips.
