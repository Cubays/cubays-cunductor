// The markers of the project's Marker track. UI thread. Places are quarter notes from the start of the project.
#pragma once
#include <string>
#include <vector>

namespace cunductor::host {

struct Marker {
    std::string name;                       // "" = none given
    int number = 0;                         // position and cycle markers are counted each on their own
    bool cycle = false;
    bool selected = false;
    double start = 0, end = 0;              // the same for a position marker
};
std::vector<Marker> readMarkers();          // from the left

} // namespace cunductor::host
