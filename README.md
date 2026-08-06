# Aeolian Understory (VST3)

by **xylophilist** · xylophilist@sty.nu · https://sty.nu/

Ambient granular / harmonic bed for lecture and podcast editing, nature recordings,
and anything else that wants a ducked understory rather than a lead. Built for Ardour
(and other VST3 hosts).

Milestone 9: Harmony MIDI out (Wave → midi), GM string ensemble defaults.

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

**MIDI out (Ardour) — important:**

Track outputs named **L / R / “1”** are **audio**. Connecting “1” to General MIDI
Synth **In** will stay silent. Our MIDI bus is named **`Harmony MIDI`**.

1. Wave → **midi** (status should say `MIDI OUT active`).
2. Audio track must use **Flexible I/O** (create that way; toggling later is flaky).
3. **Window → Plugin Manager → Rescan** so Ardour learns the event bus.
4. Right-click the plugin → **Pin Connections**. You should see a **MIDI** output
   pin (Harmony MIDI). If you only see audio pins, rescan / re-insert the plugin.
5. Mixer strip **Outputs…** → routing grid: connect the track’s **MIDI** port
   (not L/R/1) → the MIDI track / GM Synth **MIDI** input.
6. MIDI track: enable input monitoring if you are not recording.

One GM Synth is multi-timbral: voice 1→ch1 contrabass, mid→cello, upper→violin.

## What’s next

See []().
