#pragma once

#include <atomic>
#include <set>
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>

#include "SoundEngine.h"
#include "fenix/Generator.h"
#include "fenix/PitchDetect.h"
#include "fenix/Scheduler.h"
#include "fenix/StyleDNA.h"

class FenixGrooveProcessor final : public juce::AudioProcessor, private juce::Timer {
public:
    FenixGrooveProcessor();
    ~FenixGrooveProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "FEN!X GROOVE"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    // ---- Message-thread API used by the editor ----
    fenix::Pattern getPattern() const;
    fenix::GenerationParams readParams() const;
    fenix::Scale currentScale() const;
    juce::String describe() const;

    void generateNew();
    void generateVariation();
    void regenerateRhythm();
    void regeneratePitch();
    void transpose(int degrees);
    void commitEdit(fenix::Pattern edited);
    void toggleBarLock(int bar);
    std::set<int> lockedBars() const;

    bool undo();
    bool redo();
    bool canUndo() const { return !undoStack.empty(); }
    bool canRedo() const { return !redoStack.empty(); }

    juce::File writeTempMidi();                                   // whole pattern
    juce::File writeTempMidi(const fenix::Pattern& p, const juce::String& tag);  // e.g. a selection
    bool exportMidi(const juce::File& file);
    bool exportWav(const juce::File& file);

    // ---- Style DNA (v0.4) ----
    fenix::StylePtr effectiveStyle() const;  // what the generator follows now (may be null = genre profile)
    fenix::StylePtr learnedStyle() const;
    bool learnStyleFromMidi(const juce::File& midiFile, juce::String& message);
    bool loadStyleFile(const juce::File& styleFile, juce::String& message);
    static juce::File styleLibrary();  // <user app data>/FenixGroove/Styles/*.fgstyle
    static juce::Array<juce::File> savedStyles();

    // ---- SOUND panel: one-shot sampler (v0.4) ----
    struct SampleInfo {
        juce::File file;
        fenix::PitchResult pitch;
        std::vector<float> peaks;  // waveform overview, 0..1
        double seconds = 0.0;
        bool loaded = false;
    };
    bool loadSample(const juce::File& file, juce::String& message, bool fromState = false);
    void clearSample();
    SampleInfo sampleInfo() const;
    int effectiveRootNote() const;  // the note the sample plays at its own pitch
    std::atomic<int> sampleVersion{0};

    std::atomic<bool> internalPlaying{false};
    std::atomic<double> playheadTick{-1.0};
    std::atomic<int> patternVersion{0};
    std::atomic<double> currentBpm{126.0};

    static constexpr int kStateVersion = 1;

    // Apply parameter changes immediately (normally done by a 20 Hz timer). Used by tests.
    void syncParametersNow() { timerCallback(); }

private:
    void timerCallback() override;
    void setPattern(fenix::Pattern p, bool pushUndo, bool coalesce = false);
    void publish();
    void allNotesOff(juce::MidiBuffer& midi, int sample);
    static uint64_t randomSeed();
    fenix::StylePtr styleAt(int index) const;
    void applyStyleSuggestions(const fenix::StyleDNA& d);
    void setParam(const juce::String& id, float value);
    void setLearned(fenix::StylePtr s);
    SoundSettings readSound() const;

    // Style DNA (message thread; the lock covers hosts that restore state off-thread)
    mutable juce::CriticalSection styleMutex;
    fenix::StylePtr learned;
    fenix::StylePtr lastDna;

    // Sample: built on the message thread, immutable once published. keepAlive holds
    // recent samples so the audio thread never frees one.
    mutable juce::CriticalSection sampleMutex;
    SampleInfo info;
    std::shared_ptr<const SampleData> sampleMsg;
    std::vector<std::shared_ptr<const SampleData>> keepAlive;
    std::shared_ptr<const SampleData> pendingSample, audioSample;

    // Message-thread state
    mutable juce::CriticalSection patternMutex;
    fenix::Pattern pattern;
    fenix::LockSet locks;
    fenix::GenerationParams applied;
    std::vector<fenix::Pattern> undoStack, redoStack;
    juce::uint32 lastUndoPushMs = 0;

    // Hand-over to the audio thread (pre-reserved, never allocates on the audio thread)
    juce::SpinLock publishLock;
    std::vector<fenix::Note> pendingNotes;
    int pendingLength = 0;
    int pendingVersion = 0;

    // Audio-thread state
    std::vector<fenix::Note> audioNotes;
    int audioLength = 0;
    int audioVersion = -1;
    bool wasPlaying = false;
    double expectedTick = 0.0;
    double internalTick = 0.0;
    std::array<bool, 128> sounding{};
    SoundEngine engine;
    fenix::EventList<1024> events;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FenixGrooveProcessor)
};
