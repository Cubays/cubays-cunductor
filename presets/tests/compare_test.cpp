#include "check.h"
#include "json_match.h"
#include "cunductor/made_presets.h"

namespace cunductor::presets::test {
namespace {

void vital()
{
    const State meant = vitalNow(vitalDocument("Glass", "1.0.7", 60));
    Comparison same = compareStates(meant, vitalNow(vitalDocument("Glass", "1.5.5", 60.000002)));
    CHECK(same.match == Match::Same && same.nameTaken && same.compared > 100 && !same.different && same.differences.empty());
    // Settings the plug-in adds are no difference, one it changes or drops is.
    CHECK(compareStates(meant, vitalNow(with(vitalDocument("Glass"), "new_setting", 1.0))).match == Match::Same);
    Comparison partly = compareStates(meant, vitalNow(vitalDocument("Glass", "1.5.5", 72)));
    CHECK(partly.match == Match::Partly && partly.different == 1 && partly.differences.size() == 1);
    CHECK(partly.differences.size() == 1 && partly.differences[0] == "filter_1_cutoff: 60 expected, 72 found");
    CHECK(partly.text.find("1 of ") != std::string::npos && partly.text.find("1.0.7") != std::string::npos);
    CHECK(compareStates(vitalNow(with(vitalDocument("Glass"), "old_setting", 1.0)), vitalNow(vitalDocument("Glass"))).different == 1);

    // Vital keeping the sound it had, as with a preset it ignores.
    Comparison other = compareStates(meant, vitalNow(vitalDocument("Before")));
    CHECK(other.match == Match::Other && !other.nameTaken && other.text.find("\"Before\"") != std::string::npos);
    CHECK(compareStates(meant, { kVitalClass, "Glass", bytes("rubbish"), {} }).match == Match::Other);
    CHECK(compareStates({ kVitalClass, "", {}, {} }, meant).match == Match::CannotTell);
    CHECK(compareStates(meant, { kSerumClass, "Glass", meant.component, {} }).match == Match::Other);

    // Longer lists: an extra frame or part is a difference although all that was meant is there.
    Json tables = Json::array().push(1).push(2);
    JsonMatch match;
    matchJson(Json::object().set("list", Json::array().push(1)), Json::object().set("list", tables), "", match);
    CHECK(match.different == 1 && match.differences[0] == "list: a list of 1 expected, a list of 2 found");
}

std::string base64Of(const std::vector<int16_t>& sound)
{
    static const char* const kLetters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    std::vector<uint8_t> b;
    for (int16_t v : sound) b.push_back((uint8_t)v), b.push_back((uint8_t)((uint16_t)v >> 8));
    const size_t over = (3 - b.size() % 3) % 3;
    b.resize(b.size() + over);
    for (size_t i = 0; i < b.size(); i += 3)
        for (int shift = 18; shift >= 0; shift -= 6) out += kLetters[(b[i] << 16 | b[i + 1] << 8 | b[i + 2]) >> shift & 63];
    return out.replace(out.size() - over, over, over, '=');
}

// What Vital writes back differently by itself is no difference.
void vitalByItself()
{
    auto compared = [](const std::string& setting, const Json& meant, const Json& found) {
        return compareStates(vitalNow(with(vitalDocument("Glass"), setting, meant)), vitalNow(with(vitalDocument("Glass"), setting, found)));
    };
    CHECK(compared("beats_per_minute", 2.5, 2.0).match == Match::Same);
    CHECK(compared("beats_per_minute_of_mine", 2.5, 2.0).match == Match::Partly);

    auto table = [](const char* version, const char* name, const std::string& sound) {
        Json part = Json::object().set("audio_file", sound).set("version", 1);
        Json group = Json::object().set("components", Json::array().push(part));
        return Json::array().push(Json::object().set("groups", Json::array().push(group)).set("name", name).set("version", version));
    };
    const std::string sound = base64Of({ -32768, -1, 0, 1, 255, 32767 }), rounded = base64Of({ -32767, 0, -1, 0, 256, 32766 });
    CHECK(compared("wavetables", table("1.0.3", "Saw", sound), table("1.5.5", "Saw", sound)).match == Match::Same);
    CHECK(compared("wavetables", table("1.0.3", "Saw", sound), table("1.5.5", "Init", sound)).different == 1);
    CHECK(compared("wavetables", table("1.5.5", "Saw", sound), table("1.5.5", "Saw", rounded)).match == Match::Same);
    CHECK(compared("wavetables", table("1.5.5", "Saw", sound), table("1.5.5", "Saw", base64Of({ -32768, -1, 0, 3, 255, 32767 }))).different == 1);
    CHECK(compared("wavetables", table("1.5.5", "Saw", sound), table("1.5.5", "Saw", base64Of({ -32768, -1, 0 }))).different == 1);

    // The noise is another one after every load, a sample is not.
    auto sample = [](const char* name, const std::string& sound) { return Json::object().set("name", name).set("samples", sound); };
    const std::string other = base64Of({ 5, 6, 7, 8, 9, 10 });
    CHECK(compared("sample", sample("White Noise", sound), sample("White Noise", other)).match == Match::Same);
    CHECK(compared("sample", sample("White Noise", sound), sample("White Noise", base64Of({ 5, 6, 7 }))).different == 1);
    CHECK(compared("sample", sample("White Noise", sound), sample("Kick", other)).different == 1);
    CHECK(compared("sample", sample("Kick", sound), sample("Kick", other)).different == 1);
    CHECK(compared("sample", sample("Kick", sound), sample("Kick", rounded)).match == Match::Same);
    // Vital moves it by 4 samples, no other number, and only the sample.
    const std::string moved = base64Of({ 0, 0, 0, 0, -32768, -1 });
    CHECK(compared("sample", sample("Kick", sound), sample("Kick", moved)).match == Match::Same);
    CHECK(compared("sample", sample("Kick", base64Of({ 1, 2, 3, 4, 5 })), sample("Kick", base64Of({ 0, 0, 0, 0, 1 }))).match == Match::Same);
    CHECK(compared("sample", sample("Kick", base64Of({ 1, 2, 3, 4, 5, 6, 7 })), sample("Kick", base64Of({ 0, 0, 0, 0, 1, 2, 3 }))).match == Match::Same);
    CHECK(compared("sample", sample("Kick", sound), sample("Kick", base64Of({ 0, 0, 9, 0, -32768, -1 }))).different == 1);
    CHECK(compared("sample", sample("Kick", sound), sample("Kick", base64Of({ 0, 0, 0, -32768, -1, 0 }))).different == 1);
    CHECK(compared("wavetables", table("1.5.5", "Saw", sound), table("1.5.5", "Saw", moved)).different == 1);
}

void serum()
{
    const State meant{ kSerumClass, "", serumChunk({}), {} };
    CHECK(compareStates(meant, { kSerumVst2Class, "", serumChunk({}), {} }).match == Match::Other);      // not the plug-in it was
    Comparison same = compareStates(meant, { kSerumClass, "", serumChunk({ .value = 0.500001f }), {} });
    CHECK(same.match == Match::Same && same.compared > 400);
    // A newer Serum writes an old preset back as a longer block.
    CHECK(compareStates({ kSerumClass, "", serumChunk({ .settings = 20704 }), {} }, meant).match == Match::Same);
    Comparison partly = compareStates(meant, { kSerumClass, "", serumChunk({ .value = 0.6f }), {} });
    CHECK(partly.match == Match::Partly && partly.different == 500 && partly.differences.size() == 20);
    // The author's last letter: next to each other as numbers, but not the same.
    CHECK(compareStates(meant, { kSerumClass, "", serumChunk({ .author = "Nobodz" }), {} }).different == 1);
    CHECK(compareStates(meant, { kSerumClass, "", serumChunk({ .sounds = 8192 }), {} }).different == 1);
    // Tables computed anew differ in the last digits.
    const State tables{ kSerumClass, "", serumChunk({ .table = 0.5f }), {} };
    CHECK(compareStates(tables, { kSerumClass, "", serumChunk({ .table = 0.5000002f }), {} }).match == Match::Same);
    Comparison others = compareStates(tables, { kSerumClass, "", serumChunk({ .table = 0.6f }), {} });
    CHECK(others.match == Match::Partly && others.different == 1 && others.text.find("tables are not") != std::string::npos);
    CHECK(partly.text.find("name and tables are there") != std::string::npos && partly.text.find("another version") != std::string::npos);
    CHECK(compareStates(meant, { kSerumClass, "", serumChunk({ .name = "Before" }), {} }).match == Match::Other);
    CHECK(compareStates(meant, { kSerumClass, "", {}, {} }).match == Match::Other);
}

void others()
{
    const State meant{ "0123456789ABCDEF0123456789ABCDEF", "A", bytes("abcdef"), bytes("x") };
    State back = meant;
    back.controller.clear();
    CHECK(compareStates(meant, back).match == Match::Same && compareStates(meant, back).nameTaken);
    back.component = bytes("abcxefg");
    Comparison c = compareStates(meant, back);
    CHECK(c.match == Match::CannotTell && c.compared == 7 && c.different == 2);
}

} // namespace

void compareTests()
{
    vital();
    vitalByItself();
    serum();
    others();
}

} // namespace cunductor::presets::test
