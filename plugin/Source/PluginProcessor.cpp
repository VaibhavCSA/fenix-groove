#include "PluginProcessor.h"

#include <algorithm>
#include <cmath>

#include "Parameters.h"
#include "PluginEditor.h"
#include "fenix/MidiFile.h"

using namespace fenix;

namespace {

float pv(const juce::AudioProcessorValueTreeState& s, const juce::String& id) {
    return s.getRawParameterValue(id)->load();
}

bool sameKey(const GenerationParams& a, const GenerationParams& b) {
    return a.key == b.key && a.scale == b.scale && a.octave == b.octave;
}

bool feq(double a, double b) { return juce::exactlyEqual(a, b); }  // snapshot compare: exact on purpose

// Everything that changes the notes except key/scale/octave (remapped) and seed.
bool sameShape(const GenerationParams& a, const GenerationParams& b) {
    return a.genre == b.genre && a.subgenre == b.subgenre && a.mode == b.mode && a.bassStyle == b.bassStyle &&
           a.melodyStyle == b.melodyStyle && a.bars == b.bars && feq(a.density, b.density) && feq(a.swing, b.swing) &&
           feq(a.groove, b.groove) && feq(a.variation, b.variation) && feq(a.complexity, b.complexity) && feq(a.range, b.range) &&
           feq(a.humanise, b.humanise) && feq(a.gate, b.gate) && feq(a.velocity, b.velocity) && feq(a.glide, b.glide) &&
           a.allowChromatic == b.allowChromatic && a.fill == b.fill;
}

void normalise(Pattern& p) {
    const int end = p.lengthTicks();
    p.notes.erase(std::remove_if(p.notes.begin(), p.notes.end(), [end](const Note& n) { return n.start >= end || n.start < 0; }),
                  p.notes.end());
    std::sort(p.notes.begin(), p.notes.end(), [](const Note& a, const Note& b) { return a.start < b.start; });
    for (size_t i = 0; i < p.notes.size(); ++i) {
        Note& n = p.notes[i];
        n.pitch = juce::jlimit(0, 127, n.pitch);
        n.velocity = juce::jlimit(1, 127, n.velocity);
        const int limit = i + 1 < p.notes.size() ? p.notes[i + 1].start : end;
        n.length = juce::jlimit(1, juce::jmax(1, limit - n.start), n.length);
        if (n.step < 0 || n.step / kStepsPerBar >= p.bars) n.step = (n.start + kTicksPerStep / 2) / kTicksPerStep;
    }
}

}  // namespace

FenixGrooveProcessor::FenixGrooveProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMS", params::createLayout()) {
    pendingNotes.reserve(8192);
    audioNotes.reserve(8192);
    applied = readParams();
    setPattern(generate(applied), false);
    startTimerHz(20);
}

FenixGrooveProcessor::~FenixGrooveProcessor() { stopTimer(); }

GenerationParams FenixGrooveProcessor::readParams() const {
    GenerationParams p;
    p.genre = static_cast<Genre>(static_cast<int>(pv(apvts, params::genre)));
    p.subgenre = static_cast<Subgenre>(static_cast<int>(pv(apvts, params::subgenre)));
    p.mode = pv(apvts, params::mode) > 0.5f ? Mode::Melody : Mode::Bassline;
    const int style = static_cast<int>(pv(apvts, params::style));
    if (style > 0) {
        if (p.mode == Mode::Bassline) {
            if (style - 1 < static_cast<int>(BassStyle::Count)) p.bassStyle = static_cast<BassStyle>(style - 1);
        } else {
            p.melodyStyle = static_cast<MelodyStyle>(style - 1);
        }
    }
    p.key = static_cast<int>(pv(apvts, params::key));
    p.scale = static_cast<ScaleType>(static_cast<int>(pv(apvts, params::scale)));
    p.bars = params::kLengths[juce::jlimit(0, 5, static_cast<int>(pv(apvts, params::length)))];
    p.density = pv(apvts, params::density);
    p.swing = pv(apvts, params::swing);
    p.groove = pv(apvts, params::groove);
    p.variation = pv(apvts, params::variation);
    p.complexity = pv(apvts, params::complexity);
    p.range = pv(apvts, params::range);
    p.octave = static_cast<int>(pv(apvts, params::octave));
    p.humanise = pv(apvts, params::humanise);
    p.gate = pv(apvts, params::gate);
    p.velocity = pv(apvts, params::velocity);
    p.glide = pv(apvts, params::glide);
    p.allowChromatic = pv(apvts, params::chromatic) > 0.5f;
    p.fill = static_cast<FillType>(static_cast<int>(pv(apvts, params::fill)));
    p.bpm = currentBpm.load();
    p.seed = static_cast<uint64_t>(pv(apvts, params::seed));
    return p;
}

