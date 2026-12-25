// The page of one round: what stands where, what is cut, and what lies under the mouse.
#include "sample.h"

namespace {

using Kind = Item::Kind;

Content content(const RoundPage& p)
{
    PanelView v;
    v.opened = p;
    Content c;
    c.set(v);
    return c;
}

size_t count(const Body& b, Kind k)
{
    return static_cast<size_t>(std::count_if(b.items.begin(), b.items.end(), [k](const Item& i) { return i.kind == k; }));
}

void testBody()
{
    Content c = content(example());
    for (float w : { kTabMinW, kMinW, kWindowW, 900.f }) {
        const Body b = makeBody(c, w, widthFont);
        CHECK(count(b, Kind::Title) == 1 && count(b, Kind::Summary) == 2 && count(b, Kind::Totals) == 1 && count(b, Kind::Header) == 5 && count(b, Kind::Text) == 0);
        for (size_t i = 1; i < b.items.size(); ++i) CHECK(b.items[i].y >= b.items[i - 1].y + b.items[i - 1].h);
        CHECK(b.height > b.items.back().y + b.items.back().h);
        for (const Item& i : b.items) {
            if (i.kind != Kind::Header) continue;
            const HeaderParts h = headerParts(c.data().opened->changes[i.change], b, i, 0, widthFont);
            CHECK(within(h.title.rect, h.bar) && within(h.state.rect, h.bar) && apart(h.title.rect, h.state.rect) && h.state.rect.x + h.state.rect.w <= h.chevron.x);
        }
    }
    c.toggle(4);
    c.toggle(5);
    const Body b = makeBody(c, kWindowW, widthFont);
    CHECK(count(b, Kind::Text) == 2 && count(b, Kind::Dial) == 1);
    for (const Item& i : b.items) {
        if (i.kind == Kind::Text) {
            const TextParts t = textParts(c.data().opened->changes[i.change].rows[i.row], b, i, 0, widthFont);
            CHECK(t.oldValue.text == "-4.0 dB" && t.newValue.text == "-6.0 dB" && apart(t.label.rect, t.oldValue.rect) && t.oldValue.rect.x + t.oldValue.rect.w <= t.arrow.x && t.arrow.x + t.arrow.w <= t.newValue.rect.x);
        }
        if (i.kind == Kind::Dial) {
            const DialParts d = dialParts(c.data().opened->changes[i.change], b, i, 0, widthFont);
            CHECK(d.openButton.w > 0 && apart(d.openButton, d.parameter.rect) && d.values[0].text == "40 Hz" && d.values[1].text == "120 Hz");
        }
    }
    // Without a summary the entry is as complete.
    RoundPage p = example();
    p.summary.clear();
    CHECK(count(makeBody(content(p), kWindowW, widthFont), Kind::Summary) == 0);
    // The dial of a volume has no window to open, so it has no button either.
    p.changes[4].opens = false;
    p.changes = { p.changes[4] };
    const Content one = content(p);
    const Body alone = makeBody(one, kWindowW, widthFont);
    CHECK(count(alone, Kind::Dial) == 1 && dialParts(one.data().opened->changes[0], alone, alone.items.back(), 0, widthFont).openButton.w == 0);
}

void testWarnings()
{
    RoundPage p = example();
    p.changes[0].canPutBack = false;
    p.changes[0].note = "A note.";
    Content c = content(p);
    c.toggle(1);
    const Body b = makeBody(c, kWindowW, widthFont);
    CHECK(count(b, Kind::Warning) == 1 && count(b, Kind::Note) == 1);
    for (const Item& i : b.items)
        if (i.kind == Kind::Warning) CHECK(i.text.lines[0] == "Cannot be put back");
}

// A title that does not fit into its line stands in full in the unfolded change: its end tells which track is meant.
void testLongTitle()
{
    RoundPage p = example();
    p.changes = { dial(1), dial(2) };
    p.changes[1].title = "Threshold, Compressor (insert 3) on Backing Vocals Left (2nd of 2, row 12)";
    Content c = content(p);
    CHECK(count(makeBody(c, kWindowW, widthFont), Kind::Name) == 0);
    c.toggle(1);
    c.toggle(2);
    const Body b = makeBody(c, kWindowW, widthFont);
    CHECK(count(b, Kind::Name) == 1);
    for (const Item& i : b.items) {
        if (i.kind != Kind::Name) continue;
        std::string all;
        for (const std::string& line : i.text.lines) all += (all.empty() ? "" : " ") + line;
        CHECK(i.change == 1 && all == p.changes[1].title && !i.text.cut);
    }
}

// "(2nd of 2, row 12)" is there as a whole or not at all: half of it names no track.
void testCutTitle()
{
    RoundPage p = example();
    p.changes = { dial(1), dial(2), dial(3) };
    p.changes[0].title = "Threshold, Compressor (insert 3) on Backing Vocals Left (2nd of 2, row 12)";
    p.changes[1].title = "Mix, Comp (insert 3) on \xE4\xB8\xBB\xE5\x94\xB1 (1st of 2, row 2)";
    p.changes[2].title = "(only brackets that never fit anywhere at all) on Vox";
    const Content c = content(p);
    size_t cut = 0;
    for (float w = 200; w < 900; w += 3) {
        const Body b = makeBody(c, w, widthFont);
        for (const Item& i : b.items) {
            if (i.kind != Kind::Header) continue;
            const TextBox title = headerParts(c.data().opened->changes[i.change], b, i, 0, widthFont).title;
            const std::string& full = p.changes[i.change].title;
            CHECK(title.cut == (title.text != full));
            if (!title.cut) continue;
            ++cut;
            CHECK(width(title.text) <= title.rect.w || title.rect.w < 27);
            CHECK(title.text.ends_with("\xE2\x80\xA6") && full.starts_with(title.text.substr(0, title.text.size() - 3)));
            const size_t open = title.text.rfind('(');
            CHECK(open == std::string::npos || open == 0 || title.text.find(')', open) != std::string::npos);
        }
    }
    CHECK(cut > 100);
}

void testAround()
{
    RoundPage p = example();
    p.message = "6 of 8 changes were put back, but not Bass and Bass line on Bass.";
    Content c = content(p);
    c.toggle(5);
    for (float w : { kTabMinW, kMinW, kWindowW, 900.f }) {
        const CuRect page{ 0, 90, w, 450 };
        const OpenedLayout l = makeOpened(*c.data().opened, page, widthFont);
        const Body b = makeBody(c, w, widthFont);
        CHECK(within(l.view, page) && within(l.putBack, page) && within(l.messageRect, page) && l.view.h > 200 && !l.message.cut);
        CHECK(apart(l.back, l.view) && apart(l.view, l.messageRect) && apart(l.messageRect, l.putBack));
        CHECK(openedHitAt(c, l, b, 0, middle(l.back), widthFont).on == On::Back && (openedHitAt(c, l, b, 0, middle(l.putBack), widthFont) == Hit{ On::PutBack, 7 }));
        for (const Item& i : b.items) {
            const float offset = offsetFor(b, i.kind >= Kind::Header ? i.change : 0, 0, l.view.h), dy = l.view.y - offset;
            if (i.kind == Kind::Header) CHECK((openedHitAt(c, l, b, offset, middle(headerParts(c.data().opened->changes[i.change], b, i, dy, widthFont).bar), widthFont) == Hit{ On::Toggle, i.change + 1 }));
            if (i.kind != Kind::Dial) continue;
            const CuPoint button = middle(dialParts(c.data().opened->changes[i.change], b, i, dy, widthFont).openButton);
            CHECK((openedHitAt(c, l, b, offset, button, widthFont) == Hit{ On::OpenPlugin, 5, 0 }) && openedTipAt(c, l, b, offset, button, widthFont).text == "Open plug-in window");
        }
    }
    p.offersBack = false;
    p.message.clear();
    const OpenedLayout bare = makeOpened(p, { 0, 90, kWindowW, 450 }, widthFont);
    CHECK(bare.putBack.w == 0 && bare.view.y + bare.view.h == 540);
}

// What else the button takes back stands beside it, in full, however narrow the window is.
void testNewer()
{
    RoundPage p = example();
    CHECK(makeOpened(p, { 0, 90, kWindowW, 450 }, widthFont).newer.lines.empty());
    p.newer = 12;
    p.message = "Nothing was put back.";
    for (float w : { kTabMinW, kMinW, kWindowW }) {
        const CuRect page{ 0, 90, w, 450 };
        const OpenedLayout l = makeOpened(p, page, widthFont);
        std::string all;
        for (const std::string& line : l.newer.lines) all += (all.empty() ? "" : " ") + line;
        CHECK(all == "12 newer rounds go back too" && within(l.newerRect, page) && within(l.putBack, page));
        CHECK(apart(l.newerRect, l.putBack) && apart(l.newerRect, l.messageRect) && apart(l.newerRect, l.view) && apart(l.putBack, l.messageRect));
    }
    p.newer = 1;
    CHECK(makeOpened(p, { 0, 90, 900, 450 }, widthFont).newer.lines == std::vector<std::string>{ "1 newer round goes back too" });
}

void testFollows()
{
    RoundPage p = example();
    for (uint64_t i = 6; i < 60; ++i) p.changes.push_back(change(i, "Change " + std::to_string(i)));
    const Content c = content(p);
    const Body b = makeBody(c, kWindowW, widthFont);
    const float far = offsetFor(b, 50, 0, 300);
    const auto [first, last] = visibleItems(b, far, 300);
    bool seen = false;
    for (size_t i = first; i < last; ++i) seen |= b.items[i].kind == Kind::Header && b.items[i].change == 50;
    CHECK(far > 0 && seen && offsetFor(b, 50, far, 300) == far && offsetFor(b, 999, far, 300) == far && offsetFor(b, 0, far, 300) < far);
    CHECK(last - first < 20);
}

}  // namespace

void openedTests()
{
    testBody();
    testWarnings();
    testLongTitle();
    testCutTitle();
    testAround();
    testNewer();
    testFollows();
}
