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
namespace {
bool isAudioFile(const juce::File& f) { return f.hasFileExtension("wav;aif;aiff;flac;ogg"); }
bool isStyleSource(const juce::File& f) { return f.hasFileExtension("mid;midi;fgstyle"); }
}  // namespace

void SampleDropZone::paint(juce::Graphics& g) {
    auto r = getLocalBounds().toFloat().reduced(1.0f);
    g.setColour(hover ? accent.withAlpha(0.2f) : bg.brighter(0.04f));
    g.fillRoundedRectangle(r, 6.0f);
    const auto si = proc.sampleInfo();
    if (!si.loaded) {
        g.setColour(hover ? accent : textDim);
        const float dashes[] = {5.0f, 4.0f};
        juce::Path p;
        p.addRoundedRectangle(r, 6.0f);
        juce::Path d;
        juce::PathStrokeType(1.2f).createDashedStroke(d, p, dashes, 2);
        g.fillPath(d);
        g.setFont(juce::FontOptions(12.0f, juce::Font::bold));
        g.drawFittedText("DROP A ONE-SHOT HERE\n(WAV / AIFF)  or click to browse", getLocalBounds(), juce::Justification::centred, 2);
        return;
    }
    // waveform
    const auto wave = r.reduced(6.0f, 16.0f).withTrimmedTop(4.0f);
    g.setColour(accent.withAlpha(0.75f));
    const int n = static_cast<int>(si.peaks.size());
    for (int i = 0; i < n; ++i) {
        const float x = wave.getX() + wave.getWidth() * i / static_cast<float>(n);
        const float h = juce::jmax(1.0f, si.peaks[static_cast<size_t>(i)] * wave.getHeight());
        g.fillRect(x, wave.getCentreY() - h * 0.5f, juce::jmax(1.0f, wave.getWidth() / n), h);
    }
    g.setColour(accent);
    g.drawRoundedRectangle(r, 6.0f, 1.0f);
    g.setColour(text);
    g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    g.drawText(si.file.getFileName(), r.reduced(8.0f, 2.0f).removeFromTop(16.0f), juce::Justification::centredLeft, true);
    g.setColour(textDim);
    g.setFont(juce::FontOptions(10.0f));
    g.drawText(juce::String(si.seconds, 2) + " s  |  right-click: clear", r.reduced(8.0f, 2.0f).removeFromBottom(14.0f),
               juce::Justification::centredRight);
}

void SampleDropZone::mouseUp(const juce::MouseEvent& e) {
    if (e.mods.isPopupMenu()) {
        juce::PopupMenu m;
        m.addItem(1, "Clear sample (back to the synth)", proc.sampleInfo().loaded);
        m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this), [this](int r) {
            if (r == 1) proc.clearSample();
        });
        return;
    }
    chooser = std::make_unique<juce::FileChooser>("Load a one-shot sample", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg");
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                         [this](const juce::FileChooser& fc) {
                             if (fc.getResult().existsAsFile()) load(fc.getResult());
                         });
}

bool SampleDropZone::isInterestedInFileDrag(const juce::StringArray& files) { return files.size() == 1 && isAudioFile(juce::File(files[0])); }

void SampleDropZone::filesDropped(const juce::StringArray& files, int, int) {
    hover = false;
    if (!files.isEmpty()) load(juce::File(files[0]));
}

void SampleDropZone::load(const juce::File& f) {
    juce::String msg;
    proc.loadSample(f, msg);
    if (onMessage) onMessage(msg);
    repaint();
}

void LearnStyleTile::paint(juce::Graphics& g) {
    auto r = getLocalBounds().toFloat().reduced(1.0f);
    g.setColour(hover ? accent2.withAlpha(0.25f) : panelHi);
    g.fillRoundedRectangle(r, 6.0f);
    g.setColour(accent2);
    g.drawRoundedRectangle(r, 6.0f, 1.5f);
    g.setColour(text);
    g.setFont(juce::FontOptions(12.0f, juce::Font::bold));
    const auto l = proc.learnedStyle();
    g.drawFittedText(l ? "LEARNED:\n" + juce::String(l->name) : juce::String("LEARN A STYLE\ndrop a .mid"), getLocalBounds().reduced(6, 2),
                     juce::Justification::centred, 2);
}

