// command.run: one of Cubase's own commands, or a macro of his. What it changes only Cubase knows, so both histories are looked at
// before and after, and it goes back with Cubase's Undo alone, while nothing else has come on top.
#include "../command_trace.h"
#include "../commands.h"
#include "../pointing.h"
#include "cunductor/clean_text.h"
#include "cunductor/context.h"
#include "cunductor/edit_history.h"
#include "cunductor/markers.h"
#include "cunductor/pointing.h"
#include "cunductor/texts.h"
#include "cunductor/transport.h"
#include "list.h"

namespace cunductor::requests {
namespace {

using Status = edit::Progress::Status;
using Took = host::CommandRun::Took;

constexpr size_t kMostLike = 8;             // commands named in place of one that is not there

Json selectedNow(const host::Pointing& at)
{
    host::Bars bars;
    Json out = pointingResult(at, host::readMarkers(), bars), tracks = Json::array();
    const host::Context c = host::readContext();
    for (const host::Track& t : c.selected) tracks.push(Json::object().set("id", t.id).set("name", t.name));
    if (!c.selected.empty()) out.set("tracks", std::move(tracks));
    if ((size_t)c.selectedCount > c.selected.size()) out.set("track_count", c.selectedCount);
    return out;
}

// What Undo takes next in the MixConsole History, so many rows.
std::vector<host::ChangeRow> newestOfMixer(size_t count)
{
    std::vector<host::ChangeRow> out;
    for (host::ChangeRow& r : host::changeRows(host::History::Mixer).value_or(std::vector<host::ChangeRow>()))
        if (r.done && out.size() < count) out.push_back(std::move(r));
    return out;
}

class CommandStep final : public edit::Step {
public:
    // What the client is told, also while it runs.
    struct Told {
        std::unique_ptr<host::CommandRun> run;
        Json json = Json::object();
        std::vector<uint64_t> tracks;       // that it has changed something on

        // What it has opened is told from then on, also when it is closed again.
        const Json& now()
        {
            if (const std::string window = run ? run->window() : std::string(); !window.empty()) json.set("opened", window);
            return json;
        }
    };

    CommandStep(host::Command what, edit::Description shown, std::shared_ptr<Told> told) : what_(std::move(what)), shown_(std::move(shown)), told_(std::move(told)) {}
    ~CommandStep() override
    {
        if (told_->run) told_->run->change().drop();
        told_->run.reset();
    }

    edit::Description describe() const override { return shown_; }
    edit::Limits limits() const override { return { 600, 10 * 60 * 1000 }; }     // a row of the MixConsole History comes 0.3 s late

    edit::Check check() override
    {
        if (const auto now = host::readTransport(); now && now->recording) return refuses(say("Cubase is recording"));
        return goes();
    }
    edit::Progress write() override
    {
        if (host::canRun(what_) == false) return { Status::Nothing, notNowText() };
        const host::Pointing at = host::readPointing();
        told_->json.set("selected", selectedNow(at));
        trace_.emplace();
        return start(what_, at.audio.count || at.range ? firstRowMs(what_) : 0);      // with nothing to compute on no row comes
    }
    edit::Progress resume() override
    {
        if (back_) return goOnBack();
        const Took took = told_->run->ask();
        if (took == Took::No) return { Status::Working, {} };
        if (took == Took::Yes || !told_->run->rows().empty()) return { Status::Done, {} };
        told_->run.reset();
        nothingHappened();
        if (took == Took::Busy) return { Status::NotNow, say("a menu, a list or a dialog is open in Cubase") };
        return { Status::Nothing, notNowText() };
    }
    uint64_t row() override { return mixer_.empty() ? edit_ = host::asOne(told_->run ? told_->run->rows() : rows_) : 0; }

    std::optional<edit::Reading> readBack() override
    {
        trace_->read();
        host::CommandRun& run = *told_->run;
        rows_ = run.rows();
        edit_ = host::asOne(rows_);
        mixer_ = trace_->mixerRows();
        run.change().own.rows = mixer_;
        told_->now();
        told_->run.reset();
        told_->tracks = trace_->tracks();
        const Json traced = trace_->told();
        for (const Json::Member& m : traced.members()) told_->json.set(m.first, m.second);
        const bool none = rows_.empty() && mixer_.empty();
        if (none && trace_->none()) nothingHappened();
        if (none && !trace_->none()) told_->json.set("entry", "it came too late to be known as Cunductor's, so only the user's own Undo takes it back");
        const Words left = trace_->none() ? say("no entry in the Edit History") : Words(panel::cleanText(trace_->titles(), 150));
        return edit::Reading{ edit::Result::Applied, edit::Value{ left, {} }, {}, none };
    }

