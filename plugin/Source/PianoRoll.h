#pragma once

#include <functional>
#include <set>

#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginProcessor.h"
#include "fenix/Editing.h"

// Piano-roll editor bound to the processor's Pattern. DAW-style controls:
//   click: select            Shift/Ctrl+click: add/remove     drag on empty grid: box-select
//   Ctrl+A: select all       Esc: deselect                     drag selection: move
//   drag right edge: resize  double-click: add / delete        Right-click / Del: delete
//   arrows: move (Shift+Up/Down = octave)   L / Alt+click: lock    click bar number: lock bar
//   Ctrl+C / X / V / D: copy, cut, paste (at last clicked position), duplicate
//   Drag the selection OUT of the plugin window: drops it as MIDI into the DAW.
// Edited notes are locked automatically, so regenerating never overwrites them.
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

    // Selected notes as a bar-aligned pattern, or the whole pattern if nothing is selected.
    fenix::Pattern exportPattern() const;
    int selectionSize() const { return static_cast<int>(sel.size()); }

    std::function<void(const juce::String&)> onMessage;  // short feedback for the status line

private:
    enum class Drag { None, Move, Resize, Marquee, External };

    void timerCallback() override;
    void refreshFromProcessor();
    void commit(const juce::String& message = {});
    void reselect(const std::vector<fenix::Note>& wanted);
    std::vector<int> selection() const { return {sel.begin(), sel.end()}; }
    std::vector<fenix::Note> selectedNotes() const;
    void deleteSelection();
    void copySelection(bool alsoSystemClipboard);
    void pasteAt(int tick);
    void nudge(int ticks, int semitones);
    void startExternalDrag();
    void say(const juce::String& s) {
        if (onMessage) onMessage(s);
    }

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
    std::set<int> sel, selAtDragStart;
    int seenVersion = -1;
    int lowPitch = 36, highPitch = 60;
    Drag drag = Drag::None;
    bool editDirty = false, externalDragActive = false;
    juce::Point<float> dragStartPos;
    juce::Rectangle<float> marquee;
    std::vector<fenix::Note> origNotes;
    int pasteTick = 0;
    double playhead = -1.0;

    static constexpr float kHeader = 18.0f;
    static constexpr float kKeys = 44.0f;
    static constexpr float kDrums = 22.0f;  // kick / snare guide lane (from the Style DNA)
};
