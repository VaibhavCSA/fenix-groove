#include "fenix/StyleDNA.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>

namespace fenix {
namespace {

std::array<bool, 16> steps(std::initializer_list<int> on) {
    std::array<bool, 16> a{};
    for (int s : on) a[static_cast<size_t>(s)] = true;
    return a;
}

StyleDNA makeUKG() {
    StyleDNA d;
    d.name = "UKG 2-Step";
    // ~132 BPM, heavy 16th shuffle (swing 0.65 = 16th pairs at ~64%), short punchy notes.
    d.bpm = 132.0, d.swing = 0.65, d.gate = 0.55, d.density = 0.55, d.range = 0.75, d.glide = 0.3, d.groove = 0.6;
    d.rootEmphasis = 0.65, d.stepwiseBias = 0.45, d.octaveJump = 0.30, d.glideProb = 0.15, d.accentAmount = 0.8;
    d.chordAware = true;
    d.minorProgression = {0, 3, 5, 4};  // i m7 - iv m7 - VI maj7 - v m7
    d.majorProgression = {0, 5, 1, 4};  // Imaj7 - vi m7 - ii m7 - V7
    d.bassStyle = BassStyle::Syncopated;
    d.melodyStyle = MelodyStyle::Stabs;
    // 2-step: kick on 1 and the "and" of 3 (step 10), snares on 2 and 4. The bass lands
    // with the first kick, then skips around the second one.
    d.bassTemplate = {.85, .05, .15, .45, .05, .10, .55, .30, .10, .20, .50, .15, .05, .40, .55, .25};
    d.melodyTemplate = {.10, .05, .70, .10, .05, .10, .25, .60, .05, .05, .65, .15, .05, .15, .35, .45};
    d.kick = steps({0, 10});
    d.snare = steps({4, 12});
    d.anchor = steps({0, 10});
    d.kickAvoid = 1.0;  // garage bass doubles the kick on the one; the template already shapes it
    d.chordSize = 4;
    return d;
}

StyleDNA makeRollingTechHouse() {
    StyleDNA d;
    d.name = "Rolling Tech House";
    d.bpm = 126.0, d.swing = 0.2, d.gate = 0.5, d.density = 0.55, d.range = 0.6, d.glide = 0.4, d.groove = 0.6;
    d.rootEmphasis = 0.7, d.stepwiseBias = 0.5, d.octaveJump = 0.25, d.glideProb = 0.15, d.accentAmount = 0.8;
    d.bassStyle = BassStyle::Syncopated;
    d.melodyStyle = MelodyStyle::Pluck;
    d.bassTemplate = {.05, .35, .95, .55, .05, .35, .95, .55, .05, .35, .95, .55, .05, .45, .95, .60};
    d.melodyTemplate = {.30, .20, .90, .40, .30, .20, .90, .40, .30, .20, .90, .40, .30, .20, .90, .40};
    d.kick = steps({0, 4, 8, 12});
    d.snare = steps({4, 12});
    d.anchor = steps({2, 6, 10, 14});
    d.kickAvoid = 0.25;
    return d;
}

StyleDNA makeMelodicTechnoArp() {
    StyleDNA d;
    d.name = "Melodic Techno Arp";
    d.bpm = 123.0, d.swing = 0.0, d.gate = 0.85, d.density = 0.6, d.range = 1.0, d.glide = 0.3, d.groove = 0.45;
    d.rootEmphasis = 0.6, d.stepwiseBias = 0.65, d.octaveJump = 0.25, d.glideProb = 0.1, d.accentAmount = 0.7;
    d.chordAware = true;
    d.minorProgression = {0, 5, 2, 6};  // i - VI - III - VII
    d.majorProgression = {0, 4, 5, 3};
    d.bassStyle = BassStyle::Rolling;
    d.melodyStyle = MelodyStyle::Arpeggio;
    d.bassTemplate = {.10, .90, .90, .90, .10, .90, .90, .90, .10, .90, .90, .90, .10, .90, .90, .90};
    d.melodyTemplate = {.95, .95, .95, .95, .95, .95, .95, .95, .95, .95, .95, .95, .95, .95, .95, .95};
    d.kick = steps({0, 4, 8, 12});
    d.snare = steps({4, 12});
    d.anchor = steps({0, 4, 8, 12});
    d.kickAvoid = 0.25;
    return d;
}

int floorModI(int a, int b) { return ((a % b) + b) % b; }

// Onsets = groups of notes sharing a start (a chord is one onset). Lowest note leads.
struct Onset {
    int start, step, low, voices, end;
};

std::vector<Onset> onsets(std::vector<Note> notes, int ticksPerStep) {
    std::sort(notes.begin(), notes.end(), [](const Note& a, const Note& b) { return a.start != b.start ? a.start < b.start : a.pitch < b.pitch; });
    std::vector<Onset> out;
    for (const Note& n : notes) {
        if (!out.empty() && std::abs(n.start - out.back().start) <= ticksPerStep / 6) {
            Onset& o = out.back();
            o.low = std::min(o.low, n.pitch), ++o.voices, o.end = std::max(o.end, n.start + n.length);
            continue;
        }
        const int step = static_cast<int>(std::floor(static_cast<double>(n.start) / ticksPerStep + 0.5));
        out.push_back({n.start, step, n.pitch, 1, n.start + n.length});
    }
    return out;
}

std::string joinD(const std::array<double, 16>& a) {
    std::ostringstream os;
    for (size_t i = 0; i < a.size(); ++i) os << (i ? "," : "") << a[i];
    return os.str();
}
std::string joinB(const std::array<bool, 16>& a) {
    std::string s;
    for (bool b : a) s += b ? '1' : '0';
    return s;
}
std::string joinI(const std::array<int, 4>& a) {
    std::ostringstream os;
    for (size_t i = 0; i < a.size(); ++i) os << (i ? "," : "") << a[i];
    return os.str();
}
std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> v;
    std::string cur;
    std::istringstream is(s);
    while (std::getline(is, cur, sep)) v.push_back(cur);
    return v;
}

}  // namespace

