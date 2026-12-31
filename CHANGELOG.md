English | [简体中文](CHANGELOG.zh-CN.md) | [繁體中文](CHANGELOG.zh-TW.md) | [日本語](CHANGELOG.ja.md)

# Changelog

## 0.8.0 - 2026-12-31

### Changed
- Require Cubays 1.3.0 or later
- Read Cubase’s histories on request and group repeated changes. A time marker shows which changes occurred during an AI task. It does not identify who made them.

### Added
- **Spectrum**: compare frequency bands across tracks from one of the last 16 previews, by bar, beat or milliseconds
- Click **Check audio paths** to ask the AI on its next call to report temporary audio references and plug-in paths it cannot verify
- Let the AI watch the level of the main output, or of the tracks you name, while you play the song, and tell you from which bar and beat to which it went over 0 dB, by how much and how often. It never plays or stops the song for that
- Let the AI put shared copies of a MIDI part onto several other tracks in one step, so one line plays on all of them and a note is corrected once. It sees with which parts a part is shared, and says where else a change shows

### Fixed
- Refuse to copy a MIDI part between a track that counts in bars and one that counts in seconds, and say what to do instead: its notes had moved after saving and opening the project

## 0.7.6 - 2026-12-29

### Fixed
- MixConsole changes from the assistant loading a sample, adjusting sampler settings or restoring a sound no longer appear as your manual edits.

## 0.7.5 - 2026-12-29

### Added
- Keep an exact preview or an individual track with audio.keep, without rendering again. Listening and comparison now use listen_id instead of temporary file paths.

## 0.7.4 - 2026-12-29

### Changed
- By default, rendered WAV files stay in the project’s Audio/Cunductor folder. Only listening and analysis use temporary files.

## 0.7.3 - 2026-12-29

### Fixed
- Sampler Tracks now load temporary Cunductor renders from a copy in the project's Audio folder, so clearing the render cache no longer silences them. External samples keep their original paths.

## 0.7.2 - 2026-12-29

### Added
- The panel and the Cubays tab show a grey light when idle, pulsing blue while working, yellow when waiting for a control, orange for permission and red on failure. An AI client can supply a short message while it works. Without one the panel shows “Working…”.

## 0.7.1 - 2026-12-28

### Changed
- Show the task title beside the current step in the Cunductor panel

### Added
- Highlight the plug-in or track in yellow when the AI needs you to move a control. It can add a short hint

## 0.7.0 - 2026-12-25

### Changed
- **Breaking:** Require Cubays 1.3.0-pre.11 or later (update Cubays first)
- Give AI clients a list of tools of little more than a third of the size: each kind of change has one line there, and the client looks up the rest when it needs it
- Tell the AI the value of a track's colour beside its name, how far exactly a modulation goes, and only once that a muted output has muted its tracks
- Tell the AI which output is muted, and that Groove Agent SE and HALion Sonic can load without a sound

### Added
- Tell the AI which automation curves jump where bars meet after bars were put in, taken out or copied, with the value before and after, so it can smooth them where you want that
- Let the AI make a whole automation curve, or some bars of it, louder or quieter, or otherwise higher or lower, without writing it again: a track with a fade can become 2 dB louder, and the fade stays
- Set several mixer values of a track in one step, and import an audio file onto an audio track that is there

### Fixed
- Take a task that deletes several parts or tracks and goes on to others: it could be refused for one that nobody had deleted

## 0.6.0 - 2026-12-25

### Changed
- **Breaking:** Require Cubays 1.3.0-pre.10 or later (update Cubays first)
- When Cubase does not take one of its own commands, the answer names the window that is in front
- Let the AI find plug-ins by category too, and list those of the category first: "reverb" brings the reverbs before what removes reverb
- Say after an import whether Cubase copied the file into the project, and which file it uses
- Name the track that cannot be deleted, and its type, when a task is refused for it
- Render bars with the project's sample rate and 24 bit, no longer always 44.1 kHz and 16 bit
- Name the exported mix after the project, or as you want it, instead of "Stereo Out"
- When the AI listens to tracks or renders them and their group or output is muted, it is told which one

### Added
- Let the AI work with Cubase's modulators: put an LFO, an Envelope Follower or any other one on a track, set its values, and let it move a plug-in's parameter, the volume, the pan or a send, with depth and polarity. A value that a modulator moves can now be changed too
- Let the AI read the Quick Controls of a track and of a plug-in, set their values, point them to a parameter or a value of the mixer, and clear them. Put back brings back what was there
- Show the AI which control you mean: move it once in the plug-in's window, and the AI knows the parameter
- Let the AI import an audio file and copy, cut or process it in one task
- Let the AI read only id, name, type and folder of the tracks, a small part of the whole list
- Tell the AI when a track sounds one or more octaves above or below its notes, as many presets do, so it can move the notes. It says so only when it is sure
- Let the AI run Cubase's Direct Offline Processing on audio events, such as Reverse, Normalize, Gain, fades, Pitch Shift and Time Stretch, and take a process off again

