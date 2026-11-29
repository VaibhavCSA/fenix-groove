#include "PianoRoll.h"

#include <climits>

#include "FenixLookAndFeel.h"
#include "SystemClipboardFiles.h"

using namespace fenix;

namespace {
// Shared by every FEN!X GROOVE instance in the DAW process, so you can copy
// from one instance and paste into another.
Clip& sharedClip() {
    static Clip clip;
    return clip;
}
}  // namespace

PianoRoll::PianoRoll(FenixGrooveProcessor& p) : proc(p) {
    setWantsKeyboardFocus(true);
    refreshFromProcessor();
    startTimerHz(30);
}

// ---------------------------------------------------------------------------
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
    for (auto it = sel.begin(); it != sel.end();)
        it = (*it >= static_cast<int>(pat.notes.size())) ? sel.erase(it) : std::next(it);
}

void PianoRoll::timerCallback() {
    const double ph = proc.playheadTick.load();
    bool needsRepaint = !juce::exactlyEqual(ph, playhead);
    playhead = ph;
    if (drag == Drag::None && proc.patternVersion.load() != seenVersion) {
        // Changed elsewhere (Generate, undo, key change...): old indices no longer mean the same notes.
        const auto wanted = selectedNotes();
        refreshFromProcessor();
        reselect(wanted);
        needsRepaint = true;
    }
    if (needsRepaint) repaint();
}

void PianoRoll::commit(const juce::String& message) {
    const auto wanted = selectedNotes();
    proc.commitEdit(pat);
    refreshFromProcessor();
    reselect(wanted);
    if (message.isNotEmpty()) say(message);
    repaint();
}

void PianoRoll::reselect(const std::vector<Note>& wanted) {
    sel.clear();
    for (const Note& w : wanted)
        for (size_t i = 0; i < pat.notes.size(); ++i)
            if (pat.notes[i].start == w.start && pat.notes[i].pitch == w.pitch) sel.insert(static_cast<int>(i));
}

std::vector<Note> PianoRoll::selectedNotes() const {
    std::vector<Note> v;
    for (int i : sel)
        if (i < static_cast<int>(pat.notes.size())) v.push_back(pat.notes[static_cast<size_t>(i)]);
    return v;
}

Pattern PianoRoll::exportPattern() const {
    if (sel.empty()) return pat;
    return extractNotes(pat, selection());
}

