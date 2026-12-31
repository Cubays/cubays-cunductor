# Cunductor

English | [简体中文](README.zh-CN.md) | [繁體中文](README.zh-TW.md) | [日本語](README.ja.md)

Lets AI clients on this computer read and change the open project, through a local MCP server.

## What it does

- **Read**: tracks with their plug-ins and parameters, EQ, channel strip, modulators, Quick Controls and Sampler Track sound, notes, audio events with the volume curve and fade shapes inside them, pattern events and the patterns they play, tempo and time signature, markers, chords, arranger sections, what you have selected or marked, and the project's name.
- **Listen**: bars of the whole mix, or of several chosen tracks in one go, each measured by itself and all together, as their own channels give them or as they sound in the mix; as measurements, and as sound for a client that can hear. It also says when a track with MIDI notes sounds an octave or more above or below them, and which muted group or output keeps a track silent.
- **Spectrum**: compare frequency bands across tracks from one of the last 16 previews, by bar, beat or milliseconds. The AI reads the cached sound without rendering again. Beats are estimated within each bar. Strong levels in the same band do not prove masking.
- **Watch the level**: while you play the song, the main output or the tracks you name, and then the places over 0 dB, from bar and beat to bar and beat, how much and how often. Without playing or stopping anything.
- **Export**: stems by Cubase's own export, a WAV file for each named track and the whole mix if wanted (named after the project, or as you say), from the same start and equally long, at 16, 24 or 32 bit, with or without groups and master, into a new folder in the project's `Mixdown` folder or another folder.
- **Show a control**: ask the AI to listen, move the control once in the plug-in's window, and it knows which parameter you mean.
- **Change**: tracks and Track Versions with their names, notes and MIDI parts (also shared copies on several tracks), audio events with their volume curve, fade shapes and Cubase's offline processes, audio files (Follow Tempo, tempo, length), Sampler Tracks, the mixer, plug-ins, modulators, Quick Controls and routing, automation (also a whole curve higher or lower), tempo, markers, chords, arranger sections and bars.
- **Commands**: Cubase's own commands and your macros, found and run by name. What opens a window or a dialog, opens, saves, closes, exports, quits, records or undoes is not run.
- **Rounds**: one round is all that a client does for one message. The panel lists the rounds of the active project with the old and the new values, and puts a round back.
- **Highlights**: the tracks, MIDI parts and audio events that the last round wrote have a yellow frame in the project window.

## Install

Requirements:

- Cubase Pro 16.0.10 (build `16.0.10.208`), a licensed copy. Cunductor and Cubays never touch Cubase's licensing. Not affiliated with Steinberg.
- Cubays 1.3.0 or later.
- An AI client on the same computer that speaks MCP (the Model Context Protocol) over stdio.

