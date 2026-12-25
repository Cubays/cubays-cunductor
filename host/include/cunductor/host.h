// The only piece that calls Cubays: starting and stopping, the sharing switch, reads of the project. UI thread unless marked.
#pragma once
#include <cstdint>
#include <functional>
#include <string>

#include "cunductor/words.h"

struct CuHost;

namespace cunductor::host {

// "" = ready, else why this core cannot run the mod. Changes nothing when it fails.
std::string start(const CuHost* h);
void stop();

// The switch on the mod's Settings page, read each time. On until he switches it off; off while the settings cannot be read.
// Without it a client does not even read; whether it may write is the mode.
bool sharing();
// Any thread: off as far as is known without asking Cubays. While Cubase runs only the Settings page brings it back on, not
// an edit of the settings file.
bool sharingKnownOff();
// The mode, on the Settings page and in the panel, read each time. False = read only, until he allows a round: also when it was
// never set or the settings cannot be read.
bool goesAhead();
void setGoesAhead(bool on);
void onModeChanged(void (*fn)());                   // on the Settings page
// Whether what he changes himself is watched, announced to the clients and spared by a put back. On the Settings page, on until he
// switches it off.
bool watchesHim();
void onWatchChanged(void (*fn)());
// The key command that opens the panel.
void onShowPanel(void (*fn)());

// Speaks the language Cubase shows from now on, see cunductor/words.h.
void learnLanguage();

// Calls fn on the UI thread in about ms. One for the whole mod: a later call replaces the one before.
void callLater(int ms, void (*fn)());
void callIdle(int ms, void (*fn)());     // the same with a timer of its own, for what is read while nothing else is to be done
void callHearing(int ms, void (*fn)());      // likewise, while a client waits for a control he moves

// The active project: the same number for as long as it is open, also with another one active in between, and never given to
// another one. 0 = none is open, or Cubase is between two.
uint64_t project();
// False where Cubays gives no such number: then it is good only until another project becomes active.
bool comesBack(uint64_t project);
// Another number each time a project becomes active: what tracks, parts and notes were known by before is void. 0 as above.
uint64_t visit();
bool projectLoads();                                // it is being opened: its tracks are not there yet
std::string projectName();                          // as Cubase shows it, for reading only: two can have the same. "" = none
std::string projectFile();                          // its full path; "" = never saved, or nobody can tell now
void onProjectChanged(void (*fn)());                // after the ids have started over

// Calls `read` at once. What it reads of many tracks costs a fraction in there: the core looks for all of them in one list
// instead of making a new one at every call. See readTogether in the core's service_arrange.h.
void readTogether(const std::function<void()>& read);

// What is going on in Cubase that a write must not come into (a dialog, a menu, a drag), "" = nothing.
Words notNow();

// One text that survives a reload of the mod, not Cubase's end; "" = nothing.
void keep(const std::string& text);
std::string takeKept();

const CuHost* table();                              // for the pieces that draw a window themselves

void postToUi(void (*fn)(void*), void* ctx);        // any thread
void log(const std::string& line);                  // any thread

} // namespace cunductor::host
