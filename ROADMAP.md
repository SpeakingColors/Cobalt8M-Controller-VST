# Roadmap: Cobalt8M controller

Controller for the Modal Cobalt8M, in the style of Modal's own app.

## Done
- [x] Plugin skeleton: parameter map from the manual, CC and NRPN send/receive, host automation, cat-ui look, CI on three systems
- [x] Release packaging: installers (Windows, macOS, Linux Flatpak extension), uninstallers and PDF manual built by the release workflow (test builds, not tested on real machines)

- [x] 0.3.0: the whole patch with real names and units, extra controls (NRPN), two-way link over the plugin's own MIDI port, instrument plugin so it opens in every DAW
- [x] 0.3.0: preset library for patches, sequences and FX presets: names, search, tags, load, store, rename, copy, swap, empty, backup, restore, compare; safety copy first, read back after
- [x] 0.3.0: window follows the approved mockup with every control live; drawings can be dragged; menus and questions inside the window; undo, redo, A and B
- [x] 0.3.0: sound of the synth on the track from an interface input; remembered setup; project recall
- [x] Checks against a simulated synth (`tests/`), run in CI; pluginval now really loads the plugin
- [x] 0.4.0: the synth's own menu settings; sequences read and written in the two parts they really travel in; names for the delay modes and chord inversions; CLAP version
- [x] 0.4.1: "Check my synth": a read-only test that writes a report
- [x] 0.4.5: every knob move is followed by the whole sound; the DAW keeps the computer keyboard on Linux (cmake/HostKeys.cmake, tests/linux_keys.cpp)
- [x] 0.4.4: finds the channel on which the synth takes knobs and preset changes (with MPE on it is not the note channel), sends whole sounds if there is none; storing always sends the sound on the screen first
- [x] 0.4.3: after the first real report: the editor now gets a session, so the synth tells its sound, name, channel and settings; sequences are put together from their 22 pieces; names are read by themselves
- [x] 0.4.2: the way of greeting the synth found on a real unit to be wrong is fixed; bigger text; the check also works when nothing answers

## Next
- [ ] First test on the real Cobalt8M: read, two-way knobs, store in one spare place, backup, restore. Then set the `hw` column in map/params.csv
- [ ] Test in Ableton Live, Bitwig and Studio One
- [ ] Sequencer grid: the notes inside a sequence are understood now (docs/MIDI-IMPLEMENTATION.md); drawing and editing them is not built yet
- [ ] Synth settings: check on the unit what it tells when asked; Omni and sync configuration
- [ ] Real units for cutoff, LFO rate and delay time (needs measurements on the unit)
- [ ] Later: other Modal synths (for example Argon8)

## Every cat plugin
- Draw through `catui::RenderGate` so meters and animations stop when the window is not in front (audio, automation and MIDI keep running)
- Settings page with MIDI filters on by default, selectable preset/backup folders, UI size reset to 100%

## Joystick Y+
The CC chart has no entry for Joystick Y+. The plugin sends the mod wheel (CC 1) for it; check on the real unit.
