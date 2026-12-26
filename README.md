# Cobalt8M Controller 🐈

<p align="center"><a href="https://ko-fi.com/studio87"><img src="https://raw.githubusercontent.com/SpeakingColors/.github/main/assets/kofi-banner.svg" alt="Support Studio 87 on Ko-fi" width="440"></a></p>

<img src="assets/icon.svg" width="96" align="right" alt="icon">

Your Modal Cobalt8M inside your DAW: every knob, both ways, with its whole preset memory.

<p align="center"><img src="docs/screenshot.png" alt="Cobalt8M Controller window" width="900"><br><sub>The real plugin window. The preset names are made up.</sub></p>

**Manual:** [PDF, opens in the browser](https://github.com/SpeakingColors/Cobalt8M-Controller-VST/blob/main/docs/Cobalt8M-Controller-VST-manual.pdf)

## What it does
- **The whole patch**: 147 automatable controls with their real names and units: 40 algorithms, 31 filters, three envelopes, three LFOs, eight mod slots, 26 effects with the right knob names, arp, chord, voice modes.
- **Both ways**: turn a knob here or on the synth, the other side follows. The plugin opens the synth's MIDI port itself, so it works the same in every DAW.
- **Presets**: read, search, tag, load, store, rename, copy, swap and empty the 500 patches; the same for sequences and FX presets. Backup and restore everything as .syx.
- **The synth's own menu**: MIDI, clock, pedal, curves, screen, headphone level, MPE and socket filters, from the Settings page.
- **Safe**: the old preset is saved to a file before anything is replaced, and what was stored is read back.
- **On the track**: choose the interface input your synth is plugged into and its sound arrives on the track.
- Undo, redo, A and B, Init, a random button that makes playable sounds, envelopes and waves you can drag.

## Status
**0.4.5, being tested on a real Cobalt8M (Windows with Ableton Live 12, Linux with Bitwig).** Seen to work there: finding the synth, playing it, sending whole sounds, reading patches, names, FX presets and sequences, saving a preset to a file. That unit does not follow knobs and preset changes on its note channel; from 0.4.5 every knob move is followed by the whole sound, which that unit does take. That is not confirmed there yet. Storing has only been tried on a make-believe synth. Make a backup before you store something. Not included: drawing sequencer steps and firmware updates.

## Download
Downloads are on the [Releases page](https://github.com/SpeakingColors/Cobalt8M-Controller-VST/releases).

## Install notes
- **Windows:** the installer is not signed, so SmartScreen may show "Windows protected your PC": click More info, then Run anyway. How to avoid it: [code signing notes](docs/code-signing-policy.md).
- **macOS:** not signed or notarized by Apple (their program costs money; this project is free). macOS warns the first time; the easy fix is in [macOS install](docs/macos-install.md).
- **Linux:** Flatpak extension for Flatpak DAWs, or copy the .vst3 to `~/.vst3` (CLAP: `~/.clap`). Details in INSTALL.txt inside the zip.

## Build
`sh tests/run.sh` runs the core checks (no JUCE needed). For the plugin, clone JUCE 8 into `third_party/JUCE`, then `cmake -B build && cmake --build build`. `Cobalt8MPluginTest` checks the real window and processor against the simulated synth, `Cobalt8MSnap` makes the pictures.

<p align="center">
  <a href="https://ko-fi.com/studio87"><img src="https://img.shields.io/badge/Support_Studio_87-on_Ko--fi-FF5E5B?style=for-the-badge&logo=kofi&logoColor=white" alt="Support Studio 87 on Ko-fi"></a>
</p>

☕ Free and open source, made by one person. If it helps your music, a coffee on [Ko-fi](https://ko-fi.com/studio87) keeps it coming. 💜

## Docs
- [Interactive mockups](docs/README.md)
- [Roadmap](ROADMAP.md)
- [MIDI CC chart](docs/MIDI-IMPLEMENTATION.md)

## License
AGPL-3.0-or-later, see [LICENSE](LICENSE). The cat head logo is not part of it, see [LOGO.txt](LOGO.txt).

Not affiliated with or endorsed by any hardware maker named here. All trademarks belong to their owners.
