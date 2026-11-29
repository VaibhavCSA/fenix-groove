#include "PluginProcessor.h"

#include <algorithm>
#include <cmath>

#include "Parameters.h"
#include "PluginEditor.h"
#include "fenix/Editing.h"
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
           a.allowChromatic == b.allowChromatic && a.fill == b.fill && a.style == b.style;
}

// Stacked chord voices can exceed full scale; tanh is transparent at normal levels.
void softClip(juce::AudioBuffer<float>& b) {
    for (int c = 0; c < b.getNumChannels(); ++c) {
        auto* d = b.getWritePointer(c);
        for (int i = 0; i < b.getNumSamples(); ++i) d[i] = std::tanh(d[i]);
    }
}

}  // namespace

FenixGrooveProcessor::FenixGrooveProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMS", params::createLayout()) {
    pendingNotes.reserve(8192);
    audioNotes.reserve(8192);
    applied = readParams();
    lastDna = effectiveStyle();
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
    p.style = styleAt(static_cast<int>(pv(apvts, params::styleDna)));
    return p;
}

// ---------------------------------------------------------------------------
// Style DNA
StylePtr FenixGrooveProcessor::styleAt(int index) const {
    if (index >= 1 && index <= static_cast<int>(BuiltinStyle::Count)) return builtinStyle(static_cast<BuiltinStyle>(index - 1));
    if (index == params::kStyleLearned) return learnedStyle();
    return nullptr;  // genre default (UKG / 2-Step brings its own DNA inside the generator)
}

StylePtr FenixGrooveProcessor::learnedStyle() const {
    const juce::ScopedLock sl(styleMutex);
    return learned;
}

void FenixGrooveProcessor::setLearned(StylePtr s) {
    const juce::ScopedLock sl(styleMutex);
    learned = std::move(s);
}

StylePtr FenixGrooveProcessor::effectiveStyle() const {
    const auto p = readParams();
    return p.style ? p.style : styleForSubgenre(p.subgenre);
}

void FenixGrooveProcessor::setParam(const juce::String& id, float value) {
    if (auto* p = apvts.getParameter(id)) p->setValueNotifyingHost(p->convertTo0to1(value));
}

// Picking a style sets the knobs to where that style lives; every knob stays editable.
void FenixGrooveProcessor::applyStyleSuggestions(const StyleDNA& d) {
    setParam(params::swing, static_cast<float>(d.swing));
    setParam(params::gate, static_cast<float>(d.gate));
    setParam(params::density, static_cast<float>(d.density));
    // >= 0.4: styles learned with v0.4.0 stored a near-flat range ("every pattern the same notes")
    setParam(params::range, static_cast<float>(std::max(0.4, d.range)));
    setParam(params::glide, static_cast<float>(d.glide));
    setParam(params::groove, static_cast<float>(d.groove));
    setParam(params::bpm, static_cast<float>(d.bpm));
}

juce::File FenixGrooveProcessor::styleLibrary() {
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("FenixGroove").getChildFile("Styles");
}

juce::Array<juce::File> FenixGrooveProcessor::savedStyles() {
    auto files = styleLibrary().findChildFiles(juce::File::findFiles, false, "*.fgstyle");
    files.sort();
    return files;
}

bool FenixGrooveProcessor::learnStyleFromMidi(const juce::File& f, juce::String& message) {
    juce::MemoryBlock mb;
    if (!f.loadFileAsData(mb)) return message = "Could not read " + f.getFileName(), false;
    const auto* b = static_cast<const uint8_t*>(mb.getData());
    const MidiImport im = parseMidi(std::vector<uint8_t>(b, b + mb.getSize()));
    if (!im.ok || im.notes.size() < 4) return message = "No usable notes in " + f.getFileName() + (im.error.empty() ? "" : " (" + juce::String(im.error) + ")"), false;
    auto d = std::make_shared<StyleDNA>(learnStyle(im.notes, im.ppq, f.getFileNameWithoutExtension().toStdString()));
    if (im.bpm > 40.0 && im.bpm < 220.0) d->bpm = im.bpm;
    auto lib = styleLibrary();
    lib.createDirectory();
    lib.getChildFile(juce::File::createLegalFileName(f.getFileNameWithoutExtension()) + ".fgstyle").replaceWithText(serialiseStyle(*d));
    const bool stabs = d->melodyStyle == MelodyStyle::Stabs;
    setLearned(d);
    if (stabs) setParam(params::mode, 1.0f);  // chords are a melody part
    setParam(params::styleDna, static_cast<float>(params::kStyleLearned));
    message = "Learned \"" + f.getFileNameWithoutExtension() + "\": " + juce::String(d->referenceBars) + " bars, swing " +
              juce::String(juce::roundToInt(d->swing * 100)) + "%, " + (stabs ? "chord stabs" : "single line") +
              ". New patterns borrow its feel, never its notes. Saved to your style library.";
    return true;
}

