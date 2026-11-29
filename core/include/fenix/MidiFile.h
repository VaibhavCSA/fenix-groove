// FEN!X GROOVE - Standard MIDI File export/import (SMF type 0).
// Host-independent: the plugin's drag-and-drop writes one of these to a temp
// file and hands the path to the OS, so it works even in DAWs without MIDI-out routing.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "fenix/Pattern.h"

namespace fenix {

std::vector<uint8_t> toMidiBytes(const Pattern& p, const std::string& trackName = "FEN!X GROOVE");
bool writeMidiFile(const Pattern& p, const std::string& path, const std::string& trackName = "FEN!X GROOVE");

struct MidiImport {
    bool ok = false;
    std::string error;
    int ppq = 0;
    double bpm = 120.0;
    std::vector<Note> notes;  // start/length in the file's own ticks
};

MidiImport parseMidi(const std::vector<uint8_t>& bytes);

}  // namespace fenix
