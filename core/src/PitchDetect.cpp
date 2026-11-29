#include "fenix/PitchDetect.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace fenix {
namespace {

constexpr double kPi = 3.14159265358979323846;

double midiOf(double hz) { return 69.0 + 12.0 * std::log2(hz / 440.0); }
double hzOf(double midi) { return 440.0 * std::pow(2.0, (midi - 69.0) / 12.0); }

struct Frame {
    double hz = 0.0, aperiodicity = 1.0;
};

// One YIN estimate on x[0 .. 2W).
Frame yin(const float* x, int W, int tauMin, int tauMax, double sr) {
    std::vector<double> d(static_cast<size_t>(tauMax + 2), 0.0);
    for (int tau = 1; tau <= tauMax + 1; ++tau) {
        double s = 0.0;
        for (int j = 0; j < W; ++j) {
            const double diff = static_cast<double>(x[j]) - x[j + tau];
            s += diff * diff;
        }
        d[static_cast<size_t>(tau)] = s;
    }
    // cumulative mean normalised difference
    std::vector<double> c(d.size(), 1.0);
    double run = 0.0;
    for (size_t tau = 1; tau < d.size(); ++tau) {
        run += d[tau];
        c[tau] = run > 0.0 ? d[tau] * static_cast<double>(tau) / run : 1.0;
    }
    int best = -1;
    for (int tau = tauMin; tau <= tauMax; ++tau)
        if (c[static_cast<size_t>(tau)] < 0.12) {
            while (tau + 1 <= tauMax && c[static_cast<size_t>(tau + 1)] < c[static_cast<size_t>(tau)]) ++tau;
            best = tau;
            break;
        }
    if (best < 0) {  // no dip under the threshold: global minimum, flagged by its aperiodicity
        best = tauMin;
        for (int tau = tauMin; tau <= tauMax; ++tau)
            if (c[static_cast<size_t>(tau)] < c[static_cast<size_t>(best)]) best = tau;
    }
    // parabolic interpolation around the dip
    double t = best;
    if (best > 1 && best < tauMax) {
        const double a = c[static_cast<size_t>(best - 1)], b = c[static_cast<size_t>(best)], e = c[static_cast<size_t>(best + 1)];
        const double den = a - 2 * b + e;
        if (std::abs(den) > 1e-12) t += std::clamp(0.5 * (a - e) / den, -1.0, 1.0);
    }
    return {sr / t, c[static_cast<size_t>(best)]};
}

// Goertzel power of x at frequency f (Hann window applied by the caller).
double goertzel(const std::vector<float>& x, double f, double sr) {
    const double w = 2.0 * kPi * f / sr, k = 2.0 * std::cos(w);
    double s1 = 0.0, s2 = 0.0;
    for (float v : x) {
        const double s0 = v + k * s1 - s2;
        s2 = s1, s1 = s0;
    }
    return s1 * s1 + s2 * s2 - k * s1 * s2;
}

double cosine(const std::array<double, 12>& a, const std::array<double, 12>& b) {
    double n = 0, x = 0, y = 0;
    for (int i = 0; i < 12; ++i) n += a[i] * b[i], x += a[i] * a[i], y += b[i] * b[i];
    return n / std::sqrt(x * y + 1e-18);
}

}  // namespace

