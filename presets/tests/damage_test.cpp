// Every format with bytes changed, cut out and doubled at random places (the same ones in every run): each file is refused with a
// reason or gives a state that can be read back.
#include <random>

#include "check.h"
#include "cunductor/made_presets.h"
#include "serum2.h"

namespace cunductor::presets::test {
namespace {

void damage(Block& data, std::mt19937& random)
{
    auto any = [&](size_t below) { return below ? (size_t)random() % below : 0; };
    for (size_t n = 1 + any(3); n && !data.empty(); --n) {
        size_t at = any(data.size());
        switch (any(5)) {
        case 0: data[at] = (uint8_t)random(); break;
        case 1: data[at] ^= (uint8_t)(1u << any(8)); break;
        case 2: data.resize(at); break;
        case 3: data.erase(data.begin() + at, data.begin() + std::min(data.size(), at + 1 + any(40))); break;
        case 4: {
            Block part(data.begin() + at, data.begin() + std::min(data.size(), at + 1 + any(40)));
            data.insert(data.begin() + any(data.size()), part.begin(), part.end());
            break;
        }
        }
    }
}

// Without the long base64 texts, where most changes would land.
Json shortDocument()
{
    Json document = vitalDocument("Glass");
    Json table = document["settings"]["wavetables"].items()[0];
    table.set("groups", Json());
    return with(document, "wavetables", Json::array().push(table).push(table).push(table));
}

void many(const Block& file, const State& now, int runs, const wchar_t* path)
{
    std::mt19937 random(7);
    int accepted = 0, contradictions = 0;
    for (int i = 0; i < runs; ++i) {
        Block bad = file;
        damage(bad, random);
        contradictions += whyNot(bad, path).refusal == Refusal::Unreadable;
        auto preset = parsePreset(bad, path, nullptr);
        if (!preset) continue;
        ++accepted;
        Why why;
        auto state = buildState(*preset, now, &why);
        contradictions += state ? compareStates(*state, *state).match != Match::Same : why.refusal == Refusal::None;
    }
    CHECK(contradictions == 0);
    CHECK(accepted < runs);
}

} // namespace

void damageTests()
{
    const std::string some = "0123456789ABCDEF0123456789ABCDEF";
    const Block vital = bytes(shortDocument().dump()), chunk = serumChunk({ .settings = 20704, .sounds = 64 });
    const State runningVital = vitalNow(shortDocument()), runningSerum{ kSerumVst2Class, "", bank(chunk, "XfsX"), {} };
    many(vital, runningVital, 3000, L"a.vital");
    many(fxp(chunk), runningSerum, 1500, L"a.fxp");
    many(vstPreset(some, { { "Comp", bytes("component") }, { "Cont", bytes("x") }, { "Info", bytes("<Attribute id=\"PlugInName\" value=\"x\"/>") } }),
         { some, "", bytes("old"), {} }, 5000, L"a.vstpreset");
    many(vstPreset(kVitalClass, { { "Comp", vitalState(shortDocument().dump()) } }), runningVital, 1500, L"a.vstpreset");

    // Damaged present states: the preset is refused, or the new state is whole.
    std::mt19937 random(11);
    int contradictions = 0;
    auto presetV = parsePreset(vital, L"a.vital", nullptr);
    auto presetS = parsePreset(fxp(chunk), L"a.fxp", nullptr);
    for (int i = 0; presetV && presetS && i < 1500; ++i) {
        for (const auto& [preset, now] : { std::pair{ &*presetV, runningVital }, std::pair{ &*presetS, runningSerum } }) {
            State bad = now;
            damage(bad.component, random);
            Why why;
            auto state = buildState(*preset, bad, &why);
            contradictions += state ? compareStates(*state, *state).match != Match::Same : why.refusal == Refusal::None;
        }
    }
    CHECK(presetV && presetS && contradictions == 0);

    // The header readers of the index.
    const Block two = serum2File(R"({"presetName":"Rust","tags":["Poly"]})");
    for (int i = 0; i < 3000; ++i) {
        Block bad = two;
        damage(bad, random);
        serum2::parseHeader(bad);
    }
}

} // namespace cunductor::presets::test
