#include "event_pieces.h"

#include <algorithm>
#include <cmath>

namespace cunductor::requests {
namespace {

bool near(double a, double b) { return std::fabs(a - b) < 1e-3; }

// Where the event was when it was last known.
const host::AudioEvent& whole(const Thing& event) { return event.audio->states[event.audio->at].is; }

unsigned fieldsOf(const host::AudioEvent& piece, const host::AudioEvent& of, unsigned fields)
{
    if (!near(piece.startSeconds, of.startSeconds)) fields &= ~kFadeIn;
    if (!near(piece.endSeconds, of.endSeconds)) fields &= ~kFadeOut;
    return fields;
}

} // namespace

std::vector<host::AudioEvent> piecesOf(Thing& event)
{
    if (!atHand(event) || host::readEvent(event.handle) || deletedByUs(event)) return {};
    const Audio::State& s = event.audio->states[event.audio->at];
    if (!atHand(*s.track)) return {};
    std::vector<host::AudioEvent> all;
    for (const host::AudioEvent& e : host::eventsOf(s.track->handle)) {
        if (e.isPart != s.is.isPart || e.startSeconds < s.is.startSeconds - 1e-3 || e.endSeconds > s.is.endSeconds + 1e-3) continue;
        if (e.seconds() > s.is.seconds() - 1e-3) continue;             // another one in the same place
        if (e.isPart) {
            if (host::isCalled(e, s.is.name)) all.push_back(e);
            continue;
        }
        if (!near(e.stretch, s.is.stretch) || !near(e.startSeconds - e.offset, s.is.startSeconds - s.is.offset)) continue;
        const std::optional<host::AudioClip> clip = host::clipOf(e.id);
        if (clip && clip->file == event.audio->clip.file) all.push_back(e);
    }
    return all;
}

OldAndNew::Now piecesNow(const Thing& event, const std::vector<host::AudioEvent>& pieces, unsigned fields, int step)
{
    using Now = OldAndNew::Now;
    Now now = pieces.empty() ? Now::Gone : Now::Old;
    for (const host::AudioEvent& p : pieces) {
        const unsigned its = fieldsOf(p, whole(event), fields);
        if (!its || isAsIn(event, p, its, step, false)) continue;
        if (!isAsIn(event, p, its, step, true)) return Now::Other;
        now = Now::New;
    }
    return now;
}

host::Outcome changePieces(const Thing& event, const std::vector<host::AudioEvent>& pieces, const Audio::State& to, unsigned fields)
{
    for (const host::AudioEvent& p : pieces) {
        const unsigned its = fieldsOf(p, whole(event), fields);
        host::EventChange c;
        if (its & kVolume) c.volume = to.is.volume;
        if (its & kPitch) c.pitch = to.is.pitch;
        if (its & kMute) c.muted = to.is.muted;
        if (its & kName) c.name = to.is.ownName ? to.is.name : std::string();
        if ((its & kFadeIn) && !p.crossedBefore) c.fadeIn = std::min(to.is.fadeIn, p.seconds());
        if ((its & kFadeOut) && !p.crossedAfter) c.fadeOut = std::min(to.is.fadeOut, p.seconds() - c.fadeIn.value_or(p.fadeIn));
        if (!(c.volume || c.pitch || c.muted || c.name || c.fadeIn || c.fadeOut)) continue;
        if (const host::Outcome o = host::changeEvent(p.id, c); !o.ok) return o;
    }
    return { true };
}

} // namespace cunductor::requests
