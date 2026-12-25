// Finding names and reading values. Cubase-free.
#pragma once
#include <string>
#include <string_view>

namespace cunductor::host {

// Every word of `words` occurs in `text`, upper and lower case the same. No words: true.
bool hasWords(const std::string& text, const std::string& words);

// The value as it is shown: some plug-ins write the unit into the text, some leave it to the host.
std::string withUnit(std::string text, std::string_view unit);

} // namespace cunductor::host
