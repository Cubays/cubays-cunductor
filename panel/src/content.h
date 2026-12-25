// What the panel shows, made fit to show: texts cleaned and bounded, places within 0..1, and the words for each state. No
// drawing, no clock.
#pragma once
#include <cunductor/panel.h>

#include <map>

#include "cunductor/words.h"

namespace cunductor::panel {

// A text of ours as he reads it.
template <class... A> std::string own(const Text& t, const A&... with) { return say(t, with...).shown(); }

// The most characters shown (the layout may shorten further).
constexpr size_t kNameMax = 120, kDisplayMax = 64, kNoteMax = 600, kSummaryMax = 4000, kMessageMax = 240;
// The most detail rows kept, per change and together; what is left out is shown as a number.
constexpr size_t kRowsMax = 500, kAllRowsMax = 5000;

inline bool marked(Effect e) { return e == Effect::Overwrite || e == Effect::Delete; }

class Content {
public:
    bool set(const PanelView& v);                       // false = it was the same
    const PanelView& data() const { return v_; }
    const std::vector<std::string>& paragraphs() const { return paragraphs_; }      // of the open round's summary

    bool unfolded(const Change& c) const;
    void toggle(uint64_t change);
    std::optional<size_t> atWork() const;               // the change that is being written or put back

private:
    PanelView given_, v_;
    std::vector<std::string> paragraphs_;
    std::map<uint64_t, bool> folds_;                    // what he has folded or unfolded himself
};

std::string headingOf(const Permission& p);
std::string lineOf(const Permission& p);                // under it; may be empty

bool warns(const Change& c);                            // it did not come out as wanted
bool dimmed(const Change& c);                           // it is not in the project
std::string stateText(const Change& c);                 // at the right of its title
std::string messageOf(const Change& c);

struct DialValue { std::string label; std::string text; bool strong = false; double place = 0; };
struct DialPair { DialValue first, second; };           // the two places of a dial, named for the state
DialPair dialOf(const Change& c, size_t row);

}  // namespace cunductor::panel