Scale FenixGrooveProcessor::currentScale() const {
    const auto p = readParams();
    return Scale(p.key, p.scale);
}

uint64_t FenixGrooveProcessor::randomSeed() {
    return static_cast<uint64_t>(juce::Random::getSystemRandom().nextInt64()) | 1ull;
}

// ---------------------------------------------------------------------------
// Parameter changes -> pattern updates (message thread, 20 Hz)
// Comparing snapshots (instead of reacting to listener callbacks) keeps this robust
// against hosts that restore state or automate from other threads.
void FenixGrooveProcessor::timerCallback() {
    const GenerationParams now = readParams();
    const bool seedChanged = now.seed != applied.seed;
    const bool keyChanged = !sameKey(now, applied);
    const bool shapeChanged = !sameShape(now, applied);
    if (!seedChanged && !keyChanged && !shapeChanged) return;

    Pattern current = getPattern();
    Pattern next;
    if (seedChanged) {
        next = applyLocks(generate(now), current, locks);
    } else if (shapeChanged) {
        next = applyLocks(generateWithSeeds(now, current.seeds), current, locks);
    } else {
        // Key / scale / octave only: remap the existing notes, rhythm and edits untouched (spec §7).
        next = changeKey(current, Scale(applied.key, applied.scale), baseRootMidi(applied.mode, applied.key, applied.octave),
                         Scale(now.key, now.scale), baseRootMidi(now.mode, now.key, now.octave));
    }
    next.bpm = now.bpm;
    applied = now;
    setPattern(std::move(next), true, /*coalesce knob drags*/ !seedChanged);
}

void FenixGrooveProcessor::setPattern(Pattern p, bool pushUndo, bool coalesce) {
    normalise(p);
    {
        const juce::ScopedLock sl(patternMutex);
        const auto nowMs = juce::Time::getMillisecondCounter();
        if (pushUndo && !(coalesce && nowMs - lastUndoPushMs < 600)) {
            undoStack.push_back(pattern);
            if (undoStack.size() > 64) undoStack.erase(undoStack.begin());
            redoStack.clear();
        }
        if (pushUndo) lastUndoPushMs = nowMs;
        pattern = std::move(p);
    }
    publish();
}

void FenixGrooveProcessor::publish() {
    const juce::ScopedLock sl(patternMutex);
    {
        const juce::SpinLock::ScopedLockType lock(publishLock);
        pendingNotes.assign(pattern.notes.begin(), pattern.notes.end());
        pendingLength = pattern.lengthTicks();
        ++pendingVersion;
    }
    ++patternVersion;
}

Pattern FenixGrooveProcessor::getPattern() const {
    const juce::ScopedLock sl(patternMutex);
    return pattern;
}

void FenixGrooveProcessor::generateNew() {
    // Changing the Seed parameter regenerates on the next timer tick, and the seed is
    // automatable/savable, so "the groove I liked" is always reproducible.
    auto* p = apvts.getParameter(params::seed);
    const int v = 1 + juce::Random::getSystemRandom().nextInt(999998);
    p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(v)));
}

void FenixGrooveProcessor::generateVariation() { setPattern(fenix::generateVariation(readParams(), getPattern(), randomSeed(), locks), true); }
void FenixGrooveProcessor::regenerateRhythm() { setPattern(fenix::regenerateRhythm(readParams(), getPattern(), randomSeed(), locks), true); }
void FenixGrooveProcessor::regeneratePitch() { setPattern(fenix::regeneratePitch(readParams(), getPattern(), randomSeed(), locks), true); }

void FenixGrooveProcessor::transpose(int degrees) {
    const auto p = readParams();
    setPattern(transposeDegrees(getPattern(), Scale(p.key, p.scale), baseRootMidi(p.mode, p.key, p.octave), degrees), true);
}

void FenixGrooveProcessor::commitEdit(Pattern edited) { setPattern(std::move(edited), true); }

void FenixGrooveProcessor::toggleBarLock(int bar) {
    {
        const juce::ScopedLock sl(patternMutex);
        if (!locks.bars.erase(bar)) locks.bars.insert(bar);
    }
    ++patternVersion;
}

std::set<int> FenixGrooveProcessor::lockedBars() const {
    const juce::ScopedLock sl(patternMutex);
    return locks.bars;
}

