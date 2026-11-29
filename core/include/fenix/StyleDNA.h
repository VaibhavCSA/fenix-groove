// FEN!X GROOVE - Style DNA: a complete, measurable description of a musical style.
//
// A genre profile only nudges the generator; a Style DNA REPLACES the numbers it
// works from: which 16th steps get notes (per mode), where the kick lands, where
// the bass anchors the root, interval habits, chord progression, and the knob
// settings the style sounds right at. Built-in styles are hand-tuned; learned
// styles are measured from a reference MIDI file (learnStyle), which keeps the
// reference notes so the generator can refuse to copy it.
#pragma once

#include <array>
#include <memory>
#include <string>
#include <vector>

#include "fenix/Genre.h"
#include "fenix/Pattern.h"

namespace fenix {

struct StyleDNA {
    std::string name = "Style";

    // Knob settings this style is meant to be played at. The plugin sets the knobs to
    // these when the style is chosen; the user can still turn them afterwards.
    double bpm = 124.0, swing = 0.15, gate = 0.8, density = 0.5, range = 1.0, glide = 0.5, groove = 0.5;

    // Musical tendencies (same meaning as GenreProfile).
    double rootEmphasis = 0.6, stepwiseBias = 0.55, octaveJump = 0.2, glideProb = 0.15, accentAmount = 0.8;
    bool chordAware = false;
    std::array<int, 4> minorProgression{0, 0, 0, 0};  // chord roots in scale degrees, bar by bar
    std::array<int, 4> majorProgression{0, 0, 0, 0};

    BassStyle bassStyle = BassStyle::Syncopated;    // contour behaviour when STYLE is Auto
    MelodyStyle melodyStyle = MelodyStyle::Hook;
    std::array<double, 16> bassTemplate{};          // onset probability per 16th step
    std::array<double, 16> melodyTemplate{};

    std::array<bool, 16> kick{};    // where the kick drum lands (drum guide + bass avoidance)
    std::array<bool, 16> snare{};   // drum guide only
    std::array<bool, 16> anchor{};  // strong steps where the bass returns to the root
    double kickAvoid = 0.25;        // bass onset probability multiplier on kick steps (1 = none)
    int chordSize = 4;              // voices per stab (Chord Stabs style)

    // Learned styles only: the reference notes (bar-aligned, ticks at kPPQ), used to
    // keep generated patterns from reproducing the reference.
    bool learned = false;
    std::vector<Note> reference;
    int referenceBars = 0;
};

using StylePtr = std::shared_ptr<const StyleDNA>;

enum class BuiltinStyle { UKG2Step, RollingTechHouse, MelodicTechnoArp, Count };
StylePtr builtinStyle(BuiltinStyle s);

// Subgenres that ARE a style (UKG / 2-Step) map to their built-in DNA; others to nullptr.
StylePtr styleForSubgenre(Subgenre s);

// The kick map used for the drum guide when no DNA is active (four-on-the-floor).
std::array<bool, 16> defaultKick();

// Measure a reference. `notes` in the file's own ticks at `ppq` (e.g. MidiImport).
StyleDNA learnStyle(const std::vector<Note>& notes, int ppq, const std::string& name);

// 0..1: how close the closest bar of `p` is to the closest bar of the reference,
// comparing (step, pitch class relative to each one's lowest-note tonic).
double referenceSimilarity(const Pattern& p, const StyleDNA& s);
constexpr double kMaxReferenceSimilarity = 0.8;

// Plain-text round trip ("key=value" lines) for saving learned styles.
std::string serialiseStyle(const StyleDNA& s);
bool parseStyle(const std::string& text, StyleDNA& out);

}  // namespace fenix
