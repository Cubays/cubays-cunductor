#include "messages_of.h"

namespace cunductor::requests {

TrackMessage messageOf(const host::Track& t)
{
    TrackMessage m{ t.id, t.name, t.type, t.position, t.enabled, t.number, t.folder, t.hidden, t.inClosedFolder, t.isFolder, t.closed, t.holds, t.upper };
    for (const host::Track::Layer& l : t.plays) m.plays.push_back({ l.id, l.name, l.on });
    return m;
}

PluginMessage messageOf(const host::Plugin& p)
{
    return { p.id, p.name, p.slot, p.active, p.bypassed };
}

const char* refusalOf(host::Turn t)
{
    switch (t) {
    case host::Turn::Changed: return code::changing;
    case host::Turn::UnknownId: return code::unknownId;
    case host::Turn::OldId: return code::oldId;
    case host::Turn::Gone: return code::gone;
    case host::Turn::NoParams: return code::noParameters;
    default: return nullptr;
    }
}

} // namespace cunductor::requests
