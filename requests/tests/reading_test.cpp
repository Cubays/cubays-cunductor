// What the reading requests tell of tracks, parts, notes and the mixer.
#include "cunductor/audio_event.h"
#include "cunductor/requests.h"
#include "song_world.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

Json ask(const char* op, std::string args)
{
    std::replace(args.begin(), args.end(), '\'', '"');
    Request r;
    r.op = op;
    r.args = Json::parse(args).value_or(Json());
    const Work work = answer(r);
    for (int i = 0; i < 1000; ++i)
        if (const auto reply = work()) return reply->ok ? reply->result : Json::object().set("code", reply->code);
    return {};
}

void whatWasWrittenIsRead()
{
    SongWorld s;
    s.cubase.signatures[3] = { 6, 8 };
    const std::string list = "[[36,1,1,0.5,100],[60,2,2.5,0.25,1],[48,3,6,1,127]]";
    s.run("[{'kind':'track.create','type':'midi','name':'Bass','as':'$b'},{'kind':'part.create','track':'$b','bar':1,'bars':3,'as':'$p'},{'kind':'notes.write','part':'$p','channel':10,'notes':" + list + "}]");
    const std::string track = "'track':'" + s.step(0)["id"].str() + "'", part = "'part':'" + s.step(1)["id"].str() + "'";
    const Json all = ask("notes", "{" + track + "}");
    CHECK(all["total"].intOr(0) == 3 && all["next"].isNull() && all["track"]["name"].str() == "Bass" && all["parts"].items().size() == 1);
    const Json p = all["parts"].items()[0];
    CHECK(p["list"].dump() == list && p["channel"].intOr(0) == 10 && p["start"].dump() == "[1,1]" && p["end"].dump() == "[4,1]");
    CHECK(p["id"].str() == s.step(1)["id"].str() && p["name"].str() == "Bass" && p["notes"].intOr(0) == 3 && p["lowest"].str() == "C1" && p["highest"].str() == "C3" && !p.has("muted"));
    CHECK(ask("notes", "{" + part + "}").dump() == all.dump());

    const Json second = ask("notes", "{" + track + ",'from_bar':2,'to_bar':2}");
    CHECK(second["total"].intOr(0) == 1 && second["parts"].items()[0]["list"].dump() == "[[60,2,2.5,0.25,1]]");
    CHECK(ask("notes", "{" + track + ",'from_bar':4}")["parts"].items().empty());
    const Json page = ask("notes", "{" + track + ",'first':2,'max':1}");
    CHECK(page["parts"].items()[0]["list"].dump() == "[[60,2,2.5,0.25,1]]" && page["next"].intOr(0) == 3 && page["total"].intOr(0) == 3);
    CHECK(ask("notes", "{" + track + ",'first':3,'max':1}")["next"].isNull());
    const Json none = ask("notes", "{" + track + ",'max':0}");
    CHECK(none["total"].intOr(0) == 3 && none["next"].isNull() && !none["parts"].items()[0].has("list") && none["parts"].items()[0]["notes"].intOr(0) == 3);
}

// The first part of the answer names its shared copies, the next ones name that part.
void sharedPartsAreNamed()
{
    SongWorld s;
    using Fake = host::FakeCubase;
    const uint64_t keys = s.cubase.addTrack(Fake::kMidi, "Keys"), bass = s.cubase.addTrack(Fake::kMidi, "Bass");
    const uint64_t line = s.cubase.addPart(keys, 0, 16, "Line"), alone = s.cubase.addPart(bass, 32, 48, "Alone");
    s.cubase.addNote(line, { 0, 1, 60, 100, 0 }), s.cubase.addNote(alone, { 32, 1, 60, 100, 0 });
    s.run("[{'kind':'part.copy','part':'" + host::partId(line) + "','shared':true,'bar':5},{'kind':'part.copy','part':'" + host::partId(line) + "','shared':true,'track':'" + host::trackId(bass) + "'}]");
    const uint64_t second = host::partsOf(keys).at(1), low = host::partsOf(bass).at(0);
    const std::vector<Json> parts = ask("notes", "{'track':'" + host::trackId(keys) + "'}")["parts"].items();
    CHECK(parts.size() == 2 && parts[0]["shared_with"].items().size() == 2 && parts[1]["shared_like"].str() == host::partId(line) && !parts[1].has("shared_with"));
    if (parts.size() == 2 && parts[0]["shared_with"].items().size() == 2)
        CHECK(parts[0]["shared_with"].items()[0]["parts"].items()[0].str() == host::partId(second) && parts[0]["shared_with"].items()[1]["name"].str() == "Bass" &&
              parts[0]["shared_with"].items()[1]["parts"].items()[0].str() == host::partId(low));
    const Json one = ask("notes", "{'part':'" + host::partId(alone) + "'}")["parts"].items()[0];
    CHECK(!one.has("shared_with") && !one.has("shared_like"));
}

