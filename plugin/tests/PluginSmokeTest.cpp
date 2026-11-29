// Headless "fake host": drives the real FenixGrooveProcessor the way a DAW does
// and checks the things a producer would notice. Exit code 0 = all good.
//   FenixGrooveSmokeTest [screenshot.png]
#include <cmath>
#include <set>

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "../Source/Parameters.h"
#include "../Source/PianoRoll.h"
#include "../Source/PluginProcessor.h"
#include "fenix/Analysis.h"
#include "fenix/MidiFile.h"

namespace {
int failures = 0;
void check(bool ok, const juce::String& what) {
    std::cout << (ok ? "[ OK ] " : "[FAIL] ") << what << std::endl;
    if (!ok) ++failures;
}

void setParam(FenixGrooveProcessor& p, const juce::String& id, float plainValue) {
    auto* prm = p.apvts.getParameter(id);
    prm->setValueNotifyingHost(prm->convertTo0to1(plainValue));
}

struct RunResult {
    int noteOns = 0, noteOffs = 0;
    float peak = 0.0f;
    bool finite = true;
};

RunResult run(FenixGrooveProcessor& p, double seconds, int block) {
    RunResult r;
    juce::AudioBuffer<float> buf(2, block);
    juce::MidiBuffer midi;
    const int blocks = static_cast<int>(seconds * p.getSampleRate() / block);
    for (int i = 0; i < blocks; ++i) {
        midi.clear();
        p.processBlock(buf, midi);
        for (const auto m : midi) {
            const auto msg = m.getMessage();
            if (msg.isNoteOn()) ++r.noteOns;
            if (msg.isNoteOff()) ++r.noteOffs;
        }
        for (int c = 0; c < 2; ++c)
            for (int s = 0; s < block; ++s) {
                const float v = buf.getSample(c, s);
                if (!std::isfinite(v)) r.finite = false;
                r.peak = juce::jmax(r.peak, std::abs(v));
            }
    }
    return r;
}
}  // namespace

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::String screenshot = argc > 1 ? juce::String(argv[1]) : juce::String();

    auto proc = std::make_unique<FenixGrooveProcessor>();
    proc->setPlayConfigDetails(0, 2, 48000.0, 512);
    proc->prepareToPlay(48000.0, 512);

    // 1. Playback: internal transport, 4 bars at 126 BPM = 7.619 s -> two loops in 15.24 s.
    setParam(*proc, params::syncBpm, 0.0f);
    setParam(*proc, params::bpm, 126.0f);
    proc->syncParametersNow();
    const auto pat = proc->getPattern();
    proc->internalPlaying = true;
    const auto r = run(*proc, 2.0 * 4 * 4 * 60.0 / 126.0, 512);
    check(r.finite, "audio contains no NaN/Inf");
    check(r.peak > 0.01f && r.peak < 1.0f, "preview synth is audible and not clipping (peak " + juce::String(r.peak, 3) + ")");
    check(std::abs(r.noteOns - 2 * static_cast<int>(pat.notes.size())) <= 1,
          "MIDI out: " + juce::String(r.noteOns) + " note-ons for 2 loops of " + juce::String(pat.notes.size()) + " notes");
    proc->internalPlaying = false;
    const auto silent = run(*proc, 1.0, 512);
    check(silent.noteOns == 0, "stopping the transport stops the notes");

    // 2. Odd block sizes (some hosts use them)
    proc->internalPlaying = true;
    check(run(*proc, 2.0, 37).finite, "odd block size (37 samples) is stable");
    proc->internalPlaying = false;

    // 3. Key change remaps without touching the rhythm (spec §7)
    const auto before = proc->getPattern();
    setParam(*proc, params::key, 2.0f);  // D
    proc->syncParametersNow();
    const auto after = proc->getPattern();
    bool sameRhythm = before.notes.size() == after.notes.size();
    for (size_t i = 0; sameRhythm && i < before.notes.size(); ++i) sameRhythm = before.notes[i].start == after.notes[i].start;
    check(sameRhythm, "key change keeps the rhythm");
    check(fenix::countOutOfScale(after, fenix::Scale(2, fenix::ScaleType::NaturalMinor)) == 0, "key change lands in D minor");

    // 4. Buttons + undo
    const auto h0 = fenix::patternHash(proc->getPattern());
    proc->regeneratePitch();
    check(fenix::patternHash(proc->getPattern()) != h0, "Regenerate Pitch changes the pattern");
    proc->undo();
    check(fenix::patternHash(proc->getPattern()) == h0, "Undo restores it exactly");
    proc->redo();
    proc->generateNew();
    proc->syncParametersNow();
    check(fenix::patternHash(proc->getPattern()) != h0, "Generate New gives a new pattern");

    // 5. Edits + locks survive a regenerate
    auto edited = proc->getPattern();
    edited.notes[0].pitch += 1;
    edited.notes[0].locked = true;
    const auto lockedNote = edited.notes[0];
    proc->commitEdit(edited);
    setParam(*proc, params::density, 0.9f);
    proc->syncParametersNow();
    bool kept = false;
    for (const auto& n : proc->getPattern().notes) kept = kept || (n.locked && n.start == lockedNote.start && n.pitch == lockedNote.pitch);
    check(kept, "an edited (locked) note survives a regeneration");

    // 6. State save -> load into a fresh instance reproduces the exact pattern
    juce::MemoryBlock state;
    proc->getStateInformation(state);
    auto proc2 = std::make_unique<FenixGrooveProcessor>();
    proc2->setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    proc2->syncParametersNow();  // must NOT regenerate over the restored pattern
    check(fenix::patternHash(proc2->getPattern()) == fenix::patternHash(proc->getPattern()), "save/restore reproduces the exact pattern (incl. edits)");

    // 7. Exports
    auto tmp = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("fenix_smoke");
    tmp.createDirectory();
    const auto mid = tmp.getChildFile("out.mid");
    check(proc->exportMidi(mid), "Export MIDI writes a file");
    juce::MemoryBlock data;
    mid.loadFileAsData(data);
    const auto* bytes = static_cast<const uint8_t*>(data.getData());
    const auto im = fenix::parseMidi(std::vector<uint8_t>(bytes, bytes + data.getSize()));
    check(im.ok && im.notes.size() == proc->getPattern().notes.size(), "exported MIDI contains every note");
    check(proc->writeTempMidi().existsAsFile(), "drag-and-drop temp MIDI file is created");

    const auto wav = tmp.getChildFile("out.wav");
    check(proc->exportWav(wav), "Export WAV writes a file");
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    if (auto reader = std::unique_ptr<juce::AudioFormatReader>(fm.createReaderFor(wav))) {
        juce::AudioBuffer<float> b(static_cast<int>(reader->numChannels), static_cast<int>(reader->lengthInSamples));
        reader->read(&b, 0, b.getNumSamples(), 0, true, true);
        const double expected = proc->getPattern().bars * 4 * 60.0 / proc->currentBpm.load() + 0.5;
        check(std::abs(reader->lengthInSamples / reader->sampleRate - expected) < 0.01, "WAV length = pattern + 0.5 s tail");
        check(b.getMagnitude(0, b.getNumSamples()) > 0.01f, "WAV is not silent");
    } else {
        check(false, "WAV can be read back");
    }

    // 8. Every genre x mode renders through the full plugin path
    for (int g = 0; g < 3; ++g)
        for (int m = 0; m < 2; ++m) {
            setParam(*proc, params::genre, static_cast<float>(g));
            setParam(*proc, params::mode, static_cast<float>(m));
            proc->syncParametersNow();
            check(!proc->getPattern().notes.empty(), juce::String("generates: ") + params::genreNames()[g] + (m ? " melody" : " bass"));
        }

    // 8b. RANGE at 0 turns the line into one repeated note, keeping the rhythm
    {
        proc->syncParametersNow();
        const auto beforeRange = proc->getPattern();
        setParam(*proc, params::range, 0.0f);
        proc->syncParametersNow();
        const auto flat = proc->getPattern();
        std::set<int> pitches;
        for (const auto& n : flat.notes)
            if (!n.locked) pitches.insert(n.pitch);  // locked (edited) notes are kept on purpose
        check(pitches.size() == 1, "RANGE 0% gives a one-note flat line (unlocked notes)");
        bool rangeRhythm = flat.notes.size() == beforeRange.notes.size();
        for (size_t i = 0; rangeRhythm && i < flat.notes.size(); ++i) rangeRhythm = flat.notes[i].start == beforeRange.notes[i].start;
        check(rangeRhythm, "RANGE keeps the rhythm unchanged");
        setParam(*proc, params::range, 1.0f);
        proc->syncParametersNow();
    }

    // 9. Editor opens, lays out and renders (and optional screenshot)
    {
        setParam(*proc, params::genre, 1.0f);
        setParam(*proc, params::mode, 0.0f);
        setParam(*proc, params::key, 5.0f);
        setParam(*proc, params::length, 3.0f);  // 8 bars
        proc->syncParametersNow();
        std::unique_ptr<juce::AudioProcessorEditor> ed(proc->createEditor());
        check(ed != nullptr && ed->getWidth() > 800, "editor opens at full size");

        // 10. Select all / copy / delete / paste, driven through the editor's keyboard handling
        PianoRoll* roll = nullptr;
        for (auto* c : ed->getChildren())
            if (auto* pr = dynamic_cast<PianoRoll*>(c)) roll = pr;
        check(roll != nullptr, "piano roll is present");
        if (roll != nullptr) {
            const auto cmd = juce::ModifierKeys::commandModifier;
            const size_t n = proc->getPattern().notes.size();
            ed->keyPressed(juce::KeyPress('a', cmd, 0));
            check(roll->selectionSize() == static_cast<int>(n), "Ctrl+A selects every note");
            check(roll->exportPattern().notes.size() == n, "selection exports every note for drag-to-DAW");
            const auto selFile = proc->writeTempMidi(roll->exportPattern(), "selection");
            const auto im2 = fenix::parseMidi([&] {
                juce::MemoryBlock selData;
                selFile.loadFileAsData(selData);
                return std::vector<uint8_t>(static_cast<const uint8_t*>(selData.getData()), static_cast<const uint8_t*>(selData.getData()) + selData.getSize());
            }());
            check(im2.ok && im2.notes.size() == n, "selection .mid file contains the selected notes");
            ed->keyPressed(juce::KeyPress('c', cmd, 0));
            ed->keyPressed(juce::KeyPress(juce::KeyPress::deleteKey));
            check(proc->getPattern().notes.empty(), "Delete removes the selection");
            ed->keyPressed(juce::KeyPress('v', cmd, 0));
            check(proc->getPattern().notes.size() == n, "Ctrl+V pastes the copied notes back");
            ed->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));
            ed->keyPressed(juce::KeyPress('a', cmd, 0));
        }
        const auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 1.0f);
        check(img.isValid(), "editor renders");
        if (screenshot.isNotEmpty()) {
            juce::File f(screenshot);
            f.deleteFile();
            juce::FileOutputStream os(f);
            juce::PNGImageFormat().writeImageToStream(img, os);
        }
    }

    proc2.reset();
    proc.reset();
    std::cout << (failures == 0 ? "\nALL SMOKE TESTS PASSED\n" : "\nSMOKE TESTS FAILED\n");
    return failures == 0 ? 0 : 1;
}