bool FenixGrooveProcessor::undo() {
    {
        const juce::ScopedLock sl(patternMutex);
        if (undoStack.empty()) return false;
        redoStack.push_back(pattern);
        pattern = undoStack.back();
        undoStack.pop_back();
    }
    publish();
    return true;
}

bool FenixGrooveProcessor::redo() {
    {
        const juce::ScopedLock sl(patternMutex);
        if (redoStack.empty()) return false;
        undoStack.push_back(pattern);
        pattern = redoStack.back();
        redoStack.pop_back();
    }
    publish();
    return true;
}

juce::String FenixGrooveProcessor::describe() const {
    const auto p = readParams();
    const auto pat = getPattern();
    const bool flats = prefersFlats(p.key, p.scale);
    return juce::String(pitchClassName(p.key, flats)) + " " + scaleName(p.scale) + "  |  " + juce::String(pat.bars) +
           " bars  |  " + juce::String(pat.notes.size()) + " notes  |  fill: " + fillName(static_cast<FillType>(pat.endFill)) +
           "  |  seed " + juce::String(static_cast<juce::int64>(p.seed)) +
           "  |  " + juce::String(currentBpm.load(), 1) + " BPM";
}

// ---------------------------------------------------------------------------
// Export
juce::File FenixGrooveProcessor::writeTempMidi() { return writeTempMidi(getPattern(), {}); }

juce::File FenixGrooveProcessor::writeTempMidi(const Pattern& pat, const juce::String& tag) {
    const auto p = readParams();
    const bool flats = prefersFlats(p.key, p.scale);
    juce::String name = "FENIX GROOVE " + juce::String(p.mode == Mode::Bassline ? "Bass " : "Melody ") +
                        pitchClassName(p.key, flats) + " " + scaleName(p.scale) + " " + juce::String(pat.bars) + "bar " +
                        juce::String(juce::roundToInt(currentBpm.load())) + "bpm" + (tag.isNotEmpty() ? " " + tag : "") + ".mid";
    auto dir = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("FenixGroove");
    dir.createDirectory();
    auto f = dir.getChildFile(juce::File::createLegalFileName(name));
    Pattern out = pat;
    out.bpm = currentBpm.load();
    const auto bytes = toMidiBytes(out, "FEN!X GROOVE");
    f.deleteFile();
    return f.replaceWithData(bytes.data(), bytes.size()) ? f : juce::File();
}

bool FenixGrooveProcessor::exportMidi(const juce::File& file) {
    Pattern p = getPattern();
    p.bpm = currentBpm.load();
    const auto bytes = toMidiBytes(p, "FEN!X GROOVE");
    file.deleteFile();
    return file.replaceWithData(bytes.data(), bytes.size());
}

bool FenixGrooveProcessor::exportWav(const juce::File& file) {
    const Pattern p = getPattern();
    const double sr = 44100.0;
    const double bpm = currentBpm.load();
    const double tps = bpm / 60.0 * kPPQ / sr;
    const int patternSamples = static_cast<int>(std::ceil(p.lengthTicks() / tps));
    const int total = patternSamples + static_cast<int>(sr * 0.5);  // release tail

    juce::AudioBuffer<float> buffer(2, total);
    buffer.clear();
    PreviewSynth s;
    constexpr int block = 64;
    s.prepare(sr, block);
    auto ev = std::make_unique<EventList<1024>>();
    const float level = pv(apvts, params::synthLevel), tone = pv(apvts, params::synthCutoff);

    for (int pos = 0; pos < total; pos += block) {
        const int n = juce::jmin(block, total - pos);
        const double t0 = pos * tps;
        scheduleBlock(p.notes, p.lengthTicks(), t0, t0 + n * tps, tps, n, false, *ev);
        int cur = 0;
        for (int i = 0; i < ev->count; ++i) {
            const auto& e = ev->ev[static_cast<size_t>(i)];
            s.render(buffer.getWritePointer(0, pos + cur), buffer.getWritePointer(1, pos + cur), e.sample - cur, level, tone);
            cur = e.sample;
            const bool legato = !e.on && e.glide && i + 1 < ev->count && ev->ev[static_cast<size_t>(i + 1)].on &&
                                ev->ev[static_cast<size_t>(i + 1)].sample == e.sample;
            if (e.on) s.noteOn(e.pitch, e.velocity / 127.0f, i > 0 && ev->ev[static_cast<size_t>(i - 1)].glide && !ev->ev[static_cast<size_t>(i - 1)].on && ev->ev[static_cast<size_t>(i - 1)].sample == e.sample);
            else s.noteOff(legato);
        }
        s.render(buffer.getWritePointer(0, pos + cur), buffer.getWritePointer(1, pos + cur), n - cur, level, tone);
    }

    file.deleteFile();
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream>(file);
    if (!static_cast<juce::FileOutputStream*>(stream.get())->openedOk()) return false;
    juce::WavAudioFormat wav;
    auto writer = wav.createWriterFor(stream, juce::AudioFormatWriterOptions{}.withSampleRate(sr).withNumChannels(2).withBitsPerSample(24));
    if (writer == nullptr) return false;
    return writer->writeFromAudioSampleBuffer(buffer, 0, total);
}

