#include "fenix/Theory.h"

#include <cstdlib>
#include <stdexcept>

namespace fenix {

const std::vector<int>& scaleIntervals(ScaleType type) {
    static const std::vector<int> table[kNumScaleTypes] = {
        {0, 2, 4, 5, 7, 9, 11},  // Major
        {0, 2, 3, 5, 7, 8, 10},  // Natural Minor
        {0, 2, 3, 5, 7, 8, 11},  // Harmonic Minor
        {0, 2, 3, 5, 7, 9, 11},  // Melodic Minor (ascending)
        {0, 2, 3, 5, 7, 9, 10},  // Dorian
        {0, 1, 3, 5, 7, 8, 10},  // Phrygian
        {0, 1, 4, 5, 7, 8, 10},  // Phrygian Dominant
        {0, 2, 4, 5, 7, 9, 10},  // Mixolydian
        {0, 2, 4, 6, 7, 9, 11},  // Lydian
        {0, 2, 4, 7, 9},         // Major Pentatonic
        {0, 3, 5, 7, 10},        // Minor Pentatonic
        {0, 3, 5, 6, 7, 10},     // Blues
    };
    int i = static_cast<int>(type);
    if (i < 0 || i >= kNumScaleTypes) throw std::out_of_range("bad ScaleType");
    return table[i];
}

const char* scaleName(ScaleType type) {
    static const char* names[kNumScaleTypes] = {
        "Major",  "Natural Minor", "Harmonic Minor",  "Melodic Minor",   "Dorian",          "Phrygian",
        "Phrygian Dominant", "Mixolydian", "Lydian", "Major Pentatonic", "Minor Pentatonic", "Blues"};
    return names[static_cast<int>(type)];
}

bool prefersFlats(int root, ScaleType type) {
    // Find the relative major of the mode, then use the circle-of-fifths convention.
    int offset = 0;
    switch (type) {
        case ScaleType::Major:
        case ScaleType::MajorPentatonic: offset = 0; break;
        case ScaleType::NaturalMinor:
        case ScaleType::HarmonicMinor:
        case ScaleType::MelodicMinor:
        case ScaleType::MinorPentatonic:
        case ScaleType::Blues: offset = 3; break;
        case ScaleType::Dorian: offset = -2; break;
        case ScaleType::Phrygian:
        case ScaleType::PhrygianDominant: offset = -4; break;
        case ScaleType::Mixolydian: offset = 5; break;
        case ScaleType::Lydian: offset = 7; break;
        default: break;
    }
    int relMajor = floorMod(root + offset, 12);
    // F, Bb, Eb, Ab, Db majors are flat keys. Gb/F# (6) is shown with sharps.
    return relMajor == 5 || relMajor == 10 || relMajor == 3 || relMajor == 8 || relMajor == 1;
}

std::string pitchClassName(int pc, bool flats) {
    static const char* sharps[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    static const char* flatsN[12] = {"C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"};
    pc = floorMod(pc, 12);
    return flats ? flatsN[pc] : sharps[pc];
}

std::string midiNoteName(int midiPitch, bool flats) {
    return pitchClassName(midiPitch, flats) + std::to_string(floorDiv(midiPitch, 12) - 1);
}

Scale::Scale(int rootPitchClass, ScaleType type)
    : root_(floorMod(rootPitchClass, 12)), type_(type), intervals_(&scaleIntervals(type)) {}

bool Scale::contains(int midiPitch) const {
    int rel = floorMod(midiPitch - root_, 12);
    for (int iv : *intervals_)
        if (iv == rel) return true;
    return false;
}

int Scale::degreeToPitch(int degree, int rootMidi) const {
    const int n = size();
    const int oct = floorDiv(degree, n);
    const int idx = degree - oct * n;
    return rootMidi + oct * 12 + (*intervals_)[idx];
}

int Scale::pitchToDegree(int midiPitch, int rootMidi) const {
    const int n = size();
    const int rel = midiPitch - rootMidi;
    const int oct = floorDiv(rel, 12);
    const int pc = rel - oct * 12;
    int idx = 0;
    for (int i = 0; i < n; ++i)
        if ((*intervals_)[i] <= pc) idx = i;
    return oct * n + idx;
}

int Scale::snap(int midiPitch) const {
    for (int d = 0; d <= 6; ++d) {
        if (contains(midiPitch - d)) return midiPitch - d;
        if (contains(midiPitch + d)) return midiPitch + d;
    }
    return midiPitch;
}

int Scale::degreeOfInterval(int semitones) const {
    for (int i = 0; i < size(); ++i)
        if ((*intervals_)[i] == semitones) return i;
    return -1;
}

std::vector<int> Scale::triadOffsets() const {
    if (size() == 7) return {0, 2, 4};
    std::vector<int> out;
    for (int i = 0; i < size(); ++i) {
        int iv = (*intervals_)[i];
        if (iv == 0 || iv == 3 || iv == 4 || iv == 7) out.push_back(i);
    }
    return out;
}

bool Scale::isMinorFlavoured() const { return degreeOfInterval(3) >= 0; }

}  // namespace fenix
