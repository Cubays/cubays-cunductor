// quick_control.point, .clear and .set, the reading of Quick Controls, and "hear": which control he means.
#include "../src/list.h"
#include "chain_world.h"
#include "cunductor/requests.h"
#include "hearing.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using C = host::FakeCubase;

struct QuickWorld : ChainWorld {
    uint64_t lead = cubase.addTrack(C::kAudio, "Lead");
    std::string t = track("Lead");
    int64_t clock = 0;
    int due = -1;

    QuickWorld()
    {
        cubase.addInsert(lead, 0, "Filter");
        cubase.addInsert(lead, 1, "Delay");
    }
    std::string filter() { return pluginIdOf(lead, 0); }
    std::string param() { return "'parameter':" + std::to_string(C::kParam); }
    std::string cutoff() { return "'plugin':'" + filter() + "'," + param(); }
    std::string of(const std::string& kind, int number, const std::string& rest = "") { return "[" + kindStep("quick_control." + kind, "'track':'" + t + "','number':" + std::to_string(number) + (rest.empty() ? "" : "," + rest)) + "]"; }
    std::string own(const std::string& kind, int number, const std::string& rest = "") { return "[" + kindStep("quick_control." + kind, "'plugin':'" + filter() + "','number':" + std::to_string(number) + (rest.empty() ? "" : "," + rest)) + "]"; }
    const C::Moves* at(uint64_t device, int number)
    {
        const auto q = cubase.quick.find({ device, number - 1 });
        return q == cubase.quick.end() ? nullptr : &q->second;
    }
    void next() { w.goesOn = false, later(); }
    Json read(Work (*what)(const Request&), const char* key, const std::string& id)
    {
        Request r;
        r.args.set(key, id);
        Work work = what(r);
        for (int i = 0; i < 100; ++i)
            if (std::optional<Reply> reply = work()) return reply->result["quick_controls"];
        return {};
    }

    void listens() { useHearing({ [this](int ms) { due = ms; }, [this] { return clock; } }); }
    Json ask(std::string args)
    {
        std::replace(args.begin(), args.end(), '\'', '"');
        Request r;
        r.op = "hear";
        r.args = Json::parse(args).value_or(Json());
        const std::optional<Reply> reply = answer(r)();
        return !reply ? Json() : reply->ok ? reply->result : Json::object().set("code", reply->code);
    }
    Json after(const std::string& id, int ms)
    {
        const int64_t until = clock + ms;
        while (due >= 0 && clock + due <= until) clock += std::exchange(due, -1), tickHearing();
        clock = until;
        return ask("{'hearing':'" + id + "'}");
    }
};

// "Put the cutoff on the third knob of my controller, and the volume on the fourth."
void pointsAndClears()
{
    QuickWorld s;
    const uint64_t channel = s.cubase.channelOf(s.lead), filter = s.cubase.device(s.lead, 0)->id;
    s.run(s.of("point", 3, s.cutoff()));
    CHECK(s.w.windowState() == TaskState::Done && s.at(channel, 3) && s.at(channel, 3)->device == filter && s.at(channel, 3)->number == C::kParam && s.step(0)["now"].str() == "Mix");
    CHECK(s.w.shown.steps.size() == 1 && s.w.shown.steps[0].title == "Quick Control 3 on Lead");
    s.next();
    s.run(s.of("point", 4, "'value':'volume'"));
    const Json all = s.read(requests::channel, "track", s.t);
    CHECK(all.items().size() == 2 && all.items()[0].dump() == "{\"number\":3,\"name\":\"Mix\",\"text\":\"50 %\",\"plugin\":\"" + s.filter() + "\",\"parameter\":7,\"plugin_name\":\"Filter\"}");
    CHECK(all.items()[1]["number"].intOr(0) == 4 && all.items()[1]["value"].str() == "volume" && !all.items()[1].has("plugin"));

    s.next();
    s.run(s.of("point", 3, "'value':'pan'"));
    CHECK(s.at(channel, 3)->kind == C::Moves::kPan && s.w.shown.steps[0].summary == "Mix to Pan");
    s.putBack();
    CHECK(s.w.windowState() == TaskState::PutBack && s.at(channel, 3)->device == filter && s.at(channel, 3)->kind == C::Moves::kParameter);

    s.next();
    s.run(s.of("clear", 3));
    CHECK(s.w.windowState() == TaskState::Done && !s.at(channel, 3) && s.step(0)["now"].str() == "None");
    s.cubase.quick[{ channel, 2 }] = { 0, C::Moves::kVolume, channel };       // his own since
    s.w.press("Put back");
    s.w.run();
    CHECK(s.at(channel, 3)->kind == C::Moves::kVolume && s.w.windowState() != TaskState::PutBack);
}

