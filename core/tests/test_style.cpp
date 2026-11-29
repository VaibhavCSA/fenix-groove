#include <algorithm>
#include <cstdio>
#include <cmath>
#include <map>
#include <set>
#include <string>

#include "TestFramework.h"
#include "fenix/Analysis.h"
#include "fenix/Editing.h"
#include "fenix/Generator.h"
#include "fenix/MidiFile.h"
#include "fenix/StyleDNA.h"

using namespace fenix;

namespace {
double correlation(const std::array<double, 16>& a, const std::array<double, 16>& b) {
    double ma = 0, mb = 0;
    for (int i = 0; i < 16; ++i) ma += a[i] / 16, mb += b[i] / 16;
    double num = 0, da = 0, db = 0;
    for (int i = 0; i < 16; ++i) num += (a[i] - ma) * (b[i] - mb), da += (a[i] - ma) * (a[i] - ma), db += (b[i] - mb) * (b[i] - mb);
    return num / std::sqrt(da * db + 1e-12);
}

// Onset histogram (one count per onset; a chord counts once) over many seeds.
std::array<double, 16> onsetHistogram(GenerationParams gp, int seeds) {
    std::array<double, 16> h{};
    for (int s = 1; s <= seeds; ++s) {
        gp.seed = static_cast<uint64_t>(s) * 7919;
        const Pattern p = generate(gp);
        int last = -1;
        for (const Note& n : p.notes)
            if (n.start != last) h[static_cast<size_t>(n.step % 16)] += 1, last = n.start;
    }
    return h;
}

GenerationParams ukg(Mode m) {
    GenerationParams gp;
    gp.genre = Genre::EDM;
    gp.subgenre = Subgenre::UKG2Step;
    gp.mode = m;
    gp.bars = 4;
    gp.variation = 0.0;  // measure the style itself, not phrase development
    gp.humanise = 0.0;
    gp.swing = 0.65;
    return gp;
}
}  // namespace

TEST("ukg: bass rhythm follows the 2-step template (r > 0.9 over 300 seeds)") {
    const auto dna = builtinStyle(BuiltinStyle::UKG2Step);
    const double r = correlation(onsetHistogram(ukg(Mode::Bassline), 300), dna->bassTemplate);
    std::printf("    UKG bass template correlation r = %.3f\n", r);
    CHECK(r > 0.9);
}

TEST("ukg: differs from the four-on-the-floor EDM bass it lives under") {
    GenerationParams edm = ukg(Mode::Bassline);
    edm.subgenre = Subgenre::None;
    const auto a = onsetHistogram(ukg(Mode::Bassline), 200), b = onsetHistogram(edm, 200);
    CHECK(correlation(a, b) < 0.5);
}

TEST("ukg: melody is chord stabs - 3-4 notes per onset, in scale, no duplicates") {
    GenerationParams gp = ukg(Mode::Melody);
    for (int s = 1; s <= 40; ++s) {
        gp.seed = static_cast<uint64_t>(s);
        const Pattern p = generate(gp);
        CHECK(!p.notes.empty());
        CHECK(countOutOfScale(p, Scale(gp.key, gp.scale)) == 0);
        CHECK(!hasOverlaps(p));
        std::map<int, std::vector<int>> chords;
        for (const Note& n : p.notes) chords[n.start].push_back(n.pitch);
        for (const auto& [start, ps] : chords) {
            CHECK(ps.size() >= 3 && ps.size() <= 4);
            CHECK(*std::max_element(ps.begin(), ps.end()) - *std::min_element(ps.begin(), ps.end()) <= 14);  // compact voicing
        }
    }
}

TEST("ukg: stab rhythm sits off the beat (r > 0.85 vs the stab template)") {
    const double r = correlation(onsetHistogram(ukg(Mode::Melody), 300), builtinStyle(BuiltinStyle::UKG2Step)->melodyTemplate);
    std::printf("    UKG stab template correlation r = %.3f\n", r);
    CHECK(r > 0.85);
}

TEST("stabs: chords survive normalise, editing and a MIDI round trip") {
    GenerationParams gp = ukg(Mode::Melody);
    gp.seed = 5;
    Pattern p = generate(gp);
    const size_t n = p.notes.size();
    normalisePattern(p);
    CHECK(p.notes.size() == n);
    for (const Note& x : p.notes) CHECK(x.length > 6);  // voices are not truncated by their siblings
    const MidiImport im = parseMidi(toMidiBytes(p));
    CHECK(im.ok && im.notes.size() == n);
}

