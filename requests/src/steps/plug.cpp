#include "plug.h"

#include <algorithm>

#include "cunductor/texts.h"
#include "chain_step.h"
#include "cunductor/messages.h"
#include "cunductor/modulation.h"
#include "cunductor/parameter.h"
#include "cunductor/song_track.h"
#include "list.h"
#include "names.h"
#include "strip_names.h"

namespace cunductor::requests {
namespace {

constexpr size_t kMostChoices = 12;
constexpr char kPrefix[] = "i-";

bool sameName(const std::string& a, const std::string& b)
{
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](unsigned char x, unsigned char y) { return tolower(x) == tolower(y); });
}

} // namespace

uint64_t deviceNow(const Plug& p) { return host::pluginThere(p.device) ? p.device : 0; }

uint64_t deviceMeant(Plug& p)
{
    if (host::pluginThere(p.device)) return p.device;
    const uint64_t channel = p.track ? channelNow(*p.track) : 0;
    const auto now = channel ? host::readSlot(channel, p.slot) : std::nullopt;
    if (!now || !now->device || now->identity != p.identity) return 0;
    return p.device = now->device;
}

std::string installedId(const std::string& identity) { return kPrefix + identity; }

PluginMeant pluginMeant(const std::string& text, bool instrument)
{
    const std::string word = instrument ? "instrument" : "effect";
    if (text.starts_with(kPrefix)) {
        PluginMeant m{ host::installed(text.substr(sizeof kPrefix - 1)), {}, {}, {} };
        if (!m.plugin) return { std::nullopt, "no_such_plugin", "No plug-in with the id \"" + text + "\" is installed.", {} };
        if (m.plugin->modulator) return { std::nullopt, "wrong_kind", '"' + m.plugin->name + "\" is a modulator: modulator.add puts it on a track.", {} };
        if (m.plugin->instrument != instrument)
            return { std::nullopt, "wrong_kind", '"' + m.plugin->name + "\" is " + (instrument ? "an effect. It goes into an insert." : "an instrument. It goes on an instrument track."), {} };
        return m;
    }
    const std::vector<host::InstalledPlugin> found = text.empty() ? std::vector<host::InstalledPlugin>() : host::findInstalled(text, instrument);
    const auto called = [&](const host::InstalledPlugin& p) { return sameName(p.name, text); };
    const auto n = std::count_if(found.begin(), found.end(), called);
    if (n == 1) return { *std::find_if(found.begin(), found.end(), called), {}, {}, {} };
    PluginMeant none{ std::nullopt, n ? "ambiguous" : "no_such_plugin",
                      n ? "More than one " + word + " is called \"" + text + "\". Take the id of the one you mean from \"choices\"."
                        : "No " + word + " is called \"" + text + "\"." + (found.empty() ? "" : " \"choices\" has some with these words."), {} };
    if (!found.empty()) none.choices = Json::array();
    for (const host::InstalledPlugin& p : found)
        if ((!n || called(p)) && none.choices.items().size() < kMostChoices)
            none.choices.push(Json::array().push(installedId(p.identity)).push(p.name).push(p.maker));
    return none;
}

PlugMeant plugMeant(const std::string& id, TaskDraft& draft)
{
    host::ParameterPlace p;
    switch (host::findPlugin(id, p)) {
    case host::Found::UnknownId: return { nullptr, {}, code::unknownId, "There is no plug-in with that id." };
    case host::Found::OldId: return { nullptr, {}, code::oldId, "The plug-in's id is from before a project switch or a reload." };
    case host::Found::Gone:
    case host::Found::NoParam: return { nullptr, {}, code::gone, "The plug-in was removed or replaced." };
    case host::Found::Yes: break;
    }
    auto plug = std::make_shared<Plug>();
    plug->device = p.plugin;
    plug->name = p.pluginName;
    plug->seat = p.seat;
    if (p.seat == host::Seat::Insert || p.seat == host::Seat::Instrument || p.seat == host::Seat::Modulator) {
        const Meant track = trackMeant(host::trackId(p.track), draft);
        if (!track.thing) return { nullptr, {}, track.reason, track.why };
        plug->track = track.thing;
        plug->slot = p.seat == host::Seat::Insert ? p.number - 1 : p.seat == host::Seat::Modulator ? host::kModulatorSlot + p.number - 1 : host::kInstrumentSlot;
        if (const auto now = host::readSlot(channelNow(*track.thing), plug->slot); now && now->device == p.plugin) plug->identity = now->identity;
    }
    return { std::move(plug), pluginLabel(p), {}, {} };
}

