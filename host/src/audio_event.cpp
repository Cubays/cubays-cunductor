#include "cunductor/audio_event.h"

#include <algorithm>
#include <tuple>

#include "arrange_api.h"
#include "audio_api.h"
#include "came_back.h"
#include "cunductor/song_part.h"
#include "cunductor/texts.h"
#include "internal.h"
#include "part_numbers.h"

namespace cunductor::host {

const CuAudioApi* E = nullptr;

namespace {

SessionIds g_eventIds('a');
CameBack g_events;
std::string g_missing = "Cunductor has not started";

} // namespace

uint64_t eventNow(uint64_t event)               // from the core it is g_events.first()
{
    return g_events.standing(event, [](uint64_t n) {
        CuAudioEvent c{ sizeof c };
        return E && E->eventInfo(n, &c) == CU_ARR_OK;
    });
}

namespace {

CuTrack handle(uint64_t track) { return (CuTrack)(uintptr_t)track; }

AudioEvent from(const CuAudioEvent& c)
{
    AudioEvent e;
    e.id = g_events.first(c.id);
    e.track = (uint64_t)(uintptr_t)c.track;
    e.isPart = c.kind == CU_AUDIO_PART;
    e.inPart = c.part != 0;
    e.holds = c.eventCount;
    e.start = c.startPpq, e.end = c.endPpq;
    e.startSeconds = c.startSeconds, e.endSeconds = c.endSeconds;
    e.offset = c.offsetSeconds;
    e.volume = c.gainDb;
    e.fadeIn = c.fadeInSeconds, e.fadeOut = c.fadeOutSeconds;
    e.crossedBefore = g_events.first(c.crossfadeBefore), e.crossedAfter = g_events.first(c.crossfadeAfter);
    e.pitch = c.semitones;
    e.stretch = e.isPart ? 1 : c.stretch;
    e.muted = (c.flags & CU_AUDIO_MUTED) != 0;
    e.locked = (c.flags & CU_AUDIO_LOCKED) != 0;
    e.selected = (c.flags & CU_AUDIO_SELECTED) != 0;
    e.musical = (c.flags & CU_AUDIO_MUSICAL) != 0;
    e.volumeCurve = (c.flags & CU_AUDIO_VOLUME_CURVE) != 0;
    e.name = c.nameUtf8;
    e.ownName = e.isPart || (c.flags & CU_AUDIO_OWN_NAME) != 0;
    return e;
}

std::vector<AudioEvent> list(uint64_t track, uint64_t audioPart)
{
    const CuAudioEventId part = eventNow(audioPart);
    const int n = E ? E->eventList(handle(track), part, nullptr, 0) : 0;
    if (n <= 0) return {};
    std::vector<CuAudioEvent> all((size_t)n);
    all[0].structSize = sizeof(CuAudioEvent);
    all.resize((size_t)std::clamp(E->eventList(handle(track), part, all.data(), n), 0, n));
    std::vector<AudioEvent> out;
    out.reserve(all.size());
    for (const CuAudioEvent& c : all) out.push_back(from(c));
    return out;
}

} // namespace

Outcome audioOutcome(int status)
{
    switch (status) {
    case CU_AUDIO_IN_PART: return { false, say("it is in an audio part") };
    case CU_AUDIO_MUSICAL_MODE: return { false, say("it is in Musical Mode") };
    case CU_AUDIO_NO_TEMPO: return { false, say("the file has no tempo") };
    case CU_AUDIO_SLICED: return { false, say("the file is cut into slices") };
    case CU_AUDIO_NO_OVERLAP: return { false, say("the two do not overlap") };
    case CU_AUDIO_IN_CROSSFADE: return { false, say("there is a crossfade") };
    case CU_AUDIO_STILL_THERE: return { false, say("it is in the project again") };
    case CU_ARR_OUT_OF_RANGE: return { false, say("a position or a value is outside what Cubase takes") };
    case CU_ARR_LOCKED: return { false, say("the track or the audio is locked or frozen in Cubase") };
    default: return outcome(status);
    }
}

void startAudio(const CuHost* h)
{
    E = cuGetAudioApi(h);
    g_missing.clear();
    if (!E) g_missing = "the Cubays core cannot edit audio events in this Cubase version";
    if (E && !CU_SVC_HAS_FN(CuAudioApi, E, eventStretch)) E = nullptr, g_missing = kOlderCore;
    if (!A) E = nullptr, g_missing = arrangeMissing();
}
void stopAudio()
{
    E = nullptr;
    newEventIds(0);
}
void newEventIds(uint32_t number)
{
    g_eventIds.newSession(number);
    g_events.clear();
}

std::string audioMissing() { return g_missing; }

std::vector<AudioEvent> eventsOf(uint64_t track) { return track ? list(track, 0) : std::vector<AudioEvent>(); }
std::vector<AudioEvent> eventsIn(uint64_t part) { return part ? list(0, part) : std::vector<AudioEvent>(); }

std::vector<uint64_t> selectedEvents()
{
    std::vector<CuAudioEventId> ids((size_t)std::max(0, E ? E->selectedList(nullptr, 0) : 0));
    if (!ids.empty()) ids.resize((size_t)std::clamp(E->selectedList(ids.data(), (int)ids.size()), 0, (int)ids.size()));
    std::vector<uint64_t> out;
    for (const CuAudioEventId id : ids) out.push_back(g_events.first(id));
    return out;
}

std::optional<AudioEvent> readEvent(uint64_t event)
{
    CuAudioEvent c{ sizeof c };
    return E && event && E->eventInfo(eventNow(event), &c) == CU_ARR_OK ? std::optional(from(c)) : std::nullopt;
}

Found findEvent(std::string_view id, uint64_t& event)
{
    event = g_eventIds.find(id);
    if (!event) return g_eventIds.isOld(id) ? Found::OldId : Found::UnknownId;
    return readEvent(event) ? Found::Yes : Found::Gone;
}
std::string eventId(uint64_t event) { return g_eventIds.idFor(event); }

bool isCalled(const AudioEvent& event, const std::string& name)
{
    Part named;
    named.name = event.name;            // the field is as long as that of a part
    return isCalled(named, name);
}

std::optional<AudioClip> clipOf(uint64_t event)
{
    CuAudioClip c{ sizeof c };
    if (!E || E->clipInfo(eventNow(event), &c) != CU_ARR_OK) return std::nullopt;
    return AudioClip{ c.nameUtf8, c.fileUtf8, c.lengthSeconds, c.bpm, (c.flags & CU_AUDIO_CLIP_MUSICAL) != 0, c.numerator, c.denominator, c.bars, c.beats, (c.flags & CU_AUDIO_CLIP_SLICED) != 0 };
}

std::string clipChangeMissing() { return E && CU_SVC_HAS_FN(CuAudioApi, E, clipChange) ? std::string() : kOlderCore; }

std::vector<uint64_t> eventsOfClip(uint64_t event)
{
    if (!clipChangeMissing().empty()) return {};
    const CuAudioEventId now = eventNow(event);
    std::vector<CuAudioEventId> ids((size_t)std::max(0, E->clipEvents(now, nullptr, 0)));
    if (!ids.empty()) ids.resize((size_t)std::clamp(E->clipEvents(now, ids.data(), (int)ids.size()), 0, (int)ids.size()));
    std::vector<uint64_t> out;
    for (const CuAudioEventId id : ids) out.push_back(g_events.first(id));
    return out;
}

Outcome changeClip(uint64_t event, const ClipChange& change)
{
    CuAudioClipChange c{ sizeof c };
    if (change.musical) c.fields |= CU_AUDIO_CLIP_MODE, c.musical = *change.musical;
    if (change.bpm) c.fields |= CU_AUDIO_CLIP_BPM, c.bpm = *change.bpm;
    if (change.signature) c.fields |= CU_AUDIO_CLIP_SIGNATURE, std::tie(c.numerator, c.denominator) = *change.signature;
    if (change.length) c.fields |= CU_AUDIO_CLIP_LENGTH, std::tie(c.bars, c.beats) = *change.length;
    return audioOutcome(E->clipChange(H, eventNow(event), &c));
}

std::string drawingMissing() { return E && CU_SVC_HAS_FN(CuAudioApi, E, fadeShapeSet) ? std::string() : kOlderCore; }

std::vector<CurvePoint> volumeCurveOf(uint64_t event)
{
    const CuAudioEventId now = eventNow(event);
    std::vector<CuAudioVolumePoint> points((size_t)std::max(0, drawingMissing().empty() ? E->volumeCurve(now, nullptr, 0) : 0));
    if (!points.empty()) points.resize((size_t)std::clamp(E->volumeCurve(now, points.data(), (int)points.size()), 0, (int)points.size()));
    std::vector<CurvePoint> out;
    for (const CuAudioVolumePoint& p : points) {
        CurvePoint c{ p.ppq, p.gainDb, p.flags & CU_AUDIO_POINT_CURVED ? Go::Curve : p.flags & CU_AUDIO_POINT_STEP ? Go::Step : Go::Line };
        if (c.go == Go::Curve) c.x = p.curveX, c.y = p.curveY, c.weight = p.curveWeight;
        out.push_back(c);
    }
    return out;
}
Outcome drawVolumeCurve(uint64_t event, const std::vector<CurvePoint>& points)
{
    std::vector<CuAudioVolumePoint> all;
    for (const CurvePoint& p : points) all.push_back({ p.at, p.value, p.x, p.y, p.weight, p.go == Go::Curve ? CU_AUDIO_POINT_CURVED : p.go == Go::Step ? CU_AUDIO_POINT_STEP : 0u });
    return audioOutcome(E->volumeCurveSet(H, eventNow(event), all.data(), (int)all.size()));
}

std::optional<FadeShape> fadeShapeOf(uint64_t event, bool in)
{
    if (!drawingMissing().empty()) return std::nullopt;
    const CuAudioEventId now = eventNow(event);
    const int which = in ? CU_AUDIO_FADE_IN : CU_AUDIO_FADE_OUT;
    int kind = 0;
    std::vector<CuAudioShapePoint> points((size_t)std::max(0, E->fadeShape(now, which, nullptr, nullptr, 0)));
    if (points.empty()) return std::nullopt;
    points.resize((size_t)std::clamp(E->fadeShape(now, which, &kind, points.data(), (int)points.size()), 0, (int)points.size()));
    FadeShape s{ kind == CU_AUDIO_SHAPE_LINES ? FadeShape::Way::Lines : kind == CU_AUDIO_SHAPE_SPLINE ? FadeShape::Way::Spline : kind == CU_AUDIO_SHAPE_DAMPED ? FadeShape::Way::Damped : FadeShape::Way::Other, {} };
    for (const CuAudioShapePoint& p : points) s.points.emplace_back(p.x, p.y);
    return s;
}
Outcome shapeFade(uint64_t event, bool in, const FadeShape& shape)
{
    std::vector<CuAudioShapePoint> points;
    for (const auto& [x, y] : shape.points) points.push_back({ x, y });
    const int kind = shape.way == FadeShape::Way::Spline ? CU_AUDIO_SHAPE_SPLINE : shape.way == FadeShape::Way::Damped ? CU_AUDIO_SHAPE_DAMPED : CU_AUDIO_SHAPE_LINES;
    return audioOutcome(E->fadeShapeSet(H, eventNow(event), in ? CU_AUDIO_FADE_IN : CU_AUDIO_FADE_OUT, kind, points.data(), (int)points.size()));
}

Outcome changeEvent(uint64_t event, const EventChange& change)
{
    CuAudioChange c{ sizeof c };
    const auto take = [&](const std::optional<double>& given, uint32_t field, double& to) { if (given) c.fields |= field, to = *given; };
    take(change.start, CU_AUDIO_START, c.startPpq);
    take(change.end, CU_AUDIO_END, c.endPpq);
    take(change.volume, CU_AUDIO_GAIN, c.gainDb);
    take(change.fadeIn, CU_AUDIO_FADE_IN, c.fadeIn);
    take(change.fadeOut, CU_AUDIO_FADE_OUT, c.fadeOut);
    take(change.pitch, CU_AUDIO_PITCH, c.semitones);
    if (change.muted) c.fields |= CU_AUDIO_MUTE, c.muted = *change.muted;
    if (change.name) c.fields |= CU_AUDIO_NAME, c.nameUtf8 = change.name->c_str();
    return audioOutcome(E->eventChange(H, eventNow(event), &c));
}
Outcome moveEvent(uint64_t event, double by) 
{
    const CuAudioEventId now = eventNow(event);
    return audioOutcome(E->eventsMove(H, &now, 1, by));
}
Outcome cutEvent(uint64_t event, double at, uint64_t& before, uint64_t& after) { return audioOutcome(E->eventCut(H, eventNow(event), at, &before, &after)); }
Outcome copyEvent(uint64_t event, uint64_t track, double start, uint64_t& copy) { return audioOutcome(E->eventCopy(H, eventNow(event), handle(track), start, &copy)); }
Outcome eventToTrack(uint64_t event, uint64_t track, double start, uint64_t& moved) { return audioOutcome(E->eventToTrack(H, eventNow(event), handle(track), start, &moved)); }
Outcome stretchEvent(uint64_t event, double stretch) { return audioOutcome(E->eventStretch(H, eventNow(event), CU_AUDIO_STRETCH_TO, stretch)); }
Outcome deleteEvents(const std::vector<uint64_t>& events) 
{
    std::vector<CuAudioEventId> now;
    for (const uint64_t event : events) now.push_back(eventNow(event));
    return audioOutcome(E->eventsDelete(H, now.data(), (int)now.size()));
}
Outcome glueEvents(const std::vector<uint64_t>& events, uint64_t& whole)
{
    if (!CU_SVC_HAS_FN(CuAudioApi, E, eventsGlue)) return { false, kOlderCore };
    std::vector<CuAudioEventId> now;
    for (const uint64_t event : events) now.push_back(eventNow(event));
    return audioOutcome(E->eventsGlue(H, now.data(), (int)now.size(), &whole));
}
Outcome shareEvent(uint64_t event, double start, uint64_t& copy)
{
    if (!CU_SVC_HAS_FN(CuAudioApi, E, eventRepeat)) return { false, kOlderCore };
    const std::optional<AudioEvent> from = readEvent(event);
    if (!from) return outcome(CU_ARR_GONE);
    return audioOutcome(E->eventRepeat(H, eventNow(event), 1, start - from->start, 1, &copy));
}
Outcome crossfade(uint64_t first, uint64_t second, bool on) { return audioOutcome(E->eventsCrossfade(H, eventNow(first), eventNow(second), on)); }

bool KeptEvent::can() { return E && CU_SVC_HAS_FN(CuAudioApi, E, eventLetGo); }

std::unique_ptr<KeptEvent> KeptEvent::of(uint64_t event)
{
    CuAudioKept id = 0;
    return can() && E->eventKeep(H, eventNow(event), &id) == CU_ARR_OK ? std::unique_ptr<KeptEvent>(new KeptEvent(id, event)) : nullptr;
}

KeptEvent::~KeptEvent()
{
    if (E) E->eventLetGo(H, id_);       // after stop() the core lets go by itself
}

Outcome KeptEvent::writeAgain(uint64_t track, uint64_t& event) const
{
    CuAudioEventId now = 0;
    const int status = E->eventRestore(H, id_, handle(track), &now);
    if (status == CU_ARR_FAILED) return { false, say("only Undo in Cubase brings it back (Edit > History)") };   // it would come back with another length
    if (status == CU_ARR_OK) g_events.add(event_, now);
    event = event_;
    return audioOutcome(status);
}

} // namespace cunductor::host
