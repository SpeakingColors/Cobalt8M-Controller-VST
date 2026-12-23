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

## Next
- [ ] First test on the real Cobalt8M: read, two-way knobs, store in one spare place, backup, restore. Then set the `hw` column in map/params.csv
- [ ] Test in Ableton Live, Bitwig and Studio One
- [ ] Sequencer grid: needs the layout of a stored sequence
- [ ] The synth's own menu settings (filters, clock source, screen and so on): the numbers are only partly known
- [ ] Real units for cutoff, LFO rate and delay time (needs measurements on the unit)
- [ ] Names of the three delay modes
- [ ] Later: other Modal synths (for example Argon8)

## Every cat plugin
- Draw through `catui::RenderGate` so meters and animations stop when the window is not in front (audio, automation and MIDI keep running)
- Settings page with MIDI filters on by default, selectable preset/backup folders, UI size reset to 100%

## Joystick Y+
The CC chart has no entry for Joystick Y+. The plugin sends the mod wheel (CC 1) for it; check on the real unit.
