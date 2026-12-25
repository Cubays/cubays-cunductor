// A value that a curve moves says that it is the one at the cursor, and setting it directly is refused before anything is written.
#include <algorithm>

#include "chain_world.h"
#include "cunductor/requests.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using C = host::FakeCubase;
constexpr char kMoved[] = " at the cursor (a curve moves it)";

Json ask(const char* op, std::string args)
{
    std::replace(args.begin(), args.end(), '\'', '"');
    Request r;
    r.op = op;
    r.args = Json::parse(args).value_or(Json());
    const Work work = answer(r);
    for (int i = 0; i < 1000; ++i)
        if (const auto reply = work()) return reply->ok ? reply->result : Json::object().set("code", reply->code);
    return {};
}

// A track with a send and a synth, then a curve for the volume, pan, mute and send of the one and for a parameter of the other.
struct Moved : ChainWorld {
    uint64_t vox = cubase.addTrack(C::kAudio, "Vox"), hall = cubase.addTrack(C::kFx, "Hall");
    uint64_t synth = instrument("Synth", "Vital", vital("Init", 60));
    std::string plugin = pluginIdOf(synth);
    Moved() { cubase.channel(vox).sends[0] = { true, false, -3, 6.02, "", { host::Destination::Kind::Fx, "Hall", hall, 0 } }; }

    std::string curve(const std::string& value, const std::string& from, const std::string& to)
    {
        return kindStep("automation.write", "'track':'" + track("Vox") + "'," + value + ",'points':[[9,1," + from + "],[13,1," + to + "]]");
    }
    void curves()
    {
        run("[" + curve("'value':'volume'", "-6", "-3") + "," + curve("'value':'pan'", "-20", "0") + "," + curve("'value':'mute'", "true", "false") + "," +
            curve("'value':'send','send':1", "-12", "-6") + "," + curve("'value':'send_on','send':1", "true", "false") + "," +
            kindStep("automation.write", "'plugin':'" + plugin + "','parameter':7,'points':[[9,1,0.2],[13,1,0.8]]") + "]");
        CHECK(w.windowState() == TaskState::Done);
    }
    std::string setSend(const std::string& rest) { return "[" + kindStep("send.set", "'track':'" + track("Vox") + "','send':1," + rest) + "]"; }
    std::string setParameter() { return "[" + kindStep("parameter.set", "'plugin':'" + plugin + "','parameter':7,'to_value':0.9") + "]"; }
    Json row(const std::string& name)
    {
        const Json project = ask("project", "{}");
        for (const Json& t : project["tracks"].items())
            if (t["name"].str() == name) return t;
        return {};
    }
    Json parameter()
    {
        const Json reply = ask("plugin", "{'plugin':'" + plugin + "','parameter':7}");
        return reply["parameters"].items().empty() ? Json() : Json(reply["parameters"].items()[0]);
    }
};

bool marked(const Json& v) { return v.str().ends_with(kMoved); }

void theValuesSayIt()
{
    Moved s;
    const Json before = s.row("Vox");
    CHECK(!marked(before["volume"]) && !before["mute"].isString() && s.parameter().has("value"));
    s.curves();
    const Json vox = s.row("Vox");
    const Json sends = vox["sends"];
    CHECK(marked(vox["volume"]) && vox["volume"].str().starts_with(before["volume"].str()));
    CHECK(marked(vox["pan"]) && marked(vox["mute"]) && vox["mute"].str().starts_with("false "));
    CHECK(sends.items().size() == 1 && marked(sends.items()[0]["level"]) && marked(sends.items()[0]["on"]));
    CHECK(vox["automation"].items().size() == 5 && !marked(s.row("Synth")["volume"]));
    const Json p = s.parameter();
    CHECK(p.has("value_at_cursor") && !p.has("value") && marked(p["text"]));

    s.cubase.curve(s.vox, 1)->muted = true;                     // a muted lane moves nothing
    CHECK(!marked(s.row("Vox")["volume"]) && marked(s.row("Vox")["pan"]));
    s.cubase.readOn.clear();                                    // nor does any with Read off
    CHECK(!marked(s.row("Vox")["pan"]) && !s.row("Vox")["mute"].isString() && s.parameter().has("value") && !marked(s.parameter()["text"]));
}

void settingIsRefused()
{
    Moved s;
    s.curves();
    CHECK(s.refused(s.setSend("'level':'-9'")) == "automation_holds: A curve moves this send.");
    CHECK(s.refused(s.setSend("'on':false")) == "automation_holds: A curve moves this send.");
    CHECK(s.refused(s.setSend("'pre':true")) == "taken");
    CHECK(s.refused(s.setParameter()) == "automation_holds: A curve moves this parameter.");

    const std::set<std::string> read = s.cubase.readOn;
    s.cubase.readOn.clear();                                    // with Read off both can be set
    CHECK(s.refused(s.setSend("'level':'-9'")) == "taken" && s.refused(s.setParameter()) == "taken");

    for (const bool send : { true, false }) {                   // Read back on between the window and the click
        s.cubase.readOn.clear();
        s.propose(send ? s.setSend("'level':'-9'") : s.setParameter());
        s.cubase.readOn = read;
        s.w.click();
        CHECK(s.stepState(0) != "done" && s.cubase.channel(s.vox).sends[0].level == -3 && s.cubase.device(s.synth)->value == 0.5);
    }
}

} // namespace

void movedValuesTests()
{
    theValuesSayIt();
    settingIsRefused();
}
