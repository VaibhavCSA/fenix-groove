#include "PianoRoll.h"

#include "FenixLookAndFeel.h"

using namespace fenix;

PianoRoll::PianoRoll(FenixGrooveProcessor& p) : proc(p) {
    setWantsKeyboardFocus(true);
    refreshFromProcessor();
    startTimerHz(30);
}

void PianoRoll::refreshFromProcessor() {
    pat = proc.getPattern();
    lockedBars = proc.lockedBars();
    seenVersion = proc.patternVersion.load();
    const auto gp = proc.readParams();
    const int root = baseRootMidi(gp.mode, gp.key, gp.octave);
    int lo = root, hi = root + 12;
    for (const auto& n : pat.notes) lo = juce::jmin(lo, n.pitch), hi = juce::jmax(hi, n.pitch);
    lo -= 2;
    hi += 2;
    if (hi - lo < 24) hi = lo + 24;
    lowPitch = juce::jmax(0, lo);
    highPitch = juce::jmin(127, hi);
    if (selected >= static_cast<int>(pat.notes.size())) selected = -1;
}

void PianoRoll::timerCallback() {
    const double ph = proc.playheadTick.load();
    bool needsRepaint = !juce::exactlyEqual(ph, playhead);
    playhead = ph;
    if (!draggingNote && !resizing && proc.patternVersion.load() != seenVersion) {
        refreshFromProcessor();
        needsRepaint = true;
    }
    if (needsRepaint) repaint();
}

juce::Rectangle<float> PianoRoll::gridArea() const {
    return getLocalBounds().toFloat().withTrimmedLeft(kKeys).withTrimmedTop(kHeader);
}
float PianoRoll::rowHeight() const { return gridArea().getHeight() / static_cast<float>(highPitch - lowPitch + 1); }
float PianoRoll::tickWidth() const { return gridArea().getWidth() / static_cast<float>(juce::jmax(1, pat.lengthTicks())); }

juce::Rectangle<float> PianoRoll::noteRect(const Note& n) const {
    const auto g = gridArea();
    return {g.getX() + n.start * tickWidth(), g.getY() + (highPitch - n.pitch) * rowHeight(),
            juce::jmax(3.0f, n.length * tickWidth()), rowHeight()};
}

int PianoRoll::pitchAtY(float y) const {
    const auto g = gridArea();
    return juce::jlimit(lowPitch, highPitch, highPitch - static_cast<int>((y - g.getY()) / rowHeight()));
}

int PianoRoll::tickAtX(float x) const {
    const auto g = gridArea();
    return juce::jlimit(0, pat.lengthTicks(), static_cast<int>((x - g.getX()) / tickWidth()));
}

int PianoRoll::hitNote(juce::Point<float> pos) const {
    for (int i = static_cast<int>(pat.notes.size()) - 1; i >= 0; --i)
        if (noteRect(pat.notes[static_cast<size_t>(i)]).expanded(0.0f, 1.0f).contains(pos)) return i;
    return -1;
}

