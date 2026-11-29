// The preview sound: what the plugin plays live and renders into EXPORT WAV.
//
//  * SYNTH  - 8 PreviewSynth voices. A glide (legato) note re-uses the voice that is
//             holding for it, so mono basslines still slide like a 303; chords spread
//             across voices.
//  * SAMPLE - 8 one-shot sampler voices playing the user's WAV/AIFF, repitched so the
//             sample's root key lands on the played note (+ TUNE semitones + FINE cents).
//
// Everything here runs on the audio thread: no allocation, no locks. The sample data
// is immutable and kept alive by the processor (see FenixGrooveProcessor::setSample).
#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <memory>

#include <juce_audio_basics/juce_audio_basics.h>

#include "PreviewSynth.h"

struct SampleData {
    juce::AudioBuffer<float> audio;  // 1 or 2 channels, peak-normalised to 0.9
    double sampleRate = 44100.0;
    int detectedNote = 60;           // root found by fenix::detectPitch
    double detectedCents = 0.0;      // tuning offset; AUTO root corrects for it
};

struct SoundSettings {
    bool useSample = false;
    float level = 0.8f, tone = 0.6f;
    int tune = 0;            // semitones
    float fine = 0.0f;       // cents
    float releaseMs = 120.0f;
    int rootOverride = -1;   // MIDI note, or -1 = use the detected root (and its cents)
};

class SoundEngine {
public:
    static constexpr int kVoices = 8;

    void prepare(double sampleRate, int maxBlock) {
        sr = sampleRate;
        for (auto& v : synth) v.s.prepare(sampleRate, maxBlock);
        for (auto& v : smp) v.amp.setSampleRate(sampleRate);
        reset();
    }

    void reset() {
        for (auto& v : synth) v.s.reset(), v.pitch = -1;
        for (auto& v : smp) v.amp.reset(), v.pitch = -1, v.on = false;
    }

    // Called by the processor when a new sample was published. Sampler voices point
    // into the old buffer, so they are stopped (the old buffer itself stays alive).
    void setSample(const SampleData* s) {
        if (s == sample) return;
        sample = s;
        for (auto& v : smp) v.amp.reset(), v.on = false, v.pitch = -1;
    }

    void setSettings(const SoundSettings& s) { cfg = s; }

    void noteOn(int pitch, float vel01, bool legato) {
        ++clock;
        if (cfg.useSample && sample != nullptr) {
            // a legato hand-off on a sampler is a fresh hit; release the held voice
            for (auto& v : smp)
                if (v.on && v.holding) v.amp.noteOff(), v.holding = false, v.pitch = -1;
            auto& v = pickSampler();
            v.pitch = pitch, v.on = true, v.holding = false, v.age = clock;
            v.pos = 0.0;
            v.vel = 0.25f + 0.75f * vel01;
            const int root = cfg.rootOverride >= 0 ? cfg.rootOverride : sample->detectedNote;
            const double cents = cfg.rootOverride >= 0 ? 0.0 : sample->detectedCents;
            const double semis = pitch - root + cfg.tune + (cfg.fine - cents) / 100.0;
            v.inc = std::pow(2.0, semis / 12.0) * sample->sampleRate / sr;
            v.amp.setParameters({0.002f, 0.0f, 1.0f, juce::jmax(0.005f, cfg.releaseMs / 1000.0f)});
            v.amp.noteOn();
            return;
        }
        if (legato)
            for (auto& v : synth)
                if (v.pitch >= 0 && v.s.holding()) {
                    v.s.noteOn(pitch, vel01, true);
                    v.pitch = pitch, v.age = clock;
                    return;
                }
        auto& v = pickSynth();
        v.s.noteOn(pitch, vel01, false);
        v.pitch = pitch, v.age = clock;
    }

    void noteOff(int pitch, bool legatoFollows) {
        for (auto& v : smp)
            if (v.on && v.pitch == pitch && !v.holding) {
                if (legatoFollows) v.holding = true;
                else v.amp.noteOff(), v.pitch = -1;
                return;
            }
        for (auto& v : synth)
            if (v.pitch == pitch && !v.s.holding()) {
                v.s.noteOff(legatoFollows);
                if (!legatoFollows) v.pitch = -1;
                return;
            }
    }

    void allOff() {
        for (auto& v : synth)
            if (v.pitch >= 0) v.s.noteOff(false), v.pitch = -1;
        for (auto& v : smp)
            if (v.on) v.amp.noteOff(), v.pitch = -1, v.holding = false;
    }

    void render(float* left, float* right, int n) {
        if (n <= 0) return;
        for (auto& v : synth)
            if (v.s.busy()) v.s.render(left, right, n, cfg.level, cfg.tone);
        if (sample == nullptr) return;
        const int len = sample->audio.getNumSamples();
        const float* c0 = sample->audio.getReadPointer(0);
        const float* c1 = sample->audio.getNumChannels() > 1 ? sample->audio.getReadPointer(1) : c0;
        const float g = cfg.level * 0.8f;
        for (auto& v : smp) {
            if (!v.on) continue;
            for (int i = 0; i < n; ++i) {
                const int k = static_cast<int>(v.pos);
                if (k + 1 >= len || !v.amp.isActive()) {
                    v.on = false, v.pitch = -1, v.holding = false;
                    v.amp.reset();
                    break;
                }
                const float f = static_cast<float>(v.pos - k);
                const float e = v.amp.getNextSample() * v.vel * g;
                const float l = c0[k] + f * (c0[k + 1] - c0[k]);
                const float r = c1[k] + f * (c1[k + 1] - c1[k]);
                if (right != nullptr) left[i] += l * e, right[i] += r * e;
                else left[i] += 0.5f * (l + r) * e;
                v.pos += v.inc;
            }
        }
    }

    int activeVoices() const {
        int a = 0;
        for (const auto& v : synth) a += v.s.busy();
        for (const auto& v : smp) a += v.on;
        return a;
    }

private:
    struct SynthVoice {
        PreviewSynth s;
        int pitch = -1;
        uint64_t age = 0;
    };
    struct SamplerVoice {
        juce::ADSR amp;
        double pos = 0.0, inc = 1.0;
        float vel = 1.0f;
        int pitch = -1;
        bool on = false, holding = false;
        uint64_t age = 0;
    };

    SynthVoice& pickSynth() {
        SynthVoice* best = &synth[0];
        for (auto& v : synth) {
            if (!v.s.busy()) return v;
            if (v.age < best->age) best = &v;  // steal the oldest
        }
        best->s.reset();
        return *best;
    }
    SamplerVoice& pickSampler() {
        SamplerVoice* best = &smp[0];
        for (auto& v : smp) {
            if (!v.on) return v;
            if (v.age < best->age) best = &v;
        }
        return *best;
    }

    double sr = 44100.0;
    uint64_t clock = 0;
    SoundSettings cfg;
    const SampleData* sample = nullptr;
    std::array<SynthVoice, kVoices> synth;
    std::array<SamplerVoice, kVoices> smp;
};
