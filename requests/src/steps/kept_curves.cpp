#include "kept_curves.h"

#include "cunductor/clean_text.h"
#include "cunductor/song.h"

namespace cunductor::requests {
namespace {

constexpr double kEnd = 1e7;            // further than any project goes, the last position the core takes

host::CurveTarget target(uint64_t track, uint64_t device, uint32_t param) { return { host::CurveKind::Parameter, track, device, 0, param }; }

} // namespace

void KeptCurves::keep(uint64_t track, uint64_t device)
{
    curves_.clear();
    for (const host::CurveTarget& t : host::curvesOf(track)) {
        if (t.kind != host::CurveKind::Parameter || t.device != device) continue;
        const std::optional<host::Lane> lane = host::readLane(t);
        std::vector<host::CurvePoint> points = host::curvePoints(t, 0, kEnd);
        if (!points.empty()) curves_.push_back({ t.param, std::move(points), lane && lane->readOn });
    }
}

bool KeptCurves::write(uint64_t track, uint64_t device, const Words& row) const
{
    const std::optional<host::Song> song = host::readSong();
    if (!song || !host::openEdit(song->id).ok) return false;
    for (const One& c : curves_) {
        host::Written written;
        const host::CurveTarget to = target(track, device, c.param);
        if (!host::replacePoints(to, c.points.front().at, c.points.back().at + 1, c.points, host::After::Nothing, written).ok) {
            host::dropEdit();
            return false;
        }
    }
    uint64_t made = 0;
    if (!host::closeEdit(panel::cleanText(row.shown(), 200), made).ok) return false;
    for (const One& c : curves_)
        if (c.read) host::setRead(target(track, device, c.param), true);
    return true;
}

} // namespace cunductor::requests