    std::optional<bool> there() override
    {
        if (!edit_ && mixer_.empty()) return std::nullopt;
        return editStands() || mixerStands();
    }
    edit::Check checkPutBack(bool) override
    {
        if (there() != true) return nothingThere();
        if (editStands())
            for (const host::HistoryRow& r : host::historyRows()) {
                if (!r.done) continue;
                if (r.id != edit_) return refuses(above(r.title));
                break;
            }
        for (const host::ChangeRow& r : newestOfMixer(mixerLeft()))
            if (!isMixer(r.row)) return refuses(above(r.title));
        return goes();
    }
    edit::Progress putBack() override
    {
        back_ = true;
        if (editStands())
            if (const host::Outcome o = host::undoTo(edit_); !o.ok) return { o.later ? Status::NotNow : Status::Nothing, o.why };
        return goOnBack();
    }
    std::optional<edit::Reading> readPutBack() override
    {
        back_ = false;
        const bool gone = there() != true, some = editStands() != (edit_ != 0) || mixerLeft() < mixer_.size();
        return edit::Reading{ gone ? edit::Result::Applied : some ? edit::Result::Partly : edit::Result::NotConfirmed, std::nullopt, {} };
    }

private:
    void nothingHappened()
    {
        if (const std::string place = placeOf(what_); !place.empty())
            told_->json.set("focus", "It works in " + place + ". If nothing happened, the focus was elsewhere: ask the user to click into it, then send the command again.");
    }
    static Words notNowText()
    {
        const std::string window = host::frontWindow();
        return window.empty() ? say("Cubase does not take the command as things are now") : say("Cubase does not take the command with this window in front: {0}", panel::cleanText(window, 150));
    }
    static Words above(const std::string& title) { return say("\"{0}\" came after it in Cubase, and only Undo takes a command back", title); }

    edit::Progress start(const host::Command& c, int firstRow = 0)
    {
        host::Outcome refused;
        told_->run = host::CommandRun::start(c, firstRow, refused);
        if (told_->run) return { Status::Working, {} };
        return { refused.later ? Status::NotNow : Status::Nothing, refused.why };
    }

    bool editStands() const
    {
        if (edit_)
            for (const host::HistoryRow& r : host::historyRows())
                if (r.id == edit_ && r.done) return true;
        return false;
    }
    bool isMixer(uint64_t row) const { return std::find(mixer_.begin(), mixer_.end(), row) != mixer_.end(); }
    size_t mixerLeft() const
    {
        if (mixer_.empty()) return 0;
        size_t left = 0;
        for (const host::ChangeRow& r : host::changeRows(host::History::Mixer).value_or(std::vector<host::ChangeRow>())) left += r.done && isMixer(r.row);
        return left;
    }
    bool mixerStands() const { return mixerLeft() > 0; }

    // Cubase's Undo of the MixConsole History is a command itself, one row at a time.
    edit::Progress goOnBack()
    {
        if (told_->run) {
            const Took took = told_->run->ask();
            if (took == Took::No) return { Status::Working, {} };
            told_->run.reset();
            if (took == Took::Nobody || took == Took::Refused) return { Status::Done, {} };     // what is left is read
        }
        const std::vector<host::ChangeRow> next = mixerLeft() ? newestOfMixer(1) : std::vector<host::ChangeRow>();
        if (next.empty() || !isMixer(next[0].row)) return { Status::Done, {} };
        const edit::Progress p = start({ "MixConsole History", "Undo MixConsole Step" });
        return p.status == Status::Nothing ? edit::Progress{ Status::Done, {} } : edit::Progress{ Status::Working, p.detail };
    }

    const host::Command what_;
    const edit::Description shown_;
    const std::shared_ptr<Told> told_;
    std::optional<CommandTrace> trace_;
    std::vector<uint64_t> rows_, mixer_;    // of the Edit History, and of the MixConsole History, by the numbers each has
    uint64_t edit_ = 0;                     // see host::asOne
    bool back_ = false;
};

} // namespace

MadeStep commandRun(const Json& args, TaskDraft& draft)
{
    const std::string& id = args["command"].str();
    if (id.empty()) return noStep("bad_step", "It needs \"command\", the id of one from cunductor_find, for example \"Edit/Duplicate\".");
    for (const std::string& missing : { host::commandsMissing(), host::changesMissing() })
        if (!missing.empty()) return noStep("unavailable", "Commands cannot be run here: " + missing + '.');
    const std::optional<host::Command> c = commandCalled(id);
    if (!c) {
        MadeStep no = noStep("no_such_command", "Cubase has no command \"" + id + "\". Ids are made of the English category and name, as cunductor_find gives them.");
        no.choices = Json::array();
        const std::vector<host::Command> like = commandsWith(id.substr(id.find('/') + 1));
        for (size_t i = 0; i < like.size() && i < kMostLike; ++i) no.choices.push(Json::array().push(commandId(like[i])).push(like[i].nameShown));
        return no;
    }
    if (const std::string why = whyNotRun(*c); !why.empty()) return noStep("command_refused", "Cunductor does not run \"" + id + "\": " + why + '.');
    // One before it can select what it needs.
    if (!draft.step && host::canRun(*c) == false) {
        const std::string place = placeOf(*c), window = host::frontWindow();
        return noStep("command_not_now", "Cubase does not take \"" + id + "\" as things are: it needs something else selected, or the focus in " + (place.empty() ? "another window or editor" : place) + ", which only a click of the user gives." + (window.empty() ? "" : " The window in front in Cubase is \"" + window + "\"."));
    }

    edit::Description d;
    d.noun = say("Cubase command");
    d.title = shorter(id, say("{0}: {1}", panel::cleanText(c->categoryShown, 60), panel::cleanText(c->nameShown, 120)));
    d.target = { d.title };
    auto told = std::make_shared<CommandStep::Told>();
    draft.touches([told](host::Marked& all) { all.tracks.insert(all.tracks.end(), told->tracks.begin(), told->tracks.end()); });
    return { std::make_unique<CommandStep>(*c, std::move(d), told), {}, {}, {}, {}, {}, {}, [told]() -> Json { return told->now(); } };
}

} // namespace cunductor::requests
