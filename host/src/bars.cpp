#include "cunductor/bars.h"

#include <cubays/service_time.h>

#include "arrange_api.h"
#include "cunductor/song_track.h"
#include "cunductor/texts.h"
#include "internal.h"

namespace cunductor::host {
namespace {

const CuTimeApi* T = nullptr;
std::string g_missing = "Cunductor has not started";

class Tracks {
public:
    explicit Tracks(const std::vector<uint64_t>& all)
    {
        for (const uint64_t t : all) list_.push_back((CuTrack)(uintptr_t)t);
    }
    const CuTrack* list() const { return list_.empty() ? nullptr : list_.data(); }
    int count() const { return (int)list_.size(); }

private:
    std::vector<CuTrack> list_;
};

Outcome told(int status, const std::vector<uint64_t>& tracks)
{
    CuArrError e{ sizeof e };
    if (status == CU_ARR_LOCKED && CU_SVC_HAS_FN(CuArrangeApi, A, lastError) && A->lastError(H, &e) == CU_ARR_OK && e.item >= 0 && e.item < (int)tracks.size())
        if (const std::optional<Track> t = readTrack(tracks[(size_t)e.item])) return { false, say("the track \"{0}\" is locked or frozen in Cubase", t->name) };
    return status == CU_ARR_OUT_OF_RANGE ? Outcome{ false, say("a time signature would no longer be at the start of a bar") } : outcome(status);
}

} // namespace

void startTime(const CuHost* h)
{
    T = A ? cuGetTimeApi(h) : nullptr;
    g_missing = !A ? arrangeMissing() : !T ? "the Cubays core cannot put bars in or take them out here" : "";
    if (T && !CU_SVC_HAS_FN(CuTimeApi, T, timeCopy)) T = nullptr, g_missing = kOlderCore;
}

std::string barsMissing() { return g_missing; }

Outcome insertTime(double at, double length, const std::vector<uint64_t>& tracks)
{
    const Tracks t(tracks);
    return told(T->timeInsert(H, at, length, t.list(), t.count()), tracks);
}
Outcome removeTime(double from, double to, const std::vector<uint64_t>& tracks)
{
    const Tracks t(tracks);
    return told(T->timeRemove(H, from, to, t.list(), t.count()), tracks);
}
Outcome copyTime(double from, double to, double at, bool over, const std::vector<uint64_t>& tracks)
{
    const Tracks t(tracks);
    return told(T->timeCopy(H, from, to, at, over ? CU_TIME_OVER : CU_TIME_INSERT, t.list(), t.count()), tracks);
}

} // namespace cunductor::host
