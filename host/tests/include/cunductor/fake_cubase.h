// A made-up Cubase behind the real host piece: the core's tables over a few plain structs, for the tests of every piece that
// goes through host. One at a time. Its rules are those of the service headers, as far as Cunductor depends on them.
#pragma once
#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "cunductor/meters.h"
#include "cunductor/pattern.h"
#include "cunductor/routing.h"
#include "cunductor/unseen.h"

namespace cunductor::host {

class FakeCubase {
public:
    // CuTrackType, and one CuArrStatus for `refuse`: outside host nobody sees the core's headers.
    static const int kAudio, kMidi, kInstrument, kSampler, kGroup, kFx, kVca, kFolder, kLocked;

    struct Note {
        double start, length;
        int pitch, velocity, channel;
        bool selected = false;
        std::map<std::pair<int, int>, std::vector<std::pair<double, double>>> curves;       // by CuExprKey: place in the note, value
        double release = 0;
        std::set<std::string> marks;        // articulations of its own, by the name in the map
        bool operator==(const Note&) const = default;
    };
    struct Direction {                      // CuExprDirection
        double at;
        std::string name;                   // "" = the group ends here
        int group = 0;
        bool operator==(const Direction&) const = default;
    };
    struct Articulation {
        std::string name, text;
        int group = 0;
        bool direction = false;
        std::string groupName;
    };
    struct ExpressionMap {
        std::string name;
        std::vector<Articulation> articulations;
        int keys = 24;                      // the first of its remote keys and key switches
    };
    struct Offered {                        // CuExprInfo of an instrument
        int number;
        std::string name, unit;
        uint32_t flags = 0;
        int steps = 0;
    };
    struct Controller {                     // CuArrController: CU_ARR_CTL_*, `value` the exact one
        double at, value;
        int kind = 1, number = 0, channel = 0;
        uint32_t flags = 0;
        float x = 0.5f, y = 0.5f, weight = 1;
        bool operator==(const Controller&) const = default;
    };
    struct Point {                          // CuAutoPoint
        double at, value;
        uint32_t flags = 0;
        float x = 0.5f, y = 0.5f, weight = 1;
        bool operator==(const Point&) const = default;
    };
    struct Curve {                          // of the channel of a track, or of a parameter of a plug-in on it
        int kind = 1;                       // CuAutoKind
        uint64_t device = 0;                // the plug-in of a parameter
        int number = 0;                     // of a send
        unsigned param = 0;
        std::vector<Point> points;
        bool muted = false;
        double before = 0;                  // the value when it got its first points: Undo of those puts it there again
    };
    struct Part {
        double start, end;
        std::string name;
        bool locked = false;
        std::map<uint64_t, Note> notes;
        Answer more = Answer::No;           // controllers and the like
        Copies copies{ Answer::No, 1 };
        bool muted = false, selected = false;
        std::vector<Controller> controllers;
        int expression = 0;                 // notes with note expression
        std::string inside;                 // whatever else he can do in it: only the print shows it
        std::vector<Direction> directions;
        uint64_t same = 0;                  // the shared copies of one part have the same number here, and the same notes
        bool operator==(const Part&) const = default;
    };
    struct Audio {                          // CuAudioEvent: an audio event, or a part with events in it
        double start, end;
        std::string name;                   // its own; "" = that of the file
        std::string file;
        double clip = 0;                    // seconds of the file
        double offset = 0;                  // seconds, as the next ones
        double fadeIn = 0, fadeOut = 0;
        double volume = 0, pitch = 0, stretch = 1;
        double bpm = 0;                     // of the clip, as the next ones; one clip: every one of the same file
        int beatsInBar = 0, unit = 0;
        bool sliced = false;
        uint64_t before = 0, after = 0;     // crossfaded with
        bool locked = false, muted = false, selected = false, musical = false, curve = false;
        struct Point {                      // CuAudioVolumePoint
            double at, db;
            float x, y, weight;
            uint32_t flags;
            bool operator==(const Point&) const = default;
        };
        std::vector<Point> drawn;           // its volume curve
        std::vector<std::pair<double, double>> shapes[2];   // of the fade in and out; empty = a straight line
        int ways[2] = { 1, 1 };             // CU_AUDIO_SHAPE_*
        struct Process {                    // CuAudioProcess
            int kind, mode = 0;
            double value = 0;
            std::string algorithm, name;
            std::vector<std::pair<double, double>> points;
            uint32_t flags = 0;
            bool operator==(const Process&) const = default;
        };
        std::vector<Process> processes;
        uint64_t version = 0;               // of the clip: those of one file and one version show the same
        bool part = false;
        std::map<uint64_t, Audio> inside;
        bool operator==(const Audio&) const = default;
    };
    struct KeptAudio {                      // CuAudioKept
        Audio is;
        std::vector<uint64_t> ids;          // of the one it was kept from, and of those that were written from it
    };
    struct Version {
        std::string name;
        int id;
        std::map<uint64_t, Part> parts;     // while it is not the active one
        std::map<uint64_t, Audio> audio;
        std::string events;
    };
    struct Sampler {                        // of a Sampler Track: goes along with it in every row
        std::string file;                   // "" = no sound yet
        bool missing = false, drawn = false;
        double seconds = 2;
        std::map<int, double> values;       // CuSamplerControl; what is not in it is as on a new sound
        double attack = 0, decay = 0.25, sustain = 1, release = 0.2;
        int bends = 0;                      // what else he does to its sound: only the state shows it
    };
    struct Track {
        uint64_t handle;
        int type;                           // CuTrackType
        std::string name;
        bool locked = false;
        bool linear = false;                // its time base: what lies on it keeps its seconds with another tempo, else its quarter notes
        std::map<uint64_t, Part> parts;
        std::map<uint64_t, Audio> audio;    // its events and audio parts
        std::vector<std::string> inserts;
        Answer more = Answer::No;           // automation, sends, EQ and the like
        std::string moreAt = "channel/SendFolder/Slot[0]/Volume/Value";
        uint64_t channel = 0;               // stays the same while the project is open, the handle only while it is active
        uint64_t madeIn = 0;                // FakeCubase::visit: only then trackContent answers
        int color = -1;                     // in the palette "Red", "Green", "Blue"; -1 = none of its own, -2 = one that is not in it
        std::vector<Version> versions;      // empty = it has only what is in `parts`
        size_t version = 0;                 // the active one
        std::vector<Curve> curves;
        std::string events;                 // what else lies on the active one, as pattern events: only the print shows it
        uint64_t folder = 0;                // the handle of the one it lies in; that one comes before it
        bool hidden = false, closed = false, selected = false;
        bool stack = false;                 // a folder that is an instrument stack: it has parts, for the instrument tracks in it
        bool layerOff = false;              // its stack does not play it now
        bool system = false;                // of the folder with the inputs and outputs
        bool disabled = false;
        int number = 0;                     // what Cubase shows in front of it
        bool upper = false;                 // of one on the top level: in the upper part of the divided list
        std::string map;                    // its expression map, "" = none
        int follow = 0;                     // CuGlbFollow: other chords give its notes other pitches
        std::optional<Sampler> sampler = std::nullopt;
        std::vector<PatternEvent> patternEvents = {};
        std::vector<Pattern> patterns = {};
    };
    struct Channel {
        bool midi = false, vca = false;
        double volume = 0, pan = 0;
        bool mute = false, solo = false;
        int holds = 1;                      // CuMixAutomation.holds
        bool write = false, twoPans = false;
        bool noPan = false;                 // a new instrument track, until its first instrument
        int width = 2;                      // channels of an audio track
        std::vector<Send> sends = std::vector<Send>(8, Send{ false, false, -255, 6.02, "", {} });       // its `text` is made when it is read
        Destination output{ Destination::Kind::Output, "Stereo Out", 1, 0 };
        uint32_t midiPort = 0;              // of a MIDI or instrument track, an id of FakeCubase::midiOutputs
        int midiChannel = 1;                // 0 = any
    };
    struct Link {                           // moves the others along when one of its members changes
        unsigned which;                     // CU_MIX_*
        std::vector<uint64_t> tracks;
        uint64_t leader = 0;                // only when this one changes: a VCA fader, a group with sources
    };
    struct TempoPoint {                     // CuGlbTempoPoint
        double at, bpm;
        bool ramp = false;
    };
    struct Marker {
        double start, end;                  // the same for a position marker
        int number;
        std::string name;
        bool selected = false;
    };
    struct Chord {
        double at;
        int root, bass;
        unsigned notes;                     // CuGlbChord
    };
    struct Section {
        double start, end;
        std::string name;
    };
    struct Chain {
        std::string name;
        bool active;
        std::vector<int> plays;             // places in `sections`
    };
    struct Whole {                          // what holds for the whole song, see the members of these names below
        double bpm = 120;
        bool fixedTempo = true;
        std::vector<TempoPoint> tempo = { { 0, 120 } };
        std::map<int, std::pair<int, int>> signatures = { { 1, { 4, 4 } } };
        std::vector<Marker> markers;
        std::vector<Chord> chords;
        std::vector<Section> sections;
        std::vector<Chain> chains;
    };
    struct Row {
        std::string title;
        uint64_t id;
        std::vector<Track> before, after;
        std::function<void(bool undo)> play;    // of a row that is not about tracks: what its Undo and Redo do
        bool ours = false;
        int second = 3600;                  // of the day
        uint64_t named = 0;                 // by the history service, which knows it again after a project switch
        std::optional<Whole> wholeBefore = std::nullopt, wholeAfter = std::nullopt;
    };
    struct MixMove {                        // CuHistMixChange
        uint64_t device, channel;
        unsigned tag;
        std::string deviceName, name;
        double old = 0, now = 0;
        std::string oldText, nowText;
        bool value = true, parameter = false;
    };
    struct MixRow {                         // of the MixConsole History
        uint64_t id;
        std::string title;
        std::vector<MixMove> moves;
        int second;
        uint64_t state = 1;
    };

