#include "content.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "cunductor/panel_texts.h"
#include "text.h"

namespace cunductor::panel {
namespace {

using S = ChangeState;
using namespace texts;

std::string cleanName(const std::string& s)
{
    std::string c = cleanText(s, kNameMax);
    return c.empty() ? own(kNoName) : c;
}

RowValue cleanValue(const RowValue& v, bool dial)
{
    RowValue c;
    c.place = std::isfinite(v.place) ? std::clamp(v.place, 0.0, 1.0) : 0.0;
    c.text = cleanText(v.text, kDisplayMax);
    if (c.text.empty() && dial) {           // a plug-in without a text for its value
        char buf[32];
        std::snprintf(buf, sizeof buf, "%.3f", c.place);
        c.text = buf;
    }
    return c;
}

DetailRow cleanRow(const DetailRow& r)
{
    DetailRow c;
    // A dial without both places would show one that nobody gave.
    c.kind = r.oldValue && r.newValue ? r.kind : DetailRow::Kind::Text;
    const bool dial = c.kind == DetailRow::Kind::Dial;
    c.label = dial ? cleanName(r.label) : cleanText(r.label, kNameMax);
    if (r.oldValue) c.oldValue = cleanValue(*r.oldValue, dial);
    if (r.newValue) c.newValue = cleanValue(*r.newValue, dial);
    return c;
}

Change cleanChange(const Change& in, size_t& rowsLeft)
{
    Change c = in;
    c.title = cleanName(in.title);
    c.summary = cleanText(in.summary, kNameMax);
    c.note = cleanText(in.note, kNoteMax);
    c.warning = cleanText(in.warning, kNoteMax);
    c.message = cleanText(in.message, kMessageMax);
    if (in.reached) c.reached = cleanValue(*in.reached, false);
    c.rows.clear();
    const size_t n = std::min({ in.rows.size(), kRowsMax, rowsLeft });
    for (size_t i = 0; i < n; ++i) c.rows.push_back(cleanRow(in.rows[i]));
    c.moreRows = in.moreRows + in.rows.size() - n;
    rowsLeft -= n;
    return c;
}

RoundLine cleanLine(const RoundLine& in)
{
    return { in.id, cleanName(in.title), cleanText(in.about, kNameMax), cleanText(in.state, kDisplayMax), in.look };
}

bool isDial(const DetailRow& r) { return r.kind == DetailRow::Kind::Dial; }
std::string join(const std::string& a, const std::string& b) { return a.empty() ? b : b.empty() ? a : a + " " + b; }

}  // namespace

bool Content::set(const PanelView& v)
{
    if (v == given_) return false;
    given_ = v;
    v_ = {};
    v_.mode = v.mode;
    v_.elsewhere = v.elsewhere;
    v_.audioCheck = v.audioCheck;
    v_.marks = v.marks;
    v_.permission = v.permission;
    v_.workHint = cleanText(v.workHint, 64);
    v_.failed = v.failed;
    v_.editing = v.editing;
    v_.graceSeconds = v.graceSeconds;
    v_.showProgress = v.showProgress;
    v_.waitsFor = cleanText(v.waitsFor, kMessageMax);
    v_.permission.who = cleanText(v.permission.who, kDisplayMax);
    v_.permission.what = cleanText(v.permission.what, kMessageMax);
    for (const RoundLine& r : v.rounds) v_.rounds.push_back(cleanLine(r));
    paragraphs_.clear();
    if (!v.opened) return true;
    const RoundPage& in = *v.opened;
    RoundPage p;
    p.line = cleanLine(in.line);
    p.totals = cleanText(in.totals, kNoteMax);
    p.offersBack = in.offersBack;
    p.backWorks = in.backWorks;
    p.newer = in.newer;
    p.message = cleanText(in.message, kMessageMax);
    size_t rowsLeft = kAllRowsMax, left = kSummaryMax;
    for (const Change& c : in.changes) p.changes.push_back(cleanChange(c, rowsLeft));
    for (size_t at = 0; at < in.summary.size() && left;) {
        const size_t end = std::min(in.summary.find('\n', at), in.summary.size());
        std::string s = cleanText(std::string_view(in.summary).substr(at, end - at), left);
        left -= std::min(left, s.size());
        if (!s.empty()) paragraphs_.push_back(std::move(s));
        at = end + 1;
    }
    v_.opened = std::move(p);
    return true;
}

bool Content::unfolded(const Change& c) const
{
    const auto his = folds_.find(c.id);
    if (his != folds_.end()) return his->second;
    return warns(c) || (v_.opened && v_.opened->changes.size() == 1);
}

void Content::toggle(uint64_t change)
{
    if (!v_.opened) return;
    for (const Change& c : v_.opened->changes)
        if (c.id == change) {
            folds_[change] = !unfolded(c);
            return;
        }
}

std::optional<size_t> Content::atWork() const
{
    if (!v_.opened) return std::nullopt;
    for (size_t i = 0; i < v_.opened->changes.size(); ++i)
        if (const S s = v_.opened->changes[i].state; s == S::Running || s == S::PuttingBack) return i;
    return std::nullopt;
}

std::string headingOf(const Permission& p)
{
    using P = Permission::State;
    if (p.working) return p.who.empty() ? own(kWorking) : own(kIsWorking, p.who);
    switch (p.state) {
    case P::Off: return own(kSharingOff);
    case P::ReadOnly: return own(kReadOnly);
    case P::Asked: return own(kAsks, p.who.empty() ? own(kAnAiClient) : p.who);
    case P::Allowed: return p.who.empty() ? own(kRoundAllowed) : own(kRoundAllowedOf, p.who);
    case P::GoAhead: return own(kGoAhead);
    }
    return {};
}

std::string lineOf(const Permission& p)
{
    if (p.working || p.state == Permission::State::Asked) return p.what;
    return p.state == Permission::State::Off ? own(kWhereSharing) : std::string();
}

bool warns(const Change& c)
{
    return c.state == S::DoneOther || c.state == S::DonePart || c.state == S::Failed || c.state == S::Unknown || c.state == S::Kept || c.state == S::ChangedSince;
}

bool dimmed(const Change& c) { return c.state == S::Waiting || c.state == S::PutBack; }

std::string stateText(const Change& c)
{
    switch (c.state) {
    case S::Waiting:
    case S::Done: break;
    case S::Running: return own(kWorking);
    case S::DoneOther: return own(kOtherValue);
    case S::DonePart: return own(kInPart);
    case S::Failed: return own(kFailed);
    case S::Unknown: return own(kNotCertain);
    case S::PuttingBack: return own(kPuttingBack);
    case S::PutBack: return own(kPutBack);
    case S::Kept: return own(kNotPutBack);
    case S::ChangedSince: return own(kChangedSince);
    }
    if (c.effect == Effect::Delete) return c.state == S::Done ? own(kDeleted) : own(kDeletes);
    if (c.effect == Effect::Overwrite) return c.state == S::Done ? own(kOverwritten) : own(kOverwrites);
    return c.summary;
}

std::string messageOf(const Change& c)
{
    const bool onDial = std::any_of(c.rows.begin(), c.rows.end(), isDial);
    const std::string now = c.reached && !onDial && !c.reached->text.empty() ? own(kNowIs, c.reached->text) : "";
    return join(c.message.empty() && c.state == S::Unknown ? own(kLookYourself) : c.message, now);
}

DialPair dialOf(const Change& c, size_t row)
{
    const RowValue& was = *c.rows[row].oldValue;
    const RowValue& wanted = *c.rows[row].newValue;
    const bool first = std::none_of(c.rows.begin(), c.rows.begin() + static_cast<std::ptrdiff_t>(row), isDial);
    const RowValue* now = c.reached && first ? &*c.reached : nullptr;       // the change has one value, for its first dial
    if (c.state == S::Waiting || c.state == S::Running)
        return { { own(kNow), was.text, false, was.place }, { own(kNew), wanted.text, true, wanted.place } };
    if (c.state == S::PutBack) {
        const RowValue& is = now ? *now : was;
        return { { own(kWas), wanted.text, false, wanted.place }, { own(kNow), is.text, true, is.place } };
    }
    if (!now && c.state != S::Done && c.state != S::PuttingBack)            // nobody knows the value
        return { { own(kBefore), was.text, false, was.place }, { own(kAsked), wanted.text, false, wanted.place } };
    const RowValue& is = now ? *now : wanted;
    return { { own(kBefore), was.text, false, was.place }, { own(kNow), is.text, true, is.place } };
}

}  // namespace cunductor::panel
