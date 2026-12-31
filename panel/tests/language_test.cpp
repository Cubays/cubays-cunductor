// The panel in every language at the narrowest width of the Right Zone: nothing of ours is cut off or lies over anything else.
#include "cunductor/panel_texts.h"
#include "sample.h"

namespace {

// About as wide as Segoe UI, YaHei and Yu Gothic at the sizes of Cubase's skin.
float wide(const std::string& s, CuFontRole f)
{
    const bool banner = f == CU_FONT_BANNER;
    float w = 0;
    for (unsigned char c : s) w += c < 0x80 ? (banner ? 7.f : 6.2f) : (c & 0xC0) == 0xC0 ? (banner ? 13.f : 12.f) : 0.f;
    return w;
}

void testHead(float w)
{
    for (const P s : { P::Off, P::ReadOnly, P::Asked, P::Allowed, P::GoAhead })
        for (const bool working : { false, true }) {
            PanelView v;
            v.permission = { s, "Studio", {}, working };
            v.waitsFor = "Serum 2";
            const HeadLayout l = makeHead(v, w, wide);
            CHECK(!l.heading.cut && !l.line.cut && within(l.modes[1].rect, { 0, 0, w, l.height }) && l.modes[0].rect.x == kMargin);
            for (const HeadLayout::Button& b : l.modes) CHECK(wide(b.text, CU_FONT_LABEL) + 12 <= b.rect.w);
            if (l.action) CHECK(wide(l.action->text, CU_FONT_LABEL) + 12 <= l.action->rect.w && apart(l.action->rect, l.modes[1].rect) && within(l.action->rect, { 0, 0, w, l.height }));
        }
}

void testPages(float w)
{
    PanelView none;
    for (const bool elsewhere : { false, true }) {
        none.elsewhere = elsewhere;
        CHECK(!makeEmpty(none, { 0, 90, w, 300 }, wide).text.cut);
    }
    none.marks = true;
    none.audioCheck = false;
    const ListLayout list = makeList(none, { 0, 90, w, 300 }, wide);
    CHECK(apart(list.audio, list.clear) && within(list.audio, { 0, 90, w, 300 }));
    CHECK(wide(own(texts::kAudioCheck), CU_FONT_LABEL) + 12 <= list.audio.w && wide(own(texts::kAudioQueued), CU_FONT_LABEL) + 12 <= list.audio.w);
    CHECK(within(list.clear, { 0, 90, w, 300 }) && wide(own(texts::kClearMarks), CU_FONT_LABEL) + 12 <= list.clear.w);
    PanelView v;
    v.opened = example();
    v.opened->newer = 2;
    v.opened->changes = { dial(1) };
    v.opened->changes[0].canPutBack = false;
    Content c;
    c.set(v);
    const CuRect page{ 0, 120, w, 400 };
    const OpenedLayout l = makeOpened(*c.data().opened, page, wide);
    CHECK(!l.newer.cut && within(l.newerRect, page) && within(l.putBack, page) && within(l.back, page) && apart(l.newerRect, l.putBack) && apart(l.view, l.newerRect));
    const Body b = makeBody(c, w, wide);
    for (const Item& i : b.items) {
        if (i.kind == Item::Kind::Warning) CHECK(!i.text.cut);
        if (i.kind != Item::Kind::Dial) continue;
        const DialParts d = dialParts(c.data().opened->changes[0], b, i, 0, wide);
        for (int k = 0; k < 2; ++k) CHECK(!d.labels[k].cut && !d.values[k].cut && apart(d.labels[k].rect, d.values[k].rect));
    }
    // The state beside a title that takes all it can get.
    Change& long_ = v.opened->changes[0];
    long_.title = "A name that goes on for much longer than any line of the panel";
    long_.summary = "46 notes";
    for (const Effect e : { Effect::Change, Effect::Delete, Effect::Overwrite })
        for (int s = (int)ChangeState::Waiting; s <= (int)ChangeState::ChangedSince; ++s) {
            long_.effect = e;
            long_.state = (ChangeState)s;
            const HeaderParts h = headerParts(long_, b, *std::find_if(b.items.begin(), b.items.end(), [](const Item& i) { return i.kind == Item::Kind::Header; }), 0, wide);
            CHECK(!h.state.cut && !h.state.text.empty() && apart(h.title.rect, h.state.rect) && h.title.rect.w >= 30);
        }
}

}  // namespace

void languageTests()
{
    for (const Language l : { Language::English, Language::SimplifiedChinese, Language::TraditionalChinese, Language::Japanese }) {
        speak(l);
        for (const float w : { kTabMinW, kMinW, kWindowW }) {
            testHead(w);
            testPages(w);
        }
    }
    CHECK(own(texts::kAllow) == "\xE3\x81\x93\xE3\x81\xAE\xE5\x9B\x9E\xE3\x82\x92\xE8\xA8\xB1\xE5\x8F\xAF" && say(texts::kAllow).en() == "Allow this round");
    speak(Language::English);
}
