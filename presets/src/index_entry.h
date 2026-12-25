// One file of the index: what its first bytes say about it.
#pragma once
#include <optional>
#include <string>
#include <string_view>

#include "cunductor/preset_index.h"

namespace cunductor::presets {

struct FoundFile {
    std::wstring path;
    std::string folder;         // below the preset folder
    uint64_t changed = 0, size = 0;
};

// By its ending; empty = not a file for the index.
std::optional<Format> formatOf(std::wstring_view fileName);
uint64_t idOf(const std::wstring& path);

enum class Listing { Listed, OtherPlugin, Gone };
Listing readEntry(const FoundFile& file, Format format, Entry& out);

// "BA Growl", "Lead - Rusty", or the folder "Pads": the style the makers of presets write there. "" = none seen.
std::string guessStyle(std::string_view name, std::string_view folder);

} // namespace cunductor::presets
