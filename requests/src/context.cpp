#include "context_reply.h"
#include "messages_of.h"
#include "cunductor/context_message.h"
#include "cunductor/host.h"
#include "list.h"
#include "pointing.h"

namespace cunductor::requests {
namespace {

const char* wireName(host::Selection s)
{
    switch (s) {
    case host::Selection::Track: return "track";
    case host::Selection::NotCovered: return "not_covered";
    case host::Selection::Several: return "several";
    case host::Selection::NoTracks: return "no_tracks";
    default: return "none";
    }
}

} // namespace

Reply contextReply(const host::Context& c, Json pointing)
{
    if (c.selection == host::Selection::Changing) return Reply::refused(code::changing);
    ContextMessage m;
    m.selection = wireName(c.selection);
    m.projectName = c.projectName;
    m.listedTracks = c.listedTracks;
    m.selectedCount = c.selectedCount;
    for (const host::Track& t : c.selected) m.selected.push_back(messageOf(t));
    if (c.plugins.instrument) m.instrument = messageOf(*c.plugins.instrument);
    for (const host::Plugin& p : c.plugins.inserts) m.inserts.push_back(messageOf(p));
    m.selectedParts = c.selectedParts;
    for (const host::SelectedPart& p : c.parts) m.parts.push_back({ p.id, p.name, p.track });
    m.selectedEvents = c.selectedEvents;
    for (const host::SelectedPart& e : c.events) m.events.push_back({ e.id, e.name, e.track });
    m.pointing = std::move(pointing);
    return Reply::good(toJson(m));
}

Work context(const Request&)
{
    host::Context c = host::readContext();
    // Rows and counts only: names stay out of the log.
    std::string row = c.selected.size() == 1 ? ", row " + std::to_string(c.selected[0].position) : "";
    host::log(std::string("context: ") + (c.selection == host::Selection::Changing ? "changing" : wireName(c.selection)) + row + " of " +
              std::to_string(c.listedTracks) + ", " + std::to_string(c.plugins.inserts.size()) + " insert(s)");
    Json pointing;
    if (c.selection != host::Selection::Changing && host::project()) {
        host::Bars bars;
        pointing = pointingResult(host::readPointing(), host::readMarkers(), bars);
    }
    return inOneTurn(contextReply(c, std::move(pointing)));
}

} // namespace cunductor::requests
