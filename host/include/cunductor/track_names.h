// Which of the tracks a name means, where several have the same one.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace cunductor::host {

struct TrackNames {
    struct Row {
        uint64_t track;             // the core's handle
        std::string name;
        int number = 0;             // see Track::number
        uint64_t folder = 0;        // the one it lies in, 0 = none
        const char* type = "other";
        bool upper = false;         // see Track::upper
    };
    std::vector<Row> rows;          // all of the project, from the top

    uint64_t folderOf(uint64_t track) const
    {
        for (const Row& r : rows)
            if (r.track == track) return r.folder;
        return 0;
    }

    struct Spot {
        int row = 0;                // from 1, see Track::position; 0 = not in the list
        int number = 0;
        int same = 0, nth = 0;      // so many tracks have its name, and it is this one of them from the top
    };
    Spot spot(uint64_t track) const
    {
        Spot s;
        for (size_t i = 0; i < rows.size(); ++i)
            if (rows[i].track == track) s.row = (int)i + 1, s.number = rows[i].number;
        if (!s.row) return s;
        for (size_t i = 0; i < rows.size(); ++i) {
            if (rows[i].name != rows[(size_t)s.row - 1].name) continue;
            ++s.same;
            if ((int)i < s.row) s.nth = s.same;
        }
        return s;
    }
};
TrackNames readTrackNames();        // UI thread

} // namespace cunductor::host
