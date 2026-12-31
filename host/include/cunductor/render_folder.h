// Project renders persist. Only the listening cache and legacy temporary renders expire.
#pragma once
#include <string>

namespace cunductor::host {

std::string newRenderPath();        // a new WAV under Audio/Cunductor in the project, or "" on failure
std::string newRenderFolder();      // an unused name for a listening in the cache, not created yet
bool isRender(const std::string& file);
std::string projectCopy(const std::string& file, bool create); // find the same render in Audio, optionally copy it there
std::string keepListening(const std::string& file, const std::string& id);
void removeOldRenders();            // cached renders older than a week
void useRenderFolder(const std::string& folder);    // for tests: instead of the one of this computer

} // namespace cunductor::host
