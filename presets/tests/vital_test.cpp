#include <algorithm>

#include "bytes.h"
#include "check.h"
#include "json_match.h"
#include "cunductor/made_presets.h"
#include "vst2_bank.h"

namespace cunductor::presets::test {
namespace {

Refusal of(const Json& document) { return whyNot(bytes(document.dump())).refusal; }

// The JSON a state holds, read here by hand: up to the first zero of the chunk at byte 176.
Json jsonIn(const State& state)
{
    std::string text(state.component.begin() + 176, state.component.end());
    auto json = Json::parse(text.substr(0, text.find('\0')));
    return json ? *json : Json();
}

void good()
{
    Json document = vitalDocument("Glass Harp");
    Why why;
    auto preset = parsePreset(bytes(document.dump()), L"D:\\p\\File Name.vital", &why);
    CHECK(preset && why.refusal == Refusal::None);
    if (!preset) return;
    CHECK(preset->format == Format::Vital && preset->plugin == "Vital" && preset->name == "Glass Harp" && preset->author == "Nobody");
    CHECK(preset->style == "Lead" && preset->version == "1.5.5");
    CHECK(belongsTo(*preset, kVitalClass) && belongsTo(*preset, "56535456697461766974616c00000000") && !belongsTo(*preset, kSerumClass) && !belongsTo(*preset, ""));

    State now = vitalNow(vitalDocument("Before", "1.5.5", 20));
    now.controller = { 1, 2, 3 };
    auto built = buildState(*preset, now, &why);
    CHECK(built && why.refusal == Refusal::None);
    if (!built) return;
    CHECK(sameJson(jsonIn(*built), document));
    CHECK(built->classId == kVitalClass && built->presetName == "Glass Harp" && built->controller == now.controller);
    // Both sizes fit, and the framework's bytes behind the JSON are kept.
    const Block& c = built->component;
    CHECK(be32(c, 16 + 4) == c.size() - 16 - 8);
    CHECK(be32(c, 16 + 156) == c.size() - 16 - 160);
    CHECK(std::equal(c.end() - 32, c.end(), now.component.end() - 32));
    CHECK(std::equal(c.begin(), c.begin() + 20, now.component.begin()));
    CHECK(compareStates(*built, *built).match == Match::Same);
}

void name()
{
    // Without preset_name, or with an empty one, the file's name goes in.
    for (Json document : { vitalDocument(""), vitalDocument("x").set("preset_name", "") }) {
        auto preset = parsePreset(bytes(document.dump()), L"C:\\a.b\\\u96EA \u00E9 \"q\".vital", nullptr);
        CHECK(preset && preset->name == "\xE9\x9B\xAA \xC3\xA9 \"q\"");
        if (!preset) continue;
        auto built = buildState(*preset, vitalNow(vitalDocument("Before")), nullptr);
        CHECK(built && jsonIn(*built)["preset_name"].str() == preset->name && built->presetName == preset->name);
    }
    CHECK(whyNot(bytes("\xEF\xBB\xBF" + vitalDocument("BOM").dump())).refusal == Refusal::None);
}

void broken()
{
    const std::string text = vitalDocument("x").dump();
    for (size_t cut : { (size_t)1, (size_t)2, (size_t)40, text.size() / 2, text.size() - 2, text.size() - 1 })
        CHECK(whyNot(bytes(text.substr(0, cut))).refusal == Refusal::Broken);
    CHECK(whyNot(bytes("")).refusal == Refusal::Broken);
    CHECK(whyNot(bytes("not json")).refusal == Refusal::Broken);
    CHECK(whyNot(bytes("not json"), L"C:\\x.txt").refusal == Refusal::UnknownFormat);
    CHECK(whyNot(bytes(text + "x")).refusal == Refusal::Broken);
    CHECK(whyNot(bytes(text + std::string(1, '\0') + text)).refusal == Refusal::Broken);
    std::string zero = text;
    zero[text.find("Nobody") + 2] = '\0';       // the plug-in would stop reading here
    CHECK(whyNot(bytes(zero)).refusal == Refusal::Broken);
    std::string bad = text;
    bad[text.find("Nobody") + 2] = '\xFF';      // no UTF-8
    CHECK(whyNot(bytes(bad)).refusal == Refusal::Broken);
    for (const char* number : { "NaN", "1e999", "01", "+1", "1.", ".5", "Infinity" }) {
        std::string odd = text;
        odd.replace(odd.find(":60"), 3, std::string(":") + number);
        CHECK(whyNot(bytes(odd)).refusal == Refusal::Broken);
    }
}

void wrongKinds()
{
    const Json good = vitalDocument("x");
    CHECK(of(good) == Refusal::None);
    CHECK(whyNot(bytes("{}")).refusal == Refusal::Broken);
    CHECK(whyNot(bytes("[]")).refusal == Refusal::Broken);
    CHECK(of(Json(good).set("settings", 1)) == Refusal::Broken);
    CHECK(of(Json(good).set("synth_version", 1.5)) == Refusal::Broken);
    CHECK(of(Json(good).set("synth_version", "new")) == Refusal::Broken);
    CHECK(of(Json(good).set("author", Json())) == Refusal::Broken);
    CHECK(of(Json(good).set("preset_name", 5)) == Refusal::Broken);
    CHECK(of(with(good, "lfos", Json())) == Refusal::Broken);
    CHECK(of(with(good, "sample", Json())) == Refusal::Broken);
    CHECK(of(with(good, "modulations", Json::array().push(1))) == Refusal::Broken);

    // Lengths that would make Vital read past what is there.
    Json sample = good["settings"]["sample"];
    CHECK(of(with(good, "sample", Json(sample).set("length", 101))) == Refusal::Broken);
    CHECK(of(with(good, "sample", Json(sample).set("length", -1))) == Refusal::Broken);
    CHECK(of(with(good, "sample", Json(sample).set("samples", "****"))) == Refusal::Broken);
    CHECK(of(with(good, "sample", Json(sample).set("samples_stereo", base64(100)))) == Refusal::Broken);
    CHECK(of(with(good, "sample", Json(sample).set("samples_stereo", base64(200)))) == Refusal::None);

    Json lfo = good["settings"]["lfos"].items()[0];
    auto lfos = [&](const Json& first) {
        Json list = Json::array().push(first);
        for (int i = 0; i < 7; ++i) list.push(lfo);
        return with(good, "lfos", list);
    };
    CHECK(of(lfos(Json(lfo).set("num_points", 4))) == Refusal::Broken);
    CHECK(of(lfos(Json(lfo).set("num_points", 0))) == Refusal::Broken);
    CHECK(of(lfos(Json(lfo).set("smooth", 1))) == Refusal::Broken);
    auto points = [&](int n) {
        Json points = Json::array(), powers = Json::array();
        for (int i = 0; i < n; ++i) points.push(0.5).push(0.5), powers.push(0.0);
        return lfos(Json(lfo).set("num_points", n).set("points", points).set("powers", powers));
    };
    CHECK(of(points(130)) == Refusal::None);
    CHECK(of(points(131)) == Refusal::Broken);
    CHECK(of(points(130).set("synth_version", "1.0.7")) == Refusal::Broken);
    CHECK(of(points(100).set("synth_version", "1.0.7")) == Refusal::None);

    Json table = good["settings"]["wavetables"].items()[0];
    auto tables = [&](const Json& part) {
        Json groups = Json::array().push(Json::object().set("components", Json::array().push(part)));
        return with(good, "wavetables", Json::array().push(Json(table).set("groups", groups)).push(table).push(table));
    };
    Json part = table["groups"].items()[0]["components"].items()[0];
    auto frame = [&](int position, const std::string& wave) {
        return tables(Json(part).set("keyframes", Json::array().push(Json::object().set("position", position).set("wave_data", wave))));
    };
    CHECK(of(tables(part)) == Refusal::None);
    CHECK(of(tables(Json(part).set("keyframes", Json()))) == Refusal::None);        // Vital's own empty list
    CHECK(of(tables(Json(part).set("type", "Hostile Source"))) == Refusal::Broken);
    CHECK(of(tables(Json(part).set("interpolation", "1"))) == Refusal::Broken);
    CHECK(of(frame(256, base64(8192))) == Refusal::None);
    CHECK(of(frame(257, base64(8192))) == Refusal::Broken);
    CHECK(of(frame(-1, base64(8192))) == Refusal::Broken);
    CHECK(of(frame(0, base64(8188))) == Refusal::Broken);
}

void hostile()
{
    // Nesting, number of values, one object with very many members: refused by a walk over the text, before anything is built.
    std::string deep = "{\"a\":" + std::string(100'000, '[') + std::string(100'000, ']') + "}";
    Why why = whyNot(bytes(deep));
    CHECK(why.refusal == Refusal::Broken && why.text.find("nested too deep") != std::string::npos);
    std::string many = "{\"a\":[0";
    for (int i = 0; i < 300'000; ++i) many += ",0";
    why = whyNot(bytes(many + "]}"));
    CHECK(why.refusal == Refusal::Broken && why.text.find("too many values") != std::string::npos);
    std::string wide = "{\"a\":0";
    for (int i = 0; i < 100'000; ++i) wide += ",\"k" + std::to_string(i) + "\":0";
    why = whyNot(bytes(wide + "}"));
    CHECK(why.refusal == Refusal::Broken && why.text.find("too many members") != std::string::npos);
    Block big((64u << 20) + 1, ' ');
    CHECK(whyNot(big).refusal == Refusal::TooBig);
}

void forThePlugin()
{
    auto built = [](const Json& preset, const Json& now) {
        Why why;
        auto parsed = parsePreset(bytes(preset.dump()), L"x.vital", &why);
        if (parsed && !buildState(*parsed, vitalNow(now), &why) && why.refusal == Refusal::None) return Refusal::Unreadable;
        return why.refusal;
    };
    const Json good = vitalDocument("x");
    CHECK(built(good, good) == Refusal::None);
    // Newer by major or minor version is ignored by Vital without a word; a newer patch is not.
    CHECK(built(vitalDocument("x", "1.6.0"), good) == Refusal::NewerVersion);
    CHECK(built(vitalDocument("x", "2.0.0"), good) == Refusal::NewerVersion);
    CHECK(built(vitalDocument("x", "1.10.0"), good) == Refusal::NewerVersion);
    CHECK(built(vitalDocument("x", "1.5.9"), good) == Refusal::None);
    CHECK(built(vitalDocument("x", "0.6.1"), good) == Refusal::None);
    CHECK(built(with(good, "filter_1_cutoff", "60"), good) == Refusal::Broken);
    CHECK(built(with(good, "filter_1_cutoff", true), good) == Refusal::Broken);
    CHECK(built(with(good, "unknown_setting", 1.0), good) == Refusal::None);
    CHECK(built(with(good, "lfos", Json::array()), good) == Refusal::Broken);
    Json modulation = Json::object().set("source", "lfo_1").set("destination", "no_such_thing");
    CHECK(built(with(good, "modulations", Json::array().push(modulation)), good) == Refusal::Broken);
    // Fewer modulations are filled up, so that the state read back can be compared.
    modulation.set("destination", "volume");
    auto few = parsePreset(bytes(with(good, "modulations", Json::array().push(modulation)).dump()), L"x.vital", nullptr);
    auto state = few ? buildState(*few, vitalNow(good), nullptr) : std::nullopt;
    CHECK(state && jsonIn(*state)["settings"]["modulations"].items().size() == 64);

    // A present state that is not Vital's.
    Why why;
    auto preset = parsePreset(bytes(good.dump()), L"x.vital", nullptr);
    if (!preset) return;
    for (const Block& odd : { Block{}, bytes("VstW"), bytes("no state at all"), bank(bytes("{broken"), "Vita"), bank(bytes(good.dump()), "XfsX") }) {
        CHECK(!buildState(*preset, { kVitalClass, "", odd, {} }, &why) && why.refusal == Refusal::PluginState);
        CHECK(why.text.starts_with("the preset cannot be put into the plug-in, because "));
    }
    Block cut = vitalNow(good).component;
    cut.resize(cut.size() - 40);
    CHECK(!buildState(*preset, { kVitalClass, "", cut, {} }, &why) && why.refusal == Refusal::PluginState);
    CHECK(!buildState(*preset, { kSerumClass, "", vitalNow(good).component, {} }, &why) && why.refusal == Refusal::WrongPlugin);
}

} // namespace

void vitalTests()
{
    good();
    name();
    broken();
    wrongKinds();
    hostile();
    forThePlugin();
}

} // namespace cunductor::presets::test
