#include "cunductor/song_jobs.h"

#include <filesystem>

#include "cunductor/texts.h"
#include "cunductor/host.h"
#include "internal.h"
#include "song_api.h"

namespace cunductor::host {
namespace {

std::shared_ptr<SongJob> g_job;     // the last one we started
uint32_t g_tickets = 0;
std::filesystem::path g_mixdown;    // the folder our render makes, to be taken away again; "" = there was one, or none is made

// A render leaves a "Mixdown" folder in the project folder, empty where the file goes elsewhere. "" = it is there already.
std::filesystem::path mixdownNotThere()
{
    char dir[2048]{};
    if (H->projectDir(dir, sizeof dir) <= 0) return {};
    const std::string all = std::string(dir) + "/Mixdown";
    const std::filesystem::path folder(std::u8string(all.begin(), all.end()));
    std::error_code ec;
    return std::filesystem::exists(folder, ec) || ec ? std::filesystem::path() : folder;
}

// The core does not call a build of the mod that has been unloaded, so `ticket` only tells two jobs apart.
void finished(void* ticket, const CuSongResult* r)
{
    if (!g_job || g_job->ticket != (uint32_t)(uintptr_t)ticket) return;
    SongJob& j = *g_job;
    j.done = true;
    j.outcome = songOutcome(r->status);
    j.outcome.later = false;        // it has run: nothing is waited for
    j.track = (uint64_t)(uintptr_t)r->track;
    j.seconds = r->seconds;
    j.sampleRate = r->sampleRate;
    j.channels = r->channels;
    j.mutedTracks = r->mutedTracks;
    if (r->structSize >= sizeof *r && r->others)
        for (int i = 0; i < r->otherTracks; ++i) j.others.push_back((uint64_t)(uintptr_t)r->others[i]);
    j.file = r->fileUtf8 ? r->fileUtf8 : "";
    if (r->status == CU_SONG_FILE && !j.file.empty()) j.outcome.why = say("the rendered file could not be moved, it is at {0}", j.file);
    std::error_code ec;
    if (!g_mixdown.empty()) std::filesystem::remove(g_mixdown, ec);     // only an empty one goes
    g_mixdown.clear();
}

// call(ticket, number) is the core's function.
template <class Call>
SongJobRef start(Outcome& refused, Call call)
{
    if (!S) {
        refused = { false, songMissing() };
        return nullptr;
    }
    auto job = std::make_shared<SongJob>();
    job->ticket = ++g_tickets;
    const std::shared_ptr<SongJob> before = g_job;
    g_job = job;
    const int status = call((void*)(uintptr_t)job->ticket, &job->number);
    if (status == CU_SONG_OK) return job;
    g_job = before;
    refused = songOutcome(status);
    return nullptr;
}

} // namespace

SongJobRef importAudio(const std::string& file, uint64_t track, const std::string& name, double startPpq, FileTempo tempo, Outcome& refused)
{
    const uint32_t follow = tempo == FileTempo::Follows ? CU_SONG_TEMPO_FOLLOWS : tempo == FileTempo::OwnLength ? CU_SONG_TEMPO_OWN : CU_SONG_TEMPO_CUBASE;
    const CuSongImport what{ sizeof what, follow, startPpq, file.c_str(), name.c_str(), (CuTrack)(uintptr_t)track };
    SongJobRef job = start(refused, [&](void* ticket, uint32_t* number) { return S->importAudio(H, &what, finished, ticket, number); });
    if (!job && refused.why == songOutcome(CU_SONG_FILE).why) refused.why = say("Cubase cannot read the file: it takes WAV or AIFF");
    return job;
}

SongJobRef render(double startPpq, double endPpq, const std::vector<uint64_t>& tracks, const std::string& file, Outcome& refused)
{
    std::vector<CuTrack> named;
    for (uint64_t t : tracks) named.push_back((CuTrack)(uintptr_t)t);
    const CuSongRender what{ sizeof what, (int32_t)named.size(), startPpq, endPpq, named.empty() ? nullptr : named.data(), file.c_str() };
    const std::filesystem::path before = g_mixdown;
    g_mixdown = mixdownNotThere();
    SongJobRef job = start(refused, [&](void* ticket, uint32_t* number) { return S->render(H, &what, finished, ticket, number); });
    if (!job) g_mixdown = before;
    if (!job && refused.why == songOutcome(CU_SONG_FILE).why) refused.why = say("the file cannot be made there: the folder is not there, or a file of that name is");
    return job;
}

bool songWorks()
{
    uint32_t number = 0;
    return S && S->working(&number) == 1;
}

bool ownSongJobRuns()
{
    uint32_t number = 0;
    return S && g_job && !g_job->done && S->working(&number) == 1 && number == g_job->number;
}

void stopSongJobs() { g_job = nullptr; }

} // namespace cunductor::host
