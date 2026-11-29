#include "fenix/Editing.h"

#include <algorithm>
#include <climits>
#include <cstdlib>

namespace fenix {

void normalisePattern(Pattern& p) {
    const int end = p.lengthTicks();
    p.notes.erase(std::remove_if(p.notes.begin(), p.notes.end(), [end](const Note& n) { return n.start >= end || n.start < 0; }),
                  p.notes.end());
    for (Note& n : p.notes) n.pitch = std::clamp(n.pitch, 0, 127);
    std::stable_sort(p.notes.begin(), p.notes.end(), [](const Note& a, const Note& b) { return a.start != b.start ? a.start < b.start : a.pitch < b.pitch; });
    // Notes sharing a start are a chord: keep one copy of each pitch.
    p.notes.erase(std::unique(p.notes.begin(), p.notes.end(), [](const Note& a, const Note& b) { return a.start == b.start && a.pitch == b.pitch; }),
                  p.notes.end());
    for (size_t i = 0; i < p.notes.size(); ++i) {
        Note& n = p.notes[i];
        n.velocity = std::clamp(n.velocity, 1, 127);
        size_t j = i + 1;  // next onset (skip this chord's other voices)
        while (j < p.notes.size() && p.notes[j].start == n.start) ++j;
        const int limit = j < p.notes.size() ? p.notes[j].start : end;
        n.length = std::clamp(n.length, 1, std::max(1, limit - n.start));
        if (n.step < 0 || n.step / kStepsPerBar >= p.bars || std::abs(n.step * kTicksPerStep - n.start) > kTicksPerStep)
            n.step = (n.start + kTicksPerStep / 2) / kTicksPerStep;
    }
}

Clip copyNotes(const Pattern& p, const std::vector<int>& indices) {
    Clip c;
    int first = INT_MAX, last = 0;
    for (int i : indices) {
        if (i < 0 || i >= static_cast<int>(p.notes.size())) continue;
        const Note& n = p.notes[static_cast<size_t>(i)];
        first = std::min(first, n.start);
        last = std::max(last, n.start + n.length);
    }
    if (first == INT_MAX) return c;
    const int origin = (first / kTicksPerStep) * kTicksPerStep;
    for (int i : indices) {
        if (i < 0 || i >= static_cast<int>(p.notes.size())) continue;
        Note n = p.notes[static_cast<size_t>(i)];
        n.start -= origin;
        n.step = -1;
        c.notes.push_back(n);
    }
    std::sort(c.notes.begin(), c.notes.end(), [](const Note& a, const Note& b) { return a.start < b.start; });
    c.length = ((last - origin + kTicksPerStep - 1) / kTicksPerStep) * kTicksPerStep;
    return c;
}

std::vector<int> pasteClip(Pattern& p, const Clip& clip, int atTick) {
    std::vector<int> result;
    if (clip.empty()) return result;
    const int at = std::max(0, (atTick / kTicksPerStep) * kTicksPerStep);
    std::vector<Note> pasted;
    for (Note n : clip.notes) {
        n.start += at;
        if (n.start >= p.lengthTicks()) continue;
        n.length = std::min(n.length, p.lengthTicks() - n.start);
        n.step = n.start / kTicksPerStep;
        n.locked = true;
        pasted.push_back(n);
    }
    // Replace whatever the pasted notes overlap.
    p.notes.erase(std::remove_if(p.notes.begin(), p.notes.end(),
                                 [&](const Note& e) {
                                     for (const Note& n : pasted)
                                         if (e.start < n.start + n.length && n.start < e.start + e.length && e.start >= n.start)
                                             return true;
                                     return false;
                                 }),
                  p.notes.end());
    p.notes.insert(p.notes.end(), pasted.begin(), pasted.end());
    normalisePattern(p);
    for (const Note& n : pasted)
        for (size_t i = 0; i < p.notes.size(); ++i)
            if (p.notes[i].start == n.start && p.notes[i].pitch == n.pitch) {
                result.push_back(static_cast<int>(i));
                break;
            }
    return result;
}

int duplicateOffset(const Clip& clip) {
    const int unit = clip.length >= kTicksPerBar ? kTicksPerBar : kPPQ;
    return std::max(unit, ((clip.length + unit - 1) / unit) * unit);
}

Pattern extractNotes(const Pattern& p, const std::vector<int>& indices) {
    Pattern out;
    out.bpm = p.bpm;
    out.seeds = p.seeds;
    int first = INT_MAX, last = 0;
    for (int i : indices)
        if (i >= 0 && i < static_cast<int>(p.notes.size())) {
            const Note& n = p.notes[static_cast<size_t>(i)];
            first = std::min(first, n.start);
            last = std::max(last, n.start + n.length);
        }
    if (first == INT_MAX) {
        out.bars = 1;
        return out;
    }
    const int shift = (first / kTicksPerBar) * kTicksPerBar;
    out.bars = std::max(1, (last - shift + kTicksPerBar - 1) / kTicksPerBar);
    for (int i : indices)
        if (i >= 0 && i < static_cast<int>(p.notes.size())) {
            Note n = p.notes[static_cast<size_t>(i)];
            n.start -= shift;
            n.step = -1;
            out.notes.push_back(n);
        }
    normalisePattern(out);
    return out;
}

}  // namespace fenix
