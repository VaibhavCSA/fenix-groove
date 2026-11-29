#include "PluginEditor.h"

#include "Parameters.h"

using namespace fenixui;

// ---------------------------------------------------------------------------
void DragMidiTile::paint(juce::Graphics& g) {
    auto r = getLocalBounds().toFloat().reduced(1.0f);
    g.setColour(isMouseOver() ? accent.withAlpha(0.25f) : panelHi);
    g.fillRoundedRectangle(r, 6.0f);
    g.setColour(accent);
    g.drawRoundedRectangle(r, 6.0f, 1.5f);
    g.setColour(text);
    g.setFont(juce::FontOptions(13.0f, juce::Font::bold));
    const int n = selectedCount ? selectedCount() : 0;
    g.drawFittedText(n > 0 ? "DRAG " + juce::String(n) + " NOTES\nINTO DAW" : juce::String("DRAG MIDI\nINTO DAW"), getLocalBounds(),
                     juce::Justification::centred, 2);
}

void DragMidiTile::mouseDrag(const juce::MouseEvent& e) {
    if (dragging || e.getDistanceFromDragStart() < 4) return;
    dragging = true;
    const int n = selectedCount ? selectedCount() : 0;
    const auto file = source ? proc.writeTempMidi(source(), n > 0 ? "selection" : "") : proc.writeTempMidi();
    if (file.existsAsFile())
        juce::DragAndDropContainer::performExternalDragDropOfFiles({file.getFullPathName()}, false, this,
                                                                    [this] { dragging = false; });
    else
        dragging = false;
}

