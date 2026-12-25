#include "pointing_text.h"

namespace cunductor::helper {
namespace {

std::string nameOf(const std::string& by)
{
    if (by == "range") return "the range in the project window";
    if (by == "editor_range") return "the range in the Key Editor";
    if (by == "notes") return "the selected notes";
    if (by == "selection") return "the selected parts and audio";
    if (by == "cycle") return "the locators, the cycle is on";
    return by;
}

} // namespace

std::string pointingText(const Json& pointing)
{
    const Json here = pointing["here"];
    if (!here.isObject()) return {};
    std::string s = "\"Here\" is from " + here["from"].dump() + " up to " + here["to"].dump() + ": " + nameOf(here["by"].str()) + ".";
    std::string others;
    for (const Json& by : here["disagrees"].items()) others += (others.empty() ? "" : "; ") + nameOf(by.str());
    if (!others.empty()) s += " Other bars: " + others + ". Say which one you took.";
    return s;
}

} // namespace cunductor::helper
