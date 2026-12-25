#include "song_clock.h"

#include "cunductor/texts.h"
#include "list.h"
#include "song_plan.h"

namespace cunductor::requests {
namespace {

struct Clock {
    std::vector<host::TempoPoint> tempo;        // empty = as the project has it now
    size_t step = 0;
};

} // namespace

void playsIn(std::vector<host::TempoPoint> tempo, TaskDraft& draft) { *draft.shared<Clock>() = { std::move(tempo), draft.step }; }

std::optional<size_t> tempoStep(TaskDraft& draft)
{
    const auto clock = draft.shared<Clock>();
    return clock->tempo.empty() ? std::nullopt : std::optional(clock->step);
}

std::optional<double> secondsAt(double place, TaskDraft& draft)
{
    const auto clock = draft.shared<Clock>();
    if (clock->tempo.empty()) return host::secondsAt(place);
    return place < 0 ? std::nullopt : std::optional(plan::secondsAt(clock->tempo, place));
}

std::optional<double> placeAt(double seconds, TaskDraft& draft)
{
    const auto clock = draft.shared<Clock>();
    if (clock->tempo.empty()) return host::placeAt(seconds);
    return seconds < 0 ? std::nullopt : std::optional(plan::placeAt(clock->tempo, seconds));
}

Words movedWithTempo(bool audio)
{
    const std::string what = audio ? "the audio" : "the part";
    return shorter(what + " does not lie where it was planned once the tempo is written, as on a track with linear time base. Change the tempo in a task of its own first, and then " + what,
                   say("{0} moved with the tempo", audio ? say("the audio") : say("the part")));
}

} // namespace cunductor::requests
