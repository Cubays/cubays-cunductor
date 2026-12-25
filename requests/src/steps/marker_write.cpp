// {"kind":"marker.create","name":"Verse","bar":9}, with "bars" a cycle marker over so many. {"kind":"marker.change","marker":3,...}
// and {"kind":"marker.delete","marker":3}: the number Cubase shows; cycle markers have numbers of their own: "cycle":true.
#include <cmath>

#include "../curve_values.h"
#include "cunductor/clean_text.h"
#include "cunductor/marker_write.h"
#include "cunductor/tempo.h"
#include "curve_args.h"
#include "names.h"
#include "place_step.h"

namespace cunductor::requests {
namespace {

using host::Marker;

struct MarkerKind {
    using Item = Marker;

    static std::vector<Item> all() { return host::readMarkers(); }
    static bool isSame(const Item& a, const Item& b) { return a.cycle == b.cycle && a.number == b.number; }
    static bool asLeft(const Item& a, const Item& b)
    {
        return isSame(a, b) && a.name == b.name && std::fabs(a.start - b.start) < curves::kTick && (!a.cycle || std::fabs(a.end - b.end) < curves::kTick);
    }
    static host::Outcome add(Item& m) { return host::addMarker(m); }
    static host::Outcome change(const Item& now, const Item& to) { return host::changeMarker(now, to); }
    static host::Outcome remove(const Item& now) { return host::deleteMarker(now); }
    static Words what(const Item& m) { return m.cycle ? say("the cycle marker {0}", m.number) : say("the marker {0}", m.number); }
    static Words value(const Item& m)
    {
        host::Bars bars;
        return value(m, bars);
    }
    static Words value(const Item& m, host::Bars& bars)
    {
        const Words place = m.cycle ? barsOf(m.start, m.end, bars) : placeWords(m.start, bars);
        return m.name.empty() ? place : say(texts::kPair, panel::cleanText(m.name, kMaxName), place);
    }
    static Words placeWords(double at, host::Bars& bars)
    {
        const std::optional<host::Bar> b = bars.around(at);
        return b && std::fabs(b->start - at) < host::kSamePlace ? say("bar {0}", b->number) : barsOf(at, at, bars);
    }
    static Json json(const Item& m, host::Bars& bars)
    {
        Json j = Json::object().set("marker", m.number);
        if (m.cycle) j.set("cycle", true);
        if (!m.name.empty()) j.set("name", m.name);
        j.set("from", placeOf(m.start, bars));
        return m.cycle ? j.set("to", placeOf(m.end, bars)) : j;
    }
};

std::string unavailable() { return "Markers cannot be written here: " + (host::globalMissing().empty() ? std::string("they cannot be read") : host::globalMissing()) + '.'; }

edit::Description shownAs(edit::Action action, const Marker& m, host::Bars& bars)
{
    edit::Description d;
    d.action = action;
    d.noun = m.cycle ? say("cycle marker") : say("marker");
    d.target = { m.cycle ? say("Cycle marker") : say("Marker") };
    if (m.number) d.target.push_back(std::to_string(m.number));
    const std::string name = panel::cleanText(m.name, kMaxName);
    const Words called = !name.empty() ? Words('"' + name + '"') : m.number ? Words(std::to_string(m.number)) : MarkerKind::value(m, bars);
    d.title = m.cycle ? say("Cycle marker {0}", called) : say("Marker {0}", called);
    return d;
}

// The one that is meant. "" = it is `out`.
std::string find(const Json& args, TaskDraft& draft, Marker& out, const char*& reason)
{
    reason = "bad_step";
    const int64_t number = args["marker"].intOr(0);
    const bool cycle = args["cycle"].boolOr(false);
    if (number < 1) return "It needs \"marker\", its number.";
    const std::vector<Marker> all = host::readMarkers();
    const auto m = std::find_if(all.begin(), all.end(), [&](const Marker& x) { return x.number == number && x.cycle == cycle; });
    reason = "no_such_marker";
    if (m == all.end()) return std::string("There is no ") + (cycle ? "cycle marker " : "marker ") + std::to_string(number) + (cycle ? "." : ". For a cycle marker say \"cycle\": true.");
    reason = "twice";
    if (!draft.claim(std::string(cycle ? "cycle marker " : "marker ") + std::to_string(number))) return "An earlier step of this task changes this marker already: put it all into one step.";
    out = *m;
    return {};
}

MadeStep made(std::optional<Marker> before, std::optional<Marker> after, edit::Description d, TaskDraft& draft)
{
    auto step = std::make_unique<PlaceStep<MarkerKind>>(std::move(before), std::move(after), std::move(d), draft.edit());
    const auto found = [left = step->left()] {
        host::Bars bars;
        return left->has_value() ? MarkerKind::json(**left, bars) : Json::object();
    };
    return { std::move(step), {}, {}, {}, {}, {}, {}, found };
}

} // namespace

MadeStep markerCreate(const Json& args, TaskDraft& draft)
{
    if (!host::globalMissing().empty() || !draft.song()) return noStep("unavailable", unavailable());
    if (args["bar"].isNull()) return noStep("bad_step", "It needs \"bar\".");
    Marker m;
    m.name = cleanName(args["name"]);
    if (m.name.empty() && !args["name"].str().empty()) return noStep("bad_name", "\"name\" is one line of up to 100 characters.");
    m.cycle = !args["bars"].isNull();
    if (const std::string why = readStretch(args, draft, m.start, m.end); !why.empty()) return noStep("out_of_range", why + '.');
    edit::Description d = shownAs(edit::Action::Create, m, draft.bars);
    d.wanted.text = MarkerKind::value(m, draft.bars);
    return made(std::nullopt, std::move(m), std::move(d), draft);
}

MadeStep markerChange(const Json& args, TaskDraft& draft)
{
    if (!host::globalMissing().empty() || !draft.song()) return noStep("unavailable", unavailable());
    Marker was;
    const char* reason = "";
    if (const std::string why = find(args, draft, was, reason); !why.empty()) return noStep(reason, why);
    Marker to = was;
    if (!args["name"].isNull()) {
        to.name = cleanName(args["name"]);
        if (to.name.empty() && !args["name"].str().empty()) return noStep("bad_name", "\"name\" is one line of up to 100 characters.");
    }
    if (!was.cycle && !args["bars"].isNull()) return noStep("bad_step", "Only a cycle marker has a length. Delete this one and create a cycle marker.");
    if (const std::string why = readStretch(args, draft, to.start, to.end); !why.empty()) return noStep("out_of_range", why + '.');
    if (MarkerKind::asLeft(to, was)) return noStep("no_change", "The marker is like that already.");
    edit::Description d = shownAs(edit::Action::Change, was, draft.bars);
    d.old.text = MarkerKind::value(was, draft.bars);
    d.wanted.text = MarkerKind::value(to, draft.bars);
    return made(std::move(was), std::move(to), std::move(d), draft);
}

MadeStep markerDelete(const Json& args, TaskDraft& draft)
{
    if (!host::globalMissing().empty() || !draft.song()) return noStep("unavailable", unavailable());
    Marker was;
    const char* reason = "";
    if (const std::string why = find(args, draft, was, reason); !why.empty()) return noStep(reason, why);
    edit::Description d = shownAs(edit::Action::Delete, was, draft.bars);
    d.replaces = true;
    d.old.text = MarkerKind::value(was, draft.bars);
    return made(std::move(was), std::nullopt, std::move(d), draft);
}

} // namespace cunductor::requests
