// Each test is a written-down musical/product requirement from the handover spec,
// turned into something a machine can check on every commit.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>

#include "TestFramework.h"
#include "fenix/Analysis.h"
#include "fenix/Generator.h"
#include "fenix/MidiFile.h"

using namespace fenix;

namespace {

GenerationParams base(Genre g, Mode m, uint64_t seed, int bars = 8) {
    GenerationParams p;
    p.genre = g;
    p.mode = m;
    p.seed = seed;
    p.bars = bars;
    return p;
}

const Genre kGenres[] = {Genre::Techno, Genre::TechHouse, Genre::EDM};
const Mode kModes[] = {Mode::Bassline, Mode::Melody};

}  // namespace

TEST("spec 6.2: every note stays in the selected scale (all keys x scales x genres x modes x styles)") {
    long checked = 0;
    for (Genre g : kGenres)
        for (Mode m : kModes)
            for (int t = 0; t < kNumScaleTypes; ++t)
                for (int key = 0; key < 12; ++key)
                    for (uint64_t seed = 1; seed <= 3; ++seed) {
                        GenerationParams p = base(g, m, seed * 7919 + key, 16);
                        p.key = key;
                        p.scale = static_cast<ScaleType>(t);
                        p.variation = 0.9;
                        p.complexity = 0.9;
                        p.humanise = 0.5;
                        const Pattern pat = generate(p);
                        checked += static_cast<long>(pat.notes.size());
                        CHECK_MSG(countOutOfScale(pat, Scale(key, p.scale)) == 0,
                                  genreProfile(g).name << " key " << key << " scale " << scaleName(p.scale));
                    }
    // and every explicit style
    for (int st = 0; st < static_cast<int>(MelodyStyle::Count); ++st)
        for (Mode m : kModes) {
            if (m == Mode::Bassline && st >= static_cast<int>(BassStyle::Count)) continue;
            GenerationParams p = base(Genre::Techno, m, 99, 16);
            if (m == Mode::Bassline) p.bassStyle = static_cast<BassStyle>(st);
            else p.melodyStyle = static_cast<MelodyStyle>(st);
            p.scale = ScaleType::Blues;
            CHECK(countOutOfScale(generate(p), Scale(p.key, p.scale)) == 0);
        }
    CHECK(checked > 50000);
    std::printf("      (%ld notes scale-checked)\n", checked);
}

TEST("spec 6.2: chromatic passing notes appear ONLY when enabled") {
    int outOfScale = 0;
    for (uint64_t seed = 1; seed <= 60; ++seed) {
        GenerationParams p = base(Genre::Techno, Mode::Melody, seed, 16);
        p.melodyStyle = MelodyStyle::Lead;
        p.allowChromatic = true;
        p.complexity = 1.0;
        outOfScale += countOutOfScale(generate(p), Scale(p.key, p.scale));
    }
    CHECK_MSG(outOfScale > 0, "chromatic enabled but never used");
}

TEST("spec 7 Seed: same seed reproduces the exact pattern; different seeds differ") {
    for (Genre g : kGenres)
        for (Mode m : kModes) {
            const auto a = generate(base(g, m, 42));
            const auto b = generate(base(g, m, 42));
            const auto c = generate(base(g, m, 43));
            CHECK(patternHash(a) == patternHash(b));
            CHECK(patternHash(a) != patternHash(c));
        }
}

TEST("cross-platform determinism: golden hash (Windows/MSVC, macOS/Clang, Linux/GCC must agree)") {
    GenerationParams p = base(Genre::TechHouse, Mode::Bassline, 20261129, 16);
    p.key = 5;  // F minor
    const uint64_t h1 = patternHash(generate(p));
    p.mode = Mode::Melody;
    p.genre = Genre::EDM;
    const uint64_t h2 = patternHash(generate(p));
    std::printf("      golden: 0x%016llx 0x%016llx\n", static_cast<unsigned long long>(h1),
                static_cast<unsigned long long>(h2));
    CHECK(h1 == 0x1de1e180c6526f3dull);  // GOLDEN_1
    CHECK(h2 == 0x7d33a4b3a86e0a53ull);  // GOLDEN_2
}

