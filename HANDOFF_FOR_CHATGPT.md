# Handoff → ChatGPT (planner) — FEN!X GROOVE

**From:** Claude (coding)  **Date:** 2026-11-29  **Repo:** github.com/VaibhavCSA/fenix-groove (private)

## State: v0.4.1 (Style DNA, UKG, chord stabs, learn-a-style, sampler). Earlier sections describe v0.3.
- `core/`: the musical engine (C++17, no JUCE). Theory (12 scales), genre/subgenre profiles (3 genres + 14 subgenres), 8 bass + 8 melody styles, a 16-bar phrase plan, 4 independent seed streams, key remap, diatonic transpose, locks, SMF export/import, and a sample-accurate loop scheduler.
- `plugin/`: JUCE 8.0.15 (pinned) instrument, built as VST3 + Standalone (+ AU on macOS). It has:
  - 24 automatable parameters (incl. RANGE) (every spec §7 control, plus preview level/tone)
  - Buttons: Generate / Variation / Rhythm only / Pitch only / Transpose ± / Undo / Redo
  - A DAW-style piano roll (multi-select, copy/paste/duplicate, drag the selection to the DAW, lock note/bar; edited notes auto-lock)
  - Host transport + BPM sync, or an internal Play button
  - MIDI out, a built-in mono preview synth (saw + sub, filter envelope, 303-style glide)
  - Drag MIDI into the DAW, Export MIDI, Export WAV (24-bit, 44.1 kHz)
  - Full state save/restore, including edits, locks and seeds

## Verified (by Claude, on Linux)
- 31/31 engine tests (GCC + Clang, ASan/UBSan clean). Covers scale-lock over 285k notes, the cross-platform golden hash, phrase evolution, regenerate semantics, and the scheduler firing every note exactly once for any block size.
- Plugin smoke test (fake host, 26 checks): audible and finite audio, MIDI-out count = notes × loops, transport stop, odd block sizes, key-change keeps rhythm, undo, locked edits survive regeneration, save/restore exact, MIDI and WAV export, all genre×mode combos, editor renders.
- **CI (GitHub Actions, run 46231146375, all green):** engine tests pass on Windows/MSVC, macOS/Apple Clang and Linux/GCC, so golden hashes match and seeds are portable. Windows VST3 + Standalone and macOS universal VST3 + AU + app both build, pass the smoke test, and pass **pluginval at strictness 10** (all 12 test groups). Installable artifacts are published per run.
- **Not verified yet:** loading in FL Studio / Ableton on Vaibhav's machine (needs a human ear and eyes).

## v0.3.1: smarter phrase endings (user feedback: "the last bar always has the same notes")
- Root cause: the turnaround was one fixed rule (a 4/8-step scale run in the last bar of every pattern).
- Fix: a `FillType` system with 6 fills (Run, Octave Bounce, Stutter, Drop-out, Approach, Pickup), plus None/Auto. Auto is genre-weighted and drawn from the variation seed, so the VARIATION button re-rolls it. 8+ bar patterns get a lighter mid-phrase fill. Drop-outs cut off ringing notes. New FILL selector in the plugin; the fill used is shown in the status bar.
- Golden hashes were deliberately re-frozen (engine output changed). Saved projects are unaffected because they store notes.

## v0.3.2: select / copy / paste / drag selection to the DAW, plus a RANGE knob
User feedback: "I can't select all the notes and Ctrl+C them into my DAW" and "I want to control the octave jumps, down to one note like a flat line".
- **Important constraint (explain this to Vaibhav if it comes up again):** no plugin can Ctrl+V notes straight into FL Studio's or Ableton's piano roll. Each DAW's note clipboard is private to that DAW. The industry-standard path, used by Scaler and Captain Chords, is drag-and-drop of a .mid file. That's what we built:
  - The piano roll is now DAW-style: Ctrl+A, box-select (drag on empty grid), Shift/Ctrl-click to add or remove, move/resize/arrow-nudge a whole selection (Shift+Up/Down = octave), Ctrl+C/X/V/D (copy/cut/paste/duplicate; paste goes to the last clicked grid spot, marked with an amber triangle), L or Alt-click = lock, Delete, Esc.
  - **Dragging the selected notes out of the plugin window drops them into the DAW** as a bar-aligned .mid. The "DRAG n NOTES INTO DAW" tile exports the selection too, or the whole pattern if nothing is selected.
  - On Windows, Ctrl+C also puts the .mid on the system clipboard as a file (CF_HDROP), so it can be pasted wherever files can be pasted (Explorer, the FL browser, a playlist). The internal clipboard is shared between plugin instances.
  - Engine logic lives in `core/Editing.{h,cpp}` (copyNotes, pasteClip, duplicateOffset, extractNotes, normalisePattern), with 5 unit tests.
