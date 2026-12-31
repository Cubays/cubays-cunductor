// "meters": where an output or a track goes over 0 dB.
#include "cunductor/requests.h"
#include "song_world.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using Fake = host::FakeCubase;

Json meters(std::string args)
{
    std::replace(args.begin(), args.end(), '\'', '"');
    Request r;
    r.op = "meters";
    r.args = Json::parse(args).value_or(Json());
    const auto reply = answer(r)();
    return !reply ? Json() : reply->ok ? reply->result : Json::object().set("code", reply->code);
}

} // namespace

void metersTests()
{
    {
        SongWorld s;
        CHECK(s.cubase.servicesAsked.size() > 2 && std::find(s.cubase.servicesAsked.begin(), s.cubase.servicesAsked.begin() + 2, "cubays.exp.meters") != s.cubase.servicesAsked.begin() + 2);
        CHECK(meters("{'action':'result'}")["did"].str() == "none");
        const Json begun = meters("{'action':'watch'}");                // the main output, and only that
        CHECK(s.cubase.watched == std::vector<uint64_t>{ 1 } && s.cubase.watchLimit == 600 && !s.cubase.playing);
        CHECK(begun["watching"].boolOr(false) && begun["channels"].dump() == "[{\"name\":\"Stereo Out\"}]" && !begun.has("other_outputs"));

        CHECK(!meters("{'action':'result'}")["channels"].items()[0].has("highest_db"));
        s.cubase.meters[1].highest = -96;
        CHECK(meters("{'action':'result'}")["channels"].items()[0]["highest_db"].numberOr(0) == -96);

        // Bars 3 and 9, bar 3 in two rounds of a cycle; and once by hand while the song stood still.
        s.cubase.meters[1] = { 2.14, { { 32, 33.5, 1.04, 3 }, { 8, 10, 2.14, 2 }, { 9, 11, 1.5, 4 }, { 40, 40, 5.5, 1, false } } };
        const Json seen = meters("{'action':'result'}");
        CHECK(seen["channels"].dump() == "[{\"name\":\"Stereo Out\",\"highest_db\":2.1,\"over\":[{\"from\":[3,1],\"to\":[3,4],\"db\":2.1,\"times\":6},{\"from\":[9,1],\"to\":[9,2.5],\"db\":1,\"times\":3}],\"over_while_stopped\":{\"db\":5.5,\"times\":1}}]");
        if (seen["channels"].items().size() != 1 || !seen["channels"].items()[0].has("over")) printf("  %s\n", seen.dump().c_str());
        CHECK(seen["seconds"].intOr(0) == 62 && seen["watching"].boolOr(false));
        const Json ended = meters("{'action':'stop'}");
        CHECK(!ended["watching"].boolOr(true) && ended["channels"].dump() == seen["channels"].dump());

        s.cubase.meters[1] = { 3, {}, 5 };                              // the eight longest, in the order of the song
        for (int i = 0; i < 12; ++i) s.cubase.meters[1].overs.push_back({ i * 4.0, i * 4.0 + (i % 6 == 0 ? 0.1 : 1 + i * 0.1), 1, 1 });
        const Json many = meters("{'action':'result'}")["channels"].items()[0];
        CHECK(many["over"].items().size() == 8 && many["more_places"].intOr(0) == 9 && many["over"].items()[0]["from"].dump() == "[4,1]");
        s.cubase.watchState = 3;
        CHECK(meters("{'action':'result'}")["time_over"].boolOr(false));
        s.cubase.watchState = 4;
        CHECK(meters("{'action':'result'}")["did"].str() == "other_project");
    }
    {
        SongWorld s;
        s.cubase.secondOutput = true;
        const uint64_t vox = s.cubase.addTrack(Fake::kAudio, "Vox");
        s.cubase.addTrack(Fake::kMidi, "Keys");
        CHECK(meters("{'action':'watch'}")["other_outputs"].dump() == "[\"Stereo Out 2\"]" && s.cubase.watched == std::vector<uint64_t>{ 1 });
        const Json two = meters("{'action':'watch','channels':['" + s.track("Vox") + "','stereo out 2'],'minutes':60}");
        CHECK(s.cubase.watched == (std::vector<uint64_t>{ s.cubase.channelOf(vox), 2 }) && s.cubase.watchLimit == 3600);
        CHECK(two["channels"].items().size() == 2 && two["channels"].items()[0]["track"].str() == s.track("Vox") && two["other_outputs"].dump() == "[\"Stereo Out\"]");
        CHECK(!meters("{'action':'watch','channels':['" + s.track("Vox") + "']}").has("other_outputs"));

        s.cubase.channel(vox).mute = true;                              // it says why nothing was heard, and where the meters look
        s.cubase.meters[s.cubase.channelOf(vox)].beforeFader = true;
        const Json quiet = meters("{'action':'result'}")["channels"].items()[0];
        CHECK(!quiet.has("highest_db") && !quiet["silent_because"].str().empty() && quiet["before_the_fader"].boolOr(false));

        // The watch that runs goes on when the next one is refused.
        for (const char* wrong : { "'channels':['KEYS']", "'channels':['nope']", "'minutes':0", "'minutes':61" }) {
            std::string args = wrong;
            if (const size_t at = args.find("KEYS"); at != std::string::npos) args.replace(at, 4, s.track("Keys"));
            const Json no = meters("{'action':'watch'," + args + "}");
            CHECK(no["did"].str() == "bad_request" && !no["why"].str().empty() && s.cubase.watched.size() == 1);
        }
        CHECK(!meters("{'action':'play'}")["code"].str().empty() && !s.cubase.playing);
        host::stop();
        s.cubase.noMeters = true;
        CHECK(host::start(host::table()).empty() && meters("{'action':'watch'}")["did"].str() == "unavailable");
    }
}
