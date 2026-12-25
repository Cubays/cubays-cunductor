// How the notes of a part are played: what expression.write and articulation.set change of single notes, and what notes.delete
// writes again.
#pragma once
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "cunductor/expression.h"
#include "cunductor/song_part.h"
#include "cunductor/step.h"
#include "note_rule.h"
#include "thing.h"

namespace cunductor::requests {

class SongEdit;

// The one thing of a note a step is about.
struct PlayedScope {
    bool curves = false, marks = false;
    std::optional<host::ExpressionKey> key;     // of the curves only this one
    int group = -1;                             // of the marks only this one, -1 = all

    host::Played of(const host::Played& all) const;
    host::Played with(host::Played all, const host::Played& mine) const;       // `all`, and in the scope `mine`
};
bool samePlayed(const host::Played& a, const host::Played& b);
std::vector<uint64_t> idsOf(const std::vector<host::Note>& notes);

// Two steps of a task that change the same thing of the same note would be put back wrong. false = an earlier one does.
bool claimPlayed(const Thing& part, const std::vector<host::Note>& notes, const PlayedScope& scope, TaskDraft& draft);

// After a write: what the part has, for playedAsLeft().
void notePlayed(Thing& part);
// Every note and range of the part is played as this task has left it.
bool playedAsLeft(const Thing& part);
// The track has the map again that it had before this task gave it `map`: what was set with that one is not in use any more.
bool mapIsBack(const Thing& part, const std::string& map);

struct PlayedChange {
    ThingRef part;
    NoteWhich which;
    size_t notes = 0;                           // so many are meant
    std::vector<host::Bar> bars;
    PlayedScope scope;
    edit::Description shown;
    Words changed;                              // "the note expression was changed"
    std::function<host::Outcome(uint64_t part, const std::vector<host::Note>& notes)> write;       // changes nothing outside the scope
    std::function<Words(const host::Played&)> text;     // of what is in the scope
};
std::unique_ptr<edit::Step> playedStep(PlayedChange change, std::shared_ptr<SongEdit> edit);
// "Legato", or what stands for many of them that are not alike.
Words textOf(const std::vector<host::Played>& all, const std::function<Words(const host::Played&)>& text);

} // namespace cunductor::requests
