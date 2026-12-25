// The core gives a thing another number when it comes back as a new object: a plug-in that was loaded again, a part or notes that
// were written again. The rest of the mod goes on with the first number, whatever still speaks of the thing speaks of it by that
// one. Only this piece knows the later ones, and only where a call to the core begins or ends. What he takes out and puts in again
// himself is not in here: that is another thing.
#pragma once
#include <cstdint>
#include <map>
#include <vector>

namespace cunductor::host {

class CameBack {
public:
    void add(uint64_t was, uint64_t now);           // was: any number it has had
    uint64_t first(uint64_t number) const;          // for a number of the core
    // The number for the core. His Undo can take the last one away and bring an earlier one back, so the newest that is there counts.
    template <class IsThere>
    uint64_t standing(uint64_t first, IsThere isThere) const
    {
        if (const auto all = later_.find(first); all != later_.end())
            for (auto n = all->second.rbegin(); n != all->second.rend(); ++n)
                if (isThere(*n)) return *n;
        return first;
    }
    bool empty() const { return first_.empty(); }
    void clear();

private:
    std::map<uint64_t, uint64_t> first_;                // of every later one
    std::map<uint64_t, std::vector<uint64_t>> later_;   // of a first one, the newest last
};

} // namespace cunductor::host
