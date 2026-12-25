// Preset files and plug-in states made for the tests: the layouts of the real ones, invented content.
#pragma once
#include <string>
#include <vector>

#include "cunductor/json.h"
#include "cunductor/preset.h"

namespace cunductor::presets::test {

using Block = std::vector<uint8_t>;

inline const std::string kVitalClass = "56535456697461766974616C00000000";
inline const std::string kSerumClass = "56535458667358736572756D00000000";
inline const std::string kSerumVst2Class = "56535458667358736572756D5F783634";

Block bytes(std::string_view text);
void append(Block& to, const Block& more);
std::string base64(size_t zeroBytes);       // of so many zero bytes

// A complete Vital document; `name` "" = without preset_name.
Json vitalDocument(const std::string& name, const std::string& version = "1.5.5", double cutoff = 60);
Json with(Json document, const std::string& setting, Json value);   // with one member of its settings replaced
Block vitalState(const std::string& json);
State vitalNow(const Json& document);       // what the core would read from a running Vital

Block packed(const Block& data);            // zlib
struct SerumMade {
    std::string name = "Invented Pluck", author = "Nobody";
    size_t settings = 172736, sounds = 16384;
    float value = 0.5f;
    float table = 0;                        // every number in the tables
};
Block serumSettings(const SerumMade& made);
Block serumChunk(const SerumMade& made);
Block fxp(const Block& chunk, const std::string& name = "Program", const std::string& pluginId = "XfsX");
Block bank(const Block& chunk, const std::string& pluginId);    // "VstW" + "CcnK" ... "FBCh"

struct Part { std::string id; Block data; };
Block vstPreset(const std::string& classId, const std::vector<Part>& parts);

Block serum2File(const std::string& header);

// The refusal and its sentence, Refusal::None when the file is accepted. No test expects Unreadable: it stands for a contradiction.
Why whyNot(const Block& file, std::wstring_view path = L"C:\\x\\Test.vital");

} // namespace cunductor::presets::test
