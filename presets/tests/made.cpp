#include "cunductor/made_presets.h"

#include <miniz.h>

#include <cstring>

#include "bytes.h"

namespace cunductor::presets::test {
namespace {

void be32(Block& to, size_t v)
{
    for (int shift = 24; shift >= 0; shift -= 8) to.push_back((uint8_t)(v >> shift));
}
void le(Block& to, uint64_t v, int count)
{
    for (int i = 0; i < count; ++i) to.push_back((uint8_t)(v >> i * 8));
}
Json line()
{
    Json points = Json::array(), powers = Json::array();
    for (double v : { 0.0, 1.0, 0.5, 0.0, 1.0, 1.0 }) points.push(v);
    for (int i = 0; i < 3; ++i) powers.push(0.0);
    return Json::object().set("name", "Triangle").set("num_points", 3).set("points", points).set("powers", powers).set("smooth", false);
}
Json wavetable()
{
    Json frame = Json::object().set("position", 0).set("wave_data", base64(8192));
    Json part = Json::object().set("interpolation", 1).set("interpolation_style", 1).set("keyframes", Json::array().push(frame)).set("type", "Wave Source");
    Json group = Json::object().set("components", Json::array().push(part));
    return Json::object().set("author", "").set("full_normalize", true).set("groups", Json::array().push(group)).set("name", "Init")
        .set("remove_all_dc", true).set("version", "1.5.5");
}

} // namespace

Block bytes(std::string_view text) { return { text.begin(), text.end() }; }
void append(Block& to, const Block& more) { to.insert(to.end(), more.begin(), more.end()); }

std::string base64(size_t zeroBytes)
{
    std::string out((zeroBytes + 2) / 3 * 4, 'A');
    if (size_t over = zeroBytes % 3) out.replace(out.size() - (3 - over), 3 - over, 3 - over, '=');
    return out;
}

Json vitalDocument(const std::string& name, const std::string& version, double cutoff)
{
    Json lfos = Json::array(), modulations = Json::array(), tables = Json::array();
    for (int i = 0; i < 8; ++i) lfos.push(line());
    for (int i = 0; i < 64; ++i) modulations.push(Json::object().set("destination", i ? "" : "filter_1_cutoff").set("source", i ? "" : "lfo_1"));
    for (int i = 0; i < 3; ++i) tables.push(wavetable());
    Json sample = Json::object().set("length", 100).set("name", "White Noise").set("sample_rate", 44100).set("samples", base64(200));
    Json settings = Json::object().set("filter_1_cutoff", cutoff).set("filter_1_on", 1.0).set("lfos", lfos).set("modulations", modulations)
                        .set("sample", sample).set("volume", 5473.0404).set("wavetables", tables);
    Json out = Json::object().set("author", "Nobody").set("comments", "").set("macro1", "MACRO 1");
    if (!name.empty()) out.set("preset_name", name);
    return out.set("preset_style", "Lead").set("settings", settings).set("synth_version", version);
}

Json with(Json document, const std::string& setting, Json value)
{
    Json settings = document["settings"];
    settings.set(setting, std::move(value));
    return document.set("settings", std::move(settings));
}

Block bank(const Block& chunk, const std::string& pluginId)
{
    Block out = bytes("VstW");
    be32(out, 8), be32(out, 1), be32(out, 0);
    append(out, bytes("CcnK"));
    be32(out, 152 + chunk.size());
    append(out, bytes("FBCh"));
    be32(out, 2);
    append(out, bytes(pluginId));
    be32(out, 0x10505), be32(out, 0);
    out.resize(out.size() + 128);
    be32(out, chunk.size());
    append(out, chunk);
    return out;
}

Block vitalState(const std::string& json)
{
    Block chunk = bytes(json);
    chunk.resize(chunk.size() + 17);
    append(chunk, bytes("JUCEPrivateData"));
    return bank(chunk, "Vita");
}

State vitalNow(const Json& document) { return { kVitalClass, "Before", vitalState(document.dump()), {} }; }

Block packed(const Block& data)
{
    mz_ulong size = mz_compressBound((mz_ulong)data.size());
    Block out(size);
    mz_compress(out.data(), &size, data.data(), (mz_ulong)data.size());
    out.resize(size);
    return out;
}

Block serumSettings(const SerumMade& made)
{
    Block out(made.settings);
    for (size_t at = 0; at + 4 <= 2000; at += 4) std::memcpy(out.data() + at, &made.value, 4);
    auto put = [&](size_t at, const std::string& text) { std::memcpy(out.data() + at, text.data(), text.size()); };
    if (out.size() > 19000) put(18802, made.name), put(18848, made.author);
    return out;
}

Block serumChunk(const SerumMade& made)
{
    Block out = packed(serumSettings(made));
    size_t first = out.size();
    Block sounds(made.sounds, 7);
    for (size_t at = 0; made.table && at + 4 <= sounds.size(); at += 4) std::memcpy(sounds.data() + at, &made.table, 4);
    append(out, packed(sounds));
    le(out, first, 4);
    return out;
}

Block fxp(const Block& chunk, const std::string& name, const std::string& pluginId)
{
    Block out = bytes("CcnK");
    be32(out, 52 + chunk.size());
    append(out, bytes("FPCh"));
    be32(out, 1);
    append(out, bytes(pluginId));
    be32(out, 1), be32(out, 1);
    Block field = bytes(name);
    field.resize(28);
    append(out, field);
    be32(out, chunk.size());
    append(out, chunk);
    return out;
}

Block vstPreset(const std::string& classId, const std::vector<Part>& parts)
{
    Block out = bytes("VST3"), list = bytes("List");
    le(out, 1, 4);
    append(out, bytes(classId));
    size_t at = 48;
    le(list, parts.size(), 4);
    for (const Part& part : parts) {
        append(list, bytes(part.id));
        le(list, at, 8), le(list, part.data.size(), 8);
        at += part.data.size();
    }
    le(out, at, 8);
    for (const Part& part : parts) append(out, part.data);
    append(out, list);
    return out;
}

Block serum2File(const std::string& header)
{
    Block out = bytes(std::string_view("XferJson\0", 9));
    le(out, header.size(), 8);
    append(out, bytes(header));
    out.resize(out.size() + 64);
    return out;
}

Why whyNot(const Block& file, std::wstring_view path)
{
    Why why;
    auto preset = parsePreset(file, path, &why);
    if (preset && why.refusal != Refusal::None) return { Refusal::Unreadable, "accepted and refused at once" };
    if (!preset && (why.refusal == Refusal::None || !why.text.starts_with("this file cannot be used, because "))) return { Refusal::Unreadable, "refused without a reason" };
    return why;
}

} // namespace cunductor::presets::test
