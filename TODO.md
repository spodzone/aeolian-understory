# Aeolian Understory — TODO / roadmap

by **xylophilist** · xylophilist@sty.nu

Speech-aware ambient / granular “house” bed for lectures, podcasts, and nature
recordings (forests, waterfalls, birds, and friends). Runs as a VST3 effect (Ardour).
**Ducking lives in Ardour** (sidechain / volume); this plugin generates the understory
and stays out of the way of bad source material.

## Done

- [x] Toolchain: Xcode CLT, CMake, VST3 SDK submodule
- [x] CMake project (examples / VSTGUI off)
- [x] Stereo pass-through processor + controller
- [x] Mix + Bypass parameters (host generic UI)
- [x] Named **Aeolian Understory** (by xylophilist); bundle `AeolianUnderstory.vst3`
- [x] Build → install under `~/Library/Audio/Plug-Ins/VST3`
- [x] **Milestone 1:** 2 s stereo ring buffer + texture grain pool M (default 20)
- [x] Params: Grains, Grain Size, Density, Position, Jitter, Envelope, Smear + Mix/Bypass
- [x] Hann / soft-rect envelope morph; smear = slower crawl through source
- [x] Wet/dry Mix wired through grain wet bus (host generic UI)

## Building the thing

Reminder:

```
cmake --build build --config Debug --target AeolianUnderstory
```

## Vision (end state)

Auto-ish ambient understory derived from the source:

- Faint sus-heavy chords and soft pulse, tied to the source but not fighting it
- Functionally quiet under speech (Ardour ducks); may “run on” after phrases when you allow level
- **Silent / frozen on applause** and other broadband mush (plugin responsibility)
- Editable later in the video cut: prefer slow harmonic rhythm, stable voices, high inertia
- Optional **MIDI out** of harmony voices → external synths for different instrumentation
  (internal grains remain for texture / built-in bed)

**Not in plugin:** sidechain ducking, Cher-style retune scoops on the dry lecture.
**Quantize = snap pitch targets** to scale/chord tones for the bed only.



## Architecture sketch

```
input
  → ring buffer
  → FFT / analysis (tonality, f0, formants, tempo hints)
  → tonality / applause gate
  → key + stock chord patterns (sus4 & friends)
  → Follow ↔ Pattern blend (LFO) + “chord contains formant” constraint
  → optional target quantize (no appoggiatura crush)
  → voice-leading for N harmony voices (horizontal, bass-spaced)
  → octave / inversion motion
  → grain engine:
        N ≈ 4±2  harmony grains (chord / sustained lines)
        M ≈ 10+  texture grains (classic granular fragments / smear)
  → audio out  (Ardour ducks / edits)
  → [later] MIDI out of N harmony voices → other synths
```



## Milestones

### 1. Buffer + texture grains (conventional granular)

- [x] Rolling ring buffer of recent stereo input
- [x] Texture grain pool **M** (default 20, user-controllable 1–64)
- [x] Params: grain count M, size, density, position / jitter
- [x] Temporal envelope / edge shape (Hann ↔ soft-rect — “edge drop-off”)
- [x] Temporal smear (grains longer than the source window)
- [x] Wet/dry Mix — wire grain output through it
- [x] Host custom editor shell: **Texture** bordered panel
- [x] **Milestone 2:** live buffer waveform + texture grain overlay under Texture panel
- [x] **Milestone 3:** hopped FFT analysis, tonality/applause gate, Harmony column + spectrogram
- [x] **Milestone 4:** harmony oscillators, chord patterns, quantize, floating root
- [x] **Milestone 5:** Follow↔Pattern LFO morph + Hold harmony
- [x] **Milestone 6:** persistent voices, nearest-tone leading, bass ≥ P5
- [x] **Milestone 9:** Harmony MIDI out (Wave → midi; GM strings defaults)
- [ ] Sanity check in Ardour on lecture material
- [~] **Milestones 7–8:** skipped for now (tempo/pulse + edit workflow docs)

### 2. Live display

- [x] Custom editor (VSTGUI) — Texture section layout
- [x] Scrolling waveform of the buffer
- [x] Overlay active grains (start, length, amplitude; texture M)
- [x] Tonality / gate / f0 readouts on spectrogram (chord/tempo later)

### 3. Spectral intelligence / gate

- [x] Hopped FFT (or equivalent) on analysis path
- [x] Spectral flatness / peakiness — prevailing tone(s) vs “spread of shite”
- [ ] Optional harmonicity check around candidate f0
- [ ] Prevailing peaks (1–3) + smoothing over time
- [x] **Band-limit candidates:** keep only **100 Hz < f0 < 1200 Hz** (reject below/above).
  Drops low-frequency wind-strike rumble and other junk; sanity-check for speech/nature beds
- [x] **Applause / noise gate:** loud + flat → stop harvesting, fade bed toward silence
  (don’t rely on Ardour ducking for this — analysis must not learn clapping)
- [x] Tonality (or gate) as visible / automatable parameter for debugging
- [x] UI: Texture | Harmony columns (settings above, waveform | spectrogram below); Mix in Texture