    bool noModulation = false;              // ... nor for this
    bool noSampler = false;                 // the core has no service for it, from the next start of the host piece on
    std::string notTaken;                   // a file the Sampler Track does not take in: the audio is paused
    int notTakenTimes = -1;                 // ... so often, -1 = for ever
    double sampler(uint64_t track, int control);                // what a control of it is

    std::vector<std::string> sideChains;                // side-chain inputs of plug-ins nothing else is known about; those of `devices` come after them
    int sideChainBus = 0;                               // the number they have now
    std::map<uint64_t, Destination::Kind> busKind;     // of a group or an FX track, where Cubase says another one
    // Of a folder with a group channel: what is moved into it plays there, and to Stereo Out when it leaves, also with Undo.
    std::map<uint64_t, Destination> folderBus;

    struct Param {                          // of the EQ, the Pre section or a module of the channel strip
        unsigned id;
        std::string name, unit;
        double min, max, now;               // as it says it: Hz, dB, the step
        std::vector<std::string> choices = {};
        std::string key = {};               // Cubase's own name for it
        bool automates = true, hidden = false, bypass = false;
        bool noted = true;                  // in the MixConsole History
        std::string behind = {};            // the number in its text
        bool steep = false;                 // Hz, spread as they are heard

        double plain(double norm) const;
        double norm(double plain) const;
        std::string text(double norm) const;
    };
    struct Installed {
        std::string identity, name, maker, category;
        bool instrument = false, off = false;
        bool writes = false;                // automation Write is on from the start
        bool breaks = false;                // Cubase takes the old one out and cannot start it
        std::string starts = "init";        // the settings it begins with
        enum class Takes { All, Nothing, Fails, OwnWay } takes = Takes::All;    // of settings it is given; Fails: and it says so; OwnWay: it writes them a little different
        std::function<void(std::string&)> converts;     // ... or in this way
        bool sideChain = false;             // it has a side-chain input
        int strip = 0;                      // of a module of the channel strip: its place, see strip.h
        std::vector<Param> params = {};
    };
    struct Device {                         // the instrument of a track, or an insert
        uint64_t id;                        // stays the same while the project is open
        std::string name;
        uint64_t channel;                   // Track::channel
        std::string param;                  // its one parameter, kParam
        double value = 0;
        int generation = 1;
        int slot = -1;                      // from 0, -1 = the instrument
        std::string identity;
        bool on = true, bypassed = false, missing = false, automated = false;
        uint32_t hangs = 0;                 // further CU_CHAIN_SLOT_* of what hangs on it
        std::string state = "init", preset; // its settings
        bool silent = false;                // it does not give them
        bool reads = false, writes = false; // its automation switches
        std::vector<Param> params = {};     // instead of the one parameter
        int sideBus = 0;                    // Cubase's number for its side-chain input, another one each time it is loaded; 0 = it has none
        bool sideOn = false;
    };
    static constexpr unsigned kParam = 7;
    struct Moves {                          // of a modulator, a CuModulation
        enum { kParameter = 1, kVolume, kPan, kSendLevel, kOther };
        uint64_t modulator;
        int kind;
        uint64_t device;
        uint32_t number = 0;
        double depth = 0;
        bool bothWays = true, on = true;
    };
    struct His {                            // what he points at; the selection of parts, notes and audio is with them
        std::pair<double, double> range, editorRange;       // the same number twice = none
        std::vector<uint64_t> rangeTracks;
        std::vector<uint64_t> editedParts;  // the active one first
        int audioLooks = 0;                 // each one walks along the whole track
        bool rangeFails = false, audioGone = false;         // the core cannot say; an event goes between the list and the look at it
    };
    struct Project {                        // one that is open and not active
        uint64_t key;
        std::string name;
        std::vector<Track> tracks;
        std::map<uint64_t, Channel> channels;
        std::vector<Link> links;
        std::vector<Row> rows, undone;
        std::vector<Device> devices;
        std::vector<MixRow> mixRows, mixUndone;
        Whole whole = {};
        std::vector<Device> strips;
    };

