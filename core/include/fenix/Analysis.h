// FEN!X GROOVE - measurement helpers. Used by the tests to PROVE musical rules
// (scale-lock, evolution, determinism) and by the CLI to print a piano roll.
#pragma once

#include <cstdint>
#include <string>

#include "fenix/Pattern.h"
#include "fenix/Theory.h"

namespace fenix {

// Jaccard similarity of two bars' (16th-step, pitch) sets: 1 = identical, 0 = nothing shared.
double barSimilarity(const Pattern& p, int barA, int barB);
int countOutOfScale(const Pattern& p, const Scale& s);
bool hasOverlaps(const Pattern& p);
int notesInBar(const Pattern& p, int bar);
uint64_t patternHash(const Pattern& p);  // FNV-1a over every note field
std::string pianoRoll(const Pattern& p, bool flats);

}  // namespace fenix
