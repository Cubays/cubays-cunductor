#include "check.h"
#include "cunductor/made_presets.h"
#include "vst3_preset.h"

namespace cunductor::presets::test {
namespace {

const std::string kSomeClass = "0123456789ABCDEF0123456789ABCDEF";
const wchar_t kPath[] = L"C:\\VST3 Presets\\Maker\\Thing\\Warm Room.vstpreset";
const char kInfo[] = "\xEF\xBB\xBF<?xml version=\"1.0\"?>\r\n<MetaInfo>\r\n\t<Attribute id=\"PlugInName\" value=\"Thing &amp; Co\" type=\"string\" flags=\"writeProtected\"/>\r\n"
                     "\t<Attribute id=\"MusicalCategory\" value=\"Pad\" type=\"string\"/>\r\n</MetaInfo>\r\n";

void good()
{
    const Block comp = bytes("component"), cont = bytes("controller");
    auto preset = parsePreset(vstPreset(kSomeClass, { { "Comp", comp }, { "Cont", cont }, { "Info", bytes(kInfo) } }), kPath, nullptr);
    CHECK(preset && preset->format == Format::VstPreset && preset->plugin == "Thing & Co" && preset->style == "Pad" && preset->name == "Warm Room" && preset->classId == kSomeClass);
    if (!preset) return;
    CHECK(belongsTo(*preset, "0123456789abcdef0123456789ABCDEF") && !belongsTo(*preset, kVitalClass) && !belongsTo(*preset, ""));
    State now{ kSomeClass, "Before", bytes("old"), bytes("old too") };
    auto built = buildState(*preset, now, nullptr);
    CHECK(built && built->component == comp && built->controller == cont && built->presetName == "Warm Room" && built->classId == kSomeClass);
    // Without a controller part the old one is not written over the new state.
    preset = parsePreset(vstPreset(kSomeClass, { { "Comp", comp } }), kPath, nullptr);
    built = preset ? buildState(*preset, now, nullptr) : std::nullopt;
    CHECK(built && built->component == comp && built->controller.empty() && preset->plugin.empty());
    Why why;
    now.classId = kVitalClass;
    CHECK(preset && !buildState(*preset, now, &why) && why.refusal == Refusal::WrongPlugin);
}

void knownPlugins()
{
    // Inside is a state of Vital or Serum: the same checks as for their own files.
    Json document = vitalDocument("");
    auto vital = parsePreset(vstPreset(kVitalClass, { { "Comp", vitalState(document.dump()) }, { "Cont", {} } }), kPath, nullptr);
    CHECK(vital && vital->plugin == "Vital" && vital->name == "Warm Room" && vital->format == Format::VstPreset);
    auto built = vital ? buildState(*vital, vitalNow(vitalDocument("Before")), nullptr) : std::nullopt;
    CHECK(built && std::string(built->component.begin(), built->component.end()).find("\"preset_name\":\"Warm Room\"") != std::string::npos);
    CHECK(whyNot(vstPreset(kVitalClass, { { "Comp", vitalState("{\"settings\":{") } }), kPath).refusal == Refusal::Broken);
    CHECK(whyNot(vstPreset(kVitalClass, { { "Comp", bytes("no bank") } }), kPath).refusal == Refusal::Broken);

    const Block chunk = serumChunk({});
    for (const auto& [id, state] : { std::pair{ kSerumClass, chunk }, std::pair{ kSerumVst2Class, bank(chunk, "XfsX") } }) {
        auto serum = parsePreset(vstPreset(id, { { "Comp", state } }), kPath, nullptr);
        CHECK(serum && serum->plugin == "Serum" && serum->name == "Invented Pluck");
        built = serum ? buildState(*serum, { kSerumClass, "", chunk, {} }, nullptr) : std::nullopt;
        CHECK(built && built->component == chunk);       // also from the VST 2 version into the VST3 one
    }
    CHECK(whyNot(vstPreset(kSerumClass, { { "Comp", bytes("nothing") } }), kPath).refusal == Refusal::Broken);
}

void broken()
{
    const Block file = vstPreset(kSomeClass, { { "Comp", bytes("component") }, { "Cont", bytes("controller") } });
    for (size_t cut : { (size_t)4, (size_t)47, (size_t)48, (size_t)60, file.size() - 41, file.size() - 1 })
        CHECK(whyNot(Block(file.begin(), file.begin() + cut), kPath).refusal == Refusal::Broken);
    auto changed = [&](size_t at, std::initializer_list<uint8_t> to) {
        Block bad = file;
        for (uint8_t b : to) bad[at++] = b;
        return whyNot(bad, kPath).refusal;
    };
    const size_t list = 48 + 9 + 10;
    CHECK(changed(8, { 'x' }) == Refusal::Broken);                          // class id
    CHECK(changed(47, { 0xFF }) == Refusal::Broken);                        // place of the list, negative
    CHECK(changed(40, { 0, 0 }) == Refusal::Broken);                        // ... inside the header
    CHECK(changed(list, { 'l' }) == Refusal::Broken);
    CHECK(changed(list + 4, { 0xFF, 0xFF, 0xFF, 0x7F }) == Refusal::Broken);     // number of parts
    CHECK(changed(list + 4, { 3 }) == Refusal::Broken);
    CHECK(changed(list + 12 + 7, { 0x80 }) == Refusal::Broken);             // place of a part, negative
    CHECK(changed(list + 20 + 7, { 0x7F }) == Refusal::Broken);             // its size
    CHECK(changed(list + 20, { 0xF0 }) == Refusal::Broken);
    CHECK(whyNot(vstPreset(kSomeClass, { { "Comp", bytes("a") }, { "Comp", bytes("b") } }), kPath).refusal == Refusal::Broken);
}

void noState()
{
    CHECK(whyNot(vstPreset(kSomeClass, { { "Prog", bytes("LPXF") }, { "Info", bytes(kInfo) } }), kPath).refusal == Refusal::NoState);
    CHECK(whyNot(vstPreset(kSomeClass, {}), kPath).refusal == Refusal::NoState);
    CHECK(whyNot(vstPreset(kSomeClass, { { "Comp", {} } }), kPath).refusal == Refusal::NoState);
}

void info()
{
    const Block xml = bytes(kInfo);
    CHECK(infoValue(xml, "PlugInName") == "Thing & Co" && infoValue(xml, "Nothing").empty() && infoValue({}, "PlugInName").empty());
    CHECK(infoValue(bytes("<Attribute id=\"A\" value=\"never ends"), "A").empty() && infoValue(bytes("<Attribute id=\"A\"> value=\"b\""), "A").empty());
}

} // namespace

void vstPresetTests()
{
    good();
    knownPlugins();
    broken();
    noState();
    info();
}

} // namespace cunductor::presets::test
