// FEN!X GROOVE - generation pipeline
//
//   params --> Ctx (genre + subgenre + controls resolved into numbers)
//          --> motif RHYTHM   (rhythm stream)    which 16th steps sound, accents, slides
//          --> motif CONTOUR  (pitch stream)     a scale degree for EVERY step
//          --> PHRASE PLAN    (variation stream) establish / vary / develop / turnaround
//          --> chord following (EDM) + chromatic approach notes
//          --> TIMING         (humanise stream)  swing, humanise, gate, glide -> Notes
//
// The contour assigns a pitch to every grid step, sounding or not. That is the trick
// that lets "regenerate rhythm only" keep the melody: new onsets simply reveal
// different points of the same contour.
#include "fenix/Generator.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <vector>

#include "fenix/Random.h"

namespace fenix {

Seeds Seeds::fromMaster(uint64_t master) {
    return {deriveSeed(master, 1), deriveSeed(master, 2), deriveSeed(master, 3), deriveSeed(master, 4)};
}

const char* fillName(FillType f) {
    static const char* n[] = {"Auto", "None", "Run", "Octave Bounce", "Stutter", "Drop-out", "Approach", "Pickup"};
    return n[static_cast<int>(f)];
}

int baseRootMidi(Mode mode, int key, int octave) {
    key = floorMod(key, 12);
    int base = (mode == Mode::Bassline) ? 36 + key - (key > 5 ? 12 : 0)   // F#1 .. F2
                                        : 60 + key - (key > 6 ? 12 : 0);  // G3 .. F#4
    return base + 12 * std::clamp(octave, -2, 2);
}

namespace {

double clamp01(double x) { return x < 0.0 ? 0.0 : (x > 1.0 ? 1.0 : x); }
int iround(double x) { return static_cast<int>(std::floor(x + 0.5)); }

constexpr uint64_t kSaltChromatic = 0xC4501ull;

constexpr uint64_t kSaltStabs = 0x57AB5ull;
constexpr uint64_t kSaltOriginal = 0x0816ull;

struct Ctx {
    const GenerationParams& p;
    GenreProfile g;  // a copy: a Style DNA overrides its numbers
    const SubgenreProfile& sg;
    StylePtr dna;
    bool bass;
    BassStyle bs;
    MelodyStyle ms;
    double density, swing, complexity, glide, range;
    Scale scale;
    int rootMidi;
    int motifBars;
    int bars;
    int lo, hi;  // allowed degree range
    std::array<double, 16> prob{};

    explicit Ctx(const GenerationParams& params)
        : p(params),
          g(genreProfile(params.genre)),
          sg(subgenreProfile(params.subgenre)),
          dna(params.style ? params.style : styleForSubgenre(params.subgenre)),
          bass(params.mode == Mode::Bassline),
          scale(params.key, params.scale),
          rootMidi(baseRootMidi(params.mode, params.key, params.octave)) {
        const bool hasSub = params.subgenre != Subgenre::None;
        bs = params.bassStyle ? *params.bassStyle : (hasSub ? sg.bass : g.defaultBass);
        ms = params.melodyStyle ? *params.melodyStyle : (hasSub ? sg.melody : g.defaultMelody);
        if (dna) {
            if (!params.bassStyle) bs = dna->bassStyle;
            if (!params.melodyStyle) ms = dna->melodyStyle;
            g.rootEmphasis = dna->rootEmphasis, g.stepwiseBias = dna->stepwiseBias, g.octaveJump = dna->octaveJump;
            g.glideProb = dna->glideProb, g.accentAmount = dna->accentAmount, g.chordAware = dna->chordAware;
            g.defaultSwing = dna->swing;
        }
        density = clamp01(params.density + sg.densityBias);  // "None" row has zero biases
        complexity = clamp01(params.complexity + sg.complexityBias);
        glide = clamp01(params.glide + sg.glideBias);
        range = clamp01(params.range);
        swing = params.swing < 0.0 ? clamp01(g.defaultSwing + sg.swingBias) : clamp01(params.swing);
        bars = std::clamp(params.bars, 1, 64);

        const int n = scale.size();
        // Ranges chosen by ear: bass stays within ~1.5 octaves above F#1-F2 (sub-heavy
        // notes below that turn to mud), melodies within ~1.5 octaves so hooks stay singable.
        lo = bass ? -3 : -3;
        hi = bass ? n + 2 : n + 4;

        motifBars = 1;
        if (!bass && bars >= 2 && (ms == MelodyStyle::CallResponse || complexity >= 0.5)) motifBars = 2;
        if (bass && bs == BassStyle::Acid && bars >= 2 && complexity >= 0.7) motifBars = 2;

        // Groove: 0.5 is neutral, above pushes toward 16th syncopation, below toward straight 8ths.
        const bool explicitStyle = bass ? params.bassStyle.has_value() : params.melodyStyle.has_value();
        const auto& tpl = (dna && !explicitStyle) ? (bass ? dna->bassTemplate : dna->melodyTemplate)
                                                  : (bass ? bassTemplate(bs) : melodyTemplate(ms));
        const double gr = (clamp01(params.groove) - 0.5) * 2.0;
        static const double sync[4] = {0.10, 0.45, 0.80, 0.60};
        static const double straight[4] = {0.80, 0.10, 0.60, 0.15};
        const double densityScale = 0.3 + 1.4 * density;
        for (int s = 0; s < 16; ++s) {
            double w = tpl[s];
            if (gr > 0) w = w * (1 - 0.4 * gr) + 0.4 * gr * sync[s % 4];
            if (gr < 0) w = w * (1 + 0.4 * gr) - 0.4 * gr * straight[s % 4];
            if (dna) {
                if (bass && dna->kick[static_cast<size_t>(s)] && bs != BassStyle::Sub) w *= dna->kickAvoid;
            } else if (bass && g.kickAware && bs != BassStyle::Sub && s % 4 == 0) {
                w *= 0.25;  // leave room for the kick
            }
            prob[s] = std::min(0.98, w * densityScale);
        }
    }

