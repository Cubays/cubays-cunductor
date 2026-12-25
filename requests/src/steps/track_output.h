// The output of a track that is moved into a folder or out of one: into a folder with a group channel Cubase sends it there, and
// out of it, also with its own Undo, to Stereo Out and not to where it went before.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "cunductor/routing.h"
#include "cunductor/words.h"

namespace cunductor::requests {

class TrackOutputs {
public:
    void note(uint64_t track);      // right before it is moved: of it, and of a folder's all that is in it
    void moved();                   // the move is read back: where they play now. Only the first time after note() counts.
    void going();                   // right before it is moved back by writing: what he has set since stays his
    bool setAgain() const;          // it is back in its place; true = something was written
    Words missing() const;          // "the output of Vox", "" = they are as they were

private:
    struct Noted {
        uint64_t track;
        std::string name;
        host::Destination before, back;                 // back = what it is to be again
        std::optional<host::Destination> after;         // what the move left; only one that the move changed stays noted
    };
    std::vector<Noted> noted_;
    bool moved_ = false;
};

} // namespace cunductor::requests
