#include <cubays/service_arrange.h>
#include <cubays/service_color.h>

#include <algorithm>
#include <utility>

#include "fake_state.h"

namespace cunductor::host {
namespace {

// ---- time: every bar with its signature

int barAt(int number, CuArrPosition& p)
{
    if (number < 1) return CU_ARR_OUT_OF_RANGE;
    double at = 0;
    std::pair<int, int> sig{ 4, 4 };
    for (int b = 1;; ++b) {
        if (auto s = F->signatures.find(b); s != F->signatures.end()) sig = s->second;
        const double length = 4.0 * sig.first / sig.second;
        if (b == number) {
            p.bar = b;
            p.barPpq = at;
            p.barLengthPpq = length;
            p.sigNumerator = sig.first;
            p.sigDenominator = sig.second;
            return CU_ARR_OK;
        }
        at += length;
    }
}
void place(CuArrPosition& p, double beat)
{
    p.beat = beat;
    p.ppq = p.barPpq + (beat - 1) * 4 / p.sigDenominator;
    p.seconds = F->secondsAt(p.ppq);
    p.bpm = F->bpmAt(p.ppq);
}
int posAtBar(int32_t bar, double beat, CuArrPosition* p)
{
    const int s = barAt(bar, *p);
    if (s != CU_ARR_OK) return s;
    if (beat < 1 || (beat - 1) * 4 / p->sigDenominator >= p->barLengthPpq) return CU_ARR_OUT_OF_RANGE;
    place(*p, beat);
    return CU_ARR_OK;
}
int posAtPpq(double ppq, CuArrPosition* p)
{
    if (!(ppq >= 0)) return CU_ARR_OUT_OF_RANGE;
    int b = 1;
    for (barAt(b, *p); ppq >= p->barPpq + p->barLengthPpq; barAt(++b, *p)) {}
    place(*p, (ppq - p->barPpq) * p->sigDenominator / 4 + 1);
    return CU_ARR_OK;
}
double length() { return projectLength(); }
int posAtSeconds(double seconds, CuArrPosition* p) { return posAtPpq(F->placeAt(seconds), p); }
int projectInfo(CuArrProject* p)
{
    if (!F->key) return CU_ARR_NO_PROJECT;
    p->flags = (F->fixedTempo ? CU_ARR_TEMPO_FIXED : 0) | (F->recording ? CU_ARR_RECORDING_ON : 0) | (F->playing ? CU_ARR_PLAYING : 0);
    p->projectId = F->visit;
    p->firstBar = 1;
    p->lengthPpq = length();
    p->lengthSeconds = F->secondsAt(p->lengthPpq);
    return CU_ARR_OK;
}

// ---- parts and notes

bool holdsParts(int type) { return type == CU_TRACK_MIDI || type == CU_TRACK_INSTRUMENT || type == CU_TRACK_SAMPLER || type == CU_TRACK_DRUM; }

bool holdsParts(const FakeCubase::Track& t) { return t.stack || holdsParts(t.type); }

int trackListAll(CuArrTrack* out, int cap)
{
    if (!F->key) return CU_ARR_NO_PROJECT;
    if (F->noTree) return CU_ARR_BUSY;
    if (F->loading) return 0;
    std::map<uint64_t, int> layers;
    for (int i = 0; i < (int)F->tracks.size(); ++i) {
        const FakeCubase::Track& t = F->tracks[(size_t)i];
        const FakeCubase::Track* in = t.folder ? F->track(t.folder) : nullptr;
        const int layer = in && in->stack && t.type == CU_TRACK_INSTRUMENT ? ++layers[t.folder] : 0;
        if (!out || i >= cap) continue;
        CuArrTrack r{ sizeof r, (uint32_t)t.type, handle(t.handle), handle(t.folder) };
        r.infoFlags = (t.selected ? CU_TRACK_SELECTED : 0) | (t.type == CU_TRACK_FOLDER || t.disabled ? 0 : CU_TRACK_ENABLED) | (F->sees(t.handle) ? CU_TRACK_LISTED : 0) |
                      (t.type == CU_TRACK_MIDI || t.type == CU_TRACK_FOLDER || t.disabled ? 0 : CU_TRACK_HAS_INSERTS);
        r.flags = (t.closed ? CU_ARR_TRACK_CLOSED : 0) | (t.hidden ? CU_ARR_TRACK_HIDDEN : 0) | (t.stack ? CU_ARR_TRACK_STACK : 0) |
                  (t.layerOff ? CU_ARR_TRACK_LAYER_OFF : 0) | (t.system ? CU_ARR_TRACK_IO : 0) | (F->isUpper(t.handle) ? CU_ARR_TRACK_UPPER : 0);
        r.number = t.number;
        r.layer = layer <= 8 ? layer : 0;
        snprintf(r.nameUtf8, sizeof r.nameUtf8, "%s", t.name.c_str());
        out[i] = r;
    }
    if (std::any_of(F->tracks.begin(), F->tracks.end(), [](const FakeCubase::Track& t) { return t.system; })) return (int)F->tracks.size();
    if (out && (int)F->tracks.size() < cap) {
        CuArrTrack io{ sizeof io, (uint32_t)CU_TRACK_FOLDER, handle(0xE0) };
        io.flags = CU_ARR_TRACK_IO;
        out[F->tracks.size()] = io;
    }
    return (int)F->tracks.size() + 1;
}

int partList(CuTrack t, CuArrPartId* out, int cap)
{
    const auto* track = F->track(of(t));
    if (!track) return CU_ARR_GONE;
    if (!holdsParts(*track)) return CU_ARR_WRONG_KIND;
    std::vector<std::pair<double, uint64_t>> all;
    for (const auto& [id, p] : track->parts) all.push_back({ p.start, id });
    std::sort(all.begin(), all.end());
    for (int i = 0; out && i < cap && i < (int)all.size(); ++i) out[i] = all[(size_t)i].second;
    return (int)all.size();
}
int partInfo(CuArrPartId id, CuArrPart* out)
{
    const auto* p = F->part(id);
    if (!p) return CU_ARR_GONE;
    for (auto& t : F->tracks)
        if (t.parts.count(id)) out->track = handle(t.handle);
    out->flags = (p->locked ? CU_ARR_PART_LOCKED : 0) | (p->muted ? CU_ARR_PART_MUTED : 0) | (p->selected ? CU_ARR_PART_SELECTED : 0);
    out->startPpq = p->start;
    out->endPpq = p->end;
    out->noteCount = (int)p->notes.size();
    snprintf(out->nameUtf8, sizeof out->nameUtf8, "%s", p->name.c_str());
    return CU_ARR_OK;
}
int noteList(CuArrPartId id, CuArrNote* out, int cap)
{
    const auto* p = F->part(id);
    if (!p) return CU_ARR_GONE;
    std::vector<CuArrNote> all;
    for (const auto& [n, note] : p->notes) {
        CuArrNote c{};
        c.id = n;
        c.startPpq = note.start + 2e-6;     // a little off, as the real one
        c.lengthPpq = note.length - 2e-6;
        c.pitch = (uint8_t)note.pitch;
        c.velocity = (uint8_t)note.velocity;
        c.channel = (uint8_t)note.channel;
        c.flags = note.selected ? CU_ARR_NOTE_SELECTED : 0;
        all.push_back(c);
    }
    std::stable_sort(all.begin(), all.end(), [](const CuArrNote& a, const CuArrNote& b) { return a.startPpq < b.startPpq; });
    for (int i = 0; out && i < cap && i < (int)all.size(); ++i) out[i] = all[(size_t)i];
    return (int)all.size();
}

int selectedParts(CuArrPartId* out, int cap)
{
    int n = 0;
    for (const auto& t : F->tracks)
        for (const auto& [id, p] : t.parts)
            if (p.selected) {
                if (out && n < cap) out[n] = id;
                ++n;
            }
    return n;
}

int partContent(CuArrPartId id, CuArrPartContent* out)
{
    const auto* p = F->part(id);
    ++F->contentsAsked;
    if (F->contentFails || !p) return p ? CU_ARR_FAILED : CU_ARR_GONE;
    out->otherContent = p->more == Answer::Yes || !p->controllers.empty() ? 1 : p->more == Answer::No ? 0 : -1;
    const int played = (int)std::count_if(p->notes.begin(), p->notes.end(), [](const auto& n) { return !n.second.curves.empty(); });
    const bool marked = !p->directions.empty() || std::any_of(p->notes.begin(), p->notes.end(), [](const auto& n) { return !n.second.marks.empty(); });
    if (played || marked) out->otherContent = 1;
    out->hiddenContent = p->more == Answer::Yes || played || marked ? 1 : p->more == Answer::No ? 0 : -1;
    out->controllerCount = (int)p->controllers.size();
    int same = 0;
    for (const auto& t : F->tracks)
        for (const auto& [other, o] : t.parts) same += p->same && o.same == p->same;
    out->sharedPlaces = same > 1 ? same : F->versions && F->open ? -1 : p->copies.shared == Answer::No ? 1 : p->copies.shared == Answer::Yes ? p->copies.places : -1;
    snprintf(out->whatUtf8, sizeof out->whatUtf8, "%s", out->otherContent ? "a controller" : "");
    out->expressionNotes = p->expression + played;
    return CU_ARR_OK;
}
std::string printed(const FakeCubase::Part& p)
{
    std::string all = p.name + p.inside;
    for (const double v : { p.start, p.end, (double)p.muted, (double)p.expression, (double)p.more }) all += ' ' + std::to_string(v);
    for (const auto& [id, n] : p.notes)
        for (const double v : { n.start, n.length, (double)n.pitch, (double)n.velocity, (double)n.channel }) all += ' ' + std::to_string(v);
    for (const auto& [id, n] : p.notes) all += printed(n);
    for (const auto& d : p.directions) all += ' ' + d.name + std::to_string(d.at);
    for (const auto& c : p.controllers)
        for (const double v : { c.at, c.value, (double)c.kind, (double)c.number, (double)c.channel, (double)c.flags }) all += ' ' + std::to_string(v);
    return all + '\n';
}
int partPrint(CuArrPartId id, uint64_t* out)
{
    const auto* p = F->part(id);
    if (F->contentFails || !p) return p ? CU_ARR_FAILED : CU_ARR_GONE;
    *out = std::hash<std::string>()(printed(*p)) | 1;
    return CU_ARR_OK;
}
int trackPrint(CuTrack t, uint64_t* out)
{
    const auto* track = F->track(of(t));
    if (F->contentFails || !track) return track ? CU_ARR_FAILED : CU_ARR_GONE;
    std::string all = track->events;
    for (const auto& [id, p] : track->parts) all += printed(p);
    for (const auto& [id, a] : track->audio) all += printed(id, a);
    *out = std::hash<std::string>()(all) | 1;
    return CU_ARR_OK;
}
// Of a track that was made in this UI turn, or before another project was active, it knows nothing.
int trackContent(CuTrack t, CuArrTrackContent* out)
{
    const auto* track = F->track(of(t));
    ++F->contentsAsked;
    if (F->contentFails || !track || !find(F->listed, of(t))) return track ? CU_ARR_FAILED : CU_ARR_GONE;
    const bool curves = std::any_of(track->curves.begin(), track->curves.end(), [](const FakeCubase::Curve& c) { return !c.points.empty(); });
    out->otherContent = track->madeIn != F->visit ? -1 : track->more == Answer::Yes || curves || !track->audio.empty() ? 1 : track->more == Answer::No ? 0 : -1;
    const char* what = track->more == Answer::Yes ? track->moreAt.c_str() : curves ? "automation" : !track->audio.empty() ? "audio" : "unknown";
    snprintf(out->whatUtf8, sizeof out->whatUtf8, "%s", out->otherContent ? what : "");
    return CU_ARR_OK;
}

// ---- controllers

int controllerList(CuArrPartId id, const CuArrControllerRange*, CuArrController* out, int cap)
{
    const auto* p = F->part(id);
    if (!p) return CU_ARR_GONE;
    std::vector<FakeCubase::Controller> all = p->controllers;
    std::stable_sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.at < b.at; });
    for (int i = 0; out && i < cap && i < (int)all.size(); ++i) {
        const FakeCubase::Controller& c = all[(size_t)i];
        out[i] = {};
        out[i].positionPpq = c.at + 2e-6;       // a little off, as the real one
        out[i].exact = c.value;
        out[i].kind = (uint8_t)c.kind;
        out[i].number = (uint16_t)c.number;
        out[i].channel = (uint8_t)c.channel;
        out[i].flags = c.flags;
        out[i].curveX = c.x, out[i].curveY = c.y, out[i].curveWeight = c.weight;
    }
    return (int)all.size();
}

