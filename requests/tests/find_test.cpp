#include "chain_world.h"
#include "cunductor/requests.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

Json find(std::string args)
{
    std::replace(args.begin(), args.end(), '\'', '"');
    Request r;
    r.op = "find";
    r.args = Json::parse(args).value_or(Json());
    const Work work = answer(r);
    for (int i = 0; i < 10000; ++i, Sleep(1))
        if (const auto reply = work()) return reply->ok ? reply->result : Json::object().set("code", reply->code);
    return {};
}

void plugins()
{
    ChainWorld s;
    s.kind("Echo").off = true;
    const Json all = find("{'what':'instruments'}"), one = find("{'what':'effects','words':'echo'}"), page = find("{'what':'effects','max':1}");
    CHECK(all["total"].intOr(0) == 2 && all["next"].isNull() && all["plugins"].items()[0].dump() == "{\"id\":\"i-" + presets::test::kVitalClass + "\",\"name\":\"Vital\",\"maker\":\"Maker\",\"category\":\"Synth\"}");
    CHECK(one["plugins"].items().size() == 1 && one["plugins"].items()[0]["switched_off"].boolOr(false));
    CHECK(page["next"].intOr(0) == 2 && find("{'what':'effects','max':1,'first':2}")["plugins"].items()[0]["name"].str() == "Plain EQ" && find("{'what':'x'}")["code"].str() == code::badRequest);
}

// By the category too, and what is of it comes before what only is called so.
void byCategory()
{
    ChainWorld s;
    s.cubase.installed = { { "ID 0", "Amp", "Neural", "Fx|Distortion|Reverb", false }, { "ID 1", "Clarity DeReverb", "Waves", "Fx|Restoration", false }, { "ID 2", "REVerence", "Steinberg", "Fx|Reverb", false },
                           { "ID 3", "H-Reverb", "Waves", "Fx|Reverb", false }, { "ID 4", "Plain EQ", "FabFilter", "Fx|EQ", false } };
    const auto names = [](const std::string& words) {
        std::string all;
        const Json found = find("{'what':'effects','words':'" + words + "'}");
        for (const Json& p : found["plugins"].items()) all += p["name"].str() + ' ';
        return all;
    };
    CHECK(names("reverb") == "REVerence H-Reverb Amp Clarity DeReverb " && names("Fx|Reverb") == "REVerence H-Reverb " && names("waves REVERB") == "H-Reverb Clarity DeReverb ");
    CHECK(names("fab eq") == "Plain EQ " && names("reverb eq").empty() && names("") == "Amp Clarity DeReverb REVerence H-Reverb Plain EQ ");
}

void soundList()
{
    ChainWorld s;
    s.sound("Pack/BA Growl.vital", presets::test::vitalDocument("BA Growl").set("preset_style", "").dump());
    s.sound("Pack/Broken.vital", "{\"author\":\"x\"");
    s.read();
    const Json all = find("{'what':'sounds'}");
    CHECK(all["total"].intOr(0) == 4 && all["plugins"]["Vital"].intOr(0) == 4 && all["styles"].has("Bass") && all["authors"].has("Anna") && all["next"].isNull());
    const Json warm = find("{'what':'sounds','words':'warm','style':'bass','author':'ann','plugin':'vital'}");
    CHECK(warm["sounds"].items().size() == 1);
    const Json w = warm["sounds"].items()[0];
    CHECK(w["id"].str() == s.soundIdOf("Warm") && w["name"].str() == "Warm Bass" && w["style"].str() == "Bass" && !w.has("style_guessed") && w["loadable"].boolOr(false) && w["folder"].str() == "Pack" && !w.has("path"));
    CHECK(find("{'what':'sounds','words':'growl'}")["sounds"].items()[0]["style_guessed"].boolOr(false));
    const Json broken = find("{'what':'sounds','words':'broken'}")["sounds"].items()[0];
    CHECK(!broken["loadable"].boolOr(true) && broken["why_not"].str() == "the file is damaged or locked");
    const Json first = find("{'what':'sounds','max':3}");
    const Json next = find("{'what':'sounds','max':3,'first':4,'revision':" + first["revision"].dump() + "}");
    CHECK(first["next"].intOr(0) == 4 && next["sounds"].items().size() == 1 && !next.has("moved") && !next.has("plugins"));
    s.cubase.installed.push_back(s.kind("Vital"));      // as VST 2 too
    s.cubase.installed.back().identity = "ID Vital 2";
    CHECK(find("{'what':'sounds','words':'warm'}")["sounds"].items()[0]["loadable"].boolOr(false));
    s.cubase.installed.clear();
    CHECK(find("{'what':'sounds','words':'warm'}")["sounds"].items()[0]["why_not"].str() == "no plug-in of that name is installed");
}

// A VST preset with a program for one of the plug-in's own lists and no state is known from the listing; a sound a step has
// refused is remembered.
void notLoadable()
{
    ChainWorld s;
    const presets::test::Block kit = presets::test::vstPreset(presets::test::kVitalClass, { { "Prog", { 'p' } } });
    s.sound("Kits/Mine.vstpreset", { kit.begin(), kit.end() });
    s.read();
    const auto first = [](const std::string& words) { return find("{'what':'sounds','words':'" + words + "'}")["sounds"].items()[0]; };
    CHECK(!first("mine")["loadable"].boolOr(true) && first("mine")["why_not"].str() == "it holds a program for one of the plug-in's own lists, which only Cubase can load");
    CHECK(first("warm")["loadable"].boolOr(false));
    soundRefused(*soundNumber(s.soundIdOf("Warm")), "it cannot be read");
    CHECK(!first("warm")["loadable"].boolOr(true) && first("warm")["why_not"].str() == "it cannot be read");
}

} // namespace

void findTests()
{
    plugins();
    byCategory();
    soundList();
    notLoadable();
}
