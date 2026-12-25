// {"kind":"expression.write","part":"m-..","from_bar":5,"expression":"Volume","points":[[0,-24],[0.7,0],[1,-12]]}
// Notes are chosen as in notes.change. [position in the note, value] with an optional shape; without points the expression goes.
#include <algorithm>
#include <cmath>

#include "../expression_values.h"
#include "cunductor/counted.h"
#include "cunductor/texts.h"
#include "how_played.h"
#include "list.h"
#include "names.h"

namespace cunductor::requests {
namespace {

using host::ExpressionPoint;

constexpr size_t kMostPoints = 200;         // in one step
constexpr double kMostWritten = 20'000;     // of all its notes together: a line is a point every 10 ms, and Cubase stands still for some 2 seconds

// "" = `out` are the points, with the positions as they came.
std::string readPoints(const Json& list, bool beats, const ExpressionValue& value, std::vector<ExpressionPoint>& out)
{
    for (size_t i = 0; i < list.items().size(); ++i) {
        const std::vector<Json>& v = list.items()[i].items();
        const std::string word = "Point " + std::to_string(i + 1);
        if (v.size() < 2 || v.size() > 3 || !v[0].isNumber()) return word + " is not [position, value] or [position, value, shape]";
        ExpressionPoint p{ v[0].numberOr(0), 0, !value.stepped };
        if (!(p.at >= 0) || p.at > (beats ? 10'000 : 1)) return word + (beats ? ": a position is in beats from the start of the note, 0 or more" : ": a position goes from 0, the start of the note, to 1, its end. For beats add \"in\":\"beats\"");
        if (!out.empty() && p.at <= out.back().at) return word + " does not come after the one before it";
        if (const std::string why = value.read(v[1], p.value); !why.empty()) return word + ": " + why;
        if (v.size() == 3) {
            if (v[2].str() != "ramp" && v[2].str() != "step") return word + ": the shape is \"ramp\" or \"step\"";
            p.line = v[2].str() == "ramp";
        }
        out.push_back(p);
    }
    if (value.once && (out.size() > 1 || (!out.empty() && out[0].at > 0))) return "The instrument takes one value of " + value.name + " for the whole note: give one point, [0, value]";
    if (!out.empty()) out.back().line = false;
    return {};
}

// For one note: positions in quarter notes, cut where the note ends.
std::vector<ExpressionPoint> fitted(const std::vector<ExpressionPoint>& points, double unit, double end)
{
    std::vector<ExpressionPoint> out;
    for (size_t i = 0; i < points.size(); ++i) {
        ExpressionPoint p = points[i];
        p.at *= unit;
        if (p.at > end + host::kSamePlace) {
            const ExpressionPoint* last = out.empty() ? nullptr : &out.back();
            if (last && last->line) out.push_back({ end, last->value + (p.value - last->value) * (end - last->at) / (p.at - last->at) });
            break;
        }
        p.at = std::min(p.at, end);
        out.push_back(p);
    }
    if (!out.empty()) out.back().line = false;
    return out;
}

std::string beatsText(double beats)
{
    char text[32];
    snprintf(text, sizeof text, "%.3g", beats);
    return text;
}

const host::ExpressionCurve* curveOf(const host::Played& p, const host::ExpressionKey& key)
{
    const auto c = std::find_if(p.curves.begin(), p.curves.end(), [&](const host::ExpressionCurve& x) { return x.key == key; });
    return c == p.curves.end() ? nullptr : &*c;
}

bool sameShape(const std::vector<ExpressionPoint>& a, const std::vector<ExpressionPoint>& b)
{
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const ExpressionPoint& x, const ExpressionPoint& y) { return std::fabs(x.at - y.at) < 3e-3 && std::fabs(x.value - y.value) < 2e-3 && x.line == y.line; });
}

} // namespace

MadeStep expressionWrite(const Json& args, TaskDraft& draft)
{
    if (!draft.song()) return noStep("unavailable", "Note Expression cannot be written here: " + host::arrangeMissing() + '.');
    if (const std::string why = host::expressionMissing(); !why.empty()) return noStep("unavailable", "Note Expression cannot be written here: " + why + '.');
    const std::string &wanted = args["expression"].str(), &in = args["in"].str();
    if (args["part"].str().empty() || wanted.empty()) return noStep("bad_step", "It needs \"part\" and \"expression\".");
    if (!args["in"].isNull() && in != "note" && in != "beats") return noStep("bad_step", "\"in\" is \"note\" or \"beats\".");
    const Meant part = partMeant(args["part"].str(), draft);
    if (!part.thing) return noStep(part.reason, part.why);
    Thing& track = *part.thing->track;

    // An instrument that this task puts on the track cannot be asked yet.
    const bool unknown = !track.handle || track.instrument;
    const std::vector<host::Expression> offered = unknown ? std::vector<host::Expression>() : host::expressionsOf(track.handle);
    const std::optional<host::ExpressionKey> key = expressionNamed(wanted, offered);
    if (!key) {
        const std::string midi = "\"CC 11\" (any CC), \"pitch bend\", \"aftertouch\" and \"poly pressure\" can always be written; what a single note does with them is up to the instrument.";
        if (unknown) return noStep("no_such_expression", "The instrument of this track is only there once this task has run: write \"" + wanted + "\" in a second task. " + midi);
        if (offered.empty()) return noStep("no_expressions", "The track has no instrument that names Note Expressions of its own. " + midi);
        MadeStep none = noStep("no_such_expression", "The instrument has no Note Expression called \"" + wanted + "\". \"choices\" has its own. " + midi);
        none.choices = Json::array();
        for (const host::Expression& e : offered) none.choices.push(e.name);
        return none;
    }
    const ExpressionValue value = expressionValue(*key, offered);
    const bool beats = in == "beats";
    std::vector<ExpressionPoint> points;
    if (const std::string why = readPoints(args["points"], beats, value, points); !why.empty()) return noStep("bad_point", why + '.');
    if (points.size() > kMostPoints) return noStep("bad_point", "One step takes at most " + std::to_string(kMostPoints) + " points; a line needs only its two ends.");

    Thing::Plan& plan = planOf(*part.thing);
    PlayedChange c;
    if (const std::string why = readWhich(args, plan.notes, draft.bars, c.which); !why.empty()) return noStep("bad_step", why + '.');
    const std::vector<host::Note> notes = c.which.of(plan.notes, plan.start, plan.end);
    if (notes.empty()) return noStep("no_such_notes", "There is no such note in this part.");
    c.part = part.thing;
    c.notes = notes.size();
    c.scope = { true, false, *key };
    if (!claimPlayed(*part.thing, notes, c.scope, draft)) return noStep("twice", "An earlier step of this task writes " + value.name + " of one of these notes already. Put it into a second task.");

    // What the notes have now; one this task makes has nothing.
    std::vector<host::Played> old(notes.size());
    if (!part.thing->made) {
        const std::vector<std::optional<host::Played>> now = host::played(part.thing->handle, idsOf(notes));
        for (size_t i = 0; i < notes.size(); ++i)
            if (now[i]) old[i] = c.scope.of(*now[i]);
    }
    const double seconds = 60 / std::max(draft.song()->bpm, 1.0);           // of a quarter note
    std::vector<std::vector<ExpressionPoint>> each;
    size_t have = 0, alike = 0, cut = 0;
    double written = 0;
    for (size_t i = 0; i < notes.size(); ++i) {
        const std::optional<host::Bar> bar = draft.bars.around(notes[i].start);
        const double unit = !beats ? notes[i].length : bar ? 4.0 / bar->unit : 1;
        each.push_back(fitted(points, unit, notes[i].length));
        if (!points.empty() && each.back().empty()) return noStep("bad_point", "The first point lies behind the end of the note " + pitchName(notes[i].pitch) + ", which is " + beatsText(notes[i].length / unit) + " beats long.");
        cut += !points.empty() && points.back().at * unit > notes[i].length + host::kSamePlace;
        for (size_t p = 0; p + 1 < each.back().size(); ++p) written += each.back()[p].line ? (each.back()[p + 1].at - each.back()[p].at) * seconds * 100 : 1;
        const host::ExpressionCurve* was = curveOf(old[i], *key);
        have += was != nullptr;
        alike += was ? sameShape(simplified(was->points), each.back()) : each.back().empty();
    }
    if (written > kMostWritten) return noStep("too_much", "A line is written as a point every 10 ms, and these notes together would get about " + std::to_string((int)(written / 1000)) + " 000 points. Take fewer notes in one step, or the shape \"step\".");
    if (alike == notes.size() && !part.thing->copied) return noStep("no_change", points.empty() ? "None of these notes has " + value.name + "." : "Those notes have that " + value.name + " already.");

    edit::Description& d = c.shown;
    const Words many = notes.size() == 1 ? Words(pitchName(notes[0].pitch)) : plural((int64_t)notes.size(), say("note"));
    d.noun = say("note expression");
    d.count = (int32_t)(points.empty() ? std::max<size_t>(have, 1) : notes.size());
    d.target = { track.label, part.thing->label, value.name };
    d.title = say("{0}, {1} in {2} on {3}", value.name, many, part.thing->label, track.label);
    c.text = [value](const host::Played& p) { return p.curves.empty() ? say("none") : value.inShort(simplified(p.curves[0].points)); };
    if (have) d.old.text = textOf(old, c.text);
    d.wanted.text = points.empty() ? say("cleared") : value.inShort(points);
    if (points.empty()) d.action = edit::Action::Delete, d.replaces = true;
    else if (!have) d.action = edit::Action::Create;
    else d.replaces = d.overwrites = true, d.brief = d.wanted.text;
    if (part.thing->made) d.needs = { part.thing->step };
    c.changed = say("the note expression was changed");
    const auto record = [&](Json list) {
        Json j = Json::object();
        if (beats) j.set("in", "beats");
        return j.set("points", std::move(list)).dump();
    };
    if (notes.size() == 1 && have) {
        const std::optional<host::Bar> bar = draft.bars.around(notes[0].start);
        d.oldCurve = record(expressionPoints(simplified(old[0].curves[0].points), value, !beats ? notes[0].length : bar ? 4.0 / bar->unit : 1, kMostPoints));
    }
    if (notes.size() == 1 && !points.empty()) d.newCurve = record(expressionPoints(points, value, 1, kMostPoints));

    draft.touches(part.thing);
    part.thing->rewritten = true;
    for (const host::Note* n : { &notes.front(), &notes.back() })
        if (const auto b = draft.bars.around(n->start)) c.bars.push_back(*b);
    c.write = [key = *key, points, beats](uint64_t handle, const std::vector<host::Note>& now) {
        host::Bars bars;
        for (const host::Note& n : now) {
            const std::optional<host::Bar> bar = bars.around(n.start);
            if (const host::Outcome o = host::writeCurve(handle, n.id, key, fitted(points, !beats ? n.length : bar ? 4.0 / bar->unit : 1, n.length)); !o.ok) return o;
        }
        return host::Outcome{ true, {} };
    };
    MadeStep made{ playedStep(std::move(c), draft.edit()), {}, {}, {}, {}, {} };
    if (cut) made.notes = Json::object().set("cut_at_the_end_of_the_note", (int64_t)cut);
    return made;
}

} // namespace cunductor::requests
