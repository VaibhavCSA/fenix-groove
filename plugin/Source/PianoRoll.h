#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginProcessor.h"

// Piano-roll editor bound to the processor's Pattern.
//   click note: select        drag note: move (16th grid / semitone)
//   drag right edge: resize   double-click empty: add note (snapped to scale)
//   double-click / right-click note, Delete key: remove
//   Shift+click note: lock/unlock      click bar number: lock/unlock bar
// Any note you add, move or resize is locked automatically, so regenerating
// never overwrites your edits.
class PianoRoll final : public juce::Component, private juce::Timer {
public:
    explicit PianoRoll(FenixGrooveProcessor& p);
    ~PianoRoll() override { stopTimer(); }

    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    bool keyPressed(const juce::KeyPress&) override;

private:
    void timerCallback() override;
    void refreshFromProcessor();
    juce::Rectangle<float> noteRect(const fenix::Note& n) const;
    int hitNote(juce::Point<float> pos) const;
    int pitchAtY(float y) const;
    int tickAtX(float x) const;
    float rowHeight() const;
    float tickWidth() const;
    juce::Rectangle<float> gridArea() const;

    FenixGrooveProcessor& proc;
    fenix::Pattern pat;
    std::set<int> lockedBars;
    int seenVersion = -1;
    int lowPitch = 36, highPitch = 60;
    int selected = -1;
    bool draggingNote = false, resizing = false, editDirty = false;
    int dragStartTick = 0, dragStartPitch = 0, origStart = 0, origPitch = 0, origLength = 0;
    double playhead = -1.0;

    static constexpr float kHeader = 18.0f;
    static constexpr float kKeys = 44.0f;
};
