// {"kind":"articulation.set","part":"m-..","from_bar":5,"to_bar":9,"articulation":"Legato"}    "none" with "group" clears
// The expression map of the track says whether an articulation belongs to single notes or holds for a range of the part.
#include <algorithm>
#include <cmath>
#include <set>

#include "cunductor/counted.h"
#include "cunductor/texts.h"
#include "../curve_values.h"
#include "heard_in.h"
#include "how_played.h"
#include "list.h"
#include "names.h"
#include "outside.h"

namespace cunductor::requests {
namespace {

using host::Articulation;
using host::Held;

bool sameName(const std::string& a, const std::string& b)
{
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](unsigned char x, unsigned char y) { return tolower(x) == tolower(y); });
}
Words nameOf(const Held& h) { return h.name.empty() ? say("none") : Words(h.name); }
Words inShort(const std::vector<Held>& held)
{
    Words s;
    for (const Held& h : held) s = s.empty() ? nameOf(h) : say("{0} then {1}", s, nameOf(h));
    return s;
}
bool same(const std::vector<Held>& a, const std::vector<Held>& b)
{
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const Held& x, const Held& y) { return x.name == y.name && std::fabs(x.at - y.at) < 2e-3; });
}

// Of a range: one articulation, or none of these groups.
class HeldStep final : public edit::Step {
public:
    HeldStep(ThingRef part, std::vector<int> groups, std::string name, double from, double to, std::vector<host::Bar> bars, edit::Description shown, std::shared_ptr<SongEdit> edit)
        : part_(std::move(part)), groups_(std::move(groups)), name_(std::move(name)), from_(from), to_(to), bars_(std::move(bars)), heard_(*part_), shown_(std::move(shown)), edit_(std::move(edit)) {}

    edit::Description describe() const override
    {
        edit::Description d = shown_;
        d.warning = heard_.warning(say("the change will be heard"));
        return d;
    }
    std::shared_ptr<edit::Batch> batch() const override { return edit_; }

    edit::Check check() override
    {
        if (const Words why = edit_->cannot(); !why.empty()) return refuses(why);
        if (!part_->handle) return later();
        if (const edit::Check c = ready(*part_, *edit_); c.verdict != edit::Check::Verdict::Go) return c;
        if (const Words other = otherBars(bars_); !other.empty()) return changed(other);
        return heard_.asShown(*part_, *edit_) ? goes() : changed(otherCopies());
    }
    edit::Progress write() override
    {
        const double start = part_->start;
        before_ = held(start);
        map_ = mapNow();
        for (const int g : groups_)
            if (const host::Outcome o = host::setHeld(part_->handle, g, name_, start + from_, start + to_); !o.ok) return progressOf(o);
        left_ = held(start);
        notePlayed(*part_);
        notePlaces(*part_, start);
        return { edit::Progress::Status::Done, {} };
    }
    std::optional<edit::Reading> readBack() override
    {
        const auto now = heldNow();
        if (now && sameAll(*now, left_) && std::all_of(left_.begin(), left_.end(), [&](const auto& g) { return g.size() == 1 && g[0].name == name_; }))
            return edit::Reading{ edit::Result::Applied, std::nullopt, {} };
        return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, now ? Words() : say("{0} is not in the project any more", say("the part")) };
    }

    std::optional<bool> there() override
    {
        if (!atHand(*part_)) return std::nullopt;
        const auto now = heldNow();
        if (!now) return false;
        if (mapNow() != map_) return mapIsBack(*part_, map_) ? std::optional(false) : std::nullopt;
        if (sameAll(*now, left_)) return true;
        return sameAll(*now, before_) ? std::optional(false) : std::nullopt;
    }

    edit::Check checkPutBack(bool over) override
    {
        if (!atHand(*part_)) return refuses(whyNotAtHand(*part_, say("the part")));
        const std::optional<host::Part> p = host::readPart(part_->handle);
        const auto now = heldNow();
        if (!p || !now) return nothingThere();
        if (mapNow() != map_) return refuses(say("the track has another expression map now"));
        if (sameAll(*now, before_)) return nothingThere();
        if (p->locked) return refuses(say("{0} is locked in Cubase", say("the part")));
        Since since;
        const bool his = !sameAll(*now, left_);
        if (his) since.was(say("the articulations were changed"));
        since.add(heard_.putBack(*part_, say("would be changed too")));
        const edit::Check c = since.check(over);
        return his ? withHis(c, { inShort((*now)[0]), {} }) : c;
    }
    edit::Progress putBack() override
    {
        const std::optional<host::Part> p = host::readPart(part_->handle);
        if (!p) return { edit::Progress::Status::Nothing, say("{0} is not in the project any more", say("the part")) };
        const double start = startNow(*part_, *p);
        for (size_t g = 0; g < groups_.size(); ++g)
            for (size_t i = 0; i < before_[g].size(); ++i) {
                const double from = start + before_[g][i].at, to = start + (i + 1 < before_[g].size() ? before_[g][i + 1].at : to_);
                if (const host::Outcome o = host::setHeld(part_->handle, groups_[g], before_[g][i].name, std::max(from, p->start), std::min(to, p->end)); !o.ok) return progressOf(o);
            }
        return { edit::Progress::Status::Done, {} };
    }
    std::optional<edit::Reading> readPutBack() override
    {
        const auto now = heldNow();
        return edit::Reading{ !now || sameAll(*now, before_) ? edit::Result::Applied : edit::Result::NotConfirmed, std::nullopt, {} };
    }

