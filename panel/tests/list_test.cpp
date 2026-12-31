// The page with all rounds.
#include "sample.h"

namespace {

std::vector<RoundLine> rounds(size_t n)
{
    std::vector<RoundLine> all;
    for (size_t i = n; i > 0; --i) all.push_back({ i, "Round " + std::to_string(i), "14:32, 8 changes, Studio", "Done", Look::Done });
    return all;
}

void testLines()
{
    const std::vector<RoundLine> all = rounds(40);
    for (float w : { kTabMinW, kMinW, kWindowW, 900.f }) {
        Scroll s{ { 0, 100, w, 400 }, listHeight(all.size(), w) };
        CHECK(s.most() > 0);
        for (float offset : { 0.f, 100.f, s.most() }) {
            s.offset = offset;
            const auto [first, last] = visibleRounds(all.size(), s);
            CHECK(last - first >= (w < kMinW ? 6u : 9u) && last - first <= 11 && last <= 40);
            for (size_t i = first; i < last; ++i) {
                const RoundParts p = roundParts(all[i], i, s, widthFont);
                CHECK(within(p.title.rect, p.bar) && within(p.about.rect, p.bar) && within(p.state.rect, p.bar) && apart(p.about.rect, p.state.rect) && apart(p.title.rect, p.about.rect) && apart(p.title.rect, p.state.rect));
                CHECK(!p.title.cut && !p.state.cut && p.state.rect.x + p.state.rect.w <= p.chevron.x);
                if (inside(s.view, middle(p.bar))) CHECK((listHitAt(all, s, middle(p.bar)) == Hit{ On::Round, 40 - i }));
            }
        }
        CHECK(listHitAt(all, s, { 100, 99 }).on == On::Nothing && listHitAt(all, s, { 100, 501 }).on == On::Nothing);
    }
}

void testCut()
{
    std::vector<RoundLine> all = rounds(1);
    all[0].title = std::string(60, 'x');
    all[0].state = "Done, not all as asked";
    const Scroll s{ { 0, 0, kMinW, 400 }, listHeight(1, kMinW) };
    const RoundParts p = roundParts(all[0], 0, s, widthFont);
    CHECK(p.title.cut && listTipAt(all, s, middle(p.title.rect), widthFont).text == all[0].title);
    CHECK(p.about.cut && listTipAt(all, s, middle(p.about.rect), widthFont).text == all[0].about && p.state.rect.w <= (p.title.rect.w + 1) / 2);
}

void testEmpty()
{
    CHECK(listHeight(0, kWindowW) == 0);
    for (float w : { kTabMinW, kMinW, kWindowW, 900.f })
        for (const bool elsewhere : { false, true }) {
            PanelView v;
            v.elsewhere = elsewhere;
            const EmptyList e = makeEmpty(v, { 0, 90, w, 300 }, widthFont);
            CHECK(!e.text.cut && within(e.rect, { 0, 90, w, 300 }) && e.text.lines[0].starts_with(elsewhere ? "Not the active" : "No changes yet"));
        }
}

// "Clear highlights" is there while something has a frame, and the lines end above it.
void testClear()
{
    PanelView v;
    v.rounds = rounds(40);
    for (float w : { kTabMinW, kMinW, kWindowW }) {
        const CuRect page{ 0, 90, w, 300 };
        v.audioCheck.reset();
        v.marks = false;
        CHECK(makeList(v, page, widthFont).view.h == 300 && makeList(v, page, widthFont).clear.w == 0);
        v.audioCheck = false;
        const auto alone = makeList(v, page, widthFont);
        CHECK(alone.audio.w > 0 && within(alone.audio, page) && apart(alone.audio, alone.view));
        v.audioCheck = true;
        v.marks = true;
        const ListLayout l = makeList(v, page, widthFont);
        CHECK(l.audio.w == alone.audio.w && within(l.audio, page) && apart(l.audio, l.clear) && apart(l.audio, l.view));
        CHECK(l.clear.w > 0 && within(l.clear, page) && apart(l.clear, l.view) && l.view.y == 90 && l.view.h > 200);
    }
    Content c;
    c.set(v);
    CHECK(c.data().marks && c.data().audioCheck == true);
}

}  // namespace

void listTests()
{
    testClear();
    testLines();
    testCut();
    testEmpty();
}
