// The audio events of a track, and the audio parts, which hold events of their own. UI thread. The changes only within an edit, see
// song.h; one that Cubase refuses takes the whole edit back.
#pragma once
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "cunductor/curve.h"
#include "cunductor/parameter.h"
#include "cunductor/song.h"

namespace cunductor::host {

std::string audioMissing();                         // "" = audio events can be read and edited here, else why not

constexpr double kSilence = -255;                   // dB: the volume -oo

struct AudioEvent {
    uint64_t id = 0, track = 0;
    bool isPart = false;                            // an audio part: it has only a place, a name and a mute
    int holds = 0;                                  // ... and so many events
    double start = 0, end = 0;                      // the length is a time: in quarter notes it is another one at another tempo
    double startSeconds = 0, endSeconds = 0;
    double offset = 0;                              // seconds from the start of the clip, stretched as the event is
    double volume = 0;                              // dB
    double fadeIn = 0, fadeOut = 0;                 // seconds
    uint64_t crossedBefore = 0, crossedAfter = 0;   // what it is crossfaded with, 0 = nothing
    double pitch = 0;                               // semitones
    double stretch = 1;                             // 2 = twice as long as in the clip
    bool muted = false, locked = false, selected = false;
    bool musical = false;                           // its clip is in Musical Mode: Cubase stretches it to the tempo by itself
    bool volumeCurve = false;                       // one is drawn in it, on top of `volume`
    bool inPart = false;                            // it is in an audio part
    std::string name;
    bool ownName = false;                           // else it is called as its clip

    double seconds() const { return endSeconds - startSeconds; }
    bool keepsBeats() const { return musical || isPart; }       // of its length, at another tempo; an audio part on a track with linear time base does not
};
std::vector<AudioEvent> eventsOf(uint64_t track);   // from the left; none on a track that is no audio track
std::vector<AudioEvent> eventsIn(uint64_t part);    // of an audio part: they can only be read
std::vector<uint64_t> selectedEvents();             // by him, in the project window
std::optional<AudioEvent> readEvent(uint64_t event);        // none = it is not in the project
Found findEvent(std::string_view id, uint64_t& event);
std::string eventId(uint64_t event);
bool isCalled(const AudioEvent& event, const std::string& name);    // AudioEvent::name can be the beginning of a very long one

struct AudioClip {
    std::string name;
    std::string file;                               // the whole path, "" = Cubase does not say
    double seconds = 0;                             // unstretched
    double bpm = 0;                                 // what Cubase takes for its tempo, 0 = nothing
    bool musical = false;                           // see AudioEvent; Cubase 16 calls it Follow Tempo
    int beatsInBar = 0, unit = 0;                   // its time signature, 0 = Cubase does not say
    int bars = 0, beats = 0;                        // the length of the whole of it, counted so
    bool sliced = false;                            // cut into slices: it cannot follow the tempo
};
std::optional<AudioClip> clipOf(uint64_t event);    // none for an audio part

// The clip itself, and with it every event that shows it, on all tracks and in audio parts.
struct ClipChange {                                 // what is not given stays
    std::optional<bool> musical;
    std::optional<double> bpm;
    std::optional<std::pair<int, int>> signature;   // beats in a bar, unit
    std::optional<std::pair<int, int>> length;      // bars and beats; this sets the tempo too
};
std::string clipChangeMissing();                    // "" = it can be done here, else why not
std::vector<uint64_t> eventsOfClip(uint64_t event); // that show the same one, itself among them
Outcome changeClip(uint64_t event, const ClipChange& change);

// What is drawn in an event. Not in an audio part.
std::string drawingMissing();                       // "" = it can be read and drawn here, else why not
std::vector<CurvePoint> volumeCurveOf(uint64_t event);      // `value` in dB, -60 the lowest; empty = none
Outcome drawVolumeCurve(uint64_t event, const std::vector<CurvePoint>& points);     // instead of the one there; empty = none
struct FadeShape {
    enum class Way { Other, Lines, Spline, Damped } way = Way::Lines;      // through the points
    std::vector<std::pair<double, double>> points;  // from 0 to 1 of the length, and 0 = silent to 1 = the full volume
};
std::optional<FadeShape> fadeShapeOf(uint64_t event, bool in);      // none = no fade there
Outcome shapeFade(uint64_t event, bool in, const FadeShape& shape);

struct EventChange {                                // what is not given stays
    std::optional<double> start, end;               // the sound stays where it is in the project
    std::optional<double> volume, fadeIn, fadeOut, pitch;
    std::optional<bool> muted;
    std::optional<std::string> name;                // "" = none of its own
};
Outcome changeEvent(uint64_t event, const EventChange& change);
Outcome moveEvent(uint64_t event, double by);
Outcome cutEvent(uint64_t event, double at, uint64_t& before, uint64_t& after);        // both are new ones
Outcome copyEvent(uint64_t event, uint64_t track, double start, uint64_t& copy);       // without a crossfade
Outcome eventToTrack(uint64_t event, uint64_t track, double start, uint64_t& moved);   // it is a new one there
Outcome stretchEvent(uint64_t event, double stretch);                                  // see AudioEvent::stretch
Outcome deleteEvents(const std::vector<uint64_t>& events);
// The two halves of a cut are one event again, anything else becomes an audio part. It is a new one.
Outcome glueEvents(const std::vector<uint64_t>& events, uint64_t& whole);
// An audio part again on its track, any place behind it: a change in one of the two shows in the other.
Outcome shareEvent(uint64_t event, double start, uint64_t& copy);
Outcome crossfade(uint64_t first, uint64_t second, bool on);

// A copy of an event or an audio part from before it is cut or deleted, see KeptPart.
class KeptEvent {
public:
    static bool can();
    static std::unique_ptr<KeptEvent> of(uint64_t event);

    ~KeptEvent();
    KeptEvent(const KeptEvent&) = delete;
    KeptEvent& operator=(const KeptEvent&) = delete;

    // Where it was in time, without its crossfades. It goes by the number it had. Not while the one it was kept from is in the project.
    Outcome writeAgain(uint64_t track, uint64_t& event) const;

private:
    KeptEvent(uint64_t id, uint64_t event) : id_(id), event_(event) {}
    const uint64_t id_, event_;
};

} // namespace cunductor::host