// ---- editing

int canEdit(const CuHost*, uint64_t project)
{
    if (!F->key) return CU_ARR_NO_PROJECT;
    if (project && project != F->visit) return CU_ARR_PROJECT_CHANGED;
    return F->recording ? CU_ARR_RECORDING : F->busy ? CU_ARR_BUSY : CU_ARR_OK;
}
int begin(const CuHost* h, uint64_t project)
{
    if (const int s = canEdit(h, project)) return s;
    F->open = true;
    F->refused = 0;
    F->refusedAt = -1;
    F->nothingEdited = false;
    F->before = F->tracks;
    F->wholeBefore = F->whole();
    return CU_ARR_OK;
}
int trackCreate(const CuHost*, const CuArrTrackNew* spec, CuTrack* out)
{
    *out = nullptr;
    return editing([&]() -> int {
        const uint64_t t = F->next++;
        FakeCubase::Track made{ t, (int)spec->type, spec->nameUtf8 };
        made.channel = spec->type == CU_TRACK_FOLDER ? 0 : t;
        made.madeIn = F->visit;
        if (spec->type == CU_TRACK_SAMPLER) made.sampler.emplace();
        if (const int s = insertNewTrack(std::move(made), *spec)) return s;
        F->channels[t].vca = spec->type == CU_TRACK_VCA;
        F->channels[t].width = spec->type == CU_TRACK_AUDIO ? std::max(1, (int)spec->channels) : 2;
        F->channels[t].twoPans = F->channels[t].width > 2;
        F->channels[t].midi = spec->type == CU_TRACK_MIDI;
        F->channels[t].noPan = spec->type == CU_TRACK_INSTRUMENT;
        if (spec->type == CU_TRACK_MIDI) F->channels[t].volume = 100;
        *out = handle(t);
        return CU_ARR_OK;
    });
}
int trackRename(const CuHost*, CuTrack t, const char* name)
{
    return editing([&] {
        auto* track = F->track(of(t));
        if (!track) return CU_ARR_GONE;
        track->name = name;
        return CU_ARR_OK;
    });
}
int trackDelete(const CuHost*, CuTrack t)
{
    return editing([&] {
        const auto* track = F->track(of(t));
        if (F->typing) return CU_ARR_BUSY;
        if (!track) return CU_ARR_GONE;
        if (track->locked) return CU_ARR_LOCKED;
        if (track->stack || std::any_of(F->tracks.begin(), F->tracks.end(), [&](const auto& in) { return in.folder == of(t); })) return CU_ARR_WRONG_KIND;
        F->tracks.erase(F->tracks.begin() + (track - F->tracks.data()));
        return CU_ARR_OK;
    });
}
int partCreate(const CuHost*, CuTrack t, const CuArrPartNew* spec, CuArrPartId* out)
{
    *out = 0;
    return editing([&] {
        auto* track = F->track(of(t));
        if (!track) return CU_ARR_GONE;
        if (!holdsParts(*track)) return CU_ARR_WRONG_KIND;
        if (track->locked) return CU_ARR_LOCKED;
        if (spec->startPpq < 0 || spec->endPpq > length() + 1e-6 || spec->endPpq <= spec->startPpq) return CU_ARR_OUT_OF_RANGE;
        *out = F->nextObject++;
        track->parts[*out] = { spec->startPpq, spec->endPpq, spec->nameUtf8 ? spec->nameUtf8 : track->name };
        return CU_ARR_OK;
    });
}
int partDelete(const CuHost*, CuArrPartId id)
{
    return editing([&] {
        const auto* p = F->part(id);
        if (!p) return CU_ARR_GONE;
        if (p->locked) return CU_ARR_LOCKED;
        for (auto& t : F->tracks) t.parts.erase(id);
        return CU_ARR_OK;
    });
}
int partKeep(const CuHost*, CuArrPartId id, CuArrKeptPart* out)
{
    const auto* p = F->part(id);
    if (!p) return CU_ARR_GONE;
    F->kept[*out = F->nextKept++] = *p;
    return CU_ARR_OK;
}
int partRestore(const CuHost*, CuArrKeptPart kept, CuTrack t, CuArrPartId* out)
{
    *out = 0;
    return editing([&] {
        const auto k = F->kept.find(kept);
        auto* track = F->track(of(t));
        if (k == F->kept.end() || !track) return CU_ARR_GONE;
        if (track->locked) return CU_ARR_LOCKED;
        FakeCubase::Part p = k->second;
        p.selected = false;
        p.copies = { Answer::No, 1 };
        p.notes.clear();
        for (const auto& [n, note] : k->second.notes) p.notes[F->nextObject++] = note;
        track->parts[*out = F->nextObject++] = std::move(p);
        return CU_ARR_OK;
    });
}
int partLetGo(const CuHost*, CuArrKeptPart kept) { return F->kept.erase(kept) ? CU_ARR_OK : CU_ARR_GONE; }
int partChange(const CuHost*, CuArrPartId id, const CuArrPartChange* c)
{
    return editing([&] {
        auto* p = F->part(id);
        if (!p) return CU_ARR_GONE;
        if (p->locked) return CU_ARR_LOCKED;
        const double start = c->fields & CU_ARR_CHANGE_START ? c->startPpq : p->start, end = c->fields & CU_ARR_CHANGE_END ? c->endPpq : start + p->end - p->start;
        if (start < 0 || end <= start || end > length() + 1e-6) return CU_ARR_OUT_OF_RANGE;
        for (auto& [n, note] : p->notes) note.start += start - p->start;
        for (auto& d : p->directions) d.at += start - p->start;
        p->start = start;
        p->end = end;
        if (c->fields & CU_ARR_CHANGE_NAME) {
            p->name = c->nameUtf8;
            if (p->same)
                for (auto& t : F->tracks)
                    for (auto& [other, o] : t.parts)
                        if (o.same == p->same) o.name = p->name;
        }
        if (c->fields & CU_ARR_CHANGE_MUTED) p->muted = c->muted != 0;
        return CU_ARR_OK;
    });
}
int partCopy(const CuHost*, CuArrPartId id, CuTrack t, double start, CuArrPartId* out)
{
    *out = 0;
    return editing([&] {
        const auto* p = F->part(id);
        auto* track = F->track(of(t));
        if (!p || !track) return CU_ARR_GONE;
        const auto on = std::find_if(F->tracks.begin(), F->tracks.end(), [&](const auto& other) { return other.parts.count(id) != 0; });
        if (!holdsParts(*track) || on->linear != track->linear) return CU_ARR_WRONG_KIND;
        if (track->locked) return CU_ARR_LOCKED;
        if (start < 0 || start + p->end - p->start > length() + 1e-6) return CU_ARR_OUT_OF_RANGE;
        FakeCubase::Part copy{ start, start + p->end - p->start, p->name };
        copy.more = p->more;
        copy.muted = p->muted;
        copy.directions = p->directions;
        for (auto& d : copy.directions) d.at += start - p->start;
        for (const auto& [n, note] : p->notes) {
            FakeCubase::Note other = note;
            other.start += start - p->start;
            other.selected = false;
            copy.notes[F->nextObject++] = other;
        }
        track->parts[*out = F->nextObject++] = std::move(copy);
        return CU_ARR_OK;
    });
}
int trackMove(const CuHost*, CuTrack t, CuTrack before)
{
    return editing([&]() -> int {
        auto* track = F->track(of(t));
        if (!track || (before && !F->track(of(before)))) return CU_ARR_GONE;
        if (before && F->track(of(before))->folder != track->folder) return CU_ARR_WRONG_KIND;
        return placeTrackAt(of(t), { sizeof(CuArrTrackPlace), 0, before, nullptr, before ? nullptr : handle(track->folder) });
    });
}
int trackPlace(const CuHost*, CuTrack t, const CuArrTrackPlace* place)
{
    return editing([&] { return placeTrackAt(of(t), *place); });
}
const char* const kColors[] = { "Red", "Green", "Blue" };
constexpr uint32_t kArgb[] = { 0xFFFF0000, 0xFF00FF00, 0xFF0000FF };
int trackColor(const CuHost*, CuTrack t, int32_t slot)
{
    return editing([&] {
        auto* track = F->track(of(t));
        if (!track) return CU_ARR_GONE;
        if (slot < -1 || slot > 2) return CU_ARR_OUT_OF_RANGE;
        if (!F->colorHidden) track->color = slot;
        return CU_ARR_OK;
    });
}
int versionList(CuTrack t, CuArrVersion* out, int cap)
{
    const auto* track = F->track(of(t));
    if (!track) return CU_ARR_GONE;
    if (!holdsParts(track->type) && track->type != CU_TRACK_AUDIO) return CU_ARR_WRONG_KIND;
    const auto say = [&](int i, const std::string& name, int id, bool active) {
        if (!out || i >= cap) return;
        out[i].active = active;
        out[i].id = id;
        snprintf(out[i].nameUtf8, sizeof out[i].nameUtf8, "%s", name.c_str());
    };
    if (track->versions.empty()) return say(0, "v1", 0, true), 1;
    for (size_t i = 0; i < track->versions.size(); ++i) say((int)i, track->versions[i].name, track->versions[i].id, i == track->version);
    return (int)track->versions.size();
}
void activate(FakeCubase::Track& t, size_t index)
{
    t.versions[t.version].parts = std::move(t.parts);
    t.parts = std::move(t.versions[index].parts);
    t.versions[t.version].events = std::exchange(t.events, t.versions[index].events);
    t.versions[t.version].audio = std::move(t.audio);
    t.audio = std::move(t.versions[index].audio);
    t.version = index;
}
int versionCreate(const CuHost*, CuTrack t, int32_t copy, int32_t* index)
{
    return editing([&] {
        auto* track = F->track(of(t));
        if (!track) return CU_ARR_GONE;
        if (!holdsParts(track->type) && track->type != CU_TRACK_AUDIO) return CU_ARR_WRONG_KIND;
        if (track->versions.empty()) track->versions.push_back({ "v1", 1, {} });
        int last = 0;                       // so an Undo gives the number back
        for (const auto& v : track->versions) last = std::max(last, v.id);
        FakeCubase::Version v{ "v" + std::to_string(track->versions.size() + 1), last + 1, {} };
        if (copy) v.events = track->events, v.audio = copied(track->audio);
        if (copy)
            for (const auto& [id, p] : track->parts) {
                FakeCubase::Part& other = v.parts[F->nextObject++] = p;
                other.notes.clear();
                for (const auto& [n, note] : p.notes) other.notes[F->nextObject++] = note;
            }
        track->versions.push_back(std::move(v));
        activate(*track, *index = (int)track->versions.size() - 1);
        return CU_ARR_OK;
    });
}
int versionSwitch(const CuHost*, CuTrack t, int32_t index)
{
    return editing([&] {
        auto* track = F->track(of(t));
        if (!track) return CU_ARR_GONE;
        if (index < 0 || index >= (int)std::max<size_t>(1, track->versions.size())) return CU_ARR_OUT_OF_RANGE;
        if (index != (int)track->version) activate(*track, (size_t)index);
        return CU_ARR_OK;
    });
}
int versionRename(const CuHost*, CuTrack t, int32_t index, const char* name)
{
    return editing([&] {
        auto* track = F->track(of(t));
        if (!track) return CU_ARR_GONE;
        if (!name || !*name) return CU_ARR_BAD_ARG;
        if (track->versions.size() < 2) return CU_ARR_WRONG_KIND;
        if (index < 0 || index >= (int)track->versions.size()) return CU_ARR_OUT_OF_RANGE;
        track->versions[(size_t)index].name = name;
        return CU_ARR_OK;
    });
}
int versionDelete(const CuHost*, CuTrack t, int32_t index)
{
    return editing([&] {
        auto* track = F->track(of(t));
        if (!track) return CU_ARR_GONE;
        if (index < 0 || index >= (int)track->versions.size()) return CU_ARR_OUT_OF_RANGE;
        if (index == (int)track->version) return CU_ARR_WRONG_KIND;
        track->versions.erase(track->versions.begin() + index);
        track->version -= index < (int)track->version;
        return CU_ARR_OK;
    });
}
// The shared copies have the same notes, each from its own start.
CuArrStatus follow(const FakeCubase::Part& p)
{
    for (auto& t : F->tracks)
        for (auto& [id, o] : t.parts) {
            if (!p.same || o.same != p.same || &o == &p) continue;
            o.notes = p.notes;
            for (auto& [n, note] : o.notes) note.start += o.start - p.start;
        }
    return CU_ARR_OK;
}
int notesAdd(const CuHost*, CuArrPartId id, const CuArrNote* notes, int count, CuArrNoteId* ids)
{
    return editing([&] {
        auto* p = F->part(id);
        if (!p) return CU_ARR_GONE;
        if (p->locked) return CU_ARR_LOCKED;
        for (int i = 0; i < count; ++i) {
            const CuArrNote& n = notes[i];
            if (n.startPpq < -1e-5 || n.startPpq + n.lengthPpq > length() + 1e-5 || n.lengthPpq < 1.0 / 480 - 1e-9 || n.pitch > 127 || n.velocity < 1 || n.velocity > 127 || n.channel > 15)
                return CU_ARR_OUT_OF_RANGE;
        }
        for (int i = 0; i < count; ++i) {
            ids[i] = F->nextObject++;
            const double at = F->holdsInPart ? std::clamp(notes[i].startPpq, p->start, p->end - 1.0 / 480) : notes[i].startPpq;
            p->notes[ids[i]] = { at, notes[i].lengthPpq, notes[i].pitch, notes[i].velocity, notes[i].channel };
        }
        return follow(*p);
    });
}
int notesChange(const CuHost*, CuArrPartId id, const CuArrNote* notes, int count, uint32_t fields)
{
    return editing([&] {
        auto* p = F->part(id);
        if (!p) return CU_ARR_GONE;
        if (p->locked) return CU_ARR_LOCKED;
        for (int i = 0; i < count; ++i) {
            const CuArrNote& n = notes[i];
            if (!p->notes.count(n.id)) return CU_ARR_GONE;
            if (((fields & CU_ARR_NOTE_PITCH) && n.pitch > 127) || ((fields & CU_ARR_NOTE_VELOCITY) && (n.velocity < 1 || n.velocity > 127)) || ((fields & CU_ARR_NOTE_CHANNEL) && n.channel > 15) ||
                ((fields & CU_ARR_NOTE_START) && (n.startPpq < -1e-5 || n.startPpq > length() + 1e-5)) || ((fields & CU_ARR_NOTE_LENGTH) && n.lengthPpq < 1.0 / 480 - 1e-5))
                return CU_ARR_OUT_OF_RANGE;
        }
        for (int i = 0; i < count; ++i) {
            FakeCubase::Note& now = p->notes[notes[i].id];
            if (fields & CU_ARR_NOTE_PITCH) now.pitch = notes[i].pitch;
            if (fields & CU_ARR_NOTE_VELOCITY) now.velocity = notes[i].velocity;
            if (fields & CU_ARR_NOTE_CHANNEL) now.channel = notes[i].channel;
            if (fields & CU_ARR_NOTE_START) now.start = notes[i].startPpq;
            if (fields & CU_ARR_NOTE_LENGTH) now.length = notes[i].lengthPpq;
        }
        return follow(*p);
    });
}
int notesDelete(const CuHost*, CuArrPartId id, const CuArrNoteId* ids, int count)
{
    return editing([&] {
        auto* p = F->part(id);
        if (!p) return CU_ARR_GONE;
        for (int i = 0; i < count; ++i)
            if (!p->notes.erase(ids[i])) return CU_ARR_GONE;
        return follow(*p);
    });
}
int controllersReplace(const CuHost*, CuArrPartId id, const CuArrControllerRange* range, const CuArrController* events, int count, CuArrControllerId*)
{
    return editing([&] {
        auto* p = F->part(id);
        if (!p) return CU_ARR_GONE;
        if (p->locked) return CU_ARR_LOCKED;
        for (int i = 0; i < count; ++i)
            if (events[i].positionPpq < -1e-5 || events[i].positionPpq > length() + 1e-5) return CU_ARR_OUT_OF_RANGE;
        std::erase_if(p->controllers, [&](const FakeCubase::Controller& c) {
            return c.kind == (int)range->kind && (range->number < 0 || c.number == range->number) && c.channel == range->channel &&
                   c.at >= range->fromPpq - 1e-5 && c.at < range->toPpq - 1e-5;
        });
        for (int i = 0; i < count; ++i) {
            const CuArrController& e = events[i];
            p->controllers.push_back({ F->holdsInPart ? std::clamp(e.positionPpq, p->start, p->end - 1.0 / 480) : e.positionPpq, e.exact, e.kind, e.number, e.channel, e.flags & ~(uint32_t)CU_ARR_CTL_EXACT, e.curveX, e.curveY, e.curveWeight });
        }
        std::stable_sort(p->controllers.begin(), p->controllers.end(), [](const auto& a, const auto& b) { return a.at < b.at; });
        return CU_ARR_OK;
    });
}
int commit(const CuHost*, const char* title, uint64_t* row)
{
    *row = 0;
    if (!F->open) return CU_ARR_NO_EDIT;
    F->open = false;
    if (F->refuse && !F->refused) {
        F->refused = std::exchange(F->refuse, 0);
        if (!F->stuck) F->tracks = F->before, F->become(F->wholeBefore);
    }
    if (F->refused) return F->refused;
    if (F->nothingEdited) return CU_ARR_OK;
    F->rows.push_back({ title, *row = F->next++, F->before, F->tracks, {}, true, F->clock, 0, F->wholeBefore, F->whole() });
    F->undone.clear();
    return CU_ARR_OK;
}
int abortEdit(const CuHost*)
{
    if (!F->open) return CU_ARR_NO_EDIT;
    F->open = false;
    if (F->stuck) return CU_ARR_FAILED;
    F->tracks = F->before;
    F->become(F->wholeBefore);
    return CU_ARR_OK;
}
int lastError(const CuHost*, CuArrError* e)
{
    e->status = F->refused ? F->refused : F->stuck ? CU_ARR_FAILED : CU_ARR_OK;
    e->nothingLeft = !F->stuck;
    e->item = F->refusedAt;
    snprintf(e->textUtf8, sizeof e->textUtf8, "made up");
    return CU_ARR_OK;
}
int rowState(const CuHost*, uint64_t row)
{
    return !F->rows.empty() && F->rows.back().id == row ? CU_ARR_ROW_NEWEST : !F->undone.empty() && F->undone.back().id == row ? CU_ARR_ROW_UNDONE : CU_ARR_ROW_OTHER;
}
int rowList(const CuHost*, CuArrRow* out, int cap)
{
    int n = 0;
    const auto put = [&](const FakeCubase::Row& r, bool done) {
        if (out && n < cap) {
            out[n] = { sizeof(CuArrRow), done, r.ours ? r.id : 0, r.second, 0, {} };
            snprintf(out[n].titleUtf8, sizeof out[n].titleUtf8, "%s", r.title.c_str());
        }
        ++n;
    };
    for (const auto& r : F->undone) put(r, false);
    for (size_t i = F->rows.size(); i-- > 0;) put(F->rows[i], true);
    return n;
}
int rowsUndo(const CuHost* h, uint64_t row)
{
    if (const int s = canEdit(h, 0)) return s;
    if (F->typing) return CU_ARR_BUSY;
    size_t from = F->rows.size();
    do {
        if (!from || !F->rows[from - 1].ours) return CU_ARR_NOT_NEWEST;
    } while (F->rows[--from].id != row);
    while (F->rows.size() > from) F->undo();
    return CU_ARR_OK;
}

