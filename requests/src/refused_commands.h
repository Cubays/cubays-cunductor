// Which of Cubase's own commands are not run for a client, by the names they have in a running Cubase: Key Commands.xml still has some
// under an older category. tools/check_commands.py holds this against the real list: a name that is not there any more, and names that
// look as if they belonged here.
#pragma once

namespace cunductor::requests {

enum class Refused {
    Window,         // opens a window or a dialog, or a field he would have to type into
    Project,        // opens, saves, closes, imports or exports, or ends Cubase
    Recording,
    Own,            // of Cubays and its mods
    Undo,           // the last change goes, whoever made it
};

struct RefusedCommand {
    const char* category;
    const char* name;       // "*" = all of the category
    Refused why;
};

inline constexpr RefusedCommand kRefused[] = {
    { "Cubays", "*", Refused::Own },
    { "File", "*", Refused::Project },
    { "Import", "*", Refused::Project },
    { "Export", "*", Refused::Project },
    { "Audio Export", "*", Refused::Project },
    { "Hub", "*", Refused::Project },
    { "Windows", "Close All", Refused::Project },
    { "WaveLab Exchange", "*", Refused::Project },
    { "Transport", "Record", Refused::Recording },
    { "Transport", "Start Record at Left Locator", Refused::Recording },

    { "Edit", "Undo", Refused::Undo },
    { "Edit", "Redo", Refused::Undo },
    { "MixConsole History", "Undo MixConsole Step", Refused::Undo },
    { "MixConsole History", "Redo MixConsole Step", Refused::Undo },

    { "Help", "*", Refused::Window },
    { "Analyze", "*", Refused::Window },
    { "Devices", "*", Refused::Window },
    { "HeadTracking", "*", Refused::Window },
    { "VRPlayerRemote", "*", Refused::Window },
    { "Stem Separation", "*", Refused::Window },
    { "VST Connect PRO", "*", Refused::Window },
    { "VST Connect SE", "*", Refused::Window },
    { "Process Plug-in", "*", Refused::Window },
    { "Edit", "History", Refused::Window },
    { "Edit", "Preferences", Refused::Window },
    { "Edit", "Key Commands", Refused::Window },
    { "Edit", "Repeat", Refused::Window },
    { "Edit", "Insert Bars", Refused::Window },
    { "Edit", "Edit Info Line", Refused::Window },
    { "Edit", "Edit Channel Settings", Refused::Window },
    { "Edit", "Edit Channel Panner", Refused::Window },
    { "Edit", "Edit VST Instrument", Refused::Window },
    { "Edit", "Freeze/Unfreeze Selected Tracks", Refused::Window },
    { "Edit", "Project Logical Editor", Refused::Window },
    { "Edit", "Apply Project Logical Preset", Refused::Window },
    { "MIDI", "Apply Logical Preset", Refused::Window },
    { "Tool", "Popup Tools", Refused::Window },
    { "Edit", "Set Spacer between Selected Events", Refused::Window },
    { "Edit", "Find Track/Channel", Refused::Window },
    { "Edit", "Process Tempo", Refused::Window },
    { "Audio", "Detect Silence", Refused::Window },
    { "Audio", "Bounce", Refused::Window },
    { "Audio", "Minimize File", Refused::Window },
    { "Audio", "Find Selected in Pool", Refused::Window },
    { "Audio", "Set Tempo From Event", Refused::Window },
    { "Audio", "Set Definition From Tempo", Refused::Window },
    { "Audio", "Generate Harmony Voices", Refused::Window },
    { "Audio", "Convert Tracks: Multi-Channel to Mono", Refused::Window },
    { "Audio", "Convert Tracks: Mono to Multi-Channel", Refused::Window },
    { "Marker", "Add and Edit Position Marker on Selected Track", Refused::Window },
    { "Marker", "Add and Edit Cycle Marker on Selected Track", Refused::Window },
    { "Marker", "Add and Edit Position Marker", Refused::Window },
    { "Marker", "Add and Edit Cycle Marker", Refused::Window },
    { "Transport", "Panel", Refused::Window },
    { "Edit", "Input Tempo", Refused::Window },
    { "Edit", "Input Time Signature", Refused::Window },
    { "Transport", "Input Position", Refused::Window },
    { "Transport", "Input Left Locator", Refused::Window },
    { "Transport", "Input Right Locator", Refused::Window },
    { "Transport", "Input Locator Duration", Refused::Window },
    { "Transport", "Input Punch In Position", Refused::Window },
    { "Transport", "Input Punch Out Position", Refused::Window },
    { "Score Editor", "Change Instrument Type for Selected Track", Refused::Window },
    { "Score Editor", "Explode", Refused::Window },
    { "Media", "Import from Audio CD", Refused::Window },
    { "Media", "Import Medium", Refused::Window },
    { "Media", "Search MediaBay", Refused::Window },
    { "Media", "Select Media Types", Refused::Window },
    { "Media", "Create New Folder", Refused::Window },
    { "Media", "Converter", Refused::Window },
    { "Media", "Empty Trash", Refused::Window },
    { "Media", "Remove Unused Media", Refused::Window },
    { "Media", "Remove Missing Files", Refused::Window },
    { "Media", "Prepare Archive", Refused::Window },
    { "Media", "Set Record Folder", Refused::Window },
    { "Zoom", "Zoom Tracks N Rows", Refused::Window },
    { "Zoom", "Zoom N Tracks", Refused::Window },
    { "Project", "Colors", Refused::Window },
    { "Project", "Set Timecode", Refused::Window },
    { "Project", "Notepad", Refused::Window },
    { "Project", "Tempo Detection", Refused::Window },
    { "Project", "Tap Tempo", Refused::Window },
    { "AddTrack", "Audio Mono", Refused::Window },
    { "AddTrack", "Audio", Refused::Window },
    { "AddTrack", "Instrument", Refused::Window },
    { "AddTrack", "Sampler", Refused::Window },
    { "AddTrack", "Drum", Refused::Window },
    { "AddTrack", "MIDI", Refused::Window },
    { "AddTrack", "FX Channel", Refused::Window },
    { "AddTrack", "Group Channel", Refused::Window },
    { "AddTrack", "VCA Fader", Refused::Window },
    { "AddTrack", "From Track Presets", Refused::Window },
    { "AddTrack", "Folder", Refused::Window },
    { "AddTrack", "Ruler", Refused::Window },
    { "AddTrack", "Marker", Refused::Window },
    { "Project", "Remove Selected Tracks", Refused::Window },       // asks before it deletes
    { "Mixer", "Remove All Deactivated/Bypassed Inserts from Project", Refused::Window },
    { "Mixer", "Add Track To Selected: Group Channel", Refused::Window },
    { "Mixer", "Add Track To Selected: FX Channel", Refused::Window },
    { "Mixer", "Add Track To Selected: VCA Fader", Refused::Window },
    { "Mixer", "Add Insert Effect to Selected Channel", Refused::Window },
    { "Mixer", "Load FX Chain Preset for Selected Channel", Refused::Window },
    { "Mixer", "File: Save Selected Channels", Refused::Window },
    { "Mixer", "File: Load Selected Channels", Refused::Window },
    { "Mixer", "Link Channels", Refused::Window },
    { "Editors", "Set up Editor Preferences", Refused::Window },
    { "Direct Offline Processing", "Direct Offline Processing", Refused::Window },
    { "Direct Offline Processing", "Add Process", Refused::Window },
    { "Direct Offline Processing", "Add Plug-in", Refused::Window },
    { "Direct Offline Processing", "Make All Permanent", Refused::Window },
    { "MIDI", "Transpose", Refused::Window },
    { "MIDI", "Merge MIDI", Refused::Window },
    { "MIDI", "Velocity", Refused::Window },
    { "MIDI", "Delete Notes", Refused::Window },
    { "MIDI", "Restrict Polyphony", Refused::Window },
    { "MIDI", "Dissolve Part", Refused::Window },
    { "MIDI", "Logical Editor", Refused::Window },
    { "MIDI", "Merge Tempo from Tapping", Refused::Window },
    { "MIDI", "Edit Lyric", Refused::Window },
    { "MIDI", "Project Input Transformer", Refused::Window },
    { "MIDI", "Extract MIDI", Refused::Window },
    { "Chords", "Map to Chord Track", Refused::Window },
    { "Channel & Track Visibility", "Create Track Visibility Configuration", Refused::Window },
    { "Workspaces", "New", Refused::Window },
    { "Workspaces", "Organize", Refused::Window },
};

// Not what the rows above and the rules in commands.cpp would say.
inline constexpr RefusedCommand kNotRefused[] = {
    { "Devices", "MixConsole Lower Zone", Refused::Window },
    { "Devices", "Restart Audio Driver", Refused::Window },
    { "Editors", "Open In-Place Editor", Refused::Window },
};

} // namespace cunductor::requests