- **RANGE knob** (param `range`, default 100% = previous behaviour, so golden hashes are unchanged): 0% gives every note the root (a flat line; only the rhythm moves). At 50% or below, the line fits inside one octave (no octave jumps). It also scales down the generator's octave-jump probability. It's applied as a pitch-only post-pass, so the rhythm is identical at any setting (tested). Locked/edited notes keep their pitch on purpose. CLI: `--range`.
- Tests: 41/41 engine tests. The plugin smoke test has 34 checks, including Ctrl+A, the selection .mid, Delete, Ctrl+V and RANGE 0 driven through the real editor. **CI run 46236953463: all 6 jobs green** (Windows/macOS builds + pluginval).

## v0.4: Style DNA, UKG / 2-Step, Chord Stabs, learn-a-style, SOUND panel
User asks: "make the VST create basslines/melodies like Anyma / Fisher / Dom Dolla", "reference UKG under EDM", "import one-shots so the MIDI plays that sound, change its pitch, and analyse what key the sound is in". The user approved option A (polyphonic chord stabs).

- **Style DNA** (`core/StyleDNA.{h,cpp}`) is a measurable style description:
  - 16-step bass and melody rhythm templates
  - kick/snare map plus "kick avoid" strength
  - root anchor steps
  - pitch habits (root emphasis, stepwise, octave jump, glide, accent)
  - chord progressions
  - suggested knob values

  Built-ins: **UKG 2-Step**, **Rolling Tech House**, **Melodic Techno Arp**. Artist names are deliberately not used as presets: styles are described by their measurable traits.
  - New param `styleDna`. Picking a style moves swing/gate/density/range/glide/groove/bpm to the style's home values. All knobs stay editable, and a restored session keeps its own knobs.
  - **EDM → UKG / 2-Step** subgenre uses the UKG DNA automatically:
    - kick on 1 and the "and" of 3, snares on 2 and 4
    - 65% shuffle, 132 BPM
    - bass lands with kick 1 and skips around kick 2
  - The piano roll has a **DRUMS guide lane** showing the active style's kick and snare.
