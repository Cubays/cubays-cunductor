// A step that is wrong in its form brings the whole text of its kind along: the model may have gone by the one line only.
#pragma once
#include <string>

#include "../tool.h"

namespace cunductor::helper {

ToolResult wrongForm(const Json& arguments, std::string why);       // the arguments of cunductor_task do not fit its schema
// result: Cubase's, where the form was found wrong only there.
ToolResult withItsKind(ToolResult answer, const Json& arguments, const Json& result);

} // namespace cunductor::helper
