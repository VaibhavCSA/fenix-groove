#include <cstdlib>
#include <numeric>

#include "TestFramework.h"
#include "fenix/Analysis.h"
#include "fenix/Editing.h"
#include "fenix/Generator.h"
#include "fenix/MidiFile.h"

using namespace fenix;

namespace {
Pattern sample(int bars = 4) {
    GenerationParams gp;
    gp.seed = 17;
    gp.bars = bars;
    gp.humanise = 0.0;
    gp.swing = 0.0;
    return generate(gp);
}
std::vector<int> all(const Pattern& p) {
    std::vector<int> v(p.notes.size());
    std::iota(v.begin(), v.end(), 0);
    return v;
}
}  // namespace

TEST("editing: select-all + copy + paste at the same place gives the same notes") {
    Pattern p = sample();
    const Clip c = copyNotes(p, all(p));
    CHECK(c.notes.size() == p.notes.size());
    Pattern q = p;
    pasteClip(q, c, (p.notes.front().start / kTicksPerStep) * kTicksPerStep);
    CHECK(q.notes.size() == p.notes.size());
    for (size_t i = 0; i < p.notes.size(); ++i) {
        CHECK(q.notes[i].start == p.notes[i].start);
        CHECK(q.notes[i].pitch == p.notes[i].pitch);
        CHECK(q.notes[i].length == p.notes[i].length);
    }
}

TEST("editing: copying bar 1 and pasting into bar 3 replaces bar 3 and keeps it monophonic") {
    Pattern p = sample();
    std::vector<int> bar1;
    for (size_t i = 0; i < p.notes.size(); ++i)
        if (noteBar(p.notes[i]) == 0) bar1.push_back(static_cast<int>(i));
    const Clip c = copyNotes(p, bar1);
    const auto pasted = pasteClip(p, c, 2 * kTicksPerBar + (p.notes.front().start / kTicksPerStep) * kTicksPerStep);
    CHECK(pasted.size() == bar1.size());
    CHECK(!hasOverlaps(p));
    for (int i : pasted) CHECK(p.notes[static_cast<size_t>(i)].locked);
    CHECK(barSimilarity(p, 0, 2) > 0.999);
}

TEST("editing: paste near the end drops notes that would fall off the pattern") {
    Pattern p = sample(2);
    const Clip c = copyNotes(p, all(p));
    const auto pasted = pasteClip(p, c, p.lengthTicks() - kTicksPerBar / 2);
    for (const Note& n : p.notes) CHECK(n.start + n.length <= p.lengthTicks());
    CHECK(pasted.size() < c.notes.size());
}

TEST("editing: duplicate offset is one beat for short clips, whole bars for long ones") {
    Clip shortClip;
    shortClip.notes = {{40, 0, 24, 100}};
    shortClip.length = 24;
    CHECK(duplicateOffset(shortClip) == kPPQ);
    Clip longClip;
    longClip.notes = {{40, 0, 24, 100}};
    longClip.length = kTicksPerBar + 10;
    CHECK(duplicateOffset(longClip) == 2 * kTicksPerBar);
}

TEST("editing: exported selection starts on its own bar and round-trips through MIDI") {
    Pattern p = sample(4);
    std::vector<int> bar3;
    for (size_t i = 0; i < p.notes.size(); ++i)
        if (noteBar(p.notes[i]) == 2) bar3.push_back(static_cast<int>(i));
    const Pattern sel = extractNotes(p, bar3);
    CHECK(sel.bars == 1 || sel.bars == 2);  // 2 when the last note sustains past the bar line
    CHECK(sel.notes.size() == bar3.size());
    CHECK(sel.notes.front().start == p.notes[static_cast<size_t>(bar3.front())].start - 2 * kTicksPerBar);
    const MidiImport im = parseMidi(toMidiBytes(sel));
    CHECK(im.ok && im.notes.size() == bar3.size());
}
