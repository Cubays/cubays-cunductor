#pragma once
#include "../tool.h"

namespace cunductor::helper {

Json spectrumSchema();
ToolResult readSpectrum(const Json& args, const Caller& caller);
ToolResult spectrumPage(const Json& args, const Json& preview, HANDLE cancel);

} // namespace cunductor::helper
