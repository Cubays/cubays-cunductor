// The presets of one run, sorted and prepared for searching. Never changed after it was made.
#pragma once
#include <string>
#include <unordered_map>
#include <vector>

#include "cunductor/preset_index.h"

namespace cunductor::presets {

class Catalog {
public:
    Catalog(std::vector<Entry> entries, uint64_t revision);

    Page search(const Query& query) const;
    const Entry* find(uint64_t id) const;
    const Entry* findPath(const std::wstring& path) const;
    const std::vector<Entry>& entries() const { return entries_; }
    uint64_t revision() const { return revision_; }

private:
    struct Fields { std::string name, author, style, plugin, folder, all; };    // lower case

    std::vector<Entry> entries_;
    std::vector<Fields> fields_;
    std::unordered_map<uint64_t, size_t> byId_;
    uint64_t revision_;
};

} // namespace cunductor::presets