    FakeCubase();                           // starts the host piece
    ~FakeCubase();
    FakeCubase(const FakeCubase&) = delete;
    FakeCubase& operator=(const FakeCubase&) = delete;

    uint64_t addTrack(int type, const std::string& name);       // as if it had been there for long
    uint64_t addPart(uint64_t track, double start, double end, const std::string& name);
    uint64_t addAudio(uint64_t track, double start, double end, const std::string& file);      // all of the file
    uint64_t addAudioPart(uint64_t track, double start, double end, const std::string& name);  // with one event in it
    uint64_t addInstrument(uint64_t track, const std::string& name, double value);
    // Also into the list of what is installed.
    uint64_t addInsert(uint64_t track, int slot, const std::string& name);
    Device* device(uint64_t track, int slot = -1);
    // Of the channel strip, the EQ and the Pre section, by strip.h; a value by the name of its parameter, in Hz, dB or steps.
    Device* strip(uint64_t track, int slot);
    uint64_t addModule(uint64_t track, const std::string& name);
    double plain(uint64_t track, int slot, const std::string& param);
    void setPlain(uint64_t track, int slot, const std::string& param, double to);
    uint64_t addNote(uint64_t part, const Note& n);
    Track* track(uint64_t handle);
    Track* track(const std::string& name);
    Part* part(uint64_t id);
    Audio* audio(uint64_t id);              // on a track, not in a part
    Curve* curve(uint64_t track, int kind);                     // none = it has none of that kind
    Channel& channel(uint64_t handle) { return channels[channelOf(handle)]; }
    uint64_t channelOf(uint64_t handle);    // of a track; else the number itself

