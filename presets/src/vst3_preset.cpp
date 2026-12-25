#include "vst3_preset.h"

#include <algorithm>
#include <utility>

#include "text.h"

namespace cunductor::presets {
namespace {

constexpr size_t kHeader = 48, kEntry = 20;
constexpr uint32_t kMaxChunks = 128;

bool isHex(char c)
{
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f');
}

std::string unescaped(std::string_view text)
{
    static constexpr std::pair<std::string_view, char> kNames[] = { { "&amp;", '&' }, { "&lt;", '<' }, { "&gt;", '>' }, { "&quot;", '"' }, { "&apos;", '\'' } };
    std::string out;
    while (!text.empty()) {
        auto name = std::find_if(std::begin(kNames), std::end(kNames), [&](const auto& n) { return text.starts_with(n.first); });
        out += name == std::end(kNames) ? text[0] : name->second;
        text.remove_prefix(name == std::end(kNames) ? 1 : name->first.size());
    }
    return out;
}

} // namespace

std::optional<Vst3Preset> findVst3Preset(Bytes file, std::string* error)
{
    auto fail = [&](const char* why) { if (error) *error = why; return std::nullopt; };
    if (file.size() < kHeader || !startsWith(file, "VST3")) return fail("it is too short");
    Vst3Preset out;
    out.classId = asText(file.subspan(8, 32));
    if (!std::all_of(out.classId.begin(), out.classId.end(), isHex)) return fail("its plug-in id is damaged");

    uint64_t list = le64(file, 40);
    if (list < kHeader || list > file.size() || file.size() - list < 8) return fail("it is cut off");
    if (!startsWith(file, "List", (size_t)list)) return fail("its list of parts is damaged");
    uint32_t count = le32(file, (size_t)list + 4);
    if (count > kMaxChunks) return fail("its list of parts is damaged");
    if ((file.size() - list - 8) / kEntry < count) return fail("it is cut off");

    for (uint32_t i = 0; i < count; ++i) {
        size_t at = (size_t)list + 8 + i * kEntry;
        uint64_t from = le64(file, at + 4), size = le64(file, at + 12);
        if (from > file.size() || size > file.size() - from) return fail("one of its parts reaches past its end");
        Bytes part = file.subspan((size_t)from, (size_t)size);
        if (startsWith(file, "Comp", at)) {
            if (out.component) return fail("it holds two states");
            out.component = part;
        } else if (startsWith(file, "Cont", at)) {
            if (out.controller) return fail("it holds two states");
            out.controller = part;
        } else if (startsWith(file, "Info", at)) {
            out.info = part;
        } else if (startsWith(file, "Prog", at)) {
            out.holdsProgram = true;
        }
    }
    return out;
}

std::string infoValue(Bytes info, std::string_view id)
{
    std::string_view xml = asText(info.first(std::min<size_t>(info.size(), 64 * 1024)));
    size_t at = xml.find("id=\"" + std::string(id) + "\"");
    if (at == xml.npos) return {};
    std::string_view tag = xml.substr(at, xml.find('>', at) - at);
    size_t from = tag.find(" value=\"");
    if (from == tag.npos) return {};
    from += 8;
    size_t to = tag.find('"', from);
    return to == tag.npos ? std::string() : shown(unescaped(tag.substr(from, to - from)));
}

const char* noStateIn(const Vst3Preset& preset)
{
    if (!preset.component && preset.holdsProgram) return "it holds a program for one of the plug-in's own lists, which only Cubase can load";
    return !preset.component || preset.component->empty() ? "it holds no state of the plug-in" : nullptr;
}

} // namespace cunductor::presets
