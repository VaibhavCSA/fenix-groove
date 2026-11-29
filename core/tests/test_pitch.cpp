#include <cstdio>
#include <cmath>
#include <cstdint>
#include <vector>

#include "TestFramework.h"
#include "fenix/PitchDetect.h"

using namespace fenix;

namespace {
constexpr double kSR = 44100.0;
constexpr double kPi = 3.14159265358979323846;
double hz(double midi) { return 440.0 * std::pow(2.0, (midi - 69.0) / 12.0); }

std::vector<float> tone(double f, double seconds, bool saw, double decay = 0.0) {
    std::vector<float> x(static_cast<size_t>(kSR * seconds));
    double ph = 0.0;
    for (size_t i = 0; i < x.size(); ++i) {
        const double env = std::min(1.0, i / 200.0) * std::exp(-decay * i / kSR);
        x[i] = static_cast<float>(0.6 * env * (saw ? 2.0 * ph - 1.0 : std::sin(2 * kPi * ph)));
        ph += f / kSR;
        ph -= std::floor(ph);
    }
    return x;
}

PitchResult run(const std::vector<float>& x) { return detectPitch(x.data(), static_cast<int>(x.size()), kSR); }
}  // namespace

TEST("pitch: sine A2 -> A2 (45), confident") {
    const auto r = run(tone(110.0, 1.0, false));
    CHECK(r.ok && r.note == 45 && !r.isChord);
    CHECK(std::abs(r.cents) < 3.0);
    CHECK(r.confidence > 0.8);
}

TEST("pitch: bright saw sub-bass F#1 (30) is not mistaken for its harmonics") {
    const auto r = run(tone(hz(30), 1.5, true));
    std::printf("    saw F#1 -> %s %+.1f c, conf %.2f%s\n", noteName(r.note).c_str(), r.cents, r.confidence, r.isChord ? " (chord!)" : "");
    CHECK(r.ok && r.note == 30 && !r.isChord);
}

TEST("pitch: a sample tuned +30 cents reports A4 +30") {
    const auto r = run(tone(hz(69.3), 1.0, true));
    CHECK(r.ok && r.note == 69);
    CHECK(std::abs(r.cents - 30.0) < 4.0);
}

TEST("pitch: decaying Karplus-Strong pluck C3 (48)") {
    std::vector<float> x(static_cast<size_t>(kSR * 0.8));
    const int period = static_cast<int>(std::lround(kSR / hz(48)));
    uint32_t s = 12345;
    for (int i = 0; i < period; ++i) s = s * 1664525u + 1013904223u, x[static_cast<size_t>(i)] = static_cast<float>((s >> 8) / 8388608.0 - 1.0) * 0.5f;
    for (size_t i = static_cast<size_t>(period); i < x.size(); ++i)
        x[i] = 0.996f * 0.5f * (x[i - static_cast<size_t>(period)] + x[i - static_cast<size_t>(period) + 1]);
    const auto r = run(x);
    std::printf("    pluck -> %s %+.1f c, conf %.2f\n", noteName(r.note).c_str(), r.cents, r.confidence);
    CHECK(r.ok && r.note == 48 && !r.isChord);
}

TEST("pitch: an Am7 chord stab is named and rooted on A3") {
    std::vector<float> x(static_cast<size_t>(kSR * 1.0), 0.0f);
    for (int m : {57, 60, 64, 67}) {
        const auto t = tone(hz(m), 1.0, true, 1.5);
        for (size_t i = 0; i < x.size(); ++i) x[i] += 0.25f * t[i];
    }
    const auto r = run(x);
    std::printf("    chord -> %s root %s\n", r.chordName.c_str(), noteName(r.note).c_str());
    CHECK(r.ok && r.isChord && r.chordName == "Am7" && r.note == 57);
}

TEST("pitch: a C major triad is named C") {
    std::vector<float> x(static_cast<size_t>(kSR * 1.0), 0.0f);
    for (int m : {60, 64, 67}) {
        const auto t = tone(hz(m), 1.0, false);
        for (size_t i = 0; i < x.size(); ++i) x[i] += 0.3f * t[i];
    }
    const auto r = run(x);
    CHECK(r.isChord && r.chordName == "C" && r.note % 12 == 0);
}

TEST("pitch: white noise and silence are not called pitched with confidence") {
    std::vector<float> x(static_cast<size_t>(kSR * 0.5));
    uint32_t s = 99;
    for (float& v : x) s = s * 1664525u + 1013904223u, v = static_cast<float>((s >> 8) / 8388608.0 - 1.0) * 0.5f;
    const auto r = run(x);
    CHECK(!r.ok || r.confidence < 0.4);
    std::vector<float> z(4410, 0.0f);
    CHECK(!run(z).ok);
    CHECK(noteName(60) == "C4" && noteName(57) == "A3");
}