void LearnStyleTile::mouseUp(const juce::MouseEvent& e) {
    if (e.mods.isPopupMenu()) {
        juce::PopupMenu m;
        const auto files = FenixGrooveProcessor::savedStyles();
        for (int i = 0; i < files.size(); ++i) m.addItem(100 + i, files[i].getFileNameWithoutExtension());
        if (files.isEmpty()) m.addItem(1, "(no saved styles yet - drop a .mid here)", false);
        m.addSeparator();
        m.addItem(2, "Show style folder");
        m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this), [this, files](int r) {
            if (r == 2) {
                FenixGrooveProcessor::styleLibrary().createDirectory();
                FenixGrooveProcessor::styleLibrary().revealToUser();
            } else if (r >= 100 && r - 100 < files.size()) {
                load(files[r - 100]);
            }
        });
        return;
    }
    chooser = std::make_unique<juce::FileChooser>("Learn a style from a MIDI clip", juce::File(), "*.mid;*.midi;*.fgstyle");
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                         [this](const juce::FileChooser& fc) {
                             if (fc.getResult().existsAsFile()) load(fc.getResult());
                         });
}

bool LearnStyleTile::isInterestedInFileDrag(const juce::StringArray& files) { return files.size() == 1 && isStyleSource(juce::File(files[0])); }

void LearnStyleTile::filesDropped(const juce::StringArray& files, int, int) {
    hover = false;
    if (!files.isEmpty()) load(juce::File(files[0]));
}

void LearnStyleTile::load(const juce::File& f) {
    juce::String msg;
    if (f.hasFileExtension("fgstyle")) proc.loadStyleFile(f, msg);
    else proc.learnStyleFromMidi(f, msg);
    if (onMessage) onMessage(msg);
    repaint();
}

// ---------------------------------------------------------------------------
FenixGrooveEditor::FenixGrooveEditor(FenixGrooveProcessor& p)
    : AudioProcessorEditor(&p), proc(p), dropZone(p), learnTile(p), dragTile(p), roll(p) {
    setLookAndFeel(&lnf);

    setupChoice(genre, params::genre, "GENRE");
    setupChoice(subgenre, params::subgenre, "SUBGENRE");
    setupChoice(styleDna, params::styleDna, "STYLE DNA");
    styleDna.box.setTooltip("A style's rhythm map, drum pattern, pitch habits and chords. Picking one moves the knobs to "
                            "where that style lives; UKG / 2-Step under EDM uses the UKG DNA automatically.");
    setupChoice(sampleRoot, params::sampleRoot, "ROOT");
    sampleRoot.box.setTooltip("The note your sample is in. Auto uses the detected pitch (and corrects its cents).");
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
    setupKnob(tune, params::tune, "TUNE");
    setupKnob(fine, params::fine, "FINE");
    setupKnob(release, params::release, "RELEASE");
    tune.slider.setTextValueSuffix(" st");
    fine.slider.setTextValueSuffix(" c");
    release.slider.setTextValueSuffix(" ms");
    tune.slider.setTooltip("Shift the sample in semitones");
    fine.slider.setTooltip("Fine-tune the sample in cents");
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
                  "Arrows: move  |  L: lock  |  Double-click: add/delete  |  Space: play  |  Drop a .mid on LEARN A STYLE";
    hint.setText(defaultHint, juce::dontSendNotification);
    roll.onMessage = [this](const juce::String& m) { flash(m); };
    dragTile.source = [this] { return roll.exportPattern(); };
    dragTile.selectedCount = [this] { return roll.selectionSize(); };
    hint.setColour(juce::Label::textColourId, textDim);
    hint.setFont(juce::FontOptions(11.0f));
    for (auto* l : {&transposeLabel, &status, &hint}) addAndMakeVisible(*l);

    // SOUND panel
    soundTitle.setText("SOUND", juce::dontSendNotification);
    soundTitle.setFont(juce::FontOptions(12.0f, juce::Font::bold));
    soundTitle.setColour(juce::Label::textColourId, accent);
    sampleInfoLabel.setFont(juce::FontOptions(12.0f));
    sampleInfoLabel.setColour(juce::Label::textColourId, text);
    sampleInfoLabel.setJustificationType(juce::Justification::topLeft);
    for (auto* b : {&synthBtn, &sampleBtn}) {
        b->setClickingTogglesState(false);
        b->setColour(juce::TextButton::buttonOnColourId, accent);
        b->setColour(juce::TextButton::textColourOnId, juce::Colours::black);
        addAndMakeVisible(*b);
    }
    synthBtn.onClick = [this] {
        auto* prm = proc.apvts.getParameter(params::soundSource);
        prm->setValueNotifyingHost(0.0f);
    };
    sampleBtn.onClick = [this] {
        if (!proc.sampleInfo().loaded) return flash("Drop a WAV / AIFF one-shot on the SOUND panel first");
        proc.apvts.getParameter(params::soundSource)->setValueNotifyingHost(1.0f);
    };
    for (auto* l : {&soundTitle, &sampleInfoLabel}) addAndMakeVisible(*l);
    dropZone.onMessage = [this](const juce::String& m) { flash(m); refreshSoundPanel(); };
    learnTile.onMessage = [this](const juce::String& m) { flash(m); };
    learnTile.setTooltip("Drop a reference .mid (or click). FEN!X learns its rhythm, swing, articulation and chord habits; "
                         "new patterns take the feel, never the notes. Right-click: your saved styles.");
    addAndMakeVisible(dropZone);
    addAndMakeVisible(learnTile);
    addAndMakeVisible(dragTile);
    addAndMakeVisible(roll);

    populateStyles();
    status.setText(proc.describe(), juce::dontSendNotification);
    setWantsKeyboardFocus(true);
    refreshSoundPanel();
    setSize(1280, 900);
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
    refreshSoundPanel();
    if (roll.selectionSize() != lastSelCount) {
        lastSelCount = roll.selectionSize();
        dragTile.repaint();
    }
}

