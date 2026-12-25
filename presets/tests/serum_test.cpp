#include "bytes.h"
#include "check.h"
#include "cunductor/made_presets.h"
#include "serum2.h"
#include "vst2_bank.h"

namespace cunductor::presets::test {
namespace {

const wchar_t kPath[] = L"C:\\x\\From File.fxp";

Refusal ofChunk(const Block& chunk) { return whyNot(fxp(chunk), kPath).refusal; }

Block chunkOf(const Block& first, const Block& second)
{
    Block out = first;
    append(out, second);
    for (int i = 0; i < 4; ++i) out.push_back((uint8_t)(first.size() >> i * 8));
    return out;
}

void good()
{
    SerumMade made;
    const Block chunk = serumChunk(made);
    auto preset = parsePreset(fxp(chunk), kPath, nullptr);
    CHECK(preset && preset->format == Format::Serum1 && preset->plugin == "Serum" && preset->name == made.name && preset->author == made.author);
    if (!preset) return;
    CHECK(belongsTo(*preset, kSerumClass) && belongsTo(*preset, kSerumVst2Class) && !belongsTo(*preset, serum2::kClassId) && !belongsTo(*preset, kVitalClass));

    // The VST3 version holds the chunk as it is, the VST 2 version in a bank.
    SerumMade before{ .name = "Before", .value = 0.1f };
    auto plain = buildState(*preset, { kSerumClass, "Before", serumChunk(before), {} }, nullptr);
    CHECK(plain && plain->component == chunk && plain->presetName == made.name);
    auto inBank = buildState(*preset, { kSerumVst2Class, "Before", bank(serumChunk(before), "XfsX"), {} }, nullptr);
    auto held = inBank ? findBank(inBank->component) : std::nullopt;
    CHECK(held && Block(held->chunk.begin(), held->chunk.end()) == chunk && be32(inBank->component, 20) == inBank->component.size() - 24);
    if (plain && inBank) {
        CHECK(compareStates(*plain, *plain).match == Match::Same);
        CHECK(compareStates(*inBank, *inBank).match == Match::Same);
    }

    // Older files hold a shorter block; without a name inside, the program's name and then the file's name count.
    for (size_t size : { 20704, 21528, 28232, 33872 }) CHECK(ofChunk(serumChunk({ .settings = size })) == Refusal::None);
    auto unnamed = parsePreset(fxp(serumChunk({ .name = "" }), "Program"), kPath, nullptr);
    CHECK(unnamed && unnamed->name == "Program");
    unnamed = parsePreset(fxp(serumChunk({ .name = "\x01\x02" }), ""), kPath, nullptr);
    CHECK(unnamed && unnamed->name == "From File");
    auto latin = parsePreset(fxp(serumChunk({ .name = "Caf\xE9" })), kPath, nullptr);
    CHECK(latin && latin->name == "Caf\xC3\xA9");
}

void broken()
{
    const Block chunk = serumChunk({}), file = fxp(chunk);
    for (size_t cut : { (size_t)1, (size_t)3, (size_t)59, (size_t)60, (size_t)100, file.size() / 2, file.size() - 1 }) {
        Refusal r = whyNot(Block(file.begin(), file.begin() + cut), kPath).refusal;
        CHECK(r == (cut < 60 ? Refusal::UnknownFormat : Refusal::Broken));
    }
    const size_t first = le32(chunk, chunk.size() - 4);
    for (size_t at : { (size_t)0, first / 2, first - 1, first, chunk.size() - 6 }) {   // both streams carry a checksum
        Block bad = chunk;
        bad[at] ^= 0x55;
        CHECK(ofChunk(bad) == Refusal::Broken);
    }
    for (uint32_t length : { 0u, 7u, (uint32_t)first - 1, (uint32_t)first + 1, (uint32_t)chunk.size(), 0xFFFFFFFFu }) {
        Block bad = chunk;
        for (int i = 0; i < 4; ++i) bad[bad.size() - 4 + i] = (uint8_t)(length >> i * 8);
        CHECK(ofChunk(bad) == Refusal::Broken);
    }
    CHECK(ofChunk({}) == Refusal::Broken);
    CHECK(ofChunk(serumChunk({ .settings = 2000 })) == Refusal::Broken);
    Block huge = file;
    huge[56] = 0xFF;        // the chunk claims 4 GB
    CHECK(whyNot(huge, kPath).refusal == Refusal::Broken);
}

void hostile()
{
    // Small files that unpack to more than Serum can hold.
    Block settings = packed(serumSettings({}));
    CHECK(ofChunk(chunkOf(packed(Block(2u << 20)), packed(Block(100)))) == Refusal::Broken);
    Why why = whyNot(fxp(chunkOf(settings, packed(Block((256u << 20) + 1)))), kPath);
    CHECK(why.refusal == Refusal::Broken && why.text.find("unpacks to more") != std::string::npos);
    // Something between the streams.
    Block padded = settings;
    append(padded, Block(16));
    CHECK(ofChunk(chunkOf(padded, packed(Block(100)))) == Refusal::Broken);
}

void wrong()
{
    const Block chunk = serumChunk({});
    CHECK(whyNot(fxp(chunk, "x", "Nr8v"), kPath).refusal == Refusal::UnknownFormat);
    auto preset = parsePreset(fxp(chunk), kPath, nullptr);
    Why why;
    if (!preset) return;
    CHECK(!buildState(*preset, { serum2::kClassId, "", chunk, {} }, &why) && why.refusal == Refusal::WrongPlugin);
    CHECK(!buildState(*preset, { kSerumClass, "", {}, {} }, &why) && why.refusal == Refusal::PluginState);
    CHECK(!buildState(*preset, { kSerumClass, "", bytes("XferJson, a state of Serum 2"), {} }, &why) && why.refusal == Refusal::PluginState);
    CHECK(!buildState(*preset, { kSerumClass, "", bank(chunk, "Vita"), {} }, &why) && why.refusal == Refusal::PluginState);
}

void serum2Files()
{
    const Block file = serum2File(R"({"presetName":"Rust\u0007","presetAuthor":"Nobody","productVersion":"2.0.16","tags":["Poly","Mono",7]})");
    CHECK(whyNot(file, L"a.SerumPreset").refusal == Refusal::NotYet);
    auto header = serum2::parseHeader(file);
    CHECK(header && header->name == "Rust" && header->author == "Nobody" && header->tags == "Poly, Mono" && header->version == "2.0.16");
    Block bad = file;
    bad[16] = 0x80;         // a header of 2^63 bytes
    CHECK(!serum2::parseHeader(bad));
    CHECK(!serum2::parseHeader(Bytes(file).first(12)) && !serum2::parseHeader(Bytes(file).first(40)));
    CHECK(!serum2::parseHeader(serum2File("[1]")) && !serum2::parseHeader(serum2File("{")));
}

} // namespace

void serumTests()
{
    good();
    broken();
    hostile();
    wrong();
    serum2Files();
}

} // namespace cunductor::presets::test
