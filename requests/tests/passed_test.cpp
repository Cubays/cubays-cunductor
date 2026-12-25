// Steps that would change nothing are passed over, and what the refusals say about order and size.
#include <cmath>

#include "chain_world.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using C = host::FakeCubase;

void passedOver()
{
    ChainWorld s;
    const uint64_t vox = s.cubase.addTrack(C::kAudio, "Vox");
    s.cubase.channel(vox).volume = 0;
    const std::string id = s.track("Vox");
    const auto mix = [&](const char* what) { return "{'kind':'mix.set','track':'" + id + "'," + what + "}"; };
    const auto rename = [&](const char* name) { return "{'kind':'track.rename','track':'" + id + "','name':'" + name + "'}"; };

    // The others run; each step keeps the number it was sent with.
    s.run("[" + mix("'volume':'0'") + "," + rename("Vox") + "," + mix("'volume':'-3'") + "]");
    CHECK(s.w.windowState() == TaskState::Done && s.cubase.channel(vox).volume == -3);
    const Json all = s.result()["steps"];
    CHECK(all.items().size() == 3 && all.items()[0]["state"].str() == "already_so" && all.items()[1]["state"].str() == "already_so" && all.items()[2]["state"].str() == "done");
    for (int i = 0; i < 3; ++i) CHECK(all.items()[i]["step"].intOr(0) == i + 1);
    CHECK(all.items()[0]["why"].str() == "The volume of that track is 0.00 dB already." && s.w.shown.steps.size() == 1);
    s.w.finish();

    // Nothing to do at all: done, and no row of it.
    const size_t rows = s.cubase.rows.size();
    const Json none = s.propose("[" + mix("'volume':'-3'") + "," + rename("Vox") + "]");
    CHECK(none["state"].str() == "done" && none["over"].boolOr(false) && none["steps"].items().size() == 2 && none["steps"].items()[1]["step"].intOr(0) == 2);
    CHECK(s.cubase.rows.size() == rows);

    // A refusal says the number the client gave the step, also one found behind a passed one.
    const Json no = s.propose("[" + mix("'volume':'-3'") + "," + mix("'volume':'x'") + "]");
    CHECK(no["state"].str() == "not_taken" && no["step"].intOr(0) == 2);
    s.cubase.channel(vox).write = true;             // found by the check of the whole list
    const Json checked = s.propose("[" + rename("Vox") + "," + mix("'volume':'-9'") + "]");
    CHECK(checked["reason"].str() == "automation_write" && checked["step"].intOr(0) == 2);
    s.cubase.channel(vox).write = false;

    const uint64_t lead = s.instrument("Lead", "Vital", ChainWorld::vital("Mine", 33), "Mine");
    const std::string of = "'plugin':'" + host::pluginsOf(lead).instrument->id + "','parameter':7,";
    s.run("[{'kind':'parameter.set'," + of + "'to':'60'}]");
    s.w.finish();
    const Json same = s.propose("[{'kind':'parameter.set'," + of + "'to':'60'}]");
    CHECK(same["state"].str() == "done" && same["steps"].items()[0]["state"].str() == "already_so");

    // A passed step leaves nothing behind that would refuse a later one for the same thing.
    s.run("[{'kind':'parameter.set'," + of + "'to':'60'},{'kind':'parameter.set'," + of + "'to':'80'}]");
    CHECK(s.w.windowState() == TaskState::Done && std::fabs(s.cubase.device(lead)->value - 0.8) < 1e-6);
    s.w.finish();

    // A refusal of the check over the whole list says the client's number too.
    s.cubase.device(lead)->writes = true;
    const Json late = s.propose("[{'kind':'parameter.set'," + of + "'to':'80'},{'kind':'parameter.set'," + of + "'to':'20'}]");
    CHECK(late["reason"].str() == "automation_write" && late["step"].intOr(0) == 2);
}

void whichOrderWorks()
{
    ChainWorld s;
    s.cubase.addTrack(C::kAudio, "Vox");
    const std::string curve = "{'kind':'automation.write','track':'" + s.track("Vox") + "','value':'volume','points':[[3,1,-6]]}";
    const std::string signature = "{'kind':'signature.set','signature':'3/4'}";
    CHECK(s.refused("[" + signature + "," + curve + "]") == "taken");
    s.run("[" + curve + "," + signature + "]");
    CHECK(s.w.windowState() == TaskState::Done);
}

} // namespace

void passedTests()
{
    passedOver();
    whichOrderWorks();
}