    void turn();                            // the next UI turn: what is automated stands where its curve is at the cursor then

    // Each of them calls what listens for a project switch. The track list of the next project comes a turn later.
    uint64_t openProject(const std::string& name);              // its key
    void leaveProject();                    // none is active: the pause before the next one
    void switchTo(uint64_t key);
    void closeProject();                    // the active one
    uint64_t reopen(uint64_t key);          // closed and opened again, as File > Revert does it: another key

    // His own hands: an edit of his is a row like any other.
    void edit(const std::string& title, void (*change)(FakeCubase&));
    std::pair<uint64_t, uint64_t> split(uint64_t audio, double at);         // both halves have new ids; for edit()
    std::pair<uint64_t, uint64_t> splitPart(uint64_t part, double at);      // the same of a part
    void undo();
    void redo();

    std::vector<Track> tracks;
    std::map<uint64_t, Channel> channels;   // by Track::channel; the links too
    std::vector<Link> links;
    std::vector<Row> rows, undone;          // the newest last
    int dialogAfter = 0;                    // so many rows of an Undo through his, and one is open; 0 = none
    void add(const std::string& title, std::function<void(bool undo)> play, bool ours);
    std::vector<Device> devices;
    std::vector<Moves> modulated;           // by all the modulators; a modulator itself is among `strips`
    std::map<std::pair<uint64_t, int>, Moves> quick;     // the Quick Controls that point to something, by channel or plug-in and number; of Moves only what is moved
    std::map<uint64_t, Device> hearing;     // the plug-ins that are listened to, as they were when that began
    std::vector<std::pair<uint64_t, uint32_t>> touched;     // controls he has taken since: plug-in, parameter
    bool noQuickControls = false;
    std::vector<Device> strips;             // what the channel strips hold; the EQ and the Pre section of a channel from when somebody looked
    // The MixConsole History, the newest last. The row is there at once here: Cubase needs `noting` for it.
    std::vector<MixRow> mixRows, mixUndone;
    bool mixApart = true;                   // the next change does not join the newest row
    int clock = 3600;                       // the second of the day
    bool mixerHistoryRuns = false;          // the core's service was asked for
    bool noHistory = false, historyFails = false;       // the first from the next start of the host piece on
    void moved(std::vector<MixMove> moves);
    void fader(uint64_t track, double db);  // his own hand
    void undoMix();
    std::vector<Installed> installed;
    std::set<std::string> readOn;           // whose automation Read is on; in no history
    std::vector<std::pair<uint64_t, Curve>> backSoon;       // curves whose first points were undone: their values follow a turn later
    int noting = 0;                         // so many turns until Cubase has noted a change in the MixConsole History
    bool notingSlot = false;                // ... and that one is of a slot, a send or an output: no value may meet it
    int popup = 0;                          // so many writes of the chain are answered with "busy"
    int loads = 0;                          // plug-ins loaded
    bool mixed = false;                     // a change of a slot or a value came before Cubase had noted the one before
    His his;
    std::string name = "Song";
    std::string folder = "C:/Music/Folder";     // of the project
    uint64_t key = 1;                       // 0 = none is active
    bool filed = false;                     // each project has a file of its name; else none was ever saved
    std::vector<Project> away;
    int projectAnswer = 0;                  // a CuProjectResult for key and activation instead of the real answer
    bool saving = false, noProjectService = false;      // the second from the next start of the host piece on
    static const int kBusy, kUnavailable;   // for projectAnswer
    std::function<void()> closeWindows;     // the core closes the mods' windows before it tells
    // What holds for the whole song. An edit and its Undo go through it as through the tracks.
    std::map<int, std::pair<int, int>> signatures = { { 1, { 4, 4 } } };      // from bar on
    double bpm = 120;                       // while the Tempo track is off
    bool fixedTempo = true;                 // it is off
    std::vector<TempoPoint> tempo = { { 0, 120 } };             // of the Tempo track, from the left as all of these
    std::vector<Marker> markers;            // of the Marker track
    std::vector<Chord> chords;
    std::vector<Section> sections;
    std::vector<Chain> chains;
    bool arrangerOn = false;
    bool chordsLocked = false;              // the Chord track
    bool noGlobal = false;                  // from the next start of the host piece on
    bool followsLoosely = false;            // when the old chords are there again, the tracks that follow have still other notes
    double bpmAt(double ppq) const;
    double secondsAt(double ppq) const;
    double placeAt(double seconds) const;
    int bars = 100;                         // of the project
    double cut = 0;                         // so much of its last bar is behind its end
    bool busy = false, recording = false, playing = false, noServices = false;
    bool typing = false;                    // a text field is open, for example the name of a track
    bool versions = false;                  // a track has track versions: then the core cannot count shared copies while an edit is open
    bool holdsInPart = false;               // a note or a controller written outside its part is moved into it, silently
    int refuse = 0;                         // the next editing call answers this CuArrStatus
    bool stuck = false;                     // an edit cannot be taken back
    bool colorHidden = false;               // a colour is taken and does not show
    bool contentFails = false;              // partContent and trackContent refuse to answer
    std::map<uint64_t, Part> kept;          // copies of parts that are in no project
    bool noExpression = false;              // the service is not there, from the next start of the host piece on
    bool noPatterns = false;                // the same of the service for patterns
    std::vector<Offered> offered = { { 0, "Volume", "dB" }, { 1, "Pan", "", 1 }, { 2, "Tuning", "", 1 }, { 5, "Brightness", "%" }, { 6, "Once", "", 2 } };     // by every instrument
    std::vector<ExpressionMap> maps;        // of the project
    std::map<std::string, ExpressionMap> mapFiles;      // by the path
    std::map<uint64_t, KeptAudio> keptAudio;
    bool otherTimeBase = false;             // the tracks count as they did not when the audio was kept, and its length would be another one
    bool noTime = false;                    // the service for bars is not there, from the next start of the host piece on
    bool noAudio = false, noKeep = false;   // the audio service, or its last three functions, are not there, from the next start of the host piece on
    bool oldArrange = false;                // ... or are not there, from the next start of the host piece on
    int contentsAsked = 0;                  // a call writes the whole object out
    int writes = 0;                         // of the mixer
    std::map<std::string, int> asked;       // how often each function was called that reads tracks and what is on them
    int askedApart = 0;                     // of them: outside readTogether
    bool together = false;
    std::chrono::milliseconds spent{ 0 };   // the clock of slice.h: only this moves it, not a busy computer
    std::string log;
    uint64_t visit = 1;                     // of a project: projectId and activation

