// How the program was started: by an MCP client, or by somebody who opens it to see what it is.
#pragma once
#include <windows.h>

#include <string>

namespace cunductor::helper {

// A client talks through pipes. A console, or nothing at all, is somebody's hand.
bool openedByHand(HANDLE in, HANDLE out);
// What it is, in the language of Windows; opens a window if there is none, and waits for a key if the window would go with the program.
void tellByHand();
std::wstring byHandText(LANGID language, bool waits);

// For a client: a console nobody else is in goes, and its window with it. On Windows 11 24H2 and later the manifest keeps it from coming
// up at all. The window of a cmd that a client starts this program with is the client's to hide.
void leaveOwnWindow();

} // namespace cunductor::helper
