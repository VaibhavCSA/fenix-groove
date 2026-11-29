// Headless "fake host": drives the real FenixGrooveProcessor the way a DAW does
// and checks the things a producer would notice. Exit code 0 = all good.
//   FenixGrooveSmokeTest [screenshot.png]
#include <cmath>
#include <algorithm>
#include <map>
#include <set>

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "../Source/Parameters.h"
#include "../Source/PianoRoll.h"
#include "../Source/PluginProcessor.h"
#include "fenix/Analysis.h"
#include "fenix/MidiFile.h"
#include "fenix/PitchDetect.h"
#include "fenix/StyleDNA.h"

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

    // 10. v0.4 - Style DNA: UKG / 2-Step under EDM moves the knobs and plays chord stabs
    {
        // start clean: earlier tests locked bars / notes, and user locks always survive regeneration
        for (int b : proc->lockedBars()) proc->toggleBarLock(b);
        auto unlocked = proc->getPattern();
        for (auto& n : unlocked.notes) n.locked = false;
        proc->commitEdit(unlocked);
        setParam(*proc, params::genre, 2.0f);
        setParam(*proc, params::subgenre, static_cast<float>(fenix::Subgenre::UKG2Step));
        setParam(*proc, params::mode, 1.0f);
        setParam(*proc, params::style, 0.0f);
        proc->syncParametersNow();  // new DNA: knobs move to the style's home
        proc->syncParametersNow();  // ... and the pattern regenerates with them
        const auto dna = proc->effectiveStyle();
        check(dna != nullptr && dna->name == "UKG 2-Step", "UKG / 2-Step subgenre selects the UKG Style DNA");
        check(std::abs(proc->apvts.getRawParameterValue(params::swing)->load() - 0.65f) < 0.01f, "UKG sets SWING to its shuffle (65%)");
        const auto ukg = proc->getPattern();
        std::map<int, int> voices;
        for (const auto& n : ukg.notes)
            if (!n.locked) ++voices[n.start];  // an earlier test locked one edited note
        int chords = 0;
        for (const auto& [st, v] : voices) chords += v >= 3;
        check(!voices.empty() && chords == static_cast<int>(voices.size()), "UKG melody = chord stabs (3-4 notes per hit)");
        check(!fenix::hasOverlaps(ukg), "stab voices are not truncated or overlapping");

        // chords leave the plugin as simultaneous MIDI notes and sound (poly engine)
        proc->internalPlaying.store(true);
        juce::AudioBuffer<float> buf(2, 512);
        juce::MidiBuffer midi;
        int maxStack = 0;
        float peak = 0.0f;
        for (int i = 0; i < static_cast<int>(4.0 * 48000 / 512); ++i) {
            midi.clear();
            proc->processBlock(buf, midi);
            std::map<int, int> at;
            for (const auto m : midi)
                if (m.getMessage().isNoteOn()) maxStack = juce::jmax(maxStack, ++at[m.samplePosition]);
            peak = juce::jmax(peak, buf.getMagnitude(0, 512));
        }
        check(maxStack >= 3, "chord notes go out on the same sample (" + juce::String(maxStack) + " at once)");
        check(peak > 0.01f && peak < 1.0f, "chords are audible and do not clip (peak " + juce::String(peak, 3) + ")");

        setParam(*proc, params::styleDna, 2.0f);  // Rolling Tech House
        proc->syncParametersNow();
        check(proc->effectiveStyle() != nullptr && proc->effectiveStyle()->name == "Rolling Tech House", "STYLE DNA picks a built-in style");
        setParam(*proc, params::styleDna, 0.0f);
        proc->syncParametersNow();
        proc->syncParametersNow();

        // Learn a style from a MIDI clip (here: the UKG stabs we just made)
        const auto ref = proc->writeTempMidi(ukg, "reference");
        juce::String msg;
        const bool learnedOk = proc->learnStyleFromMidi(ref, msg);
        check(learnedOk, "learn a style from a .mid: " + msg);
        check(static_cast<int>(proc->apvts.getRawParameterValue(params::styleDna)->load()) == params::kStyleLearned,
              "learning switches STYLE DNA to the learned style");
        const auto learned = proc->learnedStyle();
        check(learned != nullptr && learned->melodyStyle == fenix::MelodyStyle::Stabs, "learned style recognises chord stabs");
        check(FenixGrooveProcessor::styleLibrary().getChildFile(ref.getFileNameWithoutExtension() + ".fgstyle").existsAsFile(),
              "learned style is saved to the style library");
        proc->syncParametersNow();
        proc->syncParametersNow();
        const auto fromLearned = proc->getPattern();
        check(!fromLearned.notes.empty() && learned != nullptr && fenix::referenceSimilarity(fromLearned, *learned) <= fenix::kMaxReferenceSimilarity,
              "patterns from a learned style never copy the reference");
    }

    // 10b. Regression: GENERATE must give new notes (v0.4.0 report: "the notes are the same")
    {
        for (int which = 0; which < 2; ++which) {
            setParam(*proc, params::styleDna, which == 0 ? 0.0f : static_cast<float>(params::kStyleLearned));
            setParam(*proc, params::subgenre, static_cast<float>(fenix::Subgenre::UKG2Step));
            proc->syncParametersNow();
            proc->syncParametersNow();
            std::set<uint64_t> hashes;
            std::set<std::vector<int>> pitchLines;
            for (int i = 0; i < 5; ++i) {
                proc->generateNew();
                proc->syncParametersNow();
                const auto pt = proc->getPattern();
                hashes.insert(fenix::patternHash(pt));
                std::vector<int> line;
                for (const auto& n : pt.notes) line.push_back(n.pitch);
                pitchLines.insert(line);
            }
            check(hashes.size() == 5 && pitchLines.size() == 5,
                  juce::String("5 x GENERATE = 5 different note sets (") + (which == 0 ? "UKG stabs" : "learned style") + ")");
        }
        check(proc->apvts.getRawParameterValue(params::range)->load() >= 0.4f, "a style never sets RANGE near-flat");
        setParam(*proc, params::styleDna, 0.0f);
        proc->syncParametersNow();
    }

    // 11. v0.4 - SOUND panel: load a one-shot, detect its root, play it at the right pitch
    {
        const auto wavFile = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("fenix_a440.wav");
        {
            juce::AudioBuffer<float> tone(1, 44100 * 3);
            for (int i = 0; i < tone.getNumSamples(); ++i)
                tone.setSample(0, i, 0.5f * static_cast<float>(std::sin(2.0 * juce::MathConstants<double>::pi * 440.0 * i / 44100.0)));
            wavFile.deleteFile();
            std::unique_ptr<juce::OutputStream> os = std::make_unique<juce::FileOutputStream>(wavFile);
            auto w = juce::WavAudioFormat().createWriterFor(os, juce::AudioFormatWriterOptions{}.withSampleRate(44100.0).withNumChannels(1).withBitsPerSample(16));
            w->writeFromAudioSampleBuffer(tone, 0, tone.getNumSamples());
        }
        juce::String msg;
        const bool loadedOk = proc->loadSample(wavFile, msg);
        check(loadedOk, "load a WAV one-shot: " + msg);
        const auto si = proc->sampleInfo();
        check(si.loaded && si.pitch.ok && si.pitch.note == 69 && std::abs(si.pitch.cents) < 5.0, "detects the sample's root key (A4)");
        check(proc->apvts.getRawParameterValue(params::soundSource)->load() > 0.5f, "loading a sample switches SOUND to SAMPLE");

        // one long A5 note: the A4 sample must play an octave up (880 Hz), at host rate 48 kHz
        auto playedNote = [&] {
            juce::AudioBuffer<float> buf(2, 512);
            juce::MidiBuffer midi;
            std::vector<float> cap;
            proc->internalPlaying.store(false);  // stop, let the release ring out, start again
            for (int i = 0; i < 40; ++i) midi.clear(), proc->processBlock(buf, midi);
            proc->internalPlaying.store(true);
            for (int i = 0; i < static_cast<int>(3.0 * 48000 / 512); ++i) {
                midi.clear();
                proc->processBlock(buf, midi);
                cap.insert(cap.end(), buf.getReadPointer(0), buf.getReadPointer(0) + 512);
            }
            // start at the first note-on in the capture (it may begin in the gap between loops)
            size_t first = 0;
            while (first + 1 < cap.size() && std::abs(cap[first]) < 0.02f) ++first;
            return fenix::detectPitch(cap.data() + first, static_cast<int>(cap.size() - first), 48000.0);
        };
        setParam(*proc, params::styleDna, 0.0f);
        setParam(*proc, params::length, 0.0f);  // 1 bar
        proc->syncParametersNow();
        proc->syncParametersNow();
        fenix::Pattern one = proc->getPattern();
        one.notes.clear();
        fenix::Note n;
        n.pitch = 81, n.start = 0, n.length = one.lengthTicks(), n.velocity = 110, n.step = 0;
        one.notes.push_back(n);
        proc->commitEdit(one);
        auto heard = playedNote();
        check(heard.ok && heard.note == 81 && std::abs(heard.cents) < 10.0,
              "A4 sample played on A5 sounds at A5 (" + juce::String(fenix::noteName(heard.note)) + " " + juce::String(heard.cents, 1) + " c)");
        setParam(*proc, params::tune, -12.0f);
        heard = playedNote();
        check(heard.ok && heard.note == 69, "TUNE -12 drops it an octave (" + juce::String(fenix::noteName(heard.note)) + ")");
        setParam(*proc, params::tune, 0.0f);
        setParam(*proc, params::sampleRoot, static_cast<float>(57 - params::kRootLowestMidi + 1));  // tell it the sample is A3
        heard = playedNote();
        check(heard.ok && heard.note == 93, "ROOT override retunes the sampler (" + juce::String(fenix::noteName(heard.note)) + ")");
        setParam(*proc, params::sampleRoot, 0.0f);

        {  // editing while a note sounds must not leave it stuck in the DAW
            juce::AudioBuffer<float> buf(2, 512);
            juce::MidiBuffer midi;
            std::map<int, int> open;
            auto play = [&](int blocks) {
                for (int i = 0; i < blocks; ++i) {
                    midi.clear();
                    proc->processBlock(buf, midi);
                    for (const auto m : midi) {
                        const auto msg = m.getMessage();
                        if (msg.isNoteOn()) ++open[msg.getNoteNumber()];
                        else if (msg.isNoteOff() && open[msg.getNoteNumber()] > 0) --open[msg.getNoteNumber()];
                    }
                }
            };
            play(static_cast<int>(2.2 * 48000 / 512));  // > 1 loop: the A5 note is now held
            const bool held = open[81] > 0;
            fenix::Pattern other = one;
            other.notes[0].pitch = 70;
            proc->commitEdit(other);  // swap the pattern under the sounding note
            play(static_cast<int>(4.0 * 48000 / 512));
            check(held && open[81] == 0, "editing while a note sounds sends its note-off (no stuck notes)");
            proc->commitEdit(one);
        }

        const auto wav2 = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("fenix_sample_export.wav");
        check(proc->exportWav(wav2), "Export WAV renders with the sample");
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        if (std::unique_ptr<juce::AudioFormatReader> rd{fm.createReaderFor(wav2)}) {
            juce::AudioBuffer<float> b(2, static_cast<int>(rd->lengthInSamples));
            rd->read(&b, 0, b.getNumSamples(), 0, true, true);
            const auto p = fenix::detectPitch(b.getReadPointer(0), b.getNumSamples(), rd->sampleRate);
            check(p.ok && p.note == 81, "exported WAV is the sample at the played pitch");
        } else {
            check(false, "sample WAV export can be read back");
        }

        // state: learned style + sample path come back with the session
        juce::MemoryBlock st;
        proc->getStateInformation(st);
        auto proc3 = std::make_unique<FenixGrooveProcessor>();
        proc3->setStateInformation(st.getData(), static_cast<int>(st.getSize()));
        check(proc3->learnedStyle() != nullptr && proc3->sampleInfo().loaded && proc3->sampleInfo().pitch.note == 69,
              "save/restore keeps the learned style and the loaded sample");
        check(fenix::patternHash(proc3->getPattern()) == fenix::patternHash(proc->getPattern()), "restore keeps the pattern exactly");

        // back to defaults for the screenshot
        proc->clearSample();
        proc->internalPlaying.store(false);
        setParam(*proc, params::subgenre, 0.0f);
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
