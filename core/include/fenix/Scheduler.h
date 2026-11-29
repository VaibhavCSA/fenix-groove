// Turns a looping pattern into sample-accurate note events for one audio block.
// Pure C++ (no JUCE) so it is unit-tested in core/tests (test_scheduler.cpp).
#pragma once

#include <array>
#include <cmath>
#include <vector>

#include "fenix/Pattern.h"

namespace fenix {

struct SchedEvent {
    int sample = 0;
    bool on = false;
    int pitch = 0;
    int velocity = 0;
    bool glide = false;
};

template <size_t N>
struct EventList {
    std::array<SchedEvent, N> ev{};
    int count = 0;

    void clear() { count = 0; }
    void add(const SchedEvent& e) {
        if (count < static_cast<int>(N)) ev[static_cast<size_t>(count++)] = e;
    }
    // Order by time; at equal time note-offs come first so a re-trigger is not cut off.
    void sort() {
        for (int i = 1; i < count; ++i) {
            SchedEvent x = ev[static_cast<size_t>(i)];
            int j = i - 1;
            while (j >= 0 && before(x, ev[static_cast<size_t>(j)])) {
                ev[static_cast<size_t>(j + 1)] = ev[static_cast<size_t>(j)];
                --j;
            }
            ev[static_cast<size_t>(j + 1)] = x;
        }
    }

private:
    static bool before(const SchedEvent& a, const SchedEvent& b) {
        if (a.sample != b.sample) return a.sample < b.sample;
        return !a.on && b.on;
    }
};

// Collect events with tick in [t0, t1). `loop` repeats the pattern every loopLen ticks.
template <size_t N>
void scheduleBlock(const std::vector<Note>& notes, int loopLen, double t0, double t1, double ticksPerSample,
                   int numSamples, bool loop, EventList<N>& out) {
    out.clear();
    if (loopLen <= 0 || ticksPerSample <= 0.0 || t1 <= t0) return;
    const long long k0 = loop ? static_cast<long long>(std::floor(t0 / loopLen)) : 0;
    const long long k1 = loop ? static_cast<long long>(std::floor(t1 / loopLen)) : 0;
    auto toSample = [&](double tick) {
        const int s = static_cast<int>((tick - t0) / ticksPerSample);
        return s < 0 ? 0 : (s >= numSamples ? numSamples - 1 : s);
    };
    for (long long k = k0; k <= k1; ++k) {
        const double base = static_cast<double>(k) * loopLen;
        for (const Note& n : notes) {
            const double on = base + n.start;
            const double off = base + n.start + n.length;
            if (on >= t0 && on < t1) out.add({toSample(on), true, n.pitch, n.velocity, n.glide});
            if (off >= t0 && off < t1) out.add({toSample(off), false, n.pitch, 0, n.glide});
        }
    }
    out.sort();
}

}  // namespace fenix
