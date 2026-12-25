// Direct Offline Processing of the made-up Cubase: it ends `jobTurns` turns after it began, with a row of its own.
#include <cubays/service_audio.h>

#include <map>
#include <set>

#include "fake_state.h"

namespace cunductor::host {
namespace {

using Audio = FakeCubase::Audio;

constexpr const char* kNames[] = { "", "Reverse", "Gain", "Normalize", "Silence", "Invert Phase", "Remove DC Offset", "Stereo Flip", "Fade In", "Fade Out", "Envelope", "Resample", "Time Stretch", "Pitch Shift" };
constexpr const char* kAlgorithms[] = { "elastique Pro - Time", "elastique Pro - Pitch", "MPEX - Mix" };

bool g_runs = false;
int g_ended = CU_ARR_NO_EDIT;
uint64_t g_row = 0;

Audio* soundOf(uint64_t id)
{
    Audio* const a = F->audio(id);
    return a && !a->part ? a : nullptr;
}
int uses(const Audio& a)
{
    int n = 0;
    for (const auto& t : F->tracks)
        for (const auto& [id, b] : t.audio) n += !b.part && b.file == a.file && b.version == a.version;
    return n;
}
void longer(Audio& a, double times) { a.end = F->placeAt(F->secondsAt(a.start) + (F->secondsAt(a.end) - F->secondsAt(a.start)) * times); }

template <class Do>
int start(const std::set<uint64_t>& events, const char* title, Do what)
{
    if (F->recording) return CU_ARR_RECORDING;
    if (F->job || F->open) return CU_ARR_BUSY;
    for (const uint64_t id : events)
        if (!soundOf(id)) return CU_ARR_GONE;
    ++F->processes;
    g_runs = true;
    F->jobLeft = F->jobTurns;
    F->job = [=, title = std::string(title)] {
        g_runs = false;
        if ((g_ended = std::exchange(F->jobFails, 0))) return;
        const std::vector<FakeCubase::Track> before = F->tracks;
        for (const uint64_t id : events) {
            Audio& a = *soundOf(id);
            if (uses(a) > 1) a.version = F->next++;
            what(id, a);
        }
        F->rows.push_back({ title, g_row = F->next++, before, F->tracks, {}, true, F->clock });
    };
    return CU_ARR_OK;
}

int processList(CuAudioEventId id, CuAudioProcess* out, int cap)
{
    const Audio* const a = soundOf(id);
    if (!a) return F->audio(id) ? CU_ARR_WRONG_KIND : CU_ARR_GONE;
    for (int i = 0; out && i < cap && i < (int)a->processes.size(); ++i) {
        const Audio::Process& p = a->processes[(size_t)i];
        out[i] = { sizeof(CuAudioProcess), p.kind, p.flags, p.mode, p.value };
        snprintf(out[i].algorithmUtf8, sizeof out[i].algorithmUtf8, "%s", p.algorithm.c_str());
        snprintf(out[i].nameUtf8, sizeof out[i].nameUtf8, "%s", p.name.c_str());
    }
    return (int)a->processes.size();
}
int processShape(CuAudioEventId id, int index, int* kind, CuAudioShapePoint* out, int cap)
{
    const Audio* const a = soundOf(id);
    if (!a || index >= (int)a->processes.size()) return CU_ARR_GONE;
    const Audio::Process& p = a->processes[(size_t)index];
    if (kind) *kind = p.mode;
    for (int i = 0; out && i < cap && i < (int)p.points.size(); ++i) out[i] = { p.points[(size_t)i].first, p.points[(size_t)i].second };
    return p.points.empty() ? CU_ARR_WRONG_KIND : (int)p.points.size();
}
int processAlgorithm(int index, char* name, int cap)
{
    if (name && index < (int)std::size(kAlgorithms)) copy(kAlgorithms[index], name, cap);
    return (int)std::size(kAlgorithms);
}

int processRun(const CuHost*, const CuAudioEventId* events, int count, const CuAudioProcess* processes, int processCount, const char* title)
{
    std::vector<Audio::Process> all;
    for (int i = 0; i < processCount; ++i) {
        const CuAudioProcess& p = processes[i];
        const bool stretches = p.kind == CU_AUDIO_PROCESS_STRETCH || p.kind == CU_AUDIO_PROCESS_PITCH;
        all.push_back({ p.kind, p.mode, p.value, p.algorithmUtf8[0] || !stretches ? p.algorithmUtf8 : kAlgorithms[p.kind == CU_AUDIO_PROCESS_PITCH], kNames[p.kind] });
        for (int k = 0; k < p.pointCount; ++k) all.back().points.emplace_back(p.points[k].x, p.points[k].y);
    }
    return start({ events, events + count }, title, [all](uint64_t, Audio& a) {
        for (const Audio::Process& p : all) {
            a.processes.push_back(p);
            if (p.kind == CU_AUDIO_PROCESS_STRETCH) longer(a, p.value);
        }
    });
}
int processDrop(const CuHost*, const CuAudioProcessAt* which, int count, const char* title)
{
    std::map<uint64_t, std::set<int>> of;
    std::set<uint64_t> events;
    for (int i = 0; i < count; ++i) of[which[i].event].insert(which[i].index), events.insert(which[i].event);
    return start(events, title, [of](uint64_t id, Audio& a) {
        const std::set<int>& gone = of.at(id);
        for (auto i = gone.rbegin(); i != gone.rend(); ++i) {
            if (a.processes[(size_t)*i].kind == CU_AUDIO_PROCESS_STRETCH) longer(a, 1 / a.processes[(size_t)*i].value);
            a.processes.erase(a.processes.begin() + *i);
        }
    });
}
int processState(const CuHost*, uint64_t* row)
{
    if (g_runs) return CU_AUDIO_WORKING;
    if (row) *row = g_ended ? 0 : g_row;
    return std::exchange(g_ended, CU_ARR_NO_EDIT);
}

} // namespace

void fakeProcesses(CuAudioApi& a)
{
    g_runs = false, g_ended = CU_ARR_NO_EDIT;
    a.processList = processList;
    a.processShape = processShape;
    a.processAlgorithm = processAlgorithm;
    a.processRun = processRun;
    a.processDrop = processDrop;
    a.processState = processState;
}

} // namespace cunductor::host
