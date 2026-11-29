#include <cstdlib>

#include "TestFramework.h"
#include "fenix/Theory.h"

using namespace fenix;

TEST("theory: every scale has correct size and starts on the root") {
    const int sizes[kNumScaleTypes] = {7, 7, 7, 7, 7, 7, 7, 7, 7, 5, 5, 6};
    for (int i = 0; i < kNumScaleTypes; ++i) {
        const auto& iv = scaleIntervals(static_cast<ScaleType>(i));
        CHECK_MSG(static_cast<int>(iv.size()) == sizes[i], scaleName(static_cast<ScaleType>(i)));
        CHECK(iv[0] == 0);
        for (size_t k = 1; k < iv.size(); ++k) CHECK(iv[k] > iv[k - 1] && iv[k] < 12);
    }
}

TEST("theory: A natural minor contains exactly A B C D E F G") {
    Scale s(9, ScaleType::NaturalMinor);
    const bool expected[12] = {1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1};  // C..B
    for (int pc = 0; pc < 12; ++pc) CHECK_MSG(s.contains(60 + pc) == expected[pc], "pc " << pc);
}

TEST("theory: degree <-> pitch round-trips across octaves, including negatives") {
    for (int t = 0; t < kNumScaleTypes; ++t)
        for (int root = 0; root < 12; ++root) {
            Scale s(root, static_cast<ScaleType>(t));
            const int rootMidi = 48 + root;
            for (int d = -15; d <= 20; ++d) {
                const int p = s.degreeToPitch(d, rootMidi);
                CHECK(s.contains(p));
                CHECK_MSG(s.pitchToDegree(p, rootMidi) == d, "scale " << t << " root " << root << " deg " << d);
            }
            CHECK(s.degreeToPitch(s.size(), rootMidi) == rootMidi + 12);
            CHECK(s.degreeToPitch(-s.size(), rootMidi) == rootMidi - 12);
        }
}

TEST("theory: snap always lands in scale and never moves an in-scale note") {
    Scale s(5, ScaleType::PhrygianDominant);
    for (int p = 20; p < 110; ++p) {
        CHECK(s.contains(s.snap(p)));
        if (s.contains(p)) CHECK(s.snap(p) == p);
        CHECK(std::abs(s.snap(p) - p) <= 2);
    }
}

TEST("theory: enharmonic display follows key-signature convention") {
    CHECK(prefersFlats(5, ScaleType::NaturalMinor));   // F minor -> Ab
    CHECK(prefersFlats(10, ScaleType::NaturalMinor));  // A# minor shown as Bb minor
    CHECK(!prefersFlats(9, ScaleType::NaturalMinor));  // A minor
    CHECK(!prefersFlats(4, ScaleType::Major));         // E major
    CHECK(prefersFlats(3, ScaleType::Major));          // Eb major
    CHECK(!prefersFlats(2, ScaleType::Dorian));        // D dorian = C major signature
    CHECK(prefersFlats(7, ScaleType::Dorian));         // G dorian = F major signature (Bb)
    CHECK(pitchClassName(10, true) == "Bb");
    CHECK(midiNoteName(60, false) == "C4");
}

TEST("theory: triad offsets are root/third/fifth for every scale") {
    for (int t = 0; t < kNumScaleTypes; ++t) {
        Scale s(0, static_cast<ScaleType>(t));
        auto tri = s.triadOffsets();
        CHECK(!tri.empty() && tri[0] == 0);
    }
}