void PianoRoll::paint(juce::Graphics& g) {
    using namespace fenixui;
    g.fillAll(panel);
    const auto grid = gridArea();
    const float rh = rowHeight();
    const auto gp = proc.readParams();
    const Scale scale(gp.key, gp.scale);
    const bool flats = prefersFlats(gp.key, gp.scale);

    // Rows + keyboard
    for (int p = lowPitch; p <= highPitch; ++p) {
        const float y = grid.getY() + (highPitch - p) * rh;
        const bool inScale = scale.contains(p);
        const bool isRoot = floorMod(p - gp.key, 12) == 0;
        g.setColour(isRoot ? accent.withAlpha(0.10f) : (inScale ? panelHi : panel.darker(0.25f)));
        g.fillRect(grid.getX(), y, grid.getWidth(), rh);
        const bool black = juce::String("010100101010").substring(p % 12, p % 12 + 1) == "1";
        g.setColour(black ? juce::Colour(0xff22252d) : juce::Colour(0xffc9cbd1));
        g.fillRect(0.0f, y, kKeys - 2.0f, rh - 0.5f);
        if (rh >= 9.0f && (isRoot || p % 12 == 0)) {
            g.setColour(black ? text : bg);
            g.setFont(juce::FontOptions(juce::jmin(11.0f, rh - 1.0f)));
            g.drawText(midiNoteName(p, flats), juce::Rectangle<float>(2.0f, y, kKeys - 6.0f, rh), juce::Justification::centredRight);
        }
    }

    // Vertical grid + bar header
    const int steps = pat.bars * kStepsPerBar;
    const float stepW = grid.getWidth() / static_cast<float>(juce::jmax(1, steps));
    for (int s = 0; s <= steps; ++s) {
        const float x = grid.getX() + s * stepW;
        const bool bar = s % kStepsPerBar == 0, beat = s % 4 == 0;
        g.setColour(bar ? juce::Colour(0xff4a505e) : (beat ? juce::Colour(0xff2f3440) : juce::Colour(0xff22262f)));
        if (bar || beat || stepW > 6.0f) g.drawVerticalLine(juce::roundToInt(x), grid.getY(), grid.getBottom());
    }
    g.setColour(bg);
    g.fillRect(0.0f, 0.0f, static_cast<float>(getWidth()), kHeader);
    for (int b = 0; b < pat.bars; ++b) {
        const auto r = juce::Rectangle<float>(grid.getX() + b * kStepsPerBar * stepW, 0.0f, kStepsPerBar * stepW, kHeader);
        const bool locked = lockedBars.count(b) > 0;
        if (locked) {
            g.setColour(accent2.withAlpha(0.85f));
            g.fillRect(r.reduced(1.0f));
            g.setColour(accent2.withAlpha(0.10f));
            g.fillRect(r.withY(grid.getY()).withHeight(grid.getHeight()));
        }
        g.setColour(locked ? bg : textDim);
        g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
        g.drawText(juce::String(b + 1) + (locked ? "  LOCKED" : ""), r.reduced(4.0f, 0.0f), juce::Justification::centredLeft);
    }

    // Notes
    for (size_t i = 0; i < pat.notes.size(); ++i) {
        const auto& n = pat.notes[i];
        if (n.pitch < lowPitch || n.pitch > highPitch) continue;
        auto r = noteRect(n).reduced(0.5f, 1.0f);
        const float alpha = 0.45f + 0.55f * (n.velocity / 127.0f);
        g.setColour(accent.withAlpha(alpha));
        g.fillRoundedRectangle(r, 2.5f);
        if (n.glide && i + 1 < pat.notes.size()) {
            const auto nx = noteRect(pat.notes[i + 1]);
            g.setColour(accent.brighter(0.4f));
            g.drawLine(r.getRight() - 2.0f, r.getCentreY(), nx.getX() + 2.0f, nx.getCentreY(), 1.5f);
        }
        if (n.locked) {
            g.setColour(accent2);
            g.drawRoundedRectangle(r, 2.5f, 1.6f);
        }
        if (static_cast<int>(i) == selected) {
            g.setColour(juce::Colours::white);
            g.drawRoundedRectangle(r.expanded(1.0f), 3.0f, 1.5f);
        }
    }

    // Playhead
    if (playhead >= 0.0) {
        const float x = grid.getX() + static_cast<float>(playhead) * tickWidth();
        g.setColour(juce::Colours::white.withAlpha(0.85f));
        g.drawVerticalLine(juce::roundToInt(x), 0.0f, grid.getBottom());
    }
    g.setColour(juce::Colour(0xff2a2f3a));
    g.drawRect(getLocalBounds());
}

