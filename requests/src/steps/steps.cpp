#include <algorithm>
#include <iterator>
#include <string_view>

#include "cunductor/plugin_state.h"
#include "cunductor/unseen.h"
#include "list.h"
#include "shared_read.h"

namespace cunductor::requests {
namespace {

const struct {
    const char* kind;
    MadeStep (*make)(const Json&, TaskDraft&);
} kKinds[] = {
    { "track.create", trackCreate },
    { "part.create", partCreate },
    { "notes.write", notesWrite },
    { "notes.change", notesChange },
    { "notes.delete", notesDelete },
    { "part.copy", partCopy },
    { "part.move", partMove },
    { "part.rename", partRename },
    { "part.mute", partMute },
    { "part.delete", partDelete },
    { "part.split", partSplit },
    { "part.glue", partGlue },
    { "track.rename", trackRename },
    { "track.colour", trackColour },
    { "track.move", trackMove },
    { "track.delete", trackDelete },
    { "version.create", versionCreate },
    { "version.switch", versionSwitch },
    { "version.rename", versionRename },
    { "instrument.set", instrumentSet },
    { "sound.set", soundSet },
    { "sampler.set", samplerSet },
    { "insert.add", insertAdd },
    { "insert.replace", insertReplace },
    { "insert.remove", insertRemove },
    { "insert.switch", insertSwitch },
    { "insert.bypass", insertBypass },
    { "insert.move", insertMove },
    { "send.set", sendSet },
    { "output.set", outputSet },
    { "eq.set", eqSet },
    { "pre.set", preSet },
    { "strip.set", stripSet },
    { "side_chain.set", sideChainSet },
    { "modulator.add", modulatorAdd },
    { "modulator.set", modulatorSet },
    { "modulator.remove", modulatorRemove },
    { "modulation.set", modulationSet },
    { "modulation.remove", modulationRemove },
    { "quick_control.point", quickControlPoint },
    { "quick_control.clear", quickControlClear },
    { "quick_control.set", quickControlSet },
    { "channel.copy", channelCopy },
    { "midi_out.set", midiOutSet },
    { "mix.set", mixSet },
    { "parameter.set", parameterSet },
    { "tempo.set", tempoSet },
    { "tempo.write", tempoWrite },
    { "signature.set", signatureSet },
    { "chords.write", chordsWrite },
    { "marker.create", markerCreate },
    { "marker.change", markerChange },
    { "marker.delete", markerDelete },
    { "arranger.create", arrangerCreate },
    { "arranger.change", arrangerChange },
    { "arranger.delete", arrangerDelete },
    { "audio.import", audioImport },
    { "audio.cut", audioCut },
    { "audio.move", audioMove },
    { "audio.copy", audioCopy },
    { "audio.change", audioChange },
    { "audio.stretch", audioStretch },
    { "audio_clip.set", audioClipSet },
    { "audio_curve.write", audioCurveWrite },
    { "audio_fade.shape", audioFadeShape },
    { "audio.process", audioProcess },
    { "audio.unprocess", audioUnprocess },
    { "audio.crossfade", audioCrossfade },
    { "audio.delete", audioDelete },
    { "audio.glue", audioGlue },
    { "audio.render", audioRender },
    { "audio.keep", audioKeep },
    { "audio.export", audioExport },
    { "controllers.write", controllersWrite },
    { "expression.write", expressionWrite },
    { "articulation.set", articulationSet },
    { "expression_map.set", expressionMapSet },
    { "automation.write", automationWrite },
    { "automation.copy", automationCopy },
    { "automation.change", automationChange },
    { "bars.insert", barsInsert },
    { "bars.remove", barsRemove },
    { "bars.copy", barsCopy },
    { "command.run", commandRun },
};

// These write into a part, and with it into its shared copies.
constexpr std::string_view kIntoPart[] = { "notes.write", "notes.change", "notes.delete", "controllers.write", "expression.write", "articulation.set" };

// The client hears where else that shows. Their one warning is that the part is shared, see HeardIn: without it nothing is looked for.
void tellShared(MadeStep& made, const Json& args, TaskDraft& draft)
{
    const Words warning = made.step ? made.step->describe().warning : Words();
    const Meant part = warning.empty() ? Meant{} : partMeant(args["part"].str(), draft);
    if (!part.thing || part.thing->made) return;
    const auto shared = draft.shared<host::SharedParts>();
    while (shared->next()) {}
    if (made.notes.isNull()) made.notes = Json::object();
    if (const std::vector<uint64_t> others = shared->of(part.thing->handle); !others.empty()) made.notes.set("shared_with", sharedResult(others, draft.tracks()));
    else made.notes.set("warning", warning.en());
}

} // namespace

void TaskDraft::counts(std::vector<host::Signature> signatures)
{
    if (!song()) return;
    bars.count(std::move(signatures));
    host::Song& s = **song_;
    if (const std::optional<host::Bar> last = bars.around(s.length)) s.lastBar = last->number - (s.length < last->start + host::kSamePlace && last->number > s.firstBar);
    if (const std::optional<host::Bar> first = bars.number(s.firstBar)) s.beats = first->beats, s.unit = first->unit;
}

void TaskDraft::touches(const ThingRef& thing)
{
    if (!thing) return;             // of a rack instrument
    touches([thing](host::Marked& all) {
        if (atHand(*thing)) (thing->kind == Thing::Kind::Track ? all.tracks : thing->kind == Thing::Kind::Part ? all.parts : all.events).push_back(thing->handle);
    });
}

void TaskDraft::touchesPlugin(uint64_t plugin)
{
    touches([plugin](host::Marked& all) {
        if (const uint64_t track = host::trackOfPlugin(plugin)) all.tracks.push_back(track);
    });
}

MadeStep makeStep(const Json& args, TaskDraft& draft)
{
    if (draft.alone) return noStep("bad_step", kAlone);
    const bool command = args["kind"].str() == "command.run";
    if (draft.step && command != draft.commands) return noStep("bad_step", kOnlyCommands);
    draft.commands = command;
    for (const auto& k : kKinds)
        if (args["kind"].str() == k.kind) {
            MadeStep made = k.make(args, draft);
            if (std::find(std::begin(kIntoPart), std::end(kIntoPart), args["kind"].str()) != std::end(kIntoPart)) tellShared(made, args, draft);
            return made;
        }
    return noStep("unknown_kind", "This Cunductor has no step of that kind.");
}

std::vector<std::string> stepKinds()
{
    std::vector<std::string> all;
    for (const auto& k : kKinds) all.push_back(k.kind);
    return all;
}

} // namespace cunductor::requests
