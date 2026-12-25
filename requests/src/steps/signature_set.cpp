// {"kind":"signature.set","signature":"3/4"}: for the whole song. With "bar" from that bar up to the next change, with "bars" too
// for so many, and then as before. The steps after it count bars by it.
#include <algorithm>
#include <cstdio>

#include "cunductor/counted.h"
#include "cunductor/tempo.h"
#include "lane_step.h"
#include "names.h"

namespace cunductor::requests {
namespace {

std::string signatureText(const host::Signature& s) { return std::to_string(s.beats) + '/' + std::to_string(s.unit); }

// Its places are bars, as the later ones keep theirs.
struct SignatureLane {
    using State = plan::Signatures;
    using Item = host::Signature;
    static constexpr bool checksAll = true;     // the bars of the other steps are counted by it

    static std::optional<State> read()
    {
        State s = plan::merged(host::readSignatures());
        return s.empty() ? std::nullopt : std::optional(std::move(s));
    }
    static const State& items(const State& s) { return s; }
    static double placeOf(const Item& s) { return s.bar; }
    static bool same(const Item& a, const Item& b) { return plan::same(a, b); }
    static bool whole(const State&, const State&) { return false; }

    static host::Outcome put(const State& wanted, const Span& at)
    {
        State now = host::readSignatures();
        const auto in = [](const State& all, int bar) { return std::any_of(all.begin(), all.end(), [&](const Item& s) { return s.bar == bar; }); };
        for (size_t i = now.size(); i-- > 1;)
            if (at.has(now[i].bar) && !in(wanted, now[i].bar))
                if (const host::Outcome o = host::removeSignature(now[i].bar); !o.ok) return o;
        for (const Item& s : wanted) {
            if (!at.has(s.bar) || std::any_of(now.begin(), now.end(), [&](const Item& n) { return same(n, s); })) continue;
            if (const host::Outcome o = host::setSignature(s.bar, s.beats, s.unit); !o.ok) return o;
        }
        return { true, {} };
    }
    static Words text(const State& s, const Span& at)
    {
        std::vector<Words> all = { signatureText(plan::signatureAt(s, (int)at.from)) };
        for (const Item& i : s)
            if (at.has(i.bar) && i.bar > at.from) all.push_back(signatureText(i));
        return listOf(all, 6);
    }
    static std::string record(const State&, const Span&) { return {}; }
    static Words noun() { return say("time signature"); }
    static Words nowIs(const Words& text) { return say("the {0} is {1} now", noun(), text); }
};

} // namespace

MadeStep signatureSet(const Json& args, TaskDraft& draft)
{
    const std::string& text = args["signature"].str();
    int beats = 0, unit = 0, read = 0;
    if (sscanf_s(text.c_str(), "%d/%d%n", &beats, &unit, &read) != 2 || read != (int)text.size())
        return noStep("bad_step", "It needs \"signature\", for example \"3/4\".");
    if (beats < 1 || beats > 32 || unit < 1 || unit > 32 || (unit & (unit - 1)))
        return noStep("bad_value", "Cubase has 1 to 32 beats of 1, 2, 4, 8, 16 or 32.");
    const auto lane = laneOf<SignatureLane>(draft);
    if (!lane || !draft.song()) return noStep("unavailable", "The time signature cannot be set here: " + (host::globalMissing().empty() ? std::string("it cannot be read") : host::globalMissing()) + '.');
    const plan::Signatures& now = lane->states.back();
    const host::Song& song = *draft.song();
    const Json &bar = args["bar"], &bars = args["bars"];
    if (bar.isNull() && !bars.isNull()) return noStep("bad_step", "It needs \"bar\", the first one of them.");
    const int64_t from = bar.isNull() ? now[0].bar : bar.intOr(INT64_MIN), many = bars.isNull() ? 0 : bars.intOr(0);
    if (!bar.isNull() && (from < now[0].bar || from > song.lastBar))
        return noStep("out_of_range", "The project goes from bar " + std::to_string(song.firstBar) + " to bar " + std::to_string(song.lastBar) + '.');
    if (!bars.isNull() && (many < 1 || many > 100000)) return noStep("bad_step", "\"bars\" is how many, from 1.");

    plan::Signatures wanted = bar.isNull() ? plan::Signatures{ { now[0].bar, beats, unit } } : plan::signature(now, (int)from, (int)many, beats, unit);
    // What would begin behind the last bar is not written.
    const double end = song.length;
    while (wanted.size() > 1 && wanted.back().at > end - host::kSamePlace && std::none_of(now.begin(), now.end(), [&](const auto& s) { return plan::same(s, wanted.back()); })) wanted.pop_back();

    edit::Description d;
    d.noun = say("time signature");
    const auto next = std::find_if(now.begin(), now.end(), [&](const auto& s) { return s.bar > from; });
    const Span shown{ (double)from, bar.isNull() || (!many && next == now.end()) ? plan::kWhole : many ? (double)(from + many) : (double)next->bar };
    d.old.text = SignatureLane::text(now, shown);
    d.wanted.text = SignatureLane::text(wanted, shown);
    if (bar.isNull()) {
        d.target = { say("Time signature") };
        d.title = say("Time signature {0} to {1}", d.old.text, d.wanted.text);
    } else {
        const Words range = many ? barRange((int)from, (int)(from + many - 1)) : say("from {0}", say("bar {0}", from));
        d.target = { say("Time signature"), range };
        d.title = say(texts::kPair, say("Time signature"), range);
    }
    if (!plans(*lane, wanted, d, draft)) return noStep("no_change", "The song has that time signature there already.");
    draft.counts(std::move(wanted));
    return { std::make_unique<LaneStep<SignatureLane>>(lane, std::move(d), draft.edit()) };
}

} // namespace cunductor::requests
