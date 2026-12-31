#include "cunductor/fake_cubase.h"

#include <cubays/service_arrange.h>
#include <cubays/service_color.h>
#include <cubays/service_marks.h>
#include <cubays/service_mixer.h>
#include <cubays/service_plugins.h>
#include <cubays/service_project.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <utility>

#include "cunductor/host.h"
#include "cunductor/slice.h"
#include "fake_state.h"

namespace cunductor::host {

FakeCubase* F = nullptr;

namespace {

CuHost g_host{};
CuArrangeApi g_arrange{};
CuAudioApi g_audio{};
CuExpressionApi g_expression{};
CuPatternApi g_pattern{};
CuMixerApi g_mixer{};
CuColorApi g_color{};
CuPluginsApi g_plugins{};
CuProjectApi g_project{};
CuChainApi g_chain{};
CuMetersApi g_meters{};
CuSongApi g_song{};
CuMixdownApi g_mixdown{};
CuSamplerApi g_sampler{};
CuModulationApi g_modulation{};
CuQuickControlsApi g_quick{};
CuAutomationApi g_automation{};
CuViewApi g_view{};
CuGlobalApi g_global{};
CuTimeApi g_time{};
CuMarksApi g_marks{};
CuHistoryApi g_history{};
CuMixerHistoryApi g_mixerHistory{};
CuCommandsApi g_commands{};
CuEventFn g_event = nullptr;
std::string g_switchedOff;           // the setting that is off
CuSettingChangedFn g_settingChanged = nullptr;
std::string g_mode;                  // the setting "mode", as stored

// ---- projects

int activeNow()
{
    return F->projectAnswer ? F->projectAnswer : F->key ? CU_PROJECT_OK : CU_PROJECT_NO_PROJECT;
}
int projectName(char* out, uint32_t cap, uint32_t* required)
{
    if (const int s = activeNow()) return s;
    if (F->saving) return CU_PROJECT_BUSY;
    *required = (uint32_t)F->name.size() + 1;
    if (cap < *required) return CU_PROJECT_SHORT;
    std::memcpy(out, F->name.c_str(), *required);
    return CU_PROJECT_OK;
}
int projectFile(char* out, uint32_t cap, uint32_t* required)
{
    if (const int s = activeNow()) return s;
    if (F->saving) return CU_PROJECT_BUSY;
    if (!F->filed) return CU_PROJECT_UNSAVED;
    const std::string file = "D:\\Songs\\" + F->name + ".cpr";
    *required = (uint32_t)file.size() + 1;
    if (cap < *required) return CU_PROJECT_SHORT;
    std::memcpy(out, file.c_str(), *required);
    return CU_PROJECT_OK;
}

// Puts one that counts in front of a function of a table; `name` as in FakeCubase::asked.
template <auto Fn, class Table, class R, class... Args>
void counted(Table& table, const char* name, R (*Table::*)(Args...))
{
    static R (*real)(Args...) = nullptr;
    static const char* called = nullptr;
    real = table.*Fn;
    called = name;
    table.*Fn = [](Args... args) { return ++F->asked[called], F->askedApart += !F->together, real(args...); };
}

void countReads()
{
#define COUNT(table, fn) counted<&decltype(table)::fn>(table, #fn, &decltype(table)::fn)
    COUNT(g_host, trackList); COUNT(g_host, trackInfo); COUNT(g_host, trackName); COUNT(g_host, trackWatch);
    COUNT(g_host, insertCount); COUNT(g_host, insertAt); COUNT(g_host, insertName); COUNT(g_host, insertActive); COUNT(g_host, insertBypassed);
    COUNT(g_arrange, trackListAll); COUNT(g_arrange, partList); COUNT(g_arrange, partInfo); COUNT(g_arrange, noteList);
    COUNT(g_mixer, channelOfTrack); COUNT(g_mixer, trackOfChannel); COUNT(g_mixer, info); COUNT(g_mixer, get); COUNT(g_mixer, toText); COUNT(g_mixer, soloState);
    COUNT(g_chain, slotCount); COUNT(g_chain, slot); COUNT(g_chain, sendCount); COUNT(g_chain, send); COUNT(g_chain, output); COUNT(g_chain, midiOut); COUNT(g_chain, strip); COUNT(g_chain, bypass);
    COUNT(g_automation, laneList); COUNT(g_automation, laneInfo); COUNT(g_automation, pointList);
    COUNT(g_plugins, instrumentOfTrack); COUNT(g_plugins, deviceIdOfInsert); COUNT(g_plugins, deviceName); COUNT(g_plugins, trackOfDevice); COUNT(g_plugins, exists); COUNT(g_plugins, list); COUNT(g_plugins, paramInfo); COUNT(g_plugins, paramGet); COUNT(g_plugins, paramByName); COUNT(g_plugins, paramFromPlain);
    COUNT(g_view, selectedRange); COUNT(g_view, editorRange); COUNT(g_audio, selectedList); COUNT(g_audio, eventInfo); COUNT(g_audio, eventList); COUNT(g_global, markerList);
#undef COUNT
}

const void* service(const CuHost*, const char* name, uint32_t)
{
    F->servicesAsked.push_back(name);
    if (!std::strcmp(name, CU_SVC_PLUGINS_NAME)) return &g_plugins;
    if (F->noServices) return nullptr;
    if (!std::strcmp(name, CU_SVC_ARRANGE_NAME)) {
        g_arrange.structSize = F->oldArrange ? (uint32_t)offsetof(CuArrangeApi, partContent) : (uint32_t)sizeof g_arrange;
        return &g_arrange;
    }
    if (!std::strcmp(name, CU_SVC_AUDIO_NAME)) {
        g_audio.structSize = F->noKeep ? (uint32_t)offsetof(CuAudioApi, eventKeep) : (uint32_t)sizeof g_audio;
        return F->noAudio ? nullptr : &g_audio;
    }
    if (!std::strcmp(name, CU_SVC_EXPRESSION_NAME)) return F->noExpression ? nullptr : &g_expression;
    if (!std::strcmp(name, CU_SVC_PATTERN_NAME)) return F->noPatterns ? nullptr : &g_pattern;
    if (!std::strcmp(name, CU_SVC_MIXER_NAME)) return &g_mixer;
    if (!std::strcmp(name, CU_SVC_COLOR_NAME)) return &g_color;
    if (!std::strcmp(name, CU_SVC_CHAIN_NAME)) {
        g_chain.structSize = F->noMoves ? (uint32_t)offsetof(CuChainApi, moveSlot) : F->noStrip ? (uint32_t)offsetof(CuChainApi, strip) : (uint32_t)sizeof g_chain;
        return &g_chain;
    }
    if (!std::strcmp(name, CU_SVC_METERS_NAME)) return F->noMeters ? nullptr : &g_meters;
    if (!std::strcmp(name, CU_SVC_HISTORY_NAME)) return F->noHistory ? nullptr : &g_history;
    if (!std::strcmp(name, CU_SVC_MIXER_HISTORY_NAME)) return F->mixerHistoryRuns = !F->noHistory, F->noHistory ? nullptr : &g_mixerHistory;
    if (!std::strcmp(name, CU_SVC_COMMANDS_NAME)) return F->noCommands ? nullptr : &g_commands;
    if (!std::strcmp(name, CU_SVC_VIEW_NAME)) {
        g_view.structSize = F->oldView ? (uint32_t)offsetof(CuViewApi, selectTracksAsClicked) : (uint32_t)sizeof g_view;
        return &g_view;
    }
    if (!std::strcmp(name, CU_SVC_SONG_NAME)) return F->noSong ? nullptr : &g_song;
    if (!std::strcmp(name, CU_SVC_MIXDOWN_NAME)) return F->noMixdown ? nullptr : &g_mixdown;
    if (!std::strcmp(name, CU_SVC_AUTOMATION_NAME)) return &g_automation;
    if (!std::strcmp(name, CU_SVC_SAMPLER_NAME)) return F->noSampler ? nullptr : &g_sampler;
    if (!std::strcmp(name, CU_SVC_MODULATION_NAME)) return F->noModulation ? nullptr : &g_modulation;
    if (!std::strcmp(name, CU_SVC_QUICK_CONTROLS_NAME)) return F->noQuickControls ? nullptr : &g_quick;
    if (!std::strcmp(name, CU_SVC_GLOBAL_NAME)) return F->noGlobal ? nullptr : &g_global;
    if (!std::strcmp(name, CU_SVC_TIME_NAME)) return F->noTime ? nullptr : &g_time;
    if (!std::strcmp(name, CU_SVC_MARKS_NAME)) return F->noMarks ? nullptr : &g_marks;
    if (!std::strcmp(name, CU_SVC_PROJECT_NAME)) return F->noProjectService ? nullptr : &g_project;
    return nullptr;
}

void fillTables()
{
    fakeArrange(g_arrange);
    fakeAudio(g_audio);
    fakeExpression(g_expression);
    fakePatterns(g_pattern);
    fakeColors(g_color);
    fakeMixer(g_mixer);

    g_project = { CU_PROJECT_API_VERSION, sizeof g_project };
    g_project.activation = [](uint64_t* out) {
        const int s = activeNow();
        if (s == CU_PROJECT_OK) *out = F->visit;
        return s;
    };
    g_project.key = [](uint64_t* out) {
        const int s = activeNow();
        if (s == CU_PROJECT_OK) *out = F->key;
        return s;
    };
    g_project.name = projectName;
    g_project.activeFile = projectFile;

    fakePlugins(g_plugins);
    fakeChain(g_chain);
    fakeMeters(g_meters);
    fakeSong(g_song);
    fakeMixdown(g_mixdown);
    fakeSampler(g_sampler);
    fakeModulation(g_modulation);
    fakeQuickControls(g_quick);
    fakeAutomation(g_automation);
    fakeView(g_view);
    fakeHistory(g_history);
    fakeMixerHistory(g_mixerHistory);
    fakeCommands(g_commands);
    fakePointing(g_view);
    fakeGlobal(g_global);
    fakeTime(g_time);
    fakeMarks(g_marks);

    g_host = {};
    g_host.apiVersion = CUBAYS_API_VERSION;
    g_host.structSize = sizeof g_host;
    g_host.service = service;
    g_host.log = [](const CuHost*, CuLogLevel, const char* format, ...) {
        char buf[1024];
        va_list args;
        va_start(args, format);
        vsnprintf(buf, sizeof buf, format, args);
        va_end(args);
        F->log += std::string(buf) + '\n';
    };
    g_host.postToUi = [](const CuHost*, void (*fn)(void*), void* ctx) { fn(ctx); };
    g_host.trackList = [](CuTrack* out, int cap) {
        int n = 0;
        for (const bool upper : { false, true })        // the core walks the lower part first
            for (const FakeCubase::Track& t : F->listed) {
                if (!F->sees(t.handle) || F->isUpper(t.handle) != upper) continue;
                if (out && n < cap) out[n] = handle(t.handle);
                ++n;
            }
        return n;
    };
    g_host.trackInfo = [](CuTrack t, CuTrackInfo* out) {
        const auto* track = find(F->listed, of(t));
        if (!track || !F->sees(track->handle)) return 0;
        out->type = track->type;
        out->flags = (track->disabled ? 0 : CU_TRACK_ENABLED) | CU_TRACK_LISTED | (track->selected ? CU_TRACK_SELECTED : 0) | (track->type == CU_TRACK_MIDI || track->disabled ? 0 : CU_TRACK_HAS_INSERTS);
        return 1;
    };
    g_host.trackName = [](CuTrack t, char* buf, int cap) {
        const auto* track = find(F->listed, of(t));
        return copy(track && F->sees(track->handle) ? track->name : "", buf, cap);
    };
    g_host.trackWatch = [](CuTrack, int) { return 1; };
    g_host.activeTrack = []() -> CuTrack {
        const auto at = std::find_if(F->listed.begin(), F->listed.end(), [](const FakeCubase::Track& t) { return t.selected && t.channel; });
        return at == F->listed.end() ? nullptr : handle(at->handle);
    };
    fakeInserts(g_host);
    g_host.projectDir = [](char* buf, int cap) { return copy(F->key ? F->folder.c_str() : "", buf, cap); };
    g_host.subscribe = [](const CuHost*, CuEventFn fn, void*) {
        g_event = fn;
        return 1;
    };
    g_host.settingGetBool = [](const CuHost*, const char* key, int) -> int { return key != g_switchedOff; };
    g_host.settingSetBool = [](const CuHost*, const char* key, int on) -> int { return g_switchedOff = on ? "" : key, 1; };
    g_host.settingGet = [](const CuHost*, const char* key, char* buf, int cap) { return copy(key == std::string("mode") ? g_mode.c_str() : "1", buf, cap); };
    g_host.settingSet = [](const CuHost*, const char* key, const char* value) { if (key == std::string("mode")) g_mode = value; };
    g_host.settingSubscribe = [](const CuHost*, CuSettingChangedFn fn, void*) { return g_settingChanged = fn, 1; };
    countReads();
}

} // namespace

const int FakeCubase::kAudio = CU_TRACK_AUDIO, FakeCubase::kMidi = CU_TRACK_MIDI, FakeCubase::kInstrument = CU_TRACK_INSTRUMENT, FakeCubase::kSampler = CU_TRACK_SAMPLER, FakeCubase::kGroup = CU_TRACK_GROUP, FakeCubase::kFx = CU_TRACK_FX, FakeCubase::kVca = CU_TRACK_VCA, FakeCubase::kFolder = CU_TRACK_FOLDER,
          FakeCubase::kLocked = CU_ARR_LOCKED, FakeCubase::kBusy = CU_PROJECT_BUSY, FakeCubase::kUnavailable = CU_PROJECT_UNAVAILABLE;

FakeCubase::FakeCubase()
{
    F = this;
    Slice::now = [] { return Slice::Clock::time_point(F->spent); };
    g_mode.clear();
    fillTables();
    log = start(&g_host);
}

FakeCubase::~FakeCubase()
{
    stop();
    g_event = nullptr;
    Slice::now = Slice::Clock::now;
    F = nullptr;
}

bool FakeCubase::sees(uint64_t t) const
{
    for (const Track* at = find(listed, t); at; at = find(listed, at->folder)) {
        if (at->hidden || (at->handle != t && at->closed)) return false;
        if (!at->folder) return true;
    }
    return false;
}

bool FakeCubase::isUpper(uint64_t t) const
{
    const Track* at = find(listed, t);
    while (at && at->folder) at = find(listed, at->folder);
    return at && at->upper;
}

FakeCubase::Track* FakeCubase::track(uint64_t handle_) { return find(tracks, handle_); }

uint64_t FakeCubase::channelOf(uint64_t handle_)
{
    const Track* t = track(handle_);
    return t ? t->channel : handle_;
}

FakeCubase::Track* FakeCubase::track(const std::string& called)
{
    for (Track& t : tracks)
        if (t.name == called) return &t;
    return nullptr;
}

void FakeCubase::setMarksWanted(bool on)
{
    g_switchedOff = on ? "" : "marks";
    g_settingChanged(nullptr, "marks");
}

FakeCubase::Part* FakeCubase::part(uint64_t id)
{
    for (Track& t : tracks)
        if (auto p = t.parts.find(id); p != t.parts.end()) return &p->second;
    return nullptr;
}

FakeCubase::Curve* FakeCubase::curve(uint64_t t, int kind)
{
    if (Track* of = track(t))
        for (Curve& c : of->curves)
            if (c.kind == kind) return &c;
    return nullptr;
}

uint64_t FakeCubase::addTrack(int type, const std::string& called)
{
    tracks.push_back({ next, type, called });
    tracks.back().channel = type == CU_TRACK_FOLDER ? 0 : next;
    tracks.back().madeIn = visit;
    if (type == CU_TRACK_SAMPLER) tracks.back().sampler.emplace();
    channels[next].midi = type == CU_TRACK_MIDI;
    channels[next].vca = type == CU_TRACK_VCA;
    turn();
    return next++;
}

uint64_t FakeCubase::addInstrument(uint64_t t, const std::string& called, double value)
{
    devices.push_back({ next, called, track(t)->channel, "Cutoff", value });
    devices.back().identity = "ID " + called;
    return next++;
}

uint64_t FakeCubase::addPart(uint64_t t, double start, double end, const std::string& called)
{
    track(t)->parts[nextObject] = { start, end, called };
    return nextObject++;
}

uint64_t FakeCubase::addNote(uint64_t p, const Note& n)
{
    part(p)->notes[nextObject] = n;
    return nextObject++;
}

void FakeCubase::turn()
{
    const bool same = std::equal(listed.begin(), listed.end(), tracks.begin(), tracks.end(), [](const Track& a, const Track& b) { return a.handle == b.handle && a.name == b.name; });
    if (same || ++listBehind > listLate) listed = tracks, listBehind = 0;
    for (const auto& [t, v] : std::exchange(late, {})) channels[t].volume = v;
    followCurves();
    if (noting) --noting;
    if (job && --jobLeft <= 0) std::exchange(job, {})();
    commandTurn();
}

FakeCubase::Project FakeCubase::putAway()
{
    Project p{ std::exchange(key, 0), name, std::move(tracks), std::move(channels), std::move(links), std::move(rows), std::move(undone), std::move(devices), std::move(mixRows), std::move(mixUndone), whole(), std::move(strips) };
    become({});
    // Whatever tracks, parts and notes were known by ends here, and an edit that was open too.
    std::map<uint64_t, uint64_t> now, nowObject;
    const auto renumber = [](std::map<uint64_t, uint64_t>& all, uint64_t& counter, uint64_t id) {
        const auto [at, isNew] = all.try_emplace(id, counter);
        if (isNew) ++counter;
        return at->second;
    };
    const auto other = [&](uint64_t id) { return renumber(now, next, id); };
    const auto object = [&](uint64_t id) { return renumber(nowObject, nextObject, id); };
    const auto rename = [&](std::vector<Track>& all) {
        for (Track& t : all) {
            t.handle = other(t.handle);
            if (t.folder) t.folder = other(t.folder);
            std::map<uint64_t, Part> parts;
            for (auto& [id, part] : t.parts) {
                std::map<uint64_t, Note> notes;
                for (const auto& [n, note] : part.notes) notes[object(n)] = note;
                part.notes = std::move(notes);
                parts[object(id)] = std::move(part);
            }
            t.parts = std::move(parts);
            const auto renamed = [&](std::map<uint64_t, Audio>& audio) {
                std::map<uint64_t, Audio> now_;
                for (auto& [id, a] : audio) {
                    if (a.before) a.before = object(a.before);
                    if (a.after) a.after = object(a.after);
                    now_[object(id)] = std::move(a);
                }
                audio = std::move(now_);
            };
            renamed(t.audio);
            for (Version& v : t.versions) renamed(v.audio);
        }
    };
    rename(p.tracks);
    for (std::vector<Row>* list : { &p.rows, &p.undone })
        for (Row& r : *list) {
            r.id = 0;
            if (r.play) continue;
            rename(r.before);
            rename(r.after);
        }
    tracks.clear();
    channels.clear();
    links.clear();
    rows.clear();
    undone.clear();
    devices.clear();
    strips.clear();
    mixRows.clear();
    mixUndone.clear();
    mixApart = true;
    listed.clear();
    late.clear();
    backSoon.clear();
    kept.clear();
    keptAudio.clear();
    open = false;
    return p;
}

void FakeCubase::bring(Project p)
{
    key = p.key;
    ++visit;
    name = p.name;
    tracks = std::move(p.tracks);
    channels = std::move(p.channels);
    links = std::move(p.links);
    rows = std::move(p.rows);
    undone = std::move(p.undone);
    devices = std::move(p.devices);
    strips = std::move(p.strips);
    mixRows = std::move(p.mixRows);
    mixUndone = std::move(p.mixUndone);
    become(p.whole);
    for (auto* list : { &devices, &strips })
        for (Device& d : *list) d.generation = 1;   // counted from new
}

void FakeCubase::tell()
{
    if (closeWindows) closeWindows();
    if (g_event) g_event(nullptr, CU_EVENT_PROJECT_CHANGED);
}

uint64_t FakeCubase::openProject(const std::string& name_)
{
    if (key) away.push_back(putAway());
    bring({ next++, name_ });
    tell();
    return key;
}

void FakeCubase::leaveProject()
{
    away.push_back(putAway());
    tell();
}

void FakeCubase::switchTo(uint64_t key_)
{
    if (key) away.push_back(putAway());
    const auto p = std::find_if(away.begin(), away.end(), [&](const Project& x) { return x.key == key_; });
    Project it = std::move(*p);
    away.erase(p);
    bring(std::move(it));
    tell();
}

void FakeCubase::closeProject()
{
    putAway();
    tell();
}

uint64_t FakeCubase::reopen(uint64_t key_)
{
    if (key) away.push_back(putAway());
    const auto p = std::find_if(away.begin(), away.end(), [&](const Project& x) { return x.key == key_; });
    Project it = std::move(*p);
    away.erase(p);
    it.key = next++;
    std::map<uint64_t, Channel> renumbered;
    for (Track& t : it.tracks) {
        renumbered[next] = it.channels[t.channel];
        for (auto* list : { &it.devices, &it.strips })
            for (Device& d : *list)
                if (d.channel == t.channel) d.channel = next, d.id += 100000;
        t.channel = next++;
    }
    it.channels = std::move(renumbered);
    it.links.clear();
    it.rows.clear();
    it.undone.clear();
    it.mixRows.clear();
    it.mixUndone.clear();
    bring(std::move(it));
    tell();
    return key;
}

FakeCubase::Whole FakeCubase::whole() const { return { bpm, fixedTempo, tempo, signatures, markers, chords, sections, chains }; }

void FakeCubase::become(const Whole& w)
{
    bpm = w.bpm;
    fixedTempo = w.fixedTempo;
    tempo = w.tempo;
    signatures = w.signatures;
    markers = w.markers;
    chords = w.chords;
    sections = w.sections;
    chains = w.chains;
}

void FakeCubase::edit(const std::string& title, void (*change)(FakeCubase&))
{
    std::vector<Track> was = tracks;
    Whole wasWhole = whole();
    change(*this);
    rows.push_back({ title, next++, std::move(was), tracks, {}, false, clock, 0, std::move(wasWhole), whole() });
    undone.clear();
    turn();
}

void FakeCubase::add(const std::string& title, std::function<void(bool undo)> play, bool ours)
{
    rows.push_back({ title, next++, {}, {}, std::move(play), ours, clock });
    undone.clear();
}

void FakeCubase::goBackTo(std::vector<Track> was)
{
    for (const Track& t : tracks)
        if (const Track* old = find(was, t.handle))
            for (const Curve& c : t.curves)
                if (!c.points.empty() && std::none_of(old->curves.begin(), old->curves.end(), [&](const Curve& o) { return o.kind == c.kind && o.device == c.device && o.number == c.number && o.param == c.param && !o.points.empty(); }))
                    backSoon.emplace_back(t.channel, c);
    for (const Track& t : was)                  // a deleted track comes back without these
        if (!find(tracks, t.handle) && t.channel) channels[t.channel].mute = channels[t.channel].solo = false;
    host::rerouteMoved(tracks, was);
    tracks = std::move(was);
}

void FakeCubase::undo()
{
    if (rows.empty()) return;
    if (rows.back().play) rows.back().play(true);
    else {
        // The map a track was given since, without a row, stays.
        std::vector<std::pair<uint64_t, std::string>> his;
        for (const Track& t : tracks)
            for (const Track& left : rows.back().after)
                if (left.handle == t.handle && left.map != t.map) his.push_back({ t.handle, t.map });
        goBackTo(rows.back().before);
        for (const auto& [id, map] : his)
            if (Track* t = track(id)) t->map = map;
    }
    if (rows.back().wholeBefore) become(*rows.back().wholeBefore);
    undone.push_back(std::move(rows.back()));
    rows.pop_back();
}

void FakeCubase::redo()
{
    if (undone.empty()) return;
    if (undone.back().play) undone.back().play(false);
    else tracks = undone.back().after;
    if (undone.back().wholeAfter) become(*undone.back().wholeAfter);
    rows.push_back(std::move(undone.back()));
    undone.pop_back();
}

} // namespace cunductor::host
