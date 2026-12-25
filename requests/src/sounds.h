// The one index of the preset files on this computer, and the files a task needs. UI thread, which never waits for the disk here.
#pragma once
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "cunductor/preset_index.h"

namespace cunductor::requests {

presets::PresetIndex& sounds();             // the first call begins to read the folders
void refreshSounds();                       // looks for new and changed files, at most once a minute
bool soundsRead();                          // it has been through them once, or begun and given up
void stopSounds();

struct SoundFile {
    presets::Entry entry;
    std::optional<presets::Preset> preset;
    presets::Why why;                       // without a preset
};
// Reads these files in the background, in place of those asked for before: a big one takes a second.
void readSoundFiles(std::vector<uint64_t> numbers);
bool soundFilesRead();
std::shared_ptr<const SoundFile> soundFile(uint64_t number);        // NULL = no such sound. One that was not asked for is read now

// A sound a step could not take, with why: until Cunductor stops it is not offered as loadable.
void soundRefused(uint64_t number, const std::string& why);
const std::string* whySoundRefused(uint64_t number);                // NULL = none has been refused

void useSoundFolders(std::vector<presets::Folder> folders);         // for tests: instead of those of this computer

std::string soundId(uint64_t number);       // "s-..", the same in every run
std::optional<uint64_t> soundNumber(const std::string& id);

} // namespace cunductor::requests
