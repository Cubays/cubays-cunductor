// What the files of the made-up Cubase share.
#pragma once
#include <cubays/cubays.h>
#include <cubays/service_arrange.h>
#include <cubays/service_audio.h>
#include <cubays/service_automation.h>
#include <cubays/service_chain.h>
#include <cubays/service_color.h>
#include <cubays/service_commands.h>
#include <cubays/service_expression.h>
#include <cubays/service_global.h>
#include <cubays/service_history.h>
#include <cubays/service_marks.h>
#include <cubays/service_meters.h>
#include <cubays/service_mixdown.h>
#include <cubays/service_mixer.h>
#include <cubays/service_mixer_history.h>
#include <cubays/service_modulation.h>
#include <cubays/service_pattern.h>
#include <cubays/service_plugins.h>
#include <cubays/service_quick_controls.h>
#include <cubays/service_sampler.h>
#include <cubays/service_song.h>
#include <cubays/service_time.h>
#include <cubays/service_view.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <functional>
#include <string>
#include <utility>

#include "cunductor/fake_cubase.h"

namespace cunductor::host {

extern FakeCubase* F;

inline uint64_t of(CuTrack t) { return (uint64_t)(uintptr_t)t; }
inline CuTrack handle(uint64_t t) { return (CuTrack)(uintptr_t)t; }

template <class List>
auto* find(List& list, uint64_t track)
{
    auto it = std::find_if(list.begin(), list.end(), [&](const auto& t) { return t.handle == track; });
    return it == list.end() ? nullptr : &*it;
}

inline int copy(const std::string& s, char* buf, int cap)
{
    if (!buf || cap <= 0) return (int)s.size();
    snprintf(buf, (size_t)cap, "%s", s.c_str());
    return (int)std::strlen(buf);
}

// Every editing call goes through here: the first refusal takes all back.
template <class Do>
int editing(Do what)
{
    if (!F->open) return CU_ARR_NO_EDIT;
    if (F->refused) return CU_ARR_ROLLED_BACK;
    const int status = F->refuse ? std::exchange(F->refuse, 0) : what();
    if (status != CU_ARR_OK) {
        F->refused = status;
        if (!F->stuck) F->tracks = F->before, F->become(F->wholeBefore);
    }
    return status;
}
double projectLength();                     // in quarter notes

void took(int ms);                          // Cubase is busy for so long
void fakeArrange(CuArrangeApi& arrange);
void fakePieces(CuArrangeApi& arrange);     // into what fakeArrange has filled
int inEdit(const std::function<int()>& what);           // every editing call goes through here: the first refusal takes all back
void fakeAudio(CuAudioApi& audio);
void fakeProcesses(CuAudioApi& audio);
void followTempo(const std::function<void()>& tempo);     // what this changes of the tempo moves the audio, and the parts on tracks with linear time base
void fakeExpression(CuExpressionApi& expression);
void fakePatterns(CuPatternApi& pattern);
std::string printed(const FakeCubase::Note& note);     // how it is played
std::string printed(uint64_t id, const FakeCubase::Audio& audio);
std::map<uint64_t, FakeCubase::Audio> copied(const std::map<uint64_t, FakeCubase::Audio>& all);        // with new ids
int insertNewTrack(FakeCubase::Track track, const CuArrTrackNew& where);      // a CuArrStatus; these two are in fake_places.cpp
int placeTrackAt(uint64_t track, const CuArrTrackPlace& where);
void rerouteMoved(const std::vector<FakeCubase::Track>& was, const std::vector<FakeCubase::Track>& now);     // and this one
void fakeColors(CuColorApi& color);
void fakeMixer(CuMixerApi& mixer);
void fakeAutomation(CuAutomationApi& automation);
void followCurves();                        // a UI turn of the automation
bool curveMoves(const FakeCubase::Track& track, const FakeCubase::Curve& c);
double curveAt(const FakeCubase::Curve& c, double at);      // of two points at one place the later one
void fakeChain(CuChainApi& chain);
void fakeMeters(CuMetersApi& meters);
void fakeInserts(CuHost& host);             // as CuHost reads them
void fakePlugins(CuPluginsApi& plugins);
void fakeSong(CuSongApi& song);
void fakeMixdown(CuMixdownApi& mixdown);
void writeWav(const std::filesystem::path& path, double level);      // a tenth of a second
void fakeView(CuViewApi& view);
void fakeHistory(CuHistoryApi& history);
void fakeMixerHistory(CuMixerHistoryApi& history);
void fakeCommands(CuCommandsApi& commands);
void fakePointing(CuViewApi& view);                         // into what fakeView has filled
void fakeGlobal(CuGlobalApi& global);
void fakeTime(CuTimeApi& time);
void fakeMarks(CuMarksApi& marks);
int takeState(FakeCubase::Device& d, const CuPluginStateView& state);     // a CuPluginStateStatus

// What fake_chain.cpp and fake_strip.cpp have of each other.
void fakeStrip(CuChainApi& chain);
void fakeSampler(CuSamplerApi& sampler);
void fakeModulation(CuModulationApi& modulation);
void fakeQuickControls(CuQuickControlsApi& quick);
uint32_t modulationFlags(uint64_t device);                          // CU_CHAIN_SLOT_MODULATED, CU_CHAIN_SLOT_MODULATES
bool isMoved(int kind, uint64_t device, uint32_t number = 0);       // it reads other than it is set
void fakeEdits(CuPluginsApi& plugins);
int slotStatus(uint64_t channel, int slot);                         // a CuChainStatus
FakeCubase::Device* inSlot(uint64_t channel, int slot);
int mayWrite(bool ownValues = false);                               // a CuChainStatus
void valueNoted();                                                  // a value was written that Cubase notes a moment later
bool hasStrip(uint64_t channel, int slot);
constexpr int kModulators = 8;                                      // slots for them in a channel
int modulatorsOf(CuChainPlugin* out, int cap);                      // those there are
FakeCubase::Device* stripAt(uint64_t channel, int slot);
const FakeCubase::Installed* moduleOf(const std::string& identity);
std::string sideChainName(const FakeCubase::Device& d);
const FakeCubase::Device* sideChainOf(int bus);
void emptySideChain(const FakeCubase::Device& d);

// Of a plug-in wherever it is, with one parameter or many.
FakeCubase::Device* deviceOf(uint64_t id);
double valueOf(const FakeCubase::Device& d, uint32_t param);
void setValue(FakeCubase::Device& d, uint32_t param, double norm);
std::string stateOf(const FakeCubase::Device& d);
void takeValues(FakeCubase::Device& d, const std::string& state);
int paramAt(const FakeCubase::Device& d, int index, CuPluginParamDesc* out);

} // namespace cunductor::host
