#include "opened.h"

#include "cunductor/panel_texts.h"

namespace cunductor::panel {
namespace {

// Knob and row sizes are Cubase's; the arrangement is ours: Cubase has no such page.
constexpr float kPlateR = 42;
constexpr float kDialH = 2 * kPlateR + 10;
constexpr float kInset = 32;                // a change's detail starts under its title
constexpr float kLabelGap = 12;
constexpr float kBeside = 100;              // what stands beside "Put back" has at least this, or it stands above it

using Kind = Item::Kind;

float right(const Body& b) { return b.w - kMargin - kBarSpace; }
float leftOf(Kind k) { return k < Kind::Header ? kMargin : kMargin + kInset; }

// A change's title on one line. What stands in brackets tells two tracks of one name apart, and half of it says the wrong thing:
// it is there as a whole or not at all.
TextBox titleBox(const MeasureFont& measure, CuRect r, const std::string& title)
{
    TextBox b = box(measure, r, title);
    if (!b.cut) return b;
    const Wrapped w = wrapText(title, std::max(1.f, b.rect.w), 1, inFont(measure, CU_FONT_LABEL));
    if (w.lines.empty() || !w.cut) return b;
    constexpr size_t kEllipsis = 3;         // bytes
    std::string s = w.lines[0].substr(0, w.lines[0].size() - kEllipsis);
    const size_t open = s.rfind('(');
    if (open != std::string::npos && open > 0 && s.find(')', open) == std::string::npos && title.find(')', open) != std::string::npos) s.resize(open);
    while (!s.empty() && s.back() == ' ') s.pop_back();
    b.text = s + "\xE2\x80\xA6";
    return b;
}

std::string warningOf(const Change& c)
{
    if (c.canPutBack) return c.warning;
    return c.warning.empty() ? own(texts::kNoPutBack) : own(texts::kNoPutBack) + ". " + c.warning;
}

const char* iconOf(const Change& c)
{
    switch (c.state) {
    case ChangeState::Running: return "rightArrowFlatIcon";
    case ChangeState::PutBack:
    case ChangeState::PuttingBack: return "undoIcon";
    case ChangeState::Failed: return "crossIcon";
    default: break;
    }
    if (warns(c)) return "warningIcon";
    if (marked(c.effect)) return c.effect == Effect::Delete ? "trashcanIcon" : "warningIcon";
    return c.state == ChangeState::Done ? "checkmarkIcon" : "";
}

std::string newerText(size_t n)
{
    return n == 0 ? "" : n == 1 ? own(texts::kNewerOne) : own(texts::kNewerMany, n);
}

}  // namespace

Body makeBody(const Content& content, float w, const MeasureFont& measure)
{
    Body b;
    b.w = w;
    float y = kGap;
    auto add = [&](Kind kind, float h, size_t change, size_t row = 0, Wrapped text = {}) {
        b.items.push_back({ kind, y, h, change, row, std::move(text) });
        y += h;
    };
    auto lines = [&](Kind kind, size_t change, const std::string& s, size_t most, float after) {
        if (s.empty()) return;
        Wrapped t = wrapText(s, std::max(1.f, right(b) - leftOf(kind)), most, inFont(measure, kind == Kind::Title ? CU_FONT_BANNER : CU_FONT_LABEL));
        const float h = height(t);
        add(kind, h, change, 0, std::move(t));
        y += after;
    };
    const RoundPage& p = *content.data().opened;
    lines(Kind::Title, 0, p.line.title, 3, 2);
    lines(Kind::About, 0, p.line.about, 2, 8);
    for (size_t i = 0; i < content.paragraphs().size(); ++i) lines(Kind::Summary, i, content.paragraphs()[i], 60, 6);
    y += 2;
    lines(Kind::Totals, 0, p.totals, 3, 6);
    for (size_t i = 0; i < p.changes.size(); ++i) {
        const Change& c = p.changes[i];
        add(Kind::Header, kControlH, i);
        if (content.unfolded(c)) {
            const bool cut = headerParts(c, b, b.items.back(), 0, measure).title.cut;
            y += 4;
            if (cut) lines(Kind::Name, i, c.title, 4, 4);
            lines(Kind::Message, i, messageOf(c), 4, 4);
            lines(Kind::Warning, i, warningOf(c), 4, 4);
            lines(Kind::Note, i, c.note, 4, 4);
            for (size_t r = 0; r < c.rows.size(); ++r) {
                const bool dial = c.rows[r].kind == DetailRow::Kind::Dial;
                add(dial ? Kind::Dial : Kind::Text, dial ? kDialH : kRowH, i, r);
            }
            if (c.moreRows) add(Kind::More, kRowH, i, 0, { { own(texts::kMoreRows, c.moreRows) }, false });
            y += 6;
        }
        y += 2;
    }
    b.height = y + kGap - 2;
    return b;
}

HeaderParts headerParts(const Change& c, const Body& b, const Item& i, float dy, const MeasureFont& measure)
{
    HeaderParts p;
    const float y = i.y + dy;
    p.bar = { kMargin, y, right(b) - kMargin, i.h };
    p.icon = { kMargin + 8, y, 18, i.h };
    p.iconName = iconOf(c);
    p.chevron = { right(b) - 22, y, 18, i.h };
    const float end = p.chevron.x - 4, begin = kMargin + kInset;
    std::string state = stateText(c);
    // A summary: half of the line at most, or what a short title leaves. A state of ours is never cut.
    const float most = state != c.summary ? end - begin - 40 : std::max((end - begin) / 2, end - begin - 8 - measure(c.title, CU_FONT_LABEL) - 1);
    const float sw = state.empty() ? 0 : std::min(most, measure(state, CU_FONT_LABEL) + 1);
    p.state = box(measure, { end - sw, y, sw, i.h }, std::move(state));
    p.title = titleBox(measure, { begin, y, end - sw - 8 - begin, i.h }, c.title);
    return p;
}

TextParts textParts(const DetailRow& r, const Body& b, const Item& i, float dy, const MeasureFont& measure)
{
    TextParts p;
    const float x = kMargin + kInset, w = right(b) - 8 - x, y = i.y + dy;
    const bool both = r.oldValue && r.newValue, none = !r.oldValue && !r.newValue;
    const float labelW = none ? w : r.label.empty() ? 0 : w * .44f;
    p.label = box(measure, { x, y, labelW - (none || r.label.empty() ? 0 : 8), i.h }, r.label);
    const float vx = x + labelW, vw = w - labelW;
    if (both) {
        const float half = (vw - 22) / 2;
        p.oldValue = box(measure, { vx, y, half, i.h }, r.oldValue->text);
        p.arrow = { vx + half + 2, y, 18, i.h };
        p.newValue = box(measure, { vx + half + 22, y, half, i.h }, r.newValue->text);
    } else if (!none) {
        (r.newValue ? p.newValue : p.oldValue) = box(measure, { vx, y, vw, i.h }, (r.newValue ? r.newValue : r.oldValue)->text);
    }
    return p;
}

DialParts dialParts(const Change& c, const Body& b, const Item& i, float dy, const MeasureFont& measure)
{
    DialParts p;
    const float y = i.y + dy, x = b.w < kMinW ? kMargin : kMargin + kInset;
    p.dial = { x + kPlateR, y + i.h / 2 };
    if (c.opens) p.openButton = { right(b) - 8 - kControlH, y + 8, kControlH, kControlH };
    const float tx = p.dial.x + kPlateR + 14, tw = right(b) - 8 - tx;
    p.parameter = box(measure, { tx, y + 10, tw - (c.opens ? kControlH + kGap : 0), kRowH }, c.rows[i.row].label, CU_FONT_BANNER);
    const DialPair v = dialOf(c, i.row);
    float lw = 0;
    for (const Text* t : { &texts::kBefore, &texts::kAsked, &texts::kNew, &texts::kNow, &texts::kWas }) lw = std::max(lw, measure(own(*t), CU_FONT_LABEL));
    const DialValue* const values[] = { &v.first, &v.second };
    for (int k = 0; k < 2; ++k) {
        const float vy = y + 38 + 22 * static_cast<float>(k);
        p.labels[k] = box(measure, { tx, vy, lw + 1, kRowH }, values[k]->label);
        p.values[k] = box(measure, { tx + lw + kLabelGap, vy, tw - lw - kLabelGap, kRowH }, values[k]->text, values[k]->strong ? CU_FONT_BANNER : CU_FONT_TITLE);
    }
    return p;
}

CuRect wrappedRect(const Body& b, const Item& i, float dy)
{
    const float x = leftOf(i.kind);
    return { x, i.y + dy, std::max(0.f, right(b) - x), i.h };
}

std::pair<size_t, size_t> visibleItems(const Body& b, float offset, float viewH)
{
    const auto first = std::partition_point(b.items.begin(), b.items.end(), [&](const Item& i) { return i.y + i.h <= offset; });
    const auto last = std::partition_point(first, b.items.end(), [&](const Item& i) { return i.y < offset + viewH; });
    return { static_cast<size_t>(first - b.items.begin()), static_cast<size_t>(last - b.items.begin()) };
}

float offsetFor(const Body& b, size_t change, float offset, float viewH)
{
    float top = -1, bottom = 0;
    for (const Item& i : b.items) {
        if (i.change != change || i.kind < Kind::Header) continue;
        if (top < 0) top = i.y;
        bottom = i.y + i.h;
    }
    if (top < 0) return offset;
    top -= kGap;
    bottom += kGap;
    if (bottom > offset + viewH) offset = bottom - viewH;
    return std::clamp(std::min(offset, top), 0.f, std::max(0.f, b.height - viewH));
}

OpenedLayout makeOpened(const RoundPage& p, CuRect page, const MeasureFont& measure)
{
    OpenedLayout l;
    l.back = { page.x + kMargin, page.y + kGap, measure(own(texts::kAllRounds), CU_FONT_LABEL) + 34, kControlH };
    const float top = l.back.y + l.back.h, inner = std::max(1.f, page.w - 2 * kMargin);
    float bottom = page.y + page.h;
    if (p.offersBack) {
        const float bw = measure(own(texts::kPutBackRound), CU_FONT_LABEL) + 24;
        const bool above = inner - bw - 12 < kBeside;
        const float nw = above ? inner : inner - bw - 12;
        l.newer = wrapText(newerText(p.newer), nw, 3, inFont(measure, CU_FONT_LABEL));
        const float nh = height(l.newer), h = above ? kControlH + (p.newer ? 6 + nh : 0) : std::max(kControlH, nh);
        bottom -= kMargin + h;
        l.putBack = { page.x + page.w - kMargin - bw, above ? bottom + h - kControlH : bottom + (h - kControlH) / 2, bw, kControlH };
        if (p.newer) l.newerRect = { page.x + kMargin, above ? bottom : bottom + (h - nh) / 2, nw, nh };
    }
    l.message = wrapText(p.message, inner, 4, inFont(measure, CU_FONT_LABEL));
    if (!l.message.lines.empty()) {
        bottom -= 8 + height(l.message);
        l.messageRect = { page.x + kMargin, bottom, inner, height(l.message) };
    }
    if (bottom < page.y + page.h) bottom -= 8;
    l.view = { page.x, top, page.w, std::max(0.f, bottom - top) };
    return l;
}

Hit openedHitAt(const Content& c, const OpenedLayout& l, const Body& b, float offset, CuPoint p, const MeasureFont& measure)
{
    const RoundPage& page = *c.data().opened;
    if (inside(l.back, p)) return { Hit::On::Back };
    if (inside(l.putBack, p)) return { Hit::On::PutBack, page.line.id };
    if (!inside(l.view, p)) return {};
    const float dy = l.view.y - offset;
    const auto [first, last] = visibleItems(b, offset, l.view.h);
    for (size_t n = first; n < last; ++n) {
        const Item& i = b.items[n];
        if (i.kind == Kind::Header && inside(headerParts(page.changes[i.change], b, i, dy, measure).bar, p)) return { Hit::On::Toggle, page.changes[i.change].id };
        if (i.kind == Kind::Dial && inside(dialParts(page.changes[i.change], b, i, dy, measure).openButton, p)) return { Hit::On::OpenPlugin, page.changes[i.change].id, i.row };
    }
    return {};
}

Tip openedTipAt(const Content& content, const OpenedLayout& l, const Body& b, float offset, CuPoint p, const MeasureFont& measure)
{
    Tip t;
    const RoundPage& page = *content.data().opened;
    if (tipOf(l.message, l.messageRect, page.message, p, t) || !inside(l.view, p)) return t;
    const float dy = l.view.y - offset;
    const auto [first, last] = visibleItems(b, offset, l.view.h);
    for (size_t n = first; n < last && t.text.empty(); ++n) {
        const Item& i = b.items[n];
        const CuRect r = wrappedRect(b, i, dy);
        if (!inside({ 0, r.y, b.w, r.h }, p)) continue;
        if (i.kind == Kind::Title) tipOf(i.text, r, page.line.title, p, t);
        if (i.kind == Kind::About) tipOf(i.text, r, page.line.about, p, t);
        if (i.kind == Kind::Totals) tipOf(i.text, r, page.totals, p, t);
        if (i.kind < Kind::Header) continue;
        const Change& c = page.changes[i.change];
        switch (i.kind) {
        case Kind::Header: {
            const HeaderParts h = headerParts(c, b, i, dy, measure);
            if (h.title.cut && inside(h.title.rect, p)) t = { c.title, h.title.rect };
            else tipOf(h.state, p, t);
            break;
        }
        case Kind::Text: {
            const TextParts r2 = textParts(c.rows[i.row], b, i, dy, measure);
            for (const TextBox* x : { &r2.label, &r2.oldValue, &r2.newValue }) if (tipOf(*x, p, t)) break;
            break;
        }
        case Kind::Dial: {
            const DialParts d = dialParts(c, b, i, dy, measure);
            if (inside(d.openButton, p)) t = { own(texts::kOpenPlugin), d.openButton };
            for (const TextBox* x : { &d.parameter, &d.values[0], &d.values[1] }) if (tipOf(*x, p, t)) break;
            break;
        }
        case Kind::Name: tipOf(i.text, r, c.title, p, t); break;
        case Kind::Note: tipOf(i.text, r, c.note, p, t); break;
        case Kind::Warning: tipOf(i.text, r, warningOf(c), p, t); break;
        case Kind::Message: tipOf(i.text, r, messageOf(c), p, t); break;
        default: break;
        }
    }
    return t;
}

}  // namespace cunductor::panel