// ---------------------------------------------------------------------------
// Audio
void FenixGrooveProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    synth.prepare(sampleRate, samplesPerBlock);
    wasPlaying = false;
    soundingPitch = -1;
}

bool FenixGrooveProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void FenixGrooveProcessor::allNotesOff(juce::MidiBuffer& midi, int sample) {
    if (soundingPitch >= 0) midi.addEvent(juce::MidiMessage::noteOff(1, soundingPitch), sample);
    midi.addEvent(juce::MidiMessage::allNotesOff(1), sample);
    soundingPitch = -1;
    synth.noteOff(false);
}

void FenixGrooveProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    midi.clear();  // the plugin is the MIDI source; incoming notes are not passed through
    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0) return;

    {
        const juce::SpinLock::ScopedTryLockType lock(publishLock);
        if (lock.isLocked() && pendingVersion != audioVersion) {
            audioNotes.assign(pendingNotes.begin(), pendingNotes.end());  // within reserved capacity
            audioLength = pendingLength;
            audioVersion = pendingVersion;
        }
    }

    bool hostPlaying = false;
    double hostPpq = 0.0, hostBpm = 0.0;
    if (auto* ph = getPlayHead()) {
        if (auto pos = ph->getPosition()) {
            hostPlaying = pos->getIsPlaying();
            if (auto ppq = pos->getPpqPosition()) hostPpq = *ppq;
            else hostPlaying = false;
            if (auto b = pos->getBpm()) hostBpm = *b;
        }
    }
    const bool sync = pv(apvts, params::syncBpm) > 0.5f;
    const double bpm = (sync && hostBpm > 1.0) ? hostBpm : static_cast<double>(pv(apvts, params::bpm));
    currentBpm.store(bpm);

    const bool playing = hostPlaying || internalPlaying.load();
    const double sr = getSampleRate() > 0 ? getSampleRate() : 44100.0;
    const double tps = bpm / 60.0 * kPPQ / sr;
    float* left = buffer.getWritePointer(0);
    float* right = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : nullptr;
    const float level = pv(apvts, params::synthLevel), tone = pv(apvts, params::synthCutoff);

    if (!playing || audioLength <= 0) {
        if (wasPlaying) allNotesOff(midi, 0);
        wasPlaying = false;
        playheadTick.store(-1.0);
        synth.render(left, right, numSamples, level, tone);  // let the release ring out
        return;
    }

    const double t0 = hostPlaying ? hostPpq * kPPQ : internalTick;
    if (!wasPlaying || std::abs(t0 - expectedTick) > 2.0) {  // start or jump (loop/locate)
        if (wasPlaying) allNotesOff(midi, 0);
        else synth.reset();
    }
    const double t1 = t0 + numSamples * tps;
    scheduleBlock(audioNotes, audioLength, t0, t1, tps, numSamples, true, events);

    int cur = 0;
    for (int i = 0; i < events.count; ++i) {
        const auto& e = events.ev[static_cast<size_t>(i)];
        synth.render(left + cur, right ? right + cur : nullptr, e.sample - cur, level, tone);
        cur = e.sample;
        if (e.on) {
            const bool legato = i > 0 && !events.ev[static_cast<size_t>(i - 1)].on && events.ev[static_cast<size_t>(i - 1)].glide &&
                                events.ev[static_cast<size_t>(i - 1)].sample == e.sample;
            midi.addEvent(juce::MidiMessage::noteOn(1, e.pitch, static_cast<juce::uint8>(e.velocity)), e.sample);
            synth.noteOn(e.pitch, e.velocity / 127.0f, legato);
            soundingPitch = e.pitch;
        } else {
            const bool legatoFollows = e.glide && i + 1 < events.count && events.ev[static_cast<size_t>(i + 1)].on &&
                                       events.ev[static_cast<size_t>(i + 1)].sample == e.sample;
            midi.addEvent(juce::MidiMessage::noteOff(1, e.pitch), e.sample);
            if (soundingPitch == e.pitch) {
                synth.noteOff(legatoFollows);
                soundingPitch = -1;
            }
        }
    }
    synth.render(left + cur, right ? right + cur : nullptr, numSamples - cur, level, tone);

    wasPlaying = true;
    expectedTick = t1;
    if (!hostPlaying) internalTick = t1;
    playheadTick.store(std::fmod(t0, static_cast<double>(audioLength)));
}