int rowsUndoAll(const CuHost* h, uint64_t row, int* undone)
{
    *undone = 0;
    if (const int s = canEdit(h, 0)) return s;
    if (F->typing) return CU_ARR_BUSY;
    const auto at = std::find_if(F->rows.begin(), F->rows.end(), [&](const auto& r) { return r.ours && r.id == row; });
    if (at == F->rows.end()) return CU_ARR_GONE;
    const size_t from = (size_t)(at - F->rows.begin());
    while (F->rows.size() > from) {
        if (*undone && F->dialogAfter == *undone) return F->dialogAfter = 0, CU_ARR_BUSY;
        F->undo();
        ++*undone;
    }
    return CU_ARR_OK;
}

} // namespace

double projectLength()
{
    CuArrPosition p{};
    barAt(F->bars + 1, p);
    return p.barPpq - F->cut;
}
int inEdit(const std::function<int()>& what) { return editing(what); }

void fakeArrange(CuArrangeApi& a)
{
    a = { CU_ARRANGE_API_VERSION, sizeof a };
    a.projectInfo = projectInfo;
    a.posAtPpq = posAtPpq;
    a.posAtBar = posAtBar;
    a.posAtSeconds = posAtSeconds;
    a.partList = partList;
    a.trackListAll = trackListAll;
    a.partInfo = partInfo;
    a.noteList = noteList;
    a.canEdit = canEdit;
    a.begin = begin;
    a.trackCreate = trackCreate;
    a.trackRename = trackRename;
    a.notesChange = notesChange;
    a.trackDelete = trackDelete;
    a.partCreate = partCreate;
    a.partDelete = partDelete;
    a.notesAdd = notesAdd;
    a.notesDelete = notesDelete;
    a.commit = commit;
    a.abort = abortEdit;
    a.lastError = lastError;
    a.rowList = rowList;
    a.rowsUndo = rowsUndo;
    a.rowsUndoAll = rowsUndoAll;
    a.partContent = partContent;
    a.trackContent = trackContent;
    a.controllerList = controllerList;
    a.controllersReplace = controllersReplace;
    a.partChange = partChange;
    a.partCopy = partCopy;
    a.partPrint = partPrint;
    a.partKeep = partKeep;
    a.partRestore = partRestore;
    a.partLetGo = partLetGo;
    a.trackPrint = trackPrint;
    a.rowState = rowState;
    a.trackMove = trackMove;
    a.trackPlace = trackPlace;
    a.trackColor = trackColor;
    a.selectedParts = selectedParts;
    a.versionList = versionList;
    a.versionCreate = versionCreate;
    a.versionSwitch = versionSwitch;
    a.versionDelete = versionDelete;
    a.versionRename = versionRename;
    a.readTogether = [](void (*fn)(void*), void* ctx) {
        F->together = true;
        fn(ctx);
        F->together = false;
        return (int)CU_ARR_OK;
    };
    fakePieces(a);
}

void fakeColors(CuColorApi& c)
{
    c = { CU_COLOR_API_VERSION, sizeof c };
    c.paletteInfo = [](CuColorPaletteInfo* out) {
        out->projectOpen = F->key != 0;
        out->count = 3;
        return (int)CU_COLOR_OK;
    };
    c.paletteGet = [](int32_t i, CuColorSlot* out) {
        if (i < 0 || i > 2) return (int)CU_COLOR_OUT_OF_RANGE;
        out->argb = kArgb[i];
        snprintf(out->name, sizeof out->name, "%s", kColors[i]);
        return (int)CU_COLOR_OK;
    };
    c.trackColorGet = [](CuTrack t, CuColorTrackInfo* out) {
        const auto* track = find(F->listed, of(t));
        if (!track) return (int)CU_COLOR_STALE;
        out->mode = track->color == -1 ? CU_COLOR_MODE_DEFAULT : track->color == -2 ? CU_COLOR_MODE_DIRECT : CU_COLOR_MODE_SLOT;
        out->slot = track->color < 0 ? -1 : track->color;
        out->directArgb = 0xFF123456;
        return (int)CU_COLOR_OK;
    };
}

} // namespace cunductor::host
