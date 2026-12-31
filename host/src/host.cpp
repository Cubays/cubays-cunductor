#include "cunductor/host.h"

#include <windows.h>
#include <cubays/service_mixer_history.h>
#include <cubays/service_tab_light.h>
#include "cunductor/tab_light.h"

#include <exception>

#include "arrange_api.h"
#include "cunductor/audio_event.h"
#include "cunductor/automation.h"
#include "cunductor/chain.h"
#include "cunductor/command.h"
#include "cunductor/expression.h"
#include "cunductor/marks.h"
#include "cunductor/meters.h"
#include "cunductor/mixdown.h"
#include "cunductor/mixer.h"
#include "cunductor/pattern.h"
#include "cunductor/sampler.h"
#include "cunductor/song_service.h"
#include "cunductor/tempo.h"
#include "cunductor/what_changed.h"
#include "global_api.h"
#include "internal.h"
#include "part_numbers.h"
#include "plugins_api.h"
#include "tracks.h"

namespace cunductor::host {

const CuHost* H = nullptr;
SessionIds g_trackIds('t');
SessionIds g_pluginIds('p');

namespace {

const char* missingHostFunction(const CuHost* h)
{
#define NEED(fn) \
    if (!CU_HOST_HAS_FN(h, fn)) return #fn
    NEED(postToUi);
    NEED(activeTrack);
    NEED(trackName);
    NEED(trackList);
    NEED(trackInfo);
    NEED(trackWatch);
    NEED(insertCount);
    NEED(insertAt);
    NEED(insertName);
    NEED(insertActive);
    NEED(insertBypassed);
    NEED(setInsertActive);
    NEED(setInsertBypassed);
    NEED(projectDir);
    NEED(subscribe);
    NEED(settingGetBool);
    NEED(settingSubscribe);
#undef NEED
    return nullptr;
}

uint32_t g_session = 0;
void (*g_projectChanged)() = nullptr;
void (*g_showPanel)() = nullptr;

void newSession()
{
    ++g_session;
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    g_trackIds.newSession((uint32_t)now.QuadPart);
    g_pluginIds.newSession((uint32_t)now.QuadPart);
    g_partIds.newSession((uint32_t)now.QuadPart);
    newEventIds((uint32_t)now.QuadPart);
    forgetPartNumbers();
}

void onEvent(void*, CuEvent ev)
{
    if (ev != CU_EVENT_PROJECT_CHANGED) return;
    newSession();
    if (g_projectChanged) g_projectChanged();
}

} // namespace

std::string start(const CuHost* h)
{
    if (const char* fn = missingHostFunction(h)) return std::string("this Cubays core has no ") + fn;
    if (std::string why = plugins::start(h); !why.empty()) return why;
    if (!startTimer()) return "Windows gave no timer";
    H = h;
    startMeters(h);
    startProject(h);
    // Without these the mod still reads and sets plug-ins; what needs them says why it cannot.
    startArrange(h);
    startAudio(h);
    startExpression(h);
    startPatterns(h);
    startTime(h);
    startMixer(h);
    cuGetMixerHistoryApi(h);        // while it runs, the core keeps values of removed tracks from ending the MixConsole History
    startChain(h);
    startModulation(h);
    startQuickControls(h);
    startColors(h);
    startSong(h);
    startMixdown(h);
    startSampler(h);
    startGlobal(h);
    startAutomation(h);
    startHistory(h);
    startCommands(h);
    startRows();
    startPointing(h);
    for (const std::string& missing : { arrangeMissing(), arrangeMissing().empty() ? audioMissing() : std::string(), arrangeMissing().empty() ? expressionMissing() : std::string(), arrangeMissing().empty() ? patternsMissing() : std::string(), mixerMissing(), chainMissing(), metersMissing(), songMissing(), mixdownMissing(), arrangeMissing().empty() ? samplerMissing() : std::string(), globalMissing(), automationMissing(), changesMissing(), commandsMissing() })
        if (!missing.empty()) log(missing);
    newSession();
    startSharing();
    H->subscribe(H, onEvent, nullptr);      // the core drops both at unload
    H->settingSubscribe(H, [](void*, const char* key) { settingChanged(key); }, nullptr);
    if (CU_HOST_HAS_FN(H, commandSetHandler)) H->commandSetHandler(H, "show", [](void*, const char*) { if (g_showPanel) g_showPanel(); }, nullptr);
    return {};
}

uint32_t session() { return g_session; }
const CuHost* table() { return H; }

void setTabLight(const char* id, int light)
{
    if (const auto* api = cuGetTabLightApi(H)) api->set(H, id, light);
}

void onProjectChanged(void (*fn)()) { g_projectChanged = fn; }
void onShowPanel(void (*fn)()) { g_showPanel = fn; }

void stop()
{
    stopTimer();
    stopWatch();
    stopSongJobs();
    stopMixdown();
    g_projectChanged = nullptr;
    g_showPanel = nullptr;
    onModeChanged(nullptr);
    onMarksWanted(nullptr);
    g_trackIds.newSession(0);
    g_pluginIds.newSession(0);
    g_partIds.newSession(0);
    stopAudio();
    stopExpression();
    stopPatterns();
    stopSampler();
    stopMeters();
    A = nullptr;
    G = nullptr;
}

void readTogether(const std::function<void()>& read)
{
    if (!A || !CU_SVC_HAS_FN(CuArrangeApi, A, readTogether)) return read();
    struct Call {
        const std::function<void()>& read;
        std::exception_ptr thrown;          // it does not go through the core
    } call{ read, nullptr };
    A->readTogether([](void* c) {
        try {
            ((Call*)c)->read();
        } catch (...) {
            ((Call*)c)->thrown = std::current_exception();
        }
    }, &call);
    if (call.thrown) std::rethrow_exception(call.thrown);
}

void postToUi(void (*fn)(void*), void* ctx)
{
    H->postToUi(H, fn, ctx);
}

void log(const std::string& line)
{
    H->log(H, CU_LOG_INFO, "%s", line.c_str());
}

} // namespace cunductor::host
