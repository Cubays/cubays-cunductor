// {"kind":"expression_map.set","track":"t-..","map":"BBC Strings"}      or "file":"D:\\Maps\\strings.expressionmap", or "map":"none"
#include <algorithm>
#include <filesystem>

#include "cunductor/clean_text.h"
#include "cunductor/counted.h"
#include "cunductor/expression.h"
#include "cunductor/song_part.h"
#include "cunductor/texts.h"
#include "list.h"

namespace cunductor::requests {
namespace {

Words nameOf(const std::string& map) { return map.empty() ? say("none") : Words(map); }

class MapStep final : public edit::Step {
public:
    MapStep(ThingRef track, std::string map, std::string file, std::optional<std::string> seen, edit::Description shown, std::shared_ptr<SongEdit> edit)
        : track_(std::move(track)), map_(std::move(map)), file_(std::move(file)), seen_(std::move(seen)), shown_(std::move(shown)), edit_(std::move(edit)) {}

    edit::Description describe() const override { return shown_; }
    std::shared_ptr<edit::Batch> batch() const override { return edit_; }

    edit::Check check() override
    {
        if (const Words why = edit_->cannot(); !why.empty()) return refuses(why);
        if (!track_->handle) return notYet(*track_);
        if (const edit::Check c = ready(*track_, *edit_); c.verdict != edit::Check::Verdict::Go) return c;
        if (seen_ && now() != *seen_) return changed(say("the track has another expression map now"));
        return goes();
    }
    edit::Progress write() override
    {
        before_ = now();
        if (!track_->mapBefore) track_->mapBefore = before_;
        std::string map = map_;
        if (!file_.empty())
            if (const host::Outcome o = host::loadMap(file_, map); !o.ok) return progressOf(o);
        const host::Outcome o = host::setMap(track_->handle, map);
        left_ = now();
        return progressOf(o);
    }
    std::optional<edit::Reading> readBack() override
    {
        if (!atHand(*track_)) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, say("the track is not there any more") };
        const std::string is = now();
        return edit::Reading{ is == left_ && (!file_.empty() || is == map_) ? edit::Result::Applied : edit::Result::DifferentValue, edit::Value{ nameOf(is), {} }, {} };
    }

    std::optional<bool> there() override
    {
        if (!atHand(*track_)) return std::nullopt;
        const std::string is = now();
        return is == left_ ? std::optional(true) : is == before_ ? std::optional(false) : std::nullopt;
    }
    // Cubase has no row for the map he picks himself: its Undo of ours goes through, and leaves his.
    Words notBack() override { return atHand(*track_) && now() != before_ ? say("the track has another expression map now") : Words(); }
    edit::Check checkPutBack(bool over) override
    {
        if (!atHand(*track_)) return refuses(whyNotAtHand(*track_, say("the track")));
        const std::string is = now();
        if (is == before_) return nothingThere();
        const std::vector<std::string> maps = host::mapNames();
        if (!before_.empty() && std::find(maps.begin(), maps.end(), before_) == maps.end()) return refuses(say("the project has no expression map \"{0}\" any more", before_));
        if (is == left_) return goes();
        Since since;
        since.was(say("the track has another expression map now"));
        return withHis(since.check(over), { nameOf(is), {} });
    }
    edit::Progress putBack() override { return progressOf(host::setMap(track_->handle, before_)); }
    std::optional<edit::Reading> readPutBack() override
    {
        const std::string is = now();
        return edit::Reading{ is == before_ ? edit::Result::Applied : edit::Result::DifferentValue, edit::Value{ nameOf(is), {} }, {} };
    }

private:
    std::string now() const { return host::mapOfTrack(track_->handle).value_or(""); }

    const ThingRef track_;
    const std::string map_, file_;              // "" = none; with a file its name is only known once it is loaded
    const std::optional<std::string> seen_;
    const edit::Description shown_;
    const std::shared_ptr<SongEdit> edit_;
    std::string before_, left_;
};

bool sameName(const std::string& a, const std::string& b)
{
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](unsigned char x, unsigned char y) { return tolower(x) == tolower(y); });
}

} // namespace

MadeStep expressionMapSet(const Json& args, TaskDraft& draft)
{
    const std::string &on = args["track"].str(), &wanted = args["map"].str(), &file = args["file"].str();
    if (on.empty() || wanted.empty() == file.empty()) return noStep("bad_step", "It needs \"track\" and one of \"map\" and \"file\".");
    if (!draft.song()) return noStep("unavailable", "Expression maps cannot be set here: " + host::arrangeMissing() + '.');
    if (const std::string why = host::expressionMissing(); !why.empty()) return noStep("unavailable", "Expression maps cannot be set here: " + why + '.');
    const Meant track = trackMeant(on, draft);
    if (!track.thing) return noStep(track.reason, track.why);
    const ThingRef& t = track.thing;
    if (t->made ? !kindOf(t->type)->parts : host::holdsParts(t->handle) != host::Holds::Parts || t->isFolder) return noStep("wrong_kind", "Only an instrument or MIDI track has an expression map.");

    std::string map, shown;
    if (file.empty()) {
        const std::vector<std::string> maps = host::mapNames();
        const auto exact = std::find(maps.begin(), maps.end(), wanted);
        const auto found = exact != maps.end() ? exact : std::find_if(maps.begin(), maps.end(), [&](const std::string& m) { return sameName(m, wanted); });
        if (found != maps.end()) map = *found;
        else if (!sameName(wanted, "none")) {
            MadeStep none = noStep("no_such_map", maps.empty() ? "The project has no expression map yet. Give \"file\", the whole path of an .expressionmap file." : "The project has no expression map \"" + wanted + "\". \"choices\" has its own; another one comes with \"file\", the whole path of an .expressionmap file.");
            none.choices = Json::array();
            for (const std::string& m : maps) none.choices.push(m);
            return none;
        }
    } else {
        const std::filesystem::path path(std::u8string(file.begin(), file.end()));
        std::error_code none;
        if (!path.is_absolute()) return noStep("bad_file", "\"file\" is the whole path of an .expressionmap file on this computer.");
        if (!std::filesystem::is_regular_file(path, none)) return noStep("bad_file", "There is no file at that path.");
        const std::u8string name = path.filename().u8string();
        shown = panel::cleanText(std::string(name.begin(), name.end()), kMaxName);
    }
    const std::optional<std::string> now = t->made ? std::nullopt : std::optional(host::mapOfTrack(t->handle).value_or(""));
    if (!draft.claim("expression map " + keyOf(t))) return noStep("twice", "An earlier step of this task sets the expression map of this track already.");
    if (file.empty() && now.value_or("") == map) return noStep("no_change", map.empty() ? "The track has no expression map." : "The track has this expression map already.");
    t->mapPlanned = map;
    t->mapFromFile = !file.empty();
    t->mapStep = draft.step;

    edit::Description d;
    d.replaces = now && !now->empty();
    d.noun = say("expression map");
    d.target = { t->label, say("expression map") };
    if (now) d.old.text = nameOf(*now);
    d.wanted.text = file.empty() ? nameOf(map) : Words(shown);
    if (t->made) d.needs = { t->step };
    draft.touches(t);
    MadeStep made{ std::make_unique<MapStep>(t, map, file, now, std::move(d), draft.edit()), {}, {}, {}, {}, {} };
    // What it is called in the project, for articulation.set and the next expression_map.set.
    if (!file.empty()) made.found = [t] { return atHand(*t) ? Json::object().set("map", host::mapOfTrack(t->handle).value_or("")) : Json::object(); };
    return made;
}

} // namespace cunductor::requests
