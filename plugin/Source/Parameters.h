#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "fenix/Genre.h"
#include "fenix/StyleDNA.h"
#include "fenix/Theory.h"

namespace params {

#define FENIX_ID(name) inline const juce::String name{#name};
FENIX_ID(genre)
FENIX_ID(subgenre)
FENIX_ID(mode)
FENIX_ID(style)
FENIX_ID(key)
FENIX_ID(scale)
FENIX_ID(length)
FENIX_ID(density)
FENIX_ID(swing)
FENIX_ID(groove)
FENIX_ID(variation)
FENIX_ID(complexity)
FENIX_ID(range)
FENIX_ID(octave)
FENIX_ID(humanise)
FENIX_ID(gate)
FENIX_ID(velocity)
FENIX_ID(glide)
FENIX_ID(chromatic)
FENIX_ID(fill)
FENIX_ID(syncBpm)
FENIX_ID(bpm)
FENIX_ID(seed)
FENIX_ID(synthLevel)
FENIX_ID(synthCutoff)
FENIX_ID(styleDna)
FENIX_ID(soundSource)
FENIX_ID(tune)
FENIX_ID(fine)
FENIX_ID(release)
FENIX_ID(sampleRoot)
#undef FENIX_ID

inline const int kLengths[] = {1, 2, 4, 8, 16, 32};
inline constexpr int kStyleLearned = 4;     // index of "Learned style" in styleDna
inline constexpr int kRootLowestMidi = 12;  // sampleRoot index i > 0 -> MIDI note i + 11 (C0)

inline juce::StringArray styleDnaNames() {
    juce::StringArray s{"Genre default"};
    for (int i = 0; i < static_cast<int>(fenix::BuiltinStyle::Count); ++i) s.add(fenix::builtinStyle(static_cast<fenix::BuiltinStyle>(i))->name);
    s.add("Learned style");
    return s;
}

inline juce::StringArray rootNames() {
    juce::StringArray s{"Auto"};
    static const char* n[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    for (int m = kRootLowestMidi; m < 120; ++m) s.add(juce::String(n[m % 12]) + juce::String(m / 12 - 1));
    return s;
}

inline juce::StringArray genreNames() {
    juce::StringArray s;
    for (int i = 0; i < static_cast<int>(fenix::Genre::Count); ++i) s.add(fenix::genreProfile(static_cast<fenix::Genre>(i)).name);
    return s;
}

inline juce::StringArray subgenreNames() {
    juce::StringArray s{"Auto"};
    for (int i = 1; i < static_cast<int>(fenix::Subgenre::Count); ++i)
        s.add(fenix::subgenreProfile(static_cast<fenix::Subgenre>(i)).name);
    return s;
}

inline juce::StringArray styleNames() {  // host-facing names combine both modes
    juce::StringArray s{"Auto"};
    for (int i = 0; i < static_cast<int>(fenix::MelodyStyle::Count); ++i)
        s.add(juce::String(i < static_cast<int>(fenix::BassStyle::Count) ? fenix::bassStyleName(static_cast<fenix::BassStyle>(i)) : "-") + " / " +
              fenix::melodyStyleName(static_cast<fenix::MelodyStyle>(i)));
    return s;
}

inline juce::StringArray keyNames() {
    return {"C", "C# / Db", "D", "D# / Eb", "E", "F", "F# / Gb", "G", "G# / Ab", "A", "A# / Bb", "B"};
}

inline juce::StringArray scaleNames() {
    juce::StringArray s;
    for (int i = 0; i < fenix::kNumScaleTypes; ++i) s.add(fenix::scaleName(static_cast<fenix::ScaleType>(i)));
    return s;
}

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout() {
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto choice = [&](const String& id, const String& name, StringArray items, int def) {
        l.add(std::make_unique<AudioParameterChoice>(ParameterID{id, 1}, name, items, def));
    };
    auto knob = [&](const String& id, const String& name, float def) {
        l.add(std::make_unique<AudioParameterFloat>(ParameterID{id, 1}, name, NormalisableRange<float>(0.0f, 1.0f, 0.01f), def));
    };
    choice(genre, "Genre", genreNames(), 1);  // Tech House
    choice(subgenre, "Subgenre", subgenreNames(), 0);
    choice(mode, "Mode", {"Bassline", "Melody"}, 0);
    choice(style, "Style", styleNames(), 0);
    choice(key, "Key", keyNames(), 9);  // A
    choice(scale, "Scale", scaleNames(), 1);  // Natural Minor
    choice(length, "Length", {"1 bar", "2 bars", "4 bars", "8 bars", "16 bars", "32 bars"}, 2);
    knob(density, "Density", 0.5f);
    knob(swing, "Swing", 0.15f);
    knob(groove, "Groove", 0.5f);
    knob(variation, "Variation", 0.5f);
    knob(complexity, "Complexity", 0.5f);
    knob(range, "Range", 1.0f);  // pitch spread: 0 = one-note flat line
    l.add(std::make_unique<AudioParameterInt>(ParameterID{octave, 1}, "Octave", -2, 2, 0));
    knob(humanise, "Humanise", 0.1f);
    knob(gate, "Gate", 0.8f);
    knob(velocity, "Velocity", 0.75f);
    knob(glide, "Glide", 0.5f);
    l.add(std::make_unique<AudioParameterBool>(ParameterID{chromatic, 1}, "Chromatic Notes", false));
    choice(fill, "Fill", {"Auto", "None", "Run", "Octave Bounce", "Stutter", "Drop-out", "Approach", "Pickup"}, 0);
    l.add(std::make_unique<AudioParameterBool>(ParameterID{syncBpm, 1}, "Sync BPM to Host", true));
    l.add(std::make_unique<AudioParameterFloat>(ParameterID{bpm, 1}, "BPM", NormalisableRange<float>(60.0f, 200.0f, 0.1f), 126.0f));
    l.add(std::make_unique<AudioParameterInt>(ParameterID{seed, 1}, "Seed", 1, 999999, 1));
    knob(synthLevel, "Preview Level", 0.7f);
    knob(synthCutoff, "Preview Tone", 0.45f);
    // v0.4
    choice(styleDna, "Style DNA", styleDnaNames(), 0);
    choice(soundSource, "Sound Source", {"Synth", "Sample"}, 0);
    l.add(std::make_unique<AudioParameterInt>(ParameterID{tune, 1}, "Sample Tune", -24, 24, 0));
    l.add(std::make_unique<AudioParameterFloat>(ParameterID{fine, 1}, "Sample Fine", NormalisableRange<float>(-100.0f, 100.0f, 1.0f), 0.0f));
    l.add(std::make_unique<AudioParameterFloat>(ParameterID{release, 1}, "Sample Release",
                                                NormalisableRange<float>(5.0f, 2000.0f, 1.0f, 0.35f), 120.0f));
    choice(sampleRoot, "Sample Root", rootNames(), 0);
    return l;
}

}  // namespace params
