#include "step_kind.h"

#include "../arguments.h"
#include "../steps/list.h"

namespace cunductor::helper {
namespace {

ToolResult withKind(ToolResult refused, const Json& step)
{
    if (Json kind = steps::kindSchema(step["kind"].str()); !kind.isNull()) refused.data.set("step_kind", std::move(kind));
    return refused;
}

// What the client wrote is wrong, not what it is to be done to.
bool isForm(const std::string& reason) { return reason == "bad_step" || reason == "bad_value" || reason == "bad_point" || reason == "bad_note" || reason == "bad_chord"; }

} // namespace

ToolResult wrongForm(const Json& arguments, std::string why)
{
    ToolResult refused = ToolResult::error("bad_argument", std::move(why));
    const Json all = steps::stepSchema();
    for (const Json& step : arguments["steps"].items())
        if (step.isObject() && !argumentError(all, step).empty()) return withKind(std::move(refused), step);
    return refused;
}

ToolResult withItsKind(ToolResult answer, const Json& arguments, const Json& result)
{
    const std::vector<Json>& given = arguments["steps"].items();
    const int64_t number = result["step"].intOr(0);
    const bool known = number >= 1 && number <= (int64_t)given.size();
    return answer.isError && known && isForm(result["reason"].str()) ? withKind(std::move(answer), given[(size_t)number - 1]) : answer;
}

} // namespace cunductor::helper