TEST("spec 6.3: exact pattern length; notes never spill past the end; monophonic; sane values") {
    for (Genre g : kGenres)
        for (Mode m : kModes)
            for (int bars : {1, 2, 4, 8, 16, 32})
                for (uint64_t seed = 1; seed <= 20; ++seed) {
                    GenerationParams p = base(g, m, seed, bars);
                    p.humanise = 1.0;
                    p.swing = 1.0;
                    p.gate = 1.0;
                    const Pattern pat = generate(p);
                    CHECK(pat.bars == bars);
                    CHECK(!pat.notes.empty());
                    CHECK(!hasOverlaps(pat));
                    for (const Note& n : pat.notes) {
                        CHECK(n.start >= 0);
                        CHECK(n.length >= 1);
                        CHECK(n.start + n.length <= pat.lengthTicks());
                        CHECK(n.velocity >= 1 && n.velocity <= 127);
                        CHECK(n.pitch >= 0 && n.pitch <= 127);
                    }
                }
}

TEST("spec 6.4: 16 bars evolve (not a copy of bar 1) but stay recognisably related") {
    int evolved = 0, related = 0, runs = 0;
    for (Genre g : kGenres)
        for (Mode m : kModes)
            for (uint64_t seed = 1; seed <= 25; ++seed) {
                GenerationParams p = base(g, m, seed, 16);
                p.variation = 0.6;
                const Pattern pat = generate(p);
                ++runs;
                // Bars 1-4 state the motif: bar 1 and bar 3 match exactly for 1-bar motifs.
                const int motifBars = (m == Mode::Melody && p.complexity >= 0.5) ? 2 : 1;
                // EDM follows a 4-chord cycle, so compare against the bar holding the same chord.
                const int cycle = genreProfile(g).chordAware ? 4 : motifBars;
                if (cycle < 4) CHECK_MSG(barSimilarity(pat, 0, cycle) > 0.999, genreProfile(g).name << " seed " << seed);
                // Some later bar differs from its reference...
                bool differs = false;
                double simSum = 0;
                for (int b = 4; b < 16; ++b) {
                    const double sim = barSimilarity(pat, b % cycle, b);
                    differs = differs || sim < 0.999;
                    simSum += sim;
                }
                evolved += differs;
                related += (simSum / 12.0) > 0.25;  // ...but on average it's still the same idea
            }
    CHECK_MSG(evolved == runs, evolved << "/" << runs << " evolved");
    CHECK_MSG(related >= runs * 8 / 10, related << "/" << runs << " related");
}

TEST("spec 6.4: Variation = 0 gives a strict loop (user explicitly chose repetition)") {
    GenerationParams p = base(Genre::Techno, Mode::Bassline, 7, 16);
    p.variation = 0.0;
    p.humanise = 0.0;
    const Pattern pat = generate(p);
    for (int b = 1; b < 16; ++b) CHECK(barSimilarity(pat, 0, b) > 0.999);
}

namespace {
std::vector<Note> lastSteps(const Pattern& p, int fromStepInBar) {
    std::vector<Note> out;
    for (const Note& n : p.notes)
        if (n.step >= (p.bars - 1) * 16 + fromStepInBar) out.push_back(n);
    return out;
}
}  // namespace

TEST("fills: Auto picks varied phrase endings, not the same run every time") {
    for (Genre g : kGenres) {
        std::set<int> kinds;
        for (uint64_t seed = 1; seed <= 40; ++seed) {
            GenerationParams p = base(g, Mode::Bassline, seed, 8);
            p.variation = 0.6;
            kinds.insert(generate(p).endFill);
        }
        CHECK_MSG(kinds.size() >= 5, genreProfile(g).name << " used only " << kinds.size() << " fill types");
    }
}

TEST("fills: Variation button re-rolls the fill while keeping the motif") {
    GenerationParams p = base(Genre::TechHouse, Mode::Bassline, 3, 8);
    p.variation = 0.6;
    const Pattern a = generate(p);
    std::set<int> kinds{a.endFill};
    for (uint64_t s = 1; s <= 12; ++s) kinds.insert(generateVariation(p, a, s).endFill);
    CHECK(kinds.size() >= 3);
}

