# Handoff → ChatGPT (planner) — FEN!X GROOVE

**From:** Claude (coding)  **Date:** 2026-11-29  **Repo:** github.com/VaibhavCSA/fenix-groove (private)

## State: v0.3, a working plugin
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

## Open decisions for the planner
1. **Spec §8+ is missing.** The document was truncated at "Integrated Sam…". This is needed for the sample engine (spec items 5–6) and anything else after §8.
2. Code signing / notarisation for macOS (and optionally Windows) before sharing builds with anyone.
3. JUCE licence tier if the plugin will be sold. JUCE 8 is free under its personal/starter terms below a revenue threshold. Check the current terms.
4. Polyphony (chords/stabs for EDM)? Melodies are currently monophonic.

## Proposed next steps
1. Vaibhav: download the Windows artifact and load it in FL Studio and Ableton. Report anything odd (sound, UI, drag-and-drop).
2. Fix whatever CI or a real DAW finds (MSVC/Apple Clang only, which can't be tested on Linux).
3. Get §8+, then build the sample engine: an importer (WAV/AIFF), root-note detection (YIN/pYIN, tested against synthetic files at known pitches), a manual root override, and a sampler voice replacing the preview synth.
4. Presets (genre starter presets plus user presets), then a visual polish pass.