    int reflect(int d) const {
        const int n = scale.size();
        while (d > hi) d -= n;
        while (d < lo) d += n;
        return std::clamp(d, lo, hi);
    }
};

struct MotifRhythm {
    std::vector<std::array<bool, 16>> on, accent, glide;
};

MotifRhythm makeRhythm(const Ctx& c, uint64_t seed) {
    Rng r(seed);
    MotifRhythm m;
    m.on.assign(c.motifBars, {});
    m.accent.assign(c.motifBars, {});
    m.glide.assign(c.motifBars, {});
    const bool acid = c.bass && c.bs == BassStyle::Acid;
    const double glideP = std::min(0.9, c.g.glideProb * c.glide * 2.0 * (acid ? 2.0 : 1.0));

    for (int mb = 0; mb < c.motifBars; ++mb) {
        bool any = false;
        for (int s = 0; s < 16; ++s) {
            // Always 3 draws per step: consumption never depends on outcomes.
            const double u = r.uniform(), ua = r.uniform(), ug = r.uniform();
            m.on[mb][s] = u < c.prob[s];
            const double accP = acid ? 0.35 : (s % 4 == 2 ? 0.6 * c.g.accentAmount : 0.12);
            m.accent[mb][s] = ua < accP;
            m.glide[mb][s] = ug < glideP;
            any = any || m.on[mb][s];
        }
        if (!any) {  // never return an empty bar
            int best = static_cast<int>(std::max_element(c.prob.begin(), c.prob.end()) - c.prob.begin());
            m.on[mb][best] = true;
        }
    }
    // Call & response: the answer echoes the call's rhythm (pitch answers it, see contour).
    if (!c.bass && c.ms == MelodyStyle::CallResponse && c.motifBars == 2) m.on[1] = m.on[0];
    return m;
}

std::vector<int> makeContour(const Ctx& c, uint64_t seed) {
    Rng r(seed);
    const int n = c.scale.size();
    const int steps = c.motifBars * 16;
    std::vector<int> deg(steps, 0);

    int fifth = c.scale.degreeOfInterval(7);
    if (fifth < 0) fifth = std::min(4, n - 1);
    const std::vector<int> triad = c.scale.triadOffsets();

    // Style-level decisions, drawn up-front (fixed count).
    const double s0 = r.uniform(), s1 = r.uniform(), s2 = r.uniform();

    const bool acid = c.bass && c.bs == BassStyle::Acid;
    const bool progressive = c.bass ? c.bs == BassStyle::Progressive : c.ms == MelodyStyle::Progressive;
    const double stepwise = c.g.stepwiseBias * (1.0 - 0.4 * c.complexity) *
                            (!c.bass && c.ms == MelodyStyle::Pluck ? 1.2 : 1.0) *
                            (!c.bass && c.ms == MelodyStyle::Lead ? 0.8 : 1.0);
    const double octJump = c.g.octaveJump * (acid ? 1.8 : 1.0) * (0.5 + c.complexity) * c.range;
    const double rootEmph = c.g.rootEmphasis * (c.bass ? 1.0 : 0.6);
    const double upBias = progressive ? 0.65 : 0.5;

    std::vector<int> arp;
    for (int t : triad) arp.push_back(t);
    arp.push_back(n);
    if (c.complexity > 0.6 && triad.size() > 1) arp.push_back(n + triad[1]);
    const int arpShape = static_cast<int>(s0 * 3.0);  // 0 up, 1 down, 2 ping-pong

    const int cellOpts[5] = {triad.size() > 1 ? triad[1] : 1, fifth, n - 1, n, 1};
    const int cell[3] = {0, cellOpts[static_cast<int>(s1 * 5)], cellOpts[static_cast<int>(s2 * 5)]};

    int cur = 0;
    for (int i = 0; i < steps; ++i) {
        const double a = r.uniform(), b = r.uniform(), cc = r.uniform(), d = r.uniform();
        const int s = i % 16;
        // Kick-aware bass rarely plays ON the kick, so the root anchors the offbeat instead.
        const bool strong = c.bass ? (c.dna ? c.dna->anchor[static_cast<size_t>(s)] : (s % 4 == 0 || (c.g.kickAware && s % 4 == 2)))
                                   : (s % 8 == 0);
        int v;
        if (c.bass && c.bs == BassStyle::Sub) {
            v = a < 0.8 ? 0 : (b < 0.6 ? fifth - n : 0);
        } else if (!c.bass && c.ms == MelodyStyle::Arpeggio) {
            const int len = static_cast<int>(arp.size());
            int k = i % len;
            if (arpShape == 1) k = len - 1 - k;
            if (arpShape == 2 && len > 1) {
                k = i % (2 * len - 2);
                if (k >= len) k = 2 * len - 2 - k;
            }
            v = arp[k];
        } else if (!c.bass && c.ms == MelodyStyle::Hypnotic) {
            v = cell[i % 3];
        } else {
            if (strong && a < rootEmph) {
                cur = (d < octJump * 0.5) ? n : 0;
            } else if (b < stepwise) {
                const int sz = (d < 0.3 * c.complexity) ? 2 : 1;
                cur += (cc < upBias) ? sz : -sz;
            } else {
                static const int leaps[6] = {2, -2, 3, -3, 4, -4};
                if (d < octJump) cur += (cc < 0.5) ? n : -n;
                else cur += leaps[std::min(5, static_cast<int>(cc * 6))];
            }
            cur = c.reflect(cur);
            v = cur;
        }
        deg[i] = v;
    }

    // Internal repetition makes hooks memorable: echo the previous beat / half-bar.
    for (int i = 0; i < steps; ++i) {
        const double u = r.uniform();
        if (c.bass) continue;
        const int lag = c.ms == MelodyStyle::Hook ? 4 : (c.ms == MelodyStyle::Motif ? 8 : 0);
        if (lag > 0 && i % 16 >= lag && u < 0.6) deg[i] = deg[i - lag];
    }

    // Call & response: bar 2 mirrors bar 1 around its first note and resolves home.
    if (!c.bass && c.ms == MelodyStyle::CallResponse && c.motifBars == 2) {
        for (int s = 0; s < 16; ++s) deg[16 + s] = c.reflect(2 * deg[0] - deg[s]);
        for (int s = 12; s < 16; ++s) deg[16 + s] = 0;
    }
    return deg;
}

struct Cell {
    bool on = false, accent = false, glide = false;
    int deg = 0;
    bool rest = false;  // deliberate silence: the previous note must stop here
};

// Genre-weighted fill choice. Order: None, Run, OctaveBounce, Stutter, DropOut, Approach, Pickup.
FillType chooseFill(const Ctx& c, double var, double u, bool light) {
    if (var <= 0.05) return FillType::None;
    if (c.p.fill != FillType::Auto) {
        if (!light || c.p.fill == FillType::None) return c.p.fill;
        // mid-phrase fills stay subtle even when the user forces a style
        return c.p.fill == FillType::Run || c.p.fill == FillType::OctaveBounce ? FillType::Approach : c.p.fill;
    }
    static const double table[3][7] = {
        {1.0, 1.0, 3.0, 3.0, 2.0, 2.0, 1.0},  // Techno: bounce + stutter, hypnotic
        {1.0, 1.5, 1.0, 2.0, 3.0, 3.0, 3.0},  // Tech House: drop-outs, approaches, pickups
        {0.5, 3.0, 3.0, 1.0, 2.0, 1.0, 2.0},  // EDM: runs + bounces build energy
    };
    double w[7];
    for (int i = 0; i < 7; ++i) w[i] = table[static_cast<int>(c.p.genre)][i];
    w[0] *= 0.5 + 2.0 * (1.0 - var);           // less variation -> more often no fill
    if (!c.bass) w[2] *= 0.4;                   // octave bounce is mostly a bass move
    if (light) w[0] *= 2.0, w[1] = 0.0, w[2] = 0.0;  // half-way fills are small gestures
    double total = 0;
    for (double x : w) total += x;
    double pick = u * total;
    for (int i = 0; i < 7; ++i) {
        if (pick < w[i]) return static_cast<FillType>(i + 1);
        pick -= w[i];
    }
    return FillType::None;
}

int fillLength(FillType f, double var, double u, bool light) {
    int L = 0;
    switch (f) {
        case FillType::Run:
        case FillType::OctaveBounce: L = (var > 0.5 || u < 0.4) ? 8 : 4; break;
        case FillType::Stutter: L = 2 + static_cast<int>(u * 3.0); break;  // 2..4
        case FillType::DropOut: L = u < 0.5 ? 4 : 8; break;
        case FillType::Approach: L = u < 0.5 ? 1 : 2; break;
        case FillType::Pickup: L = 2; break;
        default: L = 0; break;
    }
    return light ? std::max(L > 0 ? 1 : 0, L / 2) : L;
}

void applyFill(Cell bar[16], FillType f, int L, double dir, bool bass, int n, int fifth) {
    if (L <= 0) return;
    const int from = 16 - L;
    switch (f) {
        case FillType::Run: {
            const bool up = bass ? dir < 0.35 : dir < 0.5;
            if (up) L = std::min(L, bass ? 4 : n);
            for (int k = 0; k < L; ++k) {
                Cell& x = bar[16 - L + k];
                x = {true, k == 0, false, up ? (k - L) : (L - k)};  // lands one step from the root
            }
            break;
        }
        case FillType::OctaveBounce:
            for (int k = 0; k < L; ++k) {
                const bool high = ((k + (dir < 0.5 ? 1 : 0)) % 2) == 1;
                bar[from + k] = {true, high, false, high ? n : 0};
            }
            break;
        case FillType::Stutter: {
            int d = 0;
            for (int s = from - 1; s >= 0; --s)
                if (bar[s].on) {
                    d = bar[s].deg;
                    break;
                }
            for (int k = 0; k < L; ++k) bar[from + k] = {true, k == L - 1, false, d};
            break;
        }
        case FillType::DropOut:
            for (int s = from; s < 16; ++s) bar[s].on = false, bar[s].rest = true;
            if (L == 8 && dir < 0.5) bar[15] = {true, true, false, -1};  // lone pickup after the gap
            break;
        case FillType::Approach: {
            const int side = dir < 0.5 ? -1 : 1;
            for (int s = from; s < 16; ++s) bar[s].on = false;
            if (L == 2) bar[14] = {true, false, false, 2 * side};
            bar[15] = {true, true, false, side};
            break;
        }
        case FillType::Pickup:
            bar[14] = {true, false, false, fifth - n};
            bar[15] = {true, true, false, -1};
            break;
        default: break;
    }
}

int nearestChordTone(int deg, int chordRoot, int n) {
    static const int offs[3] = {0, 2, 4};
    int best = deg, bestDist = 1 << 20;
    for (int o : offs)
        for (int oct = -3; oct <= 3; ++oct) {
            const int cand = chordRoot + o + oct * n;
            const int dist = std::abs(cand - deg);
            if (dist < bestDist || (dist == bestDist && cand < best)) best = cand, bestDist = dist;
        }
    return best;
}

// Chord Stabs: every onset becomes a diatonic 7th chord (rootless 9th voicing at high
// complexity) on the bar's chord root, voiced in a one-octave window around the root so
// consecutive chords move smoothly. Applied after timing, so rhythm logic is untouched.
// Chord progressions (scale degrees per bar) for chord-led melodies. Drawn from the pitch
// stream, so GENERATE / PITCH ONLY give new chords; a style's own progression is the
// favourite (weight 3 of 11).
std::array<int, 4> pickProgression(const Ctx& c, uint64_t pitchSeed, const std::array<int, 4>& own) {
    static const std::array<std::array<int, 4>, 8> minorBank{{{0, 3, 5, 4}, {0, 5, 3, 4}, {0, 5, 2, 6}, {0, 3, 6, 5},
                                                              {0, 6, 5, 4}, {0, 2, 3, 4}, {0, 3, 0, 4}, {5, 6, 0, 0}}};
    static const std::array<std::array<int, 4>, 8> majorBank{{{0, 5, 1, 4}, {0, 4, 5, 3}, {0, 3, 4, 4}, {0, 5, 3, 4},
                                                              {0, 1, 3, 4}, {0, 3, 5, 4}, {5, 3, 0, 4}, {0, 2, 3, 1}}};
    Rng r(deriveSeed(pitchSeed, kSaltStabs));
    const auto& bank = c.scale.isMinorFlavoured() ? minorBank : majorBank;
    const bool hasOwn = own != std::array<int, 4>{0, 0, 0, 0};
    const int pick = static_cast<int>(r.uniform() * (hasOwn ? 11.0 : 8.0));
    return (hasOwn && pick >= 8) ? own : bank[static_cast<size_t>(std::min(pick, 7))];
}

void expandStabs(Pattern& out, const Ctx& c, const std::array<int, 4>& chordProg, const Seeds& seeds) {
    const int n = c.scale.size();
    const std::array<int, 4> prog = n == 7 ? chordProg : std::array<int, 4>{0, 0, 0, 0};
    (void)seeds;
    const int voices = std::clamp(c.dna ? c.dna->chordSize : (c.complexity < 0.3 ? 3 : 4), 2, 4);
    const bool rootless9 = c.complexity > 0.65 && voices == 4 && n == 7;
    std::vector<Note> notes;
    for (const Note& top : out.notes) {
        const int cr = prog[static_cast<size_t>((top.step / 16) % 4)];
        // Voice the chord so its TOP note is the chord tone nearest the generated melody
        // note: the melody (different every seed) becomes the stab's top line.
        std::vector<int> tones;  // pitch classes of the chord, as pitches near the melody
        for (int v = 0; v < voices; ++v) tones.push_back(c.scale.degreeToPitch(cr + (rootless9 ? 2 + 2 * v : 2 * v), c.rootMidi));
        int topPitch = tones[0], bestDist = 1 << 20;
        for (int t : tones)
            for (int o = -36; o <= 36; o += 12)
                if (std::abs(t + o - top.pitch) < bestDist) bestDist = std::abs(t + o - top.pitch), topPitch = t + o;
        std::vector<int> chord{topPitch};
        for (int t : tones) {  // every other chord tone, just below the top (close voicing)
            if (floorMod(t - topPitch, 12) == 0) continue;
            int x = topPitch - floorMod(topPitch - t, 12);
            chord.push_back(x);
        }
        int lowest = *std::min_element(chord.begin(), chord.end());
        int shift = 0;  // keep stabs in a mid register around the root
        while (lowest + shift < c.rootMidi - 5) shift += 12;
        while (topPitch + shift > c.rootMidi + 21) shift -= 12;
        for (size_t v = 0; v < chord.size(); ++v) {
            Note x = top;
            x.pitch = std::clamp(chord[v] + shift, 0, 127);
            x.velocity = std::clamp(top.velocity - (v == 0 ? 0 : 6), 1, 127);
            x.glide = false;
            notes.push_back(x);
        }
    }
    std::stable_sort(notes.begin(), notes.end(), [](const Note& a, const Note& b) { return a.start != b.start ? a.start < b.start : a.pitch < b.pitch; });
    notes.erase(std::unique(notes.begin(), notes.end(), [](const Note& a, const Note& b) { return a.start == b.start && a.pitch == b.pitch; }),
                notes.end());
    out.notes = std::move(notes);
}

Pattern buildPattern(const Ctx& c, const Seeds& seeds) {
    const MotifRhythm mr = makeRhythm(c, seeds.rhythm);
    const std::vector<int> contour = makeContour(c, seeds.pitch);
    Rng vr(seeds.variation);

    const int bars = c.bars;
    const int n = c.scale.size();
    const double var = clamp01(c.p.variation);
    int fifth = c.scale.degreeOfInterval(7);
    if (fifth < 0) fifth = std::min(4, n - 1);
    const int fourth = std::max(1, c.scale.degreeOfInterval(5));

    double secA[4], secB[4], fd[6];
    for (int k = 0; k < 4; ++k) secA[k] = vr.uniform(), secB[k] = vr.uniform();
    for (double& x : fd) x = vr.uniform();

    // Phrase endings: one at the end, a lighter one half-way through 8+ bar patterns.
    const FillType endFill = bars >= 2 ? chooseFill(c, var, fd[0], false) : FillType::None;
    const int endLen = fillLength(endFill, var, fd[1], false);
    const FillType midFill = bars >= 8 ? chooseFill(c, var, fd[3], true) : FillType::None;
    const int midLen = fillLength(midFill, var, fd[4], true);
    const int midBar = bars / 2 - 1;

    // EDM chord following: i-VI-III-VII (minor) or I-V-vi-IV (major), voiced near the root.
    std::array<int, 4> prog{0, 0, 0, 0};
    if (c.g.chordAware && n == 7) {
        if (c.dna) prog = c.scale.isMinorFlavoured() ? c.dna->minorProgression : c.dna->majorProgression;
        else prog = c.scale.isMinorFlavoured() ? std::array<int, 4>{0, -2, 2, -1} : std::array<int, 4>{0, -3, -2, 3};
    }
    // Chord-led melodies (stabs, or a style with chords) draw their progression per seed.
    // Bass lines and plain genre melodies keep the fixed one (golden hashes unchanged).
    if (!c.bass && n == 7 && (c.ms == MelodyStyle::Stabs || (c.dna && c.g.chordAware))) prog = pickProgression(c, seeds.pitch, prog);

    std::vector<Cell> grid(static_cast<size_t>(bars) * 16);

    for (int b = 0; b < bars; ++b) {
        const int section = bars >= 4 ? (b * 4) / bars : (bars == 2 && b == 1 ? 3 : 0);
        const int secStart = bars >= 4 ? (section * bars + 3) / 4 : b;
        const int secLen = bars >= 4 ? std::max(1, bars / 4) : 1;
        const int mb = b % c.motifBars;
        const bool lastBar = (b == bars - 1);

        double tog[16], pd[16], pdir[16];
        for (int s = 0; s < 16; ++s) tog[s] = vr.uniform(), pd[s] = vr.uniform(), pdir[s] = vr.uniform();

        Cell bar[16];
        for (int s = 0; s < 16; ++s)
            bar[s] = {mr.on[mb][s], mr.accent[mb][s], mr.glide[mb][s], contour[mb * 16 + s]};

        // 1) Rhythmic variation (sections 2-4; section 1 always states the motif cleanly).
        if (section >= 1) {
            double rate = section == 1 ? (b % 2 == 1 ? 0.30 : 0.12) : (section == 2 ? 0.18 : 0.12);
            rate *= var;
            bool any = false;
            for (int s = 0; s < 16; ++s) {
                if (tog[s] < rate && (bar[s].on || c.prob[s] >= 0.12)) bar[s].on = !bar[s].on;
                any = any || bar[s].on;
            }
            if (!any) bar[0].on = true;
        }

        // 2) Melodic development (section 3): shift the motif + neighbour-note ornaments.
        if (section == 2 && !c.g.chordAware) {
            const int opts[4] = {c.bass ? n : 2, fifth, c.bass ? fourth : n, c.bass ? 0 : -2};
            const int shift = secB[2] < var ? opts[std::min(3, static_cast<int>(secA[2] * 4))] : 0;
            const bool secondHalf = (b - secStart) >= secLen / 2;
            for (int s = 0; s < 16; ++s) {
                int d = bar[s].deg;
                if (secondHalf || secLen == 1) d += shift;
                if (pd[s] < 0.2 * var) d += pdir[s] < 0.5 ? -1 : 1;
                bar[s].deg = c.reflect(d);
            }
        }

        // 3) Chord following.
        if (c.g.chordAware) {
            const int cr = prog[b % 4];
            for (int s = 0; s < 16; ++s) {
                if (c.bass) bar[s].deg = c.reflect(bar[s].deg + cr);
                else if (s % 4 == 0 && n == 7) bar[s].deg = c.reflect(nearestChordTone(bar[s].deg, cr, n));
            }
        }

        // 4) Phrase-ending fills.
        if (lastBar) applyFill(bar, endFill, endLen, fd[2], c.bass, n, fifth);
        else if (bars >= 8 && b == midBar) applyFill(bar, midFill, midLen, fd[5], c.bass, n, fifth);

        for (int s = 0; s < 16; ++s) grid[static_cast<size_t>(b) * 16 + s] = bar[s];
    }

    // Pitches
    std::vector<int> pitch(grid.size());
    for (size_t i = 0; i < grid.size(); ++i)
        pitch[i] = std::clamp(c.scale.degreeToPitch(grid[i].deg, c.rootMidi), 0, 127);

    // Chromatic approach notes: a half-step lead-in to a note a whole tone away.
    Rng chrom(deriveSeed(seeds.pitch, kSaltChromatic));
    for (size_t i = 0; i < grid.size(); ++i) {
        const double u = chrom.uniform();
        if (!c.p.allowChromatic || !grid[i].on || i % 4 == 0) continue;
        size_t j = i + 1;
        while (j < grid.size() && !grid[j].on) ++j;
        if (j >= grid.size()) continue;
        if (std::abs(pitch[j] - pitch[i]) == 2 && u < 0.15 + 0.35 * c.complexity)
            pitch[i] += pitch[j] > pitch[i] ? 1 : -1;
    }

    // Timing, dynamics, articulation
    Rng hr(seeds.humanise);
    const double h = clamp01(c.p.humanise);
    const int swingTicks = iround(c.swing * 10.0);  // max ~ a 60% shuffle on the 16ths
    const int baseVel = 40 + iround(87.0 * clamp01(c.p.velocity));

    Pattern out;
    out.bars = bars;
    out.bpm = c.p.bpm;
    out.seeds = seeds;
    out.endFill = static_cast<int>(endFill);
    out.midFill = static_cast<int>(midFill);
    for (size_t i = 0; i < grid.size(); ++i) {
        const double ht = hr.uniform(), hv = hr.uniform();
        if (!grid[i].on) continue;
        const int s = static_cast<int>(i % 16);
        int start = static_cast<int>(i) * kTicksPerStep + (s % 2 == 1 ? swingTicks : 0);
        start = std::max(0, start + iround((ht - 0.5) * 2.0 * h * 5.0));
        int vel = baseVel + (grid[i].accent ? iround(14.0 * c.g.accentAmount) : 0);
        vel += iround((hv - 0.5) * 2.0 * h * 18.0);
        Note nt;
        nt.pitch = pitch[i];
        nt.start = start;
        nt.velocity = std::clamp(vel, 1, 127);
        nt.glide = grid[i].glide;
        nt.step = static_cast<int>(i);
        out.notes.push_back(nt);
    }

    const bool isSub = c.bass && c.bs == BassStyle::Sub;
    const double gate = isSub ? std::max(0.9, c.p.gate) : std::clamp(c.p.gate, 0.05, 1.0);
    for (size_t k = 0; k < out.notes.size(); ++k) {
        Note& nt = out.notes[k];
        const bool hasNext = k + 1 < out.notes.size();
        const int nextStart = hasNext ? out.notes[k + 1].start : out.lengthTicks();
        int gap = std::max(1, nextStart - nt.start);
        // A deliberate rest (drop-out) cuts the note off so the gap is really silent.
        const size_t nextStep = hasNext ? static_cast<size_t>(out.notes[k + 1].step) : grid.size();
        for (size_t st = static_cast<size_t>(nt.step) + 1; st < nextStep && st < grid.size(); ++st)
            if (grid[st].rest) {
                gap = std::max(1, static_cast<int>(st) * kTicksPerStep - nt.start);
                break;
            }
        const bool adjacent = hasNext && out.notes[k + 1].step == nt.step + 1;
        if (nt.glide && adjacent && c.glide > 0.0) {
            nt.length = gap;  // legato: sampler/synth slides when notes touch
        } else {
            nt.glide = false;
            nt.length = std::clamp(iround(gap * gate), std::min(6, gap), gap);
        }
    }
    if (!c.bass && c.ms == MelodyStyle::Stabs) expandStabs(out, c, prog, seeds);
    return out;
}

// RANGE knob: squeeze every pitch into a window of scale degrees around the root.
// Applied after generation, so the rhythm (and every random draw) is identical at any
// setting - turning RANGE only changes pitches. 1.0 is a no-op (keeps golden hashes).
void applyRange(Pattern& p, const Ctx& c) {
    if (c.range >= 1.0) return;
    const int n = c.scale.size();
    const int span = iround(c.range * (c.hi - c.lo));  // window width in scale degrees
    const int wLo = std::max(c.lo, -(span / 3));        // a little room below the root, more above
    const int wHi = wLo + span;
    if (!c.bass && c.ms == MelodyStyle::Stabs) {
        // Chords: RANGE limits where the chord's lowest voice goes; the whole chord moves
        // with it by scale steps, so the voicing (and the key) is kept. RANGE 0 = every
        // chord sits on the root.
        for (size_t i = 0; i < p.notes.size();) {
            size_t j = i;
            int low = p.notes[i].pitch;
            while (j < p.notes.size() && p.notes[j].start == p.notes[i].start) low = std::min(low, p.notes[j].pitch), ++j;
            const int d = c.scale.pitchToDegree(low, c.rootMidi);
            int t = d;
            if (span >= n) {
                while (t > wHi) t -= n;
                while (t < wLo) t += n;
            }
            t = std::clamp(t, wLo, wHi);
            for (size_t k = i; k < j; ++k)
                p.notes[k].pitch = std::clamp(c.scale.degreeToPitch(c.scale.pitchToDegree(p.notes[k].pitch, c.rootMidi) + (t - d), c.rootMidi), 0, 127);
            i = j;
        }
        return;
    }
    for (Note& note : p.notes) {
        int d = c.scale.pitchToDegree(note.pitch, c.rootMidi);
        if (span >= n) {  // wide enough to keep the note name: fold by octaves
            while (d > wHi) d -= n;
            while (d < wLo) d += n;
        }
        d = std::clamp(d, wLo, wHi);  // narrower: snap to the nearest note in the window
        note.pitch = std::clamp(c.scale.degreeToPitch(d, c.rootMidi), 0, 127);
    }
    // Repeated same-pitch notes shouldn't glide into each other.
    for (size_t i = 0; i + 1 < p.notes.size(); ++i)
        if (p.notes[i].pitch == p.notes[i + 1].pitch) p.notes[i].glide = false;
    // A squeezed chord can collapse onto one pitch: keep one copy.
    std::stable_sort(p.notes.begin(), p.notes.end(), [](const Note& a, const Note& b) { return a.start != b.start ? a.start < b.start : a.pitch < b.pitch; });
    p.notes.erase(std::unique(p.notes.begin(), p.notes.end(), [](const Note& a, const Note& b) { return a.start == b.start && a.pitch == b.pitch; }),
                  p.notes.end());
}

}  // namespace

Pattern generateWithSeeds(const GenerationParams& params, const Seeds& seeds) {
    Ctx c(params);
    Pattern p = buildPattern(c, seeds);
    applyRange(p, c);
    // Learned styles: take the feel, never the notes. If any bar comes out too close to a
    // reference bar, re-draw (new pitch, then rhythm seeds) and loosen the learned rhythm a
    // little more each time, so even a one-bar loop reference can't be reproduced.
    if (c.dna && !c.dna->reference.empty()) {
        double sim = referenceSimilarity(p, *c.dna);
        Pattern best = p;
        double bestSim = sim;
        const auto learnedProb = c.prob;
        for (int attempt = 1; attempt <= 12 && sim > kMaxReferenceSimilarity; ++attempt) {
            Seeds s = seeds;
            s.pitch = deriveSeed(seeds.pitch, kSaltOriginal + static_cast<uint64_t>(attempt));
            if (attempt > 2) {
                s.rhythm = deriveSeed(seeds.rhythm, kSaltOriginal + static_cast<uint64_t>(attempt));
                const double loosen = std::min(0.7, 0.12 * (attempt - 2));
                for (size_t i = 0; i < c.prob.size(); ++i) c.prob[i] = learnedProb[i] * (1.0 - loosen) + 0.5 * loosen;
            }
            p = buildPattern(c, s);
            applyRange(p, c);
            sim = referenceSimilarity(p, *c.dna);
            if (sim < bestSim) best = p, bestSim = sim;
        }
        p = std::move(best);
    }
    return p;
}

Pattern generate(const GenerationParams& params) { return generateWithSeeds(params, Seeds::fromMaster(params.seed)); }

Pattern regenerateRhythm(const GenerationParams& params, const Pattern& current, uint64_t newSeed, const LockSet& locks) {
    Seeds s = current.seeds;
    s.rhythm = deriveSeed(newSeed, 1);
    return applyLocks(generateWithSeeds(params, s), current, locks);
}

Pattern regeneratePitch(const GenerationParams& params, const Pattern& current, uint64_t newSeed, const LockSet& locks) {
    Seeds s = current.seeds;
    s.pitch = deriveSeed(newSeed, 2);
    return applyLocks(generateWithSeeds(params, s), current, locks);
}

Pattern generateVariation(const GenerationParams& params, const Pattern& current, uint64_t newSeed, const LockSet& locks) {
    Seeds s = current.seeds;
    s.variation = deriveSeed(newSeed, 3);
    return applyLocks(generateWithSeeds(params, s), current, locks);
}

Pattern applyLocks(Pattern fresh, const Pattern& previous, const LockSet& locks) {
    std::vector<Note> kept;
    for (const Note& n : previous.notes)
        if (n.locked || locks.bars.count(noteBar(n))) kept.push_back(n);
    if (kept.empty()) return fresh;

    std::vector<Note> out = kept;
    for (const Note& n : fresh.notes) {
        if (locks.bars.count(noteBar(n))) continue;
        bool overlaps = false;
        for (const Note& k : kept)
            if (n.start < k.start + k.length && k.start < n.start + n.length) overlaps = true;
        if (!overlaps) out.push_back(n);
    }
    std::sort(out.begin(), out.end(), [](const Note& a, const Note& b) { return a.start < b.start; });
    for (size_t i = 0; i + 1 < out.size(); ++i)  // keep it monophonic
        if (out[i].start + out[i].length > out[i + 1].start)
            out[i].length = std::max(1, out[i + 1].start - out[i].start);
    fresh.notes = std::move(out);
    return fresh;
}

Pattern changeKey(const Pattern& p, const Scale& from, int fromRootMidi, const Scale& to, int toRootMidi) {
    Pattern out = p;
    const int n1 = from.size(), n2 = to.size();
    for (Note& nt : out.notes) {
        const int d = from.pitchToDegree(nt.pitch, fromRootMidi);
        const int chromaticOffset = nt.pitch - from.degreeToPitch(d, fromRootMidi);
        const int oct = floorDiv(d, n1);
        const int idx = d - oct * n1;
        const int idx2 = (idx * n2) / n1;  // proportional degree mapping between scale sizes
        nt.pitch = std::clamp(to.degreeToPitch(oct * n2 + idx2, toRootMidi) + chromaticOffset, 0, 127);
    }
    return out;
}

Pattern transposeDegrees(const Pattern& p, const Scale& scale, int rootMidi, int degrees) {
    Pattern out = p;
    for (Note& nt : out.notes) {
        const int d = scale.pitchToDegree(nt.pitch, rootMidi);
        const int off = nt.pitch - scale.degreeToPitch(d, rootMidi);
        nt.pitch = std::clamp(scale.degreeToPitch(d + degrees, rootMidi) + off, 0, 127);
    }
    return out;
}

}  // namespace fenix