StylePtr builtinStyle(BuiltinStyle s) {
    static const StylePtr table[] = {std::make_shared<const StyleDNA>(makeUKG()),
                                     std::make_shared<const StyleDNA>(makeRollingTechHouse()),
                                     std::make_shared<const StyleDNA>(makeMelodicTechnoArp())};
    return table[static_cast<int>(s)];
}

StylePtr styleForSubgenre(Subgenre s) { return s == Subgenre::UKG2Step ? builtinStyle(BuiltinStyle::UKG2Step) : nullptr; }

std::array<bool, 16> defaultKick() { return steps({0, 4, 8, 12}); }

StyleDNA learnStyle(const std::vector<Note>& notesIn, int ppq, const std::string& name) {
    StyleDNA d;
    d.name = name;
    d.learned = true;
    if (notesIn.empty() || ppq <= 0) return d;

    // Rescale to our grid and shift to the bar the first note is in.
    std::vector<Note> notes;
    int first = 1 << 30;
    for (const Note& n : notesIn) first = std::min(first, n.start);
    const double k = static_cast<double>(kPPQ) / ppq;
    const int shift = static_cast<int>(std::floor(first * k / kTicksPerBar)) * kTicksPerBar;
    int lastEnd = 0;
    for (Note n : notesIn) {
        n.start = static_cast<int>(std::lround(n.start * k)) - shift;
        n.length = std::max(1, static_cast<int>(std::lround(n.length * k)));
        n.step = -1, n.locked = false, n.glide = false;
        notes.push_back(n);
        lastEnd = std::max(lastEnd, n.start + n.length);
    }
    const int bars = std::max(1, (lastEnd + kTicksPerBar - kTicksPerStep) / kTicksPerBar);
    const auto ons = onsets(notes, kTicksPerStep);

    // Rhythm: how often each 16th step sounds, per bar.
    std::array<double, 16> hist{};
    double swingSum = 0.0;
    int swingN = 0, chordOnsets = 0, voiceSum = 0;
    for (const Onset& o : ons) {
        hist[static_cast<size_t>(floorModI(o.step, 16))] += 1.0;
        if (floorModI(o.step, 2) == 1) swingSum += o.start - o.step * kTicksPerStep, ++swingN;
        if (o.voices >= 2) ++chordOnsets;
        voiceSum += o.voices;
    }
    // keep a little freedom on every step: a learned style is a feel, not a fixed rhythm
    for (double& h : hist) h = std::clamp(h / bars, 0.05, 0.95);
    d.bassTemplate = hist;
    d.melodyTemplate = hist;
    d.density = 0.5;  // density 0.5 reproduces the template as measured
    d.swing = swingN > 0 ? std::clamp(swingSum / swingN / 10.0, 0.0, 1.0) : 0.0;

    // Articulation: note length as a fraction of the gap to the next onset; legato = glide.
    double gateSum = 0.0;
    int gateN = 0, legato = 0;
    for (size_t i = 0; i + 1 < ons.size(); ++i) {
        const int gap = ons[i + 1].start - ons[i].start;
        if (gap <= 0) continue;
        gateSum += std::min(1.0, static_cast<double>(ons[i].end - ons[i].start) / gap), ++gateN;
        if (ons[i].end >= ons[i + 1].start && ons[i].voices == 1) ++legato;
    }
    d.gate = gateN ? std::clamp(gateSum / gateN, 0.1, 1.0) : 0.8;
    d.glideProb = gateN ? std::clamp(static_cast<double>(legato) / gateN, 0.0, 0.8) : 0.1;
    d.glide = d.glideProb > 0.2 ? 0.6 : 0.3;

    // Pitch habits, on the lowest voice (the line a bass or the root of a stab follows).
    std::map<int, int> pcCount;
    int lo = 127, hi = 0;
    for (const Onset& o : ons) ++pcCount[floorModI(o.low, 12)], lo = std::min(lo, o.low), hi = std::max(hi, o.low);
    int tonic = 0, best = -1;
    for (const auto& [pc, c] : pcCount)
        if (c > best) best = c, tonic = pc;
    int steps12 = 0, octaves = 0, moves = 0, strongN = 0, strongRoot = 0;
    for (size_t i = 0; i < ons.size(); ++i) {
        if (floorModI(ons[i].step, 4) == 0 || floorModI(ons[i].step, 4) == 2) {
            ++strongN;
            if (floorModI(ons[i].low, 12) == tonic) ++strongRoot;
        }
        if (i == 0) continue;
        const int iv = std::abs(ons[i].low - ons[i - 1].low);
        if (iv == 0) continue;
        ++moves;
        if (iv <= 2) ++steps12;
        if (iv == 12) ++octaves;
    }
    d.stepwiseBias = moves ? std::clamp(static_cast<double>(steps12) / moves, 0.05, 0.95) : 0.5;
    d.octaveJump = moves ? std::clamp(static_cast<double>(octaves) / moves, 0.0, 0.8) : 0.1;
    d.rootEmphasis = strongN ? std::clamp(static_cast<double>(strongRoot) / strongN, 0.1, 0.95) : 0.6;
    // RANGE knob semantics: ~0.5 = one octave, 1.0 = two. Never learn a near-flat line
    // (that would make every new pattern the same notes); chords move by progression.
    d.range = std::clamp((hi - lo) / 24.0, 0.4, 1.0);

    // Chords: mostly multi-voice onsets -> the Chord Stabs style.
    const bool stabs = chordOnsets * 2 > static_cast<int>(ons.size());
    d.melodyStyle = stabs ? MelodyStyle::Stabs : MelodyStyle::Hook;
    d.bassStyle = BassStyle::Syncopated;
    d.chordSize = stabs ? std::clamp(static_cast<int>(std::lround(static_cast<double>(voiceSum) / ons.size())), 2, 4) : 4;
    d.chordAware = stabs;
    if (stabs) d.range = 1.0;
    d.minorProgression = {0, 3, 5, 4};
    d.majorProgression = {0, 5, 1, 4};

    // Drum guide / anchors: assume four-on-the-floor; anchor where the reference itself
    // returns to the tonic most.
    d.kick = defaultKick();
    d.snare = steps({4, 12});
    std::array<int, 16> rootAt{};
    for (const Onset& o : ons)
        if (floorModI(o.low, 12) == tonic) ++rootAt[static_cast<size_t>(floorModI(o.step, 16))];
    const int maxRoot = *std::max_element(rootAt.begin(), rootAt.end());
    for (int s = 0; s < 16; ++s) d.anchor[static_cast<size_t>(s)] = maxRoot > 0 && rootAt[static_cast<size_t>(s)] * 2 >= maxRoot;
    d.kickAvoid = 1.0;  // the measured template already says where notes go

    d.reference = notes;
    d.referenceBars = bars;
    return d;
}

