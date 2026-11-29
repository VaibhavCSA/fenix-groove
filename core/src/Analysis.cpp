#include "fenix/Analysis.h"

#include <algorithm>
#include <set>
#include <sstream>
#include <utility>

namespace fenix {
namespace {
int stepOf(const Note& n) { return n.step >= 0 ? n.step : (n.start + kTicksPerStep / 2) / kTicksPerStep; }
}  // namespace

double barSimilarity(const Pattern& p, int a, int b) {
    std::set<std::pair<int, int>> sa, sb;
    for (const Note& n : p.notes) {
        const int st = stepOf(n);
        if (st / kStepsPerBar == a) sa.insert({st % kStepsPerBar, n.pitch});
        if (st / kStepsPerBar == b) sb.insert({st % kStepsPerBar, n.pitch});
    }
    if (sa.empty() && sb.empty()) return 1.0;
    size_t inter = 0;
    for (const auto& x : sa) inter += sb.count(x);
    return static_cast<double>(inter) / static_cast<double>(sa.size() + sb.size() - inter);
}

int countOutOfScale(const Pattern& p, const Scale& s) {
    int c = 0;
    for (const Note& n : p.notes)
        if (!s.contains(n.pitch)) ++c;
    return c;
}

// Notes sharing a start are one chord, not an overlap; a note must end before the next onset.
bool hasOverlaps(const Pattern& p) {
    for (size_t i = 0; i < p.notes.size(); ++i) {
        size_t j = i + 1;
        while (j < p.notes.size() && p.notes[j].start == p.notes[i].start) {
            if (p.notes[j].pitch == p.notes[i].pitch) return true;
            ++j;
        }
        if (j < p.notes.size() && p.notes[i].start + p.notes[i].length > p.notes[j].start) return true;
    }
    return false;
}

int notesInBar(const Pattern& p, int bar) {
    int c = 0;
    for (const Note& n : p.notes)
        if (stepOf(n) / kStepsPerBar == bar) ++c;
    return c;
}

uint64_t patternHash(const Pattern& p) {
    uint64_t h = 1469598103934665603ull;
    auto mix = [&](int64_t v) {
        for (int i = 0; i < 8; ++i) {
            h ^= static_cast<uint64_t>((v >> (i * 8)) & 0xFF);
            h *= 1099511628211ull;
        }
    };
    mix(p.bars);
    for (const Note& n : p.notes) {
        mix(n.pitch);
        mix(n.start);
        mix(n.length);
        mix(n.velocity);
        mix(n.glide ? 1 : 0);
    }
    return h;
}

std::string pianoRoll(const Pattern& p, bool flats) {
    if (p.notes.empty()) return "(empty)\n";
    int lo = 127, hi = 0;
    for (const Note& n : p.notes) lo = std::min(lo, n.pitch), hi = std::max(hi, n.pitch);
    const int steps = p.bars * kStepsPerBar;
    std::ostringstream os;
    for (int pitch = hi; pitch >= lo; --pitch) {
        std::string row(static_cast<size_t>(steps), '.');
        for (int s = 0; s < steps; s += 4) row[static_cast<size_t>(s)] = ':';
        for (const Note& n : p.notes) {
            if (n.pitch != pitch) continue;
            const int st = stepOf(n);
            const int len = std::max(1, (n.length + kTicksPerStep / 2) / kTicksPerStep);
            for (int k = 0; k < len && st + k < steps; ++k) row[static_cast<size_t>(st + k)] = k == 0 ? (n.glide ? '/' : '#') : '=';
        }
        std::string name = midiNoteName(pitch, flats);
        name.resize(5, ' ');
        os << name << '|';
        for (int b = 0; b < p.bars; ++b) os << row.substr(static_cast<size_t>(b) * 16, 16) << '|';
        os << '\n';
    }
    return os.str();
}

}  // namespace fenix
