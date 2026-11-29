// FEN!X GROOVE - Music Theory Engine
// Pure C++17, no JUCE dependency, so it can be unit-tested in isolation
// and linked unchanged into the plugin later.
#pragma once

#include <string>
#include <vector>

namespace fenix {

// Integer floor division/modulo that behave correctly for negative values
// (C++ '/' truncates toward zero, which breaks scale-degree maths below the root).
inline int floorDiv(int a, int b) {
    int q = a / b;
    int r = a % b;
    if (r != 0 && ((r < 0) != (b < 0))) --q;
    return q;
}
inline int floorMod(int a, int b) { return a - floorDiv(a, b) * b; }

enum class ScaleType {
    Major,
    NaturalMinor,
    HarmonicMinor,
    MelodicMinor,
    Dorian,
    Phrygian,
    PhrygianDominant,
    Mixolydian,
    Lydian,
    MajorPentatonic,
    MinorPentatonic,
    Blues,
    Count
};
constexpr int kNumScaleTypes = static_cast<int>(ScaleType::Count);

const std::vector<int>& scaleIntervals(ScaleType type);
const char* scaleName(ScaleType type);

// Enharmonic display: true when the key/scale is conventionally written with flats
// (e.g. F minor -> Ab, Bb, Db, Eb; A# minor is shown as Bb minor).
bool prefersFlats(int rootPitchClass, ScaleType type);
std::string pitchClassName(int pitchClass, bool flats);
std::string midiNoteName(int midiPitch, bool flats);  // C4 = 60 convention

class Scale {
public:
    Scale(int rootPitchClass, ScaleType type);

    int root() const { return root_; }
    ScaleType type() const { return type_; }
    int size() const { return static_cast<int>(intervals_->size()); }
    const std::vector<int>& intervals() const { return *intervals_; }

    bool contains(int midiPitch) const;

    // Scale degree -> MIDI pitch. Degree 0 = rootMidi, degree size() = octave above,
    // negative degrees go below the root.
    int degreeToPitch(int degree, int rootMidi) const;

    // MIDI pitch -> nearest scale degree at or below the pitch.
    int pitchToDegree(int midiPitch, int rootMidi) const;

    // Nearest in-scale pitch (ties resolve downward).
    int snap(int midiPitch) const;

    // Index of the degree that sits `semitones` above the root, or -1.
    int degreeOfInterval(int semitones) const;

    // Degree offsets that form a triad on any degree. {0,2,4} for 7-note scales,
    // otherwise the tonic chord-tone indices (root/third/fifth) of the scale.
    std::vector<int> triadOffsets() const;

    bool isMinorFlavoured() const;  // contains a minor third

private:
    int root_;
    ScaleType type_;
    const std::vector<int>* intervals_;
};

}  // namespace fenix