// ---------------------------------------------------------------------------
// State: parameters + the exact pattern (including edits/locks) + seeds.
void FenixGrooveProcessor::getStateInformation(juce::MemoryBlock& destData) {
    juce::ValueTree root("FENIX_GROOVE_STATE");
    root.setProperty("stateVersion", kStateVersion, nullptr);
    root.addChild(apvts.copyState(), -1, nullptr);

    const Pattern p = getPattern();
    juce::ValueTree pt("PATTERN");
    pt.setProperty("bars", p.bars, nullptr);
    pt.setProperty("endFill", p.endFill, nullptr);
    pt.setProperty("midFill", p.midFill, nullptr);
    pt.setProperty("seedRhythm", juce::String(static_cast<juce::uint64>(p.seeds.rhythm)), nullptr);
    pt.setProperty("seedPitch", juce::String(static_cast<juce::uint64>(p.seeds.pitch)), nullptr);
    pt.setProperty("seedVariation", juce::String(static_cast<juce::uint64>(p.seeds.variation)), nullptr);
    pt.setProperty("seedHumanise", juce::String(static_cast<juce::uint64>(p.seeds.humanise)), nullptr);
    juce::StringArray lb;
    for (int b : lockedBars()) lb.add(juce::String(b));
    pt.setProperty("lockedBars", lb.joinIntoString(","), nullptr);
    for (const Note& n : p.notes) {
        juce::ValueTree nt("N");
        nt.setProperty("p", n.pitch, nullptr);
        nt.setProperty("s", n.start, nullptr);
        nt.setProperty("l", n.length, nullptr);
        nt.setProperty("v", n.velocity, nullptr);
        nt.setProperty("g", n.glide, nullptr);
        nt.setProperty("k", n.locked, nullptr);
        nt.setProperty("st", n.step, nullptr);
        pt.addChild(nt, -1, nullptr);
    }
    root.addChild(pt, -1, nullptr);
    if (auto xml = root.createXml()) copyXmlToBinary(*xml, destData);
}

void FenixGrooveProcessor::setStateInformation(const void* data, int sizeInBytes) {
    auto xml = getXmlFromBinary(data, sizeInBytes);
    if (xml == nullptr) return;
    const auto root = juce::ValueTree::fromXml(*xml);
    if (!root.isValid()) return;
    const auto paramsTree = root.getChildWithName(apvts.state.getType());
    if (paramsTree.isValid()) apvts.replaceState(paramsTree);

    const auto pt = root.getChildWithName("PATTERN");
    if (pt.isValid()) {
        auto u64 = [&](const char* id) { return static_cast<uint64_t>(pt.getProperty(id).toString().getLargeIntValue()); };
        Pattern p;
        p.bars = pt.getProperty("bars", 4);
        p.endFill = pt.getProperty("endFill", 0);
        p.midFill = pt.getProperty("midFill", 0);
        p.seeds = {u64("seedRhythm"), u64("seedPitch"), u64("seedVariation"), u64("seedHumanise")};
        for (const auto& nt : pt) {
            Note n;
            n.pitch = nt.getProperty("p");
            n.start = nt.getProperty("s");
            n.length = nt.getProperty("l");
            n.velocity = nt.getProperty("v");
            n.glide = nt.getProperty("g");
            n.locked = nt.getProperty("k");
            n.step = nt.getProperty("st", -1);
            p.notes.push_back(n);
        }
        {
            const juce::ScopedLock sl(patternMutex);
            locks.bars.clear();
            for (const auto& s : juce::StringArray::fromTokens(pt.getProperty("lockedBars").toString(), ",", ""))
                if (s.isNotEmpty()) locks.bars.insert(s.getIntValue());
        }
        applied = readParams();  // the restored pattern already matches these parameters
        p.bpm = currentBpm.load();
        setPattern(std::move(p), false);
    } else {
        applied = readParams();
        setPattern(generate(applied), false);
    }
}

juce::AudioProcessorEditor* FenixGrooveProcessor::createEditor() { return new FenixGrooveEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new FenixGrooveProcessor(); }
