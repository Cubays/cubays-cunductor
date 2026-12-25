// {"kind":"insert.move","plugin":"p-..","slot":1}
// Put back is the order of all inserts as it was. Never Cubase's Undo of a move: that loads every insert of the channel anew.
#include <algorithm>

#include "cunductor/texts.h"
#include "chain_step.h"
#include "cunductor/insert_order.h"
#include "list.h"
#include "plug.h"

namespace cunductor::requests {
namespace {

using Order = std::vector<uint64_t>;        // what the insert slots hold, up to the last used one

class MoveStep final : public ChainStep {
public:
    MoveStep(PlugRef plug, int to, std::shared_ptr<int> crossed, edit::Description what)
        : ChainStep(std::move(what)), plug_(std::move(plug)), to_(to), crossed_(std::move(crossed)) {}

    edit::Check check() override
    {
        if (const Words other = otherTrack(*plug_->track); !other.empty()) return changed(other);
        deviceMeant(*plug_);
        const std::optional<int> from = slot();
        if (!from) return { edit::Check::Verdict::Refuse, edit::Refusal::PluginReplaced, {} };
        return checkOf(host::moveInsert(channelNow(*plug_->track), *from, to_, deviceNow(*plug_), true));
    }
    std::optional<bool> there() override
    {
        const Order now = order();
        if (now == left_) return true;
        return now == was_ ? std::optional(false) : std::nullopt;
    }
    edit::Check checkPutBack(bool over) override
    {
        const Order now = order();
        if (now == was_) return nothingThere();
        alone_ = false;
        if (now == left_) return checkOf(host::orderInserts(channelNow(*plug_->track), was_, true));
        if (!deviceNow(*plug_)) return { edit::Check::Verdict::Refuse, edit::Refusal::PluginReplaced, {} };
        const std::optional<int> at = slot();
        if (!over) return withHis(refuses(say("the order of the inserts was changed"), edit::Refusal::HasChanged), { at ? slotName(*at) : say("not on the track"), {} });
        if (!at || *at == from_) return nothingThere();
        alone_ = true;                      // the others stay as he has put them
        return withHis(checkOf(host::moveInsert(channelNow(*plug_->track), *at, from_, deviceNow(*plug_), true)), { slotName(*at), {} });
    }

protected:
    edit::Progress go(bool backwards, int) override
    {
        const uint64_t channel = channelNow(*plug_->track);
        if (backwards && !alone_) return progressOf(host::orderInserts(channel, was_, false));
        const std::optional<int> from = slot();
        if (!from) return { edit::Progress::Status::Nothing, say("the plug-in is not there any more") };
        if (backwards) return progressOf(host::moveInsert(channel, *from, from_, deviceNow(*plug_), false));
        from_ = *from;
        was_ = left_ = order();
        const host::ChainWritten w = host::moveInsert(channel, *from, to_, deviceNow(*plug_), false, crossed_.get());
        left_ = order();
        return progressOf(w);
    }
    std::optional<edit::Reading> read(bool backwards) override
    {
        const std::optional<int> at = slot();
        if (!at) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, {} };
        const edit::Value shown{ slotName(*at), {} };
        if (backwards) return edit::Reading{ (alone_ ? *at == from_ : order() == was_) ? edit::Result::Applied : edit::Result::DifferentValue, shown, {} };
        left_ = order();
        return edit::Reading{ *at == to_ ? edit::Result::Applied : edit::Result::DifferentValue, shown, {} };
    }

private:
    Order order() { return host::insertOrder(channelNow(*plug_->track)); }
    std::optional<int> slot()
    {
        const uint64_t channel = channelNow(*plug_->track), device = deviceNow(*plug_);
        return channel && device ? host::slotOf(channel, device) : std::nullopt;
    }

    const PlugRef plug_;
    const int to_;
    const std::shared_ptr<int> crossed_;        // how many plug-ins came to the other side of the fader
    Order was_, left_;
    int from_ = 0;                              // where it stood
    bool alone_ = false;                        // the put back moves only this one
};

} // namespace

MadeStep insertMove(const Json& args, TaskDraft& draft)
{
    if (args["plugin"].str().empty() || !args["slot"].isInt()) return noStep("bad_step", "It needs \"plugin\" and \"slot\", a number from 1.");
    if (const std::string why = host::moveMissing(); !why.empty()) return noStep("unavailable", "This cannot be done here: " + why + '.');
    const InsertMeant insert = insertMeant(args["plugin"].str(), draft, false);
    if (!insert.plug) return noStep(insert.reason, insert.why);
    if (takenOut(insert.plug->device, draft)) return noStep("twice", "An earlier step of this task takes \"" + insert.now.name + "\" out.");
    const int slots = host::insertSlots(channelNow(*insert.plug->track));
    const int to = (int)std::clamp<int64_t>(args["slot"].intOr(0), 0, slots + 1) - 1;
    if (to < 0 || to >= slots) return noStep("no_slot", "The track has the insert slots 1 to " + std::to_string(slots) + '.');
    if (!draft.claim("move " + std::to_string(insert.plug->device))) return noStep("twice", "An earlier step of this task moves this plug-in already.");
    if (to == insert.plug->slot) {
        // Another move on the track may have shifted it by then.
        if (auto no = afterMove(insert.plug->track, draft)) return std::move(*no);
        return noStep("no_change", '"' + insert.now.name + "\" is in slot " + std::to_string(to + 1) + " already.");
    }
    markMoved(insert.plug->track, draft);
    edit::Description d;
    d.replaces = true;
    d.noun = say("insert place");
    d.target = { insert.plug->track->label, insert.label, say("Slot") };
    d.old.text = slotName(insert.plug->slot);
    d.wanted.text = slotName(to);
    const auto crossed = std::make_shared<int>(0);
    const auto found = [crossed] {
        Json out = Json::object();
        if (*crossed) out.set("crossed_fader", std::to_string(*crossed) + " plug-in(s) came to the other side of the channel's fader, before or after it");
        return out;
    };
    draft.touches(insert.plug->track);
    return { std::make_unique<MoveStep>(insert.plug, to, crossed, std::move(d)), [plug = insert.plug] { showWindow(*plug); }, {}, {}, {}, {}, {}, found };
}

} // namespace cunductor::requests
