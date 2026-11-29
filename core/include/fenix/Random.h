// FEN!X GROOVE - deterministic random numbers.
//
// Why not std::mt19937 + std::uniform_int_distribution?
// The engines are portable, but the *distributions* are implementation-defined:
// MSVC, libstdc++ and libc++ can return different numbers for the same seed.
// The spec requires "Seed - reproduce generated patterns", and a producer who shares
// a seed between a Windows and a Mac machine must get the same groove. So we use
// SplitMix64 + xoshiro256** and our own integer/real mapping, which give bit-identical
// results on every compiler. A golden-hash unit test enforces this in CI.
#pragma once

#include <cstdint>

namespace fenix {

class Rng {
public:
    explicit Rng(uint64_t seed) {
        uint64_t x = seed;
        for (auto& s : s_) s = splitmix(x);
    }

    static uint64_t splitmix(uint64_t& x) {
        uint64_t z = (x += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }

    uint64_t next() {
        const uint64_t result = rotl(s_[1] * 5, 7) * 9;
        const uint64_t t = s_[1] << 17;
        s_[2] ^= s_[0];
        s_[3] ^= s_[1];
        s_[1] ^= s_[2];
        s_[0] ^= s_[3];
        s_[2] ^= t;
        s_[3] = rotl(s_[3], 45);
        return result;
    }

    // [0, 1) with 53 bits of precision - exact and identical on every IEEE-754 platform.
    double uniform() { return static_cast<double>(next() >> 11) * (1.0 / 9007199254740992.0); }

    // Inclusive integer range, using a multiply-shift (no modulo bias for small spans).
    int range(int lo, int hi) {
        const uint64_t span = static_cast<uint64_t>(hi - lo + 1);
        return lo + static_cast<int>(((next() >> 32) * span) >> 32);
    }

    bool chance(double p) { return uniform() < p; }

private:
    static uint64_t rotl(uint64_t x, int k) { return (x << k) | (x >> (64 - k)); }
    uint64_t s_[4];
};

// Derive an independent sub-stream seed from a master seed.
inline uint64_t deriveSeed(uint64_t seed, uint64_t salt) {
    uint64_t x = seed ^ (salt * 0xD1B54A32D192ED03ull);
    return Rng::splitmix(x);
}

}  // namespace fenix
