# Installing FEN!X GROOVE (v0.3 preview)

## Windows (FL Studio, Ableton Live, any VST3 host)
1. Copy the **`FENIX GROOVE.vst3`** folder into `C:\Program Files\Common Files\VST3\`.
2. **FL Studio:** Options → Manage plugins → *Find more plugins*. Then add **FENIX GROOVE** from the Generators list (it's an instrument).
   **Ableton:** Preferences → Plug-ins → enable *VST3 system folders*, then *Rescan*. It appears under Plug-ins → FENIX.
3. Or run **`FENIX GROOVE.exe`** on its own (the standalone app). Choose your audio output under *Options → Audio/MIDI Settings*.

## macOS
- `FENIX GROOVE.vst3` → `~/Library/Audio/Plug-Ins/VST3/`
- `FENIX GROOVE.component` (AU, Logic) → `~/Library/Audio/Plug-Ins/Components/`
- These preview builds are not code-signed yet. If macOS blocks them, run
  `xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/"FENIX GROOVE.vst3"` (and the same for the `.component`).

## Using it
- Press **PLAY** (or Space) to hear the pattern on the built-in preview synth. When your DAW's transport runs, the plugin follows it instead.
- **GENERATE** creates a new idea. **VARIATION** keeps the motif. **RHYTHM ONLY** and **PITCH ONLY** change just one side. Changing **Key/Scale** remaps the notes without touching the rhythm.
- **DRAG MIDI INTO DAW:** drag that tile onto an FL Studio channel / playlist, or an Ableton MIDI track.
- The plugin also sends its notes as MIDI out. In FL Studio you can route this to another synth: in the plugin's wrapper settings, set its MIDI output port, then set the same port as the target synth's input.
- Piano roll: double-click adds a note, drag moves it, the right edge resizes it, right-click deletes it. Click a bar number to lock that bar. Notes you edit are locked automatically, so regenerating never overwrites them.
