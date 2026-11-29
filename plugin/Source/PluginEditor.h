#pragma once

#include <functional>

#include <juce_audio_utils/juce_audio_utils.h>

#include "FenixLookAndFeel.h"
#include "PianoRoll.h"
#include "PluginProcessor.h"

// Drag this tile straight into a DAW track: it writes a .mid to a temp folder and
// hands the file to the OS (works in FL Studio / Ableton without MIDI-out routing).
// Drags the piano-roll selection if there is one, otherwise the whole pattern.
class DragMidiTile final : public juce::Component {
public:
    explicit DragMidiTile(FenixGrooveProcessor& p) : proc(p) { setMouseCursor(juce::MouseCursor::DraggingHandCursor); }
    void paint(juce::Graphics& g) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent&) override { dragging = false; }

    std::function<fenix::Pattern()> source;  // what to export (set by the editor)
    std::function<int()> selectedCount;      // 0 = whole pattern

private:
    FenixGrooveProcessor& proc;
    bool dragging = false;
};

// SOUND panel drop zone: drop / click to load a one-shot; shows its waveform.
class SampleDropZone final : public juce::Component, public juce::FileDragAndDropTarget {
public:
    explicit SampleDropZone(FenixGrooveProcessor& p) : proc(p) { setMouseCursor(juce::MouseCursor::PointingHandCursor); }
    void paint(juce::Graphics& g) override;
    void mouseUp(const juce::MouseEvent& e) override;
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int, int) override;
    void fileDragEnter(const juce::StringArray&, int, int) override { hover = true, repaint(); }
    void fileDragExit(const juce::StringArray&) override { hover = false, repaint(); }
    void load(const juce::File& f);
    std::function<void(const juce::String&)> onMessage;

private:
    FenixGrooveProcessor& proc;
    std::unique_ptr<juce::FileChooser> chooser;
    bool hover = false;
};

// LEARN A STYLE tile: drop a reference .mid (or a saved .fgstyle); right-click for the library.
class LearnStyleTile final : public juce::Component, public juce::FileDragAndDropTarget, public juce::SettableTooltipClient {
public:
    explicit LearnStyleTile(FenixGrooveProcessor& p) : proc(p) { setMouseCursor(juce::MouseCursor::PointingHandCursor); }
    void paint(juce::Graphics& g) override;
    void mouseUp(const juce::MouseEvent& e) override;
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int, int) override;
    void fileDragEnter(const juce::StringArray&, int, int) override { hover = true, repaint(); }
    void fileDragExit(const juce::StringArray&) override { hover = false, repaint(); }
    void load(const juce::File& f);
    std::function<void(const juce::String&)> onMessage;

private:
    FenixGrooveProcessor& proc;
    std::unique_ptr<juce::FileChooser> chooser;
    bool hover = false;
};

class FenixGrooveEditor final : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit FenixGrooveEditor(FenixGrooveProcessor&);
    ~FenixGrooveEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress&) override;

private:
    using APVTS = juce::AudioProcessorValueTreeState;

    struct Choice {
        juce::Label label;
        juce::ComboBox box;
        std::unique_ptr<APVTS::ComboBoxAttachment> att;
    };
    struct Knob {
        juce::Label label;
        juce::Slider slider;
        std::unique_ptr<APVTS::SliderAttachment> att;
    };

    void setupChoice(Choice& c, const juce::String& id, const juce::String& name);
    void setupKnob(Knob& k, const juce::String& id, const juce::String& name);
    void populateStyles();
    void timerCallback() override;
    void exportFile(bool wav);

    FenixGrooveProcessor& proc;
    fenixui::LookAndFeel lnf;

    Choice genre, subgenre, styleDna, mode, style, key, scale, length, fill, sampleRoot;
    Knob density, swing, groove, variation, complexity, range, humanise, gate, velocity, glide, level, tone;
    Knob tune, fine, release;
    juce::TextButton synthBtn{"SYNTH"}, sampleBtn{"SAMPLE"};
    juce::Label soundTitle, sampleInfoLabel;
    SampleDropZone dropZone;
    LearnStyleTile learnTile;
    int seenSampleVersion = -1;
    juce::String lastRootText, lastLearnedText;
    void refreshSoundPanel();
    Knob octave, seed, bpm;
    juce::ToggleButton syncBpm{"Sync BPM"}, chromatic{"Chromatic"};
    std::unique_ptr<APVTS::ButtonAttachment> syncAtt, chromAtt;

    juce::TextButton generateBtn{"GENERATE"}, variationBtn{"VARIATION"}, rhythmBtn{"RHYTHM ONLY"}, pitchBtn{"PITCH ONLY"},
        downBtn{"-"}, upBtn{"+"}, undoBtn{"UNDO"}, redoBtn{"REDO"}, playBtn{"PLAY"}, midiBtn{"EXPORT MIDI"},
        wavBtn{"EXPORT WAV"};
    juce::Label transposeLabel, status, hint;
    juce::String defaultHint;
    juce::uint32 hintFlashUntil = 0;
    int lastSelCount = -1;
    void flash(const juce::String& message);
    DragMidiTile dragTile;
    PianoRoll roll;
    std::unique_ptr<juce::FileChooser> chooser;
    int lastMode = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FenixGrooveEditor)
};
