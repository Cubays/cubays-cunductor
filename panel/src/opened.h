// The second page: one round with the client's summary and every change. What stands where, and what lies under the mouse.
// "All rounds" above and the foot stay; between them the body scrolls.
#pragma once
#include "content.h"
#include "geometry.h"

namespace cunductor::panel {

// ---- the body, in its own coordinates (y from 0, x as in the window); measures only wrapped texts

struct Item {
    enum class Kind { Title, About, Summary, Totals, Header, Name, Message, Warning, Note, Text, Dial, More };
    Kind kind = Kind::Header;
    float y = 0, h = 0;
    size_t change = 0, row = 0;     // from Header on; Summary: change = the paragraph
    Wrapped text;                   // all but Header, Text and Dial. Name: the title, where the header has to cut it
};

struct Body {
    std::vector<Item> items;        // from top to bottom
    float w = 0, height = 0;
};
Body makeBody(const Content& c, float w, const MeasureFont& measure);

// The parts of one item, moved down by `dy`. Made for the items on the screen only.
struct HeaderParts {
    CuRect bar{}, icon{}, chevron{};
    const char* iconName = "";      // may be empty
    TextBox title, state;
};
HeaderParts headerParts(const Change& c, const Body& b, const Item& i, float dy, const MeasureFont& measure);

struct TextParts {
    TextBox label, oldValue, newValue;
    CuRect arrow{};                 // empty when only one value is there
};
TextParts textParts(const DetailRow& r, const Body& b, const Item& i, float dy, const MeasureFont& measure);

struct DialParts {
    CuPoint dial{};                 // centre of the knob plate
    CuRect openButton{};
    TextBox parameter, labels[2], values[2];
};
DialParts dialParts(const Change& c, const Body& b, const Item& i, float dy, const MeasureFont& measure);

CuRect wrappedRect(const Body& b, const Item& i, float dy);

// The items on the screen: first and one past the last.
std::pair<size_t, size_t> visibleItems(const Body& b, float offset, float viewH);
// The offset nearest to `offset` that shows the change's line and as much of its detail as fits.
float offsetFor(const Body& b, size_t change, float offset, float viewH);

// ---- above and below it

struct OpenedLayout {
    CuRect back{};                  // "All rounds"
    CuRect view{};
    Wrapped message;
    Wrapped newer;                  // at the left of the button
    CuRect messageRect{}, newerRect{}, putBack{};    // empty = not there
};
OpenedLayout makeOpened(const RoundPage& p, CuRect page, const MeasureFont& measure);

Hit openedHitAt(const Content& c, const OpenedLayout& l, const Body& b, float offset, CuPoint p, const MeasureFont& measure);
Tip openedTipAt(const Content& c, const OpenedLayout& l, const Body& b, float offset, CuPoint p, const MeasureFont& measure);

}  // namespace cunductor::panel
