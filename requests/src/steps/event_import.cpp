#include "event_import.h"

#include "cunductor/audio_file.h"
#include "cunductor/tempo.h"
#include "list.h"
#include "names.h"
#include "song_clock.h"

namespace cunductor::requests {

ThingRef importedEvent(const ThingRef& track, const std::string& file, double start, double seconds, bool open, TaskDraft& draft)
{
    const std::u8string stem = pathOf(file).stem().u8string();
    Audio::State s;
    s.track = track;
    s.import = (int)draft.step;
    s.lengthOpen = open;
    host::AudioEvent& e = s.is;
    e.name.assign(stem.begin(), stem.end());
    e.start = start;
    e.startSeconds = secondsAt(start, draft).value_or(0);
    e.endSeconds = e.startSeconds + seconds;
    e.end = placeAt(e.endSeconds, draft).value_or(start + seconds);
    const ThingRef t = newEvent(std::move(s), draft);
    t->audio->clip.name = t->name;
    t->audio->clip.file = file;
    t->audio->clip.seconds = seconds;
    track->events.push_back(t);
    return t;
}

std::string lengthOpen(const Audio::State& s)
{
    return s.lengthOpen ? "How long this audio is in the project is known only once it is imported: Cubase may stretch it to the tempo. Give its audio.import \"musical_mode\": false, or do this in a second task." : std::string();
}

void settle(const std::vector<ThingRef>& events, Thing& imported, const host::AudioEvent& now)
{
    const int step = (int)imported.step;
    const std::optional<host::AudioClip> clip = host::clipOf(now.id);
    for (const ThingRef& t : events)
        for (Audio::State& s : t->audio->states) {
            if (s.import != step) continue;
            if (clip && !t->audio->last().is.isPart) t->audio->clip = *clip;
            host::AudioEvent& e = s.is;
            if (!e.ownName) e.name = now.name, e.ownName = now.ownName;
            if (!s.lengthOpen) continue;
            e.musical = now.musical;
            e.stretch = now.stretch, e.offset = now.offset;
            if (now.musical) e.end = e.start + now.end - now.start, e.endSeconds = host::secondsAt(e.end).value_or(e.startSeconds + now.seconds());
            else e.endSeconds = e.startSeconds + now.seconds(), e.end = host::placeAt(e.endSeconds).value_or(e.end);
        }
}

} // namespace cunductor::requests
