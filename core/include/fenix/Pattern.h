// FEN!X GROOVE - pattern data model shared by every engine.
#pragma once

#include <cstdint>
#include <vector>

namespace fenix {

constexpr int kPPQ = 96;            // ticks per quarter note
constexpr int kStepsPerBar = 16;    // 16th-note grid, 4/4
constexpr int kTicksPerStep = kPPQ / 4;
constexpr int kTicksPerBar = kTicksPerStep * kStepsPerBar;

struct Note {
    int pitch = 60;     // MIDI note number
    int start = 0;      // ticks from pattern start (after swing/humanise)
    int length = kTicksPerStep;
    int velocity = 100; // 1..127
    bool glide = false; // slide into the next note (legato)
    bool locked = false;
    int step = -1;      // absolute 16th-grid index this note came from (-1 = unknown/imported)
};

// Four independent random streams. Keeping them separate is what makes
// "Regenerate Rhythm Only", "Regenerate Pitch Only" and "Generate Variation" honest:
// each action replaces exactly one stream and nothing else moves.
struct Seeds {
    uint64_t rhythm = 0;
    uint64_t pitch = 0;
    uint64_t variation = 0;
    uint64_t humanise = 0;

    static Seeds fromMaster(uint64_t master);
    bool operator==(const Seeds& o) const {
        return rhythm == o.rhythm && pitch == o.pitch && variation == o.variation && humanise == o.humanise;
    }
};

struct Pattern {
    int bars = 4;
    double bpm = 124.0;
    Seeds seeds;
    int endFill = 0;  // FillType used at the end of the pattern (for display)
    int midFill = 0;  // FillType used half-way (8+ bars)
    std::vector<Note> notes;  // sorted by start, monophonic (no overlaps)

    int lengthTicks() const { return bars * kTicksPerBar; }
};

inline int noteBar(const Note& n) {
    if (n.step >= 0) return n.step / kStepsPerBar;
    return (n.start + kTicksPerStep / 2) / kTicksPerBar;
}

}  // namespace fenix