// ---------------------------------------------------------------------------
FenixGrooveEditor::FenixGrooveEditor(FenixGrooveProcessor& p)
    : AudioProcessorEditor(&p), proc(p), dragTile(p), roll(p) {
    setLookAndFeel(&lnf);

    setupChoice(genre, params::genre, "GENRE");
    setupChoice(subgenre, params::subgenre, "SUBGENRE");
    setupChoice(mode, params::mode, "MODE");
    setupChoice(style, params::style, "STYLE");
    setupChoice(key, params::key, "KEY");
    setupChoice(scale, params::scale, "SCALE");
    setupChoice(length, params::length, "LENGTH");
    setupChoice(fill, params::fill, "FILL");
    fill.box.setTooltip("How the phrase ends. Auto picks a genre-appropriate fill; press VARIATION to try another.");

    setupKnob(density, params::density, "DENSITY");
    setupKnob(swing, params::swing, "SWING");
    setupKnob(groove, params::groove, "GROOVE");
    setupKnob(variation, params::variation, "VARIATION");
    setupKnob(complexity, params::complexity, "COMPLEXITY");
    setupKnob(range, params::range, "RANGE");
    range.slider.setTooltip("Pitch spread. 0% = one note (flat line, rhythm only); ~50% = no octave jumps; 100% = full range.");
    setupKnob(humanise, params::humanise, "HUMANISE");
    setupKnob(gate, params::gate, "GATE");
    setupKnob(velocity, params::velocity, "VELOCITY");
    setupKnob(glide, params::glide, "GLIDE");
    setupKnob(level, params::synthLevel, "LEVEL");
    setupKnob(tone, params::synthCutoff, "TONE");
    setupKnob(octave, params::octave, "OCTAVE");
    setupKnob(seed, params::seed, "SEED");
    setupKnob(bpm, params::bpm, "BPM");
    octave.slider.setSliderStyle(juce::Slider::IncDecButtons);
    seed.slider.setSliderStyle(juce::Slider::IncDecButtons);
    for (auto* k : {&octave, &seed}) k->slider.setTextBoxStyle(juce::Slider::TextBoxLeft, false, 64, 22);
    bpm.slider.setTooltip("Used when Sync BPM is off, or in the standalone app");

    for (auto* t : {&syncBpm, &chromatic}) addAndMakeVisible(*t);
    syncAtt = std::make_unique<APVTS::ButtonAttachment>(proc.apvts, params::syncBpm, syncBpm);
    chromAtt = std::make_unique<APVTS::ButtonAttachment>(proc.apvts, params::chromatic, chromatic);

    generateBtn.setColour(juce::TextButton::buttonColourId, accent);
    generateBtn.setColour(juce::TextButton::textColourOffId, juce::Colours::black);
    playBtn.setClickingTogglesState(true);

    generateBtn.onClick = [this] { proc.generateNew(); };
    variationBtn.onClick = [this] { proc.generateVariation(); };
    rhythmBtn.onClick = [this] { proc.regenerateRhythm(); };
    pitchBtn.onClick = [this] { proc.regeneratePitch(); };
    downBtn.onClick = [this] { proc.transpose(-1); };
    upBtn.onClick = [this] { proc.transpose(+1); };
    undoBtn.onClick = [this] { proc.undo(); };
    redoBtn.onClick = [this] { proc.redo(); };
    playBtn.onClick = [this] { proc.internalPlaying.store(playBtn.getToggleState()); };
    midiBtn.onClick = [this] { exportFile(false); };
    wavBtn.onClick = [this] { exportFile(true); };

    generateBtn.setTooltip("New pattern from a new seed (Seed is saved, so you can always get it back)");
    variationBtn.setTooltip("Keep the motif; re-roll the development and the fills");
    rhythmBtn.setTooltip("New rhythm, same melody");
    pitchBtn.setTooltip("New melody, same rhythm");
    downBtn.setTooltip("Transpose down one scale step");
    upBtn.setTooltip("Transpose up one scale step");

    for (auto* b : {&generateBtn, &variationBtn, &rhythmBtn, &pitchBtn, &downBtn, &upBtn, &undoBtn, &redoBtn, &playBtn,
                    &midiBtn, &wavBtn})
        addAndMakeVisible(*b);

    transposeLabel.setText("TRANSPOSE", juce::dontSendNotification);
    transposeLabel.setJustificationType(juce::Justification::centred);
    transposeLabel.setColour(juce::Label::textColourId, textDim);
    transposeLabel.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    status.setJustificationType(juce::Justification::centredRight);
    status.setColour(juce::Label::textColourId, textDim);
    status.setFont(juce::FontOptions(13.0f));
    defaultHint = "Ctrl+A: select all  |  Drag empty grid: box-select  |  Shift-click: add to selection  |  "
                  "Ctrl+C / X / V / D: copy, cut, paste, duplicate  |  Drag notes OUT of the window: drop into DAW  |  "
                  "Arrows: move  |  L: lock  |  Double-click: add/delete  |  Space: play";
    hint.setText(defaultHint, juce::dontSendNotification);
    roll.onMessage = [this](const juce::String& m) { flash(m); };
    dragTile.source = [this] { return roll.exportPattern(); };
    dragTile.selectedCount = [this] { return roll.selectionSize(); };
    hint.setColour(juce::Label::textColourId, textDim);
    hint.setFont(juce::FontOptions(11.0f));
    for (auto* l : {&transposeLabel, &status, &hint}) addAndMakeVisible(*l);
    addAndMakeVisible(dragTile);
    addAndMakeVisible(roll);

    populateStyles();
    status.setText(proc.describe(), juce::dontSendNotification);
    setWantsKeyboardFocus(true);
    setSize(1240, 760);
    startTimerHz(10);
}

FenixGrooveEditor::~FenixGrooveEditor() {
    stopTimer();
    setLookAndFeel(nullptr);
}

void FenixGrooveEditor::setupChoice(Choice& c, const juce::String& id, const juce::String& name) {
    c.label.setText(name, juce::dontSendNotification);
    c.label.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    c.label.setColour(juce::Label::textColourId, textDim);
    addAndMakeVisible(c.label);
    addAndMakeVisible(c.box);
    if (id == params::style) return;  // populated per mode
    auto* param = dynamic_cast<juce::AudioParameterChoice*>(proc.apvts.getParameter(id));
    if (id == params::subgenre) {
        // Grouped by genre; item IDs still map 1:1 to parameter indices.
        c.box.addItem("Auto", 1);
        for (int gi = 0; gi < static_cast<int>(fenix::Genre::Count); ++gi) {
            c.box.addSectionHeading(fenix::genreProfile(static_cast<fenix::Genre>(gi)).name);
            for (int s = 1; s < static_cast<int>(fenix::Subgenre::Count); ++s)
                if (static_cast<int>(fenix::subgenreProfile(static_cast<fenix::Subgenre>(s)).parent) == gi)
                    c.box.addItem(fenix::subgenreProfile(static_cast<fenix::Subgenre>(s)).name, s + 1);
        }
    } else {
        c.box.addItemList(param->choices, 1);
    }
    c.att = std::make_unique<APVTS::ComboBoxAttachment>(proc.apvts, id, c.box);
}

