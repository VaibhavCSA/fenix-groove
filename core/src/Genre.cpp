#include "fenix/Genre.h"

namespace fenix {

const GenreProfile& genreProfile(Genre g) {
    //                     name         bpm      swing root  step  oct   glide acc  kick  chord  bass                 melody
    static const GenreProfile table[] = {
        {"Techno",     130, 150, 0.00, 0.65, 0.70, 0.30, 0.15, 1.0, false, false, BassStyle::Rolling,    MelodyStyle::Hypnotic},
        {"Tech House", 122, 130, 0.18, 0.50, 0.60, 0.20, 0.20, 0.8, true,  false, BassStyle::Syncopated, MelodyStyle::Pluck},
        {"EDM",        125, 150, 0.00, 0.40, 0.55, 0.20, 0.10, 0.7, true,  true,  BassStyle::Offbeat,    MelodyStyle::Hook},
    };
    return table[static_cast<int>(g)];
}

const SubgenreProfile& subgenreProfile(Subgenre s) {
    static const SubgenreProfile table[] = {
        {"None",                   Genre::Techno,     0.00, 0.00, 0.00,  0.00, BassStyle::Rolling,     MelodyStyle::Hook},
        {"Peak Time Techno",       Genre::Techno,     0.10, 0.00, 0.00, -0.05, BassStyle::Driving,     MelodyStyle::Hypnotic},
        {"Melodic Techno",         Genre::Techno,     0.00, 0.00, 0.05,  0.10, BassStyle::Rolling,     MelodyStyle::Arpeggio},
        {"Acid Techno",            Genre::Techno,     0.05, 0.00, 0.35,  0.10, BassStyle::Acid,        MelodyStyle::Motif},
        {"Hypnotic Techno",        Genre::Techno,     0.00, 0.00, 0.00, -0.15, BassStyle::Rolling,     MelodyStyle::Hypnotic},
        {"Minimal Techno",         Genre::Techno,    -0.20, 0.00, 0.00, -0.20, BassStyle::Offbeat,     MelodyStyle::Motif},
        {"Minimal Deep Tech",      Genre::TechHouse, -0.10, 0.05, 0.00, -0.05, BassStyle::Syncopated,  MelodyStyle::Pluck},
        {"Latin Tech House",       Genre::TechHouse,  0.05, 0.08, 0.00,  0.05, BassStyle::Funky,       MelodyStyle::CallResponse},
        {"Underground Tech House", Genre::TechHouse,  0.00, 0.00, 0.05,  0.00, BassStyle::Syncopated,  MelodyStyle::Hypnotic},
        {"Funky Tech House",       Genre::TechHouse,  0.05, 0.10, 0.10,  0.10, BassStyle::Funky,       MelodyStyle::Hook},
        {"Progressive House",      Genre::EDM,        0.00, 0.00, 0.00,  0.00, BassStyle::Progressive, MelodyStyle::Progressive},
        {"Big Room",               Genre::EDM,       -0.10, 0.00, 0.00, -0.15, BassStyle::Offbeat,     MelodyStyle::Hook},
        {"Future Rave",            Genre::EDM,        0.05, 0.00, 0.05,  0.05, BassStyle::Rolling,     MelodyStyle::Arpeggio},
        {"Electro House",          Genre::EDM,        0.05, 0.00, 0.15,  0.05, BassStyle::Funky,       MelodyStyle::Lead},
        {"Festival EDM",           Genre::EDM,        0.00, 0.00, 0.00,  0.00, BassStyle::Offbeat,     MelodyStyle::Hook},
        {"UKG / 2-Step",           Genre::EDM,        0.00, 0.00, 0.00,  0.00, BassStyle::Syncopated,  MelodyStyle::Stabs},
    };
    return table[static_cast<int>(s)];
}

const char* bassStyleName(BassStyle s) {
    static const char* n[] = {"Rolling", "Offbeat", "Syncopated", "Driving", "Funky", "Acid", "Progressive", "Sub"};
    return n[static_cast<int>(s)];
}

const char* melodyStyleName(MelodyStyle s) {
    static const char* n[] = {"Hook", "Arpeggio", "Lead", "Pluck", "Hypnotic", "Motif", "Call & Response", "Progressive", "Chord Stabs"};
    return n[static_cast<int>(s)];
}

// Steps 0,4,8,12 are where a 4/4 kick lands.
const std::array<double, 16>& bassTemplate(BassStyle s) {
    static const std::array<double, 16> t[] = {
        // Rolling: 16ths between kicks (the classic techno "da-da-da")
        {.10, .90, .90, .90, .10, .90, .90, .90, .10, .90, .90, .90, .10, .90, .90, .90},
        // Offbeat: on the "and" of every beat
        {.05, .05, 1.0, .10, .05, .05, 1.0, .10, .05, .05, 1.0, .10, .05, .05, 1.0, .10},
        // Syncopated: tech-house bounce
        {.05, .20, .60, .70, .05, .30, .80, .50, .05, .30, .70, .60, .05, .40, .80, .50},
        // Driving: relentless offbeat 8ths with 16th pushes
        {.40, .70, .95, .70, .40, .70, .95, .70, .40, .70, .95, .70, .40, .70, .95, .70},
        // Funky: ghosted, mixed short/long
        {.50, .10, .60, .50, .10, .60, .30, .70, .40, .20, .60, .50, .10, .70, .40, .60},
        // Acid: busy 16ths, accents + slides added later
        {.80, .60, .70, .60, .70, .60, .80, .50, .80, .60, .70, .60, .70, .50, .80, .60},
        // Progressive: offbeat 8ths + 16th pickups
        {.05, .05, 1.0, .40, .05, .05, 1.0, .40, .05, .05, 1.0, .40, .05, .05, 1.0, .40},
        // Sub: long notes, sparse
        {.90, .02, .05, .02, .05, .02, .10, .02, .60, .02, .20, .02, .05, .02, .10, .02},
    };
    return t[static_cast<int>(s)];
}

const std::array<double, 16>& melodyTemplate(MelodyStyle s) {
    static const std::array<double, 16> t[] = {
        // Hook
        {.90, .10, .40, .60, .20, .20, .70, .20, .60, .10, .50, .30, .20, .30, .60, .20},
        // Arpeggio
        {.95, .95, .95, .95, .95, .95, .95, .95, .95, .95, .95, .95, .95, .95, .95, .95},
        // Lead
        {.80, .20, .50, .30, .60, .20, .50, .30, .70, .20, .50, .30, .50, .30, .40, .30},
        // Pluck
        {.30, .20, .90, .40, .30, .20, .90, .40, .30, .20, .90, .40, .30, .20, .90, .40},
        // Hypnotic: 3-against-4 cell (every 3rd 16th) - polymetric repetition
        {.95, .05, .05, .95, .05, .05, .95, .05, .05, .95, .05, .05, .95, .05, .05, .95},
        // Motif
        {.90, .20, .70, .50, .10, .20, .60, .20, .80, .20, .60, .40, .10, .20, .50, .20},
        // Call & Response: the call lives in the first half of the bar
        {.90, .30, .70, .50, .60, .30, .70, .40, .10, .10, .10, .10, .10, .10, .10, .10},
        // Progressive
        {.70, .30, .70, .30, .70, .30, .70, .30, .70, .30, .70, .30, .70, .30, .70, .30},
        // Chord Stabs: off-beat organ/piano stabs (each onset becomes a chord)
        {.10, .05, .70, .10, .05, .10, .25, .60, .05, .05, .65, .15, .05, .15, .35, .45},
    };
    return t[static_cast<int>(s)];
}

}  // namespace fenix