bool FenixGrooveProcessor::loadStyleFile(const juce::File& f, juce::String& message) {
    StyleDNA d;
    if (!parseStyle(f.loadFileAsString().toStdString(), d)) return message = f.getFileName() + " is not a FEN!X style", false;
    setLearned(std::make_shared<const StyleDNA>(d));
    setParam(params::styleDna, static_cast<float>(params::kStyleLearned));
    message = "Style \"" + juce::String(d.name) + "\" loaded";
    return true;
}

// ---------------------------------------------------------------------------
// SOUND panel
bool FenixGrooveProcessor::loadSample(const juce::File& f, juce::String& message, bool fromState) {
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(fm.createReaderFor(f));
    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->sampleRate <= 0)
        return message = "Can't read " + f.getFileName() + " (WAV, AIFF, FLAC or OGG one-shots)", false;
    const int len = static_cast<int>(std::min<juce::int64>(reader->lengthInSamples, static_cast<juce::int64>(reader->sampleRate * 30.0)));
    const int ch = static_cast<int>(juce::jlimit(1u, 2u, reader->numChannels));
    auto data = std::make_shared<SampleData>();
    data->sampleRate = reader->sampleRate;
    data->audio.setSize(ch, len);
    reader->read(&data->audio, 0, len, 0, true, ch > 1);
    const float peak = data->audio.getMagnitude(0, len);
    if (peak < 1e-5f) return message = f.getFileName() + " is silent", false;
    data->audio.applyGain(0.9f / peak);

    std::vector<float> mono(static_cast<size_t>(len));
    for (int i = 0; i < len; ++i) {
        float v = 0.0f;
        for (int c = 0; c < ch; ++c) v += data->audio.getSample(c, i);
        mono[static_cast<size_t>(i)] = v / static_cast<float>(ch);
    }
    SampleInfo si;
    si.file = f;
    si.loaded = true;
    si.seconds = len / data->sampleRate;
    si.pitch = detectPitch(mono.data(), len, data->sampleRate);
    if (si.pitch.ok) data->detectedNote = si.pitch.note, data->detectedCents = si.pitch.cents;
    si.peaks.assign(400, 0.0f);
    for (int i = 0; i < len; ++i) {
        auto& pk = si.peaks[static_cast<size_t>(static_cast<juce::int64>(i) * 400 / len)];
        pk = juce::jmax(pk, std::abs(mono[static_cast<size_t>(i)]));
    }

    std::shared_ptr<const SampleData> sp = data;
    {
        const juce::ScopedLock sl(sampleMutex);
        info = std::move(si);
        sampleMsg = sp;
        keepAlive.push_back(sp);
        if (keepAlive.size() > 4) keepAlive.erase(keepAlive.begin());
    }
    {
        const juce::SpinLock::ScopedLockType lock(publishLock);
        pendingSample = sp;
    }
    if (!fromState) {
        setParam(params::sampleRoot, 0.0f);   // new sample: back to the detected root
        setParam(params::soundSource, 1.0f);  // and hear it straight away
    }
    const auto& r = sampleInfo().pitch;
    message = f.getFileName() + ": " +
              (!r.ok ? juce::String("no clear pitch - set ROOT by hand")
                     : r.isChord ? "chord " + juce::String(r.chordName) + ", root " + juce::String(noteName(r.note))
                                 : "root " + juce::String(noteName(r.note)) + " " + (r.cents >= 0 ? "+" : "") +
                                       juce::String(juce::roundToInt(r.cents)) + " c");
    ++sampleVersion;
    return true;
}

void FenixGrooveProcessor::clearSample() {
    {
        const juce::ScopedLock sl(sampleMutex);
        info = {};
        sampleMsg.reset();
    }
    {
        const juce::SpinLock::ScopedLockType lock(publishLock);
        pendingSample.reset();
    }
    setParam(params::soundSource, 0.0f);
    ++sampleVersion;
}