void FenixGrooveEditor::populateStyles() {
    const bool bass = proc.apvts.getRawParameterValue(params::mode)->load() < 0.5f;
    style.att.reset();
    style.box.clear(juce::dontSendNotification);
    style.box.addItem("Auto (genre default)", 1);
    const int n = bass ? static_cast<int>(fenix::BassStyle::Count) : static_cast<int>(fenix::MelodyStyle::Count);
    for (int i = 0; i < n; ++i)
        style.box.addItem(bass ? fenix::bassStyleName(static_cast<fenix::BassStyle>(i))
                               : fenix::melodyStyleName(static_cast<fenix::MelodyStyle>(i)),
                          i + 2);
    style.att = std::make_unique<APVTS::ComboBoxAttachment>(proc.apvts, params::style, style.box);
    lastMode = bass ? 0 : 1;
}

void FenixGrooveEditor::setupKnob(Knob& k, const juce::String& id, const juce::String& name) {
    k.label.setText(name, juce::dontSendNotification);
    k.label.setJustificationType(juce::Justification::centred);
    k.label.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    k.label.setColour(juce::Label::textColourId, textDim);
    k.slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 56, 16);
    addAndMakeVisible(k.label);
    addAndMakeVisible(k.slider);
    k.att = std::make_unique<APVTS::SliderAttachment>(proc.apvts, id, k.slider);
}

void FenixGrooveEditor::timerCallback() {
    const int m = proc.apvts.getRawParameterValue(params::mode)->load() < 0.5f ? 0 : 1;
    if (m != lastMode) populateStyles();
    status.setText(proc.describe(), juce::dontSendNotification);
    undoBtn.setEnabled(proc.canUndo());
    redoBtn.setEnabled(proc.canRedo());
    if (hintFlashUntil != 0 && juce::Time::getMillisecondCounter() > hintFlashUntil) {
        hintFlashUntil = 0;
        hint.setColour(juce::Label::textColourId, textDim);
        hint.setText(defaultHint, juce::dontSendNotification);
    }
    if (roll.selectionSize() != lastSelCount) {
        lastSelCount = roll.selectionSize();
        dragTile.repaint();
    }
}

void FenixGrooveEditor::flash(const juce::String& message) {
    hint.setColour(juce::Label::textColourId, accent2);
    hint.setText(message, juce::dontSendNotification);
    hintFlashUntil = juce::Time::getMillisecondCounter() + 4000;
}

void FenixGrooveEditor::exportFile(bool wav) {
    const auto pat = proc.getPattern();
    const auto ext = wav ? juce::String(".wav") : juce::String(".mid");
    auto start = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("FENIX GROOVE" + ext);
    chooser = std::make_unique<juce::FileChooser>(wav ? "Export WAV (preview synth)" : "Export MIDI", start, "*" + ext);
    chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles |
                             juce::FileBrowserComponent::warnAboutOverwriting,
                         [this, wav, ext](const juce::FileChooser& fc) {
                             auto f = fc.getResult();
                             if (f == juce::File()) return;
                             if (!f.hasFileExtension(ext)) f = f.withFileExtension(ext);
                             const bool ok = wav ? proc.exportWav(f) : proc.exportMidi(f);
                             if (!ok)
                                 juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "FEN!X GROOVE",
                                                                        "Could not write " + f.getFullPathName());
                         });
}

bool FenixGrooveEditor::keyPressed(const juce::KeyPress& k) {
    const auto cmd = juce::ModifierKeys::commandModifier;
    if (k == juce::KeyPress('z', cmd, 0)) return proc.undo(), true;
    if (k == juce::KeyPress('z', cmd | juce::ModifierKeys::shiftModifier, 0) || k == juce::KeyPress('y', cmd, 0))
        return proc.redo(), true;
    if (k == juce::KeyPress::spaceKey) {
        playBtn.setToggleState(!playBtn.getToggleState(), juce::sendNotification);
        return true;
    }
    return roll.keyPressed(k);  // Ctrl+A / C / V etc. work even if the piano roll isn't focused
}

