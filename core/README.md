# FEN!X GROOVE — Core Engine (v0.2, pre-plugin)

The musical brain of FEN!X GROOVE: **Music Theory Engine, Genre Intelligence Engine,
MIDI Generation Engine, Pattern Variation Engine and MIDI Export Engine** (handover spec §4.1),
written as plain C++17 with **no JUCE dependency**.

Why build the core first, without JUCE?
- It's where the product's value lives. The spec says *"must not simply produce random notes"*,
  and that is a property of this code, not of the UI.
- It can be tested in milliseconds on every commit. Plugin code can only really be tested inside a DAW.
- The JUCE plugin will link the `fenix_groove_core` target unchanged. `PluginProcessor` calls `generate()`,
  the piano roll edits `Pattern::notes`, and drag-and-drop writes `toMidiBytes()` to a temp file.

## Build & run

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure      # 27 tests

# Generate something and drag the .mid into FL Studio / Ableton
build/fenix_groove --genre techhouse --mode bass --key F --scale minor --bars 8 --seed 42 --bpm 126 --out bass.mid
```
On Windows, use the **x64 Native Tools Command Prompt for VS 2022** (or the VS Code CMake Tools extension).
The executable will be at `build\Release\fenix_groove.exe`.

`demo/` contains 10 ready-made MIDI files across all three genres.

## How generation works

```
params ─► Ctx            genre + subgenre + controls resolved to numbers
       ─► RHYTHM         (rhythm stream)    which 16ths sound, accents, slides
       ─► CONTOUR        (pitch stream)     a scale degree for EVERY 16th step
       ─► PHRASE PLAN    (variation stream) establish → vary rhythm → develop → turnaround
       ─► chords (EDM), chromatic approach notes (opt-in)
       ─► TIMING         (humanise stream)  swing, humanise, gate, glide → Notes
```

Key design decisions and the reasoning behind each:

| Decision | Why |
|---|---|
| Pitches are **scale degrees**, never raw MIDI | Out-of-scale notes are impossible by construction. A key change is just a remap, so the rhythm is untouched (spec §7). |
| **Four independent seeded streams** | "Regenerate Rhythm Only", "Pitch Only" and "Variation" each swap exactly one stream. Nothing else moves, and the tests prove it. |
| The contour covers *every* step, even silent ones | When a new rhythm is generated, it reveals different points of the *same* melody, so the melody survives. |
| Own RNG (xoshiro256\*\*), not `std::uniform_*_distribution` | Standard distributions are implementation-defined, so MSVC and Apple Clang would give different grooves for the same seed. A golden-hash test enforces bit-identical output. |
| Genres are **data tables** (`Genre.cpp`) | Adding a genre means adding a row, not new code paths. Tempo is advisory only. |
| Kick-aware bass anchors the root on the offbeat | The first version skipped the kick *and* placed the root on the kick, so Tech House basslines never played their root. A listening pass caught this, and it's now fixed (see "Lessons"). |

Phrase plan for 16 bars (spec §6.4). It scales proportionally for 4 and 8 bars:

| Bars | Engine behaviour |
|---|---|
| 1–4 | Motif stated exactly (the Variation control has no effect here) |
| 5–8 | Rhythmic variations: notes toggled, more often in the "answer" bars |
| 9–12 | Development: motif shifted (octave/4th/5th), plus neighbour-note ornaments |
| 13–16 | Light variation, then a phrase-ending **fill**: Run, Octave Bounce, Stutter, Drop-out, Approach or Pickup. *Auto* picks one by genre (Tech House favours drop-outs and approaches, Techno favours bounces and stutters, EDM favours runs). 8+ bar patterns also get a lighter mid-phrase fill. |

Variation = 0 gives a strict loop, because the user asked for one.

## What the tests prove (`tests/test_generator.cpp`)

Each test maps to a line of the spec:
- **285,052 notes** across 12 keys × 12 scales × 3 genres × 2 modes × all 16 styles: **zero out of scale**. Chromatic notes appear only when enabled.
- Same seed gives an identical pattern. **Golden hashes** must match on Windows, macOS and Linux (CI).
- Exact bar length, no notes spill past the end, monophonic, valid velocity and pitch, at every length from 1 to 32 bars.
- Fills vary: *Auto* uses ≥5 different endings per genre over 40 seeds. Each fill style does what it says, and drop-outs are truly silent.
- 16 bars **evolve** (some later bar always differs), but stay **related** (≥80% of runs keep >25% similarity to the motif).
- Density increases note count. Swing shifts only the odd 16ths. Tech House bass keeps <10% of notes on the kick.
- Key change keeps the rhythm identical (including 7→5-note scales). Diatonic transpose stays in scale.
- Regenerate Pitch keeps the rhythm. Regenerate Rhythm keeps the melody. Variation keeps the motif. Locked bars and notes survive.
- MIDI files round-trip every note. They were also validated independently with Python `mido`, and their lengths are exact, so clips loop cleanly.

Also verified locally: GCC 13 Release, Clang 18 Debug, and GCC with AddressSanitizer + UBSan (clean).

> **Golden hashes:** change them **only** when you mean to change the engine's output, and note it in
> the changelog. Users' saved seeds will produce different patterns after such a change, so this is
> also the moment to bump an `engineVersion` in the saved state.

## Lessons from this build (worth keeping)

1. **Tests prove rules, ears prove music.** All 27 tests passed on the first run, yet reading the piano roll showed three real problems: a missing root, an acid line down at 37 Hz, and a 1.5-octave melody leap. Keep the CLI piano roll and a listening pass in every iteration.
2. **Design for testability, not test afterwards.** Separate seed streams turned "regenerate rhythm only" from a vague promise into a one-line assertion.

## Not in scope yet (next modules)

Sample playback and pitch detection (the plugin layer in `../plugin` now provides the UI, transport sync, WAV render and state),
and the remaining spec. See `../HANDOFF_FOR_CHATGPT.md` for the proposed order. The handover document
received so far ends partway into §8 ("Integrated Sam…"), so the sample-engine requirements still need the rest of the spec.