private:
    using All = std::vector<std::vector<Held>>;     // one for each group, counted from the start of the part
    All held(double start) const
    {
        All out;
        for (const int g : groups_) {
            out.push_back(host::heldIn(part_->handle, g, start + from_, start + to_));
            for (Held& h : out.back()) h.at -= start;
        }
        return out;
    }
    std::optional<All> heldNow() const
    {
        const std::optional<host::Part> p = host::readPart(part_->handle);
        return p ? std::optional(held(startNow(*part_, *p))) : std::nullopt;
    }
    static bool sameAll(const All& a, const All& b) { return std::equal(a.begin(), a.end(), b.begin(), b.end(), same); }
    std::string mapNow() const
    {
        const std::optional<host::Part> p = host::readPart(part_->handle);
        return p ? host::mapOfTrack(p->track).value_or("") : "";
    }

    const ThingRef part_;
    const std::vector<int> groups_;
    const std::string name_;                    // "" = none
    const double from_, to_;                    // from the start of the part
    const std::vector<host::Bar> bars_;
    const HeardIn heard_;
    const edit::Description shown_;
    const std::shared_ptr<SongEdit> edit_;
    std::string map_;
    All before_, left_;
};

Json choicesOf(const std::vector<Articulation>& all)
{
    Json out = Json::array();
    for (const Articulation& a : all) out.push(Json::array().push(a.mark.name).push(a.direction ? "range" : "notes").push(a.groupName.empty() ? Json((int64_t)a.mark.group + 1) : Json(a.groupName)));
    return out;
}

} // namespace

