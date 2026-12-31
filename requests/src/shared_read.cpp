#include "shared_read.h"

#include <algorithm>

#include "cunductor/song_part.h"
#include "cunductor/song_track.h"

namespace cunductor::requests {

Json sharedResult(const std::vector<uint64_t>& parts, const host::TrackNames& names)
{
    constexpr size_t kMostParts = 8;            // of one track
    struct On { uint64_t track; std::vector<uint64_t> parts; };
    std::vector<On> all;
    for (const uint64_t id : parts) {
        const std::optional<host::Part> p = host::readPart(id);
        if (!p) continue;
        const auto on = std::find_if(all.begin(), all.end(), [&](const On& o) { return o.track == p->track; });
        if (on == all.end()) all.push_back({ p->track, { id } });
        else on->parts.push_back(id);
    }
    Json out = Json::array();
    for (const On& o : all) {
        const auto row = std::find_if(names.rows.begin(), names.rows.end(), [&](const host::TrackNames::Row& r) { return r.track == o.track; });
        Json ids = Json::array();
        for (size_t i = 0; i < std::min(o.parts.size(), kMostParts); ++i) ids.push(host::partId(o.parts[i]));
        Json one = Json::object().set("track", host::trackId(o.track)).set("name", row == names.rows.end() ? std::string() : row->name).set("parts", std::move(ids));
        if (o.parts.size() > kMostParts) one.set("more", (int64_t)(o.parts.size() - kMostParts));
        out.push(std::move(one));
    }
    return out;
}

} // namespace cunductor::requests