// ---------------------------------------------------------------------------
juce::Rectangle<float> PianoRoll::gridArea() const {
    return getLocalBounds().toFloat().withTrimmedLeft(kKeys).withTrimmedTop(kHeader).withTrimmedBottom(kDrums);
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

// ---------------------------------------------------------------------------
void PianoRoll::paint(juce::Graphics& g) {
    using namespace fenixui;
    g.fillAll(panel);
    const auto grid = gridArea();
    const float rh = rowHeight();
    const auto gp = proc.readParams();
    const Scale scale(gp.key, gp.scale);
    const bool flats = prefersFlats(gp.key, gp.scale);

    for (int p = lowPitch; p <= highPitch; ++p) {
        const float y = grid.getY() + (highPitch - p) * rh;
        const bool inScale = scale.contains(p);
        const bool isRoot = floorMod(p - gp.key, 12) == 0;
        g.setColour(isRoot ? accent.withAlpha(0.10f) : (inScale ? panelHi : panel.darker(0.25f)));
        g.fillRect(grid.getX(), y, grid.getWidth(), rh);
        const int pc = p % 12;
        const bool black = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
        g.setColour(black ? juce::Colour(0xff22252d) : juce::Colour(0xffc9cbd1));
        g.fillRect(0.0f, y, kKeys - 2.0f, rh - 0.5f);
        if (rh >= 9.0f && (isRoot || pc == 0)) {
            g.setColour(black ? text : bg);
            g.setFont(juce::FontOptions(juce::jmin(11.0f, rh - 1.0f)));
            g.drawText(midiNoteName(p, flats), juce::Rectangle<float>(2.0f, y, kKeys - 6.0f, rh), juce::Justification::centredRight);
        }
    }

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

    {  // drum guide lane: where the kick and snare land in this style (notes dodge the kick)
        const auto dna = proc.effectiveStyle();
        const auto kick = dna ? dna->kick : defaultKick();
        std::array<bool, 16> snare{};
        snare[4] = snare[12] = true;
        if (dna) snare = dna->snare;
        const auto lane = juce::Rectangle<float>(0.0f, grid.getBottom(), static_cast<float>(getWidth()), kDrums);
        g.setColour(bg);
        g.fillRect(lane);
        g.setColour(textDim);
        g.setFont(juce::FontOptions(9.0f, juce::Font::bold));
        g.drawText("DRUMS", lane.withWidth(kKeys - 4.0f), juce::Justification::centredRight);
        const float cy = lane.getCentreY(), rad = juce::jlimit(2.0f, 5.0f, stepW * 0.28f);
        for (int s = 0; s < steps; ++s) {
            const float cx = grid.getX() + (s + 0.5f) * stepW;
            const auto i = static_cast<size_t>(s % kStepsPerBar);
            if (kick[i]) {
                g.setColour(accent.withAlpha(0.9f));
                g.fillEllipse(cx - rad, cy - rad, rad * 2, rad * 2);
            } else if (snare[i]) {
                g.setColour(accent2.withAlpha(0.9f));
                g.drawRect(cx - rad, cy - rad, rad * 2, rad * 2, 1.5f);
            } else if (s % 2 == 0) {
                g.setColour(textDim.withAlpha(0.35f));
                g.fillEllipse(cx - 1.0f, cy - 1.0f, 2.0f, 2.0f);  // hats
            }
        }
        g.setColour(textDim.withAlpha(0.7f));
        g.setFont(juce::FontOptions(9.0f));
        g.drawText(dna ? juce::String(dna->name) : juce::String("4-on-the-floor"), lane.withTrimmedRight(6.0f),
                   juce::Justification::centredRight);
    }

    {  // paste-position marker
        const float x = grid.getX() + pasteTick * tickWidth();
        g.setColour(accent2.withAlpha(0.6f));
        juce::Path tri;
        tri.addTriangle(x - 4.0f, grid.getY(), x + 4.0f, grid.getY(), x, grid.getY() + 6.0f);
        g.fillPath(tri);
    }

    for (size_t i = 0; i < pat.notes.size(); ++i) {
        const auto& n = pat.notes[i];
        if (n.pitch < lowPitch || n.pitch > highPitch) continue;
        auto r = noteRect(n).reduced(0.5f, 1.0f);
        const bool selected = sel.count(static_cast<int>(i)) > 0;
        const float alpha = 0.45f + 0.55f * (static_cast<float>(n.velocity) / 127.0f);
        g.setColour(selected ? accent.brighter(0.35f) : accent.withAlpha(alpha));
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
        if (selected) {
            g.setColour(juce::Colours::white);
            g.drawRoundedRectangle(r.expanded(1.0f), 3.0f, 1.5f);
        }
    }

    if (drag == Drag::Marquee && !marquee.isEmpty()) {
        g.setColour(juce::Colours::white.withAlpha(0.08f));
        g.fillRect(marquee);
        g.setColour(juce::Colours::white.withAlpha(0.6f));
        g.drawRect(marquee, 1.0f);
    }

    if (playhead >= 0.0) {
        const float x = grid.getX() + static_cast<float>(playhead) * tickWidth();
        g.setColour(juce::Colours::white.withAlpha(0.85f));
        g.drawVerticalLine(juce::roundToInt(x), 0.0f, grid.getBottom());
    }
    if (!sel.empty()) {
        const auto label = juce::String(static_cast<int>(sel.size())) + " selected  -  drag them out of the window into your DAW";
        const juce::Font f(juce::FontOptions(11.0f, juce::Font::bold));
        const float w = juce::GlyphArrangement::getStringWidth(f, label) + 16.0f;
        const auto box = juce::Rectangle<float>(static_cast<float>(getWidth()) - w - 4.0f, 1.0f, w, kHeader - 2.0f);
        g.setColour(bg);
        g.fillRoundedRectangle(box, 3.0f);
        g.setColour(accent2);
        g.setFont(f);
        g.drawText(label, box, juce::Justification::centred);
    }
    g.setColour(juce::Colour(0xff2a2f3a));
    g.drawRect(getLocalBounds());
}

// ---------------------------------------------------------------------------
void PianoRoll::mouseDown(const juce::MouseEvent& e) {
    grabKeyboardFocus();
    const auto pos = e.position;
    const auto grid = gridArea();
    dragStartPos = pos;
    drag = Drag::None;
    editDirty = false;

    if (pos.y < kHeader && pos.x >= grid.getX()) {
        const int bar = static_cast<int>((pos.x - grid.getX()) / (grid.getWidth() / static_cast<float>(juce::jmax(1, pat.bars))));
        proc.toggleBarLock(juce::jlimit(0, pat.bars - 1, bar));
        return;
    }

    const int hit = hitNote(pos);
    const bool additive = e.mods.isShiftDown() || e.mods.isCommandDown();

    if (hit < 0) {
        pasteTick = (tickAtX(pos.x) / kTicksPerStep) * kTicksPerStep;
        if (!additive) sel.clear();
        selAtDragStart = sel;
        drag = Drag::Marquee;
        marquee = {};
        repaint();
        return;
    }

    if (e.mods.isPopupMenu()) {
        if (!sel.count(hit)) sel = {hit};
        deleteSelection();
        return;
    }
    if (e.mods.isAltDown()) {
        if (!sel.count(hit)) sel = {hit};
        const bool lock = !pat.notes[static_cast<size_t>(hit)].locked;
        for (int i : sel) pat.notes[static_cast<size_t>(i)].locked = lock;
        commit(lock ? "Locked" : "Unlocked");
        return;
    }
    if (additive) {
        if (!sel.erase(hit)) sel.insert(hit);
        repaint();
        return;
    }
    if (!sel.count(hit)) sel = {hit};
    origNotes = pat.notes;
    drag = (pos.x > noteRect(pat.notes[static_cast<size_t>(hit)]).getRight() - 6.0f) ? Drag::Resize : Drag::Move;
    repaint();
}

void PianoRoll::mouseDrag(const juce::MouseEvent& e) {
    const auto pos = e.position;
    if (drag == Drag::Marquee) {
        marquee = juce::Rectangle<float>(dragStartPos, pos);
        sel = selAtDragStart;
        for (size_t i = 0; i < pat.notes.size(); ++i)
            if (noteRect(pat.notes[i]).intersects(marquee)) sel.insert(static_cast<int>(i));
        repaint();
        return;
    }
    if (drag != Drag::Move && drag != Drag::Resize) return;

    // Dragging the selection out of the plugin window hands it to the DAW as a .mid file.
    if (drag == Drag::Move && !getLocalBounds().toFloat().expanded(24.0f).contains(pos)) {
        pat.notes = origNotes;
        editDirty = false;
        drag = Drag::External;
        repaint();
        startExternalDrag();
        return;
    }

    const int len = pat.lengthTicks();
    const int dSteps = juce::roundToInt((tickAtX(pos.x) - tickAtX(dragStartPos.x)) / static_cast<double>(kTicksPerStep));
    pat.notes = origNotes;
    if (drag == Drag::Move) {
        int dt = dSteps * kTicksPerStep;
        int dp = pitchAtY(pos.y) - pitchAtY(dragStartPos.y);
        int minStart = INT_MAX, maxStart = 0, minP = 127, maxP = 0;
        for (int i : sel) {
            const Note& o = origNotes[static_cast<size_t>(i)];
            minStart = juce::jmin(minStart, o.start), maxStart = juce::jmax(maxStart, o.start);
            minP = juce::jmin(minP, o.pitch), maxP = juce::jmax(maxP, o.pitch);
        }
        dt = juce::jlimit(-minStart, juce::jmax(-minStart, len - kTicksPerStep - maxStart), dt);
        dp = juce::jlimit(-minP, 127 - maxP, dp);
        if (dt != 0 || dp != 0)
            for (int i : sel) {
                Note& n = pat.notes[static_cast<size_t>(i)];
                n.start += dt;  // relative move keeps each note's micro-timing (humanise)
                n.step = (n.start + kTicksPerStep / 2) / kTicksPerStep;
                n.pitch += dp;
                n.length = juce::jmin(n.length, len - n.start);
                n.locked = true;
            }
        editDirty = dt != 0 || dp != 0;
    } else {
        const int dl = dSteps * kTicksPerStep;
        for (int i : sel) {
            Note& n = pat.notes[static_cast<size_t>(i)];
            n.length = juce::jlimit(kTicksPerStep / 4, juce::jmax(kTicksPerStep / 4, len - n.start), n.length + dl);
            n.locked = true;
        }
        editDirty = dl != 0;
    }
    repaint();
}

void PianoRoll::mouseUp(const juce::MouseEvent&) {
    if ((drag == Drag::Move || drag == Drag::Resize) && editDirty)
        commit(juce::String(static_cast<int>(sel.size())) + (sel.size() == 1 ? " note edited" : " notes edited"));
    if (drag == Drag::Marquee && !sel.empty())
        say(juce::String(static_cast<int>(sel.size())) + " notes selected  -  Ctrl+C to copy, or drag them out into your DAW");
    if (drag != Drag::External) drag = Drag::None;
    marquee = {};
    editDirty = false;
    repaint();
}

void PianoRoll::mouseDoubleClick(const juce::MouseEvent& e) {
    if (e.position.y < kHeader) return;
    const int hit = hitNote(e.position);
    if (hit >= 0) {
        sel = {hit};
        deleteSelection();
        return;
    }
    const auto gp = proc.readParams();
    Note n;
    n.start = juce::jlimit(0, pat.lengthTicks() - kTicksPerStep, (tickAtX(e.position.x) / kTicksPerStep) * kTicksPerStep);
    n.step = n.start / kTicksPerStep;
    n.pitch = gp.allowChromatic ? pitchAtY(e.position.y) : Scale(gp.key, gp.scale).snap(pitchAtY(e.position.y));
    n.length = kTicksPerStep * 2;
    n.velocity = 100;
    n.locked = true;
    pat.notes.push_back(n);
    sel.clear();
    proc.commitEdit(pat);
    refreshFromProcessor();
    reselect({n});
    repaint();
}

// ---------------------------------------------------------------------------
void PianoRoll::deleteSelection() {
    if (sel.empty()) return;
    const int count = static_cast<int>(sel.size());
    for (auto it = sel.rbegin(); it != sel.rend(); ++it)
        if (*it < static_cast<int>(pat.notes.size())) pat.notes.erase(pat.notes.begin() + *it);
    sel.clear();
    commit(juce::String(count) + (count == 1 ? " note deleted" : " notes deleted"));
}

void PianoRoll::copySelection(bool alsoSystemClipboard) {
    if (sel.empty()) {
        say("Nothing selected - Ctrl+A selects all notes");
        return;
    }
    sharedClip() = copyNotes(pat, selection());
    juce::String msg = "Copied " + juce::String(static_cast<int>(sel.size())) + " notes";
    if (alsoSystemClipboard) {
        const auto file = proc.writeTempMidi(exportPattern(), "selection");
        if (file.existsAsFile() && copyFileToSystemClipboard(file.getFullPathName().toWideCharPointer()))
            msg += " (+ .mid file on the Windows clipboard)";
    }
    say(msg + "  -  to put them in your DAW, drag the selection out of this window");
}

void PianoRoll::pasteAt(int tick) {
    const Clip& clip = sharedClip();
    if (clip.empty()) {
        say("Clipboard is empty - select notes and press Ctrl+C first");
        return;
    }
    const auto idx = pasteClip(pat, clip, tick);
    std::vector<Note> wanted;
    for (int i : idx) wanted.push_back(pat.notes[static_cast<size_t>(i)]);
    proc.commitEdit(pat);
    refreshFromProcessor();
    reselect(wanted);
    say("Pasted " + juce::String(static_cast<int>(idx.size())) + " notes");
    repaint();
}

void PianoRoll::nudge(int ticks, int semitones) {
    if (sel.empty()) return;
    const int len = pat.lengthTicks();
    for (int i : sel) {
        const Note& n = pat.notes[static_cast<size_t>(i)];
        if (n.start + ticks < 0 || n.start + ticks > len - kTicksPerStep || n.pitch + semitones < 0 || n.pitch + semitones > 127)
            return;  // keep the group intact rather than squashing it at the edge
    }
    for (int i : sel) {
        Note& n = pat.notes[static_cast<size_t>(i)];
        n.start += ticks;
        n.step = (n.start + kTicksPerStep / 2) / kTicksPerStep;
        n.pitch += semitones;
        n.locked = true;
    }
    commit();
}

void PianoRoll::startExternalDrag() {
    const bool partial = !sel.empty() && sel.size() < pat.notes.size();
    const auto file = proc.writeTempMidi(exportPattern(), partial ? "selection" : "");
    if (!file.existsAsFile()) {
        drag = Drag::None;
        return;
    }
    say("Dropping " + juce::String(static_cast<int>(sel.empty() ? pat.notes.size() : sel.size())) + " notes into your DAW");
    juce::DragAndDropContainer::performExternalDragDropOfFiles({file.getFullPathName()}, false, this,
                                                                [safe = juce::Component::SafePointer<PianoRoll>(this)] {
                                                                    if (safe != nullptr) safe->drag = Drag::None;
                                                                });
}

bool PianoRoll::keyPressed(const juce::KeyPress& k) {
    const int code = k.getKeyCode();
    const bool command = k.getModifiers().isCommandDown();
    const bool shift = k.getModifiers().isShiftDown();
    auto is = [code](char c) { return code == c || code == c + ('a' - 'A'); };

    if (command && is('A')) {
        sel.clear();
        for (int i = 0; i < static_cast<int>(pat.notes.size()); ++i) sel.insert(i);
        say("All " + juce::String(static_cast<int>(sel.size())) + " notes selected  -  Ctrl+C to copy, or drag them out into your DAW");
        repaint();
        return true;
    }
    if (command && is('C')) {
        copySelection(true);
        return true;
    }
    if (command && is('X')) {
        copySelection(true);
        deleteSelection();
        return true;
    }
    if (command && is('V')) {
        pasteAt(pasteTick);
        return true;
    }
    if (command && is('D')) {
        if (sel.empty()) return true;
        const Clip c = copyNotes(pat, selection());
        int first = INT_MAX;
        for (int i : sel) first = juce::jmin(first, pat.notes[static_cast<size_t>(i)].start);
        sharedClip() = c;
        pasteAt((first / kTicksPerStep) * kTicksPerStep + duplicateOffset(c));
        return true;
    }
    if (command) return false;  // let the editor handle Ctrl+Z / Ctrl+Y

    if (k == juce::KeyPress::escapeKey) {
        sel.clear();
        repaint();
        return true;
    }
    if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) {
        deleteSelection();
        return true;
    }
    if (is('L') && !sel.empty()) {
        const bool lock = !pat.notes[static_cast<size_t>(*sel.begin())].locked;
        for (int i : sel) pat.notes[static_cast<size_t>(i)].locked = lock;
        commit((lock ? "Locked " : "Unlocked ") + juce::String(static_cast<int>(sel.size())) + " notes");
        return true;
    }
    if (!sel.empty()) {
        if (k.isKeyCode(juce::KeyPress::upKey)) return nudge(0, shift ? 12 : 1), true;
        if (k.isKeyCode(juce::KeyPress::downKey)) return nudge(0, shift ? -12 : -1), true;
        if (k.isKeyCode(juce::KeyPress::leftKey)) return nudge(shift ? -kTicksPerBar : -kTicksPerStep, 0), true;
        if (k.isKeyCode(juce::KeyPress::rightKey)) return nudge(shift ? kTicksPerBar : kTicksPerStep, 0), true;
    }
    return false;
}
