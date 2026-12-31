// The panel: what AI clients have done in the open project, one entry for each round of a conversation, and whether they may
// change it at all. It draws and takes clicks; it reads and writes nothing in the project. The owner does the work when a
// callback comes and shows the outcome with set(). Everything here runs on Cubase's UI thread.
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

struct CuHost;

namespace cunductor {

// All texts are UTF-8 from outside, in his language: the panel removes control and invisible characters and shortens them itself.

struct RowValue {
    std::string text;           // with its unit
    double place = 0;           // Dial only: 0..1
    bool operator==(const RowValue&) const = default;
};

// One line of a change's detail. A kind is how it is drawn.
struct DetailRow {
    enum class Kind {
        Text,                   // label, old -> new; either value may be missing
        Dial,                   // a plug-in parameter: needs both values; offers to open the plug-in's window
    };
    Kind kind = Kind::Text;
    std::string label;
    std::optional<RowValue> oldValue, newValue;
    bool operator==(const DetailRow&) const = default;
};

enum class Effect { Create, Change, Overwrite, Delete };        // the last two are marked

enum class ChangeState {
    Waiting,                    // its turn has not come yet
    Running,                    // being written
    Done,
    DoneOther,                  // written, but the value is not the one asked for: `reached`
    DonePart,                   // only part of it is there
    Failed,
    Unknown,                    // nobody can tell whether it is there
    PuttingBack,
    PutBack,
    Kept,                       // not put back: the change is still there, `message` says why
    ChangedSince,               // not put back: he has changed it since, and that stays
};

struct Change {
    uint64_t id = 0;            // the owner's, never given twice
    std::string title;
    std::string summary;        // a few words at the right of the title, e.g. "46 notes"
    std::string note;           // a sentence in its detail; may be empty
    std::string warning;        // the same, and it draws attention
    Effect effect = Effect::Change;
    bool canPutBack = true;     // false: Put back leaves it, and the detail says so
    bool opens = false;         // its dials have the button for openPlugin
    std::vector<DetailRow> rows;
    size_t moreRows = 0;        // left out by the owner: shown as a number
    ChangeState state = ChangeState::Waiting;
    std::string message;        // one sentence; may be empty
    std::optional<RowValue> reached;    // what is there now, where it is not simply the old or the new value
    bool operator==(const Change&) const = default;
};

// An entry of the history.
struct RoundLine {
    enum class Look { Running, Done, Warns, PutBack };
    uint64_t id = 0;            // the owner's, never 0
    std::string title;
    std::string about;          // when, who and how much: "14:32, Studio Chat, 8 changes"
    std::string state;          // "Done", "Put back"
    Look look = Look::Done;
    bool operator==(const RoundLine&) const = default;
};

// The entry he has opened.
struct RoundPage {
    RoundLine line;
    std::string summary;        // the client's words to him, may have several paragraphs; empty = none yet
    std::string totals;         // "3 new tracks, 60 notes"
    std::vector<Change> changes;    // in the order in which they were made
    bool offersBack = false;    // "Put back this round" is there ...
    bool backWorks = false;     // ... and works: nothing else is going on
    size_t newer = 0;           // so many rounds after it go back with it: said at the button
    std::string message;        // above it: what did not go back, for example; may be empty
    bool operator==(const RoundPage&) const = default;
};

enum class Mode { ReadOnly, GoAhead };

// Whether AI clients may change anything, always in sight.
struct Permission {
    enum class State {
        Off,                    // sharing is off: they do not even read
        ReadOnly,
        Asked,                  // read only, and `who` wants to do `what`
        Allowed,                // read only, but `who` may work until the round ends; without a name: whoever comes first
        GoAhead,
    };
    State state = State::ReadOnly;
    std::string who, what;
    bool working = false;       // a task runs or is put back (`what`: how far it is): Stop is there in every state
    bool operator==(const Permission&) const = default;
};

struct PanelView {
    Mode mode = Mode::ReadOnly;
    Permission permission;
    std::string workHint;               // optional; independent of the title in the history
    bool showProgress = false;          // undo or a hold in Cubase
    bool failed = false;
    bool editing = false;               // also between tasks in the same round
    int graceSeconds = 0;
    std::string waitsFor;               // a client waits until he moves a control: of this plug-in or track; "" = none does
    std::vector<RoundLine> rounds;      // newest first
    std::optional<RoundPage> opened;    // instead of the list
    std::optional<bool> audioCheck;     // active project only; true while waiting for a client
    bool marks = false;                 // things in the project window have a frame: under the list is the button that takes them away
    bool elsewhere = false;             // in the window of a project that is not the active one: there are no rounds to show
    bool operator==(const PanelView&) const = default;
};

// They come from the UI queue, never from inside a call of the owner or of the panel's own drawing or mouse handling, so each
// may call any function of Panel, or destroy it. The answer to every one is set().
struct PanelCallbacks {
    // Synchronous output only: publish the light on registration and transitions, including while hidden.
    std::function<void(const char*, int)> light;
    std::function<void()> allow;                        // "Allow this round"
    std::function<void()> stop;                         // "Stop", or "End this round" when nothing runs
    std::function<void(Mode)> setMode;
    std::function<void(uint64_t round)> open;           // 0 = back to the list
    std::function<void(uint64_t round)> putBack;        // all of it
    std::function<void(uint64_t change)> openPlugin;
    std::function<void()> audioCheck;
    std::function<void()> clearMarks;                   // "Clear highlights"
    std::function<void()> lost;                         // the core has closed the window, as with every project switch
    std::function<void()> seen;                         // the tab has come on the screen: set() is due
};

class Panel {
public:
    Panel(const CuHost* host, PanelCallbacks callbacks);
    ~Panel();                   // closes the window without any callback; destroy it in CubaysModExit
    Panel(const Panel&) = delete;
    Panel& operator=(const Panel&) = delete;

    // A tab of the Right Zone and a window, with the same in both. What they show, all of it every time, as often as the owner likes;
    // also while there is neither.
    void set(const PanelView& v);

    // Opens the window, or brings it before Cubase's other windows. It never takes the keyboard or brings Cubase to the front. Only with a
    // project open: Cubase's Hub counts as a project window for the core, so it would open there too. False = not now.
    bool show();
    bool inSight() const;       // the tab is on the screen, in the window of the active project
    bool isOpen() const;        // the window, or a tab on the screen
    bool drawn() const;         // what it was told last is on the screen, or he does not see it anyway

    struct Impl;

private:
    std::shared_ptr<Impl> impl_;
};

}  // namespace cunductor