void FenixGrooveEditor::paint(juce::Graphics& g) {
    g.fillAll(bg);
    auto header = getLocalBounds().removeFromTop(56).reduced(18, 0);
    g.setColour(accent);
    g.setFont(juce::FontOptions(28.0f, juce::Font::bold));
    g.drawText("FEN!X", header.removeFromLeft(92), juce::Justification::centredLeft);
    g.setColour(text);
    g.drawText("GROOVE", header.removeFromLeft(130), juce::Justification::centredLeft);
    g.setColour(textDim);
    g.setFont(juce::FontOptions(12.0f));
    g.drawText("BASSLINE & MELODY GENERATOR", header.removeFromLeft(220), juce::Justification::centredLeft);

    g.setColour(panel);
    g.fillRoundedRectangle(juce::Rectangle<float>(12.0f, 58.0f, getWidth() - 24.0f, 64.0f), 8.0f);
    g.fillRoundedRectangle(juce::Rectangle<float>(12.0f, 128.0f, getWidth() - 24.0f, 104.0f), 8.0f);
}

void FenixGrooveEditor::resized() {
    auto area = getLocalBounds();
    auto header = area.removeFromTop(56).reduced(18, 0);
    status.setBounds(header.removeFromRight(560));

    // Row 1: selectors
    auto row1 = juce::Rectangle<int>(20, 62, getWidth() - 40, 56);
    auto place = [](juce::Rectangle<int>& row, juce::Label& l, juce::Component& c, int w) {
        auto col = row.removeFromLeft(w);
        row.removeFromLeft(8);
        l.setBounds(col.removeFromTop(18));
        c.setBounds(col.removeFromTop(28));
    };
    place(row1, genre.label, genre.box, 110);
    place(row1, subgenre.label, subgenre.box, 160);
    place(row1, mode.label, mode.box, 95);
    place(row1, style.label, style.box, 140);
    place(row1, key.label, key.box, 85);
    place(row1, scale.label, scale.box, 135);
    place(row1, length.label, length.box, 85);
    place(row1, octave.label, octave.slider, 88);
    place(row1, seed.label, seed.slider, 112);
    octave.label.setJustificationType(juce::Justification::centredLeft);
    seed.label.setJustificationType(juce::Justification::centredLeft);
    auto toggles = row1.removeFromLeft(130);
    syncBpm.setBounds(toggles.removeFromTop(28));
    chromatic.setBounds(toggles.removeFromTop(28));

    // Row 2: knobs + BPM
    auto row2 = juce::Rectangle<int>(20, 132, getWidth() - 40, 96);
    for (auto* k : {&density, &swing, &groove, &variation, &complexity, &range, &humanise, &gate, &velocity, &glide}) {
        auto col = row2.removeFromLeft(78);
        k->label.setBounds(col.removeFromTop(16));
        k->slider.setBounds(col);
    }
    row2.removeFromLeft(18);
    for (auto* k : {&level, &tone}) {
        auto col = row2.removeFromLeft(70);
        k->label.setBounds(col.removeFromTop(16));
        k->slider.setBounds(col);
    }
    row2.removeFromLeft(14);
    auto bpmCol = row2.removeFromLeft(84);
    bpm.label.setBounds(bpmCol.removeFromTop(16));
    bpm.slider.setBounds(bpmCol);
    row2.removeFromLeft(16);
    auto fillCol = row2.removeFromLeft(140).withTrimmedTop(18);
    fill.label.setBounds(fillCol.removeFromTop(18));
    fill.box.setBounds(fillCol.removeFromTop(28));

    // Row 3: actions
    auto row3 = juce::Rectangle<int>(12, 242, getWidth() - 24, 44);
    auto btn = [&](juce::Component& c, int w) {
        c.setBounds(row3.removeFromLeft(w).reduced(0, 4));
        row3.removeFromLeft(6);
    };
    btn(generateBtn, 130);
    btn(variationBtn, 105);
    btn(rhythmBtn, 110);
    btn(pitchBtn, 105);
    auto tr = row3.removeFromLeft(120);
    transposeLabel.setBounds(tr.removeFromTop(12));
    downBtn.setBounds(tr.removeFromLeft(58).reduced(2, 2));
    upBtn.setBounds(tr.reduced(2, 2));
    row3.removeFromLeft(10);
    btn(undoBtn, 70);
    btn(redoBtn, 70);
    btn(playBtn, 80);
    btn(midiBtn, 110);
    btn(wavBtn, 105);
    dragTile.setBounds(row3.reduced(0, 0));

    // Piano roll
    auto rollArea = juce::Rectangle<int>(12, 294, getWidth() - 24, getHeight() - 294 - 26);
    roll.setBounds(rollArea);
    hint.setBounds(12, getHeight() - 24, getWidth() - 24, 20);
}