void howNotesArePlayed()
{
    SongWorld s;
    using Fake = host::FakeCubase;
    const uint64_t strings = s.cubase.addTrack(Fake::kInstrument, "Strings"), line = s.cubase.addPart(strings, 0, 16, "Line");
    s.cubase.addInstrument(strings, "HALion Sonic", 0.5);
    const uint64_t one = s.cubase.addNote(line, { 0, 2, 60, 90, 0 });
    s.cubase.addNote(line, { 4, 2, 62, 90, 0 });
    s.cubase.maps = { { "Strings", { { "Staccato", "stacc.", 0, false, "Length" }, { "Legato", "Legato", 1, true } } }, { "Brass", {} } };
    const std::string track = "'track':'" + s.track("Strings") + "'";
    CHECK(!ask("notes", "{" + track + "}").has("expression_map"));
    s.cubase.track(strings)->map = "Strings";
    Fake::Note& n = s.cubase.part(line)->notes.at(one);
    for (int i = 0; i <= 50; ++i) n.curves[{ 5, 0 }].push_back({ i * 0.02, 0.25 - i * 0.0025 });
    n.curves[{ 1, 11 }] = { { 0, 0.5 }, { 2.25, 1 } };
    n.release = 0.5;
    n.marks = { "Staccato" };
    s.cubase.part(line)->directions = { { 4, "Legato", 1 }, { 16 - 1.0 / 480, "", 1 } };

    const Json plain = ask("notes", "{" + track + "}");
    CHECK(plain["expression_map"].str() == "Strings" && !plain.has("expression") && !plain["parts"].items()[0].has("played") && !plain["parts"].items()[0].has("ranges"));
    const Json all = ask("notes", "{" + track + ",'expression':true}"), part = all["parts"].items()[0];
    CHECK(all["expression"]["map"].str() == "Strings" && all["expression"]["maps"].dump() == "[\"Strings\",\"Brass\"]" && !all["expression"].has("slots"));
    CHECK(all["expression"]["articulations"].dump() == "[{\"name\":\"Staccato\",\"for\":\"notes\",\"group\":\"Length\",\"text\":\"stacc.\"},{\"name\":\"Legato\",\"for\":\"range\",\"group\":2}]");
    CHECK(all["expression"]["expressions"].items().size() == 5 && all["expression"]["expressions"].items()[1].dump() == "{\"name\":\"Pan\",\"values\":\"from -1 to 1, 0 is the middle\"}");
    // An end one tick before that of the part is the end of the part.
    CHECK(part["ranges"].dump() == "[{\"articulation\":\"Legato\",\"from\":[2,1],\"to\":[5,1]}]");
    const std::string played = part["played"].dump();
    CHECK(played == "[{\"note\":[60,1,1],\"articulations\":[\"Staccato\"],\"curves\":[{\"expression\":\"CC 11 Expression\",\"points\":[[0,0.5,\"step\"],[2.25,1]],\"in\":\"beats\"},"
                    "{\"expression\":\"Volume\",\"points\":[[0,0],[0.5,-6.02]]}],\"release\":0.5}]");
    if (!marksOnly && played.find("release") == std::string::npos) printf("  %s\n", played.c_str());
    const Json sent = ask("notes", "{" + track + ",'slots':true}")["expression"]["slots"];
    CHECK(sent.items().size() == 2 && sent.items()[1].dump() == "{\"name\":\"Legato\",\"articulations\":[\"Legato\"],\"remote_key\":25,\"messages\":[[144,25,100]]}");
}