void PianoRoll::mouseDown(const juce::MouseEvent& e) {
    grabKeyboardFocus();
    const auto pos = e.position;
    const auto grid = gridArea();
    if (pos.y < kHeader && pos.x >= grid.getX()) {
        const int bar = static_cast<int>((pos.x - grid.getX()) / (grid.getWidth() / juce::jmax(1, pat.bars)));
        proc.toggleBarLock(juce::jlimit(0, pat.bars - 1, bar));
        return;
    }
    const int hit = hitNote(pos);
    selected = hit;
    if (hit < 0) {
        repaint();
        return;
    }
    auto& n = pat.notes[static_cast<size_t>(hit)];
    if (e.mods.isPopupMenu()) {
        pat.notes.erase(pat.notes.begin() + hit);
        selected = -1;
        proc.commitEdit(pat);
        return;
    }
    if (e.mods.isShiftDown()) {
        n.locked = !n.locked;
        proc.commitEdit(pat);
        return;
    }
    const auto r = noteRect(n);
    resizing = pos.x > r.getRight() - 6.0f;
    draggingNote = !resizing;
    dragStartTick = tickAtX(pos.x);
    dragStartPitch = pitchAtY(pos.y);
    origStart = n.start;
    origPitch = n.pitch;
    origLength = n.length;
    editDirty = false;
}

void PianoRoll::mouseDrag(const juce::MouseEvent& e) {
    if (selected < 0 || (!draggingNote && !resizing)) return;
    auto& n = pat.notes[static_cast<size_t>(selected)];
    const int len = pat.lengthTicks();
    if (draggingNote) {
        const int dt = tickAtX(e.position.x) - dragStartTick;
        int start = juce::roundToInt((origStart + dt) / static_cast<double>(kTicksPerStep)) * kTicksPerStep;
        start = juce::jlimit(0, len - kTicksPerStep, start);
        const int pitch = juce::jlimit(0, 127, origPitch + pitchAtY(e.position.y) - dragStartPitch);
        if (start != n.start || pitch != n.pitch) {
            n.start = start;
            n.step = start / kTicksPerStep;
            n.pitch = pitch;
            n.length = juce::jmin(origLength, len - start);
            n.locked = true;
            editDirty = true;
        }
    } else {
        int end = juce::roundToInt(tickAtX(e.position.x) / static_cast<double>(kTicksPerStep)) * kTicksPerStep;
        end = juce::jlimit(n.start + kTicksPerStep / 4, len, end);
        if (end - n.start != n.length) {
            n.length = end - n.start;
            n.locked = true;
            editDirty = true;
        }
    }
    repaint();
}

void PianoRoll::mouseUp(const juce::MouseEvent&) {
    if (editDirty && selected >= 0) {
        const Note moved = pat.notes[static_cast<size_t>(selected)];
        proc.commitEdit(pat);
        refreshFromProcessor();
        selected = -1;
        for (size_t i = 0; i < pat.notes.size(); ++i)
            if (pat.notes[i].start == moved.start && pat.notes[i].pitch == moved.pitch) selected = static_cast<int>(i);
    }
    draggingNote = resizing = editDirty = false;
    repaint();
}

void PianoRoll::mouseDoubleClick(const juce::MouseEvent& e) {
    if (e.position.y < kHeader) return;
    const int hit = hitNote(e.position);
    if (hit >= 0) {
        pat.notes.erase(pat.notes.begin() + hit);
        selected = -1;
        proc.commitEdit(pat);
        return;
    }
    const auto gp = proc.readParams();
    Note n;
    n.start = juce::jlimit(0, pat.lengthTicks() - kTicksPerStep,
                           (tickAtX(e.position.x) / kTicksPerStep) * kTicksPerStep);
    n.step = n.start / kTicksPerStep;
    n.pitch = gp.allowChromatic ? pitchAtY(e.position.y) : Scale(gp.key, gp.scale).snap(pitchAtY(e.position.y));
    n.length = kTicksPerStep * 2;
    n.velocity = 100;
    n.locked = true;
    pat.notes.push_back(n);
    proc.commitEdit(pat);
}

bool PianoRoll::keyPressed(const juce::KeyPress& k) {
    if ((k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) && selected >= 0) {
        pat.notes.erase(pat.notes.begin() + selected);
        selected = -1;
        proc.commitEdit(pat);
        return true;
    }
    return false;
}