void ofThePlugin()
{
    QuickWorld s;
    const uint64_t filter = s.cubase.device(s.lead, 0)->id;
    s.run(s.own("point", 1, s.param()));
    CHECK(s.w.windowState() == TaskState::Done && s.at(filter, 1) && s.at(filter, 1)->device == filter);
    CHECK(s.read(plugin, "plugin", s.filter()).dump() == "[{\"number\":1,\"name\":\"Mix\",\"text\":\"50 %\",\"parameter\":7}]");
    CHECK(s.read(plugin, "plugin", s.pluginIdOf(s.lead, 1)).isNull());
    s.putBack();
    CHECK(!s.at(filter, 1));
}

// The value goes the way of parameter.set, mix.set and send.set.
void setsWhatItPointsTo()
{
    QuickWorld s;
    const uint64_t channel = s.cubase.channelOf(s.lead);
    s.cubase.quick[{ channel, 0 }] = { 0, C::Moves::kParameter, s.cubase.device(s.lead, 0)->id, C::kParam };
    s.cubase.quick[{ channel, 1 }] = { 0, C::Moves::kVolume, channel };
    s.cubase.quick[{ channel, 2 }] = { 0, C::Moves::kOther, channel, 0x1000 };
    s.run(s.of("set", 1, "'to_value':0.25"));
    CHECK(s.w.windowState() == TaskState::Done && s.cubase.device(s.lead, 0)->value == 0.25 && s.w.shown.steps[0].title.find("Filter") != std::string::npos);
    s.next();
    s.run(s.of("set", 2, "'to':'-6 dB'"));
    CHECK(s.w.windowState() == TaskState::Done && std::fabs(s.cubase.channel(s.lead).volume + 6) < 0.01);
    s.next();
    CHECK(s.refused(s.of("set", 2, "'to_value':0.5")).starts_with("bad_step: ") && s.refused(s.of("set", 3, "'to':'On'")).starts_with("cannot_be_set: "));
    CHECK(s.refused(s.of("set", 4, "'to':'1'")).starts_with("points_to_nothing: "));
}

void refusals()
{
    QuickWorld s;
    s.cubase.addTrack(C::kAudio, "Vox");
    s.cubase.addInsert(s.cubase.track("Vox")->handle, 0, "Comp");
    const std::string other = "'plugin':'" + s.pluginIdOf(s.cubase.track("Vox")->handle, 0) + "'," + s.param();
    CHECK(s.refused(s.of("point", 9, s.cutoff())).starts_with("bad_value: ") && s.refused(s.of("point", 0, s.cutoff())).starts_with("bad_value: "));
    CHECK(s.refused("[" + kindStep("quick_control.point", "'number':1,'value':'volume'") + "]").starts_with("bad_step: ") && s.refused(s.of("point", 1)).starts_with("bad_step: "));
    CHECK(s.refused(s.of("point", 1, other)).starts_with("other_track: ") && s.refused(s.of("clear", 1)).starts_with("no_change: "));
    CHECK(s.refused(s.of("point", 1, "'plugin':'" + s.filter() + "','parameter':99")).starts_with("no_such_parameter: "));
    CHECK(s.refused("[" + kindStep("quick_control.point", "'track':'" + s.t + "','number':1," + s.cutoff()) + "," + kindStep("quick_control.clear", "'track':'" + s.t + "','number':1") + "]").starts_with("twice: "));
    CHECK(s.refused("[" + kindStep("track.create", "'type':'audio','name':'Pad','as':'$pad'") + "," + kindStep("quick_control.point", "'track':'$pad','number':1,'value':'volume'") + "]").starts_with("no_controls_yet: "));
    s.cubase.quick[{ s.cubase.channelOf(s.lead), 0 }] = { 0, C::Moves::kOther, 0 };
    CHECK(s.refused(s.of("clear", 1)).starts_with("unreadable: "));
    host::stop();
    s.cubase.noQuickControls = true;
    CHECK(host::start(host::table()).empty() && s.ask("{'plugin':'p-1'}")["did"].str() == "unavailable");
}