double referenceSimilarity(const Pattern& p, const StyleDNA& s) {
    if (s.reference.empty() || p.notes.empty()) return 0.0;
    auto barSets = [](const std::vector<Note>& notes, int bars) {
        int lo = 127;
        for (const Note& n : notes) lo = std::min(lo, n.pitch);
        std::vector<std::set<std::pair<int, int>>> sets(static_cast<size_t>(std::max(1, bars)));
        for (const Note& n : notes) {
            const int st = static_cast<int>(std::floor(static_cast<double>(n.start) / kTicksPerStep + 0.5));
            const int b = st / 16;
            if (b >= 0 && b < static_cast<int>(sets.size())) sets[static_cast<size_t>(b)].insert({st % 16, floorModI(n.pitch - lo, 12)});
        }
        return sets;
    };
    const auto a = barSets(p.notes, p.bars);
    const auto b = barSets(s.reference, s.referenceBars);
    double best = 0.0;
    for (const auto& x : a)
        for (const auto& y : b) {
            if (x.size() + y.size() < 6) continue;  // near-empty bars say nothing
            size_t inter = 0;
            for (const auto& e : x) inter += y.count(e);
            best = std::max(best, static_cast<double>(inter) / static_cast<double>(x.size() + y.size() - inter));
        }
    return best;
}

