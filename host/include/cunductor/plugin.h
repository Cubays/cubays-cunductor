// The parameters of one plug-in, an insert or an instrument. UI thread.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "cunductor/project.h"

namespace cunductor::host {

struct PluginQuery {
    std::string id;
    std::string find;               // every word must be in the parameter's name, upper and lower case the same; "" = all
    int first = 1;                  // of the matching parameters, from 1
    int max = 50;
    bool all = false;               // also hidden ones and those that cannot be automated
    std::optional<uint32_t> param;  // only this one, with its scale
};

struct Parameter {
    uint32_t id = 0;                // VST3 ParamID
    std::string name;
    double value = 0;               // normalised, 0..1; where a modulator moves it, what he has set
    std::string text;               // as the plug-in shows it, with its unit
    int steps = 0;                  // 0 = continuous, 1 = on / off, n = n + 1 choices
    bool readOnly = false;
    bool modulated = false;
};

struct PluginDetails {
    std::string id, name;
    std::optional<Track> track;     // empty = a rack instrument without a track, or its track is not listed
    int generation = -1;
    std::optional<bool> automationRead, automationWrite;    // empty = cannot be told
    int total = 0;                  // all parameters it has
    int leftOut = 0;                // matching ones not counted because of !all
    int matching = 0;
    int next = 0;                   // what `first` has to be for the rest, 0 = nothing left
    std::vector<Parameter> params;
    std::vector<std::pair<double, std::string>> scale;      // with PluginQuery::param: value and its text
};

class PluginReader {
public:
    explicit PluginReader(PluginQuery q) : query_(std::move(q)) {}
    Turn turn();
    const PluginDetails& result() const { return out_; }

private:
    Turn begin();

    PluginQuery query_;
    PluginDetails out_;
    uint64_t device_ = 0;
    uint32_t session_ = 0;
    int cursor_ = -1;               // next index to look at, -1 = not begun
};

} // namespace cunductor::host