void audioEvents()
{
    SongWorld s;
    using Fake = host::FakeCubase;
    const uint64_t vox = s.cubase.addTrack(Fake::kAudio, "Vox"), one = s.cubase.addAudio(vox, 4, 12, "Verse"), two = s.cubase.addAudio(vox, 11, 20, "Verse"), part = s.cubase.addAudioPart(vox, 24, 28, "Takes");
    s.cubase.addTrack(Fake::kMidi, "Keys");
    Fake::Audio &a = *s.cubase.audio(one), &b = *s.cubase.audio(two);
    a.after = two, b.before = one, a.fadeOut = b.fadeIn = 0.5;
    a.volume = -3, a.bpm = 90, a.fadeIn = 1;
    b.pitch = -12, b.stretch = 2, b.muted = b.locked = b.curve = b.selected = true, b.clip = a.clip, b.bpm = a.bpm;
    const std::string track = "'track':'" + s.track("Vox") + "'", first = host::eventId(one), second = host::eventId(two);
    const Json all = ask("audio", "{" + track + "}");
    CHECK(all["total"].intOr(0) == 3 && all["next"].isNull() && all["track"]["name"].str() == "Vox" && all["files"].dump() == "[{\"file\":\"D:/Audio/Verse.wav\",\"seconds\":4,\"bpm\":90},{\"file\":\"D:/Audio/In a part.wav\",\"seconds\":2}]");
    const std::vector<Json>& e = all["events"].items();
    CHECK(e.size() == 3 && e[0].dump() == "{\"id\":\"" + first + "\",\"name\":\"Verse\",\"start\":[2,1],\"end\":[4,1],\"file\":1,\"volume\":-3,\"fade_in\":2,\"fade_out\":1,\"crossfade_to\":\"" + second + "\"}");
    CHECK(e[1].dump() == "{\"id\":\"" + second + "\",\"name\":\"Verse\",\"start\":[3,4],\"end\":[6,1],\"selected\":true,\"muted\":true,\"locked\":true,\"file\":1,\"volume_curve\":true,\"fade_in\":1,\"pitch\":-12,\"stretch\":2}");
    CHECK(e[2].dump() == "{\"id\":\"" + host::eventId(part) + "\",\"name\":\"Takes\",\"start\":[7,1],\"end\":[8,1],\"audio_part\":true,\"events\":[{\"name\":\"In a part\",\"start\":[7,1],\"end\":[8,1],\"file\":2}]}");
    if (e.size() != 3) printf("  %s\n", all.dump().c_str());
    CHECK(ask("audio", "{" + track + ",'from_bar':7}")["events"].items().size() == 1 && ask("audio", "{" + track + ",'from_bar':7}")["total"].intOr(0) == 1);
    const Json page = ask("audio", "{" + track + ",'first':2,'max':1}");
    CHECK(page["events"].items().size() == 1 && page["events"].items()[0]["id"].str() == second && page["next"].intOr(0) == 3 && page["total"].intOr(0) == 3);
    CHECK(ask("audio", "{'event':'" + first + "'}")["events"].items().size() == 1 && ask("audio", "{'event':'a-9'}")["code"].str() == "unknown_id" && ask("audio", "{" + track + ",'event':'" + first + "'}")["code"].str() == "bad_request");
    CHECK(ask("audio", "{'track':'" + s.track("Keys") + "'}")["cannot_read"].str() == "wrong_kind" && ask("notes", "{" + track + "}")["why"].str().find("cunductor_audio") != std::string::npos);
    const Json tracks = ask("project", "{}");
    CHECK(tracks["tracks"].items()[0]["audio_events"].intOr(0) == 3 && !tracks["tracks"].items()[1].has("audio_events") && !tracks.has("audio"));
    const Json context = ask("context", "{}");
    CHECK(context["selected_audio_count"].intOr(0) == 1 && context["selected_audio"].dump() == "[{\"id\":\"" + second + "\",\"name\":\"Verse\",\"track\":\"" + s.track("Vox") + "\"}]");
    s.cubase.noAudio = true;
    host::stop();
    host::start(host::table());
    CHECK(ask("audio", "{'track':'" + s.track("Vox") + "'}")["cannot_read"].str() == "unavailable" && ask("project", "{}").has("audio"));
}