FenixGrooveProcessor::SampleInfo FenixGrooveProcessor::sampleInfo() const {
    const juce::ScopedLock sl(sampleMutex);
    return info;
}

int FenixGrooveProcessor::effectiveRootNote() const {
    const int idx = static_cast<int>(pv(apvts, params::sampleRoot));
    if (idx > 0) return idx + params::kRootLowestMidi - 1;
    const auto si = sampleInfo();
    return si.loaded && si.pitch.ok ? si.pitch.note : 60;
}

SoundSettings FenixGrooveProcessor::readSound() const {
    SoundSettings s;
    s.useSample = pv(apvts, params::soundSource) > 0.5f;
    s.level = pv(apvts, params::synthLevel);
    s.tone = pv(apvts, params::synthCutoff);
    s.tune = static_cast<int>(pv(apvts, params::tune));
    s.fine = pv(apvts, params::fine);
    s.releaseMs = pv(apvts, params::release);
    const int idx = static_cast<int>(pv(apvts, params::sampleRoot));
    s.rootOverride = idx > 0 ? idx + params::kRootLowestMidi - 1 : -1;
    return s;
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
    const StylePtr dna = now.style ? now.style : styleForSubgenre(now.subgenre);
    if (dna != lastDna) {  // a new style: move the knobs to its home, regenerate next tick
        lastDna = dna;
        if (dna) {
            applyStyleSuggestions(*dna);
            return;
        }
    }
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
    normalisePattern(p);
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
    const double tail = juce::jmax(0.5, pv(apvts, params::release) / 1000.0 + 0.1);
    const int total = patternSamples + static_cast<int>(sr * tail);  // release tail

    juce::AudioBuffer<float> buffer(2, total);
    buffer.clear();
    constexpr int block = 64;
    auto eng = std::make_unique<SoundEngine>();  // the same engine as live playback
    eng->prepare(sr, block);
    std::shared_ptr<const SampleData> smp;
    {
        const juce::ScopedLock sl(sampleMutex);
        smp = sampleMsg;
    }
    eng->setSample(smp.get());
    eng->setSettings(readSound());
    auto ev = std::make_unique<EventList<1024>>();

    for (int pos = 0; pos < total; pos += block) {
        const int n = juce::jmin(block, total - pos);
        const double t0 = pos * tps;
        scheduleBlock(p.notes, p.lengthTicks(), t0, t0 + n * tps, tps, n, false, *ev);
        int cur = 0;
        for (int i = 0; i < ev->count; ++i) {
            const auto& e = ev->ev[static_cast<size_t>(i)];
            eng->render(buffer.getWritePointer(0, pos + cur), buffer.getWritePointer(1, pos + cur), e.sample - cur);
            cur = e.sample;
            if (e.on) {
                const auto* prev = i > 0 ? &ev->ev[static_cast<size_t>(i - 1)] : nullptr;
                eng->noteOn(e.pitch, e.velocity / 127.0f, prev && !prev->on && prev->glide && prev->sample == e.sample);
            } else {
                const bool legato = e.glide && i + 1 < ev->count && ev->ev[static_cast<size_t>(i + 1)].on &&
                                    ev->ev[static_cast<size_t>(i + 1)].sample == e.sample;
                eng->noteOff(e.pitch, legato);
            }
        }
        eng->render(buffer.getWritePointer(0, pos + cur), buffer.getWritePointer(1, pos + cur), n - cur);
    }
    for (int c = 0; c < 2; ++c) {  // gentle safety saturation for stacked chord voices
        auto* d = buffer.getWritePointer(c);
        for (int i = 0; i < total; ++i) d[i] = std::tanh(d[i]);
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
    engine.prepare(sampleRate, samplesPerBlock);
    wasPlaying = false;
    sounding.fill(false);
}

bool FenixGrooveProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void FenixGrooveProcessor::allNotesOff(juce::MidiBuffer& midi, int sample) {
    for (int n = 0; n < 128; ++n)
        if (sounding[static_cast<size_t>(n)]) midi.addEvent(juce::MidiMessage::noteOff(1, n), sample);
    midi.addEvent(juce::MidiMessage::allNotesOff(1), sample);
    sounding.fill(false);
    engine.allOff();
}

void FenixGrooveProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    midi.clear();  // the plugin is the MIDI source; incoming notes are not passed through
    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0) return;

    bool swapped = false;
    {
        const juce::SpinLock::ScopedTryLockType lock(publishLock);
        if (lock.isLocked() && pendingVersion != audioVersion) {
            swapped = true;
            audioNotes.assign(pendingNotes.begin(), pendingNotes.end());  // within reserved capacity
            audioLength = pendingLength;
            audioVersion = pendingVersion;
        }
        if (lock.isLocked() && pendingSample != audioSample) {
            audioSample = pendingSample;  // refcount only; keepAlive owns the memory
            engine.setSample(audioSample.get());
        }
    }
    engine.setSettings(readSound());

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

    if (!playing || audioLength <= 0) {
        if (wasPlaying) allNotesOff(midi, 0);
        wasPlaying = false;
        playheadTick.store(-1.0);
        engine.render(left, right, numSamples);  // let the release ring out
        softClip(buffer);
        return;
    }

    const double t0 = hostPlaying ? hostPpq * kPPQ : internalTick;
    if (!wasPlaying || std::abs(t0 - expectedTick) > 2.0) {  // start or jump (loop/locate)
        if (wasPlaying) allNotesOff(midi, 0);
        else engine.reset();
    } else if (swapped) {
        // The pattern changed under sounding notes: their note-offs are no longer in the
        // list, so end them now (otherwise the DAW gets stuck notes).
        for (int n = 0; n < 128; ++n)
            if (sounding[static_cast<size_t>(n)]) {
                midi.addEvent(juce::MidiMessage::noteOff(1, n), 0);
                engine.noteOff(n, false);
                sounding[static_cast<size_t>(n)] = false;
            }
    }
    const double t1 = t0 + numSamples * tps;
    scheduleBlock(audioNotes, audioLength, t0, t1, tps, numSamples, true, events);

    int cur = 0;
    for (int i = 0; i < events.count; ++i) {
        const auto& e = events.ev[static_cast<size_t>(i)];
        engine.render(left + cur, right ? right + cur : nullptr, e.sample - cur);
        cur = e.sample;
        if (e.on) {
            const bool legato = i > 0 && !events.ev[static_cast<size_t>(i - 1)].on && events.ev[static_cast<size_t>(i - 1)].glide &&
                                events.ev[static_cast<size_t>(i - 1)].sample == e.sample;
            midi.addEvent(juce::MidiMessage::noteOn(1, e.pitch, static_cast<juce::uint8>(e.velocity)), e.sample);
            engine.noteOn(e.pitch, e.velocity / 127.0f, legato);
            sounding[static_cast<size_t>(e.pitch)] = true;
        } else {
            const bool legatoFollows = e.glide && i + 1 < events.count && events.ev[static_cast<size_t>(i + 1)].on &&
                                       events.ev[static_cast<size_t>(i + 1)].sample == e.sample;
            midi.addEvent(juce::MidiMessage::noteOff(1, e.pitch), e.sample);
            engine.noteOff(e.pitch, legatoFollows);
            sounding[static_cast<size_t>(e.pitch)] = false;
        }
    }
    engine.render(left + cur, right ? right + cur : nullptr, numSamples - cur);
    softClip(buffer);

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
    if (auto l = learnedStyle()) root.setProperty("learnedStyle", juce::String(serialiseStyle(*l)), nullptr);
    if (const auto si = sampleInfo(); si.loaded) root.setProperty("samplePath", si.file.getFullPathName(), nullptr);
    if (auto xml = root.createXml()) copyXmlToBinary(*xml, destData);
}

void FenixGrooveProcessor::setStateInformation(const void* data, int sizeInBytes) {
    auto xml = getXmlFromBinary(data, sizeInBytes);
    if (xml == nullptr) return;
    const auto root = juce::ValueTree::fromXml(*xml);
    if (!root.isValid()) return;
    {
        StyleDNA d;
        setLearned(root.hasProperty("learnedStyle") && parseStyle(root.getProperty("learnedStyle").toString().toStdString(), d)
                       ? std::make_shared<const StyleDNA>(d)
                       : nullptr);
    }
    const auto paramsTree = root.getChildWithName(apvts.state.getType());
    if (paramsTree.isValid()) apvts.replaceState(paramsTree);
    lastDna = effectiveStyle();  // a restored session keeps its own knob values
    if (const juce::File sf(root.getProperty("samplePath").toString()); root.hasProperty("samplePath") && sf.existsAsFile()) {
        juce::String ignored;
        loadSample(sf, ignored, true);
    }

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
