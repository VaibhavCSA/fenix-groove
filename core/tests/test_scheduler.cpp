// The audio-thread scheduler: every note must fire exactly once per loop,
// sample-accurately, no matter how the host slices time into blocks.
#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "TestFramework.h"
#include "fenix/Generator.h"
#include "fenix/Scheduler.h"

using namespace fenix;

namespace {
// Play `loops` passes of the pattern in blocks of `blockSize` and count events.
std::pair<int, int> play(const Pattern& p, int blockSize, double bpm, double sr, int loops, double startTick = 0.0) {
    EventList<1024> ev;
    const double tps = bpm / 60.0 * kPPQ / sr;
    const double end = startTick + static_cast<double>(p.lengthTicks()) * loops;
    int ons = 0, offs = 0;
    for (double t = startTick; t < end; t += blockSize * tps) {
        const double t1 = std::min(end, t + blockSize * tps);
        const int n = static_cast<int>(std::ceil((t1 - t) / tps));
        scheduleBlock(p.notes, p.lengthTicks(), t, t1, tps, std::max(1, n), true, ev);
        for (int i = 0; i < ev.count; ++i) {
            const auto& e = ev.ev[static_cast<size_t>(i)];
            CHECK(e.sample >= 0 && e.sample < std::max(1, n));
            (e.on ? ons : offs)++;
        }
    }
    return {ons, offs};
}
}  // namespace

TEST("scheduler: every note on/off fires exactly once per loop, for any block size") {
    GenerationParams gp;
    gp.seed = 5;
    gp.bars = 4;
    gp.humanise = 0.5;
    const Pattern p = generate(gp);
    const int n = static_cast<int>(p.notes.size());
    for (int block : {1, 17, 64, 128, 512, 1000, 4096}) {
        const auto r = play(p, block, 126.0, 48000.0, 3);
        CHECK_MSG(r.first == 3 * n, "block " << block << " ons " << r.first << " expected " << 3 * n);
        CHECK_MSG(r.second == 3 * n, "block " << block << " offs " << r.second);
    }
}

TEST("scheduler: starting mid-pattern (host locate) still fires the right notes") {
    GenerationParams gp;
    gp.seed = 9;
    gp.bars = 2;
    const Pattern p = generate(gp);
    const double start = 1.5 * kTicksPerBar;  // middle of bar 2
    // One loop's worth of time from any start point must fire every note exactly once.
    const auto r = play(p, 256, 128.0, 44100.0, 1, start);
    CHECK_MSG(r.first == static_cast<int>(p.notes.size()), "ons " << r.first << " of " << p.notes.size());
}

TEST("scheduler: note-off is ordered before a note-on at the same sample") {
    Pattern p;
    p.bars = 1;
    p.notes = {{40, 0, 24, 100}, {40, 24, 24, 100}};
    EventList<16> ev;
    scheduleBlock(p.notes, p.lengthTicks(), 20.0, 30.0, 1.0, 10, true, ev);
    CHECK(ev.count == 2);
    CHECK(!ev.ev[0].on && ev.ev[1].on);
    CHECK(ev.ev[0].sample == ev.ev[1].sample);
}

TEST("scheduler: sample positions are accurate (within one sample)") {
    Pattern p;
    p.bars = 1;
    p.notes = {{48, 96, 24, 100}};  // beat 2
    const double sr = 48000.0, bpm = 120.0, tps = bpm / 60.0 * kPPQ / sr;
    EventList<16> ev;
    scheduleBlock(p.notes, p.lengthTicks(), 0.0, 48000 * tps, tps, 48000, true, ev);
    CHECK(ev.count == 2);
    CHECK(std::abs(ev.ev[0].sample - 24000) <= 1);  // beat 2 at 120 BPM = 0.5 s
}
