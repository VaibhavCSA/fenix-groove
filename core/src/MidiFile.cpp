#include "fenix/MidiFile.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>

namespace fenix {
namespace {

void put32(std::vector<uint8_t>& v, uint32_t x) {
    for (int s = 24; s >= 0; s -= 8) v.push_back(static_cast<uint8_t>((x >> s) & 0xFF));
}
void put16(std::vector<uint8_t>& v, uint16_t x) {
    v.push_back(static_cast<uint8_t>(x >> 8));
    v.push_back(static_cast<uint8_t>(x & 0xFF));
}
void putVlq(std::vector<uint8_t>& v, uint32_t x) {
    uint8_t buf[5];
    int n = 0;
    buf[n++] = x & 0x7F;
    while ((x >>= 7) != 0) buf[n++] = static_cast<uint8_t>((x & 0x7F) | 0x80);
    while (n > 0) v.push_back(buf[--n]);
}

struct Ev {
    int tick;
    int order;  // 0 = note-off first at equal ticks, so re-triggered notes don't get cut
    std::vector<uint8_t> data;
};

}  // namespace

std::vector<uint8_t> toMidiBytes(const Pattern& p, const std::string& trackName) {
    std::vector<Ev> evs;
    for (const Note& n : p.notes) {
        const uint8_t pitch = static_cast<uint8_t>(std::clamp(n.pitch, 0, 127));
        const uint8_t vel = static_cast<uint8_t>(std::clamp(n.velocity, 1, 127));
        evs.push_back({n.start, 1, {0x90, pitch, vel}});
        evs.push_back({n.start + std::max(1, n.length), 0, {0x80, pitch, 0}});
    }
    std::stable_sort(evs.begin(), evs.end(),
                     [](const Ev& a, const Ev& b) { return a.tick != b.tick ? a.tick < b.tick : a.order < b.order; });

    std::vector<uint8_t> trk;
    // Track name
    putVlq(trk, 0);
    trk.insert(trk.end(), {0xFF, 0x03});
    putVlq(trk, static_cast<uint32_t>(trackName.size()));
    trk.insert(trk.end(), trackName.begin(), trackName.end());
    // Tempo
    const double bpm = p.bpm > 0 ? p.bpm : 120.0;
    const uint32_t uspq = static_cast<uint32_t>(std::lround(60000000.0 / bpm));
    putVlq(trk, 0);
    trk.insert(trk.end(), {0xFF, 0x51, 0x03, static_cast<uint8_t>(uspq >> 16), static_cast<uint8_t>(uspq >> 8),
                           static_cast<uint8_t>(uspq)});
    // Time signature 4/4
    putVlq(trk, 0);
    trk.insert(trk.end(), {0xFF, 0x58, 0x04, 0x04, 0x02, 0x18, 0x08});

    int last = 0;
    for (const Ev& e : evs) {
        putVlq(trk, static_cast<uint32_t>(e.tick - last));
        trk.insert(trk.end(), e.data.begin(), e.data.end());
        last = e.tick;
    }
    // End of track exactly at the pattern end so DAW clips loop cleanly.
    putVlq(trk, static_cast<uint32_t>(std::max(0, p.lengthTicks() - last)));
    trk.insert(trk.end(), {0xFF, 0x2F, 0x00});

    std::vector<uint8_t> out = {'M', 'T', 'h', 'd'};
    put32(out, 6);
    put16(out, 0);  // format 0
    put16(out, 1);  // one track
    put16(out, kPPQ);
    out.insert(out.end(), {'M', 'T', 'r', 'k'});
    put32(out, static_cast<uint32_t>(trk.size()));
    out.insert(out.end(), trk.begin(), trk.end());
    return out;
}

bool writeMidiFile(const Pattern& p, const std::string& path, const std::string& trackName) {
    const auto bytes = toMidiBytes(p, trackName);
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return static_cast<bool>(f);
}

MidiImport parseMidi(const std::vector<uint8_t>& b) {
    MidiImport r;
    size_t pos = 0;
    auto need = [&](size_t n) { return pos + n <= b.size(); };
    auto rd32 = [&]() {
        uint32_t x = (uint32_t(b[pos]) << 24) | (uint32_t(b[pos + 1]) << 16) | (uint32_t(b[pos + 2]) << 8) | b[pos + 3];
        pos += 4;
        return x;
    };
    auto rd16 = [&]() {
        uint16_t x = static_cast<uint16_t>((b[pos] << 8) | b[pos + 1]);
        pos += 2;
        return x;
    };
    if (!need(14) || std::string(b.begin(), b.begin() + 4) != "MThd") {
        r.error = "not a MIDI file";
        return r;
    }
    pos = 4;
    const uint32_t hlen = rd32();
    rd16();  // format
    const int ntrks = rd16();
    r.ppq = rd16();
    pos = 8 + hlen;
    bool tempoSet = false;

    for (int t = 0; t < ntrks; ++t) {
        if (!need(8) || std::string(b.begin() + pos, b.begin() + pos + 4) != "MTrk") {
            r.error = "bad track header";
            return r;
        }
        pos += 4;
        const size_t end = pos + rd32();
        if (end > b.size()) {
            r.error = "truncated track";
            return r;
        }
        int tick = 0;
        uint8_t status = 0;
        std::map<int, std::vector<Note>> open;  // pitch -> stack
        auto vlq = [&]() {
            uint32_t v = 0;
            uint8_t c;
            do {
                c = b[pos++];
                v = (v << 7) | (c & 0x7F);
            } while ((c & 0x80) && pos < end);
            return v;
        };
        while (pos < end) {
            tick += static_cast<int>(vlq());
            uint8_t c = b[pos];
            if (c & 0x80) {
                status = c;
                ++pos;
            }
            if (status == 0xFF) {
                const uint8_t type = b[pos++];
                const uint32_t len = vlq();
                if (type == 0x51 && len == 3 && !tempoSet) {
                    const uint32_t us = (uint32_t(b[pos]) << 16) | (uint32_t(b[pos + 1]) << 8) | b[pos + 2];
                    r.bpm = 60000000.0 / us;
                    tempoSet = true;
                }
                pos += len;
            } else if (status == 0xF0 || status == 0xF7) {
                pos += vlq();
            } else {
                const uint8_t hi = status & 0xF0;
                const int dataLen = (hi == 0xC0 || hi == 0xD0) ? 1 : 2;
                const uint8_t d1 = b[pos], d2 = dataLen == 2 ? b[pos + 1] : 0;
                pos += dataLen;
                if (hi == 0x90 && d2 > 0) {
                    Note n;
                    n.pitch = d1;
                    n.velocity = d2;
                    n.start = tick;
                    open[d1].push_back(n);
                } else if (hi == 0x80 || (hi == 0x90 && d2 == 0)) {
                    auto& st = open[d1];
                    if (!st.empty()) {
                        Note n = st.front();
                        st.erase(st.begin());
                        n.length = tick - n.start;
                        r.notes.push_back(n);
                    }
                }
            }
        }
        pos = end;
    }
    std::sort(r.notes.begin(), r.notes.end(), [](const Note& a, const Note& c) { return a.start < c.start; });
    r.ok = true;
    return r;
}

}  // namespace fenix