static const char* inNoInsert(host::Seat seat)
{
    using enum host::Seat;
    switch (seat) {
    case Instrument: return "\" is an instrument and in no insert. instrument.set puts another one in its place.";
    case Rack: return "\" is an instrument in Cubase's rack and in no insert. parameter.set is for it.";
    case Unknown: return "\" is in no insert that Cubase tells of.";
    default: return "\" belongs to the channel strip and is in no insert. parameter.set and strip.set are for it.";
    }
}

static InsertMeant inSlotMeant(const std::string& id, TaskDraft& draft, bool claims, bool modulator)
{
    InsertMeant m{ plugMeant(id, draft), {} };
    if (!m.plug) return m;
    const auto none = [&](const char* reason, std::string why) {
        m.plug = nullptr;
        m.reason = reason;
        m.why = std::move(why);
        return m;
    };
    const bool isOne = m.plug->track && host::isModulatorSlot(m.plug->slot);
    if (modulator && !isOne) return none("wrong_kind", '"' + m.plug->name + "\" is no modulator. cunductor_channel has the modulators of a track.");
    if (!modulator && isOne) return none("wrong_kind", '"' + m.plug->name + "\" is a modulator and in no insert: modulator.set and modulator.remove are for it.");
    if (!m.plug->track || m.plug->slot == host::kInstrumentSlot) return none("wrong_kind", '"' + m.plug->name + inNoInsert(m.plug->seat));
    const std::optional<host::Slot> now = host::readSlot(channelNow(*m.plug->track), m.plug->slot);
    if (!now || now->device != m.plug->device) return none(code::gone, "The plug-in is not in its slot any more.");
    if (claims && !draft.claim("slot " + std::to_string(m.plug->slot) + ' ' + keyOf(m.plug->track))) return none("twice", "An earlier step of this task changes this slot already.");
    m.now = *now;
    return m;
}

InsertMeant insertMeant(const std::string& id, TaskDraft& draft, bool claims) { return inSlotMeant(id, draft, claims, false); }
InsertMeant modulatorMeant(const std::string& id, TaskDraft& draft, bool claims) { return inSlotMeant(id, draft, claims, true); }

void markMoved(const ThingRef& track, TaskDraft& draft) { draft.claim("moved " + keyOf(track)); }
void markTakenOut(uint64_t device, TaskDraft& draft) { draft.claim("out " + std::to_string(device)); }
bool takenOut(uint64_t device, const TaskDraft& draft) { return draft.claimed("out " + std::to_string(device)); }

std::optional<MadeStep> afterMove(const ThingRef& track, const TaskDraft& draft)
{
    if (!draft.claimed("moved " + keyOf(track))) return std::nullopt;
    return noStep("after_move", "An earlier step of this task moves an insert of \"" + track->name +
                                    "\", which changes its slot numbers. Put this step before the insert.move, or send it in a second task, "
                                    "with what cunductor_project shows then.");
}

void showWindow(Plug& plug)
{
    host::ParameterPlace p;
    if (const uint64_t device = deviceNow(plug); device && host::findPlugin(host::pluginId(device), p) == host::Found::Yes) host::showEditor(p);
}

Words slotName(int slot)
{
    if (const StripPlace* place = placeAt(slot)) return place->shown();
    if (host::isModulatorSlot(slot)) return say("Modulator {0}", slot - host::kModulatorSlot + 1);
    return slot == host::kInstrumentSlot ? say("Instrument") : say("Insert {0}", slot + 1);
}

} // namespace cunductor::requests
