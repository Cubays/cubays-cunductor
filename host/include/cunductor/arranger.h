// The sections of the Arranger track and the chains that play them. UI thread. Positions are quarter notes from the start of the project.
#pragma once
#include <string>
#include <vector>

#include "cunductor/song.h"

namespace cunductor::host {

struct Section {
    std::string name;               // "" = none given
    double start = 0, end = 0;
};
std::vector<Section> readSections();            // from the left

struct Chain {
    std::string name;
    bool active = false;            // the one the arranger mode plays
    std::vector<int> plays;         // places in readSections(), one for each time a section is played
};
std::vector<Chain> readChains();
bool arrangerOn();                  // Cubase plays the active chain instead of the time line

// In an open edit; `index`: its place in readSections() at that moment.
Outcome addSection(const Section& section);
Outcome changeSection(int index, const Section& to);
Outcome deleteSection(int index);               // from the chains too

} // namespace cunductor::host
