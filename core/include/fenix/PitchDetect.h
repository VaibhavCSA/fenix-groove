#pragma once
// Root-key detection for one-shot samples (the SOUND panel).
//
//  * single notes: YIN (de Cheveigne & Kawahara 2002) on frames after the attack,
//    median across frames -> MIDI note + cents + a confidence 0..1
//  * chords: a 12-bin chroma (Goertzel at every semitone C2..B6) matched against
//    maj / min / maj7 / m7 / 7 templates. A note's own harmonics also light up
//    the 5th and 3rd, so a chord is only reported when the chroma is NOT explained
//    by a single harmonic tone at the YIN pitch.
#include <string>

namespace fenix {

struct PitchResult {
    bool ok = false;           // something pitched was found
    int note = 60;             // MIDI note of the root (the sampler's root key)
    double cents = 0.0;        // tuning offset of the sample from `note`, -50..50
    double hz = 0.0;
    double confidence = 0.0;   // 0..1; < 0.4 means "probably unpitched - set the root by hand"
    bool isChord = false;
    std::string chordName;     // e.g. "Am7" when isChord
};

PitchResult detectPitch(const float* mono, int numSamples, double sampleRate);

std::string noteName(int midiNote);  // "A3" (C4 = 60)

}  // namespace fenix