void oddParts()
{
    SongWorld s;
    const uint64_t keys = s.cubase.addTrack(host::FakeCubase::kMidi, "Keys"), part = s.cubase.addPart(keys, 4, 8, "A");
    s.cubase.addTrack(host::FakeCubase::kAudio, "Vox");
    s.cubase.addNote(part, { 2, 1, 60, 90, 0 });        // cut off by the border: nobody hears it
    s.cubase.addNote(part, { 4, 1, 62, 90, 1 });
    s.cubase.addNote(part, { 5, 1, 61, 90, 2 });
    std::prev(s.cubase.part(part)->notes.end())->second.selected = true;
    s.cubase.part(part)->locked = true;
    const Json p = ask("notes", "{'track':'" + s.track("Keys") + "'}")["parts"].items()[0];
    CHECK(p["list"].dump() == "[[62,2,1,1,90,2],[61,2,2,1,90,3,\"selected\"]]" && p["notes_outside"].intOr(0) == 1 && p["locked"].boolOr(false) && !p.has("channel"));
    const Json picked = ask("notes", "{'track':'" + s.track("Keys") + "','selected':true}");
    CHECK(picked["total"].intOr(0) == 1 && picked["parts"].items()[0]["list"].dump() == "[[61,2,2,1,90,3,\"selected\"]]" && picked["parts"].items()[0]["notes"].intOr(0) == 2);
    const Json cut = ask("notes", "{'track':'" + s.track("Keys") + "','outside':true}");
    CHECK(cut["total"].intOr(0) == 1 && cut["parts"].items()[0]["list"].dump() == "[[60,1,3,1,90,1]]" && cut["parts"].items()[0]["notes_outside"].intOr(0) == 1);
    CHECK(ask("notes", "{'track':'" + s.track("Vox") + "'}")["cannot_read"].str() == "wrong_kind");
    CHECK(ask("notes", "{'track':'" + s.track("Keys") + "','from_bar':101}")["cannot_read"].str() == "out_of_range");
    CHECK(ask("notes", "{'track':'" + s.track("Keys") + "','from_bar':3,'to_bar':2}")["cannot_read"].str() == "out_of_range");
    CHECK(ask("notes", "{'track':'x'}")["code"].str() == code::unknownId && ask("notes", "{}")["code"].str() == code::badRequest);
    const std::string gone = host::partId(part);
    s.cubase.track("Keys")->parts.clear();
    CHECK(ask("notes", "{'part':'" + gone + "'}")["code"].str() == code::gone);
    for (int i = 0; i < 210; ++i) s.cubase.addPart(keys, 0, 4, "x");
    const Json many = ask("notes", "{'track':'" + s.track("Keys") + "'}");
    CHECK(many["parts"].items().size() == 200 && many["more_parts"].intOr(0) == 10);
}

void mixerAndTime()
{
    SongWorld s;
    const uint64_t vox = s.cubase.addTrack(host::FakeCubase::kAudio, "Vox"), keys = s.cubase.addTrack(host::FakeCubase::kMidi, "Keys");
    s.cubase.addPart(keys, 0, 4, "A");
    s.cubase.channel(vox).volume = -6;
    s.cubase.channel(vox).pan = 12;
    s.cubase.channel(vox).solo = true;
    const Json p = ask("project", "{}");
    CHECK(p["time"].dump() == "{\"tempo\":120,\"time_signature\":\"4/4\",\"first_bar\":1,\"last_bar\":100}" && !p.has("mixer"));
    const Json a = p["tracks"].items()[0], b = p["tracks"].items()[1];
    CHECK(a["volume"].str() == "-6.00 dB" && a["pan"].str() == "R12" && !a["mute"].boolOr(true) && !a.has("parts") && !a.has("muted_by_solo"));
    CHECK(b["parts"].intOr(0) == 1 && b["muted_by_solo"].boolOr(false) && !b["mute"].boolOr(true));
    CHECK(a["solo"].boolOr(false) && a["output"].str() == "Stereo Out" && !a.has("sends") && !b.has("solo") && !b.has("output"));
    // Cubase mutes along what goes into a muted output: said once.
    const uint64_t pad = s.cubase.addTrack(host::FakeCubase::kAudio, "Pad");
    s.cubase.channel(vox).solo = false;
    s.cubase.channel(pad).mute = true;
    CHECK(ask("project", "{}")["tracks"].items()[2]["mute"].boolOr(false) && !ask("project", "{}").has("muted_with"));
    s.cubase.channel(1).mute = true;                                                        // Stereo Out
    const Json along = ask("project", "{}");
    CHECK(along["muted_with"].dump() == "[{\"name\":\"Stereo Out\",\"tracks\":1}]" && !along["tracks"].items()[2].has("mute") && along["tracks"].items()[0].has("mute"));
    CHECK(along["muted_outputs"].dump() == "[\"Stereo Out\"]" && !p.has("muted_outputs"));
    s.cubase.channel(vox).sends[2] = { true, true, -6, 6.02, "", { host::Destination::Kind::Output, "Stereo Out", 1, 0 } };
    s.cubase.channel(vox).output = {};
    const Json c = ask("project", "{}")["tracks"].items()[0];
    CHECK(c["output"].str() == "No Bus" && c["sends"].dump() == "[{\"send\":3,\"to\":\"Stereo Out\",\"level\":\"-6.00 dB\",\"on\":true,\"pre\":true}]");
}

