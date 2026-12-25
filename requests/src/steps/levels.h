// How loud a new file is, as render and export say it.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

#include "cunductor/audio_file.h"
#include "cunductor/json.h"

namespace cunductor::requests {

// -12.34 dB for 0.24; none for digital zero, which JSON has no number for.
inline Json decibels(const std::vector<double>& of)
{
    Json all = Json::array();
    for (const double v : of) all.push(v > 0 ? Json(std::round(200 * std::log10(v)) / 10) : Json());
    return all;
}

// Of the loudest channel; only for what is not silent.
inline double peakDb(const Levels& levels)
{
    double peak = 0;
    for (const double p : levels.peak) peak = std::max(peak, p);
    return 20 * std::log10(peak);
}

} // namespace cunductor::requests
