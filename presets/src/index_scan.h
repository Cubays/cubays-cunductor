// Walks the preset folders.
#pragma once
#include <functional>
#include <stop_token>

#include "index_entry.h"

namespace cunductor::presets {

struct Walk {
    std::function<void(const FoundFile&, Format)> file;
    std::function<void()> online;       // a file only its cloud holds
    std::function<void()> folder;       // before each folder
};
enum class Walked { Whole, Stopped, TooMany };

// Each folder once, also when two of `folders` are the same or a link leads back. What cannot be opened is left out.
Walked walkFolders(const std::vector<Folder>& folders, const Walk& walk, const std::stop_token& stop);

} // namespace cunductor::presets