// A track with patterns only is not an empty one.
void patterns()
{
    SongWorld s;
    using Fake = host::FakeCubase;
    const uint64_t drums = s.cubase.addTrack(Fake::kInstrument, "Drums"), keys = s.cubase.addTrack(Fake::kMidi, "Keys");
    s.cubase.addPart(keys, 0, 4, "A");
    host::Pattern beat, line;
    beat.name = "Intro", beat.drum = true, beat.steps = 16;
    beat.lanes = { { 36, "Kick", 16 }, { 38, "", 16 }, { 42, "Hat", 12 }, { 46, "", 5 } };
    beat.lanes[0].on = { { 0, 1, 100 }, { 4, 1, 100 }, { 8, 1, 80 }, { 12, 1, 100, 1, 0, 0.5 } };
    beat.lanes[2].on = { { 0, 3, 90, 1, 0, 1, 0.5 }, { 6, 1, 90, 4, 0.2, 1, 0.5, 10.0 / 480 } };
    beat.lanes[2].swing = 0.5, beat.lanes[2].step = 1.0 / 6, beat.lanes[2].way = host::PatternWay::Backward, beat.lanes[2].offset = -5.0 / 480;
    beat.lanes[3].fits = beat.lanes[3].muted = beat.lanes[3].silent = true, beat.lanes[3].on = { { 1, 1, 64 } };
    beat.curves = { { "Cutoff", -1, 1, 3 }, { "Brightness", 74, -1, 2 } };
    line.drum = true, line.steps = 8, line.step = 0.75, line.swing = 0.25, line.way = host::PatternWay::Alternating;
    line.lanes = { { 60, "", 8 }, { 62, "", 8, 0.75 } };
    line.lanes[1].on = { { 7, 2, 127 } }, line.lanes[1].swing = 0.25, line.lanes[1].way = host::PatternWay::Alternating;
    s.cubase.track(drums)->patterns = { line, beat };
    s.cubase.track(drums)->patternEvents = { { 0, 4, 1 }, { 4, 8, 1 }, { 16, 24, 0, true }, { 24, 26, 1, false, true } };

    const Json rows = ask("project", "{}")["tracks"];
    CHECK(rows.items()[0]["parts"].intOr(-1) == 0 && rows.items()[0]["pattern_events"].intOr(0) == 4 && rows.items()[0]["pattern_bars"].dump() == "[[1,2],[5,7]]");
    CHECK(!rows.items()[1].has("pattern_events") && !rows.items()[1].has("pattern_bars"));

    const std::string track = "'track':'" + s.track("Drums") + "'";
    const Json all = ask("notes", "{" + track + "}"), list = all["patterns"];
    CHECK(all["parts"].items().empty() && list.items().size() == 2 && !all.has("patterns_unread"));
    const std::string first = "{\"pattern\":2,\"events\":[{\"start\":[1,1],\"end\":[2,1]},{\"start\":[2,1],\"end\":[3,1]},{\"start\":[7,1],\"end\":[7,3],\"selected\":true}],"
                              "\"name\":\"Intro\",\"steps\":16,\"step\":\"1/16\",\"lanes\":["
                              "{\"pitch\":36,\"sound\":\"Kick\",\"velocity\":100,\"on\":[1,5,[9,{\"velocity\":80}],[13,{\"probability\":50}]]},"
                              "{\"pitch\":42,\"sound\":\"Hat\",\"steps\":12,\"step\":\"1/16 triplet\",\"direction\":\"backward\",\"swing\":50,\"lane_offset\":-5,\"velocity\":90,\"gate\":50,"
                              "\"on\":[[1,{\"tied\":3}],[7,{\"velocity_variance\":20,\"repeats\":4,\"offset\":10}]]},"
                              "{\"pitch\":46,\"muted\":true,\"steps\":5,\"step\":\"fit\",\"velocity\":64,\"on\":[2]}],"
                              "\"empty_lanes\":[38],\"automation\":[{\"name\":\"Cutoff\",\"of_lane\":38,\"steps_set\":3}],\"controllers\":[{\"cc\":74,\"name\":\"Brightness\",\"steps_set\":2}]}";
    const std::string second = "{\"pattern\":1,\"events\":[{\"start\":[5,1],\"end\":[7,1],\"muted\":true}],\"steps\":8,\"step\":\"1/8 dotted\",\"direction\":\"alternating\",\"swing\":25,"
                               "\"lanes\":[{\"pitch\":62,\"velocity\":127,\"on\":[[8,{\"tied\":2}]]}],\"empty_lanes\":[60]}";
    CHECK(list.items().size() == 2 && list.items()[0].dump() == first && list.items()[1].dump() == second);
    if (list.items().size() == 2 && !marksOnly && (list.items()[0].dump() != first || list.items()[1].dump() != second)) printf("  %s\n  %s\n", list.items()[0].dump().c_str(), list.items()[1].dump().c_str());

    const Json range = ask("notes", "{" + track + ",'from_bar':5,'to_bar':6}");
    CHECK(range["patterns"].items().size() == 1 && range["patterns"].items()[0]["pattern"].intOr(0) == 1);
    CHECK(!ask("notes", "{" + track + ",'from_bar':3,'to_bar':4}").has("patterns"));
    const Json brief = ask("notes", "{" + track + ",'max':0}")["patterns"].items()[0];
    CHECK(brief["events"].items().size() == 3 && !brief.has("lanes"));
    for (int i = 0; i < 300; ++i) s.cubase.track(drums)->patternEvents.push_back({ 40.0 + i * 0.25, 40.25 + i * 0.25, 1 });
    const Json many = ask("notes", "{" + track + "}");
    CHECK(many["more_pattern_events"].intOr(0) == 104 && many["patterns"].items().size() == 2);
    for (host::PatternLane& l : s.cubase.track(drums)->patterns[1].lanes) l.on.assign(500, { 0, 1, 1 });
    CHECK(ask("notes", "{" + track + "}")["patterns_without_lanes"].intOr(0) == 1);
    s.cubase.noPatterns = true;
    host::stop();
    host::start(host::table());
    CHECK(ask("notes", "{'track':'" + s.track("Drums") + "'}")["patterns_unread"].boolOr(false) && ask("project", "{}").has("patterns"));
}