std::string serialiseStyle(const StyleDNA& s) {
    std::ostringstream os;
    os.precision(6);
    os << "fenix_style=1\n"
       << "name=" << s.name << "\n"
       << "knobs=" << s.bpm << "," << s.swing << "," << s.gate << "," << s.density << "," << s.range << "," << s.glide << "," << s.groove << "\n"
       << "habits=" << s.rootEmphasis << "," << s.stepwiseBias << "," << s.octaveJump << "," << s.glideProb << "," << s.accentAmount << "\n"
       << "chordAware=" << (s.chordAware ? 1 : 0) << "\n"
       << "minorProg=" << joinI(s.minorProgression) << "\n"
       << "majorProg=" << joinI(s.majorProgression) << "\n"
       << "styles=" << static_cast<int>(s.bassStyle) << "," << static_cast<int>(s.melodyStyle) << "\n"
       << "bassTemplate=" << joinD(s.bassTemplate) << "\n"
       << "melodyTemplate=" << joinD(s.melodyTemplate) << "\n"
       << "kick=" << joinB(s.kick) << "\nsnare=" << joinB(s.snare) << "\nanchor=" << joinB(s.anchor) << "\n"
       << "kickAvoid=" << s.kickAvoid << "\nchordSize=" << s.chordSize << "\n"
       << "learned=" << (s.learned ? 1 : 0) << "\nreferenceBars=" << s.referenceBars << "\nreference=";
    for (size_t i = 0; i < s.reference.size(); ++i) {
        const Note& n = s.reference[i];
        os << (i ? ";" : "") << n.pitch << ":" << n.start << ":" << n.length << ":" << n.velocity;
    }
    os << "\n";
    return os.str();
}

