# FEN!X GROOVE

Bassline and melody generator plugin for Techno, Tech House and EDM.
Native C++17 · JUCE 8.0.15 (pinned) · CMake · VST3 / AU / Standalone.

![UI](docs/screenshot.png)

| Folder | What it is |
|---|---|
| `core/` | The musical engine: theory, genre profiles, generation, variation, MIDI export, scheduler. No JUCE, 31 unit tests. [Read more](core/README.md) |
| `plugin/` | The JUCE plugin: parameters, transport sync, preview synth, piano roll, drag-and-drop MIDI, WAV export, state save/restore, plus a headless smoke test |
| `.github/workflows/build.yml` | CI. Tests on Windows/macOS/Linux, then builds the Windows VST3 + `.exe` and macOS VST3 + AU + app, runs pluginval at strictness 10, and uploads them as downloadable artifacts |

**Get the plugin:** open the repo's **Actions** tab, click the latest green *build* run, scroll to **Artifacts**, and download **FENIX-GROOVE-Windows-x64**. Then follow [INSTALL.md](INSTALL.md).

## Build locally
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release        # first run downloads JUCE
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure  # engine tests + plugin smoke test
```
Windows needs Visual Studio 2022 or newer with the *Desktop development with C++* workload.

## Piano roll shortcuts
Ctrl+A select all · drag on empty grid to box-select · Shift/Ctrl-click add/remove · Ctrl+C / X / V / D copy, cut, paste, duplicate · arrows move (Shift+Up/Down = octave) · L lock · Del delete · double-click add/delete.
**To get notes into your DAW, drag the selected notes out of the plugin window** (or use the DRAG tile). DAWs don't accept note pastes from plugins, so drag-and-drop is the standard way. On Windows, Ctrl+C also puts a .mid file on the clipboard.

**RANGE** knob: 100% = full range, ~50% = no octave jumps, 0% = one-note flat line (rhythm only).

## Status (v0.3)
Done: spec §2 items 1–4 and 7–13, §5, §6, §7. This includes all generation controls and actions, lock notes/bars, undo/redo, host tempo sync, MIDI drag-and-drop, MIDI and WAV export, and saved state.
Waiting on the rest of the spec (§8 onward): importing your own bass/synth sample and auto-detecting its root note (spec items 5–6). Until then, playback and WAV export use the built-in preview synth.
