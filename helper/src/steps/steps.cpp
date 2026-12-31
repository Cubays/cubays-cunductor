#include "list.h"

#include <algorithm>

namespace cunductor::helper::steps {

Json kindProperty(const char* kind) { return Json::object().set("type", "string").set("enum", Json::array().push(kind)); }

Json trackProperty()
{
    return Json::object().set("type", "string").set("description", "The track's id from cunductor_project or cunductor_context (t-...), or the \"as\" of an earlier track.create, for example \"$bass\".");
}

Json partProperty()
{
    return Json::object().set("type", "string").set("description", "The part's id from cunductor_notes (m-...), or the \"as\" of an earlier step that makes a part, for example \"$line\".");
}

Json asProperty(const char* example)
{
    return Json::object().set("type", "string").set("description", std::string("A name later steps of this task can use for it: $ and letters or digits, for example \"") + example + "\". The user does not see it.");
}

void placeProperties(Json& p, const char* without)
{
    p.set("above", trackProperty().set("description", "The track it goes right above, also in another folder: an id (t-...) or the \"as\" of an earlier step. Take one of \"above\", \"below\" and \"folder\"."));
    p.set("below", trackProperty().set("description", "The track it goes right below, in the same folder as that one."));
    p.set("folder", trackProperty().set("description", std::string("The folder it goes into, at the end; \"none\" = into no folder, at the end of the list. ") + without));
}

Json stepObject(const char* description, Json properties, std::initializer_list<const char*> required)
{
    Json names = Json::array();
    for (const char* r : required) names.push(r);
    return Json::object().set("type", "object").set("description", description).set("properties", std::move(properties)).set("required", std::move(names)).set("additionalProperties", false);
}

Json stepSchema()
{
    Json (*const kinds[])() = {
        trackCreate,
        partCreate,
        notesWrite,
        notesChange,
        notesDelete,
        partCopy,
        partMove,
        partRename,
        partMute,
        partDelete,
        partSplit,
        partGlue,
        trackRename,
        trackColour,
        trackMove,
        trackDelete,
        versionCreate,
        versionSwitch,
        versionRename,
        instrumentSet,
        soundSet,
        samplerSet,
        insertAdd,
        insertReplace,
        insertRemove,
        insertSwitch,
        insertBypass,
        insertMove,
        sendSet,
        outputSet,
        eqSet,
        preSet,
        stripSet,
        sideChainSet,
        modulatorAdd,
        modulatorSet,
        modulatorRemove,
        modulationSet,
        modulationRemove,
        quickControlPoint,
        quickControlClear,
        quickControlSet,
        channelCopy,
        midiOutSet,
        mixSet,
        parameterSet,
        tempoSet,
        tempoWrite,
        signatureSet,
        chordsWrite,
        markerCreate,
        markerChange,
        markerDelete,
        arrangerCreate,
        arrangerChange,
        arrangerDelete,
        audioImport,
        audioCut,
        audioMove,
        audioCopy,
        audioChange,
        audioStretch,
        audioClipSet,
        audioCurveWrite,
        audioFadeShape,
        audioProcess,
        audioUnprocess,
        audioCrossfade,
        audioDelete,
        audioGlue,
        audioRender,
        audioKeep,
        audioExport,
        controllersWrite,
        expressionWrite,
        articulationSet,
        expressionMapSet,
        automationWrite,
        automationCopy,
        automationChange,
        barsInsert,
        barsRemove,
        barsCopy,
        commandRun,
    };
    Json any = Json::array();
    for (const auto& k : kinds) any.push(k());
    return Json::object().set("anyOf", std::move(any));
}

// "audio.copy(event): Copies an audio event.": the arguments it cannot do without, and the first sentence of its text.
static std::string lineOf(const Json& step)
{
    const Json& kind = step["properties"]["kind"];
    std::string needs;
    for (const Json& r : step["required"].items())
        if (r.str() != "kind") needs += (needs.empty() ? "" : ", ") + r.str();
    const std::string& text = kind["description"].str();
    return kind["enum"].items()[0].str() + '(' + needs + "): " + text.substr(0, std::min(text.find(". "), text.size() - 1) + 1);
}

Json stepLines()
{
    const Json all = stepSchema();
    Json names = Json::array();
    std::string lines = "What it does; in brackets what it cannot do without.";
    for (const Json& step : all["anyOf"].items()) {
        names.push(step["properties"]["kind"]["enum"].items()[0]);
        lines += '\n' + lineOf(step);
    }
    return Json::object().set("type", "object").set("properties", Json::object().set("kind", Json::object().set("type", "string").set("enum", std::move(names)).set("description", lines)))
        .set("required", Json::array().push("kind"));
}

Json kindSchema(const std::string& kind)
{
    const Json all = stepSchema();
    for (const Json& step : all["anyOf"].items())
        if (step["properties"]["kind"]["enum"].items()[0].str() == kind) return step;
    return {};
}

} // namespace cunductor::helper::steps