### Fixed
- Correct the example for Sampler Tracks that the AI was given, which was refused
- Fix plug-ins on Stereo Out, and on other outputs and inputs, that the AI could add but then neither set, bypass, move nor remove while Cubase's Input/Output folder was closed. The AI now also sees the inputs and outputs when that folder is hidden
- Fix putting a round back before the AI had ended it: it went back, but the answer said that nothing was put back and the panel did not show the round as put back

## 0.5.0 - 2026-12-25

### Changed
- **Breaking:** Require Cubays 1.3.0-pre.9 or later (update Cubays first)
- Take a round back with Cubase's Undo when you say everything is to go, also through what you have changed since: your changes above it go too, and are named
- Keep "overwrite what I change" until you take it back, so it is said once
- Listen to several chosen tracks in one go, each measured by itself and all together, in about a second or two for a few bars; they are heard as their own channels give them unless you ask for them in the mix

### Added
- Let the AI make Sampler Tracks, load a sound into one, and read and set its controls
- Let the AI find and run Cubase's own commands and your macros by name; what opens a window, saves, closes, exports, records or undoes is not run
- Let the AI switch Follow Tempo of an audio file and set its tempo, time signature and length in bars
- Let the AI name Track Versions
- Highlight the tracks, MIDI parts and audio events that the AI changed in its last round, in the project window; a click on a round in the panel selects its tracks and scrolls to the first
- Add the setting Watch my changes: switched off, AI clients do not hear of your own changes unless they ask, and putting a round back goes over them without asking
- Let the AI read and draw the volume curve inside an audio event, and shape its fades
- Let the AI export stems with Cubase's own export: a WAV file for each track you name, and the whole mix if wanted, from the same start and equally long, at 16, 24 or 32 bit, with or without groups and master, into a new folder in the project's Mixdown folder or one of your choice
- Let the AI see pattern events and read the patterns of the Pattern Editor: lanes, steps, velocity, probability, repeats, ties, swing and direction. It no longer takes a track with patterns only for an empty one

### Fixed
- Stop a move or copy of an audio part, or of a clip that follows the tempo, to a place with another tempo being refused
- Keep an imported one-shot at its own length instead of stretching it to the tempo
- Stop the AI's own listening, or the state Vital and Serum 2 keep by themselves, being told as your change
- Stop a project that is still being opened being called empty
- Stop bars put in, taken out or copied where nothing lies being named as left behind when the round is taken back
- Stop an empty black window of the server coming up when an AI client starts it; opened by hand, it says what it is
- Stop listening marking the project as changed

## 0.4.1 - 2026-12-25

### Changed
- **Breaking:** Require Cubays 1.3.0-pre.8 or later (update Cubays first)

### Fixed
- Stop taking back a round that had made a track from crashing Cubase
- Give new group and FX tracks their audio channels: without them a send into such an FX track was silent, and Export Audio Mixdown could freeze Cubase

## 0.4.0 - 2026-12-24

### Changed
- **Breaking:** Require Cubays 1.3.0-pre.7 or later (update Cubays first)
- Read a big project several times faster: 200 tracks in about 3 seconds instead of about 20

### Added
- Let the AI see what you point at: a drawn range, selected parts and audio events, notes selected in the Key Editor, and sections by their markers
- Let the AI read and edit audio events: split, glue, trim, move, copy and delete them, set volume, fades, crossfades, pitch, mute and name, and time stretch them
- Let the AI change tempo and time signature anywhere in the song, and write chords, markers and arranger sections
- Let the AI set EQ, Pre section, channel strip and side-chains, and copy the set-up of a channel to other tracks
- Let the AI switch inserts off and on again, not only bypass them
- Let the AI split and glue MIDI parts, make shared copies, and insert, remove and copy bars
- Let one task change the tempo and then work on the audio behind that place
- Let the AI play with expression: read and write Note Expression, articulations and Expression Maps

### Fixed
- Stop a parameter the AI sets while Cubase is stopped falling back to its old value in HALion 7, HALion Sonic and Groove Agent SE
- Put a round back also after a plug-in, a part or a note came back as a new one, and keep what you changed after a Redo
- Stop Cubase standing still for a few seconds the first time the AI reads or shows something

## 0.3.0 - 2026-12-24

### Changed
- **Breaking:** Require Cubays 1.3.0-pre.5 or later (update Cubays first)
- Show the panel as a tab in the Right Zone, in short states instead of explanations; it, the names in the Edit History and the refusals follow the language of Cubase (English, Chinese, Japanese)

### Added
- Let the AI listen to bars of the whole mix or of chosen tracks: loudness, peak, tone, stereo and attacks, the sound itself where the AI can hear it, and a comparison with an earlier listening
- Let the AI ask what you have changed by hand since its last round
- Let the AI show you a track, a MIDI part or notes: select them, scroll there and zoom to bars
- Let the AI make audio, FX, group, VCA and folder tracks, put tracks into or out of folders, delete FX and VCA tracks and empty folders, and see hidden tracks and those in closed folders
- Put a round back also over what you have changed yourself since, when you tell the AI to; without that your changes stay
- Let the AI also change the order of inserts, set the MIDI output and channel of a MIDI track, copy a stretch of automation, and set the cursor, the locators and Cycle

### Fixed
- Bring back with **Put back this round** the automation of a removed plug-in, and the mute and solo of a deleted track
- Stop a later step of a task being refused because an earlier step of it changed the same part