// What a client gets for a closed folder and a stack.
void foldersAndStacks()
{
    using C = host::FakeCubase;
    SongWorld s;
    C& c = s.cubase;
    const uint64_t drums = c.addTrack(C::kFolder, "Drums"), kick = c.addTrack(C::kAudio, "Kick"), stack = c.addTrack(C::kFolder, "Stack 01");
    const uint64_t one = c.addTrack(C::kInstrument, "Serum 1"), two = c.addTrack(C::kInstrument, "Serum 2");
    c.track(drums)->closed = c.track(stack)->closed = c.track(stack)->stack = c.track(two)->layerOff = c.track(drums)->upper = true;
    c.track(kick)->folder = drums;
    c.track(one)->folder = c.track(two)->folder = stack;
    c.track(kick)->number = 5, c.track(stack)->number = 6, c.track(one)->number = 7, c.track(two)->number = 8;
    c.addNote(c.addPart(stack, 0, 4, "Chords"), { 0, 1, 60, 90, 0 });
    c.turn();
    const Json p = ask("project", "{}");
    CHECK(p["listed_tracks"].intOr(0) == 5 && p["out_of_sight"].intOr(0) == 3 && !p.has("folders"));
    const std::vector<Json> t(p["tracks"].items().begin(), p["tracks"].items().end());
    CHECK(t.size() == 5 && t[0]["type"].str() == "folder" && t[0]["closed"].boolOr(false) && t[0]["tracks_in_it"].intOr(0) == 1 && !t[0].has("number") && !t[0].has("parts"));
    CHECK(t[1]["folder"].str() == t[0]["id"].str() && t[1]["number"].intOr(0) == 5 && t[1]["in_closed_folder"].boolOr(false) && t[1].has("volume"));
    CHECK(t[0]["upper_part"].boolOr(false) && t[1]["upper_part"].boolOr(false) && !t[2].has("upper_part"));
    CHECK(t[2]["type"].str() == "instrument_stack" && t[2]["number"].intOr(0) == 6 && t[2]["parts"].intOr(0) == 1);
    CHECK(t[2]["plays"].dump() == "[{\"id\":\"" + s.track("Serum 1") + "\",\"name\":\"Serum 1\"},{\"id\":\"" + s.track("Serum 2") + "\",\"name\":\"Serum 2\",\"on\":false}]");
    const Json n = ask("notes", "{'track':'" + s.track("Stack 01") + "'}");
    CHECK(n["total"].intOr(0) == 1 && n["parts"].items()[0]["name"].str() == "Chords" && n["track"]["type"].str() == "instrument_stack");
    CHECK(ask("notes", "{'track':'" + s.track("Drums") + "'}")["cannot_read"].str() == "wrong_kind");
    const Json brief = ask("project", "{'short':true}");
    CHECK(brief["tracks"].items().size() == 5 && brief["listed_tracks"].intOr(0) == 5 && !brief.has("time") && brief["tracks"].items()[1].dump() == "{\"id\":\"" + s.track("Kick") + "\",\"name\":\"Kick\",\"type\":\"audio\",\"folder\":\"" + s.track("Drums") + "\"}");
    CHECK(ask("project", "{'short':true,'find':'serum 2'}")["folders"].items()[0].dump() == "{\"id\":\"" + s.track("Stack 01") + "\",\"name\":\"Stack 01\",\"type\":\"instrument_stack\"}");
    const Json f = ask("project", "{'find':'serum 2'}");
    CHECK(f["tracks"].items().size() == 1 && f["folders"].items().size() == 1 && f["folders"].items()[0]["name"].str() == "Stack 01");
}