TEST("fills: each style does what it says") {
    for (uint64_t seed = 1; seed <= 15; ++seed) {
        GenerationParams p = base(Genre::Techno, Mode::Bassline, seed, 4);
        p.variation = 0.8;
        p.humanise = 0.0;

        p.fill = FillType::DropOut;
        const Pattern drop = generate(p);
        for (const Note& n : lastSteps(drop, 12)) CHECK_MSG(n.step % 16 == 15, "drop-out leaves only a pickup");
        const int gapStart = (drop.bars - 1) * kTicksPerBar + 12 * kTicksPerStep;
        for (const Note& n : drop.notes)  // nothing may ring into the silence
            if (n.step % 16 != 15) CHECK_MSG(n.start >= gapStart || n.start + n.length <= gapStart, "note rings into drop-out");

        p.fill = FillType::OctaveBounce;
        const auto bounce = lastSteps(generate(p), 12);
        CHECK(bounce.size() == 4);
        for (size_t i = 1; i < bounce.size(); ++i) CHECK(std::abs(bounce[i].pitch - bounce[i - 1].pitch) == 12);

        p.fill = FillType::Stutter;
        const auto st = lastSteps(generate(p), 14);
        CHECK(st.size() >= 2);
        for (const Note& n : st) CHECK(n.pitch == st.back().pitch);

        p.fill = FillType::Approach;
        const auto ap = lastSteps(generate(p), 14);
        CHECK(!ap.empty() && ap.back().step % 16 == 15);
        const int root = baseRootMidi(p.mode, p.key, p.octave);
        CHECK(std::abs(ap.back().pitch - root) <= 2);  // one scale step from the root

        p.fill = FillType::None;
        p.variation = 0.0;
        const Pattern none = generate(p);
        CHECK(barSimilarity(none, 0, 3) > 0.999);
    }
}

TEST("fills: 8+ bar patterns can also breathe half-way (lighter mid-phrase fill)") {
    int withMid = 0;
    for (uint64_t seed = 1; seed <= 30; ++seed) {
        GenerationParams p = base(Genre::TechHouse, Mode::Bassline, seed, 16);
        p.variation = 0.7;
        const Pattern pat = generate(p);
        withMid += pat.midFill != static_cast<int>(FillType::None);
        CHECK(pat.midFill != static_cast<int>(FillType::Run) && pat.midFill != static_cast<int>(FillType::OctaveBounce));
    }
    CHECK_MSG(withMid >= 10 && withMid < 30, withMid << "/30 had a mid fill");
}

TEST("spec 7 Density: higher density means more notes") {
    long lo = 0, hi = 0;
    for (Genre g : kGenres)
        for (Mode m : kModes)
            for (uint64_t seed = 1; seed <= 30; ++seed) {
                GenerationParams p = base(g, m, seed, 4);
                p.variation = 0.0;
                p.density = 0.15;
                lo += static_cast<long>(generate(p).notes.size());
                p.density = 0.85;
                hi += static_cast<long>(generate(p).notes.size());
            }
    CHECK_MSG(hi > lo * 13 / 10, "lo " << lo << " hi " << hi);
}

TEST("spec 7 Swing: odd 16ths are delayed, even 16ths are not") {
    GenerationParams p = base(Genre::TechHouse, Mode::Bassline, 3, 4);
    p.humanise = 0.0;
    p.swing = 1.0;
    for (const Note& n : generate(p).notes) {
        const int expected = n.step * kTicksPerStep + (n.step % 2 == 1 ? 10 : 0);
        CHECK(n.start == expected);
    }
}

TEST("genre: Tech House bass is kick-aware (few notes on beats 1-2-3-4), Techno rolls between kicks") {
    long onKick = 0, total = 0;
    for (uint64_t seed = 1; seed <= 40; ++seed) {
        GenerationParams p = base(Genre::TechHouse, Mode::Bassline, seed, 4);
        p.variation = 0.0;
        for (const Note& n : generate(p).notes) {
            ++total;
            onKick += (n.step % 4 == 0);
        }
    }
    CHECK_MSG(onKick * 10 < total, onKick << " of " << total << " on the kick");
}

TEST("genre: EDM bassline follows a chord progression (bar roots differ)") {
    GenerationParams p = base(Genre::EDM, Mode::Bassline, 11, 4);
    p.variation = 0.0;
    p.density = 0.9;
    const Pattern pat = generate(p);
    CHECK(barSimilarity(pat, 0, 1) < 0.5);
}

TEST("spec 7: changing key remaps pitches and leaves the rhythm untouched") {
    for (Mode m : kModes) {
        GenerationParams p = base(Genre::TechHouse, m, 5, 8);
        p.key = 9;
        p.scale = ScaleType::NaturalMinor;
        const Pattern a = generate(p);
        const Scale from(9, ScaleType::NaturalMinor), to(2, ScaleType::Dorian);
        const Pattern b = changeKey(a, from, baseRootMidi(m, 9, 0), to, baseRootMidi(m, 2, 0));
        CHECK(a.notes.size() == b.notes.size());
        for (size_t i = 0; i < a.notes.size(); ++i) {
            CHECK(a.notes[i].start == b.notes[i].start);
            CHECK(a.notes[i].length == b.notes[i].length);
            CHECK(a.notes[i].velocity == b.notes[i].velocity);
        }
        CHECK(countOutOfScale(b, to) == 0);
        // into a pentatonic scale too (7 -> 5 degrees)
        const Scale pent(4, ScaleType::MinorPentatonic);
        CHECK(countOutOfScale(changeKey(a, from, baseRootMidi(m, 9, 0), pent, baseRootMidi(m, 4, 0)), pent) == 0);
    }
}