    // of the open edit
    bool open = false;
    int refused = 0;
    bool nothingEdited = false;             // the only call of it found nothing to do: no row
    int refusedAt = -1;                     // which of the things that call named
    std::vector<Track> before;
    Whole wholeBefore;
    Whole whole() const;
    void become(const Whole& w);

    bool sees(uint64_t track) const;        // the project window has a row for it
    bool isUpper(uint64_t track) const;     // ... in the upper part of the divided list

    // what the Track List and the mixer know: from the last turn
    std::vector<Track> listed;
    bool loading = false;                   // the project is being opened: it has no tracks yet, not even its own folder of inputs and outputs
    bool noTree = false;                    // the core cannot tell of all tracks now, only of those in the list
    int listLate = 0, listBehind = 0;       // so many turns until a new name or order is in it, and how many have passed
    std::vector<std::pair<uint64_t, double>> late;      // volumes a VCA fader still has to move

    // Cubase counts tracks and plug-ins, what is in a project (parts, notes, events) and what it has kept apart, so these numbers meet.
    uint64_t next = 100, nextObject = 100, nextKept = 100;

    // The song service. What it plays is only what a test makes of `playing` and `cursor`.
    struct Render {
        double start, end;
        std::vector<uint64_t> tracks;       // empty = the whole mix
        std::string file;
    };
    bool noSong = false;                    // from the next start of the host piece on
    bool cycle = false;
    bool deaf = false;                      // play() does nothing
    double cursor = 0, left = 0, right = 0;
    std::function<void()> job;              // an import or a render that runs
    int jobTurns = 1, jobLeft = 0, jobFails = 0, renderRefused = 0;     // the last two: a CuSongStatus, once
    uint32_t jobs = 0;
    int processes = 0;                      // jobs of Direct Offline Processing, as jobFails with a CuArrStatus
    bool importUnsure = false;             // he added an audio track at the same moment
    std::vector<uint64_t> alsoHeard;       // of a render of named tracks
    std::vector<std::string> importInserts; // what his default settings put on a new audio track
    double importedAt = -1;
    int importTempo = 0;                    // CuSongImportTempo of the last import
    std::string importCopies;               // where his preferences have the next file copied to; "" = it is used where it lies
    int importBeats = 0;                    // what the next file says it has: it follows the tempo when nothing else is asked; 0 = nothing
    double renderLevel = 0.5;
    std::vector<Render> renders;
    // The export of single channels, a job like the two above; jobFails is a CuMixdownStatus there. Each file is a tenth of a second long.
    struct Export {
        std::vector<uint64_t> channels;
        double start, end, tail;
        int bits, sampleRate, effects;
        std::string folder;
    };
    bool noMixdown = false;                 // from the next start of the host piece on
    int exportRefused = 0;                  // a CuMixdownStatus, once
    std::string exportWhy;                  // what goes with it, or with jobFails
    std::vector<Export> exports;