// Each call into the core that names a track or a channel has to find it among all of them, so with the calls of one track
// counted the time for a large project is counted too. All tracks of this one have as much on them as any.
void manyTracks()
{
    using C = host::FakeCubase;
    SongWorld s;
    C& c = s.cubase;
    constexpr int kTracks = 200;
    const uint64_t bus = c.addTrack(C::kGroup, "Bus");
    for (int i = 1; i < kTracks; ++i) {
        const uint64_t t = c.addTrack(C::kInstrument, "Keys " + std::to_string(i));
        const uint64_t synth = c.addInstrument(t, "Synth", 0.5);
        c.addInsert(t, 0, "Comp");
        c.addPart(t, 0, 4, "A");
        c.channel(t).sends[0] = { true, false, -6, 6.02, "", { host::Destination::Kind::Group, "Bus", bus, 0 } };
        c.track(t)->curves.push_back({ .kind = 1, .points = { { 0, 0.5 }, { 4, 0.75 } } });
        c.readOn.insert("channel " + std::to_string(c.track(t)->channel));
        c.track(t)->curves.push_back({ .kind = 6, .device = synth, .param = C::kParam, .points = { { 0, 0.5 } } });
    }
    c.turn();
    c.asked.clear();
    const Json p = ask("project", "{'max':200}");
    CHECK(p["tracks"].items().size() == kTracks && p["next_row"].isNull());
    const Json last = p["tracks"].items()[kTracks - 1];
    CHECK(last["automation"].dump() == "[\"volume\",\"" + last["instrument"]["id"].str() + " parameter 7\"]" && last["volume"].str().ends_with("(a curve moves it)") && last["sends"].items().size() == 1 && last["parts"].intOr(0) == 1);
    int calls = 0;
    for (const auto& [name, n] : c.asked) calls += n;
    CHECK(calls <= 78 * kTracks && c.askedApart == 0);
    if (calls > 78 * kTracks)
        for (const auto& [name, n] : c.asked) printf("  %s %d\n", name.c_str(), n);
    c.asked.clear();
    CHECK(ask("project", "{'find':'keys 7'}")["matching"].intOr(0) == 38);
    calls = 0;
    for (const auto& [name, n] : c.asked) calls += n;
    CHECK(calls <= 78 * 38 + 10 && c.askedApart == 0);
}

} // namespace

void readingTests()
{
    howNotesArePlayed();
    whatWasWrittenIsRead();
    sharedPartsAreNamed();
    oddParts();
    audioEvents();
    mixerAndTime();
    patterns();
    foldersAndStacks();
    manyTracks();
}