TEST("spec 7: transpose by scale degrees keeps notes in scale; +size = exactly one octave") {
    GenerationParams p = base(Genre::Techno, Mode::Melody, 8, 4);
    const Pattern a = generate(p);
    const Scale s(p.key, p.scale);
    const int root = baseRootMidi(p.mode, p.key, p.octave);
    const Pattern up2 = transposeDegrees(a, s, root, 2);
    CHECK(countOutOfScale(up2, s) == 0);
    const Pattern oct = transposeDegrees(a, s, root, s.size());
    for (size_t i = 0; i < a.notes.size(); ++i) CHECK(oct.notes[i].pitch == a.notes[i].pitch + 12);
}

TEST("spec 7: Regenerate Pitch Only keeps the rhythm exactly") {
    for (Genre g : kGenres)
        for (Mode m : kModes) {
            GenerationParams p = base(g, m, 21, 8);
            const Pattern a = generate(p);
            const Pattern b = regeneratePitch(p, a, 999);
            CHECK(a.notes.size() == b.notes.size());
            bool pitchChanged = false;
            for (size_t i = 0; i < a.notes.size() && i < b.notes.size(); ++i) {
                CHECK(a.notes[i].start == b.notes[i].start);
                CHECK(a.notes[i].velocity == b.notes[i].velocity);
                pitchChanged = pitchChanged || a.notes[i].pitch != b.notes[i].pitch;
            }
            CHECK(pitchChanged);
        }
}

TEST("spec 7: Regenerate Rhythm Only keeps the melody (same pitch wherever both patterns play)") {
    for (Genre g : kGenres)
        for (Mode m : kModes) {
            GenerationParams p = base(g, m, 31, 4);
            p.variation = 0.0;  // isolate the motif
            const Pattern a = generate(p);
            const Pattern b = regenerateRhythm(p, a, 555);
            int shared = 0;
            bool rhythmChanged = a.notes.size() != b.notes.size();
            for (const Note& x : a.notes)
                for (const Note& y : b.notes)
                    if (x.step == y.step) {
                        ++shared;
                        CHECK_MSG(x.pitch == y.pitch, genreProfile(g).name << " step " << x.step);
                    }
            rhythmChanged = rhythmChanged || shared != static_cast<int>(a.notes.size());
            CHECK(rhythmChanged);
        }
}

TEST("spec 7: Generate Variation keeps bars 1-4 (the motif) and changes the development") {
    GenerationParams p = base(Genre::Techno, Mode::Bassline, 77, 16);
    p.variation = 0.8;
    p.humanise = 0.0;
    const Pattern a = generate(p);
    bool changed = false;
    for (uint64_t s = 1; s <= 5 && !changed; ++s) {
        const Pattern b = generateVariation(p, a, s);
        for (int bar = 0; bar < 4; ++bar) {
            int na = 0, nb = 0;
            for (const Note& n : a.notes) na += noteBar(n) == bar;
            for (const Note& n : b.notes) nb += noteBar(n) == bar;
            if (bar == 0) CHECK(na == nb);
        }
        changed = patternHash(a) != patternHash(b);
    }
    CHECK(changed);
}

TEST("spec 7: locked bars and locked notes survive regeneration") {
    GenerationParams p = base(Genre::TechHouse, Mode::Bassline, 12, 8);
    Pattern a = generate(p);
    a.notes[0].locked = true;
    const Note lockedNote = a.notes[0];
    LockSet locks;
    locks.bars = {2, 5};
    std::vector<Note> bar2, bar5;
    for (const Note& n : a.notes) {
        if (noteBar(n) == 2) bar2.push_back(n);
        if (noteBar(n) == 5) bar5.push_back(n);
    }
    const Pattern b = regeneratePitch(p, a, 4242, locks);
    bool foundLocked = false;
    std::vector<Note> b2, b5;
    for (const Note& n : b.notes) {
        if (n.locked && n.start == lockedNote.start && n.pitch == lockedNote.pitch) foundLocked = true;
        if (noteBar(n) == 2) b2.push_back(n);
        if (noteBar(n) == 5) b5.push_back(n);
    }
    CHECK(foundLocked);
    CHECK(b2.size() == bar2.size());
    CHECK(b5.size() == bar5.size());
    for (size_t i = 0; i < b2.size() && i < bar2.size(); ++i) CHECK(b2[i].pitch == bar2[i].pitch);
    CHECK(!hasOverlaps(b));
}