MadeStep articulationSet(const Json& args, TaskDraft& draft)
{
    if (!draft.song()) return noStep("unavailable", "Articulations cannot be set here: " + host::arrangeMissing() + '.');
    if (const std::string why = host::expressionMissing(); !why.empty()) return noStep("unavailable", "Articulations cannot be set here: " + why + '.');
    const std::string& wanted = args["articulation"].str();
    if (args["part"].str().empty() || wanted.empty()) return noStep("bad_step", "It needs \"part\" and \"articulation\".");
    const Meant part = partMeant(args["part"].str(), draft);
    if (!part.thing) return noStep(part.reason, part.why);
    const ThingRef& t = part.thing;
    Thing& track = *t->track;
    if (track.mapFromFile) return noStep("map_not_read", "What the expression map offers is known once its file is loaded: set the articulations in a second task of this round.");
    const std::optional<std::string> map = track.mapPlanned ? track.mapPlanned : track.handle ? host::mapOfTrack(track.handle) : std::nullopt;
    if (!map || map->empty()) {
        std::string has;
        for (const std::string& m : host::mapNames()) has += (has.empty() ? "" : ", ") + m;
        return noStep("no_map", "The track has no expression map, so it has no articulations. expression_map.set gives it one" + (has.empty() ? std::string(", from an .expressionmap file; the project has none yet.") : "; the project has: " + has + '.'));
    }
    const std::vector<Articulation> all = host::articulationsOf(*map);

    // Which notes, or which range.
    Thing::Plan& plan = planOf(*t);
    PlayedChange c;
    if (const std::string why = readWhich(args, plan.notes, draft.bars, c.which); !why.empty()) return noStep("bad_step", why + '.');
    const bool single = !c.which.ones.empty() || c.which.lowest > 0 || c.which.highest < 127 || c.which.channel >= 0 || c.which.selected;
    double from = std::max(c.which.from, plan.start), to = std::min(c.which.to, plan.end);
    const bool range = !args["from"].isNull() || !args["to"].isNull();
    if (range && single) return noStep("bad_step", "\"from\" and \"to\" mean everything in a range. Leave out what picks single notes, or take \"from_bar\" and \"to_bar\" with it.");
    for (const char* const key : { "from", "to" })
        if (const Json& at = args[key]; !at.isNull()) {
            if (at.items().size() != 2) return noStep("bad_step", '"' + std::string(key) + "\" is [bar, beat].");
            double place = 0;
            if (const std::string why = readPlace(at.items()[0], at.items()[1], draft.bars, place); !why.empty()) return noStep("bad_step", '"' + std::string(key) + "\": " + why + '.');
            if (*key == 'f') c.which.from = from = std::max(place, plan.start);
            else c.which.to = to = std::min(place, plan.end);
        }
    if (to <= from + host::kSamePlace) return noStep("out_of_range", "Nothing of the part lies there.");

    // The articulation, or the groups that are cleared.
    std::vector<Articulation> meant;
    const Json& inGroup = args["group"];
    const auto isGroup = [&](const Articulation& a) { return inGroup.isInt() ? a.mark.group + 1 == inGroup.intOr(0) : sameName(a.groupName, inGroup.str()); };
    const bool clears = sameName(wanted, "none") && std::none_of(all.begin(), all.end(), [&](const Articulation& a) { return sameName(a.mark.name, wanted); });
    for (const bool byText : { false, true })
        for (const Articulation& a : all)
            if (meant.empty() || !byText)
                if ((inGroup.isNull() || isGroup(a)) && (clears || sameName(byText ? a.text : a.mark.name, wanted))) meant.push_back(a);
    if (meant.empty()) {
        MadeStep none = clears ? noStep("no_such_group", "The expression map \"" + *map + "\" has no such group. \"choices\" has its articulations: [name, for notes or a range, group].")
                               : noStep("no_such_articulation", "The expression map \"" + *map + "\" has no articulation \"" + wanted + "\". \"choices\" has what it offers: [name, for notes or a range, group].");
        none.choices = choicesOf(all);
        return none;
    }
    // Where the map has both kinds, what was picked says which one is meant.
    const auto kinds = [&](bool direction) { return std::any_of(meant.begin(), meant.end(), [&](const Articulation& a) { return a.direction == direction; }); };
    const bool direction = kinds(true) && (!kinds(false) || range);
    std::erase_if(meant, [&](const Articulation& a) { return a.direction != direction; });
    if (!clears && meant.size() > 1) {
        MadeStep none = noStep("ambiguous", "The expression map has more than one \"" + wanted + "\": add \"group\".");
        none.choices = choicesOf(meant);
        return none;
    }

    edit::Description& d = c.shown;
    std::set<int> groups;
    for (const Articulation& a : meant) groups.insert(a.mark.group);
    const Words name = clears ? (groups.size() == 1 && !meant[0].groupName.empty() ? Words(meant[0].groupName) : say("Articulations")) : Words(meant[0].mark.name);
    d.noun = say("articulation");
    d.target = { track.label, t->label, say("articulation") };
    d.wanted.text = clears ? say("cleared") : name;
    if (clears) d.action = edit::Action::Delete, d.replaces = true;
    if (t->made) d.needs.push_back(t->step);
    if (track.mapPlanned) d.needs.push_back(track.mapStep);
    const std::vector<host::Note> notes = c.which.of(plan.notes, plan.start, plan.end);
    Json told = Json::object();

    if (direction) {
        // It holds for every note there: from the first of those picked to the last.
        if (single) {
            if (notes.empty()) return noStep("no_such_notes", "There is no such note in this part.");
            from = plan.end, to = plan.start;
            for (const host::Note& n : notes) from = std::min(from, std::max(n.start, plan.start)), to = std::max(to, std::min(n.start + n.length, plan.end));
            const auto others = std::count_if(plan.notes.begin(), plan.notes.end(), [&](const host::Note& n) { return n.start >= from - host::kSamePlace && n.start < to - host::kSamePlace; });
            if ((size_t)others > notes.size())
                return noStep("holds_for_a_range", "In this expression map \"" + meant[0].mark.name + "\" is no attribute of single notes: it holds for every note in a range, and " + std::to_string(others - (long long)notes.size()) +
                                                      " other note(s) lie between those. Say the range with \"from\" and \"to\".");
        }
        for (const int g : groups)
            for (const Thing::HeldRange& r : t->heldPlanned)
                if (r.group == g && r.from < to - host::kSamePlace && r.to > from + host::kSamePlace) return noStep("twice", "An earlier step of this task sets an articulation of this group in that range already. Put it into a second task.");
        std::vector<Words> old;
        bool asWanted = !t->made && !track.mapPlanned;
        const std::optional<host::Part> p = t->made ? std::nullopt : host::readPart(t->handle);
        if (p && !track.mapPlanned)
            for (const int g : groups) {
                const double a = from - plan.start + p->start, b = to - plan.start + p->start;
                if (const auto other = host::inTheWay(t->handle, g, clears ? std::string() : meant[0].mark.name, a, b))
                    return noStep("other_part_holds", "The part \"" + other->part + "\" further behind on this track has " + (other->held.name.empty() ? "an end of an articulation" : '"' + other->held.name + '"') + " of this group at " +
                                                          placeOf(other->held.at, draft.bars).dump() + (other->hidden ? ", hidden before its start" : "") +
                                                          ", and Cubase lets that one count here. It has to go first: " + (other->hidden ? "the user can drag the start of that part to the left and delete it in the Key Editor, or mute that part." : "clear it in that part with articulation.set, or take a range that ends before it."));
                const std::vector<Held> now = host::heldIn(t->handle, g, a, b);
                asWanted &= now.size() == 1 && now[0].name == (clears ? "" : meant[0].mark.name);
                if (now.size() > 1 || (!now.empty() && !now[0].name.empty())) old.push_back(inShort(now));
            }
        if (asWanted) return noStep("no_change", clears ? "None of them holds there." : "It holds there already.");
        t->rewritten = true;
        for (const int g : groups) t->heldPlanned.push_back({ g, from, to });
        d.title = say("{0}, {1} in {2} on {3}", name, barsOf(from, to, draft.bars), t->label, track.label);
        d.old.text = listOf(old, old.size());
        if (!clears) old.empty() ? void(d.action = edit::Action::Create) : void(d.replaces = d.overwrites = true);
        d.brief = d.wanted.text;
        std::vector<host::Bar> bars;
        for (const double at : { from, to })
            if (const auto b = draft.bars.around(at)) bars.push_back(*b);
        told.set("holds_for", "range").set("from", placeOf(from, draft.bars)).set("to", placeOf(to, draft.bars));
        auto step = std::make_unique<HeldStep>(t, std::vector<int>(groups.begin(), groups.end()), clears ? std::string() : meant[0].mark.name, from - plan.start, to - plan.start, std::move(bars), std::move(d), draft.edit());
        draft.touches(t);
        return { std::move(step), {}, {}, {}, {}, {}, std::move(told) };
    }

    if (notes.empty()) return noStep("no_such_notes", "There is no such note in this part.");
    c.part = t;
    c.notes = notes.size();
    c.scope.marks = true;
    if (groups.size() == 1) c.scope.group = *groups.begin();
    std::vector<host::Played> old(notes.size());
    if (!t->made && !track.mapPlanned) {
        const std::vector<std::optional<host::Played>> now = host::played(t->handle, idsOf(notes));
        for (size_t i = 0; i < notes.size(); ++i)
            if (now[i]) old[i] = c.scope.of(*now[i]);
    }
    const size_t have = (size_t)std::count_if(old.begin(), old.end(), [](const host::Played& p) { return !p.marks.empty(); });
    const size_t alike = (size_t)std::count_if(old.begin(), old.end(), [&](const host::Played& p) { return clears ? p.marks.empty() : p.marks.size() == 1 && p.marks[0] == meant[0].mark; });
    if (alike == notes.size() && !t->copied && !track.mapPlanned) return noStep("no_change", clears ? "None of these notes has one." : "Those notes have it already.");
    if (!claimPlayed(*t, notes, c.scope, draft)) return noStep("twice", "An earlier step of this task sets an articulation of this group on one of these notes already. Put it into a second task.");
    t->rewritten = true;
    c.text = [](const host::Played& p) {
        std::vector<Words> names;
        for (const host::Mark& m : p.marks) names.push_back(m.name);
        return names.empty() ? say("none") : listOf(names, names.size());
    };
    c.changed = say("the articulations were changed");
    d.count = (int32_t)(clears ? std::max<size_t>(have, 1) : notes.size());
    d.title = say("{0}, {1} in {2} on {3}", name, notes.size() == 1 ? Words(pitchName(notes[0].pitch)) : plural((int64_t)notes.size(), say("note")), t->label, track.label);
    if (have) d.old.text = textOf(old, c.text);
    if (!clears) have ? void(d.replaces = d.overwrites = true) : void(d.action = edit::Action::Create);
    d.brief = d.wanted.text;
    for (const host::Note* n : { &notes.front(), &notes.back() })
        if (const auto b = draft.bars.around(n->start)) c.bars.push_back(*b);
    c.write = [clears, mark = meant[0].mark, group = c.scope.group](uint64_t handle, const std::vector<host::Note>& now) {
        return clears ? host::clearMarks(handle, idsOf(now), group) : host::setMark(handle, idsOf(now), mark);
    };
    told.set("holds_for", "notes");
    draft.touches(t);
    return { playedStep(std::move(c), draft.edit()), {}, {}, {}, {}, {}, std::move(told) };
}

} // namespace cunductor::requests
