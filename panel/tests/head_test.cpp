// The top of the panel: whether AI clients may change anything, the modes and the one button.
#include "sample.h"

namespace {

HeadLayout head(const Permission& p, float w = kWindowW)
{
    PanelView v;
    v.permission = p;
    return makeHead(v, w, [](const std::string& s, CuFontRole) { return width(s) * 6 / 7; });      // the labels are in English
}
bool has(const Permission& p, const char* text, On on)
{
    const HeadLayout l = head(p);
    return l.action && l.action->text == text && l.action->on == on && hitAt(l, middle(l.action->rect)).on == on;
}

void testButton()
{
    CHECK(has({ P::ReadOnly }, "Allow this round", On::Allow));
    CHECK(has({ P::Asked, "Studio", "Softer pads" }, "Allow this round", On::Allow));
    CHECK(has({ P::Allowed, "Studio" }, "End this round", On::Stop));
    CHECK(!head({ P::GoAhead }).action && !head({ P::Off }).action);
    for (const P s : { P::ReadOnly, P::Asked, P::Allowed, P::GoAhead, P::Off }) CHECK(has({ s, "Studio", "Change 2 of 8", true }, "Stop", On::Stop));
}

void testWords()
{
    CHECK(headingOf({ P::Asked, "Studio", "Softer pads" }) == "Studio asks to change" && lineOf({ P::Asked, "Studio", "Softer pads" }) == "Softer pads");
    CHECK(headingOf({ P::Allowed, "Studio" }) == "Studio: round allowed" && headingOf({ P::Allowed }) == "Round allowed");
    CHECK(headingOf({ P::Allowed, "Studio", "Change 2 of 8", true }) == "Studio: working" && lineOf({ P::Allowed, "Studio", "Change 2 of 8", true }) == "Change 2 of 8");
    for (const P s : { P::ReadOnly, P::Allowed, P::GoAhead }) CHECK(!headingOf({ s }).empty() && lineOf({ s }).empty());
    CHECK(lineOf({ P::Off }) == "Settings > Mods > Cunductor");
}

// The button stays where it is, whatever is said above it, and nothing lies over anything else.
void testPlaces()
{
    for (float w : { kTabMinW, kMinW, kWindowW, 900.f }) {
        const float y = head({ P::ReadOnly }, w).action->rect.y, h = head({ P::ReadOnly }, w).height;
        for (const Permission& p : { Permission{ P::Asked, "Studio", std::string(200, 'x') }, Permission{ P::Allowed }, Permission{ P::GoAhead, "Studio", "Change 2 of 8", true } }) {
            const HeadLayout l = head(p, w);
            CHECK(l.height == h && l.action->rect.y == y && within(l.action->rect, { 0, 0, w, h }));
            CHECK(apart(l.action->rect, l.modes[1].rect) && apart(l.heading.rect, l.lineRect) && apart(l.lineRect, l.modes[0].rect) && apart(l.heading.rect, l.modes[0].rect));
            CHECK(hitAt(l, middle(l.modes[0].rect)).on == On::ReadOnly && hitAt(l, middle(l.modes[1].rect)).on == On::GoAhead);
        }
    }
    const Permission asked{ P::Asked, "Studio", "Softer pads and a rather long sentence about what else is to change in here, up to the very last word of it" };
    const HeadLayout l = head(asked, kMinW);
    CHECK(l.line.cut && tipAt(l, asked, middle(l.lineRect)).text == asked.what);
}

}  // namespace

void headTests()
{
    testButton();
    testWords();
    testPlaces();
}
