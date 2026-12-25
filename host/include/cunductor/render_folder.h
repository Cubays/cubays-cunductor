// The folder our renders go to when the client names no file. It is inside the folder of the core's song service, and only our
// files are in it.
#pragma once
#include <string>

namespace cunductor::host {

std::string newRenderPath();        // a new name in it, the folder is made. "" = it cannot be made
std::string newRenderFolder();      // ... for several files: a new folder in it, which is not made yet
void removeOldRenders();            // those older than a week
void useRenderFolder(const std::string& folder);    // for tests: instead of the one of this computer

} // namespace cunductor::host
