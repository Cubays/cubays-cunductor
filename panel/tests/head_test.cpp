// The top of the panel: whether AI clients may change anything, the modes and the one button.
#include "sample.h"
#include "activity.h"

namespace {

float width6(const std::string& s, CuFontRole) { return width(s) * 6 / 7; }        // the labels are in English

HeadLayout head(const Permission& p, float w = kWindowW)
{
    PanelView v;
    v.permission = p;
    return makeHead(v, w, width6);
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
    PanelView v;
    v.waitsFor = "Serum 2";
    const auto said = [&](const Permission& p) { return v.permission = p, makeHead(v, 900, width6).said; };
    for (const P s : { P::ReadOnly, P::Allowed, P::GoAhead }) CHECK(said({ s }) == "Move a control on Serum 2");
    CHECK(said({ P::GoAhead, "Studio", "Change 2 of 8", true }) == "Move a control on Serum 2" && said({ P::Asked, "Studio", "Softer pads" }) == "Softer pads");
    CHECK(said({ P::Off }) == lineOf({ P::Off }));
    v.waitsFor.clear();
    CHECK(said({ P::GoAhead }).empty());
    v.workHint = "Softening pads";
    v.permission = { P::GoAhead, "Studio", "Change 2 of 8", true };
    const HeadLayout working = makeHead(v, 900, width6);
    CHECK(working.heading.text == "Softening pads" && working.said.empty());
    v.workHint.clear();
    CHECK(makeHead(v, 900, width6).heading.text == "Working…" && activity(v) == CU_LIGHT_WORKING);
    v.showProgress = true;
    CHECK(makeHead(v, 900, width6).said == "Change 2 of 8");
    v.permission = { P::Allowed };
    CHECK(activity(v) == CU_LIGHT_IDLE);
    v.editing = true;
    CHECK(activity(v) == CU_LIGHT_WORKING);
    v.editing = false;
    v.graceSeconds = 5;
    CHECK(activity(v) == CU_LIGHT_WAITING && makeHead(v, 400, width6).heading.text == "Please wait 5 s");
    CHECK(makeHead(v, 400, width6).said.find("AI edits") != std::string::npos);
    v.failed = true;
    CHECK(activity(v) == CU_LIGHT_FAILED && makeHead(v, 900, width6).heading.text == "Task failed");
    v.waitsFor = "Synth";
    CHECK(activity(v) == CU_LIGHT_WAITING);
    v.permission.state = P::Asked;
    CHECK(activity(v) == CU_LIGHT_APPROVAL);
    v.permission.state = P::Off;
    CHECK(activity(v) == CU_LIGHT_IDLE);
    const auto pulse = [](uint64_t ms) { return cuTabLightColor(CU_LIGHT_WORKING, ms, CU_BLACK, CU_WHITE, 0, 0); };
    CHECK(pulse(0) != pulse(1000) && pulse(0) == pulse(2000) && pulse(1500) == pulse(500));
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
    CHECK(l.line.cut && tipAt(l, middle(l.lineRect)).text == asked.what);
}

}  // namespace

void headTests()
{
    testButton();
    testWords();
    testPlaces();
}