// "Which knob do you mean? Turn it once."
void hearsWhatHeTurns()
{
    QuickWorld s;
    s.listens();
    C::Device& filter = *s.cubase.device(s.lead, 0);
    filter.value = 0.5;
    const Json begun = s.ask("{'track':'" + s.t + "','hint':'  Turn\\n the cutoff  '}");
    const std::string id = begun["hearing"].str();
    CHECK(begun["did"].str() == "waiting" && !begun["over"].boolOr(true) && s.cubase.hearing.size() == 2);
    s.w.tabSeen = true;
    s.w.desk->showPanel(true);
    CHECK(!s.w.isUp && s.w.view.waitsFor == "Lead  ·  AI  Turn the cutoff");                     // he sees that somebody waits ...
    CHECK(s.after(id, 1000)["did"].str() == "waiting");
    s.cubase.touched.push_back({ filter.id, C::kParam });
    filter.value = 0.6;
    CHECK(s.after(id, 800)["did"].str() == "waiting");
    filter.value = 0.75;                                    // he goes on turning
    CHECK(s.after(id, 800)["did"].str() == "waiting");
    const Json r = s.after(id, 2000);
    s.later();
    CHECK(s.w.view.waitsFor.empty());                       // ... and no longer than that
    CHECK(r["did"].str() == "shown" && r["over"].boolOr(false) && r["plugin"]["id"].str() == s.filter() && r["track"]["id"].str() == s.t);
    CHECK(r["parameter"]["id"].intOr(0) == C::kParam && r["parameter"]["name"].str() == "Mix" && r["parameter"]["value"].numberOr(0) == 0.75 && r["parameter"]["before"]["value"].numberOr(0) == 0.5);
    CHECK(r["parameter"]["text"].str() == "75 %" && r["parameter"]["before"]["text"].str() == "50 %" && s.cubase.hearing.empty() && s.cubase.quick.empty() && s.due < 0);
    filter.value = 0.9;                                     // and once more, before anybody asks
    CHECK(s.after(id, 0)["parameter"]["text"].str() == "90 %");
}

void endsByItself()
{
    QuickWorld s;
    s.listens();
    std::string id = s.ask("{'plugin':'" + s.filter() + "'}")["hearing"].str();
    CHECK(hearingWaitsFor() == "Filter");
    s.w.desk->showPanel(true);
    CHECK(s.w.isUp && s.w.view.waitsFor == "Filter");
    CHECK(s.cubase.hearing.size() == 1 && s.after(id, 4 * 60 * 1000)["did"].str() == "nobody" && s.cubase.hearing.empty() && s.due < 0);

    CHECK(hearingWaitsFor().empty());
    const std::string first = s.ask("{'plugin':'" + s.filter() + "'}")["hearing"].str();
    id = s.ask("{'plugin':'" + s.pluginIdOf(s.lead, 1) + "'}")["hearing"].str();           // the next one ends it
    CHECK(s.cubase.hearing.size() == 1 && s.ask("{'hearing':'" + first + "'}")["did"].str() == "forgotten");
    CHECK(s.ask("{'hearing':'" + id + "','stop':true}")["did"].str() == "stopped" && s.cubase.hearing.empty() && s.after(id, 500)["did"].str() == "stopped");

    id = s.ask("{'plugin':'" + s.filter() + "'}")["hearing"].str();
    s.cubase.hearing.clear();                                                              // it is gone
    CHECK(s.after(id, 500)["did"].str() == "gone");
    id = s.ask("{'plugin':'" + s.filter() + "'}")["hearing"].str();
    dropHearing();
    CHECK(s.cubase.hearing.empty());
    CHECK(s.ask("{}")["did"].str() == "bad_request" && s.ask("{'plugin':'p-9'}")["code"].str() == code::unknownId);
    s.cubase.addTrack(C::kAudio, "Dry");
    CHECK(s.ask("{'track':'" + s.track("Dry") + "'}")["did"].str() == "nothing_to_hear");
}

} // namespace

void quickControlTests()
{
    pointsAndClears();
    ofThePlugin();
    setsWhatItPointsTo();
    refusals();
    hearsWhatHeTurns();
    endsByItself();
    dropHearing();
}
