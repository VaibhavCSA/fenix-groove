# FEN!X GROOVE

Bassline and melody generator plugin for Techno, Tech House and EDM.
Native C++17 · JUCE 8.0.15 (pinned) · CMake · VST3 / AU / Standalone.

![UI](docs/screenshot.png)

| Folder | What it is |
|---|---|
| `core/` | The musical engine: theory, genre profiles, generation, variation, MIDI export, scheduler. Style DNA, pitch detection. No JUCE, 59 unit tests. [Read more](core/README.md) |
| `plugin/` | The JUCE plugin: parameters, transport sync, poly preview synth + one-shot sampler, piano roll with drum guide lane, drag-and-drop MIDI, WAV export, state save/restore, plus a headless smoke test |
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

## Style DNA (v0.4)
A **Style DNA** is a measurable description of a style. It holds:
- a 16-step rhythm map for bass and melody
- the kick/snare pattern (shown in the **DRUMS** lane under the piano roll)
- which steps anchor the root
- pitch habits (stepwise vs leaps, octave jumps, glide, accents)
- a chord progression
- the knob settings where the style lives

Pick one in **STYLE DNA**, or choose **EDM → UKG / 2-Step**, which brings the UKG DNA with it:
- 2-step kick on beat 1 and the "and" of 3
- 65% shuffle
- bass that dodges the second kick
- off-beat **Chord Stabs** (diatonic 7ths, rootless 9ths at high complexity, voice-led)

Built-in styles: UKG 2-Step, Rolling Tech House, Melodic Techno Arp. Picking a style moves the knobs to where that style lives, and every knob stays editable.

**LEARN A STYLE:** drop any reference .mid on the tile. FEN!X measures its rhythm, swing, articulation, pitch habits and whether it plays chords, then generates *new* patterns with that feel. An originality guard re-draws any bar that would be more than 80% similar to a bar of the reference. Learned styles are saved as `.fgstyle` files, and you can right-click the tile for your library. From the CLI: `fenix_groove --learn ref.mid --save my.fgstyle`.

## SOUND panel (v0.4)
- **SYNTH:** the built-in preview synth. It is polyphonic now; glide lines still slide on one voice.
- **SAMPLE:** drop a WAV/AIFF one-shot and the pattern plays your sound. FEN!X finds the root key itself:
  - It uses YIN pitch tracking after the attack, and corrects for detuning in cents.
  - For chord samples it names the chord (e.g. "Am7") and roots it.
  - **ROOT** overrides the detected key. **TUNE** shifts in semitones, **FINE** in cents, **RELEASE** sets the tail.

  EXPORT WAV renders with the same engine.

## Status (v0.4)
Done: spec §2 items 1–13, §5–§8, plus Style DNA, UKG / 2-Step, Chord Stabs and learn-a-style.
