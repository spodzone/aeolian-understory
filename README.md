# Aeolian Understory

100% vibe-coded; if you're chill with that, welcome aboard.

Automated sound design for podcasts, nature recordings and anything else needing background accompaniment.

Built for Ardour 8 on macOS; may work on other OSs with any luck.

by **xylophilist** · xylophilist@sty.nu · https://sty.nu/

## Usage Notes

It takes the form of any other FX plugin, but it comes in two parts. Each half has its own mixer for how wet that layer is versus how much of the original dry signal is passed through:

1. **Texture** — a granular synth. Grains are harvested from a rolling buffer of the incoming audio, so the bed is always related to what you are hearing: speech texture, room tone, wind, birds, whatever is on the track. You control how many grains run, how long they are, how densely they spawn, where they read in the buffer, and how softly their edges fall off. **Texture Mix** sets wet grains against dry; an applause / noise gate can freeze harvesting and fade the bed when the spectrum turns into clap mush.

2. **Harmony** — on-the-fly accompaniment derived from the prevailing frequency of the incoming audio, coupled to stock chord patterns. It is meant to move slowly and cinematically: floating root from detected pitch, a palette of chords (sus4, add9, maj7, maj/min, and friends), and a Follow↔Pattern morph so the bed can either cling to the source pitch or lead with a progression while still containing that pitch class. **Harmony Mix** sets how much of that composed layer you hear. Hold freezes the current harmony for edits.

### Pitch range and voices

Harmony is clamped to an **Out lo / Out hi** range (defaults roughly E2–E6). Chord tones are fitted into that window; inversions and octaves are free as long as the notes belong to the current pattern. Bass spacing stays wide (at least a fifth at the bottom); upper voices can sit closer.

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

Harmony can render as internal oscillators — **sine**, **square**, or **sawtooth** — levelled with **Harmony Mix**, or it can leave the oscillators silent and drive external instruments over MIDI (**Wave → midi**).

#### MIDI

With Wave set to **midi**, the plugin exposes a VST3 event bus named **`Harmony MIDI`**. Each harmony voice is a sustained MIDI note on its own channel (voice 1 → channel 1, and so on), with GM string defaults by register (contrabass / cello / violin) so a multi-timbral General MIDI synth can sound like a small ensemble out of the box.

Ardour will not hear this unless the **audio** track has a real MIDI path:

1. Create the insert track with **Flexible I/O** (toggling flexible later is flaky).
2. Rescan plugins if needed, then re-insert Aeolian Understory.
3. Right-click the plugin → **Pin Connections** and confirm a **MIDI** output pin (`Harmony MIDI`). If you only see audio pins, the host has not registered the event bus yet.
4. In the mixer strip **Outputs…** grid, connect the track’s **MIDI** port — not audio **L / R / “1”** — to a MIDI track or bus that hosts your instrument. Audio outs into a synth’s MIDI **In** will stay silent.
5. Enable input monitoring on the MIDI track if you are not recording.

## Requirements (macOS)

- Xcode Command Line Tools (`xcode-select --install`)
- CMake (`brew install cmake`)
- VST3 SDK submodule:

```bash
git submodule update --init --recursive
```

## Build

```bash
cmake -GXcode -DSMTG_DISABLE_CODE_SIGNING=ON -S . -B build
cmake --build build --config Debug --target AeolianUnderstory
```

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

If an old `GranSynth.vst3` symlink is still in that folder, remove it.