1. Close Cubase and run the setup of Cubays.
2. Download `cunductor-0.7.0.zip` from the [Releases](https://github.com/Cubays/cubays-cunductor/releases) page. Do not unpack it.
3. In Cubase, open **Settings > Mods** (or the Lower Zone **Mods** tab), click **Install .zip** and pick the file. Restart Cubase when it asks for it.
4. Connect the AI client (next section).

To take it out, use **Uninstall** in its row in Settings > Mods, and delete the server from the client's settings.

## Connect an AI client

Cunductor brings a small program, the MCP server. The client starts it by itself and talks with it over stdin and stdout; nobody has to open it. It is here:

```
%APPDATA%\Cubays\mods\cunductor\cunductor-mcp.exe
```

Any client that can start a local MCP server works. Give it that file as the command, without arguments. Many clients take the whole path only, with your user name in it, and keep it in a JSON file like this:

```json
{
  "mcpServers": {
    "cunductor": {
      "command": "C:\\Users\\<you>\\AppData\\Roaming\\Cubays\\mods\\cunductor\\cunductor-mcp.exe"
    }
  }
}
```

Then open a project and try it:

- "Which tracks are in the project, and what is on them?" The client reads and answers.
- "Write a quiet pad under bars 9 to 16." The panel in Cubase shows what is asked for. Press **Allow this round**: the track and its notes appear, and the round is in the list. A click opens it, and there is **Put back this round**.

## Usage

**The panel** is the tab "Cunductor" in the Right Zone. The key command "Show Cunductor" opens the same in a window, and that window also comes up when a client asks for a round while the tab is not on the screen.

The blue light stays on between tasks in the same AI round. When the round ends, wait for the yellow five-second countdown to finish before editing. You can still use Cubase during the countdown.

**Allowing changes.** There are two modes, with a switch in the panel. In **Read only**, the default, a client reads the project and changes something only after "Allow this round" has been pressed; the permission ends with the round. Playing and stopping, moving the cursor and the locators, selecting something and opening an editor are no changes of the project and work in Read only too. In **Go ahead** changes run at once.

**Put back this round** takes a round back. What stands in Cubase's Edit History goes with Cubase's own Undo, and newer rounds above it go too. Mixer values, EQ, channel strip, plug-ins, their settings and routing get their old values again. What you have changed yourself since stays, unless you tell the AI that everything is to go, or that it may overwrite what you change. The history is kept until Cubase is closed. After a project was closed and opened again its rounds can still be read, but no longer put back; a project that was never saved starts anew.

**Highlights** go when the next round begins to change something, when the round is put back, with "Clear highlights" under the list of rounds, and when another project becomes active or this one is closed. A click on a round selects its tracks and scrolls to the first of them.

The panel, the names in the Edit History and the refusals follow the language of Cubase: English, Chinese and Japanese; every other language shows English. Cubase has one Chinese; it is shown in Traditional characters when Windows runs in Chinese (Taiwan, Hong Kong or Macao). The settings page has English and Simplified Chinese.

## What leaves the computer

- Cunductor itself sends nothing. It opens no network port, and only programs of your own Windows account reach it, through a named pipe.
- **What the AI client reads goes where that client sends it**, in most cases to the service that runs its model. That can be all of the project: names of the project, tracks, files and folders, notes, plug-ins and their values, the names of your presets, and, for a client that can hear, the sound of the bars it listens to. How that service keeps and uses it is in the terms of your client.
- The names in a project (of tracks, parts, markers, files and so on) reach the AI as text, and in a project from somebody else that person wrote them. With Read only, no change is made that you have not allowed.
- With **Share with AI clients** off, every request is refused.

## Settings

Settings > Mods > Cunductor. A change takes effect at once.

| Setting | Key | Default | Effect |
|---|---|---|---|
| Share with AI clients | `shareWithAi` | on | Off: every request is refused, and nothing about the project leaves Cubase. |
| Changes by AI clients | `mode` | Read only | Read only or Go ahead (see Usage). The panel has the same switch. |
| Highlight changes by AI clients | `marks` | on | The yellow frames. |

## Limits

### Cubase and other programs

- Only Cubase Pro 16.0.10 (`16.0.10.208`) is supported.
- Cunductor cannot choose a kit or program that comes inside Cubase's own instruments: Groove Agent SE and HALion Sonic can load empty and are silent then. Choose the kit once in the instrument's window. Without one, a Sampler Track with samples of your own works.
- While Cubase is still opening a project, the AI can get tracks without their mixer values. Let it read again when the project is open.
- A plug-in that takes long to load holds Cubase up. The AI can be told meanwhile that Cubase does not answer; the change is made all the same.
- Choices in a plug-in's window that are no parameter are not noticed, such as a wavetable picked in Serum 2. Kontakt 8 never gives the same settings twice, so its sound cannot be compared.
- Some plug-ins do not tell Cubase when a control is moved, so the AI cannot be shown it. Loading a preset while the AI listens for a control can be taken for a moved one, and the panel does not show that it listens.
- With a range in the Lower Zone editor and one in an editor window at the same time, the AI is told the one in the window.

### Listening and export

- Cubase stops playing and does not answer while it renders for listening or exports. Listening is refused while Stereo Out is muted.
- An export through groups can leave a new row in the MixConsole History: do not undo it.
- Notes played on a MIDI keyboard right before a listening or an export can ring into it with some plug-ins.
- Ask the AI to keep the preview you just heard, or only one track from it. Do this before closing the project or reloading Cunductor. The saved WAV stays in Audio/Cunductor. Keeping the same preview again reuses an identical copy.
- In the rounds list, click **Check audio paths** to ask the AI on its next Cunductor call to report temporary audio references and any plug-in paths it cannot verify. Click again to cancel. The button itself does not scan or change files.
- By default, rendered WAV files stay in the project’s Audio/Cunductor folder. Only listening and analysis use temporary files. You can still choose a different output path. If the project has no folder, save it or specify a path. Cunductor clears cached listening files and older temporary renders after a week. It copies cached files into Audio when loading them on a Sampler Track. External samples keep their original paths. For existing references to the cache, use Cubase’s **Media > Prepare Archive**.
- Which octave a track sounds in is said only when it is sure, so not for chords, drums, fewer than four single notes or fewer than three different pitches, and it can still be wrong now and then.
- The meters follow playback while the watch is active. Exports do not move them. Positions are accurate to about 0.1 seconds. A channel with no signal has no peak value. If the channel is muted, the result can say so.

### What the AI cannot do

- Write the patterns of the Pattern Editor (it reads them), move tracks into instrument stacks, or put a MIDI part behind the end of the project: make the project longer first.
- Add a plug-in as an offline process. It uses Cubase's own, and can read and take off one that is a plug-in. The settings of a process it runs become the ones Cubase last used.
- Set the second of two articulations of the same kind that have the same symbol or text in an expression map.
- Copy or move bars with more than 2000 tempo points, or while the tempo or signature track is locked.
- Copy a MIDI part between a track that counts in bars and one that counts in seconds (linear time base). It can make a new part there and write the notes into it.

### Changes

- An EQ with all bands off since the project was opened stays silent when only an automation curve or Redo switches a band on.
- Importing the same file again can add a second Pool entry. Without a project audio folder a file with another sample rate is used unconverted.
- A copy of an audio event that lands on other events does not always lie on top of them.
- If you move the same fader within about 0.3 seconds of the AI, both moves become one row in the MixConsole History. While the AI sets a value that a modulator moves, a change of yours on that value within the same second can be lost.
- Cubase can add MixConsole history entries late. Cunductor marks entries during an AI round and for five seconds afterwards. Timing alone cannot tell who made an edit.

### Putting back

- A command or macro that leaves no entry in Cubase's histories cannot be put back.
- A value that you set back by hand yourself can leave the round shown as only partly put back.
- An offline process that fails can leave its row in the Edit History, and putting the round back does not take it away: undo it in Cubase.
- Putting back a VCA fader or a group's mute that has an automation curve, with your own change on top, can leave it where the curve had it.
- When you lengthen to the left a part that the AI has moved and then put everything back, the part gets its old borders but its content lies off by what you pulled.
- If you put back an older round while a newer one has cut or deleted the same audio event, the older change is still on the event when it comes back.
- Deleted audio events come back without their crossfades, groups and selection; a clip that lay in the Pool's Trash stays there.
- After putting back step by step, an empty Arranger, Chord or Marker track can stay, and channels linked to a VCA can stay 3 dB up until it is put back a second time.
- When the chords of a round go back and you have edited a track that follows them, the other notes of that track keep the pitches they had with the new chords.
- Undo of inserted bars can change the order of two markers at the same place in the list. Bars taken out and put in again at the same place can leave an empty part on a track with linear time base.
- When you undo the deletion of a muted track in Cubase, the track comes back without its mute, and the AI is not told.
- A modulator that is brought back with Undo in the MixConsole History comes back without what it moved: use "Put back this round".

If one of these gets in your way, [open an issue](https://github.com/Cubays/cubays-cunductor/issues). Fixes are welcome as a pull request; the [contribution guide](https://github.com/Cubays/cubays/blob/main/CONTRIBUTING.md) says what to send.

## Changelog

See [CHANGELOG.md](CHANGELOG.md).

## License

GPLv3 with the additional permissions in `LICENSE-EXCEPTION`, see the [repository](https://github.com/Cubays/cubays-cunductor). Cunductor contains [miniz](https://github.com/richgel999/miniz) (MIT, `licenses\miniz-LICENSE.txt` in the mod's folder).

## Building

Not affiliated with Steinberg. A licensed Cubase is required, and so is Cubays (the mod loader); this repository
contains neither, it builds only the mod. Cubays never touches Cubase's licensing.

Needs Windows x64, Visual Studio 2022 with the C++ workload (MSVC x64) and CMake 3.21 or newer. In an "x64 Native
Tools" prompt (or any shell where `cl` and `nmake` work):

```
cmake -S . -B build -G "NMake Makefiles" -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build
```

The staged mod folder (`mod.json`, `cunductor.dll`, `CHANGELOG.md`, `CHANGELOG.zh-CN.md`, `cunductor-mcp.exe`, `licenses\`) and `cunductor-0.8.0.zip` come out in `dist\`. To install, copy
`dist\cunductor` to `%APPDATA%\Cubays\mods\cunductor`, or use Cubays' "Install .zip". The mod is built against the Cubays mod
SDK in `sdk/` (MIT); `sdk/CUBAYS_VERSION` names the Cubays version that copy came from. The guide for mod authors is `sdk/docs/MODS.md` (task index: `sdk/docs/API-INDEX.md`).

Python 3 is needed too: the build runs the checks in `tools/` and starts `cunductor-mcp.exe` once. The offline tests (`cunductor-*-test.exe`) run with every build; a failed check fails the build.
