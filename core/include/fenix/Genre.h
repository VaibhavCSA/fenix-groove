// FEN!X GROOVE - Genre Intelligence Engine.
// Genres are data, not code paths: each genre/subgenre is a profile of musical
// tendencies that the generator reads. Adding a genre = adding a table row.
#pragma once

#include <array>

namespace fenix {

enum class Genre { Techno, TechHouse, EDM, Count };

enum class Subgenre {
    None,
    PeakTimeTechno, MelodicTechno, AcidTechno, HypnoticTechno, MinimalTechno,
    MinimalDeepTech, LatinTechHouse, UndergroundTechHouse, FunkyTechHouse,
    ProgressiveHouse, BigRoom, FutureRave, ElectroHouse, FestivalEDM,
    UKG2Step,  // appended (keeps saved subgenre indices); a full Style DNA, see StyleDNA.h
    Count
};

enum class Mode { Bassline, Melody };

enum class BassStyle { Rolling, Offbeat, Syncopated, Driving, Funky, Acid, Progressive, Sub, Count };
enum class MelodyStyle { Hook, Arpeggio, Lead, Pluck, Hypnotic, Motif, CallResponse, Progressive, Stabs, Count };

struct GenreProfile {
    const char* name;
    double bpmMin, bpmMax;   // recommendation only, never restricts user BPM
    double defaultSwing;     // 0..1
    double rootEmphasis;     // probability strong steps return to the root
    double stepwiseBias;     // probability of scale-step motion vs leaps
    double octaveJump;       // probability of octave displacement
    double glideProb;        // base slide probability
    double accentAmount;     // 0..1 accent strength
    bool kickAware;          // bass avoids the kick on beats 1-2-3-4
    bool chordAware;         // follow a chord progression bar-by-bar
    BassStyle defaultBass;
    MelodyStyle defaultMelody;
};

struct SubgenreProfile {
    const char* name;
    Genre parent;
    double densityBias, swingBias, glideBias, complexityBias;
    BassStyle bass;
    MelodyStyle melody;
};

const GenreProfile& genreProfile(Genre g);
const SubgenreProfile& subgenreProfile(Subgenre s);
const char* bassStyleName(BassStyle s);
const char* melodyStyleName(MelodyStyle s);

// Onset-probability template per 16th step (before density/groove shaping).
const std::array<double, 16>& bassTemplate(BassStyle s);
const std::array<double, 16>& melodyTemplate(MelodyStyle s);

}  // namespace fenix
