// The kinds of steps cunductor_task takes, as schemas. A new one: its own file here and one line in steps.cpp; the step itself is
// in requests.
#pragma once
#include <initializer_list>
#include <string>

#include "cunductor/json.h"

namespace cunductor::helper::steps {

Json stepSchema();                  // one element of "steps", with everything a model has to know of every kind
Json stepLines();                   // the same for the list of tools: the kinds, each with one line made from its text
Json kindSchema(const std::string& kind);       // the one with that name, null = there is none

Json trackCreate();
Json partCreate();
Json notesWrite();
Json notesChange();
Json notesDelete();
Json partCopy();
Json partMove();
Json partRename();
Json partMute();
Json partDelete();
Json partSplit();
Json partGlue();
Json trackRename();
Json trackColour();
Json trackMove();
Json trackDelete();
Json versionCreate();
Json versionSwitch();
Json versionRename();
Json instrumentSet();
Json soundSet();
Json samplerSet();
Json insertAdd();
Json insertReplace();
Json insertRemove();
Json insertSwitch();
Json insertBypass();
Json insertMove();
Json sendSet();
Json outputSet();
Json eqSet();
Json preSet();
Json stripSet();
Json sideChainSet();
Json modulatorAdd();
Json modulatorSet();
Json modulatorRemove();
Json modulationSet();
Json modulationRemove();
Json quickControlPoint();
Json quickControlClear();
Json quickControlSet();
Json channelCopy();
Json midiOutSet();
Json mixSet();
Json parameterSet();
Json tempoSet();
Json tempoWrite();
Json signatureSet();
Json chordsWrite();
Json markerCreate();
Json markerChange();
Json markerDelete();
Json arrangerCreate();
Json arrangerChange();
Json arrangerDelete();
Json audioImport();
Json audioCut();
Json audioMove();
Json audioCopy();
Json audioChange();
Json audioStretch();
Json audioClipSet();
Json audioCurveWrite();
Json audioFadeShape();
Json audioProcess();
Json audioUnprocess();
Json audioCrossfade();
Json audioDelete();
Json audioGlue();
Json audioRender();
Json audioKeep();
Json audioExport();
Json controllersWrite();
Json expressionWrite();
Json articulationSet();
Json expressionMapSet();
Json automationWrite();
Json automationCopy();
Json automationChange();
Json barsInsert();
Json barsRemove();
Json barsCopy();
Json commandRun();

// What several of them have.
Json kindProperty(const char* kind);
Json trackProperty();
Json partProperty();
Json asProperty(const char* example);
void placeProperties(Json& p, const char* without);         // "above", "below" and "folder"; `without`: where it goes when none is given
Json stepObject(const char* description, Json properties, std::initializer_list<const char*> required);
void setWhich(Json& properties);       // "part" and which of its notes are meant

} // namespace cunductor::helper::steps