TEST("stabs: RANGE 0 keeps the chords but roots every one on the key note") {
    GenerationParams gp = ukg(Mode::Melody);
    gp.seed = 9;
    gp.range = 0.0;
    const Pattern p = generate(gp);
    CHECK(!hasOverlaps(p));
    CHECK(countOutOfScale(p, Scale(gp.key, gp.scale)) == 0);
    std::map<int, std::vector<int>> chords;
    for (const Note& n : p.notes) chords[n.start].push_back(n.pitch);
    std::set<int> lows;
    for (const auto& [st, ps] : chords) {
        CHECK(ps.size() >= 3);
        lows.insert(*std::min_element(ps.begin(), ps.end()));
    }
    CHECK(lows.size() == 1);
}

// Regression (v0.4 user report: "I generate and the notes are the same"):
// pressing GENERATE must give clearly different patterns in every mode and style.
double meanSimilarity(GenerationParams gp) {
    std::vector<std::set<std::pair<int, int>>> sets;
    for (int s = 1; s <= 20; ++s) {
        gp.seed = static_cast<uint64_t>(s) * 1237;
        std::set<std::pair<int, int>> x;
        for (const Note& n : generate(gp).notes) x.insert({n.start / kTicksPerStep, n.pitch});
        sets.push_back(x);
    }
    double sum = 0;
    int k = 0;
    for (size_t i = 0; i < sets.size(); ++i)
        for (size_t j = i + 1; j < sets.size(); ++j, ++k) {
            size_t in = 0;
            for (const auto& e : sets[i]) in += sets[j].count(e);
            sum += static_cast<double>(in) / static_cast<double>(sets[i].size() + sets[j].size() - in);
        }
    return sum / k;
}

TEST("generate: new seeds give clearly different notes in every genre, style and mode") {
    std::vector<std::pair<std::string, GenerationParams>> cases;
    for (int g = 0; g < 3; ++g)
        for (int m = 0; m < 2; ++m) {
            GenerationParams p;
            p.genre = static_cast<Genre>(g);
            p.mode = m ? Mode::Melody : Mode::Bassline;
            cases.push_back({genreProfile(p.genre).name + std::string(m ? " melody" : " bass"), p});
        }
    for (int m = 0; m < 2; ++m) cases.push_back({m ? "UKG stabs" : "UKG bass", ukg(m ? Mode::Melody : Mode::Bassline)});
    for (int b = 0; b < static_cast<int>(BuiltinStyle::Count); ++b)
        for (int m = 0; m < 2; ++m) {
            GenerationParams p;
            p.style = builtinStyle(static_cast<BuiltinStyle>(b));
            p.mode = m ? Mode::Melody : Mode::Bassline;
            p.range = p.style->range;  // the knob value the plugin sets
            cases.push_back({p.style->name + (m ? " melody" : " bass"), p});
        }
    for (auto& [name, p] : cases) {
        p.bars = 4;
        const double sim = meanSimilarity(p);
        std::printf("    %-28s mean similarity %.2f\n", name.c_str(), sim);
        // Every-16th arps / hypnotic lines share their rhythm by design, so only pitch can differ.
        const bool constantRhythm = name == "Techno melody" || name == "Melodic Techno Arp melody";
        CHECK_MSG(sim < (constantRhythm ? 0.3 : 0.2), name);
    }
}

TEST("learn: a learned style never sets RANGE so low that every pattern is the same") {
    // a root-heavy reference: mostly one note, a couple of moves
    std::vector<Note> ref;
    for (int s = 0; s < 64; s += 2) {
        Note n;
        n.start = s * kTicksPerStep, n.length = kTicksPerStep, n.velocity = 100;
        n.pitch = (s % 16 == 14) ? 43 : 45;
        ref.push_back(n);
    }
    const StyleDNA d = learnStyle(ref, kPPQ, "root heavy");
    CHECK(d.range >= 0.4);
    GenerationParams gp;
    gp.style = std::make_shared<const StyleDNA>(d);
    gp.range = d.range;
    gp.bars = 4;
    std::set<int> pitches;
    for (int s = 1; s <= 20; ++s) {
        gp.seed = static_cast<uint64_t>(s);
        for (const Note& n : generate(gp).notes) pitches.insert(n.pitch);
    }
    std::printf("    root-heavy learned style: range %.2f, %zu pitches over 20 seeds, mean similarity %.2f\n", d.range, pitches.size(),
                meanSimilarity(gp));
    CHECK(pitches.size() >= 5);       // v0.4 shipped 2 here: "the notes are the same"
    CHECK(meanSimilarity(gp) < 0.35);  // what's left is the reference's own steady rhythm
}

