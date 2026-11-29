// FEN!X GROOVE - note editing operations used by the piano roll
// (copy / paste / duplicate / export-selection). Pure C++, unit-tested.
#pragma once

#include <vector>

#include "fenix/Pattern.h"

namespace fenix {

// A copied group of notes, positioned relative to the clip start (first note's 16th step).
struct Clip {
    std::vector<Note> notes;
    int length = 0;  // ticks from clip start to the end of the last note, rounded up to a 16th
    bool empty() const { return notes.empty(); }
};

Clip copyNotes(const Pattern& p, const std::vector<int>& indices);

// Paste `clip` with its start at `atTick` (snapped to the 16th grid). Existing notes the
// pasted ones overlap are replaced (the line stays monophonic); notes past the end are
// dropped. Pasted notes are locked, like any user edit. Returns the pasted notes' new indices.
std::vector<int> pasteClip(Pattern& p, const Clip& clip, int atTick);

// Where Ctrl+D puts the copy: right after the selection, on the next beat (or bar if >= 1 bar).
int duplicateOffset(const Clip& clip);

// The selected notes as a standalone pattern for MIDI export / drag-and-drop,
// shifted to start at the bar the first note is in, so it lands bar-aligned in the DAW.
Pattern extractNotes(const Pattern& p, const std::vector<int>& indices);

// Sort, recompute grid steps, trim overlaps, drop notes past the end.
void normalisePattern(Pattern& p);

}  // namespace fenix
