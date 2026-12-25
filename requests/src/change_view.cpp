#include "change_view.h"

#include <algorithm>

#include "cunductor/counted.h"
#include "cunductor/texts.h"
#include "task_result.h"

namespace cunductor::requests {
namespace {

using edit::Refusal;
using edit::Result;
using edit::State;

constexpr size_t kMostAlong = 20;          // rows of what moves along

RowValue rowValue(const edit::Value& v)
{
    return { v.text.shown(), std::clamp(v.normalized.value_or(0), 0.0, 1.0) };
}

// "Threshold, Compressor on Vocals" for track, plug-in and parameter: all there is to see of a change that is folded up.
Words titleOf(const std::vector<Words>& target)
{
    Words s;
    for (size_t i = target.size(); i-- > 0;) {
        if (target[i].empty()) continue;
        if (s.empty()) s = target[i];
        else s = i + 2 == target.size() && i > 0 ? say(texts::kPair, s, target[i]) : say("{0} on {1}", s, target[i]);
    }
    return s;
}

void describe(const edit::Description& d, Change& c)
{
    c.title = (d.title.empty() ? titleOf(d.target) : d.title).shown();
    c.warning = sentence(d.warning).shown();
    c.note = d.note.shown();
    c.canPutBack = d.canPutBack;
    const bool dial = d.old.normalized && d.wanted.normalized;
    // An old value that is shown and can come back is a change, not a loss.
    c.effect = d.action == edit::Action::Delete ? Effect::Delete
             : d.action == edit::Action::Create ? Effect::Create
             : d.overwrites || (d.replaces && (d.old.text.empty() || d.wanted.text.empty()) && !dial) ? Effect::Overwrite : Effect::Change;
    const bool make = d.action == edit::Action::Create;
    const Words& brief = d.brief.empty() ? d.wanted.text : d.brief;
    Words summary = d.wanted.text;
    if (make) summary = d.count < 2 ? brief : brief.empty() ? plural(d.count, d.noun) : say(texts::kPair, plural(d.count, d.noun), brief);
    else if (d.overwrites) summary = brief;
    else if (d.count > 1 && d.along.empty()) summary = plural(d.count, d.noun);
    else if (!d.old.text.empty() || dial) summary = say(texts::kBecomes, d.old.text, d.wanted.text);
    if (!d.along.empty()) summary = say("{0}, {1} more along", summary, d.along.size());
    c.summary = summary.shown();
    if (dial || !d.old.text.empty() || !d.wanted.text.empty()) {
        DetailRow row;
        row.kind = dial ? DetailRow::Kind::Dial : DetailRow::Kind::Text;
        row.label = (make ? plural(d.count, d.noun) : d.target.empty() ? Words() : d.target.back()).shown();
        if (dial || !d.old.text.empty()) row.oldValue = rowValue(d.old);
        if (dial || !d.wanted.text.empty()) row.newValue = rowValue(d.wanted);
        c.rows.push_back(std::move(row));
    }
    for (size_t i = 0; i < d.along.size() && i < kMostAlong; ++i)
        c.rows.push_back({ DetailRow::Kind::Text, d.along[i].name.shown(), rowValue(d.along[i].old), RowValue{ say("moves along").shown() } });
    if (d.along.size() > kMostAlong) c.moreRows = d.along.size() - kMostAlong;
}

void stand(const edit::StepRecord& s, const edit::Description& what, Change& c)
{
    const bool back = s.back.running || s.back.result != Result::None || s.back.refusal != Refusal::None;
    const edit::Attempt& a = back ? s.back : s.apply;
    if (a.refusal != Refusal::None) c.message = sentenceOf(a.refusal, a.detail).shown();
    else c.message = sentence(a.detail).shown();
    if (a.running) {
        c.state = back ? ChangeState::PuttingBack : ChangeState::Running;
        c.message = sentence(a.doing).shown();
    } else if (goneSince(s) && s.replaced) {
        c.state = ChangeState::ChangedSince;
        return;
    } else if (undoneByHim(s)) {
        c.state = ChangeState::PutBack;
        c.message = (what.action == edit::Action::Create ? say("Not in the project any more.") : say("Undone or changed since.")).shown();
        return;
    } else if (back && !s.inPlace()) {
        c.state = ChangeState::PutBack;
        if (tookHis(s)) c.message = say("You had changed this ({0}). Put back anyway.", s.back.his->text).shown();
    } else if (back) {
        const Left left = leftOf(s);
        c.state = left == Left::Ours ? ChangeState::Kept : left == Left::Changed ? ChangeState::ChangedSince : ChangeState::Unknown;
        c.message = whyLeft(s).shown();
    } else {
        switch (a.result) {
        case Result::None: c.state = a.refusal == Refusal::None ? ChangeState::Waiting : ChangeState::Failed; break;
        case Result::Applied: c.state = ChangeState::Done; break;
        case Result::DifferentValue: c.state = ChangeState::DoneOther; break;
        case Result::Partly: c.state = ChangeState::DonePart; break;
        case Result::TakenBack:
        case Result::NotConfirmed: c.state = ChangeState::Failed; break;
        case Result::Unknown: c.state = ChangeState::Unknown; break;
        case Result::NothingThere: c.state = ChangeState::PutBack; break;
        }
    }
    if (c.state == ChangeState::Failed && c.message.empty()) c.message = say("Does not show in Cubase.").shown();
    // Done with another text: the plug-in shows the value differently from what was asked for.
    const bool asAsked = c.state == ChangeState::PutBack || (c.state == ChangeState::Done && a.reached && a.reached->text == what.wanted.text);
    if (back && s.inPlace() && !a.over && a.his) c.reached = rowValue(*a.his);
    else if (a.reached && !asAsked) c.reached = rowValue(*a.reached);
}

} // namespace

Change changeOf(const edit::Receipt& r, size_t step)
{
    const edit::ShownStep& shown = r.shown.steps[step];
    Change c;
    describe(shown.what, c);
    stand(r.steps[step], shown.what, c);
    if (r.state == State::Refused && r.failedStep == step) {
        c.state = ChangeState::Failed;
        c.message = sentenceOf(r.refusal, r.detail).shown();
    }
    return c;
}

bool listed(const edit::Receipt& r, size_t step)
{
    if (r.state == State::Open || r.state == State::Running || r.failedStep == step) return true;
    const edit::Attempt& a = r.steps[step].apply;
    return a.running || a.result != Result::None || a.refusal != Refusal::None;
}

} // namespace cunductor::requests
