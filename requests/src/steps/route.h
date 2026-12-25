// Where a send or an output can go, as a client names it.
#pragma once
#include <string>

#include "cunductor/json.h"
#include "cunductor/routing.h"
#include "cunductor/step.h"
#include "thing.h"

namespace cunductor::requests {

struct RouteMeant {
    std::optional<host::Destination> to;
    ThingRef made;                  // it is this group or FX track, which the task has yet to make: `to` has its kind and name
    const char* reason = "";        // without `to`
    std::string why;
    Json choices;                   // the names Cubase offers
};
// text: the id of a group or FX track, the name of a destination, or "none". number: the send from 0, -1 = the output.
RouteMeant routeMeant(const std::string& text, Thing& track, int number, TaskDraft& draft);

// The same one in what the channel itself is offered: for a track, or a destination `made`, that was still to be made when
// routeMeant looked. Working = `to` is it; otherwise what the step answers.
edit::Progress offeredTo(uint64_t channel, int number, host::Destination& to, Thing* made);

Words routeName(const host::Destination& to);      // "No Bus" for none

} // namespace cunductor::requests
