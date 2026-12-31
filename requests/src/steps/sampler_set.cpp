// {"kind":"sampler.set","track":"$clap","file":"D:\\Drums\\clap.wav","values":[["Trigger Mode","One-Shot"],["Release","200 ms"]]}
// or "event":"e-.." instead of "file": the piece an audio event of the project plays
#include <algorithm>
#include <cmath>

#include "cunductor/audio_file.h"
#include "cunductor/clean_text.h"
#include "cunductor/mixdown.h"
#include "cunductor/render_folder.h"
#include "cunductor/song_track.h"
#include "cunductor/texts.h"
#include "curve_read.h"
#include "event_thing.h"
#include "list.h"
#include "sampler_step.h"
#include "strip_names.h"
#include "under_curve.h"

namespace cunductor::requests {
namespace {

using C = host::SamplerControl;

struct SampleMeant {
    bool render = false;
    std::string file;
    std::optional<AudioFile> is;
    double from = 0, to = 100;      // the piece that is played, percent of the file
    bool more = false;              // the event does something to the sound that is not in the file
    const char* reason = "";        // without a file
    std::string why;
};
SampleMeant sampleMeant(const Json& args, TaskDraft& draft)
{
    const auto none = [](const char* reason, std::string why) { return SampleMeant{ .reason = reason, .why = std::move(why) }; };
    SampleMeant m;
    if (!args["event"].isNull()) {
        const Meant event = eventMeant(args["event"].str(), draft);
        if (!event.thing) return none(event.reason, event.why);
        const host::AudioEvent& e = event.thing->audio->last().is;
        const host::AudioClip& clip = event.thing->audio->clip;
        if (e.isPart) return none("wrong_kind", "That is an audio part. Take one of the audio events in it, with \"file\": cunductor_audio names it.");
        if (clip.file.empty() || clip.seconds <= 0) return none("unreadable", "Cubase does not say which file this audio event plays.");
        m.file = clip.file;
        const double stretch = e.stretch > 0 ? e.stretch : 1;
        m.from = std::clamp(e.offset / stretch / clip.seconds * 100, 0.0, 100.0);
        m.to = std::clamp((e.offset + e.seconds()) / stretch / clip.seconds * 100, 0.0, 100.0);
        if (m.from < 0.01) m.from = 0;
        if (m.to > 99.99) m.to = 100;
        m.more = e.volume != 0 || e.pitch != 0 || stretch != 1 || e.fadeIn > 0 || e.fadeOut > 0 || e.volumeCurve || e.musical;
    } else {
        m.file = args["file"].str();
        if (!pathOf(m.file).is_absolute()) return none("bad_file", "\"file\" is the whole path of a WAV or AIFF file on this computer.");
    }
    m.render = host::isRender(m.file);
    if (m.render && !host::projectHasFolder()) return none("bad_file", "Cunductor deletes cached renders after a week. Save the project first or render to a permanent file.");
    if (!(m.is = readAudioFile(m.file))) return none("bad_file", "There is no WAV or AIFF file that can be read at \"" + panel::cleanText(m.file, 300) + "\". A Sampler Track takes no other files.");
    return m;
}

// Where the automation of a control is.
std::vector<host::ParameterPlace> parametersOn(uint64_t track)
{
    const std::optional<host::Plugin> sampler = host::pluginsOf(track).instrument;
    host::ParameterPlace p;
    return sampler && host::findPlugin(sampler->id, p) == host::Found::Yes ? host::parametersOf(p.plugin) : std::vector<host::ParameterPlace>();
}

void set(std::vector<SamplerChange>& values, C control, double to)
{
    if (std::none_of(values.begin(), values.end(), [&](const SamplerChange& v) { return v.name->control == control; })) values.push_back({ .name = &samplerNameOf(control), .wanted = to });
}

} // namespace

MadeStep samplerSet(const Json& args, TaskDraft& draft)
{
    const bool loads = !args["file"].isNull() || !args["event"].isNull();
    if (args["track"].str().empty() || (!args["file"].isNull() && !args["event"].isNull()) || (!loads && args["values"].items().empty()))
        return noStep("bad_step", "It needs \"track\" and at least one of \"values\" and a sound, which is either \"file\" or \"event\".");
    if (const std::string why = host::samplerMissing(); !why.empty() || !draft.song()) return noStep("unavailable", "Sampler Tracks cannot be set here: " + (why.empty() ? host::arrangeMissing() : why) + '.');
    const Meant meant = trackMeant(args["track"].str(), draft);
    if (!meant.thing) return noStep(meant.reason, meant.why);
    const ThingRef& track = meant.thing;
    if (track->type != "sampler") return noStep("wrong_kind", "This is no Sampler Track. Make one with track.create, \"type\": \"sampler\", and put its notes there.");
    const std::optional<host::SamplerSound> now = track->made ? host::SamplerSound{} : host::samplerSound(track->handle);
    if (!now) return noStep("unreadable", "Cubase does not say what is on this Sampler Track.");

    const std::string key = keyOf(track), soundClaim = "sample " + key, valuesClaim = "sampler values " + key;
    SampleMeant sound;
    if (loads) {
        sound = sampleMeant(args, draft);
        if (!sound.is) return noStep(sound.reason, sound.why);
        if (draft.claimed(soundClaim)) return noStep("twice", "An earlier step of this task gives this track a sound already.");
        if (draft.claimed(valuesClaim)) return noStep("wrong_order", "A new sound puts all values back, also those an earlier step of this task sets: put the sound first, or both into one step.");
    }
    // Repeating a render request must not reload the sound and reset its controls.
    const bool sameFile = loads && !now->missing && !now->file.empty() &&
        sameOnDisk(sound.render ? host::projectCopy(sound.file, false) : sound.file, now->file);
    const bool writes = loads && !sameFile;
    const bool fresh = writes || draft.claimed(soundClaim);     // the values it will have then are not there yet
    if (!loads && !fresh && now->file.empty()) return noStep("no_sound", "This Sampler Track has no sound yet, and a new one puts all values back: give it one with \"file\" or \"event\" in the same step.");

    std::vector<SamplerChange> values;
    const double seconds = loads ? sound.is->seconds() : now->seconds;
    for (const Json& v : args["values"].items()) {
        if (v.items().size() != 2 || !v.items()[0].isString() || !v.items()[1].isString()) return noStep("bad_step", "\"values\" is a list of [name, value], both texts: [[\"Release\", \"200 ms\"]].");
        const SamplerName* name = samplerNamed(v.items()[0].str());
        if (!name) {
            MadeStep no = noStep("bad_value", "The Sampler Control has no \"" + v.items()[0].str() + "\" that can be set here. \"choices\" has those that can.");
            no.choices = Json::array();
            for (const SamplerName& n : samplerNames()) no.choices.push(n.name);
            return no;
        }
        if (std::any_of(values.begin(), values.end(), [&](const SamplerChange& x) { return x.name == name; })) return noStep("bad_step", "\"values\" has \"" + std::string(name->name) + "\" twice.");
        const SamplerMeant to = samplerMeant(*name, v.items()[1].str(), seconds);
        if (!to.value) {
            MadeStep no = noStep("bad_value", to.why);
            if (!to.choices.items().empty()) no.choices = to.choices;
            return no;
        }
        values.push_back({ .name = name, .wanted = *to.value });
    }
    // A filter that is given a value is heard.
    if (std::any_of(values.begin(), values.end(), [](const SamplerChange& v) { return v.name->control >= C::FilterType && v.name->control <= C::Reso; })) set(values, C::Filter, 1);
    if (!args["event"].isNull()) {
        if (sound.from > 0 || sameFile) set(values, C::Start, sound.from);
        if (sound.to < 100 || sameFile) set(values, C::End, sound.to);
    }

    const std::vector<host::ParameterPlace> places = track->made ? std::vector<host::ParameterPlace>() : parametersOn(track->handle);
    std::vector<SamplerChange> left;
    for (SamplerChange& v : values) {
        const auto p = std::find_if(places.begin(), places.end(), [&](const host::ParameterPlace& x) { return x.paramName == v.name->parameter; });
        const std::string claim = p == places.end() ? "sampler " + std::string(v.name->name) + ' ' + key : "parameter " + std::to_string(p->plugin) + ' ' + std::to_string(p->param);
        if (!draft.claim(claim)) return noStep("twice", "An earlier step of this task sets \"" + std::string(v.name->name) + "\" there already.");
        const std::string value = p == places.end() ? std::string() : valueKey(p->plugin, p->param);
        if (p != places.end()) {
            v.curve = host::CurveTarget{ host::CurveKind::Parameter, 0, p->plugin, 0, p->param };
            if (curveMoves(*v.curve)) return noStep("automation_holds", heldBy(draft, value, "A curve moves \"" + std::string(v.name->name) + "\"."));
        }
        if (!fresh) {
            v.seen = host::samplerValue(track->handle, v.name->control);
            if (!v.seen) return noStep("unreadable", "Cubase does not say what \"" + std::string(v.name->name) + "\" is now.");
            if (sameSampler(*v.name, *v.seen, v.wanted)) {
                if (!value.empty()) {
                    if (auto no = curveBefore(draft, value)) return std::move(*no);
                    draft.wants(value);
                }
                continue;
            }
        }
        if (!value.empty()) draft.sets(value);
        left.push_back(std::move(v));
    }
    const auto at = [&](C control, double usual) {
        const auto v = std::find_if(left.begin(), left.end(), [&](const SamplerChange& x) { return x.name->control == control; });
        return v != left.end() ? v->wanted : fresh ? usual : host::samplerValue(track->handle, control).value_or(usual);
    };
    if (at(C::Start, 0) >= at(C::End, 100)) return noStep("bad_value", "The sound would start at its end or behind it, and not be heard: \"Sample Start\" comes before \"Sample End\".");
    if (at(C::KeyLow, 0) > at(C::KeyHigh, 127)) return noStep("bad_value", "\"Key Low\" is above \"Key High\": no key would play.");
    if (!writes && left.empty()) return noStep("no_change", "The Sampler Track is set like that already.");

    draft.touches(track);
    std::vector<size_t> needs;
    if (track->made) needs.push_back(track->step);
    std::vector<MadeStep> made;
    if (writes) {
        draft.claim(soundClaim);
        if (!places.empty()) draft.claim("sound " + std::to_string(places.front().plugin));        // parameter.set asks for it
        const std::string name = nameOfFile(sound.file);
        edit::Description d;
        d.noun = say("sample");
        d.replaces = !now->file.empty();
        d.target = { track->label };
        d.title = say("Load sample {0} on {1}", name, track->label);
        if (!now->file.empty()) d.old.text = nameOfFile(now->file);
        d.wanted.text = name;
        d.needs = needs;
        const auto copied = sound.render ? std::make_shared<std::string>() : nullptr;
        MadeStep s{ sampleStep({ track, sound.file, name, *sound.is, copied, now->file }, std::move(d), draft.edit()) };
        if (copied) s.found = [copied] {
            Json j = Json::object();
            if (!copied->empty()) j.set("copied", "The file is copied into the project's Audio folder. The track plays this copy.").set("file", *copied);
            return j;
        };
        if (sound.more) s.notes = Json::object().set("not_taken_over", "The audio event's own volume, fades, pitch and stretch: the Sampler Track plays the piece of the file as it is.");
        made.push_back(std::move(s));
        needs = { *(track->sampleStep = draft.step) };
    } else if (track->sampleStep) {
        needs = { *track->sampleStep };
    }
    if (!left.empty()) {
        draft.claim(valuesClaim);
        edit::Description d;
        d.noun = say("sampler setting");
        d.replaces = !fresh;
        d.target = { track->label, say("Sampler Control") };
        d.old.text = listed(left, true);
        d.wanted.text = listed(left, false);
        d.needs = needs;
        made.push_back({ samplerStep(track, std::move(left), std::move(d), draft.edit()) });
    }
    MadeStep first = std::move(made.front());
    for (size_t i = 1; i < made.size(); ++i) first.rest.push_back(std::move(made[i]));
    return first;
}

} // namespace cunductor::requests
