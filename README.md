# Aeolian Understory

![Aeolian Understory plugin UI](screenshots/screenshot-aeolian-understory-plugin.png)


Automated ambient sound design for podcasts, nature recordings and anything else needing background accompaniment.

A VST3 plugin built for Ardour 8 on macOS; may work in other DAWs on other OSs with any luck.

100% vibe-coded; if you're chill with that, welcome aboard.

Copyright **xylophilist** · xylophilist@sty.nu · https://sty.nu/ · 2026-
The MIT License applies.

## Usage Notes

It takes the form of any other FX plugin, but it presents two parts. Each half has its own mixer for much it contributes (dry/wet):

1. **Texture** — a granular synth. Grains are harvested from a rolling buffer of the incoming audio, so the bed is always related to what you are hearing: speech texture, room tone, wind, birds, whatever is on the track. You control how many grains run, how long they are, how densely they spawn, where they read in the buffer, and how softly their edges fall off. **Texture Mix** sets wet grains against dry; an applause / noise gate can freeze harvesting and fade the bed when the spectrum turns into clap mush.

2. **Harmony** — on-the-fly accompaniment derived from the prevailing frequency of the incoming audio, coupled to stock chord patterns. It is meant to move slowly and cinematically: floating root from detected pitch, a palette of chords (sus4, add9, maj7, maj/min, and friends), and a Follow↔Pattern morph so the bed can either cling to the source pitch or lead with a progression while still containing that pitch class. **Harmony Mix** sets how much of that composed layer you hear. Hold freezes the current harmony for edits.

### Pitch range and voices

Harmony works by detecting the two most prevalent frequencies in the input audio, optionally quantizing them to a particular tuning, choosing a chord pattern from the selected set where the interval between the two frequencies is present and ensuring the voices generate that chord (in some inversion or other). The detected frequencies can be constrained to a particular input lo and hi range.

Harmony is clamped to an **Out lo / Out hi** range (defaults roughly E2–E6). Chord tones are fitted into that window; inversions and octaves are free as long as the notes belong to the current pattern. An interval of at least a fifth is maintained between the lowest two notes to avoid muddy bass; upper voices can sit closer.

**Voices** set how many concurrent harmony parts you get (1–7). **Five is typically recommended** — enough for a small ensemble without crowding the speech band. Parts are persistent: when the chord changes they prefer nearby chord tones rather than jumping around.

Harmonic rhythm is intentionally slow. Chord-change **Speed** is measured in seconds (not tempo sync), and the Follow↔Pattern LFO cycles over a long period so the bed drifts rather than chatters.

### Quantize / tuning

Detected and voiced pitches can be quantized to several tunings:

- none
- equal tempered
- just
- A-432
- Pythagorean
- tertian
- schismatic

Use whatever fits the material; equal tempered is the safe default for lecture and podcast work - coupled with a MIDI mapping to strings it lends a classical feel out of the box.

### Output format

The Texture half of the plugin always returns an audio stream.

Harmony operates in two primary modes: it can generate its own sine, square or sawtooth waves, or it can swap to generating a MIDI bus.

#### MIDI

With Wave set to **midi**, the plugin exposes a VST3 event bus named **`Harmony MIDI`**. Each harmony voice is a sustained MIDI note on its own channel (voice 1 → channel 1, and so on); by default it uses General MIDI string instruments by register (contrabass / cello / violin) to sound like a small string ensemble out of the box.

Ardour needs careful configuration for this to work.

* The audio track should have `Flexible I/O` (preferably at time of creation)
* Create a new MIDI track and add a midi synthesizer (General MIDI, Dexer, Cardinal, SurgeXT or others to taste)
* Check the track `Outputs` connections grid and connect the non-audio output from your audio track to the MIDI track's input
* Feel free to use multiple MIDI tracks and different synthesizers as you wish.

Because the MIDI tracks are separate, you can easily duck the volume relative to the input audio (or any other track). This is ideal for speech such as lectures or podcasts where we want an unintrusive, almost subconscious, ambient bed with clear signal above it.

## Installation

### Requirements (macOS)

- Xcode Command Line Tools (`xcode-select --install`)
- CMake (`brew install cmake`)
- VST3 SDK submodule:

```bash
git submodule update --init --recursive
```

### Building

Fastest, and the path CI-style scripts should use (needs `brew install ninja`):

```bash
./build.sh          # Debug
./build.sh Release
```

or by hand:

```bash
cmake -GNinja -DCMAKE_BUILD_TYPE=Debug -DSMTG_DISABLE_CODE_SIGNING=ON -S . -B build
cmake --build build
```

Xcode project, if you prefer the IDE:

```bash
cmake -GXcode -DSMTG_DISABLE_CODE_SIGNING=ON -S . -B build-xcode
cmake --build build-xcode --config Debug --target AeolianUnderstory
```

Do not point two generators at the same build directory. Switching generators
in place fails with `generator : Xcode does not match the generator used
previously: Ninja`; delete the build directory first (or use a separate one as
above).

The plugin bundle lands under:

```text
build/VST3/Debug/AeolianUnderstory.vst3
```

The Steinberg CMake helpers usually symlink it into `~/Library/Audio/Plug-Ins/VST3/`.

Manual install if needed:

```bash
mkdir -p ~/Library/Audio/Plug-Ins/VST3
ln -sfn "$(pwd)/build/VST3/Debug/AeolianUnderstory.vst3" \
  ~/Library/Audio/Plug-Ins/VST3/AeolianUnderstory.vst3
```

Rescan plugins in Ardour (or restart) and insert **Aeolian Understory**.
