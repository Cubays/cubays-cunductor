// What the mod keeps in its settings file: its switches, the mode and one text for after a reload.
#include <windows.h>

#include <atomic>
#include <vector>

#include "cunductor/host.h"
#include "cunductor/marks.h"
#include "internal.h"

namespace cunductor::host {
namespace {

constexpr char kShare[] = "shareWithAi";
constexpr char kMode[] = "mode";
constexpr char kMarks[] = "marks";
constexpr char kWatch[] = "watchMyChanges";
constexpr char kReadOnly[] = "read_only", kGoAhead[] = "go_ahead";
constexpr char kKept[] = "interruptedTask";
// Cubays reads a broken settings file as "nothing stored", which would mean the default. A value of ours that does not come
// back tells the two apart: Cubays never writes over a file it cannot read.
constexpr char kReadable[] = "readable";

std::atomic<bool> g_off{ true };
void (*g_modeChanged)() = nullptr;
void (*g_marksWanted)() = nullptr;
void (*g_watchChanged)() = nullptr;

std::string stored(const char* key, size_t most = 64)
{
    std::vector<char> buf(most);
    return H->settingGet(H, key, buf.data(), (int)buf.size()) > 0 ? std::string(buf.data()) : std::string();
}

bool readable() { return stored(kReadable) == "1"; }

bool makeReadable()
{
    if (!readable()) H->settingSet(H, kReadable, "1");
    return readable();
}

} // namespace

void startSharing()
{
    const bool ok = makeReadable();
    g_off = !ok || !H->settingGetBool(H, kShare, 0);
    if (!ok) H->log(H, CU_LOG_WARN, "the settings file cannot be read or written: sharing with AI clients counts as off");
}

void onModeChanged(void (*fn)()) { g_modeChanged = fn; }
void onMarksWanted(void (*fn)()) { g_marksWanted = fn; }
bool marksWanted() { return H->settingGetBool(H, kMarks, 1) != 0; }
void onWatchChanged(void (*fn)()) { g_watchChanged = fn; }

void settingChanged(const char* key)
{
    if (strcmp(key, kMode) == 0 && g_modeChanged) g_modeChanged();
    if (strcmp(key, kMarks) == 0 && g_marksWanted) g_marksWanted();
    if (strcmp(key, kWatch) == 0 && g_watchChanged) g_watchChanged();
    if (strcmp(key, kShare) != 0) return;
    const bool on = makeReadable() && H->settingGetBool(H, kShare, 0) != 0;
    if (on == !g_off) return;
    g_off = !on;
    log(on ? "sharing with AI clients was switched on" : "sharing with AI clients was switched off");
}

bool sharing()
{
    if (g_off) return false;
    const bool ok = readable();
    if (ok && H->settingGetBool(H, kShare, 0) != 0) return true;
    g_off = true;
    log(ok ? "sharing with AI clients is off now" : "the settings file cannot be read any more: sharing with AI clients counts as off");
    return false;
}

bool sharingKnownOff() { return g_off; }

bool goesAhead() { return readable() && stored(kMode) == kGoAhead; }

void setGoesAhead(bool on) { H->settingSet(H, kMode, on ? kGoAhead : kReadOnly); }

bool watchesHim() { return H->settingGetBool(H, kWatch, 1) != 0; }

// With the process it belongs to: once Cubase was closed it says nothing about the project any more.
void keep(const std::string& text)
{
    H->settingSet(H, kKept, text.empty() ? "" : (std::to_string(GetCurrentProcessId()) + ' ' + text).c_str());
}

std::string takeKept()
{
    const std::string text = stored(kKept, 256 * 1024), mine = std::to_string(GetCurrentProcessId()) + ' ';
    if (!text.empty()) keep("");
    return text.starts_with(mine) ? text.substr(mine.size()) : std::string();
}

} // namespace cunductor::host
