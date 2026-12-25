// cubays.exp.audio over FakeCubase::Track::audio: it refuses what the core refuses.
#include <cmath>
#include <limits>
#include <tuple>

#include "fake_state.h"

namespace cunductor::host {

uint64_t FakeCubase::addAudio(uint64_t t, double start, double end, const std::string& file)
{
    track(t)->audio[nextObject] = { start, end, "", "D:/Audio/" + file + ".wav", secondsAt(end) - secondsAt(start) };
    return nextObject++;
}

uint64_t FakeCubase::addAudioPart(uint64_t t, double start, double end, const std::string& called)
{
    Audio part{ start, end, called };
    part.part = true;
    part.inside[nextObject++] = { start, end, "", "D:/Audio/In a part.wav", secondsAt(end) - secondsAt(start) };
    track(t)->audio[nextObject] = std::move(part);
    return nextObject++;
}

FakeCubase::Audio* FakeCubase::audio(uint64_t id)
{
    for (Track& t : tracks)
        if (auto a = t.audio.find(id); a != t.audio.end()) return &a->second;
    return nullptr;
}

namespace {

using Audio = FakeCubase::Audio;

constexpr double kLeast = 0.001, kSame = 5e-5;         // seconds
double sec(double ppq) { return F->secondsAt(ppq); }
double placeOfSecond(double sec) { return F->placeAt(sec); }
double length(const Audio& a) { return sec(a.end) - sec(a.start); }
// Its length is a time, but of one in Musical Mode it is quarter notes, and of a part it is what its track counts in.
void put(Audio& a, double start, bool linear)
{
    const double seconds = length(a), quarters = a.end - a.start;
    for (auto& [id, in] : a.inside) in.end += start - a.start, in.start += start - a.start;
    a.start = start;
    a.end = a.musical || (a.part && !linear) ? start + quarters : placeOfSecond(sec(start) + seconds);
}
double earliest(const Audio& a) { return std::max(0.0, sec(a.start) - std::max(0.0, a.offset)); }
double latest(const Audio& a) { return std::max(sec(a.end), sec(a.start) - a.offset + a.clip * a.stretch); }
bool finite(double v) { return std::isfinite(v) && std::fabs(v) < 1e9; }

std::string fileName(const Audio& a)
{
    const std::string file = a.file.substr(a.file.find_last_of("/\\") + 1);
    return file.substr(0, file.find_last_of('.'));
}

struct Place {
    FakeCubase::Track* track = nullptr;
    uint64_t part = 0, id = 0;
    Audio* is = nullptr;
};
Place placeOf(uint64_t id)
{
    for (auto& t : F->tracks)
        for (auto& [n, a] : t.audio) {
            if (n == id) return { &t, 0, n, &a };
            if (auto in = a.inside.find(id); in != a.inside.end()) return { &t, n, id, &in->second };
        }
    return {};
}
int open(uint64_t id, Place& at)
{
    at = placeOf(id);
    if (!at.is) return CU_ARR_GONE;
    if (at.part) return CU_AUDIO_IN_PART;
    return at.track->locked || at.is->locked ? CU_ARR_LOCKED : CU_ARR_OK;
}
int openSound(uint64_t id, Place& at)
{
    const int s = open(id, at);
    return s ? s : at.is->part ? CU_ARR_WRONG_KIND : CU_ARR_OK;
}
int audioTrack(CuTrack t, FakeCubase::Track*& out)
{
    out = F->track(of(t));
    return !out ? CU_ARR_GONE : out->type != CU_TRACK_AUDIO ? CU_ARR_WRONG_KIND : out->locked ? CU_ARR_LOCKED : CU_ARR_OK;
}
bool inProject(double start, double end) { return sec(start) >= -kSame && sec(end) <= sec(projectLength()) + kSame; }

void fit(Audio& a)
{
    a.fadeIn = std::min(a.fadeIn, length(a));
    a.fadeOut = std::min(a.fadeOut, length(a) - a.fadeIn);
}
int fadesFit(double in, double out, double all) { return in < 0 || out < 0 || in + out > all + kSame ? CU_ARR_OUT_OF_RANGE : CU_ARR_OK; }

// What Cubase does with the crossfades of a track after an edit: both fades as long as the overlap, or no crossfade.
void follow(FakeCubase::Track& t)
{
    for (auto& [id, a] : t.audio) {
        if (a.before && (!t.audio.count(a.before) || t.audio[a.before].after != id)) a.before = 0;
        if (!a.after) continue;
        const auto b = t.audio.find(a.after);
        const double over = b == t.audio.end() ? 0 : sec(a.end) - sec(b->second.start);
        if (over < kLeast || b->second.start < a.start || b->second.end < a.end) {
            if (b != t.audio.end()) b->second.before = 0;
            a.after = 0;
        } else {
            a.fadeOut = b->second.fadeIn = over;
        }
    }
}
int editing(const std::function<int()>& what)
{
    return inEdit([&] {
        const auto looks = [](const FakeCubase::Track& t) {
            std::string all;
            for (const auto& [id, a] : t.audio) all += std::to_string(id) + printed(id, a);
            return all;
        };
        std::map<uint64_t, std::string> was;
        for (const auto& t : F->tracks) was[t.handle] = looks(t);
        const int s = what();
        for (auto& t : F->tracks)
            if (was[t.handle] != looks(t)) follow(t);
        return s;
    });
}

void tell(const Place& at, CuAudioEvent& e)
{
    const Audio& a = *at.is;
    e = { e.structSize };
    e.flags = (a.muted ? CU_AUDIO_MUTED : 0) | (a.selected ? CU_AUDIO_SELECTED : 0) | (a.locked ? CU_AUDIO_LOCKED : 0) | (a.musical ? CU_AUDIO_MUSICAL : 0) |
              (!a.part && !a.name.empty() ? CU_AUDIO_OWN_NAME : 0) | (a.curve || !a.drawn.empty() ? CU_AUDIO_VOLUME_CURVE : 0);
    e.id = at.id;
    e.part = at.part;
    e.track = handle(at.track->handle);
    e.kind = a.part ? CU_AUDIO_PART : CU_AUDIO_EVENT;
    e.eventCount = (int)a.inside.size();
    e.startPpq = a.start + 2e-6, e.endPpq = a.end - 2e-6;       // a little off, as the real one
    e.startSeconds = sec(e.startPpq), e.endSeconds = sec(e.endPpq);
    snprintf(e.nameUtf8, sizeof e.nameUtf8, "%s", (a.name.empty() ? fileName(a) : a.name).c_str());
    if (a.part) return;
    e.earliestPpq = placeOfSecond(earliest(a)), e.latestPpq = placeOfSecond(latest(a));
    e.offsetSeconds = a.offset;
    e.gainDb = a.volume;
    e.fadeInSeconds = a.fadeIn, e.fadeOutSeconds = a.fadeOut;
    e.fadeInPpq = placeOfSecond(sec(a.start) + a.fadeIn) - a.start, e.fadeOutPpq = a.end - placeOfSecond(sec(a.end) - a.fadeOut);
    e.crossfadeBefore = a.before, e.crossfadeAfter = a.after;
    e.semitones = a.pitch;
    e.stretch = a.stretch;
}

int eventList(CuTrack t, CuAudioEventId part, CuAudioEvent* out, int cap)
{
    std::vector<Place> all;
    if (part) {
        const Place at = placeOf(part);
        if (!at.is) return CU_ARR_GONE;
        if (!at.is->part) return CU_ARR_WRONG_KIND;
        for (auto& [id, a] : at.is->inside) all.push_back({ at.track, part, id, &a });
    } else {
        auto* track = F->track(of(t));
        if (!track || F->his.audioGone) return CU_ARR_GONE;
        if (track->type != CU_TRACK_AUDIO) return CU_ARR_WRONG_KIND;
        for (auto& [id, a] : track->audio) all.push_back({ track, 0, id, &a });
    }
    std::stable_sort(all.begin(), all.end(), [](const Place& a, const Place& b) { return a.is->start < b.is->start; });
    for (int i = 0; out && i < cap && i < (int)all.size(); ++i) out[i].structSize = out[0].structSize, tell(all[(size_t)i], out[i]);
    return (int)all.size();
}
int eventInfo(CuAudioEventId id, CuAudioEvent* out)
{
    ++F->his.audioLooks;
    const Place at = placeOf(id);
    if (!at.is || F->his.audioGone) return CU_ARR_GONE;
    tell(at, *out);
    return CU_ARR_OK;
}
int selectedList(CuAudioEventId* out, int cap)
{
    if (!F->key) return CU_ARR_NO_PROJECT;
    int n = 0;
    for (const auto& t : F->tracks)
        for (const auto& [id, a] : t.audio)
            if (a.selected) {
                if (out && n < cap) out[n] = id;
                ++n;
            }
    return n;
}
int clipInfo(CuAudioEventId id, CuAudioClip* out)
{
    const Place at = placeOf(id);
    if (!at.is) return CU_ARR_GONE;
    if (at.is->part) return CU_ARR_WRONG_KIND;
    out->flags = at.is->musical ? CU_AUDIO_CLIP_MUSICAL : 0;
    out->lengthSeconds = at.is->clip;
    out->bpm = at.is->bpm;
    if (at.is->sliced) out->flags |= CU_AUDIO_CLIP_SLICED;
    out->numerator = at.is->beatsInBar, out->denominator = at.is->unit;
    if (at.is->unit) {
        const int beats = (int)std::lround(at.is->clip * at.is->bpm / 60 * at.is->unit / 4);
        out->bars = beats / at.is->beatsInBar, out->beats = beats % at.is->beatsInBar;
    }
    snprintf(out->nameUtf8, sizeof out->nameUtf8, "%s", fileName(*at.is).c_str());
    snprintf(out->fileUtf8, sizeof out->fileUtf8, "%s", at.is->file.c_str());
    return CU_ARR_OK;
}

// ---- editing

int eventCut(const CuHost*, CuAudioEventId id, double ppq, CuAudioEventId* before, CuAudioEventId* after)
{
    *before = *after = 0;
    return editing([&]() -> int {
        Place at;
        if (!finite(ppq)) return CU_ARR_BAD_ARG;
        if (const int s = open(id, at)) return s;
        const Audio& whole = *at.is;
        if (sec(ppq) < sec(whole.start) + kLeast || sec(ppq) > sec(whole.end) - kLeast) return CU_ARR_OUT_OF_RANGE;
        if ((whole.before && sec(ppq) < sec(whole.start) + whole.fadeIn + kLeast) || (whole.after && sec(ppq) > sec(whole.end) - whole.fadeOut - kLeast)) return CU_AUDIO_IN_CROSSFADE;
        std::tie(*before, *after) = F->split(id, ppq);
        return CU_ARR_OK;
    });
}
int eventsMove(const CuHost*, const CuAudioEventId* ids, int count, double by)
{
    return editing([&]() -> int {
        if (!finite(by) || std::set<uint64_t>(ids, ids + count).size() != (size_t)count) return CU_ARR_BAD_ARG;
        std::vector<Place> all((size_t)count);
        for (int i = 0; i < count; ++i) {
            Place& at = all[(size_t)i];
            if (const int s = open(ids[i], at)) return s;
            Audio there = *at.is;
            put(there, there.start + by, at.track->linear);
            if (!inProject(there.start, there.end)) return CU_ARR_OUT_OF_RANGE;
        }
        for (const Place& at : all) put(*at.is, at.is->start + by, at.track->linear);
        return CU_ARR_OK;
    });
}
int putCopy(const Audio& from, CuTrack t, double start, CuAudioEventId* out)
{
    FakeCubase::Track* to = nullptr;
    if (!finite(start)) return CU_ARR_BAD_ARG;
    if (const int s = audioTrack(t, to)) return s;
    Audio copy = from;
    put(copy, start, to->linear);
    if (!inProject(copy.start, copy.end)) return CU_ARR_OUT_OF_RANGE;
    copy.before = copy.after = 0;
    copy.selected = copy.locked = false;
    std::map<uint64_t, Audio> inside;
    for (auto& [n, in] : copy.inside) inside[F->nextObject++] = in;
    copy.inside = std::move(inside);
    to->audio[*out = F->nextObject++] = std::move(copy);
    return CU_ARR_OK;
}
int eventCopy(const CuHost*, CuAudioEventId id, CuTrack t, double start, CuAudioEventId* out)
{
    *out = 0;
    return editing([&]() -> int {
        const Place at = placeOf(id);
        return !at.is ? CU_ARR_GONE : at.part ? CU_AUDIO_IN_PART : putCopy(Audio(*at.is), t, start, out);
    });
}
int eventToTrack(const CuHost*, CuAudioEventId id, CuTrack t, double start, CuAudioEventId* out)
{
    *out = 0;
    return editing([&]() -> int {
        Place at;
        if (const int s = open(id, at)) return s;
        if (const int s = putCopy(Audio(*at.is), t, start, out)) return s;
        at.track->audio.erase(id);
        return CU_ARR_OK;
    });
}
int eventsDelete(const CuHost*, const CuAudioEventId* ids, int count)
{
    return editing([&]() -> int {
        if (std::set<uint64_t>(ids, ids + count).size() != (size_t)count) return CU_ARR_BAD_ARG;
        for (int i = 0; i < count; ++i) {
            Place at;
            if (const int s = open(ids[i], at)) return s;
            at.track->audio.erase(ids[i]);
        }
        return CU_ARR_OK;
    });
}
int eventChange(const CuHost*, CuAudioEventId id, const CuAudioChange* c)
{
    return editing([&]() -> int {
        const auto has = [&](uint32_t field) { return (c->fields & field) != 0; };
        Place at;
        if (const int s = open(id, at)) return s;
        const Audio now = *at.is;
        if (now.part && (c->fields & ~(uint32_t)(CU_AUDIO_START | CU_AUDIO_END | CU_AUDIO_MUTE | CU_AUDIO_NAME))) return CU_ARR_WRONG_KIND;
        Audio then = now;
        if (has(CU_AUDIO_START | CU_AUDIO_END)) {
            if (now.musical) return CU_AUDIO_MUSICAL_MODE;
            if (has(CU_AUDIO_START)) then.start = c->startPpq;
            if (has(CU_AUDIO_END)) then.end = c->endPpq;
            if (!finite(then.start) || !finite(then.end)) return CU_ARR_BAD_ARG;
            if (length(then) < kLeast || !inProject(then.start, then.end)) return CU_ARR_OUT_OF_RANGE;
            if (!now.part && (sec(then.start) < earliest(now) - kSame || sec(then.end) > latest(now) + kSame)) return CU_ARR_OUT_OF_RANGE;
            then.offset += sec(then.start) - sec(now.start);
            fit(then);
        }
        if ((has(CU_AUDIO_FADE_IN) && !finite(c->fadeIn)) || (has(CU_AUDIO_FADE_OUT) && !finite(c->fadeOut)) || (has(CU_AUDIO_GAIN) && !finite(c->gainDb)) || (has(CU_AUDIO_PITCH) && !finite(c->semitones))) return CU_ARR_BAD_ARG;
        if ((has(CU_AUDIO_FADE_IN) && now.before) || (has(CU_AUDIO_FADE_OUT) && now.after)) return CU_AUDIO_IN_CROSSFADE;
        const bool quarters = has(CU_AUDIO_FADES_PPQ);
        if (has(CU_AUDIO_FADE_IN)) then.fadeIn = quarters ? sec(then.start + c->fadeIn) - sec(then.start) : c->fadeIn;
        if (has(CU_AUDIO_FADE_OUT)) then.fadeOut = quarters ? sec(then.end) - sec(then.end - c->fadeOut) : c->fadeOut;
        if (has(CU_AUDIO_FADE_IN | CU_AUDIO_FADE_OUT) && fadesFit(then.fadeIn, then.fadeOut, length(then))) return CU_ARR_OUT_OF_RANGE;
        if (has(CU_AUDIO_GAIN) && !(has(CU_AUDIO_GAIN_BY) && now.volume == CU_AUDIO_SILENCE_DB)) {
            then.volume = c->gainDb + (has(CU_AUDIO_GAIN_BY) ? now.volume : 0);
            if (then.volume != CU_AUDIO_SILENCE_DB && (then.volume < -120 || then.volume > 24 + 1e-4)) return CU_ARR_OUT_OF_RANGE;
        }
        if (has(CU_AUDIO_PITCH)) {
            then.pitch = c->semitones + (has(CU_AUDIO_PITCH_BY) ? now.pitch : 0);
            if (std::fabs(then.pitch) > 24 + 1e-6) return CU_ARR_OUT_OF_RANGE;
        }
        if (has(CU_AUDIO_NAME)) then.name = c->nameUtf8;
        if (has(CU_AUDIO_MUTE)) then.muted = c->muted != 0;
        *at.is = std::move(then);
        return CU_ARR_OK;
    });
}
int eventsCrossfade(const CuHost*, CuAudioEventId one, CuAudioEventId two, int on)
{
    return editing([&]() -> int {
        Place a, b;
        if (on != 0 && on != 1) return CU_ARR_BAD_ARG;
        if (const int s = openSound(one, a)) return s;
        if (const int s = openSound(two, b)) return s;
        if (one == two || a.track != b.track) return CU_ARR_BAD_ARG;
        if (!on) {
            if (a.is->after != two) return CU_ARR_OK;
            a.is->after = b.is->before = 0;
            a.is->fadeOut = b.is->fadeIn = 0;
            return CU_ARR_OK;
        }
        if (a.is->start > b.is->start) return CU_ARR_BAD_ARG;
        const double over = sec(a.is->end) - sec(b.is->start);
        if (over < kLeast || sec(a.is->end) > sec(b.is->end) + kSame) return CU_AUDIO_NO_OVERLAP;
        if (fadesFit(a.is->fadeIn, over, length(*a.is)) || fadesFit(over, b.is->fadeOut, length(*b.is))) return CU_ARR_OUT_OF_RANGE;
        a.is->after = two, b.is->before = one;
        return CU_ARR_OK;
    });
}
int eventStretch(const CuHost*, CuAudioEventId id, int how, double value)
{
    return editing([&]() -> int {
        Place at;
        if (how < CU_AUDIO_STRETCH_BY || how > CU_AUDIO_STRETCH_LENGTH) return CU_ARR_BAD_ARG;
        if (!(value > 0) || !finite(value)) return CU_ARR_OUT_OF_RANGE;
        if (const int s = openSound(id, at)) return s;
        Audio& a = *at.is;
        if (a.musical) return CU_AUDIO_MUSICAL_MODE;
        const double to = how == CU_AUDIO_STRETCH_BY ? a.stretch * value : how == CU_AUDIO_STRETCH_LENGTH ? a.stretch * (sec(a.start + value) - sec(a.start)) / length(a) : value;
        if (to < 0.1 * (1 - 1e-9) || to > 10 * (1 + 1e-9)) return CU_ARR_OUT_OF_RANGE;
        const double r = to / a.stretch, end = placeOfSecond(sec(a.start) + length(a) * r);
        if (!inProject(a.start, end)) return CU_ARR_OUT_OF_RANGE;
        a.end = end;
        a.offset *= r;
        a.stretch = to;
        fit(a);
        return CU_ARR_OK;
    });
}

template <class Do>
void forClipOf(uint64_t id, Do what)
{
    const std::string file = placeOf(id).is->file;
    const uint64_t version = placeOf(id).is->version;
    for (auto& t : F->tracks)
        for (auto& [n, a] : t.audio) {
            if (!a.part && a.file == file && a.version == version) what(n, a);
            for (auto& [i, in] : a.inside)
                if (in.file == file && in.version == version) what(i, in);
        }
}

int clipEvents(CuAudioEventId id, CuAudioEventId* out, int cap)
{
    const Place at = placeOf(id);
    if (!at.is || at.is->part) return at.is ? CU_ARR_WRONG_KIND : CU_ARR_GONE;
    int n = 0;
    forClipOf(id, [&](uint64_t e, Audio&) {
        if (out && n < cap) out[n] = e;
        ++n;
    });
    return n;
}

int clipChange(const CuHost*, CuAudioEventId id, const CuAudioClipChange* c)
{
    return editing([&]() -> int {
        const Place at = placeOf(id);
        if (!at.is) return CU_ARR_GONE;
        if (at.is->part) return CU_ARR_WRONG_KIND;
        const bool on = (c->fields & CU_AUDIO_CLIP_MODE) && c->musical && !at.is->musical;
        if (on && at.is->sliced) return CU_AUDIO_SLICED;
        if (on && !(at.is->bpm > 0) && !(c->fields & (CU_AUDIO_CLIP_BPM | CU_AUDIO_CLIP_LENGTH))) return CU_AUDIO_NO_TEMPO;
        forClipOf(id, [&](uint64_t, Audio& a) {
            const Audio was = a;
            if (c->fields & CU_AUDIO_CLIP_SIGNATURE) a.beatsInBar = c->numerator, a.unit = c->denominator;
            if (c->fields & CU_AUDIO_CLIP_BPM) a.bpm = c->bpm;
            if (c->fields & CU_AUDIO_CLIP_LENGTH) a.bpm = (c->bars * a.beatsInBar + c->beats) * 240.0 / a.unit / a.clip;
            if (c->fields & CU_AUDIO_CLIP_MODE) a.musical = c->musical != 0;
            if (!a.musical && !was.musical) return;
            const double sound = was.musical ? (was.end - was.start) * 60 / was.bpm : length(was) / was.stretch;
            a.end = a.musical ? a.start + sound * a.bpm / 60 : placeOfSecond(sec(a.start) + sound);
            a.offset *= length(a) / length(was);
            a.stretch = 1;
        });
        return CU_ARR_OK;
    });
}

int volumeCurve(CuAudioEventId id, CuAudioVolumePoint* out, int cap)
{
    const Place at = placeOf(id);
    if (!at.is || at.is->part) return at.is ? CU_ARR_WRONG_KIND : CU_ARR_GONE;
    for (int i = 0; out && i < cap && i < (int)at.is->drawn.size(); ++i) {
        const Audio::Point& p = at.is->drawn[(size_t)i];
        out[i] = { p.at, p.db, p.x, p.y, p.weight, p.flags };
    }
    return (int)at.is->drawn.size();
}
int volumeCurveSet(const CuHost*, CuAudioEventId id, const CuAudioVolumePoint* points, int count)
{
    return editing([&]() -> int {
        Place at;
        if (const int s = openSound(id, at)) return s;
        at.is->drawn.clear();
        for (int i = 0; i < count; ++i) at.is->drawn.push_back({ points[i].ppq, points[i].gainDb, points[i].curveX, points[i].curveY, points[i].curveWeight, points[i].flags });
        return CU_ARR_OK;
    });
}
int fadeShape(CuAudioEventId id, int which, int* kind, CuAudioShapePoint* out, int cap)
{
    const Place at = placeOf(id);
    if (!at.is || at.is->part) return at.is ? CU_ARR_WRONG_KIND : CU_ARR_GONE;
    const bool in = which == CU_AUDIO_FADE_IN;
    if (!((in ? at.is->fadeIn : at.is->fadeOut) > 0)) return 0;
    std::vector<std::pair<double, double>> points = at.is->shapes[in ? 0 : 1];
    if (points.empty()) points = { { 0, in ? 0.0 : 1.0 }, { 1, in ? 1.0 : 0.0 } };
    if (kind) *kind = at.is->ways[in ? 0 : 1];
    for (int i = 0; out && i < cap && i < (int)points.size(); ++i) out[i] = { points[(size_t)i].first, points[(size_t)i].second };
    return (int)points.size();
}
int fadeShapeSet(const CuHost*, CuAudioEventId id, int which, int kind, const CuAudioShapePoint* points, int count)
{
    return editing([&]() -> int {
        Place at;
        if (const int s = openSound(id, at)) return s;
        const bool in = which == CU_AUDIO_FADE_IN;
        if (!((in ? at.is->fadeIn : at.is->fadeOut) > 0)) return CU_ARR_OUT_OF_RANGE;
        at.is->shapes[in ? 0 : 1].clear();
        for (int i = 0; i < count; ++i) at.is->shapes[in ? 0 : 1].emplace_back(points[i].x, points[i].y);
        at.is->ways[in ? 0 : 1] = kind;
        return CU_ARR_OK;
    });
}

int eventsGlue(const CuHost*, const CuAudioEventId* ids, int count, CuAudioEventId* out)
{
    *out = 0;
    return editing([&]() -> int {
        if (count < 2 || std::set<uint64_t>(ids, ids + count).size() != (size_t)count) return CU_ARR_BAD_ARG;
        std::vector<Place> all((size_t)count);
        for (int i = 0; i < count; ++i) {
            if (const int s = open(ids[i], all[(size_t)i])) return s;
            if (all[(size_t)i].track != all[0].track) return CU_ARR_WRONG_KIND;
        }
        std::stable_sort(all.begin(), all.end(), [](const Place& a, const Place& b) { return a.is->start < b.is->start; });
        const Audio &one = *all[0].is, &two = *all[1].is;
        Audio whole = one;
        whole.before = whole.after = 0;
        if (count == 2 && !one.part && !two.part && one.file == two.file && std::fabs(one.end - two.start) < 1e-6 && std::fabs((sec(two.start) - sec(one.start)) - (two.offset - one.offset)) < 1e-6) {
            whole.end = two.end;
            whole.fadeOut = two.fadeOut;
        } else {
            whole.part = true;
            whole.inside.clear();
            for (const Place& p : all) {
                whole.end = std::max(whole.end, p.is->end);
                if (p.is->part)
                    for (const auto& [n, in] : p.is->inside) whole.inside[F->nextObject++] = in;
                else
                    whole.inside[F->nextObject++] = *p.is;
            }
            whole.name = whole.name.empty() ? fileName(one) : whole.name;
            whole.offset = whole.fadeIn = whole.fadeOut = whole.volume = whole.pitch = 0;
            whole.stretch = 1;
        }
        FakeCubase::Track* track = all[0].track;
        for (const Place& p : all) track->audio.erase(p.id);
        track->audio[*out = F->nextObject++] = std::move(whole);
        return CU_ARR_OK;
    });
}
int eventRepeat(const CuHost*, CuAudioEventId id, int times, double every, int, CuAudioEventId* ids)
{
    return editing([&]() -> int {
        const Place at = placeOf(id);
        if (!at.is) return CU_ARR_GONE;
        if (at.part) return CU_AUDIO_IN_PART;
        if (every < 0) return CU_ARR_BAD_ARG;
        const Audio from = *at.is;
        for (int i = 0; i < times; ++i)
            if (const int s = putCopy(from, handle(at.track->handle), from.start + (every ? every : from.end - from.start) * (i + 1), &ids[i])) return s;
        return CU_ARR_OK;
    });
}

int eventKeep(const CuHost*, CuAudioEventId id, CuAudioKept* out)
{
    const Place at = placeOf(id);
    *out = 0;
    if (!at.is || at.part) return at.is ? CU_AUDIO_IN_PART : CU_ARR_GONE;
    F->keptAudio[*out = F->nextKept++] = { *at.is, { id } };
    return CU_ARR_OK;
}
int eventRestore(const CuHost*, CuAudioKept kept, CuTrack t, CuAudioEventId* out)
{
    *out = 0;
    return editing([&]() -> int {
        const auto k = F->keptAudio.find(kept);
        if (k == F->keptAudio.end()) return CU_ARR_GONE;
        if (F->otherTimeBase) return CU_ARR_FAILED;
        for (uint64_t id : k->second.ids)
            if (F->audio(id)) return CU_AUDIO_STILL_THERE;
        if (const int s = putCopy(k->second.is, t, k->second.is.start, out)) return s;
        F->audio(*out)->locked = k->second.is.locked;
        k->second.ids.push_back(*out);
        return CU_ARR_OK;
    });
}
int eventLetGo(const CuHost*, CuAudioKept kept) { return F->keptAudio.erase(kept) ? CU_ARR_OK : CU_ARR_GONE; }

} // namespace

void followTempo(const std::function<void()>& tempo)
{
    std::map<uint64_t, std::pair<double, double>> was;
    for (auto& t : F->tracks)
        for (auto& [id, a] : t.audio) was[id] = { sec(a.start), sec(a.end) };
    for (auto& t : F->tracks)
        for (auto& [id, p] : t.parts) was[id] = { sec(p.start), sec(p.end) };
    tempo();
    for (auto& t : F->tracks) {
        for (auto& [id, p] : t.parts)
            if (t.linear) p.start = placeOfSecond(was[id].first), p.end = placeOfSecond(was[id].second);
        for (auto& [id, a] : t.audio) {
            const double quarters = a.end - a.start, seconds = was[id].second - was[id].first;
            if (t.linear) put(a, placeOfSecond(was[id].first), true);
            a.end = a.musical || (a.part && !t.linear) ? a.start + quarters : placeOfSecond(sec(a.start) + seconds);
            if (a.musical) a.fadeIn *= length(a) / seconds, a.fadeOut *= length(a) / seconds;
        }                                   // the crossfades stay as they are until something on the track is edited
    }
}

std::pair<uint64_t, uint64_t> FakeCubase::split(uint64_t id, double ppq)
{
    const Place at = placeOf(id);
    const Audio whole = *at.is;
    Audio left = whole, right = whole;
    left.end = right.start = ppq;
    left.after = right.before = 0;
    left.fadeOut = right.fadeIn = 0;
    right.offset += sec(ppq) - sec(whole.start);
    fit(left), fit(right);
    std::erase_if(left.inside, [&](const auto& in) { return in.second.start >= ppq; });
    std::erase_if(right.inside, [&](const auto& in) { return in.second.start < ppq; });
    const uint64_t before = nextObject++, after = nextObject++;
    auto& all = at.track->audio;
    if (whole.before) all[whole.before].after = before;
    if (whole.after) all[whole.after].before = after;
    all.erase(id);
    all[before] = std::move(left);
    all[after] = std::move(right);
    return { before, after };
}

std::string printed(uint64_t id, const Audio& a)
{
    (void)id;
    std::string all = a.name + a.file;
    for (const double v : { a.start, a.end, a.offset, a.fadeIn, a.fadeOut, a.volume, a.pitch, a.stretch, (double)a.muted, (double)a.curve, (double)a.processes.size(), a.before ? 1.0 : 0.0, a.after ? 1.0 : 0.0 }) all += ' ' + std::to_string(v);
    for (const auto& [n, in] : a.inside) all += printed(n, in);
    return all + '\n';
}

std::map<uint64_t, Audio> copied(const std::map<uint64_t, Audio>& all)
{
    std::map<uint64_t, uint64_t> now;
    std::map<uint64_t, Audio> out;
    for (const auto& [id, a] : all) now[id] = F->nextObject++;
    for (const auto& [id, a] : all) {
        Audio& c = out[now[id]] = a;
        c.before = a.before ? now[a.before] : 0, c.after = a.after ? now[a.after] : 0;
        c.inside.clear();
        for (const auto& [n, in] : a.inside) c.inside[F->nextObject++] = in;
    }
    return out;
}

void fakeAudio(CuAudioApi& a)
{
    a = { CU_AUDIO_API_VERSION, sizeof a };
    a.eventList = eventList;
    a.eventInfo = eventInfo;
    a.selectedList = selectedList;
    a.clipInfo = clipInfo;
    a.automationFollows = [] { return 0; };
    a.eventCut = eventCut;
    a.eventsMove = eventsMove;
    a.eventCopy = eventCopy;
    a.eventToTrack = eventToTrack;
    a.eventsDelete = eventsDelete;
    a.eventChange = eventChange;
    a.eventsCrossfade = eventsCrossfade;
    a.eventStretch = eventStretch;
    a.eventKeep = eventKeep;
    a.eventRestore = eventRestore;
    a.eventLetGo = eventLetGo;
    a.eventsGlue = eventsGlue;
    a.clipEvents = clipEvents;
    a.clipChange = clipChange;
    a.volumeCurve = volumeCurve;
    a.fadeShape = fadeShape;
    a.volumeCurveSet = volumeCurveSet;
    a.fadeShapeSet = fadeShapeSet;
    a.eventRepeat = eventRepeat;
    fakeProcesses(a);
}

} // namespace cunductor::host
