// The song service of the made-up Cubase. It plays nothing: a test moves the cursor itself. An import and a render are done
// `jobTurns` turns after they began; a render writes a short file.
#include <cubays/service_song.h>

#include <filesystem>
#include <fstream>

#include "fake_state.h"

namespace cunductor::host {

// 16-bit stereo, every sample of the left channel at +-level, of the right at half of it.
void writeWav(const std::filesystem::path& path, double level)
{
    constexpr uint32_t kFrames = 4410, kRate = 44100;
    std::ofstream out(path, std::ios::binary);
    const auto put = [&](uint32_t v, int bytes) {
        for (int i = 0; i < bytes; ++i) out.put((char)(v >> (8 * i)));
    };
    out << "RIFF";
    put(36 + kFrames * 4, 4);
    out << "WAVEfmt ";
    put(16, 4), put(1, 2), put(2, 2), put(kRate, 4), put(kRate * 4, 4), put(4, 2), put(16, 2);
    out << "data";
    put(kFrames * 4, 4);
    for (uint32_t i = 0; i < kFrames; ++i)
        for (const double l : { level, level / 2 }) put((uint32_t)(int32_t)((i % 100 < 50 ? 1 : -1) * l * 32767), 2);
}

namespace {

std::filesystem::path pathOf(const char* utf8)
{
    const std::string s = utf8;
    return std::filesystem::path(std::u8string(s.begin(), s.end()));
}

int may() { return !F->key ? CU_SONG_NO_PROJECT : F->recording ? CU_SONG_RECORDING : F->job ? CU_SONG_BUSY : CU_SONG_OK; }

int transport(CuSongTransport* out)
{
    if (!F->key) return CU_SONG_NO_PROJECT;
    out->flags = (F->playing ? CU_SONG_PLAYING : 0) | (F->recording ? CU_SONG_RECORDING_ON : 0) | (F->cycle ? CU_SONG_CYCLE : 0);
    out->positionPpq = F->cursor;
    out->positionSeconds = F->secondsAt(F->cursor);
    out->leftPpq = F->left;
    out->rightPpq = F->right;
    return CU_SONG_OK;
}
int play(const CuHost*)
{
    if (const int s = may()) return s;
    if (!F->deaf) F->playing = true;
    return CU_SONG_OK;
}
int stop(const CuHost*)
{
    if (const int s = may()) return s;
    F->playing = false;
    return CU_SONG_OK;
}
int locate(const CuHost*, double ppq)
{
    if (const int s = may()) return s;
    F->cursor = ppq;
    return CU_SONG_OK;
}
int setLocators(const CuHost*, double l, double r)
{
    if (const int s = may()) return s;
    if (l < 0 || r < 0 || l > F->bars * 4.0 || r > F->bars * 4.0) return CU_SONG_OUT_OF_RANGE;
    F->left = l;
    F->right = r;
    return CU_SONG_OK;
}
int setCycle(const CuHost*, int on)
{
    if (const int s = may()) return s;
    F->cycle = on != 0;
    return CU_SONG_OK;
}

int tempo(CuSongTempo* out)
{
    if (!F->key) return CU_SONG_NO_PROJECT;
    out->flags = F->fixedTempo ? CU_SONG_TEMPO_FIXED : 0;
    out->bpm = F->bpmAt(0);
    out->sigNumerator = F->signatures.begin()->second.first;
    out->sigDenominator = F->signatures.begin()->second.second;
    out->tempoEvents = (int32_t)F->tempo.size();
    out->signatureEvents = (int32_t)F->signatures.size();
    return CU_SONG_OK;
}
// The one at the start, up to the next one. Part of an open edit, else a row of its own.
template <class Do>
int changing(const char* title, Do what)
{
    if (const int s = may()) return s;
    if (F->open) return F->refused ? CU_SONG_BUSY : (what(), CU_SONG_OK);
    if (!title || !*title) return CU_SONG_BAD_ARG;
    const FakeCubase::Whole was = F->whole();
    what();
    F->rows.push_back({ title, F->next++, F->tracks, F->tracks, {}, true, F->clock, 0, was, F->whole() });
    F->undone.clear();
    return CU_SONG_OK;
}
int setTempo(const CuHost*, double bpm, const char* title)
{
    if (!(bpm >= 1 && bpm <= 360)) return CU_SONG_OUT_OF_RANGE;
    return changing(title, [&] { followTempo([&] { (F->fixedTempo ? F->bpm : F->tempo[0].bpm) = bpm; }); });
}
int setSignature(const CuHost*, int beats, int unit, const char* title)
{
    return changing(title, [&] { F->signatures.begin()->second = { beats, unit }; });
}

// What a job ends with; `file` lives as long as the call of `done`.
void finish(CuSongDoneFn done, void* ctx, uint32_t job, int status, CuTrack track, double seconds, int muted, const std::string& file, const std::vector<uint64_t>& heard = {})
{
    CuSongResult r{ sizeof r };
    r.status = status;
    r.job = job;
    r.mutedTracks = muted;
    r.track = track;
    r.seconds = seconds;
    r.sampleRate = 44100;
    r.channels = 2;
    r.bits = 16;
    r.fileUtf8 = file.c_str();
    r.textUtf8 = "";
    std::vector<CuTrack> others;
    for (uint64_t t : heard) others.push_back(handle(t));
    r.otherTracks = (int32_t)others.size();
    r.others = others.empty() ? nullptr : others.data();
    done(ctx, &r);
}

int importAudio(const CuHost*, const CuSongImport* what, CuSongDoneFn done, void* ctx, uint32_t* jobOut)
{
    if (const int s = may()) return s;
    if (F->open) return CU_SONG_BUSY;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(pathOf(what->fileUtf8), ec)) return CU_SONG_FILE;
    const uint64_t onto = of(what->track);
    if (onto && !F->track(onto)) return CU_SONG_GONE;
    if (onto && F->track(onto)->type != CU_TRACK_AUDIO) return CU_SONG_WRONG_KIND;
    const uint32_t number = ++F->jobs;
    if (jobOut) *jobOut = number;
    F->jobLeft = F->jobTurns;
    F->job = [done, ctx, number, onto, name = std::string(what->trackNameUtf8 ? what->trackNameUtf8 : "Audio 01"), file = std::string(what->fileUtf8), start = what->startPpq, tempo = what->tempo] {
        if (F->jobFails) return finish(done, ctx, number, std::exchange(F->jobFails, 0), nullptr, 0, 0, "");
        const std::vector<FakeCubase::Track> before = F->tracks;
        const uint64_t t = onto ? onto : F->next++;
        if (!onto) {
            F->tracks.push_back({ t, CU_TRACK_AUDIO, name });
            F->tracks.back().channel = t;
            F->tracks.back().madeIn = 0;           // the core has no "as it was" picture of an imported track
            F->tracks.back().inserts = F->importInserts;
            F->channels[t] = {};
        }
        FakeCubase::Audio& a = F->track(t)->audio[F->nextObject++] = { start, start + 8, "", F->importCopies.empty() ? file : F->importCopies, 4 };
        a.musical = tempo == CU_SONG_TEMPO_FOLLOWS || (tempo == CU_SONG_TEMPO_CUBASE && F->importBeats);
        if (a.musical) {
            const int beats = F->importBeats ? F->importBeats : 4;
            a.end = start + beats, a.bpm = beats * 60 / a.clip;
        }
        F->importTempo = (int)tempo;
        F->importedAt = start;
        F->rows.push_back({ onto ? "Import" : "Add Track", F->next++, before, F->tracks, {}, true });
        finish(done, ctx, number, CU_SONG_OK, F->importUnsure && !onto ? nullptr : handle(t), 0, 0, "");
    };
    return CU_SONG_OK;
}

int render(const CuHost*, const CuSongRender* what, CuSongDoneFn done, void* ctx, uint32_t* jobOut)
{
    if (const int s = may()) return s;
    if (F->renderRefused) return std::exchange(F->renderRefused, 0);
    FakeCubase::Render asked{ what->startPpq, what->endPpq, {}, what->fileUtf8 ? what->fileUtf8 : "" };
    int muted = 0;
    for (int i = 0; i < what->trackCount; ++i) {
        const auto* t = F->track(of(what->tracks[i]));
        if (!t) return CU_SONG_GONE;
        if (t->type == CU_TRACK_MIDI) return CU_SONG_WRONG_KIND;
        muted += F->channel(t->handle).mute;
        asked.tracks.push_back(t->handle);
    }
    std::error_code ec;
    const std::filesystem::path file = pathOf(asked.file.c_str());
    if (!file.is_absolute() || !std::filesystem::is_directory(file.parent_path(), ec) || std::filesystem::exists(file, ec)) return CU_SONG_FILE;
    const uint32_t number = ++F->jobs;
    if (jobOut) *jobOut = number;
    F->renders.push_back(asked);
    if (std::error_code ignored; std::filesystem::is_directory(F->folder, ignored)) std::filesystem::create_directory(F->folder + "/Mixdown", ignored);     // as Cubase does
    F->playing = false;
    F->jobLeft = F->jobTurns;
    std::vector<uint64_t> soloed;                   // by the render, and off again when it is over
    for (const uint64_t t : asked.tracks)
        if (!std::exchange(F->channel(t).solo, true)) soloed.push_back(t);
    F->job = [done, ctx, number, muted, asked, file, soloed] {
        for (const uint64_t t : soloed) F->channel(t).solo = false;
        if (F->jobFails) return finish(done, ctx, number, std::exchange(F->jobFails, 0), nullptr, 0, 0, "");
        writeWav(file, F->renderLevel);
        finish(done, ctx, number, CU_SONG_OK, nullptr, F->secondsAt(asked.end) - F->secondsAt(asked.start), muted, asked.file, F->alsoHeard);
    };
    return CU_SONG_OK;
}

int working(uint32_t* jobOut)
{
    if (jobOut) *jobOut = F->job ? F->jobs : 0;
    return F->job ? 1 : 0;
}

} // namespace

void fakeSong(CuSongApi& a)
{
    a = { CU_SONG_API_VERSION, sizeof a };
    a.transport = transport;
    a.play = play;
    a.stop = stop;
    a.locate = locate;
    a.setLocators = setLocators;
    a.setCycle = setCycle;
    a.tempo = tempo;
    a.setTempo = setTempo;
    a.setSignature = setSignature;
    a.importAudio = importAudio;
    a.render = render;
    a.working = working;
}

} // namespace cunductor::host
