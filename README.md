# Aeolian Understory (VST3)

by **xylophilist** · xylophilist@sty.nu · https://sty.nu/

Ambient granular / harmonic bed for lecture and podcast editing, nature recordings,
and anything else that wants a ducked understory rather than a lead. Built for Ardour
(and other VST3 hosts).

Milestone 3: Texture | Harmony UI — waveform + scrolling spectrogram, spectral tonality/applause gate.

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

## What’s next

See [](). Immediate: Milestone 4 — harmony grains + stock progressions.
