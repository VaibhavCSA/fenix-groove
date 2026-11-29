// Built-in monophonic preview synth: band-limited saw + sub sine through a
// resonant low-pass with a filter envelope, plus 303-style glide.
// It exists so a pattern can be heard immediately; the imported-sample engine
// (spec §8) will sit beside it.
#pragma once

#include <cmath>

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>

class PreviewSynth {
public:
    void prepare(double sampleRate, int maxBlock) {
        sr = sampleRate;
        filter.prepare({sampleRate, static_cast<juce::uint32>(juce::jmax(1, maxBlock)), 1});
        filter.setType(juce::dsp::StateVariableTPTFilterType::lowpass);
        filter.setResonance(0.9f);
        amp.setSampleRate(sampleRate);
        amp.setParameters({0.002f, 0.30f, 0.65f, 0.05f});
        fenvDecay = static_cast<float>(std::exp(-1.0 / (0.12 * sampleRate)));
        glideCoef = static_cast<float>(1.0 - std::exp(-1.0 / (0.045 * sampleRate)));
        reset();
    }

    void reset() {
        amp.reset();
        filter.reset();
        active = false;
        holdForLegato = false;
    }

    void noteOn(int pitch, float velocity01, bool legato) {
        target = midiToHz(pitch);
        vel = velocity01;
        if (legato && active) {
            sliding = true;  // keep the envelope, slide the pitch
        } else {
            freq = target;
            sliding = false;
            amp.noteOn();
            fenv = 1.0f;
        }
        active = true;
        holdForLegato = false;
    }

    // `legatoFollows`: the next event is a glide into a new note at the same instant,
    // so don't release (otherwise the slide would re-trigger the envelope).
    void noteOff(bool legatoFollows) {
        if (legatoFollows) {
            holdForLegato = true;
            return;
        }
        amp.noteOff();
    }

    void render(float* left, float* right, int numSamples, float level, float tone) {
        if (!active && !amp.isActive()) return;
        const float baseCutoff = 80.0f * std::pow(150.0f, juce::jlimit(0.0f, 1.0f, tone));  // 80 Hz .. 12 kHz
        for (int i = 0; i < numSamples; ++i) {
            freq += (target - freq) * (sliding ? glideCoef : 1.0f);
            const double dt = freq / sr;
            phase += dt;
            if (phase >= 1.0) phase -= 1.0;
            subPhase += dt * 0.5;
            if (subPhase >= 1.0) subPhase -= 1.0;

            float saw = static_cast<float>(2.0 * phase - 1.0 - polyBlep(phase, dt));
            float sub = static_cast<float>(std::sin(juce::MathConstants<double>::twoPi * subPhase));
            float x = 0.55f * saw + 0.45f * sub;

            if ((i & 15) == 0) {
                const float cutoff = juce::jlimit(30.0f, 18000.0f, baseCutoff * (1.0f + 4.0f * fenv * vel));
                filter.setCutoffFrequency(cutoff);
            }
            fenv *= fenvDecay;
            const float y = filter.processSample(0, x) * amp.getNextSample() * (0.35f + 0.65f * vel) * level * 0.5f;
            left[i] += y;
            if (right != nullptr) right[i] += y;
        }
        if (!amp.isActive()) active = false;
    }

    bool busy() const { return active || amp.isActive(); }
    bool holding() const { return holdForLegato; }

private:
    static float midiToHz(int pitch) { return 440.0f * std::pow(2.0f, (static_cast<float>(pitch) - 69.0f) / 12.0f); }
    static double polyBlep(double t, double dt) {
        if (t < dt) {
            t /= dt;
            return t + t - t * t - 1.0;
        }
        if (t > 1.0 - dt) {
            t = (t - 1.0) / dt;
            return t * t + t + t + 1.0;
        }
        return 0.0;
    }

    double sr = 44100.0, phase = 0.0, subPhase = 0.0;
    float freq = 110.0f, target = 110.0f, vel = 0.8f, fenv = 0.0f, fenvDecay = 0.999f, glideCoef = 0.001f;
    bool active = false, sliding = false, holdForLegato = false;
    juce::ADSR amp;
    juce::dsp::StateVariableTPTFilter<float> filter;
};