bool parseStyle(const std::string& text, StyleDNA& out) {
    StyleDNA d;
    bool magic = false;
    try {
        for (const std::string& line : split(text, '\n')) {
            const auto eq = line.find('=');
            if (eq == std::string::npos) continue;
            const std::string key = line.substr(0, eq), v = line.substr(eq + 1);
            auto nums = [&](size_t want) {
                std::vector<double> x;
                for (const auto& t : split(v, ',')) x.push_back(std::stod(t));
                if (x.size() != want) throw std::runtime_error("bad field");
                return x;
            };
            auto bools = [&](std::array<bool, 16>& a) {
                if (v.size() != 16) throw std::runtime_error("bad mask");
                for (size_t i = 0; i < 16; ++i) a[i] = v[i] == '1';
            };
            if (key == "fenix_style") magic = true;
            else if (key == "name") d.name = v;
            else if (key == "knobs") {
                const auto x = nums(7);
                d.bpm = x[0], d.swing = x[1], d.gate = x[2], d.density = x[3], d.range = x[4], d.glide = x[5], d.groove = x[6];
            } else if (key == "habits") {
                const auto x = nums(5);
                d.rootEmphasis = x[0], d.stepwiseBias = x[1], d.octaveJump = x[2], d.glideProb = x[3], d.accentAmount = x[4];
            } else if (key == "chordAware") d.chordAware = v == "1";
            else if (key == "minorProg" || key == "majorProg") {
                const auto x = nums(4);
                auto& a = key == "minorProg" ? d.minorProgression : d.majorProgression;
                for (size_t i = 0; i < 4; ++i) a[i] = static_cast<int>(x[i]);
            } else if (key == "styles") {
                const auto x = nums(2);
                d.bassStyle = static_cast<BassStyle>(std::clamp(static_cast<int>(x[0]), 0, static_cast<int>(BassStyle::Count) - 1));
                d.melodyStyle = static_cast<MelodyStyle>(std::clamp(static_cast<int>(x[1]), 0, static_cast<int>(MelodyStyle::Count) - 1));
            } else if (key == "bassTemplate" || key == "melodyTemplate") {
                const auto x = nums(16);
                auto& a = key == "bassTemplate" ? d.bassTemplate : d.melodyTemplate;
                for (size_t i = 0; i < 16; ++i) a[i] = std::clamp(x[i], 0.0, 1.0);
            } else if (key == "kick") bools(d.kick);
            else if (key == "snare") bools(d.snare);
            else if (key == "anchor") bools(d.anchor);
            else if (key == "kickAvoid") d.kickAvoid = std::clamp(std::stod(v), 0.0, 1.0);
            else if (key == "chordSize") d.chordSize = std::clamp(std::stoi(v), 1, 6);
            else if (key == "learned") d.learned = v == "1";
            else if (key == "referenceBars") d.referenceBars = std::clamp(std::stoi(v), 0, 512);
            else if (key == "reference" && !v.empty()) {
                for (const auto& t : split(v, ';')) {
                    const auto f = split(t, ':');
                    if (f.size() != 4) throw std::runtime_error("bad note");
                    Note n;
                    n.pitch = std::clamp(std::stoi(f[0]), 0, 127), n.start = std::stoi(f[1]);
                    n.length = std::max(1, std::stoi(f[2])), n.velocity = std::clamp(std::stoi(f[3]), 1, 127);
                    d.reference.push_back(n);
                }
            }
        }
    } catch (...) {
        return false;
    }
    if (!magic) return false;
    out = d;
    return true;
}

}  // namespace fenix