TEST("built-in styles generate valid patterns in every genre and mode") {
    for (int b = 0; b < static_cast<int>(BuiltinStyle::Count); ++b)
        for (int g = 0; g < 3; ++g)
            for (int m = 0; m < 2; ++m) {
                GenerationParams gp;
                gp.style = builtinStyle(static_cast<BuiltinStyle>(b));
                gp.genre = static_cast<Genre>(g);
                gp.mode = m ? Mode::Melody : Mode::Bassline;
                gp.bars = 8;
                gp.seed = 77;
                const Pattern p = generate(gp);
                CHECK(!p.notes.empty());
                CHECK(!hasOverlaps(p));
                CHECK(countOutOfScale(p, Scale(gp.key, gp.scale)) == 0);
            }
}

TEST("learn: a learned style reproduces the reference's rhythm and swing") {
    GenerationParams src = ukg(Mode::Bassline);
    src.bars = 16;
    src.variation = 0.5;
    src.seed = 4242;
    const Pattern ref = generate(src);
    const StyleDNA d = learnStyle(ref.notes, kPPQ, "ref");
    // the measured template IS the reference's histogram
    std::array<double, 16> h{};
    for (const Note& n : ref.notes) h[static_cast<size_t>(n.step % 16)] += 1.0 / ref.bars;
    CHECK(correlation(d.bassTemplate, h) > 0.97);
    std::printf("    learned swing %.2f (reference 0.65), gate %.2f\n", d.swing, d.gate);
    CHECK(std::abs(d.swing - 0.65) < 0.12);
    CHECK(d.melodyStyle != MelodyStyle::Stabs);

    // new patterns from the learned style follow the reference rhythm
    GenerationParams gp;
    gp.style = std::make_shared<const StyleDNA>(d);
    gp.bars = 4;
    gp.variation = 0.0;
    gp.humanise = 0.0;
    CHECK(correlation(onsetHistogram(gp, 200), d.bassTemplate) > 0.9);
}

TEST("learn: chords in the reference become the Chord Stabs style") {
    GenerationParams src = ukg(Mode::Melody);
    src.bars = 8;
    src.seed = 31;
    const StyleDNA d = learnStyle(generate(src).notes, kPPQ, "stabs");
    CHECK(d.melodyStyle == MelodyStyle::Stabs);
    CHECK(d.chordSize >= 3);
}

TEST("learn: generated bars never copy the reference (originality guard)") {
    GenerationParams src;
    src.genre = Genre::TechHouse;
    src.bars = 4;
    src.variation = 0.0;
    src.humanise = 0.0;
    src.seed = 100;
    const Pattern ref = generate(src);
    const auto dna = std::make_shared<const StyleDNA>(learnStyle(ref.notes, kPPQ, "ref"));
    GenerationParams gp = src;
    gp.style = dna;
    int guarded = 0;
    for (int s = 1; s <= 60; ++s) {
        gp.seed = static_cast<uint64_t>(s);
        const Pattern p = generate(gp);
        const double sim = referenceSimilarity(p, *dna);
        CHECK(sim <= kMaxReferenceSimilarity + 1e-9);
        guarded += sim > 0.0;
    }
    // and the source seed itself (which would reproduce it exactly) is steered away
    gp.seed = src.seed;
    CHECK(referenceSimilarity(generate(gp), *dna) <= kMaxReferenceSimilarity);
    CHECK(referenceSimilarity(ref, *dna) > 0.99);  // sanity: the guard measures what it should
}

TEST("learn: styles round-trip through text and reject garbage") {
    GenerationParams src = ukg(Mode::Melody);
    src.seed = 12;
    const StyleDNA d = learnStyle(generate(src).notes, kPPQ, "My Garage Ref");
    StyleDNA back;
    CHECK(parseStyle(serialiseStyle(d), back));
    CHECK(back.name == "My Garage Ref");
    CHECK(serialiseStyle(back) == serialiseStyle(d));
    CHECK(back.reference.size() == d.reference.size());
    StyleDNA junk;
    CHECK(!parseStyle("hello=world", junk));
    CHECK(!parseStyle("fenix_style=1\nknobs=1,2", junk));
    // built-ins survive the trip too
    StyleDNA u;
    CHECK(parseStyle(serialiseStyle(*builtinStyle(BuiltinStyle::UKG2Step)), u));
    CHECK(u.kick == builtinStyle(BuiltinStyle::UKG2Step)->kick);
}