    // What the output list of every MIDI track offers: the first is "Not Connected".
    std::vector<std::pair<uint32_t, std::string>> midiOutputs = { { 0, "" }, { 1, "Keyboard DAW" }, { 48, "01. Current - MIDI Input" }, { 50, "02. Serum 2 - Event Input" } };
    // The meters: what a channel has shown, put there by the test, and what is watched.
    struct Meter { double highest = -255; std::vector<Over> overs; int dropped = 0; bool beforeFader = false; };
    std::map<uint64_t, Meter> meters;
    std::vector<uint64_t> watched;
    int watchState = 0;                     // CuMeterWatchState; 0 = none yet
    double watchLimit = 0;
    bool secondOutput = false;              // channel 2 is "Stereo Out 2"
    bool noMeters = false;                  // the service is not there, from the next start of the host piece on
    std::vector<std::string> servicesAsked; // by name, in this order
    bool noStrip = false;                   // the EQ, the channel strip and side-chains are not there, from the next start of the host piece on
    bool noMoves = false;                   // ... moving inserts and MIDI outputs are not there, from the next start of the host piece on
    // The view service. Parts and notes say themselves whether they are selected.
    std::vector<uint64_t> chosenTracks;

    // Its own commands. One runs from the next turn on, and is over the turn after that, or once `dialog` is closed.
    struct Command {
        std::string category, name, categoryShown, shown, keys;
        std::function<int()> does = [] { return 1; };       // 1 = taken, 0 = nothing takes it, -1 = it does not run now
        std::vector<std::string> steps = {};                // of a macro: "Edit/Duplicate"
        bool can = true;
        int late = 0;                                       // it computes first: so many turns until `does`
    };
    void addCommand(Command c) { commands.push_back(std::move(c)); }
    void commandTurn();
    std::vector<Command> commands;
    std::string front = "Project";          // the title of the window in front
    bool noCommands = false;                // the service is not there, from the next start of the host piece on
    std::string dialog;                     // its title, while a command waits for him
    std::string window;                     // ... of another one that a command has opened
    std::vector<std::string> ran;           // "Edit/Duplicate"
    struct {
        uint64_t id = 0;
        std::string what;
        int state = 2, answer = 0;          // CuCmdRunState, CuCmdAnswer
        bool inside = false;                // `does` is on the stack
        bool waits = false;                 // for its first row
        int late = 0;
        std::set<uint64_t> before;
        std::vector<uint64_t> rows;
    } run;
    std::vector<uint64_t> armedTracks;      // Cubase is set to arm the selected track
    uint64_t scrolledTo = 0, editorPart = 0;        // a track; a part
    double scrolledAlong = -1;              // the quarter at the left edge after a scroll along the time
    bool oldView = false;                   // selecting as a click, scrolling along the time and the ranges are not there
    std::pair<double, double> zoomedTo{};
    std::pair<double, double> visible{ 0, 1e9 };        // what the project window shows
    // The marks service: what is framed now.
    std::vector<uint64_t> framedTracks, framedEvents;
    int framings = 0;                       // calls to it
    bool noMarks = false;                   // the core does not have it
    void setMarksWanted(bool on);           // his switch on the Settings page
    int viewAnswer = 0;                     // a CuViewStatus for every call: below 0 nothing is done
    static const int kViewNotSeen, kViewKeeps, kViewBusy, kViewTyping, kViewUnknown;     // for viewAnswer

private:
    void goBackTo(std::vector<Track> was);
    Project putAway();
    void bring(Project p);
    void tell();
};

} // namespace cunductor::host
