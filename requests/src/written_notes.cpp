#include "written_notes.h"

#include <algorithm>
#include <cmath>

#include "cunductor/pattern.h"
#include "cunductor/song_part.h"
#include "cunductor/tempo.h"
#include "steps/outside.h"

namespace cunductor::requests {

Json writtenNotes(uint64_t track, double from, double to)
{
    constexpr size_t kMost = 200;           // more tell nothing new, and a reply has its limit
    const auto within = [&](double start, double end) { return end > from + host::kSamePlace && start < to - host::kSamePlace; };
    if (host::holdsParts(track) != host::Holds::Parts) return {};
    for (const host::PatternEvent& e : host::patternEventsOf(track))
        if (!e.muted && within(e.start, e.end)) return {};
    std::vector<host::Note> all;
    for (const uint64_t id : host::partsOf(track)) {
        const std::optional<host::Part> p = host::readPart(id);
        if (!p || p->muted || !within(p->start, p->end)) continue;
        for (host::Note n : host::notesOf(id)) {
            if (n.muted || !inPart(n, p->start, p->end)) continue;
            n.length = std::min(n.length, p->end - n.start);
            if (within(n.start, n.start + n.length)) all.push_back(n);
        }
    }
    std::sort(all.begin(), all.end(), [](const host::Note& a, const host::Note& b) { return a.start < b.start; });
    if (all.size() > kMost) all.resize(kMost);
    const std::optional<double> zero = host::secondsAt(from);
    if (all.empty() || !zero) return {};
    Json out = Json::array();
    for (const host::Note& n : all) {
        const std::optional<double> start = host::secondsAt(n.start), end = host::secondsAt(n.start + n.length);
        if (!start || !end) return {};
        const auto rounded = [&](double s) { return std::round((s - *zero) * 1e4) / 1e4; };
        out.push(Json::array().push(rounded(*start)).push(rounded(*end)).push(n.pitch));
    }
    return out;
}

} // namespace cunductor::requests