void FenixGrooveEditor::refreshSoundPanel() {
    const bool useSample = proc.apvts.getRawParameterValue(params::soundSource)->load() > 0.5f;
    synthBtn.setToggleState(!useSample, juce::dontSendNotification);
    sampleBtn.setToggleState(useSample, juce::dontSendNotification);
    for (auto* k : {&tune, &fine, &release}) k->slider.setEnabled(useSample);
    sampleRoot.box.setEnabled(useSample);
    tone.slider.setEnabled(!useSample);

    const auto si = proc.sampleInfo();
    const auto& r = si.pitch;
    juce::String rootText = "Auto";
    if (si.loaded && r.ok) rootText = "Auto (" + juce::String(fenix::noteName(r.note)) + ")";
    if (rootText != lastRootText) {
        lastRootText = rootText;
        sampleRoot.box.changeItemText(1, rootText);
        if (sampleRoot.box.getSelectedId() == 1) sampleRoot.box.setText(rootText, juce::dontSendNotification);
    }
    const auto l = proc.learnedStyle();
    const juce::String lt = l ? "Learned: " + juce::String(l->name) : juce::String("Learned style (drop a .mid)");
    if (lt != lastLearnedText) {
        lastLearnedText = lt;
        styleDna.box.changeItemText(params::kStyleLearned + 1, lt);
        if (styleDna.box.getSelectedId() == params::kStyleLearned + 1) styleDna.box.setText(lt, juce::dontSendNotification);
        learnTile.repaint();
    }

    if (proc.sampleVersion.load() == seenSampleVersion) return;
    seenSampleVersion = proc.sampleVersion.load();
    juce::String t;
    if (!si.loaded) {
        t = "Built-in synth. Drop a one-shot to play the pattern with your own sound - FEN!X finds its key.";
    } else if (!r.ok) {
        t = "No clear pitch found (drum or noise?). Set ROOT by hand.";
    } else {
        const auto conf = juce::String(juce::roundToInt(r.confidence * 100)) + "%";
        t = r.isChord ? "Detected chord " + juce::String(r.chordName) + "  |  root " + fenix::noteName(r.note) + "  |  confidence " + conf
                      : "Detected root " + juce::String(fenix::noteName(r.note)) + "  " + (r.cents >= 0 ? "+" : "") +
                            juce::String(r.cents, 0) + " cents  |  " + juce::String(r.hz, 1) + " Hz  |  confidence " + conf;
        if (r.confidence < 0.4) t += "\nLow confidence - check ROOT by ear.";
    }
    sampleInfoLabel.setText(t, juce::dontSendNotification);
    dropZone.repaint();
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
    chooser = std::make_unique<juce::FileChooser>(wav ? "Export WAV (preview sound)" : "Export MIDI", start, "*" + ext);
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
    g.fillRoundedRectangle(juce::Rectangle<float>(12.0f, 128.0f, 500.0f, 222.0f), 8.0f);   // groove knobs
    g.fillRoundedRectangle(juce::Rectangle<float>(518.0f, 128.0f, 186.0f, 222.0f), 8.0f);  // output
    g.fillRoundedRectangle(juce::Rectangle<float>(710.0f, 128.0f, getWidth() - 722.0f, 222.0f), 8.0f);  // SOUND
    g.setColour(accent.withAlpha(0.5f));
    g.drawRoundedRectangle(juce::Rectangle<float>(710.0f, 128.0f, getWidth() - 722.0f, 222.0f), 8.0f, 1.0f);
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
    place(row1, genre.label, genre.box, 100);
    place(row1, subgenre.label, subgenre.box, 140);
    place(row1, styleDna.label, styleDna.box, 160);
    place(row1, mode.label, mode.box, 85);
    place(row1, style.label, style.box, 125);
    place(row1, key.label, key.box, 70);
    place(row1, scale.label, scale.box, 120);
    place(row1, length.label, length.box, 75);
    place(row1, octave.label, octave.slider, 84);
    place(row1, seed.label, seed.slider, 104);
    octave.label.setJustificationType(juce::Justification::centredLeft);
    seed.label.setJustificationType(juce::Justification::centredLeft);
    auto toggles = row1;
    syncBpm.setBounds(toggles.removeFromTop(28));
    chromatic.setBounds(toggles.removeFromTop(28));

    // Row 2a: groove knobs, 5 x 2
    {
        auto grid = juce::Rectangle<int>(20, 134, 484, 210);
        Knob* ks[] = {&density, &swing, &groove, &variation, &complexity, &range, &humanise, &gate, &velocity, &glide};
        for (int i = 0; i < 10; ++i) {
            auto cell = juce::Rectangle<int>(grid.getX() + (i % 5) * 97, grid.getY() + (i / 5) * 105, 92, 100);
            ks[i]->label.setBounds(cell.removeFromTop(16));
            ks[i]->slider.setBounds(cell);
        }
    }
    // Row 2b: output - level / tone, bpm, fill
    {
        auto col = juce::Rectangle<int>(526, 134, 170, 210);
        auto top = col.removeFromTop(100);
        for (auto* k : {&level, &tone}) {
            auto c = top.removeFromLeft(85);
            k->label.setBounds(c.removeFromTop(16));
            k->slider.setBounds(c);
        }
        col.removeFromTop(5);
        auto b = col.removeFromLeft(80);
        bpm.label.setBounds(b.removeFromTop(16));
        bpm.slider.setBounds(b);
        col.removeFromLeft(6);
        col.removeFromTop(22);
        fill.label.setBounds(col.removeFromTop(18));
        fill.box.setBounds(col.removeFromTop(28));
    }
    // Row 2c: SOUND panel
    {
        auto p = juce::Rectangle<int>(720, 134, getWidth() - 742, 210);
        auto left = p.removeFromLeft(juce::jmax(250, p.getWidth() - 262));
        p.removeFromLeft(12);
        auto head = left.removeFromTop(26);
        soundTitle.setBounds(head.removeFromLeft(60));
        synthBtn.setBounds(head.removeFromLeft(80).reduced(2, 1));
        sampleBtn.setBounds(head.removeFromLeft(80).reduced(2, 1));
        left.removeFromTop(6);
        dropZone.setBounds(left.removeFromTop(118));
        left.removeFromTop(4);
        sampleInfoLabel.setBounds(left);
        sampleRoot.label.setBounds(p.removeFromTop(18));
        sampleRoot.box.setBounds(p.removeFromTop(28).withWidth(150));
        p.removeFromTop(10);
        for (auto* k : {&tune, &fine, &release}) {
            auto c = p.removeFromLeft(84);
            k->label.setBounds(c.removeFromTop(16));
            k->slider.setBounds(c.removeFromTop(96));
        }
    }

    // Row 3: actions
    auto row3 = juce::Rectangle<int>(12, 358, getWidth() - 24, 48);
    auto btn = [&](juce::Component& c, int w) {
        c.setBounds(row3.removeFromLeft(w).reduced(0, 4));
        row3.removeFromLeft(6);
    };
    btn(generateBtn, 120);
    btn(variationBtn, 95);
    btn(rhythmBtn, 100);
    btn(pitchBtn, 95);
    auto tr = row3.removeFromLeft(110);
    transposeLabel.setBounds(tr.removeFromTop(12));
    downBtn.setBounds(tr.removeFromLeft(54).reduced(2, 2));
    upBtn.setBounds(tr.reduced(2, 2));
    row3.removeFromLeft(8);
    btn(undoBtn, 60);
    btn(redoBtn, 60);
    btn(playBtn, 70);
    btn(midiBtn, 100);
    btn(wavBtn, 95);
    learnTile.setBounds(row3.removeFromLeft(row3.getWidth() / 2 - 3).reduced(0, 2));
    row3.removeFromLeft(6);
    dragTile.setBounds(row3.reduced(0, 2));

    // Piano roll
    auto rollArea = juce::Rectangle<int>(12, 414, getWidth() - 24, getHeight() - 414 - 26);
    roll.setBounds(rollArea);
    hint.setBounds(12, getHeight() - 24, getWidth() - 24, 20);
}
