// fenix_groove - command-line front end for the core engine.
// Lets you hear the engine in FL Studio / Ableton today (drag the .mid in)
// before any plugin UI exists.
//
//   fenix_groove --genre techhouse --mode bass --key F --scale minor --bars 8 --seed 42 --out f_minor.mid
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <memory>
#include <sstream>
#include <iostream>
#include <stdexcept>
#include <string>

#include "fenix/Analysis.h"
#include "fenix/Generator.h"
#include "fenix/MidiFile.h"
#include "fenix/StyleDNA.h"

using namespace fenix;

namespace {

std::string norm(std::string s) {
    std::string o;
    for (char c : s)
        if (std::isalnum(static_cast<unsigned char>(c)) || c == '#') o += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return o;
}

int parseKey(const std::string& k) {
    static const char* names[12] = {"c", "c#", "d", "d#", "e", "f", "f#", "g", "g#", "a", "a#", "b"};
    static const char* flats[12] = {"c", "db", "d", "eb", "e", "f", "gb", "g", "ab", "a", "bb", "b"};
    const std::string n = norm(k);
    for (int i = 0; i < 12; ++i)
        if (n == names[i] || n == flats[i]) return i;
    throw std::runtime_error("unknown key: " + k);
}

ScaleType parseScale(const std::string& s) {
    const std::string n = norm(s);
    if (n == "minor") return ScaleType::NaturalMinor;
    if (n == "majorpent") return ScaleType::MajorPentatonic;
    if (n == "minorpent") return ScaleType::MinorPentatonic;
    for (int i = 0; i < kNumScaleTypes; ++i)
        if (norm(scaleName(static_cast<ScaleType>(i))) == n) return static_cast<ScaleType>(i);
    throw std::runtime_error("unknown scale: " + s);
}

template <typename E, typename F>
E parseEnum(const std::string& s, int count, F nameOf, const char* what) {
    for (int i = 0; i < count; ++i)
        if (norm(nameOf(static_cast<E>(i))) == norm(s)) return static_cast<E>(i);
    throw std::runtime_error(std::string("unknown ") + what + ": " + s);
}

void usage() {
    std::cout << "fenix_groove [options]\n"
                 "  --genre techno|techhouse|edm      --sub <subgenre, e.g. acidtechno>\n"
                 "  --mode bass|melody                --style <rolling|offbeat|...|hook|arpeggio|...>\n"
                 "  --key A  --scale minor|major|dorian|phrygian|phrygiandominant|...|minorpent|blues\n"
                 "  --bars 4|8|16  --seed N  --bpm 126  --octave -1\n"
                 "  --density --swing --groove --variation --complexity --humanise --gate --velocity --glide --range (0..1; range 0 = one-note flat line)\n"
                 "  --chromatic   allow chromatic approach notes\n"
                 "  --fill auto|none|run|octavebounce|stutter|dropout|approach|pickup\n"
                 "  --dna ukg|rollingtechhouse|melodictechnoarp|<file.fgstyle>   Style DNA\n"
                 "  --learn ref.mid [--save my.fgstyle]   learn a Style DNA from a MIDI clip and use it\n"
                 "  --out file.mid\n";
}

std::string readText(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error("cannot open " + path);
    std::ostringstream os;
    os << f.rdbuf();
    return os.str();
}

StylePtr loadDna(const std::string& v) {
    for (int i = 0; i < static_cast<int>(BuiltinStyle::Count); ++i) {
        const auto s = builtinStyle(static_cast<BuiltinStyle>(i));
        if (norm(s->name) == norm(v) || (norm(v) == "ukg" && i == 0)) return s;
    }
    StyleDNA d;
    if (!parseStyle(readText(v), d)) throw std::runtime_error("not a style: " + v);
    return std::make_shared<const StyleDNA>(d);
}

}  // namespace

