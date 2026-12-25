#include "serum2.h"

#include "bounded_json.h"
#include "text.h"

namespace cunductor::presets::serum2 {
namespace {

constexpr std::string_view kMagic("XferJson\0", 9);
constexpr size_t kMaxTags = 32;

} // namespace

bool isFile(Bytes start)
{
    return startsWith(start, kMagic);
}

std::optional<Header> parseHeader(Bytes start)
{
    if (!isFile(start) || start.size() < 17) return std::nullopt;
    uint64_t size = le64(start, 9);
    if (size > start.size() - 17) return std::nullopt;
    auto json = parseBounded(asText(start.subspan(17, (size_t)size)), nullptr);
    if (!json || !json->isObject()) return std::nullopt;
    Header out{ shown((*json)["presetName"].str()), shown((*json)["presetAuthor"].str()), {}, shown((*json)["productVersion"].str(), 40) };
    size_t count = 0;
    for (const Json& tag : (*json)["tags"].items()) {
        if (++count > kMaxTags) break;
        std::string text = shown(tag.str(), 40);
        if (!text.empty()) out.tags += (out.tags.empty() ? "" : ", ") + text;
    }
    return out;
}

} // namespace cunductor::presets::serum2