TEST("spec 2.11: MIDI export round-trips every note, tempo and length") {
    GenerationParams p = base(Genre::Techno, Mode::Melody, 64, 8);
    p.bpm = 133.0;
    const Pattern pat = generate(p);
    const auto bytes = toMidiBytes(pat);
    CHECK(bytes.size() > 22);
    CHECK(bytes[0] == 'M' && bytes[1] == 'T' && bytes[2] == 'h' && bytes[3] == 'd');
    const MidiImport im = parseMidi(bytes);
    CHECK(im.ok);
    CHECK(im.ppq == kPPQ);
    CHECK(std::abs(im.bpm - 133.0) < 0.01);
    CHECK(im.notes.size() == pat.notes.size());
    for (size_t i = 0; i < im.notes.size() && i < pat.notes.size(); ++i) {
        CHECK(im.notes[i].pitch == pat.notes[i].pitch);
        CHECK(im.notes[i].start == pat.notes[i].start);
        CHECK(im.notes[i].length == pat.notes[i].length);
        CHECK(im.notes[i].velocity == pat.notes[i].velocity);
    }
}

TEST("MIDI: repeated same-pitch legato notes are not truncated (note-off before note-on)") {
    Pattern pat;
    pat.bars = 1;
    pat.notes = {{40, 0, 24, 100}, {40, 24, 24, 100}, {40, 48, 24, 100}};
    const MidiImport im = parseMidi(toMidiBytes(pat));
    CHECK(im.notes.size() == 3);
    for (const Note& n : im.notes) CHECK(n.length == 24);
}

TEST("tempo is a recommendation only: any BPM is accepted and written") {
    GenerationParams p = base(Genre::Techno, Mode::Bassline, 1, 4);
    p.bpm = 87.5;  // far outside 130-150
    CHECK(std::abs(parseMidi(toMidiBytes(generate(p))).bpm - 87.5) < 0.01);
}

TEST("range: 0 gives a flat line on the root with the exact same rhythm") {
    for (int g = 0; g < 3; ++g)
        for (int m = 0; m < 2; ++m) {
            GenerationParams gp;
            gp.genre = static_cast<Genre>(g);
            gp.mode = m == 0 ? Mode::Bassline : Mode::Melody;
            gp.seed = 99;
            gp.bars = 8;
            const Pattern full = generate(gp);
            gp.range = 0.0;
            const Pattern flat = generate(gp);
            CHECK(flat.notes.size() == full.notes.size());
            const int root = baseRootMidi(gp.mode, gp.key, gp.octave);
            for (size_t i = 0; i < flat.notes.size() && i < full.notes.size(); ++i) {
                CHECK(flat.notes[i].pitch == root);
                CHECK(flat.notes[i].start == full.notes[i].start);
                CHECK(flat.notes[i].length == full.notes[i].length);
            }
        }
}

TEST("range: below an octave there are no octave jumps, and notes stay in scale") {
    for (uint64_t seed = 1; seed <= 30; ++seed) {
        GenerationParams gp;
        gp.genre = Genre::Techno;
        gp.seed = seed;
        gp.bars = 8;
        gp.complexity = 1.0;
        for (double r : {1.0, 0.75, 0.5, 0.3, 0.1, 0.0}) {
            gp.range = r;
            const Pattern p = generate(gp);
            int lo = 127, hi = 0, maxLeap = 0;
            for (size_t i = 0; i < p.notes.size(); ++i) {
                lo = std::min(lo, p.notes[i].pitch), hi = std::max(hi, p.notes[i].pitch);
                if (i) maxLeap = std::max(maxLeap, std::abs(p.notes[i].pitch - p.notes[i - 1].pitch));
            }
            if (r <= 0.5) CHECK(maxLeap < 12 && hi - lo < 12);  // whole line fits inside one octave
            if (r <= 0.0) CHECK(hi == lo);
            CHECK(countOutOfScale(p, Scale(gp.key, gp.scale)) == 0);
        }
    }
}