- **Chord Stabs** (new melody style #9):
  - Every melody onset becomes a diatonic 7th chord on the bar's progression root (UKG minor: i–iv–VI–v), voiced inside an octave-and-a-bit window so the voices move smoothly.
  - Complexity > 0.65 gives rootless 9ths; below 0.3, triads. Inner voices are 6 velocity steps quieter.
  - The pitch seed picks a progression variant (so PITCH ONLY re-voices). It's applied after timing, so the rhythm logic is untouched.
  - `normalisePattern` / `hasOverlaps` are chord-aware (notes sharing a start are one chord).
- **Learn a style** (`learnStyle`): drop any .mid on the LEARN A STYLE tile, or use the CLI `--learn ref.mid --save x.fgstyle`. It measures:
  - the rhythm histogram (clamped 5–95%, so it's a feel, not a fixed rhythm)
  - swing from odd-16th offsets, and gate
  - legato → glide
  - step/octave intervals and the root on strong steps
  - range
  - polyphony → Stabs plus chord size

  **Originality guard:** if any generated bar is >80% similar (Jaccard of step × pitch-class) to any reference bar, it re-draws the seeds and loosens the learned rhythm 12% per retry, keeping the least similar result. Learned styles are saved to `<user app data>/FenixGroove/Styles/*.fgstyle` (a text format); right-click the tile for the library. The learned style is saved in the session state.
- **SOUND panel / sampler:**
  - Synth/Sample toggle, a drop zone with waveform, a detected-key readout, ROOT override, TUNE (±24 st), FINE (±100 c), RELEASE (5–2000 ms).
  - `SoundEngine`: an 8-voice poly synth (a glide note re-uses the held voice, so mono 303 slides are preserved) plus an 8-voice linear-interpolated sampler. The same engine is used for EXPORT WAV. A tanh safety stage prevents clipping on stacked chords.
  - Root detection (`core/PitchDetect`): YIN after the attack, median over frames, cents + confidence. For chords, a Goertzel chroma C2–B6 is matched to maj/min/maj7/m7/7, and a chord is only reported when the chroma is not explained by one harmonic tone at the YIN pitch, so a saw's harmonics aren't mis-read as a chord. AUTO root also corrects the sample's cents offset. The sample path is saved in state and reloaded if the file still exists.
- **Bug fixed (pre-existing, exposed by the sampler):** if the pattern changed while a note was sounding, its note-off was never sent, leaving stuck notes in the DAW. Now sounding notes are ended on a pattern swap. **Proof:** the new smoke test fails with the fix disabled and passes with it.
- **Tests:** 59/59 engine tests (+18). The smoke test has 57 checks (+23):
  - UKG/stabs: bass histogram vs template r = 0.994, stabs r = 0.998
  - learning: rhythm r > 0.97, swing recovered within 0.12, guard ≤ 0.8 on the source seed
  - pitch detection: sine A2, saw F#1, +30 cents, Karplus-Strong pluck, Am7, C triad, noise rejection
  - sampler in the real plugin: A4 sample on A5 → measured A5; TUNE −12; ROOT override; WAV export pitch; state restore

  **CI run 46242675410: all 6 jobs green**, including pluginval strictness 10. (Run 46242434814 failed only on a missing `<algorithm>` include that MSVC/GCC-CI needed; fixed.)
- Golden hashes unchanged: the new paths only switch on with a Style DNA, the UKG subgenre, or Stabs.

## v0.4.1: fix "I generate and the notes are the same" (user report)
Diagnosis was measured, not guessed. Pattern similarity across 20 seeds: the engine varied fine in all genres (0.03–0.08), but:
1. **Chord Stabs had 0.28 similarity:** every seed played the same four-chord progression, and only the rhythm changed.
2. **Learned styles set RANGE = span/19 with no floor.** A root-heavy reference gave RANGE ≈ 0.1, so **only 2 pitches across 20 GENERATE presses**. (This was a v0.4 bug: the plan said floor 0.15, the code allowed 0.)

Fixes:
- Chord-led melodies draw their progression per seed from a bank of 8 (minor/major); the style's own progression is weighted 3×.
- Stabs are voiced so the top note follows the generated melody.
- RANGE moves whole chords diatonically.
- Learned RANGE = span/24, floored at 0.4. The plugin never sets RANGE < 0.4 from a style, which also repairs styles saved by v0.4.0.

Results: UKG stabs similarity 0.28 → 0.12; root-heavy learned style 2 → 6 pitches.

New regression tests:
- a diversity check across every genre/style/mode
- the root-heavy learned style
- plugin: 5 × GENERATE gives 5 different note sets (UKG stabs and a learned style)

Tests: 61 engine, 60 smoke checks. **CI run 46246374309: all green.** Golden hashes unchanged.
- Known, by design: hypnotic Techno melody and Melodic Techno Arp play every 16th, so consecutive patterns share their rhythm (similarity ~0.25); only pitch changes.

## Open decisions for the planner
1. **Spec §8+ is still missing.** The sampler was built from the user's description. If the real §8 has more (e.g. ADSR, filter, multi-samples), send it.
2. Code signing / notarisation for macOS (and optionally Windows) before sharing builds with anyone.
3. JUCE licence tier if the plugin will be sold. JUCE 8 is free under its personal/starter terms below a revenue threshold. Check the current terms.
4. More Style DNAs? Candidates: Afro House, Melodic House (Anyma-type long arps), Bass House/Speed Garage, Organic House. Each needs about 1 hour plus a statistical test.
5. Sampler extras: loop points for sustained samples, an amp ADSR, a filter, velocity layers?

## Proposed next steps
1. Vaibhav: download the v0.4.1 Windows artifact (run 46246374309) and load it in FL Studio and Ableton. Report anything odd (sound, UI, drag-and-drop).
2. Fix whatever CI or a real DAW finds (MSVC/Apple Clang only, which can't be tested on Linux).
3. Vaibhav: try UKG / 2-Step (EDM) in Melody mode with a chord-stab one-shot, and drop a reference .mid of a track he likes on LEARN A STYLE.
4. Presets (genre starter presets plus user presets), then a visual polish pass.
