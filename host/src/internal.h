// Shared by the sources of this piece only.
#pragma once
#include <cubays/cubays.h>

#include "cunductor/session_ids.h"
#include "cunductor/words.h"

namespace cunductor::host {

extern const CuHost* H;
extern SessionIds g_trackIds;
extern SessionIds g_pluginIds;

uint32_t session();             // another number after every project switch

bool startTimer();
void stopTimer();

void startMixer(const CuHost* h);
void startMeters(const CuHost* h);         // first: the core has its hook from then on, before any of ours
void stopMeters();
void startChain(const CuHost* h);
void startModulation(const CuHost* h);      // after startChain
void startQuickControls(const CuHost* h);
void startColors(const CuHost* h);
void startAutomation(const CuHost* h);
void startProject(const CuHost* h);
void startHistory(const CuHost* h);
void startCommands(const CuHost* h);
void startRows();
void startSong(const CuHost* h);
void startMixdown(const CuHost* h);
void stopMixdown();
void startSampler(const CuHost* h);         // after startArrange
void stopSampler();
void startGlobal(const CuHost* h);
void startAudio(const CuHost* h);           // after startArrange
void stopAudio();
void startExpression(const CuHost* h);
void stopExpression();
void startPatterns(const CuHost* h);
void stopPatterns();
void startTime(const CuHost* h);            // after startArrange
void newEventIds(uint32_t number);          // see SessionIds::newSession
void stopWatch();
void stopSongJobs();
void startPointing(const CuHost* h);
void startSharing();
void settingChanged(const char* key);

std::string cubasesWord(const char* english);           // in the language it shows, "" = it cannot say
// uiLanguage: what Cubays says. windows: the LANGID of its own language.
Language languageFor(const std::string& uiLanguage, const std::string& wordForJapanese, uint16_t windows);

} // namespace cunductor::host