std::string noteName(int m) {
    static const char* n[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return std::string(n[((m % 12) + 12) % 12]) + std::to_string(m / 12 - 1);
}

PitchResult detectPitch(const float* mono, int numSamples, double sr) {
    PitchResult r;
    if (mono == nullptr || numSamples < 256 || sr <= 0.0) return r;

    // Skip the attack transient: start 15 ms after the loudest sample in the first 300 ms.
    const int searchEnd = std::min(numSamples, static_cast<int>(sr * 0.3));
    int peak = 0;
    for (int i = 0; i < searchEnd; ++i)
        if (std::abs(mono[i]) > std::abs(mono[peak])) peak = i;
    if (std::abs(mono[peak]) < 1e-4f) return r;  // silence
    const int start = std::min(numSamples - 1, peak + static_cast<int>(sr * 0.015));

    // ---- YIN over up to ~1.5 s ------------------------------------------------------
    int W = 1024;
    while (W < sr * 0.046) W *= 2;  // 2048 @ 44.1k, 4096 @ 96k: tauMax = W covers 21 Hz
    const int tauMin = std::max(2, static_cast<int>(sr / 4200.0));
    const int tauMax = std::min(W, static_cast<int>(sr / 25.0));
    const int hop = W / 2;
    const int usable = std::min(numSamples - start, static_cast<int>(sr * 1.5));
    std::vector<double> notes;
    double apSum = 0.0;
    int frames = 0;
    for (int f = start; f + W + tauMax + 1 <= start + usable && frames < 24; f += hop, ++frames) {
        // skip frames that have decayed into the noise floor
        double e = 0.0;
        for (int j = 0; j < W; ++j) e += static_cast<double>(mono[f + j]) * mono[f + j];
        if (std::sqrt(e / W) < 1e-3) break;
        const Frame fr = yin(mono + f, W, tauMin, tauMax, sr);
        if (fr.aperiodicity < 0.35) notes.push_back(midiOf(fr.hz)), apSum += fr.aperiodicity;
    }
    if (frames == 0) {  // too short for a full frame: one short-window estimate
        const int w = std::max(64, (numSamples - start) / 3);
        const int tm = std::min(tauMax, w);
        if (start + w + tm + 1 <= numSamples) {
            const Frame fr = yin(mono + start, w, std::min(tauMin, tm - 1), tm, sr);
            frames = 1;
            if (fr.aperiodicity < 0.35) notes.push_back(midiOf(fr.hz)), apSum += fr.aperiodicity;
        }
    }
    double yinMidi = 0.0;
    if (!notes.empty()) {
        std::sort(notes.begin(), notes.end());
        yinMidi = notes[notes.size() / 2];
        const double good = static_cast<double>(notes.size()) / std::max(1, frames);
        r.confidence = std::clamp(good * (1.0 - apSum / notes.size() / 0.35 * 0.5), 0.0, 1.0);
    }

    // ---- chroma C2..B6 over up to ~0.75 s, Hann window ---------------------------------
    const int cn = std::min(numSamples - start, static_cast<int>(sr * 0.75));
    std::array<double, 12> chroma{};
    std::array<double, 60> bins{};
    if (cn > 512) {
        std::vector<float> seg(static_cast<size_t>(cn));
        for (int i = 0; i < cn; ++i) seg[static_cast<size_t>(i)] = mono[start + i] * static_cast<float>(0.5 - 0.5 * std::cos(2 * kPi * i / (cn - 1)));
        for (int m = 36; m < 96; ++m) {
            double best = 0.0;
            for (double sub : {-0.33, 0.0, 0.33}) best = std::max(best, goertzel(seg, hzOf(m + sub), sr));
            bins[static_cast<size_t>(m - 36)] = best;
            chroma[static_cast<size_t>(m % 12)] += std::sqrt(best);
        }
    }
    const double cmax = *std::max_element(chroma.begin(), chroma.end());

    // Would one harmonic tone at the YIN pitch explain the chroma?
    bool singleNote = false;
    if (!notes.empty() && cmax > 0.0) {
        std::array<double, 12> model{};
        const double f0 = hzOf(yinMidi);
        for (int h = 1; h <= 16; ++h) {
            const double m = midiOf(f0 * h);
            if (m < 35.5 || m > 95.5) continue;
            model[static_cast<size_t>(((static_cast<int>(std::lround(m)) % 12) + 12) % 12)] += 1.0 / h;
        }
        singleNote = cosine(model, chroma) > 0.9;
    }

    if (!singleNote && cmax > 0.0) {
        struct Q {
            const char* suffix;
            std::array<int, 4> iv;
            int n;
        };
        static const Q qs[] = {{"maj7", {0, 4, 7, 11}, 4}, {"m7", {0, 3, 7, 10}, 4}, {"7", {0, 4, 7, 10}, 4}, {"", {0, 4, 7, 0}, 3}, {"m", {0, 3, 7, 0}, 3}};
        int strong = 0;
        for (double v : chroma) strong += v > 0.35 * cmax;
        double bestScore = 0.0;
        int bestRoot = 0;
        const Q* bestQ = nullptr;
        for (int root = 0; root < 12; ++root)
            for (const Q& q : qs) {
                std::array<double, 12> t{};
                for (int i = 0; i < q.n; ++i) t[static_cast<size_t>((root + q.iv[static_cast<size_t>(i)]) % 12)] = 1.0;
                const double sc = cosine(t, chroma) - (q.n == 3 ? 0.02 : 0.0);  // prefer 7ths on ties only when present
                if (sc > bestScore) bestScore = sc, bestRoot = root, bestQ = &q;
            }
        if (strong >= 3 && bestScore > 0.8 && bestQ != nullptr) {
            static const char* n[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
            r.isChord = true;
            r.chordName = std::string(n[bestRoot]) + bestQ->suffix;
            // root octave: lowest bin of the root pitch class with real energy
            const double bmax = *std::max_element(bins.begin(), bins.end());
            int m = 36 + bestRoot;
            while (m + 12 < 96 && bins[static_cast<size_t>(m - 36)] < 0.1 * bmax) m += 12;
            r.ok = true;
            r.note = m;
            r.cents = 0.0;
            r.hz = hzOf(m);
            r.confidence = std::clamp((bestScore - 0.8) / 0.2, 0.0, 1.0) * 0.5 + 0.5;
            return r;
        }
    }

    if (notes.empty()) return r;  // unpitched
    r.ok = true;
    r.note = static_cast<int>(std::lround(yinMidi));
    r.cents = (yinMidi - r.note) * 100.0;
    r.hz = hzOf(yinMidi);
    return r;
}

}  // namespace fenix