### 4. Harmony grains + stock progressions

- [x] Separate harmony voice pool **N** (default 4, range 1–7)
- [x] Chord vocabulary checkboxes: sus4, add9, add2, 11, dim, maj, min, sus7, aug
- [x] Floating root from detected peaks / f0 — **no fixed key per lecture**
- [x] Chord-change speed control (maps to seconds; no tempo sync yet)
- [x] Pitch quantize: none / equal tempered / just / A-432 / pythagorean / tertian / schismatic
- [x] Oscillator waveforms: sine / square / sawtooth / **midi** (external)
- [ ] Key-change rate control (deferred — no fixed key workflow)
- [ ] Pitch-target quantize to scale/chord only as a separate “follow speech” mode

### 5. Follow vs pattern + formant constraint

- [x] Mode A: detected fundamental ≈ root (Follow)
- [x] Mode B: progression leads; voicing chosen so f0 pitch-class is contained (Pattern)
- [x] Slow LFO between Follow ↔ Pattern (rate slider, 8–180 s cycle)
- [x] Freeze-harmony / Hold (locks chord + blend for edits)

### 6. Voice-leading, register, octave

- [x] N voices as **persistent parts**, not random picks per grain
- [x] Horizontal motion: nearest-tone voice-leading (limited leaps; hard pitch steps, no glissandi)
- [x] Melody-ish continuity on at least one upper voice
- [x] Bass spacing: wider intervals low (fifths/octaves); tighter colour above ~150–200 Hz
- [x] Oscillating octave / inversion so the same pitch-classes reform over time
- [ ] Keep pad energy out of the core speech band where practical

### 7. Tempo + soft “house” pulse

- [~] Skipped for now (manual chord Speed is enough for lecture beds)
- [ ] Tempo analysis / estimate from source (with manual override — lectures are awkward)
- [ ] Use tempo for: chord duration in beats, grain density, optional soft pulse
- [ ] Very quiet rhythmic layer (filtered noise / soft tick) — optional, late
- [ ] Prefer bar/phrase-ish behaviour over sample-accurate picture sync

### 8. Edit-friendly / workflow

- [~] Skipped as a milestone — defaults already favor slow harmony + applause gate
- [ ] Assume soundtrack will be cut, ducked, and trimmed in the video edit
- [ ] Defaults: slow harmonic rhythm, stable voices, applause gate on
- [ ] Document Ardour setup: bed on separate track, sidechain from speech, plugin gate for applause
- [ ] Optional later: dual outs or internal harmony/texture mix for separate ducking stems

### 9. MIDI out → external instrumentation

Same harmony brain as audio; event output so Ardour (or another host) can
route notes into other softsynths / samplers.

- [x] VST3 event/MIDI output bus alongside audio (`Harmony MIDI`)
- [x] Emit **slow sustained** notes for the N harmony voices (not per texture grain)
- [x] Gate / applause → MIDI all-notes-off (and mute internal oscillators)
- [x] Wave menu → **midi** enables MIDI out and mutes internal harmony audio
- [x] One MIDI channel per voice (0…N−1); GM defaults: contrabass / cello / violin by register
- [ ] Verify routing in Ardour (plugin MIDI → instrument track); note host quirks
- [ ] Optional later: CC for tonality / expression; tempo-related timing if useful

### 10. Polish

- [ ] Presets (lecture pad, more pulse, freeze, MIDI conductor, etc.)
- [ ] State / automation coverage for all meaningful params
- [ ] Performance pass (analysis hop vs audio thread; no FFT on every sample)
- [ ] Release build, codesign as needed for the machines you use



## Explicit non-goals (for now)

- Built-in sidechain ducking (Ardour)
- Processing / “Autotune” of the dry lecture vocal
- Cher-style crushed appoggiaturas / fast retune scoops
- Fully automatic key detection as the primary workflow (manual key first)
- JUCE (unless UI pain forces a revisit)



## Parameter wishlist (accumulate as we go)

| Area | Controls |
|------|----------|
| Mix | Mix, Bypass |
| Texture M | Count, size, density, jitter, envelope shape, smear |
| Harmony N | Count (1–7), change speed, wave, quantize, chord pattern enables |
| Analysis | Tonality threshold, gate attack/release, freeze on gate, f0 band (default 100–1200 Hz) |
| Harmony | Key, scale, progression, chord period (s/beats), key period (s/beats) |
| Blend | Follow ↔ Pattern, LFO rate/depth |
| Pitch | Quantize on/off / amount |
| Voicing | Bass spacing, octave/inversion motion, voice-lead smoothness |
| Tempo | Manual BPM, sync from analysis, pulse amount |
| MIDI | Wave → midi; Harmony MIDI bus; ch/voice; GM strings (bass/cello/violin) |
| Display | Zoom, freeze UI, show N vs M |



## Immediate next step

Sanity-check Milestone 9 in Ardour (Wave → midi, route Harmony MIDI → GM/string instruments). Then Milestone 10 polish.
