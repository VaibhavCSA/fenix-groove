// FEN!X GROOVE - MIDI Generation + Pattern Variation engines.
#pragma once

#include <cstdint>
#include <optional>
#include <set>

#include "fenix/Genre.h"
#include "fenix/Pattern.h"
#include "fenix/StyleDNA.h"
#include "fenix/Theory.h"

namespace fenix {

// How a phrase ends. Real producers vary this constantly; a fixed run every time
// is what makes generated loops sound robotic.
enum class FillType {
    Auto,          // genre-weighted choice from the variation seed (press VARIATION for another)
    None,          // keep the motif, no fill
    Run,           // scale run up/down that resolves into the downbeat
    OctaveBounce,  // root/octave 16ths (techno, big room)
    Stutter,       // repeat the last note as 16ths, accent on the last hit
    DropOut,       // silence before the downbeat so the "1" hits harder (tech house)
    Approach,      // one or two notes leading into the root from above/below
    Pickup,        // 5th-below then leading note into the root
    Count
};
const char* fillName(FillType f);

struct GenerationParams {
    Genre genre = Genre::TechHouse;
    Subgenre subgenre = Subgenre::None;
    Mode mode = Mode::Bassline;
    std::optional<BassStyle> bassStyle;      // empty = genre/subgenre default
    std::optional<MelodyStyle> melodyStyle;  // empty = genre/subgenre default

    int key = 9;  // pitch class, 0 = C ... 9 = A
    ScaleType scale = ScaleType::NaturalMinor;
    int bars = 4;  // 1..64 (4/8/16 mandatory per spec)

    double density = 0.5;     // note frequency
    double swing = -1.0;      // 0..1, negative = genre default
    double groove = 0.5;      // <0.5 straighter, >0.5 more syncopated
    double variation = 0.5;   // phrase development amount (0 = strict loop)
    double complexity = 0.5;  // interval range / motif length
    double range = 1.0;       // pitch spread: 0 = one note (flat line), low = no octave jumps, 1 = full range
    int octave = 0;           // -2..+2
    double humanise = 0.1;    // timing + velocity drift
    double gate = 0.8;        // note length as fraction of gap
    double velocity = 0.75;   // base dynamics
    double glide = 0.5;       // 0.5 = genre default slide amount
    double bpm = 124.0;       // stored in the pattern / MIDI file
    bool allowChromatic = false;  // chromatic approach notes
    FillType fill = FillType::Auto;  // phrase-ending fill (8+ bars also get a lighter mid-phrase fill)
    StylePtr style;  // Style DNA; empty = genre/subgenre profile (UKG / 2-Step brings its own)
    uint64_t seed = 1;
};

struct LockSet {
    std::set<int> bars;  // zero-based bar indices whose notes must not change
};

// MIDI note of the root for the given mode/key/octave (bass ~F#1-F2, melody ~F#3-F4).
int baseRootMidi(Mode mode, int key, int octave);

Pattern generate(const GenerationParams& params);
Pattern generateWithSeeds(const GenerationParams& params, const Seeds& seeds);

// Each of these replaces exactly one random stream of `current` and keeps the others.
Pattern regenerateRhythm(const GenerationParams& params, const Pattern& current, uint64_t newSeed,
                         const LockSet& locks = {});
Pattern regeneratePitch(const GenerationParams& params, const Pattern& current, uint64_t newSeed,
                        const LockSet& locks = {});
Pattern generateVariation(const GenerationParams& params, const Pattern& current, uint64_t newSeed,
                          const LockSet& locks = {});

// Keep locked notes (Note::locked) and every note in locked bars from `previous`.
Pattern applyLocks(Pattern fresh, const Pattern& previous, const LockSet& locks);

// Remap an existing pattern to another key/scale WITHOUT touching its rhythm.
Pattern changeKey(const Pattern& p, const Scale& from, int fromRootMidi, const Scale& to, int toRootMidi);

// Diatonic transpose (stays in scale). degrees = scale.size() is one octave.
Pattern transposeDegrees(const Pattern& p, const Scale& scale, int rootMidi, int degrees);

}  // namespace fenix