int main(int argc, char** argv) {
    GenerationParams p;
    std::string out, learnFrom, saveTo;
    try {
        for (int i = 1; i < argc; ++i) {
            const std::string a = argv[i];
            auto val = [&]() -> std::string {
                if (i + 1 >= argc) throw std::runtime_error("missing value for " + a);
                return argv[++i];
            };
            if (a == "--help" || a == "-h") return usage(), 0;
            else if (a == "--genre") p.genre = parseEnum<Genre>(val(), 3, [](Genre g) { return genreProfile(g).name; }, "genre");
            else if (a == "--sub") p.subgenre = parseEnum<Subgenre>(val(), static_cast<int>(Subgenre::Count), [](Subgenre s) { return subgenreProfile(s).name; }, "subgenre");
            else if (a == "--mode") p.mode = norm(val()).rfind("mel", 0) == 0 ? Mode::Melody : Mode::Bassline;
            else if (a == "--style") {
                const std::string s = val();
                try { p.bassStyle = parseEnum<BassStyle>(s, static_cast<int>(BassStyle::Count), bassStyleName, "style"); }
                catch (...) { p.melodyStyle = parseEnum<MelodyStyle>(s, static_cast<int>(MelodyStyle::Count), melodyStyleName, "style"); }
            }
            else if (a == "--key") p.key = parseKey(val());
            else if (a == "--scale") p.scale = parseScale(val());
            else if (a == "--bars") p.bars = std::stoi(val());
            else if (a == "--seed") p.seed = std::stoull(val());
            else if (a == "--bpm") p.bpm = std::stod(val());
            else if (a == "--octave") p.octave = std::stoi(val());
            else if (a == "--density") p.density = std::stod(val());
            else if (a == "--swing") p.swing = std::stod(val());
            else if (a == "--groove") p.groove = std::stod(val());
            else if (a == "--variation") p.variation = std::stod(val());
            else if (a == "--complexity") p.complexity = std::stod(val());
            else if (a == "--range") p.range = std::stod(val());
            else if (a == "--humanise") p.humanise = std::stod(val());
            else if (a == "--gate") p.gate = std::stod(val());
            else if (a == "--velocity") p.velocity = std::stod(val());
            else if (a == "--glide") p.glide = std::stod(val());
            else if (a == "--chromatic") p.allowChromatic = true;
            else if (a == "--fill") p.fill = parseEnum<FillType>(val(), static_cast<int>(FillType::Count), fillName, "fill");
            else if (a == "--out") out = val();
            else if (a == "--dna") p.style = loadDna(val());
            else if (a == "--learn") learnFrom = val();
            else if (a == "--save") saveTo = val();
            else throw std::runtime_error("unknown option " + a);
        }
        if (!learnFrom.empty()) {
            const std::string bytes = readText(learnFrom);
            const MidiImport im = parseMidi(std::vector<uint8_t>(bytes.begin(), bytes.end()));
            if (!im.ok || im.notes.empty()) throw std::runtime_error("could not read notes from " + learnFrom + ": " + im.error);
            const StyleDNA d = learnStyle(im.notes, im.ppq, learnFrom);
            std::cout << "learned style: swing " << d.swing << ", gate " << d.gate << ", "
                      << (d.melodyStyle == MelodyStyle::Stabs ? "chord stabs" : "single line") << "\n";
            if (!saveTo.empty()) {
                std::ofstream(saveTo, std::ios::binary) << serialiseStyle(d);
                std::cout << "wrote " << saveTo << "\n";
            }
            p.style = std::make_shared<const StyleDNA>(d);
        }
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << "\n";
        usage();
        return 1;
    }

    const Pattern pat = generate(p);
    const bool flats = prefersFlats(p.key, p.scale);
    std::cout << genreProfile(p.genre).name << " | " << (p.mode == Mode::Bassline ? "Bassline" : "Melody") << " | "
              << pitchClassName(p.key, flats) << ' ' << scaleName(p.scale) << " | " << p.bars << " bars | seed "
              << p.seed << " | " << pat.notes.size() << " notes | fill: "
              << fillName(static_cast<FillType>(pat.endFill))
              << (p.bars >= 8 ? std::string(" (mid: ") + fillName(static_cast<FillType>(pat.midFill)) + ")" : std::string()) << "\n"
              << "( # note  / slide  = sustain  : beat )\n"
              << pianoRoll(pat, flats);
    if (!out.empty()) {
        if (!writeMidiFile(pat, out)) {
            std::cerr << "could not write " << out << "\n";
            return 2;
        }
        std::cout << "wrote " << out << "\n";
    }
    return 0;
}
